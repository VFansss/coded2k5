#include "async_runtime.hpp"

#include "kernel.hpp"
#include "psprecomp/runtime.hpp"
#include "save_summary.hpp"

#include <algorithm>
#include <bit>
#include <cctype>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>

namespace coded2k5 {
namespace {

constexpr std::uint32_t kRamStart = 0x08800000u;
constexpr std::uint32_t kRamEnd = 0x09FF0000u;
constexpr std::uint32_t kHealthOffset = 0x188u;
constexpr std::uint32_t kCreaturePosOffset = 0x1E0u;
constexpr std::uint32_t kPlayerMaxHealthOffset = 0x8DAu;
constexpr std::uint32_t kPlayerDeadOffset = 0x95Du;
constexpr std::uint32_t kGameSceneLevelEndOffset = 0xE8u;
constexpr std::uint32_t kGameOptionsPlayerNameOffset = 0x1C2u;
constexpr std::uint32_t kAmmoGuns = 23u;
constexpr std::uint32_t kAmmoParamStride = 0x14u;

bool is_usable_profile_name(const std::string& clean) {
    if (clean.empty() || clean == "AGENT" || clean.rfind("AGENT-", 0) == 0 || clean.rfind("Slot ", 0) == 0) {
        return false;
    }
    std::string lower;
    lower.reserve(clean.size());
    for (const char c : clean) {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return lower != "newdata";
}

bool valid_ptr(std::uint32_t ptr) {
    return ptr >= kRamStart && ptr < kRamEnd && (ptr & 3u) == 0u;
}

float load_f32(const psprecomp::GuestMemory& mem, std::uint32_t addr) {
    return std::bit_cast<float>(mem.load32(addr));
}

void store_f32(psprecomp::GuestMemory& mem, std::uint32_t addr, float v) {
    mem.store32(addr, std::bit_cast<std::uint32_t>(v));
}

std::int64_t now_unix_sec() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

AsyncRuntime* g_active_async = nullptr;

void hook_debug_printf(psprecomp::Runtime& rt, psprecomp::AllegrexContext& ctx) {
    if (g_active_async != nullptr) {
        g_active_async->handle_debug_printf(rt, ctx);
    } else {
        ctx.pc = ctx.gpr[31];
    }
}

void hook_rlv_set_rand_seed(psprecomp::Runtime& rt, psprecomp::AllegrexContext& ctx) {
    if (g_active_async != nullptr) {
        g_active_async->handle_rlv_set_rand_seed(rt, ctx);
    } else {
        ctx.pc = ctx.gpr[31];
    }
}

}  // namespace

AsyncRuntime::AsyncRuntime(GameTitle title, const std::filesystem::path& memstick, const Addresses& addr)
    : title_(title),
      sidecar_path_(memstick / "PSP" / "SAVEDATA" / "CODED_ASYNC.JSON"),
      addr_(addr) {
    g_active_async = this;
    load_sidecar(memstick);
    if (state_.online_enabled()) {
        request_cycle_if_due(true);
    }
}

AsyncRuntime::~AsyncRuntime() {
    if (g_active_async == this) g_active_async = nullptr;
}

void AsyncRuntime::load_sidecar(const std::filesystem::path& memstick) {
    AsyncSidecar sc;
    bool loaded = false;
    if (std::filesystem::is_regular_file(sidecar_path_)) {
        std::ifstream in(sidecar_path_, std::ios::binary);
        std::ostringstream ss;
        ss << in.rdbuf();
        loaded = parse_sidecar_json(ss.str(), sc);
    }
    const std::int64_t now = now_unix_sec();
    if (!loaded || sc.agent_id.size() < 8u) {
        const auto steady = static_cast<std::uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count());
        sc.agent_id = generate_agent_id(static_cast<std::uint64_t>(now), steady ^ reinterpret_cast<std::uintptr_t>(this));
    }
    if (!is_usable_profile_name(sanitize_agent_name(sc.agent_name))) {
        // Seed initial echo name from the player's own Coded Arms save profile (PARAM.SFO) if present.
        const auto saves = read_save_summary(memstick);
        for (const auto& slot : saves.slots) {
            const std::string candidate = sanitize_agent_name(slot.player_name);
            if (is_usable_profile_name(candidate)) {
                sc.agent_name = candidate;
                break;
            }
        }
    }
    state_.init(std::move(sc), now);
    last_month_tick_sec_ = now;
    save_sidecar();
}

void AsyncRuntime::sync_profile_name(const psprecomp::GuestMemory& memory) {
    if (addr_.g_game_options == 0u) return;
    const std::uint32_t name_va = addr_.g_game_options + kGameOptionsPlayerNameOffset;
    if (!memory.contains(name_va, 32u)) return;
    const std::string raw = memory.read_c_string(name_va, 31u);
    if (raw.empty()) return;
    const std::string clean = sanitize_agent_name(raw);
    if (!is_usable_profile_name(clean)) return;
    if (clean != state_.sidecar().agent_name) {
        state_.mutable_sidecar().agent_name = clean;
        save_sidecar();
        ++overlay_revision_;
    }
}

void AsyncRuntime::save_sidecar() {
    std::error_code ec;
    std::filesystem::create_directories(sidecar_path_.parent_path(), ec);
    const auto tmp = sidecar_path_.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return;
        const std::string body = serialize_sidecar_json(state_.sidecar());
        out.write(body.data(), static_cast<std::streamsize>(body.size()));
    }
    std::filesystem::rename(tmp, sidecar_path_, ec);
    if (ec) {
        std::filesystem::copy_file(tmp, sidecar_path_, std::filesystem::copy_options::overwrite_existing, ec);
        std::filesystem::remove(tmp, ec);
    }
}

