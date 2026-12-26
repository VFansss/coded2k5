#include "contagion/contagion_state.hpp"

#include "psprecomp/runtime.hpp"

#include <iostream>

int main() {
    psprecomp::GuestMemory mem;

    // Populate ULES-00718 (Europe) entry point marker
    constexpr std::uint32_t kEuEntry = 0x08B79F10u;
    mem.store32(kEuEntry, 0x27BDFFE0u);
    const auto eu = coded2k5::contagion::detect_edition(mem);
    if (eu.edition != coded2k5::Edition::ContagionEurope || eu.module_entry != kEuEntry) {
        std::cerr << "expected ContagionEurope edition\n";
        return 1;
    }
    if (!coded2k5::contagion::player_in_control(mem, eu)) {
        std::cerr << "expected player_in_control to succeed for ContagionEurope\n";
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
