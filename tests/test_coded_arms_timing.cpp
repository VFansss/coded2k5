// Comprehensive regression test suite for Coded Arms timing, frame-rate physics scaling,
// player-in-control gating, Smooth Aim, Multiplayer block patch, HLE timing guards,
// SkipMovieDecoder EOF contract, and Settings persistence.
// Runs without game data on every CI target.
#include "coded_arms.hpp"
#include "game_state.hpp"
#include "movie_decoder.hpp"
#include "session.hpp"
#include "../app/settings.hpp"

#include "psprecomp/runtime.hpp"

#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void expect(bool cond, const char* suite, const char* detail) {
    if (!cond) {
        std::cerr << "[FAIL] " << suite << ": " << detail << '\n';
        ++g_failures;
    }
}

void expect_near(float actual, float expected, float eps, const char* suite, const char* detail) {
    if (!std::isfinite(actual) || std::abs(actual - expected) > eps) {
        std::cerr << "[FAIL] " << suite << ": " << detail
                  << " (actual=" << actual << ", expected=" << expected << ", eps=" << eps << ")\n";
        ++g_failures;
    }
}

float load_f32(const psprecomp::GuestMemory& mem, std::uint32_t va) {
    return std::bit_cast<float>(mem.load32(va));
}

void store_f32(psprecomp::GuestMemory& mem, std::uint32_t va, float v) {
    mem.store32(va, std::bit_cast<std::uint32_t>(v));
}

// Populates System_SetFrameInterval signature for EU or US.
void write_edition_sig(psprecomp::GuestMemory& mem, bool eu) {
    const std::uint32_t va = eu ? 0x08879FF8u : 0x08879E60u;
    mem.store32(va + 0u, 0x00051C00u);  // sll v1, a1, 16
    mem.store32(va + 4u, 0xA4850010u);  // sh  a1, 0x10(a0)
    mem.store32(va + 8u, 0x00031C03u);  // sra v1, v1, 16
}

struct MockLevelWorld {
    static constexpr std::uint32_t kPlayer = 0x09100000u;
    static constexpr std::uint32_t kSys = 0x09110000u;
    static constexpr std::uint32_t kScene = 0x09120000u;
    static constexpr std::uint32_t kMgr = 0x09130000u;
    static constexpr std::uint32_t kPadCfg = 0x09140000u;

    psprecomp::GuestMemory mem;
    coded2k5::Addresses addr;

    explicit MockLevelWorld(bool eu = true) {
        write_edition_sig(mem, eu);
        addr = coded2k5::detect_edition(mem);
        mem.store32(addr.g_players, kPlayer);
        mem.store32(addr.g_system, kSys);
        mem.store32(addr.g_game_scene, kScene);
        mem.store32(addr.g_obj_mgr, kMgr);
        mem.store32(kPlayer + 0x70u, addr.player_state_main);
        mem.store32(kPlayer + 0x870u, kPadCfg);
        mem.store8(kPlayer + 0x95Du, 0u);  // alive
        mem.store8(kPlayer + 0x1A2u, 0u);  // input on
        mem.store8(kPadCfg + 0x54u, 0u);   // game invert-Y off
        mem.store32(kSys + 0x10u, 3u);     // 20 FPS in-level, frozen mask = 0
        mem.store32(kSys + 0x0Cu, 20u);
        store_f32(mem, kSys + 0x08u, 20.0f);
        mem.store8(kScene + 0xF5u, 0u);    // scene input on
        mem.store16(kScene + 0xE8u, 0u);   // level_end = 0
        mem.store32(addr.radar_task, 0x00010000u);
        store_f32(mem, addr.zoom_factor, 1.0f);
        store_f32(mem, kPlayer + 0x51Cu, 0.0f);  // yaw
        store_f32(mem, kPlayer + 0x524u, 0.0f);  // pitch
    }
};

// Discrete jump kinematics matching Coded Arms' Creature_CollideFloor / gravity equation:
// each frame: y += vy * dt; vy -= g * dt^2  (where dt = ObjMgr+0x158, dt^2 = ObjMgr+0x160).
struct JumpMetrics {
    float max_height = 0.0f;
    float airtime_sec = 0.0f;
};

JumpMetrics simulate_coded_arms_jump(float fps, float dt, float dt_sq) {
    // Reference 30 Hz constants matching Coded Arms Sector 01 jump (max_dy ~ 30 units, ~1.0 s).
    constexpr float kJumpVel = 4.0f;
    constexpr float kGravity = 0.26f;
    float y = 0.0f;
    float vy = kJumpVel * dt;
    float max_y = 0.0f;
    int frames = 0;
    for (int f = 1; f <= 300; ++f) {
        y += vy;
        vy -= kGravity * dt_sq;
        if (y > max_y) max_y = y;
        if (y <= 0.0f) {
            frames = f;
            break;
        }
    }
    return JumpMetrics{.max_height = max_y, .airtime_sec = static_cast<float>(frames) / fps};
}