void AsyncRuntime::install_hooks(psprecomp::Runtime& rt) {
    if (title_ != GameTitle::CodedArms || addr_.edition == Edition::Unknown) return;
    auto& mem = rt.memory();

    // 1. Verify & hook DebugPrintf to detect Title Disp::ModeSelect / Title Screen with 100% accuracy.
    //    Verified prologue (both EU 0x08879EB8 and US 0x08879D20):
    //      addiu sp, sp, -0x260 (0x27BDFDA0)
    //      sw ra, 0xC(sp)       (0xAFBF000C)
    //      sw s2, 0x8(sp)       (0xAFB20008)
    //      sw s1, 0x4(sp)       (0xAFB10004)
    if (addr_.debug_printf != 0u && mem.contains(addr_.debug_printf, 16u) &&
        mem.load32(addr_.debug_printf + 0u) == 0x27BDFDA0u &&
        mem.load32(addr_.debug_printf + 4u) == 0xAFBF000Cu &&
        mem.load32(addr_.debug_printf + 8u) == 0xAFB20008u &&
        mem.load32(addr_.debug_printf + 12u) == 0xAFB10004u) {
        rt.register_function(addr_.debug_printf, &hook_debug_printf, "coded2k5:DebugPrintf");
    }

    // 2. Verify & hook Rlv_SetRandSeed (3-insn leaf: lui reg, hi; jr ra; sw a0, lo(reg)).
    if (addr_.rlv_set_rand_seed != 0u && mem.contains(addr_.rlv_set_rand_seed, 12u)) {
        const std::uint32_t w0 = mem.load32(addr_.rlv_set_rand_seed + 0u);
        const std::uint32_t w1 = mem.load32(addr_.rlv_set_rand_seed + 4u);
        const std::uint32_t w2 = mem.load32(addr_.rlv_set_rand_seed + 8u);
        const bool is_lui = (w0 >> 26u) == 0x0Fu;
        const bool is_jr_sw = (w1 == 0x03E00008u && (w2 >> 26u) == 0x2Bu && ((w2 >> 16u) & 31u) == 4u);
        const bool is_sw_jr = ((w1 >> 26u) == 0x2Bu && ((w1 >> 16u) & 31u) == 4u && w2 == 0x03E00008u);
        if (is_lui && (is_jr_sw || is_sw_jr)) {
            const std::uint32_t sw = is_jr_sw ? w2 : w1;
            const std::uint32_t hi = (w0 & 0xFFFFu) << 16u;
            const auto lo = static_cast<std::int16_t>(sw & 0xFFFFu);
            const std::uint32_t target = static_cast<std::uint32_t>(static_cast<std::int32_t>(hi) + lo);
            if (target >= kRamStart && target < kRamEnd) {
                rlv_rand_seed_addr_ = target;
                rt.register_function(addr_.rlv_set_rand_seed, &hook_rlv_set_rand_seed, "coded2k5:Rlv_SetRandSeed");
            }
        }
    }
}

