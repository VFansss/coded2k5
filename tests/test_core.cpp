#include "kss_player.hpp"
#include "version.hpp"

#include <cstring>
#include <iostream>

int main() {
    const char* v = coded2k5::version();
    if (!v || std::strlen(v) == 0) {
        std::cerr << "empty version\n";
        return 1;
    }
    // Zero VAG block decodes to 28 zero samples
    std::uint8_t zero_block[16]{};
    std::int16_t out[28]{};
    double h1 = 0.0, h2 = 0.0;
    coded2k5::decode_vag_block(zero_block, out, h1, h2);
    for (int i = 0; i < 28; ++i) {
        if (out[i] != 0) {
            std::cerr << "expected 0 sample at " << i << '\n';
            return 1;
        }
    }
    std::cout << "core tests passed (" << v << ")\n";
    return 0;
}
