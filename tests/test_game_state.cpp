#include "async_runtime.hpp"
#include "coded_arms.hpp"
#include "game_state.hpp"

#include "ge.hpp"
#include "psprecomp/runtime.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <vector>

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

    // Regression test for coplanar rotated Bezier floor/lava overlays (Coded Arms Sector 01: Base).
    // Two identical coplanar 4x4 div=13x13 Bezier patches (rotated 180 deg and 90 deg) crossing
    // close to the camera with reversed-Z GU_GEQUAL must never leak pixels of the bottom layer.
    {
        auto ge_cmd = [](std::uint32_t op, std::uint32_t data) { return (op << 24u) | (data & 0x00FFFFFFu); };
        auto ge_f = [&](std::uint32_t op, float v) {
            return ge_cmd(op, std::bit_cast<std::uint32_t>(v) >> 8u);
        };
        auto check_coplanar_rotation = [&](bool rotate_90) -> bool {
            psprecomp::GuestMemory gmem;
            pspweb::Ge ge(gmem);

            // Clear framebuffer (0x04000000) and depth buffer (0x04088000) to 0.
            std::uint8_t* vram = gmem.raw_pointer(0x04000000u, 0x120000u);
            if (!vram) return false;
            std::memset(vram, 0, 0x120000u);

            // Perspective camera looking down at floor y=0 with corners spanning w in [-12, +45].
            const float world[12] = {1, 0, 0,  0, 1, 0,  0, 0, 1,  0, 0, 0};
            const float view[12] = {
                0.8660254f, -0.25f, -0.4330127f,
                0.0f,        0.8660254f, -0.5f,
                0.5f,        0.4330127f, 0.75f,
                -4.0f,      -10.0f,     -22.0f,
            };
            const float proj[16] = {
                1.2f, 0, 0, 0,
                0, 2.1f, 0, 0,
                0, 0, -1.02f, -1.0f,
                0, 0, -2.02f, 0,
            };

            struct P { float x, y, z; };
            const P c00{-20.0f, 0.0f, -18.0f};
            const P c10{ 20.0f, 0.0f, -18.0f};
            const P c01{-20.0f, 0.0f,  22.0f};
            const P c11{ 20.0f, 0.0f,  22.0f};

            auto write_patch = [&](std::uint32_t va, std::uint32_t rgba, P p00, P p10, P p01, P p11) {
                const P grid4[16] = {
                    p00, p00, p10, p10,
                    p00, p00, p10, p10,
                    p01, p01, p11, p11,
                    p01, p01, p11, p11,
                };
                for (std::uint32_t i = 0; i < 16u; ++i) {
                    const std::uint32_t at = va + i * 16u;
                    gmem.store32(at + 0u, rgba);
                    gmem.store32(at + 4u, std::bit_cast<std::uint32_t>(grid4[i].x));
                    gmem.store32(at + 8u, std::bit_cast<std::uint32_t>(grid4[i].y));
                    gmem.store32(at + 12u, std::bit_cast<std::uint32_t>(grid4[i].z));
                }
            };

            constexpr std::uint32_t kLavaVa = 0x08A00000u;
            constexpr std::uint32_t kFloorVa = 0x08A00200u;
            constexpr std::uint32_t kListVa = 0x08A01000u;
            constexpr std::uint32_t kYellow = 0xFF00FFFFu;  // ABGR yellow (lava)
            constexpr std::uint32_t kBrown = 0xFF204080u;   // ABGR brown (floor)

            write_patch(kLavaVa, kYellow, c00, c10, c01, c11);
            if (rotate_90) {
                write_patch(kFloorVa, kBrown, c01, c00, c11, c10);  // 90 deg rotated
            } else {
                write_patch(kFloorVa, kBrown, c11, c01, c10, c00);  // 180 deg rotated
            }

            std::vector<std::uint32_t> dl;
            dl.push_back(ge_cmd(0x9Cu, 0x000000u));  // FBP = 0x04000000
            dl.push_back(ge_cmd(0x9Du, 512u));       // FBW = 512
            dl.push_back(ge_cmd(0x9Eu, 0x088000u));  // ZBP = 0x04088000
            dl.push_back(ge_cmd(0x9Fu, 512u));       // ZBW = 512
            dl.push_back(ge_cmd(0xD2u, 3u));         // PSM = 8888
            dl.push_back(ge_cmd(0xD4u, 0u));         // SCISSOR1 = (0,0)
            dl.push_back(ge_cmd(0xD5u, (271u << 10u) | 479u));
            dl.push_back(ge_cmd(0x4Cu, 0u));         // OFFSETX
            dl.push_back(ge_cmd(0x4Du, 0u));         // OFFSETY
            dl.push_back(ge_f(0x42u, 240.0f));       // XSCALE
            dl.push_back(ge_f(0x43u, -136.0f));      // YSCALE
            dl.push_back(ge_f(0x44u, -30495.0f));    // ZSCALE (Coded Arms reversed-Z)
            dl.push_back(ge_f(0x45u, 240.0f));       // XPOS
            dl.push_back(ge_f(0x46u, 136.0f));       // YPOS
            dl.push_back(ge_f(0x47u, 30505.0f));     // ZPOS
            dl.push_back(ge_cmd(0x50u, 1u));         // SHADE = smooth
            dl.push_back(ge_cmd(0x1Cu, 1u));         // ZTE = on
            dl.push_back(ge_cmd(0xDEu, 7u));         // ZTST = GU_GEQUAL
            dl.push_back(ge_cmd(0xE7u, 0u));         // ZMSK = write enabled
            dl.push_back(ge_cmd(0x1Eu, 0u));         // TEX = off
            dl.push_back(ge_cmd(0x21u, 0u));         // BLEND = off
            dl.push_back(ge_cmd(0x36u, (13u << 8u) | 13u));  // PSUB = 13x13
            dl.push_back(ge_cmd(0x38u, 0u));         // PFACE = 0
            dl.push_back(ge_cmd(0x3Au, 0u));
            for (float f : world) dl.push_back(ge_f(0x3Bu, f));
            dl.push_back(ge_cmd(0x3Cu, 0u));
            for (float f : view) dl.push_back(ge_f(0x3Du, f));
            dl.push_back(ge_cmd(0x3Eu, 0u));
            for (float f : proj) dl.push_back(ge_f(0x3Fu, f));
            dl.push_back(ge_cmd(0x12u, 0x00019Cu));  // VTYPE: color 8888 + float pos
            dl.push_back(ge_cmd(0x10u, (kLavaVa >> 8u) & 0x0F0000u));
            dl.push_back(ge_cmd(0x01u, kLavaVa & 0xFFFFFFu));
            dl.push_back(ge_cmd(0x05u, (4u << 8u) | 4u));  // BEZIER 4x4 (lava)
            dl.push_back(ge_cmd(0x10u, (kFloorVa >> 8u) & 0x0F0000u));
            dl.push_back(ge_cmd(0x01u, kFloorVa & 0xFFFFFFu));
            dl.push_back(ge_cmd(0x05u, (4u << 8u) | 4u));  // BEZIER 4x4 (coplanar floor)
            dl.push_back(ge_cmd(0x0Fu, 0u));         // FINISH
            dl.push_back(ge_cmd(0x0Cu, 0u));         // END

            for (std::size_t i = 0; i < dl.size(); ++i) {
                gmem.store32(kListVa + static_cast<std::uint32_t>(i * 4u), dl[i]);
            }
            ge.run_list(kListVa, 0u);

            int yellow_leaks = 0;
            int brown_pixels = 0;
            for (int y = 0; y < 272; ++y) {
                for (int x = 0; x < 480; ++x) {
                    const std::uint32_t px = gmem.load32(0x04000000u + static_cast<std::uint32_t>((y * 512 + x) * 4));
                    if (px == kYellow) ++yellow_leaks;
                    else if (px == kBrown) ++brown_pixels;
                }
            }
            if (brown_pixels < 10000 || yellow_leaks != 0) {
                std::cerr << "coplanar bezier (" << (rotate_90 ? "90deg" : "180deg")
                          << ") failed: brown=" << brown_pixels << " yellow_leaks=" << yellow_leaks << '\n';
                return false;
            }
            return true;
        };

        if (!check_coplanar_rotation(false) || !check_coplanar_rotation(true)) {
            return 1;
        }
    }

    std::cout << "game_state tests passed\n";
    return 0;
}