void AsyncRuntime::handle_debug_printf(psprecomp::Runtime& r, psprecomp::AllegrexContext& ctx) {
    const std::uint32_t fmt_ptr = ctx.gpr[7];  // a3 = format string
    if (fmt_ptr >= kRamStart && fmt_ptr < kRamEnd) {
        const std::string fmt = r.memory().read_c_string(fmt_ptr, 48u);
        if (fmt.rfind("Title Disp::GameSelect", 0) == 0) {
            std::lock_guard lock(mutex_);
            game_select_frames_ = 12;
            title_frames_ = 16;
        } else if (fmt.rfind("Title ", 0) == 0) {
            std::lock_guard lock(mutex_);
            game_select_frames_ = 0;
            title_frames_ = 16;
        }
    }
    ctx.pc = ctx.gpr[31];
}

void AsyncRuntime::handle_rlv_set_rand_seed(psprecomp::Runtime& r, psprecomp::AllegrexContext& ctx) {
    std::uint32_t seed = ctx.gpr[4];
    {
        std::lock_guard lock(mutex_);
        if (state_.online_enabled() && addr_.g_game_data != 0u &&
            r.memory().contains(addr_.g_game_data, 0x1A00u)) {
            const std::uint8_t mode = r.memory().load8(addr_.g_game_data + 0x198Eu);
            if (mode == 0u) {  // Story / Infinity single player
                const int sector = static_cast<int>(r.memory().load8(addr_.g_game_data + 0x198Fu));
                const int level = static_cast<int>(r.memory().load32(addr_.g_game_data + 0x1930u));
                const std::uint32_t monthly = state_.current_floor_seed("ca1", sector, 0, level);
                seed = mix32(monthly ^ (seed * 0x9E3779B1u));
            }
        }
    }
    if (rlv_rand_seed_addr_ != 0u) {
        r.memory().store32(rlv_rand_seed_addr_, seed);
    }
    ctx.pc = ctx.gpr[31];
}

void AsyncRuntime::toggle_screen_hotkey() {
    std::lock_guard lock(mutex_);
    async_screen_open_ = !async_screen_open_;
    if (async_screen_open_) {
        if (state_.online_enabled()) request_cycle_if_due(false);
        status_line_.clear();
    }
    ++overlay_revision_;
}

