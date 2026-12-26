#pragma once

#include <cstdint>

namespace psprecomp {
class GuestMemory;
}  // namespace psprecomp

namespace coded2k5 {

enum class Edition {
    Unknown,
    Europe,  // ULES-00124
    Usa,     // ULUS-10019
};

struct Addresses {
    Edition edition = Edition::Unknown;
    std::uint32_t set_frame_interval = 0;
    std::uint32_t g_system = 0;
    std::uint32_t g_players = 0;
    std::uint32_t g_game_scene = 0;
    std::uint32_t player_state_main = 0;
    std::uint32_t radar_task = 0;
    std::uint32_t zoom_factor = 0;
};

Addresses detect_edition(const psprecomp::GuestMemory& memory);
bool player_in_control(const psprecomp::GuestMemory& memory, const Addresses& addr, std::uint32_t& player_out);
bool apply_smooth_aim(psprecomp::GuestMemory& memory, const Addresses& addr, float dyaw, float dpitch, bool host_invert_y);
void apply_frame_rate(psprecomp::GuestMemory& memory, const Addresses& addr, int target_fps);

}  // namespace coded2k5