// ============================================================================
// Suite 1: Edition detection & EU/US offset consistency
// ============================================================================
class EditionAndOffsetsTests {
public:
    static void run() {
        const char* s = "EditionAndOffsets";
        psprecomp::GuestMemory empty;
        expect(coded2k5::detect_edition(empty).edition == coded2k5::Edition::Unknown, s, "empty RAM must be Unknown");

        psprecomp::GuestMemory eu_mem;
        write_edition_sig(eu_mem, true);
        const auto eu = coded2k5::detect_edition(eu_mem);

        psprecomp::GuestMemory us_mem;
        write_edition_sig(us_mem, false);
        const auto us = coded2k5::detect_edition(us_mem);

        expect(eu.edition == coded2k5::Edition::Europe, s, "EU detected");
        expect(us.edition == coded2k5::Edition::Usa, s, "US detected");

        // Verified EU-US deltas: .text +0x198, .bss +0xA880
        expect(eu.set_frame_interval - us.set_frame_interval == 0x198u, s, "set_frame_interval delta +0x198");
        expect(eu.player_state_main - us.player_state_main == 0x198u, s, "player_state_main delta +0x198");
        expect(eu.g_system - us.g_system == 0xA880u, s, "g_system delta +0xA880");
        expect(eu.g_players - us.g_players == 0xA880u, s, "g_players delta +0xA880");
        expect(eu.g_game_scene - us.g_game_scene == 0xA880u, s, "g_game_scene delta +0xA880");
        expect(eu.radar_task - us.radar_task == 0xA880u, s, "radar_task delta +0xA880");
        expect(eu.zoom_factor - us.zoom_factor == 0xA880u, s, "zoom_factor delta +0xA880");
        expect(eu.g_dev_flags - us.g_dev_flags == 0xA880u, s, "g_dev_flags delta +0xA880");
        expect(eu.g_obj_mgr - us.g_obj_mgr == 0xA880u, s, "g_obj_mgr delta +0xA880");
        expect(eu.g_ammo_reserve - us.g_ammo_reserve == 0xA880u, s, "g_ammo_reserve delta +0xA880");
        expect(eu.g_ammo_param_table - us.g_ammo_param_table == 0xA880u, s, "g_ammo_param_table delta +0xA880");
        expect(eu.g_game_data - us.g_game_data == 0xA880u, s, "g_game_data delta +0xA880");
    }
};

