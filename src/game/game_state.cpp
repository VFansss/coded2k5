#include "game_state.hpp"

#include "psprecomp/runtime.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace coded2k5 {
namespace {

constexpr std::uint32_t kRamStart = 0x08800000u;
constexpr std::uint32_t kRamEnd = 0x09FF0000u;

// Player struct offsets (identical in ULES-00124 and ULUS-10019).
constexpr std::uint32_t kPlayerStateOffset = 0x70u;
constexpr std::uint32_t kPlayerInputOffOffset = 0x1A2u;
constexpr std::uint32_t kPlayerYawOffset = 0x51Cu;
constexpr std::uint32_t kPlayerPitchOffset = 0x524u;
constexpr std::uint32_t kPlayerPadConfigOffset = 0x870u;
constexpr std::uint32_t kPlayerDeadOffset = 0x95Du;
constexpr std::uint32_t kPadConfigInvertYOffset = 0x54u;

constexpr std::uint32_t kGameSceneLevelEndOffset = 0xE8u;
constexpr std::uint32_t kGameSceneInputOffOffset = 0xF5u;
constexpr std::uint32_t kTaskActiveBit = 0x10000u;

constexpr float kPi = 3.14159265358979323846f;
constexpr float kPitchLimit = 1.3090f;  // +/- 75 degrees

bool valid_ptr(std::uint32_t ptr) {
    return ptr >= kRamStart && ptr < kRamEnd && (ptr & 3u) == 0u;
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

    const float zoom = std::bit_cast<float>(memory.load32(addr.zoom_factor));
    if (std::isfinite(zoom) && zoom > 1.0f && zoom <= 16.0f) {
        dyaw /= zoom;
        dpitch /= zoom;
    }

    float yaw = std::bit_cast<float>(memory.load32(player + kPlayerYawOffset));
    float pitch = std::bit_cast<float>(memory.load32(player + kPlayerPitchOffset));
    if (!std::isfinite(yaw) || !std::isfinite(pitch) || std::abs(pitch) > 1.6f || std::abs(yaw) > 64.0f) return false;

    yaw = wrap_angle(yaw + dyaw);
    pitch = std::clamp(pitch + dpitch, -kPitchLimit, kPitchLimit);
    memory.store32(player + kPlayerYawOffset, std::bit_cast<std::uint32_t>(yaw));
    memory.store32(player + kPlayerPitchOffset, std::bit_cast<std::uint32_t>(pitch));
    return true;
}

void apply_frame_rate(psprecomp::GuestMemory& memory, const Addresses& addr, int target_fps) {
    if (addr.edition == Edition::Unknown || target_fps <= 30) return;
    const std::uint32_t sys = memory.load32(addr.g_system);
    if (!valid_ptr(sys)) return;
    // Menus and terminal run cleanly at 60 FPS (interval = 1). In-level gameplay uses per-frame
    // movement steps (20 FPS base), so we keep its logic interval authentic to avoid 3x speed,
    // while host presentation and smooth aim run at a full 60 Hz.
    std::uint32_t player = 0u;
    if (player_in_control(memory, addr, player)) return;
    const std::uint32_t word = memory.load32(sys + 0x10u);
    const std::uint32_t interval = word & 0xFFFFu;
    if (interval == 2u) {
        memory.store32(sys + 0x10u, (word & 0xFFFF0000u) | 1u);
        memory.store32(sys + 0x0Cu, 60u);
        memory.store32(sys + 0x08u, std::bit_cast<std::uint32_t>(60.0f));
    }
}

}  // namespace coded2k5
