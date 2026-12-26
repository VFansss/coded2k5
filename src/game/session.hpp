#pragma once

#include "async_runtime.hpp"
#include "contagion/contagion_state.hpp"
#include "game_state.hpp"
#include "kernel.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>

namespace psprecomp {
class Runtime;
}  // namespace psprecomp

namespace pspweb {
class MovieDecoder;
}  // namespace pspweb

namespace coded2k5 {

// 1-frame black movie decoder for Skip Intro and platforms without an H.264 decoder.
// Emits 1 frame (iNum = 1) so Coded Arms increments frames_decoded_count and exits EOF cleanly,
// then marks itself failed so the host drains all remaining ringbuffer packets immediately.
std::shared_ptr<pspweb::MovieDecoder> make_skip_movie_decoder();

struct Pad {
    std::uint32_t buttons = 0;
    std::uint8_t x = 128;
    std::uint8_t y = 128;
    float aim_dx = 0.0f;  // smooth aim delta yaw (radians, +left)
    float aim_dy = 0.0f;  // smooth aim delta pitch (radians, +down)
    bool invert_y = false;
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
        int target_fps = 60;  // 60 FPS preselected everywhere
        bool smooth_aim = true;
        std::uint32_t system_language = 1u;  // PSP_SYSTEMPARAM_LANGUAGE_* (1=English, 5=Italian, etc.)
        std::string agent_nick;              // Optional nickname for Async Online echoes
    };

    explicit Session(const Config& config);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    void set_pad(const Pad& pad);
    void set_jit(bool on);
    void set_target_fps(int fps) {
        if (target_fps_ != fps) {
            target_fps_ = fps;
            measured_fps_ = (fps > 30) ? 60.0f : 30.0f;
            fps_warmup_frames_ = 15;
            flip_sample_us_ = 0;
        }
    }
    void set_smooth_aim(bool on) { smooth_aim_ = on; }
    bool frame(double budget_ms);
    bool in_movie() const { return movie_left_ > 0; }
    bool in_gameplay() const;
    GameTitle title() const { return title_; }
    Edition edition() const {
        return title_ == GameTitle::Contagion ? contagion_addresses_.edition : addresses_.edition;
    }
    const Addresses& addresses() const { return addresses_; }
    const contagion::Addresses& contagion_addresses() const { return contagion_addresses_; }

    AsyncRuntime& async() { return *async_; }
    const AsyncRuntime& async() const { return *async_; }

    psprecomp::Runtime& runtime() { return *runtime_; }
    pspweb::Kernel& kernel() { return *kernel_; }

private:
    std::unique_ptr<psprecomp::Runtime> runtime_;
    std::unique_ptr<pspweb::Kernel> kernel_;
    std::unique_ptr<AsyncRuntime> async_;
    Config config_;
    GameTitle title_ = GameTitle::Unknown;
    Addresses addresses_;
    contagion::Addresses contagion_addresses_;
    bool translating_ = false;
    bool smooth_aim_ = true;
    int target_fps_ = 60;
    int movie_left_ = 0;
    bool was_in_gameplay_ = false;
    int fps_warmup_frames_ = 15;
    std::uint64_t last_flips_ = 0;
    std::uint64_t flip_sample_us_ = 0;
    float measured_fps_ = 60.0f;
};

}  // namespace coded2k5