// ============================================================================
// Suite 2: Frame-rate pacing, ObjMgr timescale & physics invariants
// ============================================================================
class FrameRateAndPhysicsTimingTests {
public:
    static void run() {
        const char* s = "FrameRateAndPhysicsTiming";
        MockLevelWorld w(true);

        // Baseline original 20 FPS jump metrics
        coded2k5::apply_frame_rate(w.mem, w.addr, 30);
        const float orig_dt = load_f32(w.mem, MockLevelWorld::kMgr + 0x158u);
        const float orig_inv = load_f32(w.mem, MockLevelWorld::kMgr + 0x15Cu);
        const float orig_dt2 = load_f32(w.mem, MockLevelWorld::kMgr + 0x160u);
        expect_near(orig_dt, 1.5f, 1e-4f, s, "orig 20 FPS dt == 1.5");
        expect_near(orig_inv, 20.0f / 30.0f, 1e-4f, s, "orig 20 FPS inv_dt == 0.6667");
        expect_near(orig_dt2, 2.25f, 1e-4f, s, "orig 20 FPS dt^2 == 2.25");
        const auto base_jump = simulate_coded_arms_jump(20.0f, orig_dt, orig_dt2);
        const float base_walk_per_sec = 20.0f * (1.44f * orig_dt);  // 43.2 u/s

        // Upper 16 bits of g_system+0x10 hold the frozen/pause category mask: MUST survive every call!
        w.mem.store32(MockLevelWorld::kSys + 0x10u, 0x00020003u);  // mask=2, interval=3
        coded2k5::apply_frame_rate(w.mem, w.addr, 60, 60.0f);
        expect((w.mem.load32(MockLevelWorld::kSys + 0x10u) >> 16u) == 0x0002u, s, "frozen mask preserved on 60 FPS");
        expect((w.mem.load32(MockLevelWorld::kSys + 0x10u) & 0xFFFFu) == 1u, s, "interval promoted to 1");

        // Restore mask=0 and sweep real measured flip rates across [20, 60] FPS
        w.mem.store32(MockLevelWorld::kSys + 0x10u, 3u);
        const float rates[] = {20.0f, 24.0f, 30.0f, 40.0f, 45.0f, 50.0f, 60.0f};
        for (float fps : rates) {
            coded2k5::apply_frame_rate(w.mem, w.addr, 60, fps);
            const std::uint32_t interval = w.mem.load32(MockLevelWorld::kSys + 0x10u) & 0xFFFFu;
            const std::uint32_t int_fps = w.mem.load32(MockLevelWorld::kSys + 0x0Cu);
            const float flt_fps = load_f32(w.mem, MockLevelWorld::kSys + 0x08u);
            const float dt = load_f32(w.mem, MockLevelWorld::kMgr + 0x158u);
            const float inv = load_f32(w.mem, MockLevelWorld::kMgr + 0x15Cu);
            const float dt2 = load_f32(w.mem, MockLevelWorld::kMgr + 0x160u);

            expect(interval == 1u, s, "interval == 1 in 60 FPS mode");
            expect(int_fps == static_cast<std::uint32_t>(fps + 0.5f), s, "g_system+0x0C tracks actual_fps");
            expect_near(flt_fps, fps, 1e-4f, s, "g_system+0x08 tracks actual_fps");
            expect_near(dt * inv, 1.0f, 1e-4f, s, "dt * inv_dt == 1.0");
            expect_near(dt2, dt * dt, 1e-4f, s, "dt^2 == dt * dt (guards against 9x gravity regression)");

            // Walk speed per real second must stay 1.0x across every flip rate
            const float walk_per_sec = fps * (1.44f * dt);
            expect_near(walk_per_sec, base_walk_per_sec, 1e-3f, s, "walk speed per real second invariant");

            // Jump height AND airtime in real seconds must stay within discrete-step tolerance of 20 FPS
            const auto jump = simulate_coded_arms_jump(fps, dt, dt2);
            expect_near(jump.max_height, base_jump.max_height, base_jump.max_height * 0.08f,
                        s, "jump apex height invariant across FPS");
            expect_near(jump.airtime_sec, base_jump.airtime_sec, 0.08f,
                        s, "jump airtime duration invariant across FPS");

            // Reload duration in real seconds (base 45 ticks at 30 Hz = 1.50 s) must stay ~1.50 s
            const float reload_sec = std::ceil(45.0f * inv) / fps;
            expect_near(reload_sec, 1.50f, 0.06f, s, "reload duration invariant across FPS");
        }

        // Clamping of extreme actual_fps inputs (5 FPS -> 20 FPS, 120 FPS -> 60 FPS)
        coded2k5::apply_frame_rate(w.mem, w.addr, 60, 5.0f);
        expect_near(load_f32(w.mem, MockLevelWorld::kMgr + 0x158u), 1.5f, 1e-4f, s, "low FPS clamps to 20");
        coded2k5::apply_frame_rate(w.mem, w.addr, 60, 120.0f);
        expect_near(load_f32(w.mem, MockLevelWorld::kMgr + 0x158u), 0.5f, 1e-4f, s, "high FPS clamps to 60");

        // Repeated live toggling 60 <-> ORIG in-level leaves zero drift
        for (int i = 0; i < 10; ++i) {
            coded2k5::apply_frame_rate(w.mem, w.addr, 60, 60.0f);
            expect((w.mem.load32(MockLevelWorld::kSys + 0x10u) & 0xFFFFu) == 1u, s, "toggle to 60 sets interval 1");
            expect_near(load_f32(w.mem, MockLevelWorld::kMgr + 0x158u), 0.5f, 1e-4f, s, "toggle to 60 dt=0.5");
            coded2k5::apply_frame_rate(w.mem, w.addr, 30);
            expect((w.mem.load32(MockLevelWorld::kSys + 0x10u) & 0xFFFFu) == 3u, s, "toggle to ORIG sets interval 3");
            expect(w.mem.load32(MockLevelWorld::kSys + 0x0Cu) == 20u, s, "toggle to ORIG sets 20 FPS");
            expect_near(load_f32(w.mem, MockLevelWorld::kMgr + 0x158u), 1.5f, 1e-4f, s, "toggle to ORIG dt=1.5");
            expect_near(load_f32(w.mem, MockLevelWorld::kMgr + 0x160u), 2.25f, 1e-4f, s, "toggle to ORIG dt^2=2.25");
        }

        // Menu mode (!in_level): Original restores interval 2 / 30 FPS
        w.mem.store32(w.addr.g_game_scene, 0u);
        w.mem.store32(w.addr.g_players, 0u);
        w.mem.store32(MockLevelWorld::kSys + 0x10u, 2u);
        coded2k5::apply_frame_rate(w.mem, w.addr, 60, 60.0f);
        expect((w.mem.load32(MockLevelWorld::kSys + 0x10u) & 0xFFFFu) == 1u, s, "menu 60 promotion");
        coded2k5::apply_frame_rate(w.mem, w.addr, 30);
        expect((w.mem.load32(MockLevelWorld::kSys + 0x10u) & 0xFFFFu) == 2u, s, "menu ORIG restores interval 2");
        expect(w.mem.load32(MockLevelWorld::kSys + 0x0Cu) == 30u, s, "menu ORIG restores 30 FPS");

        // Null / invalid pointer safety
        w.mem.store32(w.addr.g_obj_mgr, 0u);
        coded2k5::apply_frame_rate(w.mem, w.addr, 60, 60.0f);  // must not crash
        w.mem.store32(w.addr.g_system, 0u);
        coded2k5::apply_frame_rate(w.mem, w.addr, 60, 60.0f);  // must not crash
    }
};

