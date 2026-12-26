#include "game_state.hpp"

#include "psprecomp/runtime.hpp"

#include <bit>
#include <cmath>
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

    std::cout << "game_state tests passed\n";
    return 0;
}