std::uint32_t AsyncRuntime::filter_pad(std::uint32_t raw_buttons, std::uint8_t& analog_y, psprecomp::GuestMemory& memory) {
    std::lock_guard lock(mutex_);
    // Synthesize edge-triggered Up/Down from analog stick too so gamepads/handhelds work identically to D-Pad.
    std::uint32_t nav_buttons = raw_buttons;
    if (analog_y > 192u) nav_buttons |= pspweb::pad::kDown;
    else if (analog_y < 64u) nav_buttons |= pspweb::pad::kUp;
    const std::uint32_t pressed = nav_buttons & ~prev_buttons_;
    prev_buttons_ = nav_buttons;

    // Release any buttons the player has let go of since closing the ASYNC ONLINE screen.
    swallow_until_release_ &= raw_buttons;

    // When the dedicated ASYNC ONLINE screen is open, intercept all buttons and stick cleanly.
    if (async_screen_open_) {
        analog_y = 128u;
        if ((pressed & (pspweb::pad::kCross | pspweb::pad::kStart)) != 0u) {
            if (state_.toggle_online()) {
                save_sidecar();
                if (state_.online_enabled()) {
                    status_line_ = "ONLINE ASYNC ENABLED - SYNCING MONTHLY CYCLE...";
                    request_cycle_if_due(true);
                } else {
                    cycle_in_flight_ = false;
                    status_line_ = "OFFLINE MODE ACTIVE - 0 NETWORK CALLS";
                }
            } else {
                status_line_ = "LOCKED: SAVE LOADED - RETURN TO MAIN MENU TO CHANGE";
            }
            ++overlay_revision_;
        } else if ((pressed & (pspweb::pad::kCircle | pspweb::pad::kTriangle | pspweb::pad::kSelect)) != 0u) {
            async_screen_open_ = false;
            status_line_.clear();
            // Swallow held Circle/Triangle/Select until physically released + short cooldown
            // so the Main Menu underneath NEVER jumps back to "Press Start".
            swallow_until_release_ |= raw_buttons | pspweb::pad::kCircle | pspweb::pad::kTriangle | pspweb::pad::kSelect;
            close_cooldown_frames_ = 10;
            ++overlay_revision_;
        }
        return 0u;
    }

    if (close_cooldown_frames_ > 0) {
        --close_cooldown_frames_;
        analog_y = 128u;
        return raw_buttons & ~(swallow_until_release_ | pspweb::pad::kCircle | pspweb::pad::kTriangle |
                               pspweb::pad::kSelect | pspweb::pad::kCross | pspweb::pad::kStart);
    }

    // Main Menu (Title Disp::GameSelect): native 3rd entry "ASYNC ONLINE" right below New Game / Load Game.
    const bool on_game_select = (title_ == GameTitle::CodedArms) && (game_select_frames_ > 0);
    if (!on_game_select) {
        if (async_entry_selected_) {
            async_entry_selected_ = false;
            if (addr_.g_title_game_select != 0u && memory.contains(addr_.g_title_game_select, 4u) &&
                memory.load32(addr_.g_title_game_select) == 2u) {
                memory.store32(addr_.g_title_game_select, 1u);
            }
        }
        return raw_buttons & ~swallow_until_release_;
    }

    std::uint32_t filtered = raw_buttons & ~swallow_until_release_;
    const bool has_cursor_addr = (addr_.g_title_game_select != 0u && memory.contains(addr_.g_title_game_select, 4u));
    const std::uint32_t cur_sel = has_cursor_addr ? memory.load32(addr_.g_title_game_select) : 0u;

    // Quick shortcut: Select or Triangle opens ASYNC ONLINE directly from the Main Menu.
    if ((pressed & (pspweb::pad::kSelect | pspweb::pad::kTriangle)) != 0u) {
        async_screen_open_ = true;
        analog_y = 128u;
        status_line_.clear();
        if (state_.online_enabled()) request_cycle_if_due(false);
        ++overlay_revision_;
        return 0u;
    }

    if (!async_entry_selected_) {
        if (cur_sel == 1u && (pressed & pspweb::pad::kDown) != 0u) {
            // Down from Load Game -> select 3rd item ASYNC ONLINE (g_titleGameSelect = 2 moves Konami's real cursor!)
            async_entry_selected_ = true;
            if (has_cursor_addr) memory.store32(addr_.g_title_game_select, 2u);
            filtered &= ~pspweb::pad::kDown;
            analog_y = 128u;
            ++overlay_revision_;
        }
    } else {
        if (has_cursor_addr) memory.store32(addr_.g_title_game_select, 2u);
        if ((pressed & pspweb::pad::kUp) != 0u) {
            // Up from ASYNC ONLINE -> return cleanly to Load Game.
            async_entry_selected_ = false;
            if (has_cursor_addr) memory.store32(addr_.g_title_game_select, 1u);
            filtered &= ~pspweb::pad::kUp;
            analog_y = 128u;
            ++overlay_revision_;
        } else if ((pressed & pspweb::pad::kDown) != 0u) {
            // Already at bottom entry (match Coded Arms non-wrapping menu feel).
            filtered &= ~pspweb::pad::kDown;
            analog_y = 128u;
        } else if ((pressed & (pspweb::pad::kCross | pspweb::pad::kStart)) != 0u) {
            // Confirm on ASYNC ONLINE -> open dedicated ASYNC ONLINE screen!
            async_screen_open_ = true;
            analog_y = 128u;
            status_line_.clear();
            if (state_.online_enabled()) request_cycle_if_due(false);
            filtered &= ~(pspweb::pad::kCross | pspweb::pad::kStart);
            ++overlay_revision_;
        } else if ((pressed & pspweb::pad::kCircle) != 0u) {
            // Circle returns to Press Start cleanly.
            async_entry_selected_ = false;
            if (has_cursor_addr) memory.store32(addr_.g_title_game_select, 1u);
        } else {
            // Block accidental confirm / stick drift while ASYNC ONLINE is selected.
            filtered &= ~(pspweb::pad::kCross | pspweb::pad::kStart | pspweb::pad::kDown);
            analog_y = 128u;
        }
    }
    return filtered;
}

