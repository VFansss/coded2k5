#include "contagion_state.hpp"

#include "psprecomp/runtime.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace coded2k5::contagion {
namespace {

constexpr float kTwoPi = 6.28318530718f;
constexpr float kPitchLimit = 1.3090f;  // +/- 75 degrees

bool valid_ptr(std::uint32_t p) {
    return p >= 0x08800000u && p < 0x0A000000u && (p & 3u) == 0u;
}

float load_f32(const psprecomp::GuestMemory& mem, std::uint32_t addr) {
    return std::bit_cast<float>(mem.load32(addr));
}

void store_f32(psprecomp::GuestMemory& mem, std::uint32_t addr, float v) {
    mem.store32(addr, std::bit_cast<std::uint32_t>(v));
}

}  // namespace

Addresses detect_edition(const psprecomp::GuestMemory& memory) {
    // ULES-00718 (Europe) entry point at 0x08804000 + 0x00375F10 = 0x08B79F10
    constexpr std::uint32_t kEuEntry = 0x08B79F10u;
    if (memory.contains(kEuEntry, 8u) && memory.load32(kEuEntry) != 0u) {
        return Addresses{
            .edition = Edition::ContagionEurope,
            .module_entry = kEuEntry,
            .g_player = 0x08C93B70u,
            .yaw_offset = 0x1F0u,
            .pitch_offset = 0x1F4u,
        };
    }
    return Addresses{
        .edition = Edition::ContagionUsa,
        .module_entry = 0u,
        .g_player = 0u,
        .yaw_offset = 0x1F0u,
        .pitch_offset = 0x1F4u,
    };
}

bool player_in_control(const psprecomp::GuestMemory& memory, const Addresses& addr) {
    if (addr.g_player == 0u || !memory.contains(addr.g_player, 4u)) return false;
    const std::uint32_t player = memory.load32(addr.g_player);
    if (!valid_ptr(player) || !memory.contains(player + addr.pitch_offset, 4u)) return false;
    const float yaw = load_f32(memory, player + addr.yaw_offset);
    const float pitch = load_f32(memory, player + addr.pitch_offset);
    return std::isfinite(yaw) && std::isfinite(pitch);
}

bool apply_smooth_aim(psprecomp::GuestMemory& memory, const Addresses& addr,
                      float dyaw, float dpitch, bool host_invert_y) {
    if (!player_in_control(memory, addr)) return false;
    const std::uint32_t player = memory.load32(addr.g_player);

    // Host convention: dyaw > 0 turns left, dpitch < 0 looks up.
    // Contagion convention: yaw decreases turning left, pitch increases looking up.
    float yaw = load_f32(memory, player + addr.yaw_offset) - dyaw;
    while (yaw > kTwoPi) yaw -= kTwoPi;
    while (yaw < -kTwoPi) yaw += kTwoPi;

    const float pitch_delta = host_invert_y ? dpitch : -dpitch;
    const float pitch = std::clamp(load_f32(memory, player + addr.pitch_offset) + pitch_delta,
                                   -kPitchLimit, kPitchLimit);

    store_f32(memory, player + addr.yaw_offset, yaw);
    store_f32(memory, player + addr.pitch_offset, pitch);
    return true;
}

}  // namespace coded2k5::contagion
