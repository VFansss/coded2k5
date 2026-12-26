#include "game_state.hpp"

#include "psprecomp/runtime.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <vector>

namespace coded2k5 {
namespace {

constexpr std::uint32_t kRamStart = 0x08800000u;
constexpr std::uint32_t kRamEnd = 0x09FF0000u;

// Player / GameObject struct offsets (identical in ULES-00124 and ULUS-10019).
constexpr std::uint32_t kObjPositionOffset = 0x00u;
constexpr std::uint32_t kPlayerStateOffset = 0x70u;
constexpr std::uint32_t kObjNextOffset = 0x84u;
constexpr std::uint32_t kObjFlagsOffset = 0xA4u;
constexpr std::uint32_t kObjKilledOffset = 0xB6u;
constexpr std::uint32_t kMgrListHeadOffset = 0xCCu;
constexpr std::uint32_t kFlagCreature = 0x40u;
constexpr std::uint32_t kFlagGimmick = 0x200u;

constexpr std::uint32_t kHealthOffset = 0x188u;
constexpr std::uint32_t kPlayerInputOffOffset = 0x1A2u;
constexpr std::uint32_t kCreatureFramePosOffset = 0x1B0u;
constexpr std::uint32_t kCreaturePrevPosOffset = 0x1C0u;
constexpr std::uint32_t kCreaturePosOffset = 0x1E0u;
constexpr std::uint32_t kPlayerYawOffset = 0x51Cu;
constexpr std::uint32_t kPlayerPitchOffset = 0x524u;
constexpr std::uint32_t kPlayerLastValidPosOffset = 0x7C0u;
constexpr std::uint32_t kPlayerPadConfigOffset = 0x870u;
constexpr std::uint32_t kPlayerMaxHealthOffset = 0x8DAu;
constexpr std::uint32_t kPlayerDeadOffset = 0x95Du;
constexpr std::uint32_t kPadConfigInvertYOffset = 0x54u;

constexpr std::uint32_t kGameSceneLevelEndOffset = 0xE8u;
constexpr std::uint32_t kGameSceneInputOffOffset = 0xF5u;
constexpr std::uint32_t kTaskActiveBit = 0x10000u;

constexpr std::uint32_t kAmmoGuns = 23u;
constexpr std::uint32_t kAmmoParamStride = 0x14u;

constexpr float kPi = 3.14159265358979323846f;
constexpr float kPitchLimit = 1.3090f;  // +/- 75 degrees

bool valid_ptr(std::uint32_t ptr) {
    return ptr >= kRamStart && ptr < kRamEnd && (ptr & 3u) == 0u;
}

float load_f32(const psprecomp::GuestMemory& memory, std::uint32_t addr) {
    return std::bit_cast<float>(memory.load32(addr));
}

void store_f32(psprecomp::GuestMemory& memory, std::uint32_t addr, float v) {
    memory.store32(addr, std::bit_cast<std::uint32_t>(v));
}

bool match_set_frame_interval(const psprecomp::GuestMemory& memory, std::uint32_t va) {
    // sll $v1, $a1, 16; sh $a1, 0x10($a0); sra $v1, $v1, 16
    return memory.contains(va, 12u) &&
           memory.load32(va + 0u) == 0x00051C00u &&
           memory.load32(va + 4u) == 0xA4850010u &&
           memory.load32(va + 8u) == 0x00031C03u;
}

float wrap_angle(float a) {
    while (a > kPi) a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}

std::vector<std::uint32_t> live_objects(const psprecomp::GuestMemory& memory, const Addresses& addr) {
    std::vector<std::uint32_t> out;
    if (addr.g_obj_mgr == 0u || !memory.contains(addr.g_obj_mgr, 4u)) return out;
    const std::uint32_t mgr = memory.load32(addr.g_obj_mgr);
    if (!valid_ptr(mgr) || !memory.contains(mgr, 0x100u)) return out;
    std::uint32_t obj = memory.load32(mgr + kMgrListHeadOffset);
    while (valid_ptr(obj) && out.size() < 2048u && memory.contains(obj, 0x200u)) {
        out.push_back(obj);
        obj = memory.load32(obj + kObjNextOffset);
    }
    return out;
}

bool is_player_obj(const psprecomp::GuestMemory& memory, const Addresses& addr, std::uint32_t obj) {
    for (std::uint32_t i = 0; i < 4u; ++i) {
        if (memory.load32(addr.g_players + i * 4u) == obj) return true;
    }
    return false;
}

void read_obj_pos(const psprecomp::GuestMemory& memory, std::uint32_t obj, float out[3]) {
    const std::uint32_t base =
        (memory.load32(obj + kObjFlagsOffset) & kFlagCreature) != 0u ? kCreaturePosOffset : kObjPositionOffset;
    out[0] = load_f32(memory, obj + base + 0u);
    out[1] = load_f32(memory, obj + base + 4u);
    out[2] = load_f32(memory, obj + base + 8u);
}

}  // namespace

Addresses detect_edition(const psprecomp::GuestMemory& memory) {
    if (match_set_frame_interval(memory, 0x08879FF8u)) {
        return Addresses{
            .edition = Edition::Europe,
            .set_frame_interval = 0x08879FF8u,
            .g_system = 0x09BD2004u,
            .g_players = 0x09BD38F4u,
            .g_game_scene = 0x09BEDA08u,
            .player_state_main = 0x0889C8E8u,
            .radar_task = 0x09BEDCB4u,
            .zoom_factor = 0x08A96EF4u,
            .g_dev_flags = 0x09E60F30u,
            .g_obj_mgr = 0x09BE58E8u,
            .g_ammo_reserve = 0x09BF4124u,
            .g_ammo_param_table = 0x09BF4114u,
            .g_game_options = 0x09BEDAD0u,
            .g_game_data = 0x09BEDCC4u,
            .g_game_flow = 0x09BEDA70u,
            .g_title_mode_select = 0x09BF2B84u,
            .g_title_game_select = 0x09BF2B88u,
            .g_weapon_mgrs = 0x09BF3910u,
            .debug_printf = 0x08879EB8u,
            .rlv_set_rand_seed = 0x08835D84u,
        };
    }
    if (match_set_frame_interval(memory, 0x08879E60u)) {
        return Addresses{
            .edition = Edition::Usa,
            .set_frame_interval = 0x08879E60u,
            .g_system = 0x09BC7784u,
            .g_players = 0x09BC9074u,
            .g_game_scene = 0x09BE3188u,
            .player_state_main = 0x0889C750u,
            .radar_task = 0x09BE3434u,
            .zoom_factor = 0x08A8C674u,
            .g_dev_flags = 0x09E566B0u,
            .g_obj_mgr = 0x09BDB068u,
            .g_ammo_reserve = 0x09BE98A4u,
            .g_ammo_param_table = 0x09BE9894u,
            .g_game_options = 0x09BE3250u,
            .g_game_data = 0x09BE3444u,
            .g_game_flow = 0x09BE31F0u,
            .g_title_mode_select = 0x09BE8304u,
            .g_title_game_select = 0x09BE8308u,
            .g_weapon_mgrs = 0x09BE9090u,
            .debug_printf = 0x08879D20u,
            .rlv_set_rand_seed = 0x08835D88u,
        };
    }
    return {};
}

bool player_in_control(const psprecomp::GuestMemory& memory, const Addresses& addr, std::uint32_t& player_out) {
    player_out = 0u;
    if (addr.edition == Edition::Unknown) return false;
    const std::uint32_t player = memory.load32(addr.g_players);
    if (!valid_ptr(player)) return false;

    const std::uint32_t state = memory.load32(player + kPlayerStateOffset);
    if (state != addr.player_state_main) return false;

    if (memory.load8(player + kPlayerDeadOffset) != 0u) return false;
    if (memory.load8(player + kPlayerInputOffOffset) != 0u) return false;

    const std::uint32_t sys = memory.load32(addr.g_system);
    if (valid_ptr(sys) && (memory.load32(sys + 0x10u) >> 16u) != 0u) return false;

    const std::uint32_t scene = memory.load32(addr.g_game_scene);
    if (valid_ptr(scene)) {
        if (memory.load8(scene + kGameSceneInputOffOffset) != 0u) return false;
        if (memory.load16(scene + kGameSceneLevelEndOffset) != 0u) return false;
    }

    if ((memory.load32(addr.radar_task) & kTaskActiveBit) == 0u) return false;

    player_out = player;
    return true;
}

bool apply_smooth_aim(psprecomp::GuestMemory& memory, const Addresses& addr, float dyaw, float dpitch, bool host_invert_y) {
    std::uint32_t player = 0u;
    if (!player_in_control(memory, addr, player)) return false;
    if (dyaw == 0.0f && dpitch == 0.0f) return true;

    bool game_invert_y = false;
    const std::uint32_t pad_cfg = memory.load32(player + kPlayerPadConfigOffset);
    if (pad_cfg >= kRamStart && pad_cfg < kRamEnd) {
        game_invert_y = memory.load8(pad_cfg + kPadConfigInvertYOffset) != 0u;
    }
    if (host_invert_y ^ game_invert_y) dpitch = -dpitch;

    const float zoom = load_f32(memory, addr.zoom_factor);
    if (std::isfinite(zoom) && zoom > 1.0f && zoom <= 16.0f) {
        dyaw /= zoom;
        dpitch /= zoom;
    }

    float yaw = load_f32(memory, player + kPlayerYawOffset);
    float pitch = load_f32(memory, player + kPlayerPitchOffset);
    if (!std::isfinite(yaw) || !std::isfinite(pitch) || std::abs(pitch) > 1.6f || std::abs(yaw) > 64.0f) return false;

    yaw = wrap_angle(yaw + dyaw);
    pitch = std::clamp(pitch + dpitch, -kPitchLimit, kPitchLimit);
    store_f32(memory, player + kPlayerYawOffset, yaw);
    store_f32(memory, player + kPlayerPitchOffset, pitch);
    return true;
}

void apply_frame_rate(psprecomp::GuestMemory& memory, const Addresses& addr, int target_fps, float actual_fps) {
    if (addr.edition == Edition::Unknown) return;
    const std::uint32_t sys = memory.load32(addr.g_system);
    if (!valid_ptr(sys)) return;

    std::uint32_t player = 0u;
    const bool in_level = player_in_control(memory, addr, player) ||
                          (valid_ptr(memory.load32(addr.g_game_scene)));
    const std::uint32_t word = memory.load32(sys + 0x10u);
    const std::uint32_t interval = word & 0xFFFFu;

    if (target_fps > 30) {
        // True 60 FPS mode: unlock vblank interval = 1 and adapt ObjMgr timescale (30/actual_fps)
        // to the real measured flip rate so walk speed, weapon reload, and jump stay 1.0x even
        // if a mobile GPU dips below 60 Hz.
        const float eff_fps = std::clamp(actual_fps, 20.0f, 60.0f);
        if (interval == 2u || interval == 3u) {
            memory.store32(sys + 0x10u, (word & 0xFFFF0000u) | 1u);
        }
        memory.store32(sys + 0x0Cu, static_cast<std::uint32_t>(eff_fps + 0.5f));
        store_f32(memory, sys + 0x08u, eff_fps);
        if (addr.g_obj_mgr != 0u && memory.contains(addr.g_obj_mgr, 4u)) {
            const std::uint32_t mgr = memory.load32(addr.g_obj_mgr);
            if (valid_ptr(mgr) && memory.contains(mgr, 0x164u)) {
                const float dt = 30.0f / eff_fps;
                store_f32(memory, mgr + 0x158u, dt);             // timescale (0.5f at 60 FPS)
                store_f32(memory, mgr + 0x15Cu, eff_fps / 30.0f); // inv_timescale (2.0f at 60 FPS)
                store_f32(memory, mgr + 0x160u, dt * dt);         // timescale^2 (0.25f at 60 FPS, gravity/jump!)
            }
        }
    } else {
        // Original PSP pacing: 20 FPS (interval 3) in levels, 30 FPS (interval 2) in menus.
        const std::uint32_t orig_interval = in_level ? 3u : 2u;
        const std::uint32_t orig_fps = in_level ? 20u : 30u;
        if (interval == 1u) {
            memory.store32(sys + 0x10u, (word & 0xFFFF0000u) | orig_interval);
            memory.store32(sys + 0x0Cu, orig_fps);
            store_f32(memory, sys + 0x08u, static_cast<float>(orig_fps));
        }
        if (addr.g_obj_mgr != 0u && memory.contains(addr.g_obj_mgr, 4u)) {
            const std::uint32_t mgr = memory.load32(addr.g_obj_mgr);
            if (valid_ptr(mgr) && memory.contains(mgr, 0x164u)) {
                const float dt = 30.0f / static_cast<float>(orig_fps);
                store_f32(memory, mgr + 0x158u, dt);
                store_f32(memory, mgr + 0x15Cu, static_cast<float>(orig_fps) / 30.0f);
                store_f32(memory, mgr + 0x160u, dt * dt);
            }
        }
    }
}

bool patch_disable_multiplayer(psprecomp::GuestMemory& memory, const Addresses& addr) {
    // Title Disp::ModeSelect (Single Player vs Multiplayer):
    // Keep Multiplayer selectable in the menu, but when Confirm (Cross/Start, mask 0x0201)
    // is pressed while Multiplayer is highlighted (mode != 0), play the native Cancel/Denied
    // SE (0x1030) and stay on ModeSelect instead of entering Ad-Hoc Multiplayer.
    std::uint32_t confirm_va = 0u;
    std::uint32_t load_mode_va = 0u;
    if (addr.edition == Edition::Europe) {
        confirm_va = 0x0890A784u;
        load_mode_va = 0x0890A8E4u;
    } else if (addr.edition == Edition::Usa) {
        confirm_va = 0x0890A5ECu;
        load_mode_va = 0x0890A74Cu;
    } else {
        return false;
    }
    if (!memory.contains(confirm_va - 0x0Cu, 0x1A0u)) return false;
    // Verify exact known MIPS instructions before patching:
    //   confirm - 0x0C: andi  v0, v1, 0x0201        (0x30620201)
    //   confirm + 0x00: addiu a0, r0, 0x1042        (0x24041042)
    //   confirm + 0x08: addu  a1, r0, r0            (0x00002821)
    //   confirm + 0x14: lwc1  f2, 0(v0)             (0xC4420000)
    //   load_mode + 0x08: bne v0, r0, -0x50         (0x1440FFB0)
    if (memory.load32(confirm_va - 0x0Cu) != 0x30620201u ||
        memory.load32(confirm_va + 0x00u) != 0x24041042u ||
        memory.load32(confirm_va + 0x08u) != 0x00002821u ||
        memory.load32(confirm_va + 0x14u) != 0xC4420000u ||
        memory.load32(load_mode_va + 0x08u) != 0x1440FFB0u) {
        return false;
    }
    // Reuse already-relocated instructions so both EU and US work with zero hardcoded addresses.
    const std::uint32_t lui_mode = memory.load32(load_mode_va + 0x00u);
    const std::uint32_t lw_mode = memory.load32(load_mode_va + 0x04u);
    const std::uint32_t jal_play_se = memory.load32(confirm_va + 0x04u);
    const std::uint32_t lui_decide = memory.load32(confirm_va + 0x0Cu);
    const std::uint32_t addiu_decide = memory.load32(confirm_va + 0x10u);

    // Branch target when mode != 0 is load_mode_va + 0x20 (jal PlaySE; addu a1,r0,r0; b ModeSelectLoop).
    // From confirm_va + 0x08: ((load_mode_va + 0x20) - (confirm_va + 0x0C)) >> 2 == +93 (0x005D).
    memory.store32(confirm_va + 0x00u, lui_mode);      // lui   v0, hi(g_title_mode)
    memory.store32(confirm_va + 0x04u, lw_mode);       // lw    v0, lo(g_title_mode)(v0)
    memory.store32(confirm_va + 0x08u, 0x1440005Du);   // bne   v0, r0, load_mode_va + 0x20
    memory.store32(confirm_va + 0x0Cu, 0x24041030u);   // addiu a0, r0, 0x1030 (Cancel/Denied SE)
    memory.store32(confirm_va + 0x10u, 0x24041042u);   // addiu a0, r0, 0x1042 (Single Player Confirm SE)
    memory.store32(confirm_va + 0x14u, jal_play_se);   // jal   PlaySE
    memory.store32(confirm_va + 0x18u, 0x00002821u);   // addu  a1, r0, r0
    memory.store32(confirm_va + 0x1Cu, lui_decide);    // lui   v0, hi(TitleDecide)
    memory.store32(confirm_va + 0x20u, addiu_decide);  // addiu v0, v0, lo(TitleDecide)
    memory.store32(confirm_va + 0x24u, 0x8C430008u);   // lw    v1, 8(v0)  (TitleDecide.fn; 0(s0)=0, 4(s0)=-1 already set)
    memory.store32(confirm_va + 0x28u, 0xAE030008u);   // sw    v1, 8(s0)
    return true;
}

bool patch_game_select_cursor(psprecomp::GuestMemory& memory, const Addresses& addr) {
    // Title Disp::GameSelect (New Game / Load Game / Async Online):
    // Original sets cursor Y = (g_titleGameSelect == 0) ? 177.0f (0x43310000) : 197.0f (0x43450000).
    // Extend linearly so index 0 -> 177.0f, 1 -> 197.0f, 2 -> 217.0f (0x43590000), letting
    // Konami's real animated 3x3 dot cursor sit cleanly next to our 3rd Main Menu entry.
    std::uint32_t va = 0u;
    if (addr.edition == Edition::Europe) va = 0x0890AA6Cu;
    else if (addr.edition == Edition::Usa) va = 0x0890A8D4u;
    else return false;
    if (!memory.contains(va, 28u)) return false;
    if (memory.load32(va + 0x00u) != 0x14400004u ||  // bne   v0, r0, +4
        memory.load32(va + 0x04u) != 0x00000000u ||  // nop
        memory.load32(va + 0x08u) != 0x3C024331u ||  // lui   v0, 0x4331 (177.0f)
        memory.load32(va + 0x0Cu) != 0x10000003u ||  // b     +3
        memory.load32(va + 0x10u) != 0x4482A000u ||  // mtc1  v0, f20
        memory.load32(va + 0x14u) != 0x3C024345u ||  // lui   v0, 0x4345 (197.0f)
        memory.load32(va + 0x18u) != 0x4482A000u) {  // mtc1  v0, f20
        return false;
    }
    memory.store32(va + 0x00u, 0x00021900u);  // sll   v1, v0, 4       (idx * 16)
    memory.store32(va + 0x04u, 0x00021080u);  // sll   v0, v0, 2       (idx * 4)
    memory.store32(va + 0x08u, 0x00621021u);  // addu  v0, v1, v0      (idx * 20)
    memory.store32(va + 0x0Cu, 0x24424331u);  // addiu v0, v0, 0x4331  (0x4331 / 0x4345 / 0x4359)
    memory.store32(va + 0x10u, 0x00021400u);  // sll   v0, v0, 16
    memory.store32(va + 0x14u, 0x4482A000u);  // mtc1  v0, f20
    memory.store32(va + 0x18u, 0x00000000u);  // nop
    return true;
}

void set_dev_flags(psprecomp::GuestMemory& memory, const Addresses& addr,
                   bool sector_select, bool level_select, bool all_weapons) {
    if (addr.g_dev_flags == 0u || !memory.contains(addr.g_dev_flags, 4u)) return;
    memory.store8(addr.g_dev_flags + 0u, sector_select ? 1u : 0u);
    memory.store8(addr.g_dev_flags + 1u, level_select ? 1u : 0u);
    memory.store8(addr.g_dev_flags + 3u, all_weapons ? 1u : 0u);
}

void apply_debug_god_mode(psprecomp::GuestMemory& memory, const Addresses& addr) {
    if (addr.edition == Edition::Unknown) return;
    const std::uint32_t player = memory.load32(addr.g_players);
    if (!valid_ptr(player) || !memory.contains(player, 0x960u)) return;
    if (memory.load8(player + kPlayerDeadOffset) != 0u) return;
    const auto max_hp = static_cast<std::int16_t>(memory.load16(player + kPlayerMaxHealthOffset));
    if (max_hp > 0) store_f32(memory, player + kHealthOffset, static_cast<float>(max_hp));
}

void apply_debug_inf_ammo(psprecomp::GuestMemory& memory, const Addresses& addr) {
    if (addr.g_ammo_param_table == 0u || addr.g_ammo_reserve == 0u) return;
    const std::uint32_t table = memory.load32(addr.g_ammo_param_table);
    if (!valid_ptr(table) || !memory.contains(table, kAmmoGuns * kAmmoParamStride)) return;
    if (!memory.contains(addr.g_ammo_reserve, kAmmoGuns * 4u)) return;
    for (std::uint32_t gun = 0; gun < kAmmoGuns; ++gun) {
        const auto maximum = static_cast<std::int16_t>(memory.load16(table + gun * kAmmoParamStride + 8u));
        const std::uint32_t slot = addr.g_ammo_reserve + gun * 4u;
        if (maximum > 0 && static_cast<std::int32_t>(memory.load32(slot)) < maximum) {
            memory.store32(slot, static_cast<std::uint32_t>(maximum));
        }
    }
}

PlayerTelemetry read_telemetry(const psprecomp::GuestMemory& memory, const Addresses& addr) {
    PlayerTelemetry t;
    if (addr.edition == Edition::Unknown) return t;
    std::uint32_t player = 0u;
    t.in_control = player_in_control(memory, addr, player);
    if (!t.in_control) {
        player = memory.load32(addr.g_players);
    }
    if (valid_ptr(player) && memory.contains(player, 0x960u)) {
        float p[3];
        read_obj_pos(memory, player, p);
        t.x = p[0];
        t.y = p[1];
        t.z = p[2];
        t.yaw = load_f32(memory, player + kPlayerYawOffset);
        t.pitch = load_f32(memory, player + kPlayerPitchOffset);
        t.health = load_f32(memory, player + kHealthOffset);
        t.max_health = static_cast<std::int16_t>(memory.load16(player + kPlayerMaxHealthOffset));
    }
    const std::uint32_t scene = memory.load32(addr.g_game_scene);
    if (valid_ptr(scene) && memory.contains(scene, 0x100u)) {
        t.level_end = static_cast<int>(memory.load16(scene + kGameSceneLevelEndOffset));
    }
    for (const std::uint32_t obj : live_objects(memory, addr)) {
        if (memory.load8(obj + kObjKilledOffset) != 0u) continue;
        const std::uint32_t flags = memory.load32(obj + kObjFlagsOffset);
        if ((flags & kFlagCreature) != 0u && !is_player_obj(memory, addr, obj)) {
            if (load_f32(memory, obj + kHealthOffset) > 0.0f) ++t.enemies_alive;
        } else if ((flags & kFlagGimmick) != 0u) {
            ++t.gimmicks;
        }
    }
    return t;
}

bool aim_at_nearest_enemy(psprecomp::GuestMemory& memory, const Addresses& addr, float& out_dist) {
    out_dist = 0.0f;
    std::uint32_t player = 0u;
    if (!player_in_control(memory, addr, player)) return false;
    float pp[3];
    read_obj_pos(memory, player, pp);
    float best_d2 = 1e30f;
    float best_pos[3] = {0, 0, 0};
    bool found = false;
    for (const std::uint32_t obj : live_objects(memory, addr)) {
        if (memory.load8(obj + kObjKilledOffset) != 0u) continue;
        if ((memory.load32(obj + kObjFlagsOffset) & kFlagCreature) == 0u) continue;
        if (is_player_obj(memory, addr, obj)) continue;
        if (load_f32(memory, obj + kHealthOffset) <= 0.0f) continue;
        float ep[3];
        read_obj_pos(memory, obj, ep);
        const float dx = ep[0] - pp[0];
        const float dy = ep[1] - pp[1];
        const float dz = ep[2] - pp[2];
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < best_d2) {
            best_d2 = d2;
            best_pos[0] = ep[0];
            best_pos[1] = ep[1];
            best_pos[2] = ep[2];
            found = true;
        }
    }
    if (!found) return false;
    const float dx = best_pos[0] - pp[0];
    const float dy = best_pos[1] - pp[1];
    const float dz = best_pos[2] - pp[2];
    const float horiz = std::sqrt(dx * dx + dz * dz);
    out_dist = std::sqrt(best_d2);
    const float yaw = wrap_angle(std::atan2(dx, dz));
    const float pitch = std::clamp(-std::atan2(dy, std::max(horiz, 0.001f)), -kPitchLimit, kPitchLimit);
    store_f32(memory, player + kPlayerYawOffset, yaw);
    store_f32(memory, player + kPlayerPitchOffset, pitch);
    return true;
}