void AsyncRuntime::tick(psprecomp::GuestMemory& memory, bool in_gameplay, bool in_movie) {
    std::lock_guard lock(mutex_);

    if (game_select_frames_ > 0) --game_select_frames_;
    if (title_frames_ > 0) --title_frames_;
    if (intel_frames_left_ > 0) --intel_frames_left_;

    const std::int64_t now = now_unix_sec();
    if (now != last_month_tick_sec_) {
        const std::string prev_month = state_.sidecar().month_id;
        state_.sync_month(now);
        last_month_tick_sec_ = now;
        if (state_.sidecar().month_id != prev_month) {
            save_sidecar();
            if (state_.online_enabled()) request_cycle_if_due(true);
        }
    }

    if (title_ != GameTitle::CodedArms || addr_.edition == Edition::Unknown) {
        return;
    }

    // Continuously adopt the active Coded Arms profile name (typed in NameEntry or loaded from a save).
    if (++profile_poll_counter_ >= 30) {
        profile_poll_counter_ = 0;
        sync_profile_name(memory);
    }

    const bool in_title = (title_frames_ > 0);
    const bool has_flow = (addr_.g_game_flow != 0u && memory.contains(addr_.g_game_flow, 4u) &&
                           valid_ptr(memory.load32(addr_.g_game_flow)));
    const bool has_scene = (addr_.g_game_scene != 0u && memory.contains(addr_.g_game_scene, 4u) &&
                            valid_ptr(memory.load32(addr_.g_game_scene)));

    if (in_title) {
        state_.set_in_main_menu(true);
        state_.set_save_loaded(false);
        last_sector_ = -1;
        last_level_ = -1;
        has_inv_snapshot_ = false;
        was_dead_ = false;
        last_level_end_ = 0;
        if (state_.has_active_floor()) state_.leave_floor();
        return;
    }

    // Outside title/movies: once GameFlow/GameScene/Terminal is active, save is loaded -> lock toggle!
    if (!in_movie && (has_flow || has_scene || in_gameplay)) {
        state_.set_in_main_menu(false);
        state_.set_save_loaded(true);
    }

    if (!has_scene || addr_.g_game_data == 0u || !memory.contains(addr_.g_game_data, 0x1A00u)) {
        return;
    }

    const std::uint8_t game_mode = memory.load8(addr_.g_game_data + 0x198Eu);
    if (game_mode != 0u) return;  // Story / Infinity only

    const std::uint32_t player = memory.load32(addr_.g_players);
    if (!valid_ptr(player) || !memory.contains(player, 0x960u)) return;

    const int sector = static_cast<int>(memory.load8(addr_.g_game_data + 0x198Fu));
    const int level = static_cast<int>(memory.load32(addr_.g_game_data + 0x1930u));

    // 1. Floor enter detection (fetch <= 6 echoes ONCE per floor load).
    if (sector != last_sector_ || level != last_level_ || !state_.has_active_floor()) {
        sync_profile_name(memory);
        last_sector_ = sector;
        last_level_ = level;
        was_dead_ = false;
        last_level_end_ = 0;
        milestone_poll_counter_ = 0;
        snapshot_inventory(memory);

        FloorKey fk;
        fk.game = game_id();
        fk.month_id = state_.cycle().month_id;
        fk.sector = std::clamp(sector, 0, 15);
        fk.stage = 0;
        fk.level = std::clamp(level, 0, 99);
        fk.slot = state_.slot_for_sector(fk.game, fk.sector);
        state_.enter_floor(fk);

        if (state_.online_enabled()) {
            enqueue_request(
                ReqKind::Floor,
                "GET",
                build_floor_query_path(fk, state_.sidecar().agent_id, kMaxEchoesPerFloor),
                "");
        }
    }

    const float px = load_f32(memory, player + kCreaturePosOffset + 0u);
    const float py = load_f32(memory, player + kCreaturePosOffset + 4u);
    const float pz = load_f32(memory, player + kCreaturePosOffset + 8u);

    // 2. Death detection (player + 0x95D transitions 0 -> 1).
    const bool is_dead = memory.load8(player + kPlayerDeadOffset) != 0u;
    if (is_dead && !was_dead_) {
        was_dead_ = true;
        if (state_.online_enabled() && state_.has_active_floor()) {
            sync_profile_name(memory);
            int wid = 0, wlv = 1;
            read_equipped_weapon(memory, wid, wlv);
            const std::string body = build_echo_post_body(
                state_.active_floor(), EchoKind::Death,
                state_.sidecar().agent_id, state_.sidecar().agent_name,
                px, py, pz, wid, wlv);
            enqueue_request(ReqKind::Echo, "POST", "/api/echo", body);
            state_.note_echo_shared();
            state_.advance_slot_on_death(game_id(), sector);
            save_sidecar();
        }
        // Reset floor tracking so retrying triggers a fresh floor enter on the new rotated slot!
        last_sector_ = -1;
        last_level_ = -1;
        return;
    }

    // 3. Floor clear alive -> avenge any other agent's death echo on this floor.
    const std::uint32_t scene = memory.load32(addr_.g_game_scene);
    const int level_end = valid_ptr(scene) ? static_cast<int>(memory.load16(scene + kGameSceneLevelEndOffset)) : 0;
    if ((level_end == 1 || level_end == 2) && last_level_end_ == 0 && !is_dead) {
        if (const auto target_id = state_.collect_avenge_target()) {
            enqueue_request(ReqKind::Avenge, "POST", "/api/avenge",
                            build_avenge_post_body(*target_id, state_.sidecar().agent_id));
            show_intel("ECHO AVENGED - FALLEN AGENT HONORED", 4.0f);
            save_sidecar();
        }
    }
    last_level_end_ = level_end;

    if (!in_gameplay || !state_.online_enabled()) return;

    // 4. Proximity check against other agents' echoes (self strictly excluded) + light reward (+10 HP or +AMMO).
    if (std::isfinite(px) && std::isfinite(py) && std::isfinite(pz)) {
        if (const auto hit = state_.check_proximity(px, py, pz, kDefaultEchoRadius)) {
            const std::string reward = apply_echo_reward(memory, player);
            show_intel(format_echo_intel(*hit, reward), 4.5f);
            save_sidecar();
        }
    }

    // 5. Organic milestone sampling (new weapon, upgrade, weapon level-up) every ~30 frames.
    if (++milestone_poll_counter_ >= 30) {
        milestone_poll_counter_ = 0;
        poll_milestones(memory, px, py, pz);
    }
}

