#pragma once

#include "kernel.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>

namespace psprecomp {
class Runtime;
}  // namespace psprecomp

namespace coded2k5 {

struct Pad {
    std::uint32_t buttons = 0;
    std::uint8_t x = 128;
    std::uint8_t y = 128;
    float aim_dx = 0.0f;  // smooth aim delta yaw (radians)
    float aim_dy = 0.0f;  // smooth aim delta pitch (radians)
};

class Session {
public:
    struct Config {
        std::filesystem::path disc;
        std::filesystem::path memstick;
        std::filesystem::path manifest;
        bool jit = true;
        bool jit_in_background = true;
        bool skip_intro = false;
        bool simulated_clock = false;
    };

    explicit Session(const Config& config);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    void set_pad(const Pad& pad);
    void set_jit(bool on);
    bool frame(double budget_ms);
    bool in_movie() const { return movie_left_ > 0; }

    psprecomp::Runtime& runtime() { return *runtime_; }
    pspweb::Kernel& kernel() { return *kernel_; }

private:
    std::unique_ptr<psprecomp::Runtime> runtime_;
    std::unique_ptr<pspweb::Kernel> kernel_;
    Config config_;
    bool translating_ = false;
    int movie_left_ = 0;
};

}  // namespace coded2k5