// ============================================================================
// Suite 3: player_in_control gating & Smooth Aim invariants
// ============================================================================
class PlayerControlAndSmoothAimTests {
public:
    static void run() {
        const char* s = "PlayerControlAndSmoothAim";
        MockLevelWorld w(true);
        std::uint32_t pl = 0u;
        expect(coded2k5::player_in_control(w.mem, w.addr, pl) && pl == MockLevelWorld::kPlayer, s, "baseline in control");

        // Each single gate must disable control independently
        auto check_gate = [&](const char* name, auto break_fn, auto restore_fn) {
            break_fn();
            std::uint32_t out = 0xDEADBEEFu;
            expect(!coded2k5::player_in_control(w.mem, w.addr, out) && out == 0u, s, name);
            expect(!coded2k5::apply_smooth_aim(w.mem, w.addr, 0.2f, 0.1f, false), s, name);
            restore_fn();
            expect(coded2k5::player_in_control(w.mem, w.addr, out), s, "gate restored cleanly");
        };

        check_gate("bad player state",
                   [&] { w.mem.store32(MockLevelWorld::kPlayer + 0x70u, 0x08890000u); },
                   [&] { w.mem.store32(MockLevelWorld::kPlayer + 0x70u, w.addr.player_state_main); });
        check_gate("player dead flag",
                   [&] { w.mem.store8(MockLevelWorld::kPlayer + 0x95Du, 1u); },
                   [&] { w.mem.store8(MockLevelWorld::kPlayer + 0x95Du, 0u); });
        check_gate("player input off",
                   [&] { w.mem.store8(MockLevelWorld::kPlayer + 0x1A2u, 1u); },
                   [&] { w.mem.store8(MockLevelWorld::kPlayer + 0x1A2u, 0u); });
        check_gate("sys frozen mask (pause)",
                   [&] { w.mem.store32(MockLevelWorld::kSys + 0x10u, 0x00020003u); },
                   [&] { w.mem.store32(MockLevelWorld::kSys + 0x10u, 0x00000003u); });
        check_gate("scene input off",
                   [&] { w.mem.store8(MockLevelWorld::kScene + 0xF5u, 1u); },
                   [&] { w.mem.store8(MockLevelWorld::kScene + 0xF5u, 0u); });
        check_gate("scene level_end set",
                   [&] { w.mem.store16(MockLevelWorld::kScene + 0xE8u, 2u); },
                   [&] { w.mem.store16(MockLevelWorld::kScene + 0xE8u, 0u); });
        check_gate("radar task inactive",
                   [&] { w.mem.store32(w.addr.radar_task, 0u); },
                   [&] { w.mem.store32(w.addr.radar_task, 0x00010000u); });

        // Yaw wrapping across +/- PI without drift
        constexpr float kPi = 3.14159265358979323846f;
        store_f32(w.mem, MockLevelWorld::kPlayer + 0x51Cu, 3.0f);
        expect(coded2k5::apply_smooth_aim(w.mem, w.addr, 0.5f, 0.0f, false), s, "yaw wrap +pi");
        expect_near(load_f32(w.mem, MockLevelWorld::kPlayer + 0x51Cu), 3.5f - 2.0f * kPi, 1e-4f, s, "yaw wrapped negative");

        // Pitch clamp at +/- 1.3090 rad
        expect(coded2k5::apply_smooth_aim(w.mem, w.addr, 0.0f, 5.0f, false), s, "pitch clamp +");
        expect_near(load_f32(w.mem, MockLevelWorld::kPlayer + 0x524u), 1.3090f, 1e-4f, s, "pitch +1.3090");
        expect(coded2k5::apply_smooth_aim(w.mem, w.addr, 0.0f, -10.0f, false), s, "pitch clamp -");
        expect_near(load_f32(w.mem, MockLevelWorld::kPlayer + 0x524u), -1.3090f, 1e-4f, s, "pitch -1.3090");

        // host_invert_y XOR game_invert_y truth table (all 4 combinations)
        for (int host_inv = 0; host_inv <= 1; ++host_inv) {
            for (int game_inv = 0; game_inv <= 1; ++game_inv) {
                store_f32(w.mem, MockLevelWorld::kPlayer + 0x524u, 0.0f);
                w.mem.store8(MockLevelWorld::kPadCfg + 0x54u, static_cast<std::uint8_t>(game_inv));
                expect(coded2k5::apply_smooth_aim(w.mem, w.addr, 0.0f, 0.25f, host_inv != 0), s, "invert XOR");
                const float expected = ((host_inv ^ game_inv) != 0) ? -0.25f : 0.25f;
                expect_near(load_f32(w.mem, MockLevelWorld::kPlayer + 0x524u), expected, 1e-4f, s, "invert XOR pitch");
            }
        }
        w.mem.store8(MockLevelWorld::kPadCfg + 0x54u, 0u);

        // Visor zoom scaling & invalid zoom ignored
        store_f32(w.mem, MockLevelWorld::kPlayer + 0x51Cu, 0.0f);
        store_f32(w.mem, w.addr.zoom_factor, 4.0f);
        expect(coded2k5::apply_smooth_aim(w.mem, w.addr, 0.8f, 0.0f, false), s, "4x zoom");
        expect_near(load_f32(w.mem, MockLevelWorld::kPlayer + 0x51Cu), 0.2f, 1e-4f, s, "4x zoom divides delta by 4");
        store_f32(w.mem, w.addr.zoom_factor, 0.0f);
        expect(coded2k5::apply_smooth_aim(w.mem, w.addr, 0.2f, 0.0f, false), s, "0 zoom ignored safely");
        expect_near(load_f32(w.mem, MockLevelWorld::kPlayer + 0x51Cu), 0.4f, 1e-4f, s, "0 zoom uses 1x");

        // NaN yaw in guest RAM rejected without overwriting
        store_f32(w.mem, MockLevelWorld::kPlayer + 0x51Cu, std::numeric_limits<float>::quiet_NaN());
        expect(!coded2k5::apply_smooth_aim(w.mem, w.addr, 0.1f, 0.1f, false), s, "NaN yaw rejected");
    }
};