void AsyncRuntime::snapshot_inventory(const psprecomp::GuestMemory& memory) {
    inv_ids_.fill(0);
    inv_vers_.fill(0);
    inv_max_hp_ = 0;
    if (addr_.g_weapon_mgrs != 0u && memory.contains(addr_.g_weapon_mgrs, 52u * 3u)) {
        for (std::size_t i = 0; i < 52u; ++i) {
            inv_ids_[i] = static_cast<std::int8_t>(memory.load8(addr_.g_weapon_mgrs + static_cast<std::uint32_t>(i * 3u)));
            inv_vers_[i] = memory.load8(addr_.g_weapon_mgrs + static_cast<std::uint32_t>(i * 3u + 2u));
        }
    }
    if (addr_.g_game_data != 0u && memory.contains(addr_.g_game_data + 0x197Au, 2u)) {
        inv_max_hp_ = static_cast<std::int16_t>(memory.load16(addr_.g_game_data + 0x1978u));
    }
    has_inv_snapshot_ = true;
}

void AsyncRuntime::poll_milestones(const psprecomp::GuestMemory& memory, float px, float py, float pz) {
    if (!has_inv_snapshot_ || !state_.has_active_floor()) return;
    if (addr_.g_weapon_mgrs == 0u || !memory.contains(addr_.g_weapon_mgrs, 52u * 3u)) return;

    std::optional<EchoKind> found_kind;
    int found_weapon = 0;
    int found_level = 1;

    for (std::size_t i = 0; i < 52u; ++i) {
        const auto id = static_cast<std::int8_t>(memory.load8(addr_.g_weapon_mgrs + static_cast<std::uint32_t>(i * 3u)));
        const std::uint8_t ver = memory.load8(addr_.g_weapon_mgrs + static_cast<std::uint32_t>(i * 3u + 2u));
        if (id > 0 && inv_ids_[i] <= 0) {
            if (!found_kind) {
                found_kind = (id <= 23) ? EchoKind::WeaponFound : EchoKind::UpgradeFound;
                found_weapon = (id <= 23) ? (id - 1) : 250;
                found_level = static_cast<int>(ver) + 1;
            }
        } else if (id > 0 && id == inv_ids_[i] && ver > inv_vers_[i]) {
            if (!found_kind) {
                found_kind = EchoKind::WeaponLevel;
                found_weapon = (id <= 23) ? (id - 1) : static_cast<int>(id);
                found_level = static_cast<int>(ver) + 1;
            }
        }
        inv_ids_[i] = id;
        inv_vers_[i] = ver;
    }

    if (addr_.g_game_data != 0u && memory.contains(addr_.g_game_data + 0x197Au, 2u)) {
        const auto cur_hp = static_cast<std::int16_t>(memory.load16(addr_.g_game_data + 0x1978u));
        if (cur_hp > inv_max_hp_ && inv_max_hp_ > 0 && !found_kind) {
            found_kind = EchoKind::UpgradeFound;
            found_weapon = 250;
            found_level = 1;
        }
        inv_max_hp_ = cur_hp;
    }

    if (!found_kind) return;
    sample_rng_ = mix32(sample_rng_ ^ static_cast<std::uint32_t>(found_weapon * 31 + found_level * 7));
    if (state_.should_emit_milestone(*found_kind, sample_rng_)) {
        sync_profile_name(memory);
        const std::string body = build_echo_post_body(
            state_.active_floor(), *found_kind,
            state_.sidecar().agent_id, state_.sidecar().agent_name,
            px, py, pz, found_weapon, found_level);
        enqueue_request(ReqKind::Echo, "POST", "/api/echo", body);
        state_.note_echo_shared();
        save_sidecar();
    }
}

