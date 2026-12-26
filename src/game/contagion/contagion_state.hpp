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
};

/// Byte-verified edition detection for Coded Arms: Contagion (ULES-00718 EU / ULUS-10249 US).
Addresses detect_edition(const psprecomp::GuestMemory& memory);

/// Returns true when the player is actively in 3D gameplay (not in menus/movies).
bool player_in_control(const psprecomp::GuestMemory& memory, const Addresses& addr);

/// Applies Smooth Aim delta yaw/pitch in Contagion (or translates to camera control).
bool apply_smooth_aim(psprecomp::GuestMemory& memory, const Addresses& addr,
                      float dyaw, float dpitch, bool host_invert_y);

}  // namespace coded2k5::contagion
