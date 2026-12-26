#include "contagion/contagion_state.hpp"

#include "psprecomp/runtime.hpp"

#include <bit>
#include <cmath>
#include <iostream>

int main() {
    psprecomp::GuestMemory mem;

    // Populate ULES-00718 (Europe) entry point marker
    constexpr std::uint32_t kEuEntry = 0x08B79F10u;
    mem.store32(kEuEntry, 0x27BDFFE0u);
    const auto eu = coded2k5::contagion::detect_edition(mem);
    if (eu.edition != coded2k5::Edition::ContagionEurope || eu.module_entry != kEuEntry || eu.g_player == 0u) {
        std::cerr << "expected ContagionEurope edition with g_player\n";
        return 1;
    }

    // In menus g_player == 0 -> not in control
    mem.store32(eu.g_player, 0u);
    if (coded2k5::contagion::player_in_control(mem, eu)) {
        std::cerr << "expected player_in_control == false in menus\n";
        return 1;
    }

    // In 3D mission g_player points to active Player object
    constexpr std::uint32_t kPlayer = 0x09690DC0u;
    mem.store32(eu.g_player, kPlayer);
    mem.store32(kPlayer + eu.yaw_offset, std::bit_cast<std::uint32_t>(0.5f));
    mem.store32(kPlayer + eu.pitch_offset, std::bit_cast<std::uint32_t>(0.1f));
    if (!coded2k5::contagion::player_in_control(mem, eu)) {
        std::cerr << "expected player_in_control == true in 3D gameplay\n";
        return 1;
    }

    // Smooth Aim: +0.3 yaw (turn left -> yaw decreases), -0.2 pitch (look up -> pitch increases)
    if (!coded2k5::contagion::apply_smooth_aim(mem, eu, 0.3f, -0.2f, false)) {
        std::cerr << "apply_smooth_aim failed\n";
        return 1;
    }
    const float yaw = std::bit_cast<float>(mem.load32(kPlayer + eu.yaw_offset));
    const float pitch = std::bit_cast<float>(mem.load32(kPlayer + eu.pitch_offset));
    if (std::abs(yaw - 0.2f) > 1e-4f || std::abs(pitch - 0.3f) > 1e-4f) {
        std::cerr << "unexpected Contagion angles: yaw=" << yaw << " pitch=" << pitch << '\n';
        return 1;
    }

    // Pitch clamp at +/- 1.3090 rad
    coded2k5::contagion::apply_smooth_aim(mem, eu, 0.0f, -10.0f, false);
    const float clamped = std::bit_cast<float>(mem.load32(kPlayer + eu.pitch_offset));
    if (std::abs(clamped - 1.3090f) > 1e-4f) {
        std::cerr << "Contagion pitch clamp failed: " << clamped << '\n';
        return 1;
    }

    // Without EU entry marker, defaults to ContagionUsa
    mem.store32(kEuEntry, 0u);
    const auto us = coded2k5::contagion::detect_edition(mem);
    if (us.edition != coded2k5::Edition::ContagionUsa) {
        std::cerr << "expected ContagionUsa fallback\n";
        return 1;
    }

    std::cout << "contagion tests passed\n";
    return 0;
}
