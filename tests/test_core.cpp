#include "version.hpp"

#include <cstring>
#include <iostream>

int main() {
    const char* v = coded2k5::version();
    if (!v || std::strlen(v) == 0) {
        std::cerr << "empty version\n";
        return 1;
    }
    std::cout << "version ok: " << v << '\n';
    return 0;
}