// ============================================================================
// Suite 4: Byte-verified Multiplayer block patch (EU + US + negative safety)
// ============================================================================
class MultiplayerPatchTests {
public:
    static void test_edition(bool eu) {
        const char* s = eu ? "MultiplayerPatch(EU)" : "MultiplayerPatch(US)";
        psprecomp::GuestMemory mem;
        write_edition_sig(mem, eu);
        const auto addr = coded2k5::detect_edition(mem);
        const std::uint32_t confirm_va = eu ? 0x0890A784u : 0x0890A5ECu;
        const std::uint32_t load_mode_va = eu ? 0x0890A8E4u : 0x0890A74Cu;

        auto populate = [&] {
            mem.store32(confirm_va - 0x0Cu, 0x30620201u);  // andi v0, v1, 0x0201
            mem.store32(confirm_va + 0x00u, 0x24041042u);  // addiu a0, r0, 0x1042
            mem.store32(confirm_va + 0x04u, 0x0E23DF5Cu);  // jal PlaySE
            mem.store32(confirm_va + 0x08u, 0x00002821u);  // addu a1, r0, r0
            mem.store32(confirm_va + 0x0Cu, 0x3C0208A6u);
            mem.store32(confirm_va + 0x10u, 0x24423FE4u);
            mem.store32(confirm_va + 0x14u, 0xC4420000u);  // lwc1 f2, 0(v0)
            mem.store32(load_mode_va + 0x00u, 0x3C0209BFu);
            mem.store32(load_mode_va + 0x04u, 0x8C422B84u);
            mem.store32(load_mode_va + 0x08u, 0x1440FFB0u);  // bne v0, r0, -0x50
        };

        // Corrupting ANY checked word must refuse patching and leave confirm_va untouched
        const std::uint32_t checked[] = {
            confirm_va - 0x0Cu, confirm_va + 0x00u, confirm_va + 0x08u, confirm_va + 0x14u, load_mode_va + 0x08u
        };
        for (std::uint32_t bad : checked) {
            populate();
            const std::uint32_t orig = mem.load32(bad);
            mem.store32(bad, orig ^ 1u);
            expect(!coded2k5::patch_disable_multiplayer(mem, addr), s, "corrupted signature refused");
            expect(mem.load32(confirm_va + 0x00u) == (bad == confirm_va ? (orig ^ 1u) : 0x24041042u),
                   s, "failed patch leaves RAM unmodified");
        }

        // Valid signature patches cleanly and emits Cancel/Denied SE 0x1030 on mode != 0
        populate();
        expect(coded2k5::patch_disable_multiplayer(mem, addr), s, "valid signature patched");
        expect(mem.load32(confirm_va + 0x08u) == 0x1440005Du, s, "branch to PlaySE on mode != 0");
        expect(mem.load32(confirm_va + 0x0Cu) == 0x24041030u, s, "Cancel/Denied SE 0x1030 in delay slot");
        expect(mem.load32(confirm_va + 0x10u) == 0x24041042u, s, "Single Player Confirm SE 0x1042 preserved");
    }

