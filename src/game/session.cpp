// Start sequence adapted from hell2k/bomb2k5 for Coded Arms (ULES-00124 / ULUS-10019).
#include "session.hpp"

#include "coded_arms.hpp"
#include "contagion/contagion.hpp"

#include "jit_engine.hpp"
#include "movie_decoder.hpp"
#include "region_jit.hpp"

#include "psprecomp/common.hpp"
#include "psprecomp/elf32.hpp"
#include "psprecomp/interpreter.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace coded2k5 {
namespace {

constexpr const char* kGuestPath = "disc0:/PSP_GAME/SYSDIR/BOOT.BIN";

// Coded Arms' movie player (EU 0x08922550) checks `frames_decoded_count > 0` before closing
// a finished movie (`state = 6`). With `movie_decoder == nullptr`, 0 frames are decoded and
// `readThread` spins forever at EOF on a black screen. Emitting a single black frame increments
// `frames_decoded_count` to 1 and immediately marks the decoder failed so `mpeg.cpp` drains
// the remaining ringbuffer packets and exits straight to the next screen in < 0.4s.
class SkipMovieDecoder final : public pspweb::MovieDecoder {
public:
    bool open() override {
        emitted_ = false;
        failed_ = false;
        return true;
    }
    void push(std::span<const std::uint8_t>, std::uint64_t, bool) override {}
    bool take(std::uint32_t, std::uint8_t* rgba, std::uint32_t stride) override {
        if (emitted_) {
            failed_ = true;
            return false;
        }
        emitted_ = true;
        failed_ = true;
        for (std::uint32_t y = 0; y < 272u; ++y) {
            std::memset(rgba + static_cast<std::size_t>(y) * stride * 4u, 0, 480u * 4u);
        }
        return true;
    }
    [[nodiscard]] bool failed() const override { return failed_; }
    void close() override {
        emitted_ = false;
        failed_ = false;
    }

private:
    bool emitted_ = false;
    bool failed_ = false;
};

std::unordered_map<std::uint32_t, std::pair<std::string, std::uint32_t>> g_imports;
GameTitle g_active_title = GameTitle::CodedArms;

void dispatch_import(psprecomp::Runtime& rt, psprecomp::AllegrexContext& ctx) {
    const auto it = g_imports.find(ctx.pc);
    if (it != g_imports.end()) {
        if (g_active_title == GameTitle::Contagion)
            contagion::call_system(rt, it->second.first, it->second.second, ctx);
        else
            call_system(rt, it->second.first, it->second.second, ctx);
    } else {
        rt.stop("unknown import stub at " + psprecomp::hex32(ctx.pc));
    }
}

}  // namespace

std::shared_ptr<pspweb::MovieDecoder> make_skip_movie_decoder() {
    return std::make_shared<SkipMovieDecoder>();
}

Session::Session(const Config& config)
    : runtime_(std::make_unique<psprecomp::Runtime>()),
      config_(config),
      smooth_aim_(config.smooth_aim),
      target_fps_(config.target_fps) {
    auto& rt = *runtime_;
    const auto path = config.disc / "PSP_GAME" / "SYSDIR" / "BOOT.BIN";
    if (!std::filesystem::is_regular_file(path))
        throw std::runtime_error("BOOT.BIN not found in " + config.disc.string());
    const auto elf = psprecomp::Elf32Image::from_file(path.string());
    const std::uint32_t base = psprecomp::kDefaultPspUserLoadBase;
    (void)elf.load_and_relocate(rt.memory(), base);
    const auto module = elf.find_module_info(rt.memory(), base);
    if (!module || (module->name != "Coded_Arms" && module->name != "CA2"))
        throw std::runtime_error("this is not the executable of Coded Arms or Coded Arms: Contagion");
    title_ = (module->name == "CA2") ? GameTitle::Contagion : GameTitle::CodedArms;
    g_active_title = title_;
    const auto imports = elf.scan_imports(rt.memory(), *module);

    if (title_ == GameTitle::Contagion) {
        contagion_addresses_ = contagion::detect_edition(rt.memory());
    } else {
        addresses_ = detect_edition(rt.memory());
        patch_disable_multiplayer(rt.memory(), addresses_);
        patch_game_select_cursor(rt.memory(), addresses_);
    }

    std::uint32_t start = ~0u;
    std::uint32_t end = 0;
    for (std::size_t i = 0; i < elf.segments().size(); ++i) {
        if (elf.segments()[i].type != 1) continue;
        const std::uint32_t at = elf.segment_runtime_address(i, base);
        start = std::min(start, at);
        end = std::max(end, at + elf.segments()[i].memory_size);
    }

    g_imports.clear();
    for (const auto& import : imports) {
        g_imports[import.stub_address] = {import.library, import.nid};
        rt.register_function(import.stub_address, &dispatch_import, import.library + ":" + psprecomp::hex32(import.nid));
    }
    pspvjit::reset_jit();
    set_jit(config.jit);

    std::filesystem::create_directories(config.memstick);
    kernel_ = std::make_unique<pspweb::Kernel>(rt);
    if (config.simulated_clock) kernel_->use_simulated_clock();
    kernel_->reserve(start, end - start, "module:" + module->name);
    kernel_->set_roots(config.disc, config.memstick);
    if (!config.manifest.empty() && !kernel_->enable_webfs(config.manifest.string(), "disc"))
        throw std::runtime_error("the list of the disc's files is missing");
    kernel_->add_main_module(*module, start, end - start);
    kernel_->install(imports);
#if defined(__EMSCRIPTEN__)
    if (config.skip_intro) kernel_->set_movie_decoder(make_skip_movie_decoder());
#else
    // Default to SkipMovieDecoder on native platforms until the host attaches a system H.264
    // decoder (or permanently when skip_intro is enabled), preventing 0-frame EOF deadlocks.
    kernel_->set_movie_decoder(make_skip_movie_decoder());
#endif
    if (title_ == GameTitle::Contagion) contagion::install(rt);
    else install_coded_arms(rt, config.system_language);
    async_ = std::make_unique<AsyncRuntime>(title_, config.memstick, addresses_, config.agent_nick);
    async_->install_hooks(rt);
    if (regionjit::available())
        regionjit::start(rt, {.code_start = start, .code_end = end, .background = config.jit_in_background});
    kernel_->boot(elf.runtime_entry(base), module->gp, kGuestPath);
}

