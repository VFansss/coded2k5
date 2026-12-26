#pragma once

#include "game_state.hpp"

#include <cstdint>

namespace psprecomp {
class GuestMemory;
}  // namespace psprecomp

namespace coded2k5::contagion {

struct Addresses {
    Edition edition = Edition::Unknown;
    std::uint32_t module_entry = 0;
    std::uint32_t g_player = 0;      // static pointer to active Player object (0 in menus)
    std::uint32_t yaw_offset = 0;    // float32 radians (+right, -left)
    std::uint32_t pitch_offset = 0;  // float32 radians (+up, -down)
};

/// Byte-verified edition detection for Coded Arms: Contagion (ULES-00718 EU / ULUS-10249 US).
Addresses detect_edition(const psprecomp::GuestMemory& memory);

/// Returns true when the player is actively in 3D gameplay (not in menus/movies).
bool player_in_control(const psprecomp::GuestMemory& memory, const Addresses& addr);

/// Applies Smooth Aim delta yaw/pitch directly to Contagion's UE2 player camera.
bool apply_smooth_aim(psprecomp::GuestMemory& memory, const Addresses& addr,
                      float dyaw, float dpitch, bool host_invert_y);

}  // namespace coded2k5::contagion