    static void run() {
        test_edition(true);
        test_edition(false);
    }
};

// ============================================================================
// Suite 5: Coded Arms HLE runtime timing guards (language, clock, I/O, MPEG)
// ============================================================================
class CodedArmsHleTimingTests {
public:
    static void run() {
        const char* s = "CodedArmsHleTiming";
        psprecomp::Runtime rt;
        std::uint64_t fake_time_us = 1'000'000u;
        std::vector<std::uint32_t> delays;
        std::uint32_t io_read_calls = 0u;
        std::uint32_t fake_rb_avail = 0u;

        // Register minimal mock underlying PSP kernel imports that install_coded_arms/call_system invoke
        rt.register_hle("ThreadManForUser", 0x82BC5777u, [&](psprecomp::Runtime&, psprecomp::AllegrexContext& ctx) {
            ctx.set_gpr(2, static_cast<std::uint32_t>(fake_time_us & 0xFFFFFFFFu));
            ctx.set_gpr(3, static_cast<std::uint32_t>(fake_time_us >> 32u));
            ctx.pc = ctx.gpr[31];
        });
        rt.register_hle("ThreadManForUser", 0xCEADEB47u, [&](psprecomp::Runtime&, psprecomp::AllegrexContext& ctx) {
            delays.push_back(ctx.gpr[4]);
            ctx.set_gpr(2, 0u);
            ctx.pc = ctx.gpr[31];
        });
        rt.register_hle("IoFileMgrForUser", 0x6A638D83u, [&](psprecomp::Runtime&, psprecomp::AllegrexContext& ctx) {
            ++io_read_calls;
            ctx.set_gpr(2, ctx.gpr[6]);  // read full requested size
            ctx.pc = ctx.gpr[31];
        });
        rt.register_hle("sceMpeg", 0xB5F6DC87u, [&](psprecomp::Runtime&, psprecomp::AllegrexContext& ctx) {
            ctx.set_gpr(2, fake_rb_avail);
            ctx.pc = ctx.gpr[31];
        });
        rt.register_hle("sceMpeg", 0x0E3C2E9Du, [&](psprecomp::Runtime&, psprecomp::AllegrexContext& ctx) {
            ctx.set_gpr(2, 0u);
            ctx.pc = ctx.gpr[31];
        });

        coded2k5::install_coded_arms(rt, coded2k5::psp_language_from_code("it-IT"));

        // 1. Auto system language HLE (sceUtilityGetSystemParamInt & sceImposeGetLanguageMode)
        {
            psprecomp::AllegrexContext ctx{};
            ctx.set_gpr(4, 8u);            // PSP_SYSTEMPARAM_ID_INT_LANGUAGE
            ctx.set_gpr(5, 0x09200000u);
            ctx.set_gpr(31, 0x08810000u);
            rt.invoke_import("sceUtility", 0xA5DA2406u, ctx);
            expect(ctx.gpr[2] == 0u && rt.memory().load32(0x09200000u) == 5u, s, "sceUtility reports Italian (5)");

            ctx.set_gpr(4, 99u);  // unsupported param id
            rt.invoke_import("sceUtility", 0xA5DA2406u, ctx);
            expect(ctx.gpr[2] == 0x80110103u, s, "sceUtility rejects unknown param id");

            ctx.set_gpr(4, 0x09200004u);
            ctx.set_gpr(5, 0x09200008u);
            rt.invoke_import("sceImpose", 0x24FD7BCFu, ctx);
            expect(ctx.gpr[2] == 0u && rt.memory().load32(0x09200004u) == 5u && rt.memory().load32(0x09200008u) == 1u,
                   s, "sceImpose reports Italian (5) + Cross confirm (1)");
        }

        // 2. Clock spin-guard (sceKernelGetSystemTime): 8 rapid polls (< 50 us apart) yield 100 us
        delays.clear();
        for (int i = 0; i < 9; ++i) {
            psprecomp::AllegrexContext ctx{};
            ctx.set_gpr(4, 0x09200010u);
            ctx.set_gpr(31, 0x08810010u);
            rt.invoke_import("ThreadManForUser", 0xDB738F35u, ctx);
            fake_time_us += 10u;
        }
        expect(delays.size() == 1u && delays[0] == 100u, s, "tight sceKernelGetSystemTime loop triggers 100us yield");

        // 3. UMD read delay cap (sleep_before_read):
        //    - < 4096 bytes: zero sleep, reads immediately
        //    - >= 4096 bytes (e.g. 2 MB movie chunk): sleeps ONCE capped at <= 4000 us, then reads on resume
        delays.clear();
        io_read_calls = 0u;
        {
            psprecomp::AllegrexContext ctx{};
            ctx.pc = 0x08820000u;
            ctx.set_gpr(29, 0x09F00000u);  // sp
            ctx.set_gpr(4, 7u);            // fd
            ctx.set_gpr(5, 0x09300000u);   // buf
            ctx.set_gpr(6, 2048u);         // < 4096 bytes
            ctx.set_gpr(31, 0x08820100u);
            coded2k5::call_system(rt, "IoFileMgrForUser", 0x6A638D83u, ctx);
            expect(delays.empty() && io_read_calls == 1u, s, "small sceIoRead (<4KB) does not sleep");
        }
        {
            psprecomp::AllegrexContext ctx{};
            ctx.pc = 0x08820000u;
            ctx.set_gpr(29, 0x09F00000u);
            ctx.set_gpr(4, 7u);
            ctx.set_gpr(5, 0x09300000u);
            ctx.set_gpr(6, 2u * 1024u * 1024u);  // 2 MB movie chunk
            ctx.set_gpr(31, 0x08820100u);
            // First call suspends into sceKernelDelayThread(<= 4000 us) and sets pc back to stub
            coded2k5::call_system(rt, "IoFileMgrForUser", 0x6A638D83u, ctx);
            expect(delays.size() == 1u && delays[0] == 4000u, s, "large sceIoRead delay capped at 4000 us");
            expect(io_read_calls == 1u && ctx.pc == 0x08820000u, s, "stub re-invoked after delay");
            // Second call (resume) restores fd/ra and completes the read without sleeping again
            coded2k5::call_system(rt, "IoFileMgrForUser", 0x6A638D83u, ctx);
            expect(delays.size() == 1u && io_read_calls == 2u && ctx.pc == 0x08820100u,
                   s, "resumed sceIoRead completes without double-sleep");
        }

        // 4. sceMpegRingbufferAvailableSize: avail == 0 yields 500 us; avail > 0 does not yield
        delays.clear();
        {
            fake_rb_avail = 0u;
            psprecomp::AllegrexContext ctx{};
            ctx.pc = 0x08830000u;
            ctx.set_gpr(31, 0x08830100u);
            coded2k5::call_system(rt, "sceMpeg", 0xB5F6DC87u, ctx);
            expect(delays.size() == 1u && delays[0] == 500u && ctx.pc == 0x08830100u,
                   s, "full MPEG ringbuffer (avail=0) yields 500 us");

            fake_rb_avail = 64u;
            ctx.pc = 0x08830000u;
            ctx.set_gpr(31, 0x08830100u);
            coded2k5::call_system(rt, "sceMpeg", 0xB5F6DC87u, ctx);
            expect(delays.size() == 1u && ctx.gpr[2] == 64u, s, "non-full MPEG ringbuffer returns immediately");
        }

        // 5. take_movie_picture consumes flag atomically
        expect(!coded2k5::take_movie_picture(), s, "movie picture initially false");
        {
            psprecomp::AllegrexContext ctx{};
            ctx.set_gpr(31, 0x08830200u);
            coded2k5::call_system(rt, "sceMpeg", 0x0E3C2E9Du, ctx);
        }
        expect(coded2k5::take_movie_picture(), s, "movie picture set on sceMpegAvcDecode");
        expect(!coded2k5::take_movie_picture(), s, "movie picture cleared after consume");

        // 6. Memory Stick devctl + WLAN off + PRX module lifecycle
        {
            psprecomp::AllegrexContext ctx{};
            ctx.set_gpr(31, 0x08840000u);
            ctx.set_gpr(5, 0x02025801u);  // driver state
            ctx.set_gpr(8, 0x09200020u);
            rt.invoke_import("IoFileMgrForUser", 0x54F5FB11u, ctx);
            expect(ctx.gpr[2] == 0u && rt.memory().load32(0x09200020u) == 4u, s, "ms0 driver state ready (4)");

            rt.invoke_import("sceWlanDrv", 0xD7763699u, ctx);
            expect(ctx.gpr[2] == 0u, s, "WLAN switch reported off");
        }
    }
};

