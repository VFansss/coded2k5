#include "async_runtime.hpp"
#include "coded_arms.hpp"
#include "game_state.hpp"

#include "psprecomp/runtime.hpp"

#include <bit>
#include <cmath>
#include <filesystem>
#include <iostream>

int main() {
    psprecomp::GuestMemory mem;
    // Populate EU System_SetFrameInterval signature
    mem.store32(0x08879FF8u, 0x00051C00u);
    mem.store32(0x08879FFCu, 0xA4850010u);
    mem.store32(0x0887A000u, 0x00031C03u);

    const auto addr = coded2k5::detect_edition(mem);
    if (addr.edition != coded2k5::Edition::Europe) {
        std::cerr << "expected Europe edition\n";
        return 1;
    }

    // Set up mock player in control
    constexpr std::uint32_t kPlayer = 0x09100000u;
    constexpr std::uint32_t kSys = 0x09110000u;
    constexpr std::uint32_t kScene = 0x09120000u;
    mem.store32(addr.g_players, kPlayer);
    mem.store32(addr.g_system, kSys);
    mem.store32(addr.g_game_scene, kScene);
    mem.store32(kPlayer + 0x70u, addr.player_state_main);
    mem.store32(addr.radar_task, 0x00010000u);
    mem.store32(addr.zoom_factor, std::bit_cast<std::uint32_t>(2.0f));  // 2x visor zoom
    mem.store32(kPlayer + 0x51Cu, std::bit_cast<std::uint32_t>(0.5f));  // yaw
    mem.store32(kPlayer + 0x524u, std::bit_cast<std::uint32_t>(0.1f));  // pitch

    std::uint32_t player = 0;
    if (!coded2k5::player_in_control(mem, addr, player) || player != kPlayer) {
        std::cerr << "player should be in control\n";
        return 1;
    }

    // Apply smooth aim: with 2x zoom, +0.4 yaw -> +0.2, +0.2 pitch -> +0.1
    if (!coded2k5::apply_smooth_aim(mem, addr, 0.4f, 0.2f, false)) {
        std::cerr << "apply_smooth_aim failed\n";
        return 1;
    }
    const float yaw = std::bit_cast<float>(mem.load32(kPlayer + 0x51Cu));
    const float pitch = std::bit_cast<float>(mem.load32(kPlayer + 0x524u));
    if (std::abs(yaw - 0.7f) > 1e-4f || std::abs(pitch - 0.2f) > 1e-4f) {
        std::cerr << "unexpected angles: yaw=" << yaw << " pitch=" << pitch << '\n';
        return 1;
    }

    // Pitch clamp at +/- 1.309
    coded2k5::apply_smooth_aim(mem, addr, 0.0f, 10.0f, false);
    const float clamped = std::bit_cast<float>(mem.load32(kPlayer + 0x524u));
    if (std::abs(clamped - 1.3090f) > 1e-4f) {
        std::cerr << "pitch clamp failed: " << clamped << '\n';
        return 1;
    }

    // Menu 60 FPS interval promotion (when not in gameplay)
    mem.store8(kPlayer + 0x95Du, 1u);  // not in control
    mem.store32(kSys + 0x10u, 2u);     // 30 FPS menu
    coded2k5::apply_frame_rate(mem, addr, 60);
    if ((mem.load32(kSys + 0x10u) & 0xFFFFu) != 1u || mem.load32(kSys + 0x0Cu) != 60u) {
        std::cerr << "60 FPS menu promotion failed\n";
        return 1;
    }

    // Debug helpers: dev flags, god mode, telemetry, defeat enemies
    coded2k5::set_dev_flags(mem, addr, true, true, true);
    if (mem.load8(addr.g_dev_flags) != 1u || mem.load8(addr.g_dev_flags + 1u) != 1u || mem.load8(addr.g_dev_flags + 3u) != 1u) {
        std::cerr << "set_dev_flags failed\n";
        return 1;
    }
    mem.store8(kPlayer + 0x95Du, 0u);  // alive again
    mem.store16(kPlayer + 0x8DAu, 150u);
    mem.store32(kPlayer + 0x188u, std::bit_cast<std::uint32_t>(42.0f));
    coded2k5::apply_debug_god_mode(mem, addr);
    if (std::abs(std::bit_cast<float>(mem.load32(kPlayer + 0x188u)) - 150.0f) > 1e-3f) {
        std::cerr << "apply_debug_god_mode failed\n";
        return 1;
    }

    // Mock ObjMgr with 1 enemy + 1 gimmick
    constexpr std::uint32_t kMgr = 0x09130000u;
    constexpr std::uint32_t kEnemy = 0x09140000u;
    constexpr std::uint32_t kGimmick = 0x09150000u;
    mem.store32(addr.g_obj_mgr, kMgr);
    mem.store32(kMgr + 0xCCu, kEnemy);
    mem.store32(kEnemy + 0x84u, kGimmick);
    mem.store32(kEnemy + 0xA4u, 0x40u);  // creature
    mem.store32(kEnemy + 0x188u, std::bit_cast<std::uint32_t>(80.0f));
    mem.store32(kGimmick + 0xA4u, 0x200u);  // gimmick
    const auto tel = coded2k5::read_telemetry(mem, addr);
    if (!tel.in_control || tel.enemies_alive != 1 || tel.gimmicks != 1) {
        std::cerr << "read_telemetry failed\n";
        return 1;
    }
    if (coded2k5::debug_defeat_enemies(mem, addr) != 1 ||
        coded2k5::read_telemetry(mem, addr).enemies_alive != 0) {
        std::cerr << "debug_defeat_enemies failed\n";
        return 1;
    }

    // True 60 FPS in-level: updates g_system (interval=1, 60 FPS) and ObjMgr timescale (0.5, 2.0, 0.25)
    mem.store32(kSys + 0x10u, 3u);  // 20 FPS in-level
    coded2k5::apply_frame_rate(mem, addr, 60);
    if ((mem.load32(kSys + 0x10u) & 0xFFFFu) != 1u ||
        mem.load32(kSys + 0x0Cu) != 60u ||
        std::abs(std::bit_cast<float>(mem.load32(kMgr + 0x158u)) - 0.5f) > 1e-4f ||
        std::abs(std::bit_cast<float>(mem.load32(kMgr + 0x15Cu)) - 2.0f) > 1e-4f ||
        std::abs(std::bit_cast<float>(mem.load32(kMgr + 0x160u)) - 0.25f) > 1e-4f) {
        std::cerr << "in-level 60 FPS timescale failed\n";
        return 1;
    }
    // Adaptive 60 FPS timescale: if device runs at 30 Hz while targeting 60 FPS, timescale stays 1.0f (1.0x real speed)
    coded2k5::apply_frame_rate(mem, addr, 60, 30.0f);
    if ((mem.load32(kSys + 0x10u) & 0xFFFFu) != 1u ||
        std::abs(std::bit_cast<float>(mem.load32(kMgr + 0x158u)) - 1.0f) > 1e-4f ||
        std::abs(std::bit_cast<float>(mem.load32(kMgr + 0x15Cu)) - 1.0f) > 1e-4f) {
        std::cerr << "adaptive 60 FPS timescale failed\n";
        return 1;
    }

    // Live toggle back to original 20 FPS in-level
    coded2k5::apply_frame_rate(mem, addr, 30);
    if ((mem.load32(kSys + 0x10u) & 0xFFFFu) != 3u ||
        mem.load32(kSys + 0x0Cu) != 20u ||
        std::abs(std::bit_cast<float>(mem.load32(kMgr + 0x158u)) - 1.5f) > 1e-4f) {
        std::cerr << "live toggle back to original 20 FPS failed\n";
        return 1;
    }

    // Multiplayer entry block in Title Disp::ModeSelect (byte-verified EU patch)
    mem.store32(0x0890A778u, 0x30620201u);  // andi  v0, v1, 0x0201 (Confirm)
    mem.store32(0x0890A784u, 0x24041042u);  // addiu a0, r0, 0x1042
    mem.store32(0x0890A788u, 0x0E23DF5Cu);  // jal   PlaySE
    mem.store32(0x0890A78Cu, 0x00002821u);  // addu  a1, r0, r0
    mem.store32(0x0890A790u, 0x3C0208A6u);  // lui   v0, 0x08A6
    mem.store32(0x0890A794u, 0x24423FE4u);  // addiu v0, v0, 0x3FE4
    mem.store32(0x0890A798u, 0xC4420000u);  // lwc1  f2, 0(v0)
    mem.store32(0x0890A8E4u, 0x3C0209BFu);  // relocated lui v0, 0x09BF
    mem.store32(0x0890A8E8u, 0x8C422B84u);  // relocated lw  v0, 0x2B84(v0)
    mem.store32(0x0890A8ECu, 0x1440FFB0u);  // bne v0, r0, -0x50
    if (!coded2k5::patch_disable_multiplayer(mem, addr) ||
        mem.load32(0x0890A784u) != 0x3C0209BFu ||
        mem.load32(0x0890A788u) != 0x8C422B84u ||
        mem.load32(0x0890A78Cu) != 0x1440005Du ||
        mem.load32(0x0890A790u) != 0x24041030u ||
        mem.load32(0x0890A794u) != 0x24041042u ||
        mem.load32(0x0890A798u) != 0x0E23DF5Cu ||
        mem.load32(0x0890A7A8u) != 0x8C430008u ||
        mem.load32(0x0890A7ACu) != 0xAE030008u) {
        std::cerr << "patch_disable_multiplayer failed\n";
        return 1;
    }

    if (coded2k5::psp_language_from_code("it") != 5u ||
        coded2k5::psp_language_from_code("it-IT") != 5u ||
        coded2k5::psp_language_from_code("FR") != 2u ||
        coded2k5::psp_language_from_code("es-ES") != 3u ||
        coded2k5::psp_language_from_code("de-DE") != 4u ||
        coded2k5::psp_language_from_code("en-US") != 1u ||
        coded2k5::psp_language_from_code("xx") != 1u ||
        coded2k5::psp_language_from_code("") != 1u) {
        std::cerr << "psp_language_from_code failed\n";
        return 1;
    }

    // AsyncRuntime auto-syncs player echo nickname directly from g_gameOptions + 0x1C2 in Guest RAM.
    {
        const auto tmp_ms = std::filesystem::temp_directory_path() / "coded2k5_profile_nick_test";
        std::error_code ec;
        std::filesystem::remove_all(tmp_ms, ec);

        coded2k5::AsyncRuntime async(coded2k5::GameTitle::CodedArms, tmp_ms, addr);
        const std::string initial_nick = async.state().sidecar().agent_name;
        if (initial_nick.rfind("AGENT-", 0) != 0) {
            std::cerr << "expected default AGENT-XXXX before profile entry, got: " << initial_nick << '\n';
            return 1;
        }

        // Write placeholder "NewData" -> must be ignored.
        const std::uint32_t name_va = addr.g_game_options + 0x1C2u;
        const char placeholder[] = "NewData";
        for (std::size_t i = 0; i < sizeof(placeholder); ++i) {
            mem.store8(name_va + static_cast<std::uint32_t>(i), static_cast<std::uint8_t>(placeholder[i]));
        }
        for (int f = 0; f < 35; ++f) async.tick(mem, false, false);
        if (async.state().sidecar().agent_name != initial_nick) {
            std::cerr << "NewData placeholder should not overwrite agent_name\n";
            return 1;
        }

        // Write real in-game profile name -> must be adopted automatically and persisted to CODED_ASYNC.JSON.
        const char profile[] = "VFansss";
        for (std::size_t i = 0; i < sizeof(profile); ++i) {
            mem.store8(name_va + static_cast<std::uint32_t>(i), static_cast<std::uint8_t>(profile[i]));
        }
        for (int f = 0; f < 35; ++f) async.tick(mem, false, false);
        if (async.state().sidecar().agent_name != "VFansss") {
            std::cerr << "expected RAM profile name VFansss, got: " << async.state().sidecar().agent_name << '\n';
            return 1;
        }

        // Verify persisted sidecar reloads the adopted profile name on next boot.
        coded2k5::AsyncRuntime async_reload(coded2k5::GameTitle::CodedArms, tmp_ms, addr);
        if (async_reload.state().sidecar().agent_name != "VFansss") {
            std::cerr << "persisted profile name did not survive reload\n";
            return 1;
        }
        std::filesystem::remove_all(tmp_ms, ec);
    }

    std::cout << "game_state tests passed\n";
    return 0;
}
