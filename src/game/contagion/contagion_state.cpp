#include "contagion_state.hpp"

#include "psprecomp/runtime.hpp"

namespace coded2k5::contagion {

Addresses detect_edition(const psprecomp::GuestMemory& memory) {
    // ULES-00718 (Europe) entry point at 0x08804000 + 0x00375F10 = 0x08B79F10
    constexpr std::uint32_t kEuEntry = 0x08B79F10u;
    if (memory.contains(kEuEntry, 8u) && memory.load32(kEuEntry) != 0u) {
        return Addresses{
            .edition = Edition::ContagionEurope,
            .module_entry = kEuEntry,
        };
    }
    return Addresses{
        .edition = Edition::ContagionUsa,
        .module_entry = 0u,
    };
}

bool player_in_control(const psprecomp::GuestMemory&, const Addresses& addr) {
    return addr.edition == Edition::ContagionEurope || addr.edition == Edition::ContagionUsa;
}

bool apply_smooth_aim(psprecomp::GuestMemory&, const Addresses&, float, float, bool) {
    // Camera direct-write hook will be populated once in-level camera addresses are verified.
    // Until then, returning false lets the host map aim deltas cleanly to Contagion's look buttons.
    return false;
}

}  // namespace coded2k5::contagion