// ============================================================================
// Suite 6: SkipMovieDecoder EOF contract & Settings round-trip / override
// ============================================================================
class SkipMovieDecoderAndSettingsTests {
public:
    static void run() {
        const char* s = "SkipMovieDecoderAndSettings";

        // SkipMovieDecoder: must emit exactly 1 black RGBA frame (so Coded Arms' 0x08922550 sees
        // frames_decoded_count == 1 > 0), then immediately report failed() == true so ringbuffer drains.
        auto dec = coded2k5::make_skip_movie_decoder();
        expect(dec != nullptr, s, "make_skip_movie_decoder non-null");
        expect(dec->open() && !dec->failed(), s, "open resets failed=false");

        constexpr std::uint32_t kStride = 512u;
        constexpr std::size_t kBufBytes = static_cast<std::size_t>(kStride) * 272u * 4u + 64u;
        std::vector<std::uint8_t> rgba(kBufBytes, 0xA5u);

        expect(dec->take(0u, rgba.data(), kStride), s, "frame 0 succeeds (iNum=1)");
        expect(dec->failed(), s, "failed flips true right after frame 0 for fast ringbuffer drain");

        // Verify 480x272 area zeroed while trailing stride padding & guard bytes stay intact
        bool black_ok = true;
        for (std::uint32_t y = 0; y < 272u && black_ok; ++y) {
            for (std::uint32_t x = 0; x < 480u * 4u; ++x) {
                if (rgba[static_cast<std::size_t>(y) * kStride * 4u + x] != 0u) {
                    black_ok = false;
                    break;
                }
            }
        }
        expect(black_ok, s, "frame 0 writes clean black 480x272 RGBA");
        expect(rgba[static_cast<std::size_t>(kStride) * 272u * 4u] == 0xA5u, s, "no out-of-bounds write past buffer");
        expect(!dec->take(1u, rgba.data(), kStride) && dec->failed(), s, "frame 1 returns false");

        // Second movie (e.g. entry.pmf after opening.pmf) resets cleanly on close() + open()
        dec->close();
        expect(dec->open() && !dec->failed(), s, "second movie open resets state");
        expect(dec->take(0u, rgba.data(), kStride) && dec->failed(), s, "second movie emits 1 frame then fails");

        // Settings persistence, clamping, and non-sticky override (skip_intro 1 -> 0)
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto tmp_dir = std::filesystem::temp_directory_path() / ("coded2k5_test_" + std::to_string(stamp));
        const auto ini = tmp_dir / "settings.ini";
        struct Cleanup {
            std::filesystem::path dir;
            ~Cleanup() {
                std::error_code ec;
                std::filesystem::remove_all(dir, ec);
            }
        } cleanup{tmp_dir};

        coded2k5::Settings a;
        a.target_fps = 30;
        a.scale = 3;
        a.show_fps = true;
        a.fullscreen = true;
        a.skip_intro = true;
        a.smooth_aim = false;
        a.invert_y = true;
        a.aim_sensitivity = 2.25f;
        a.debug_mode = true;
        a.save(ini);

        coded2k5::Settings b;
        b.load(ini);
        expect(b.target_fps == 30 && b.scale == 3 && b.show_fps && b.fullscreen && b.skip_intro &&
                   !b.smooth_aim && b.invert_y && b.debug_mode,
               s, "settings save/load round-trip");
        expect_near(b.aim_sensitivity, 2.25f, 1e-4f, s, "aim_sensitivity round-trip");

        // Flip skip_intro back to false and verify it is NOT sticky
        b.skip_intro = false;
        b.target_fps = 60;
        b.scale = 0;
        b.debug_mode = false;
        b.save(ini);

        coded2k5::Settings c;
        c.load(ini);
        expect(!c.skip_intro && c.target_fps == 60 && c.scale == 0 && !c.debug_mode,
               s, "settings bidirectional override (skip_intro 1 -> 0 not sticky)");

        // Out-of-range values in settings.ini are clamped safely
        {
            std::ofstream out(ini, std::ios::trunc);
            out << "scale=99\naim_sensitivity=0.01\nframe_rate=20\n";
        }
        coded2k5::Settings clamped_low;
        clamped_low.load(ini);
        expect(clamped_low.scale == 4, s, "scale upper clamp to 4");
        expect_near(clamped_low.aim_sensitivity, 0.2f, 1e-4f, s, "aim_sensitivity lower clamp to 0.2");
        expect(clamped_low.target_fps == 60, s, "unknown frame_rate defaults to 60");
    }
};

}  // namespace

int main() {
    EditionAndOffsetsTests::run();
    FrameRateAndPhysicsTimingTests::run();
    PlayerControlAndSmoothAimTests::run();
    MultiplayerPatchTests::run();
    CodedArmsHleTimingTests::run();
    SkipMovieDecoderAndSettingsTests::run();

    if (g_failures != 0) {
        std::cerr << g_failures << " Coded Arms timing/logic test failure(s)\n";
        return 1;
    }
    std::cout << "coded_arms_timing tests passed (6 suites)\n";
    return 0;
}