void Session::set_jit(bool on) {
    translating_ = on && regionjit::available();
    pspvjit::set_jit_enabled(on && !translating_);
    psprecomp::set_runtime_missing_code_handler(translating_ ? &regionjit::run : &pspvjit::execute_jit_or_interpret);
}

bool Session::in_gameplay() const {
    if (title_ == GameTitle::Contagion) {
        return contagion::player_in_control(runtime_->memory(), contagion_addresses_);
    }
    std::uint32_t player = 0u;
    return player_in_control(runtime_->memory(), addresses_, player);
}

void Session::set_pad(const Pad& pad) {
    std::uint32_t buttons = pad.buttons;
    if (smooth_aim_ && (pad.aim_dx != 0.0f || pad.aim_dy != 0.0f)) {
        if (title_ == GameTitle::Contagion) {
            if (!contagion::apply_smooth_aim(runtime_->memory(), contagion_addresses_, pad.aim_dx, pad.aim_dy,
                                             pad.invert_y)) {
                constexpr float kDeadzone = 0.008f;
                const float dy = pad.invert_y ? -pad.aim_dy : pad.aim_dy;
                if (pad.aim_dx > kDeadzone) buttons |= pspweb::pad::kSquare;
                else if (pad.aim_dx < -kDeadzone) buttons |= pspweb::pad::kCircle;
                if (dy < -kDeadzone) buttons |= pspweb::pad::kTriangle;
                else if (dy > kDeadzone) buttons |= pspweb::pad::kCross;
            }
        } else {
            apply_smooth_aim(runtime_->memory(), addresses_, pad.aim_dx, pad.aim_dy, pad.invert_y);
        }
    }
    std::uint8_t analog_y = pad.y;
    if (async_) {
        buttons = async_->filter_pad(buttons, analog_y, runtime_->memory());
    }
    kernel_->set_pad(buttons, pad.x, analog_y);
}

bool Session::frame(double budget_ms) {
    if (title_ == GameTitle::CodedArms) {
        const bool gp = in_gameplay();
        if (gp && !was_in_gameplay_) {
            measured_fps_ = 60.0f;
            fps_warmup_frames_ = 12;
            flip_sample_us_ = 0;
        }
        was_in_gameplay_ = gp;
        apply_frame_rate(runtime_->memory(), addresses_, target_fps_, measured_fps_);
    }
    const bool alive = kernel_->frame(budget_ms);
    if (title_ == GameTitle::CodedArms && target_fps_ > 30) {
        const std::uint64_t flips = kernel_->display().flips;
        if (fps_warmup_frames_ > 0) {
            --fps_warmup_frames_;
            if (fps_warmup_frames_ == 0) {
                last_flips_ = flips;
                flip_sample_us_ = static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::microseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count());
            }
        } else {
            const std::uint64_t now_us = static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::steady_clock::now().time_since_epoch()).count());
            if (now_us >= flip_sample_us_ + 250'000u) {
                const float dt_sec = static_cast<float>(now_us - flip_sample_us_) * 1e-6f;
                const float instant = static_cast<float>(flips - last_flips_) / dt_sec;
                if (instant >= 15.0f && instant <= 65.0f) {
                    const float clamped = std::clamp(instant, 20.0f, 60.0f);
                    measured_fps_ = measured_fps_ * 0.4f + clamped * 0.6f;
                }
                flip_sample_us_ = now_us;
                last_flips_ = flips;
            }
        }
    }
    constexpr int kMoviePause = 30;
    const bool got_pic = (title_ == GameTitle::Contagion) ? contagion::take_movie_picture() : take_movie_picture();
    movie_left_ = got_pic ? kMoviePause : std::max(0, movie_left_ - 1);
    if (async_) {
        async_->tick(runtime_->memory(), in_gameplay(), in_movie());
    }
    if (translating_) regionjit::compile_pending();
    return alive;
}

Session::~Session() = default;

}  // namespace coded2k5
