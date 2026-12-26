// Runs Coded Arms without a window: interpreter/JIT + software renderer, dumping PPM frames,
// with optional --debug (isolated ms0_debug saves) and --autoplay (headless level runner).
#include "coded_arms.hpp"
#include "game_state.hpp"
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

// PSP button masks
constexpr std::uint32_t kBtnStart = 0x0008u;
constexpr std::uint32_t kBtnUp = 0x0010u;
constexpr std::uint32_t kBtnRight = 0x0020u;
constexpr std::uint32_t kBtnDown = 0x0040u;
constexpr std::uint32_t kBtnLeft = 0x0080u;
constexpr std::uint32_t kBtnR = 0x0200u;
constexpr std::uint32_t kBtnTriangle = 0x1000u;
constexpr std::uint32_t kBtnCross = 0x4000u;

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
    std::string lang = "en";
    int frames = 600;
    int dump_every = 60;
    int seconds = 60;
    int target_fps = 60;
    double budget_ms = 50;
    bool skip_intro = false;
    bool simulated_clock = false;
    bool jit = true;
    bool debug = false;
    bool dev_flags = false;
    bool autoplay = false;
    bool jump_test = false;
    bool debug_clear = false;
    bool debug_ending = false;
    int target_sector = 0;
    int target_stage = 0;
    int target_level = 0;
    std::vector<Press> presses;
    std::vector<std::pair<int, std::string>> ram_dumps;
    int aim_start = 0;
    int aim_end = 0;
    float aim_dx = 0.0f;
    float aim_dy = 0.0f;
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
        else if (flag == "--lang") o.lang = value;
        else if (flag == "--frames") o.frames = std::stoi(value);
        else if (flag == "--dump-every") o.dump_every = std::stoi(value);
        else if (flag == "--seconds") o.seconds = std::stoi(value);
        else if (flag == "--fps") o.target_fps = std::stoi(value);
        else if (flag == "--budget") o.budget_ms = std::stod(value);
        else if (flag == "--skip-intro") o.skip_intro = value != "0";
        else if (flag == "--simulated-clock") o.simulated_clock = value != "0";
        else if (flag == "--jit") o.jit = value != "0";
        else if (flag == "--debug") o.debug = value != "0";
        else if (flag == "--dev-flags") o.dev_flags = value != "0";
        else if (flag == "--autoplay") o.autoplay = value != "0";
        else if (flag == "--jump-test") o.jump_test = value != "0";
        else if (flag == "--debug-clear") o.debug_clear = value != "0";
        else if (flag == "--debug-ending") o.debug_ending = value != "0";
        else if (flag == "--sector") o.target_sector = std::stoi(value);
        else if (flag == "--stage") o.target_stage = std::stoi(value);
        else if (flag == "--level") o.target_level = std::stoi(value);
        else if (flag == "--press") {
            Press p;
            if (!parse_press(value, p)) return false;
            o.presses.push_back(p);
        } else if (flag == "--dump-ram") {
            const auto sep = value.find(':');
            if (sep == std::string::npos) return false;
            o.ram_dumps.emplace_back(std::stoi(value.substr(0, sep)), value.substr(sep + 1));
        } else if (flag == "--aim-test") {
            // start:end:dx:dy
            const auto p1 = value.find(':');
            const auto p2 = p1 == std::string::npos ? std::string::npos : value.find(':', p1 + 1);
            const auto p3 = p2 == std::string::npos ? std::string::npos : value.find(':', p2 + 1);
            if (p3 == std::string::npos) return false;
            o.aim_start = std::stoi(value.substr(0, p1));
            o.aim_end = std::stoi(value.substr(p1 + 1, p2 - p1 - 1));
            o.aim_dx = std::stof(value.substr(p2 + 1, p3 - p2 - 1));
            o.aim_dy = std::stof(value.substr(p3 + 1));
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

// Simple deterministic headless autoplay driver:
// - Navigates boot -> Title -> New Game / Name Entry -> Terminal -> Sector/Stage/Level
// - Once in 3D gameplay, aims at the nearest enemy, fires, advances, and (with --debug-clear)
//   clears enemies + cycles gimmicks/portals to verify level completion & progression.
struct Autoplay {
    int gameplay_frames = 0;
    int levels_entered = 0;
    int levels_cleared = 0;
    int gimmick_cursor = 0;
    bool was_in_control = false;
    bool dev_applied = false;
    std::vector<Press> script;

    void init(const Options& o) {
        // Boot -> skip opening.pmf -> Press Start -> New Game -> skip entry.pmf
        script.push_back({450, 465, kBtnStart});   // skip opening.pmf
        script.push_back({620, 635, kBtnStart});   // Press Start on Title
        script.push_back({750, 765, kBtnCross});   // New Game
        script.push_back({900, 915, kBtnCross});   // Single Player / confirm
        script.push_back({1150, 1165, kBtnStart}); // skip entry.pmf
        // Name entry: type '0', move cursor to ENTER (UP wraps to bottom row, LEFT wraps to ENTER), confirm
        script.push_back({1350, 1360, kBtnCross}); // '0'
        script.push_back({1390, 1398, kBtnDown});  // row A
        script.push_back({1410, 1418, kBtnDown});  // row O
        script.push_back({1430, 1438, kBtnDown});  // row a
        script.push_back({1450, 1458, kBtnDown});  // row o
        script.push_back({1470, 1478, kBtnDown});  // bottom row (<--)
        script.push_back({1490, 1498, kBtnRight}); // -->
        script.push_back({1510, 1518, kBtnRight}); // SPACE
        script.push_back({1530, 1538, kBtnRight}); // DELETE
        script.push_back({1550, 1558, kBtnRight}); // ENTER
        script.push_back({1580, 1592, kBtnCross}); // press ENTER
        script.push_back({1630, 1640, kBtnLeft});  // move dialog cursor from NO to YES
        script.push_back({1660, 1672, kBtnCross}); // confirm YES -> Terminal
        // Terminal -> Start Battle
        int f = 1950;
        script.push_back({f, f + 12, kBtnCross});  // Start Battle
        f += 140;
        for (int i = 0; i < o.target_sector; ++i) {
            script.push_back({f, f + 10, kBtnR});
            f += 60;
        }
        for (int i = 0; i < o.target_stage; ++i) {
            script.push_back({f, f + 10, kBtnRight});
            f += 35;
        }
        for (int i = 0; i < o.target_level; ++i) {
            script.push_back({f, f + 10, kBtnUp});
            f += 35;
        }
        script.push_back({f, f + 14, kBtnCross});  // Jack In / Enter level
        f += 120;
        script.push_back({f, f + 14, kBtnCross});  // confirm if prompted
        // Dismiss tutorial popups if in Training (sector 0)
        for (int i = 0; i < 6; ++i) {
            f += 90;
            script.push_back({f, f + 12, kBtnCross});
        }
        // Back out of key config if tutorial opened it
        f += 90;
        script.push_back({f, f + 12, kBtnTriangle});
        f += 90;
        script.push_back({f, f + 12, kBtnTriangle});
        f += 90;
        script.push_back({f, f + 12, kBtnCross});
    }

    void tick(const Options& o, int frame, coded2k5::Session& session, coded2k5::Pad& pad) {
        auto& mem = session.runtime().memory();
        const auto& addr = session.addresses();
        if ((o.dev_flags || o.target_sector > 0 || o.target_stage > 0 || o.target_level > 0) &&
            !dev_applied && frame >= 1650) {
            coded2k5::set_dev_flags(mem, addr, true, true, true);
            dev_applied = true;
            std::cout << "[autoplay] Konami dev_flags enabled (sector/level select + all weapons)\n";
        }
        for (const auto& p : script) {
            if (frame >= p.start && frame < p.end) pad.buttons |= p.buttons;
        }

        const auto tel = coded2k5::read_telemetry(mem, addr);
        if (tel.in_control) {
            if (!was_in_control) {
                ++levels_entered;
                gameplay_frames = 0;
                gimmick_cursor = 0;
                std::cout << "[autoplay] entered 3D level #" << levels_entered
                          << " at frame " << frame << " pos=(" << tel.x << "," << tel.y << "," << tel.z
                          << ") enemies=" << tel.enemies_alive << " gimmicks=" << tel.gimmicks << std::endl;
            }
            was_in_control = true;
            ++gameplay_frames;

            if (o.debug) {
                coded2k5::apply_debug_god_mode(mem, addr);
                coded2k5::apply_debug_inf_ammo(mem, addr);
            }

            if (o.jump_test) {
                static float base_y = 0.0f;
                static float max_dy = 0.0f;
                if (gameplay_frames == 1) {
                    base_y = tel.y;
                    max_dy = 0.0f;
                }
                if (gameplay_frames >= 31 && gameplay_frames <= 45) pad.buttons |= 0x0100u;  // L = Jump
                const float dy = tel.y - base_y;
                if (dy > max_dy) max_dy = dy;
                if (gameplay_frames >= 28 && gameplay_frames <= 110 && (gameplay_frames % 3 == 0 || dy > 0.05f)) {
                    std::cout << "[jump] gf=" << gameplay_frames << " y=" << tel.y << " dy=" << dy
                              << " max_dy=" << max_dy << std::endl;
                }
                if (gameplay_frames == 29 || gameplay_frames == 34 || gameplay_frames == 42) {
                    std::uint32_t pl = 0;
                    if (coded2k5::player_in_control(mem, addr, pl)) {
                        if (const auto* ptr = mem.raw_pointer(pl, 0x960u)) {
                            const std::string p = "work/player_" + std::to_string(o.target_fps) + "_" +
                                                  std::to_string(gameplay_frames) + ".bin";
                            std::ofstream out(p, std::ios::binary);
                            out.write(reinterpret_cast<const char*>(ptr), 0x960);
                        }
                    }
                }
                return;
            }

            float dist = 0.0f;
            if (coded2k5::aim_at_nearest_enemy(mem, addr, dist)) {
                pad.buttons |= kBtnR;  // Fire weapon
                pad.y = (dist > 60.0f) ? 32u : 128u;  // Move forward toward enemy
            } else {
                pad.y = 40u;  // Advance forward
            }

            if (o.debug_ending && gameplay_frames == 90) {
                if (coded2k5::debug_trigger_sector_clear(mem, addr, true)) {
                    std::cout << "[autoplay] triggered Sector Clear -> Final Ending sequence at frame " << frame << std::endl;
                }
            } else if (o.debug_clear && gameplay_frames > 60 && gameplay_frames % 40 == 0) {
                const int defeated = coded2k5::debug_defeat_enemies(mem, addr);
                if (defeated > 0) {
                    std::cout << "[autoplay] debug-clear defeated " << defeated << " enemies\n";
                } else if (tel.gimmicks > 0) {
                    const int idx = gimmick_cursor++ % tel.gimmicks;
                    if (coded2k5::debug_teleport_to_gimmick(mem, addr, idx)) {
                        std::cout << "[autoplay] teleported to gimmick " << idx << "/" << tel.gimmicks << std::endl;
                    }
                }
            }
        } else {
            if (was_in_control && tel.level_end != 0) {
                ++levels_cleared;
                std::cout << "[autoplay] LEVEL CLEARED #" << levels_cleared
                          << " (level_end=" << tel.level_end << ") at frame " << frame << std::endl;
            }
            was_in_control = false;
            // Confirm gate / next-level / result / cutscene prompts (YES is LEFT + CROSS)
            if (levels_entered > 0) {
                const int phase = frame % 90;
                if (phase >= 10 && phase < 18) pad.buttons |= kBtnLeft;
                else if (phase >= 28 && phase < 36) pad.buttons |= kBtnCross;
                else if (phase >= 60 && phase < 68) pad.buttons |= kBtnStart;
            }
        }
    }
};

int run(const Options& o) {
    std::filesystem::path memstick = o.memstick;
    if (o.debug) {
        memstick = o.memstick.parent_path() / (o.memstick.filename().string() + "_debug");
        std::cout << "[debug] isolated save root: " << memstick.string() << std::endl;
    }

    coded2k5::Session session({
        .disc = o.disc,
        .memstick = memstick,
        .manifest = {},
        .jit = o.jit,
        .jit_in_background = false,
        .skip_intro = o.skip_intro,
        .simulated_clock = o.simulated_clock,
        .target_fps = o.target_fps,
        .system_language = coded2k5::psp_language_from_code(o.lang),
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
    std::vector<std::uint8_t> ov_rgba;
    const auto take_picture = [&](const std::filesystem::path& file) {
        kernel.ge_worker().call([&] { kernel.read_framebuffer(rgba.data()); });
        if (session.title() == coded2k5::GameTitle::CodedArms &&
            session.async().render_overlay(true, o.target_fps, ov_rgba) &&
            ov_rgba.size() == rgba.size()) {
            for (std::size_t i = 0; i < rgba.size(); i += 4u) {
                const int sa = ov_rgba[i + 3u];
                if (sa == 0) continue;
                const int inv = 255 - sa;
                rgba[i + 0u] = static_cast<std::uint8_t>((ov_rgba[i + 0u] * sa + rgba[i + 0u] * inv) / 255);
                rgba[i + 1u] = static_cast<std::uint8_t>((ov_rgba[i + 1u] * sa + rgba[i + 1u] * inv) / 255);
                rgba[i + 2u] = static_cast<std::uint8_t>((ov_rgba[i + 2u] * sa + rgba[i + 2u] * inv) / 255);
            }
        }
        write_ppm(file, rgba);
    };

    static int loudest = 0;
    kernel.set_audio_sink([](const std::int16_t* samples, std::uint32_t frames) {
        for (std::uint32_t i = 0; i < frames * 2; ++i) {
            loudest = std::max(loudest, std::abs(static_cast<int>(samples[i])));
        }
    });

    Autoplay bot;
    if (o.autoplay) bot.init(o);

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
        if (frame >= o.aim_start && frame < o.aim_end) {
            pad.aim_dx = o.aim_dx;
            pad.aim_dy = o.aim_dy;
        }
        if (o.autoplay) bot.tick(o, frame, session, pad);
        else if (o.dev_flags && frame == 600) {
            coded2k5::set_dev_flags(rt.memory(), session.addresses(), true, true, true);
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
                      << " flips=" << kernel.display().flips << " sound=" << std::exchange(loudest, 0);
            if (session.title() == coded2k5::GameTitle::CodedArms) {
                const auto tel = coded2k5::read_telemetry(rt.memory(), session.addresses());
                if (tel.in_control || tel.enemies_alive > 0) {
                    std::cout << " [3D in_ctrl=" << tel.in_control << " pos=(" << tel.x << "," << tel.y << "," << tel.z
                              << ") hp=" << tel.health << " enemies=" << tel.enemies_alive
                              << " gimmicks=" << tel.gimmicks << " end=" << tel.level_end << "]";
                }
            }
            std::cout << std::endl;
            kernel.ge().reset_stats();
            window = Clock::now();
            worst = 0;
        }
        for (const auto& [dump_frame, dump_path] : o.ram_dumps) {
            if (frame == dump_frame) {
                constexpr std::uint32_t kRamBase = 0x08800000u;
                constexpr std::uint32_t kRamSize = 0x01800000u;  // 24 MB user RAM
                if (const auto* ptr = rt.memory().raw_pointer(kRamBase, kRamSize)) {
                    std::ofstream out(dump_path, std::ios::binary);
                    out.write(reinterpret_cast<const char*>(ptr), kRamSize);
                    std::cout << "[ram-dump] wrote " << kRamSize << " bytes to " << dump_path << " at frame " << frame << std::endl;
                }
            }
        }
        if (!o.dump.empty() && (!alive || frame == o.frames || (o.dump_every > 0 && frame % o.dump_every == 0))) {
            take_picture(o.dump.string() + "." + std::to_string(frame) + ".ppm");
        }
    }
    finished = true;
    std::cout << "[end] " << frame << " frames in " << ms_since(began) << " ms"
              << (alive ? "" : ", guest stopped: " + kernel.halt_reason()) << std::endl;
    if (o.autoplay) {
        std::cout << "[autoplay] summary: levels_entered=" << bot.levels_entered
                  << " levels_cleared=" << bot.levels_cleared << std::endl;
    }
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
                         " [--dump-every n] [--press frame:hex:length] [--budget ms] [--skip-intro 0|1]"
                         " [--simulated-clock 0|1] [--jit 0|1] [--debug 0|1] [--dev-flags 0|1]"
                         " [--autoplay 0|1] [--debug-clear 0|1] [--sector n] [--stage n] [--level n]\n";
            return 2;
        }
        return run(options);
    } catch (const std::exception& e) {
        std::cerr << "fatal: " << e.what() << '\n';
        return 1;
    }
}