int debug_defeat_enemies(psprecomp::GuestMemory& memory, const Addresses& addr) {
    int defeated = 0;
    for (const std::uint32_t obj : live_objects(memory, addr)) {
        if (memory.load8(obj + kObjKilledOffset) != 0u) continue;
        if ((memory.load32(obj + kObjFlagsOffset) & kFlagCreature) == 0u) continue;
        if (is_player_obj(memory, addr, obj)) continue;
        if (load_f32(memory, obj + kHealthOffset) > 0.0f) {
            store_f32(memory, obj + kHealthOffset, 0.0f);
            ++defeated;
        }
    }
    return defeated;
}

bool debug_teleport_to_gimmick(psprecomp::GuestMemory& memory, const Addresses& addr, int index) {
    std::uint32_t player = 0u;
    if (!player_in_control(memory, addr, player)) return false;
    int seen = 0;
    for (const std::uint32_t obj : live_objects(memory, addr)) {
        if (memory.load8(obj + kObjKilledOffset) != 0u) continue;
        if ((memory.load32(obj + kObjFlagsOffset) & kFlagGimmick) == 0u) continue;
        if (seen++ != index) continue;
        float gp[3];
        read_obj_pos(memory, obj, gp);
        for (const std::uint32_t off : {kCreaturePosOffset, kCreaturePrevPosOffset,
                                        kCreatureFramePosOffset, kPlayerLastValidPosOffset}) {
            store_f32(memory, player + off + 0u, gp[0]);
            store_f32(memory, player + off + 4u, gp[1]);
            store_f32(memory, player + off + 8u, gp[2]);
        }
        return true;
    }
    return false;
}

bool debug_trigger_sector_clear(psprecomp::GuestMemory& memory, const Addresses& addr, bool final_ending) {
    if (addr.edition == Edition::Unknown || addr.g_game_scene == 0u) return false;
    const std::uint32_t scene = memory.load32(addr.g_game_scene);
    if (!valid_ptr(scene) || !memory.contains(scene, 0x100u)) return false;
    if (final_ending && addr.g_game_data != 0u && memory.contains(addr.g_game_data, 0x1A40u)) {
        // Mark the other two story sectors as already decoded (total = 2) and keep the current
        // sector undecoded so GameFlow_StateSectorClear recounts 2 -> 3 and launches ending.pmf + Staff Roll.
        const std::uint8_t cur_sector = memory.load8(addr.g_game_data + 0x198Fu);
        for (std::uint8_t s = 0; s < 8u; ++s) {
            memory.store8(addr.g_game_data + 0x199Eu + s, s == cur_sector ? 0u : 1u);
        }
        memory.store8(addr.g_game_data + 0x1990u, 2u);
    }
    // End reason 2 = Sector Clear (Boss Defeated) -> GameFlow_StateSectorClear.
    memory.store16(scene + kGameSceneLevelEndOffset, 2u);
    return true;
}

}  // namespace coded2k5
