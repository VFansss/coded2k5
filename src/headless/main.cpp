// Runs Coded Arms without a window: interpreter/JIT + software renderer, dumping PPM frames.
#include "session.hpp"
#include "version.hpp"

#include "jit_engine.hpp"
#include "movie_decoder.hpp"
#include "region_jit.hpp"

#include "psprecomp/common.hpp"
#include "psprecomp/runtime.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

constexpr std::uint32_t kWidth = 480;
constexpr std::uint32_t kHeight = 272;

using Clock = std::chrono::steady_clock;

struct Press {
    int start = 0;
    int end = 0;
    std::uint32_t buttons = 0;
};

struct Options {
    std::filesystem::path disc;
    std::filesystem::path memstick;
    std::filesystem::path dump;
    int frames = 600;
    int dump_every = 60;
    int seconds = 60;
    double budget_ms = 50;
    bool skip_intro = false;
    bool simulated_clock = false;
    bool jit = regionjit::available();
    std::vector<Press> presses;
};

double ms_since(Clock::time_point from) {
    return std::chrono::duration<double, std::milli>(Clock::now() - from).count();
}

bool parse_press(const std::string& spec, Press& out) {
    const auto p1 = spec.find(':');
    const auto p2 = p1 == std::string::npos ? std::string::npos : spec.find(':', p1 + 1);
    if (p1 == std::string::npos || p2 == std::string::npos) return false;
    out.start = std::stoi(spec.substr(0, p1));
    out.buttons = static_cast<std::uint32_t>(std::stoul(spec.substr(p1 + 1, p2 - p1 - 1), nullptr, 16));
    out.end = out.start + std::stoi(spec.substr(p2 + 1));
    return true;
}

bool parse(int argc, char** argv, Options& o) {
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string flag = argv[i];
        const std::string value = argv[i + 1];
        if (flag == "--disc") o.disc = value;
        else if (flag == "--ms") o.memstick = value;
        else if (flag == "--dump") o.dump = value;
        else if (flag == "--frames") o.frames = std::stoi(value);
        else if (flag == "--dump-every") o.dump_every = std::stoi(value);
        else if (flag == "--seconds") o.seconds = std::stoi(value);
        else if (flag == "--budget") o.budget_ms = std::stod(value);
        else if (flag == "--skip-intro") o.skip_intro = value != "0";
        else if (flag == "--simulated-clock") o.simulated_clock = value != "0";
        else if (flag == "--jit") o.jit = value != "0";
        else if (flag == "--press") {
            Press p;
            if (!parse_press(value, p)) return false;
            o.presses.push_back(p);
        } else {
            return false;
        }
    }
    return argc % 2 == 1 && !o.disc.empty() && !o.memstick.empty();
}

void write_ppm(const std::filesystem::path& path, const std::vector<std::uint8_t>& rgba) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << kWidth << ' ' << kHeight << "\n255\n";
    for (std::size_t i = 0; i < rgba.size(); i += 4) out.write(reinterpret_cast<const char*>(&rgba[i]), 3);
}

struct NullMovieDecoder final : pspweb::MovieDecoder {
    bool open() override { return true; }
    void push(std::span<const std::uint8_t>, std::uint64_t, bool) override {}
    bool take(std::uint32_t, std::uint8_t* rgba, std::uint32_t stride) override {
        for (std::uint32_t y = 0; y < 272; ++y) std::fill_n(rgba + y * stride * 4, 480 * 4, std::uint8_t{0x20});
        return true;
    }
    bool failed() const override { return false; }
    void close() override {}
};

int run(const Options& o) {
    coded2k5::Session session({
        .disc = o.disc,
        .memstick = o.memstick,
        .manifest = {},
        .jit = o.jit,
        .jit_in_background = false,
        .skip_intro = o.skip_intro,
        .simulated_clock = o.simulated_clock,
    });
    auto& rt = session.runtime();
    auto& kernel = session.kernel();
    if (!o.skip_intro) kernel.set_movie_decoder(std::make_shared<NullMovieDecoder>());

    static std::atomic<bool> finished{false};
    std::thread([&rt, limit = o.seconds] {
        std::this_thread::sleep_for(std::chrono::seconds(limit + 5));
        if (finished.load()) return;
        std::cerr << "[watchdog] a frame did not end: pc=" << psprecomp::hex32(psprecomp::runtime_dispatch_pc())
                  << " ra=" << psprecomp::hex32(rt.cpu().gpr[31]) << std::endl;
        std::_Exit(3);
    }).detach();

    std::vector<std::uint8_t> rgba(kWidth * kHeight * 4);
    const auto take_picture = [&](const std::filesystem::path& file) {
        kernel.ge_worker().call([&] { kernel.read_framebuffer(rgba.data()); });
        write_ppm(file, rgba);
    };

    static int loudest = 0;
    kernel.set_audio_sink([](const std::int16_t* samples, std::uint32_t frames) {
        for (std::uint32_t i = 0; i < frames * 2; ++i) {
            loudest = std::max(loudest, std::abs(static_cast<int>(samples[i])));
        }
    });

    const auto began = Clock::now();
    auto window = began;
    double worst = 0;
    int frame = 0;
    bool alive = true;
    while (alive && frame < o.frames && ms_since(began) < o.seconds * 1000.0) {
        coded2k5::Pad pad;
        for (const auto& p : o.presses) {
            if (frame >= p.start && frame < p.end) pad.buttons |= p.buttons;
        }
        session.set_pad(pad);
        const auto frame_began = Clock::now();
        alive = session.frame(o.budget_ms);
        worst = std::max(worst, ms_since(frame_began));
        ++frame;
        if (frame % 60 == 0) {
            const auto& ge = kernel.ge().stats();
            std::cout << "[frame " << frame << "] ms/frame=" << ms_since(window) / 60 << " worst=" << worst
                      << " lists=" << ge.lists << " tris=" << ge.triangles << " sprites=" << ge.sprites
                      << " fb=" << psprecomp::hex32(kernel.display().framebuffer)
                      << " flips=" << kernel.display().flips << " sound=" << std::exchange(loudest, 0) << std::endl;
            kernel.ge().reset_stats();
            window = Clock::now();
            worst = 0;
        }
        if (!o.dump.empty() && (!alive || frame == o.frames || (o.dump_every > 0 && frame % o.dump_every == 0))) {
            take_picture(o.dump.string() + "." + std::to_string(frame) + ".ppm");
        }
    }
    finished = true;
    std::cout << "[end] " << frame << " frames in " << ms_since(began) << " ms"
              << (alive ? "" : ", guest stopped: " + kernel.halt_reason()) << std::endl;
    kernel.dump_threads();
    return alive ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    std::cout << "coded2k5 " << coded2k5::version() << " headless" << std::endl;
    Options options;
    try {
        if (!parse(argc, argv, options)) {
            std::cerr << "usage: --disc <folder> --ms <folder> [--frames n] [--seconds n] [--dump prefix]"
                         " [--dump-every n] [--press frame:hex:length] [--budget ms] [--skip-intro 0|1] [--simulated-clock 0|1] [--jit 0|1]\n";
            return 2;
        }
        return run(options);
    } catch (const std::exception& e) {
        std::cerr << "fatal: " << e.what() << '\n';
        return 1;
    }
}