void AsyncRuntime::read_equipped_weapon(const psprecomp::GuestMemory& memory, int& out_id, int& out_level) const {
    out_id = 0;
    out_level = 1;
    if (addr_.g_weapon_mgrs == 0u || !memory.contains(addr_.g_weapon_mgrs, 0xA0u)) return;
    const auto idx = static_cast<std::int16_t>(memory.load16(addr_.g_weapon_mgrs + 0x9Cu));
    if (idx < 0 || idx >= 52) return;
    const auto id = static_cast<std::int8_t>(memory.load8(addr_.g_weapon_mgrs + static_cast<std::uint32_t>(idx * 3)));
    const std::uint8_t ver = memory.load8(addr_.g_weapon_mgrs + static_cast<std::uint32_t>(idx * 3 + 2));
    if (id > 0) {
        out_id = std::clamp(static_cast<int>(id) - 1, 0, 255);
        out_level = std::clamp(static_cast<int>(ver) + 1, 1, 20);
    }
}

std::string AsyncRuntime::apply_echo_reward(psprecomp::GuestMemory& memory, std::uint32_t player) const {
    // Balanced incentive on touching another agent's echo:
    //   1) If wounded (HP < max HP): restore +10 HP (capped at max HP).
    //   2) Else: refill 1 ammo pack for the equipped gun (or first owned gun below cap).
    if (valid_ptr(player) && memory.contains(player, 0x960u)) {
        const float hp = load_f32(memory, player + kHealthOffset);
        const auto max_hp = static_cast<std::int16_t>(memory.load16(player + kPlayerMaxHealthOffset));
        if (std::isfinite(hp) && hp > 0.0f && max_hp > 0 && hp + 0.5f < static_cast<float>(max_hp)) {
            const float next_hp = std::min(static_cast<float>(max_hp), hp + 10.0f);
            store_f32(memory, player + kHealthOffset, next_hp);
            return "+10 HP";
        }
    }

    if (addr_.g_ammo_param_table == 0u || addr_.g_ammo_reserve == 0u) return {};
    const std::uint32_t table = memory.load32(addr_.g_ammo_param_table);
    if (!valid_ptr(table) || !memory.contains(table, kAmmoGuns * kAmmoParamStride)) return {};
    if (!memory.contains(addr_.g_ammo_reserve, kAmmoGuns * 4u)) return {};

    auto try_refill_gun = [&](int gun) -> bool {
        if (gun < 0 || gun >= static_cast<int>(kAmmoGuns)) return false;
        const std::uint32_t row = table + static_cast<std::uint32_t>(gun) * kAmmoParamStride;
        const auto max_ammo = static_cast<std::int16_t>(memory.load16(row + 8u));
        const auto pack = static_cast<std::int16_t>(memory.load16(row + 0x0Eu));
        if (max_ammo <= 0) return false;
        const std::uint32_t slot = addr_.g_ammo_reserve + static_cast<std::uint32_t>(gun) * 4u;
        const auto cur = static_cast<std::int32_t>(memory.load32(slot));
        if (cur >= max_ammo) return false;
        const int add = pack > 0 ? static_cast<int>(pack) : std::max(5, static_cast<int>(max_ammo) / 6);
        const std::int32_t next = std::min<std::int32_t>(max_ammo, cur + add);
        memory.store32(slot, static_cast<std::uint32_t>(next));
        return true;
    };

    int eq_id = 0, eq_lv = 1;
    read_equipped_weapon(memory, eq_id, eq_lv);
    if (try_refill_gun(eq_id)) return "+AMMO";

    // Equipped gun is full (or non-gun): try the first owned gun that needs ammo.
    if (addr_.g_weapon_mgrs != 0u && memory.contains(addr_.g_weapon_mgrs, 52u * 3u)) {
        for (std::size_t i = 0; i < 52u; ++i) {
            const auto id = static_cast<std::int8_t>(memory.load8(addr_.g_weapon_mgrs + static_cast<std::uint32_t>(i * 3u)));
            if (id >= 1 && id <= static_cast<int>(kAmmoGuns) && try_refill_gun(id - 1)) {
                return "+AMMO";
            }
        }
    }
    return {};
}

void AsyncRuntime::show_intel(std::string text, float duration_sec) {
    intel_banner_ = std::move(text);
    intel_total_frames_ = std::max(60, static_cast<int>(duration_sec * 60.0f));
    intel_frames_left_ = intel_total_frames_;
    ++overlay_revision_;
}

void AsyncRuntime::enqueue_request(ReqKind kind, std::string method, std::string path, std::string body) {
    if (!state_.online_enabled()) return;  // Strict zero-call guarantee when Offline
    if (pending_reqs_.size() >= 16u) pending_reqs_.pop_front();
    const std::uint64_t id = next_req_id_++;
    pending_reqs_.push_back(AsyncHttpRequest{id, std::move(method), std::move(path), std::move(body)});
    inflight_kinds_.push_back({id, kind});
    if (kind == ReqKind::Cycle) cycle_in_flight_ = true;
}

void AsyncRuntime::request_cycle_if_due(bool force) {
    if (!state_.online_enabled()) return;
    const std::int64_t now = now_unix_sec();
    if (!force && last_cycle_fetch_sec_ > 0 && (now - last_cycle_fetch_sec_) < 300) return;
    if (cycle_in_flight_) return;
    last_cycle_fetch_sec_ = now;
    enqueue_request(ReqKind::Cycle, "GET", build_cycle_query_path(game_id(), state_.sidecar().agent_id), "");
}

std::optional<AsyncHttpRequest> AsyncRuntime::poll_http_request() {
    std::lock_guard lock(mutex_);
    if (pending_reqs_.empty()) return std::nullopt;
    AsyncHttpRequest req = std::move(pending_reqs_.front());
    pending_reqs_.pop_front();
    return req;
}

void AsyncRuntime::deliver_http_response(std::uint64_t id, int http_status, std::string body) {
    std::lock_guard lock(mutex_);
    std::optional<ReqKind> kind;
    for (auto it = inflight_kinds_.begin(); it != inflight_kinds_.end(); ++it) {
        if (it->first == id) {
            kind = it->second;
            inflight_kinds_.erase(it);
            break;
        }
    }
    if (!kind) return;
    if (*kind == ReqKind::Cycle) cycle_in_flight_ = false;
    if (http_status < 200 || http_status >= 300 || body.empty()) return;

    if (*kind == ReqKind::Cycle) {
        CycleStatus parsed = state_.cycle();
        if (parse_cycle_response(body, parsed)) {
            state_.apply_cycle_status(parsed);
            save_sidecar();
            ++overlay_revision_;
        }
    } else if (*kind == ReqKind::Floor) {
        std::vector<AsyncEcho> echoes;
        if (parse_floor_response(body, state_.sidecar().agent_id, echoes)) {
            state_.apply_floor_echoes(std::move(echoes));
        }
    }
}

bool AsyncRuntime::render_overlay(bool show_desktop_online_pill, int desktop_fps, std::vector<std::uint8_t>& rgba_out) {
    std::lock_guard lock(mutex_);
    AsyncOverlayView view;
    view.show_async_screen = async_screen_open_;
    view.show_main_menu_entry = (!async_screen_open_ && title_ == GameTitle::CodedArms && game_select_frames_ > 0);
    view.main_menu_entry_selected = async_entry_selected_;
    view.show_desktop_online_pill = show_desktop_online_pill;
    view.desktop_fps = desktop_fps;
    view.online_enabled = state_.online_enabled();
    view.toggle_locked = !state_.can_toggle_online();
    view.cycle = state_.cycle();
    view.sidecar = state_.sidecar();
    view.sync_in_flight = cycle_in_flight_;
    view.status_line = status_line_;
    if (intel_frames_left_ > 0) {
        view.intel_banner = intel_banner_;
        const float fade_out = std::min(1.0f, static_cast<float>(intel_frames_left_) / 30.0f);
        view.intel_alpha = fade_out;
    }
    return render_async_overlay(view, rgba_out);
}

bool AsyncRuntime::is_online() const {
    std::lock_guard lock(mutex_);
    return state_.online_enabled();
}

bool AsyncRuntime::is_screen_open() const {
    std::lock_guard lock(mutex_);
    return async_screen_open_;
}

}  // namespace coded2k5
