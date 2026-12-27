// coded2k5 native app: SDL3 window, input (mouse/gamepad smooth aim, unified FPS keys),
// OpenGL/GLES/software renderer, H.264 movies, 44.1 kHz audio, and 60 Hz pacing.
#ifdef __ANDROID__
#include "android.hpp"
#endif
#include "async_http.hpp"
#include "audio.hpp"
#include "coded_arms.hpp"
#include "player_files.hpp"
#include "region_jit.hpp"
#include "screen.hpp"
#include "session.hpp"
#include "settings.hpp"
#include "system_movie_decoder.hpp"
#include "version.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>

namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

constexpr std::chrono::nanoseconds kVblank{16'683'333};  // 59.94 Hz PSP cadence

fs::path from_utf8(const char* text) { return fs::path(reinterpret_cast<const char8_t*>(text)); }

struct Options {
    fs::path disc;
    fs::path data;
    fs::path iso;
    std::string game;  // "", "ca1", "contagion"
    std::string lang;  // optional ISO 639-1 tag (e.g. "it", "fr", "de", "es", "en")
    int capture_frame = 0;
    fs::path capture_path;
    coded2k5::Screen::Options screen;
    int frames = 0;
    int target_fps = 60;
    bool has_target_fps = false;
    bool has_scale = false;
    bool skip_intro = false;
    bool has_skip_intro = false;
    bool jit = true;
    bool smooth_aim = true;
    bool has_smooth_aim = false;
    bool invert_y = false;
    bool has_invert_y = false;
    bool debug = false;
    bool has_debug = false;
};

bool parse_args(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string flag = argv[i];
        if (flag == "--hidden") { o.screen.hidden = true; continue; }
        if (flag == "--software") { o.screen.software = true; continue; }
        if (flag == "--skip-intro") { o.skip_intro = true; o.has_skip_intro = true; continue; }
        if (flag == "--debug") { o.debug = true; o.has_debug = true; continue; }
        if (flag[0] != '-') { o.iso = from_utf8(argv[i]); continue; }
        if (++i >= argc) return false;
        const char* val = argv[i];
        if (flag == "--disc") o.disc = from_utf8(val);
        else if (flag == "--data") o.data = from_utf8(val);
        else if (flag == "--game") o.game = val;
        else if (flag == "--lang") o.lang = val;
        else if (flag == "--capture") {
            const std::string s(val);
            const auto sep = s.find(':');
            if (sep == std::string::npos) return false;
            o.capture_frame = std::stoi(s.substr(0, sep));
            o.capture_path = from_utf8(s.substr(sep + 1).c_str());
        }
        else if (flag == "--frames") o.frames = std::atoi(val);
        else if (flag == "--fps") { o.target_fps = std::atoi(val); o.has_target_fps = true; }
        else if (flag == "--scale") { o.screen.scale = std::atoi(val); o.has_scale = true; }
        else if (flag == "--jit") o.jit = std::atoi(val) != 0;
        else if (flag == "--skip-intro-mode") { o.skip_intro = std::atoi(val) != 0; o.has_skip_intro = true; }
        else if (flag == "--smooth-aim") { o.smooth_aim = std::atoi(val) != 0; o.has_smooth_aim = true; }
        else if (flag == "--invert-y") { o.invert_y = std::atoi(val) != 0; o.has_invert_y = true; }
        else if (flag == "--debug-mode") { o.debug = std::atoi(val) != 0; o.has_debug = true; }
        else return false;
    }
    return true;
}

#if !defined(__ANDROID__)
bool ask_for_iso(SDL_Window* window, const fs::path& disc, coded2k5::GameTitle expected = coded2k5::GameTitle::Unknown) {
    static std::string chosen;
    static std::atomic<bool> answered{false};
    answered = false;
    chosen.clear();
    const SDL_DialogFileFilter filter{"PSP Disc Image (*.iso)", "iso"};
    SDL_ShowOpenFileDialog(
        [](void*, const char* const* files, int) {
            if (files && files[0]) chosen = files[0];
            answered = true;
        },
        nullptr, window, &filter, 1, nullptr, false);

    while (!answered.load()) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) return false;
            if (ev.type == SDL_EVENT_DROP_FILE && ev.drop.data) {
                chosen = ev.drop.data;
                answered = true;
            }
        }
        SDL_Delay(16);
    }
    if (chosen.empty()) return false;
    std::string err;
    if (!coded2k5::import_iso(from_utf8(chosen.c_str()), disc, err, expected)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "coded2k5", err.c_str(), window);
        return false;
    }
    return true;
}

// Dual-game selector window for Windows/Linux/macOS: load CA1 and Contagion ISOs separately and pick which to play.
fs::path show_dual_launcher(const fs::path& disc_ca1, const fs::path& disc_ca2, bool debug_mode) {
    constexpr int kW = 760;
    constexpr int kH = 420;
    SDL_Window* win = SDL_CreateWindow(
        debug_mode ? "coded2k5 — Select Game [DEBUG]" : "coded2k5 — Select Game",
        kW, kH, 0);
    if (!win) return {};
    SDL_Renderer* ren = SDL_CreateRenderer(win, nullptr);
    if (!ren) {
        SDL_DestroyWindow(win);
        return {};
    }

    auto point_in = [](float x, float y, const SDL_FRect& r) {
        return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
    };

    const SDL_FRect card1{36, 96, 326, 250};
    const SDL_FRect card2{398, 96, 326, 250};
    const SDL_FRect play1{56, 232, 286, 42};
    const SDL_FRect load1{56, 286, 286, 40};
    const SDL_FRect play2{418, 232, 286, 42};
    const SDL_FRect load2{418, 286, 286, 40};

    std::string status = "Load your PSP ISOs separately or drag & drop an ISO here.";
    fs::path chosen_disc;
    bool open = true;

    while (open) {
        const bool ready1 = coded2k5::has_coded_arms(disc_ca1);
        const bool ready2 = coded2k5::has_contagion(disc_ca2);

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                open = false;
            } else if (ev.type == SDL_EVENT_KEY_DOWN) {
                if (ev.key.scancode == SDL_SCANCODE_ESCAPE) open = false;
                else if (ev.key.scancode == SDL_SCANCODE_1 && ready1) { chosen_disc = disc_ca1; open = false; }
                else if (ev.key.scancode == SDL_SCANCODE_2 && ready2) { chosen_disc = disc_ca2; open = false; }
            } else if (ev.type == SDL_EVENT_DROP_FILE && ev.drop.data) {
                const fs::path dropped = from_utf8(ev.drop.data);
                const auto title = coded2k5::iso_title(dropped);
                std::string err;
                if (title == coded2k5::GameTitle::CodedArms) {
                    status = coded2k5::import_iso(dropped, disc_ca1, err, title)
                                 ? "Imported Coded Arms ISO."
                                 : err;
                } else if (title == coded2k5::GameTitle::Contagion) {
                    status = coded2k5::import_iso(dropped, disc_ca2, err, title)
                                 ? "Imported Coded Arms: Contagion ISO."
                                 : err;
                } else {
                    status = "Unsupported ISO. Expected Coded Arms (ULES-00124/ULUS-10019) or Contagion (ULES-00718/ULUS-10249).";
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT) {
                const float mx = ev.button.x;
                const float my = ev.button.y;
                if (ready1 && point_in(mx, my, play1)) {
                    chosen_disc = disc_ca1;
                    open = false;
                } else if (ready2 && point_in(mx, my, play2)) {
                    chosen_disc = disc_ca2;
                    open = false;
                } else if (point_in(mx, my, load1)) {
                    if (ask_for_iso(win, disc_ca1, coded2k5::GameTitle::CodedArms))
                        status = "Imported Coded Arms ISO.";
                } else if (point_in(mx, my, load2)) {
                    if (ask_for_iso(win, disc_ca2, coded2k5::GameTitle::Contagion))
                        status = "Imported Coded Arms: Contagion ISO.";
                }
            }
        }

        // Background
        SDL_SetRenderDrawColor(ren, 10, 14, 22, 255);
        SDL_RenderClear(ren);

        // Header
        SDL_SetRenderScale(ren, 2.0f, 2.0f);
        SDL_SetRenderDrawColor(ren, 84, 226, 255, 255);
        SDL_RenderDebugText(ren, 18.0f, 14.0f, "CODED2K5 // GAME LAUNCHER");
        SDL_SetRenderScale(ren, 1.0f, 1.0f);
        SDL_SetRenderDrawColor(ren, 140, 175, 195, 255);
        SDL_RenderDebugText(ren, 36.0f, 64.0f, "Choose which PSP title to launch (keys 1 / 2 or click). Each ISO is stored separately.");

        auto draw_card = [&](const SDL_FRect& card, const SDL_FRect& play_btn, const SDL_FRect& load_btn,
                             const char* title, const char* subtitle, bool ready, Uint8 r, Uint8 g, Uint8 b) {
            SDL_SetRenderDrawColor(ren, 18, 25, 38, 255);
            SDL_RenderFillRect(ren, &card);
            SDL_SetRenderDrawColor(ren, r, g, b, ready ? 220 : 90);
            SDL_RenderRect(ren, &card);

            SDL_SetRenderScale(ren, 1.5f, 1.5f);
            SDL_SetRenderDrawColor(ren, 235, 246, 255, 255);
            SDL_RenderDebugText(ren, (card.x + 18.0f) / 1.5f, (card.y + 20.0f) / 1.5f, title);
            SDL_SetRenderScale(ren, 1.0f, 1.0f);

            SDL_SetRenderDrawColor(ren, 145, 170, 190, 255);
            SDL_RenderDebugText(ren, card.x + 18.0f, card.y + 58.0f, subtitle);
            SDL_SetRenderDrawColor(ren, ready ? 80 : 210, ready ? 235 : 150, ready ? 160 : 80, 255);
            SDL_RenderDebugText(ren, card.x + 18.0f, card.y + 92.0f,
                                ready ? "STATUS: ISO LOADED (READY)" : "STATUS: NO ISO LOADED");

            // Play button
            SDL_SetRenderDrawColor(ren, ready ? r / 3 : 28, ready ? g / 3 : 32, ready ? b / 3 : 42, 255);
            SDL_RenderFillRect(ren, &play_btn);
            SDL_SetRenderDrawColor(ren, ready ? r : 80, ready ? g : 90, ready ? b : 105, 255);
            SDL_RenderRect(ren, &play_btn);
            SDL_SetRenderDrawColor(ren, ready ? 245 : 115, ready ? 250 : 125, ready ? 255 : 135, 255);
            SDL_RenderDebugText(ren, play_btn.x + 104.0f, play_btn.y + 17.0f, ready ? "[ PLAY ]" : "LOAD ISO FIRST");

            // Load ISO button
            SDL_SetRenderDrawColor(ren, 24, 34, 48, 255);
            SDL_RenderFillRect(ren, &load_btn);
            SDL_SetRenderDrawColor(ren, 110, 145, 175, 200);
            SDL_RenderRect(ren, &load_btn);
            SDL_SetRenderDrawColor(ren, 210, 230, 245, 255);
            SDL_RenderDebugText(ren, load_btn.x + 86.0f, load_btn.y + 16.0f,
                                ready ? "REPLACE ISO..." : "LOAD ISO FILE...");
        };

        draw_card(card1, play1, load1, "1. CODED ARMS", "2005 | ULES-00124 / ULUS-10019", ready1, 0, 212, 255);
        draw_card(card2, play2, load2, "2. CONTAGION", "2007 | ULES-00718 / ULUS-10249", ready2, 255, 108, 64);

        // Status footer
        SDL_SetRenderDrawColor(ren, 160, 190, 210, 255);
        SDL_RenderDebugText(ren, 36.0f, 376.0f, status.c_str());

        SDL_RenderPresent(ren);
        SDL_Delay(16);
    }

    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    return chosen_disc;
}
#endif

coded2k5::Pad read_input(SDL_Gamepad* gamepad, bool gameplay, bool mouse_captured,
                         float mouse_dx, float mouse_dy, const coded2k5::Settings& settings,
                         bool& physical_used) {
    coded2k5::Pad pad;
    pad.invert_y = settings.invert_y;
    const bool* keys = SDL_GetKeyboardState(nullptr);
    const bool alt = (SDL_GetModState() & SDL_KMOD_ALT) != 0;

    int lx = 0, ly = 0;
    float aim_dx = 0.0f, aim_dy = 0.0f;

    if (!alt) {
        if (gameplay) {
            // Modern FPS layout: WASD move, Mouse/Arrows aim, Space jump, LMB/Ctrl fire, RMB/Z zoom, R reload, Q/E weapons
            if (keys[SDL_SCANCODE_W]) ly -= 127;
            if (keys[SDL_SCANCODE_S]) ly += 127;
            if (keys[SDL_SCANCODE_A]) lx -= 127;
            if (keys[SDL_SCANCODE_D]) lx += 127;
            if (keys[SDL_SCANCODE_SPACE]) pad.buttons |= pspweb::pad::kL;
            if (keys[SDL_SCANCODE_LCTRL]) pad.buttons |= pspweb::pad::kR;
            if (keys[SDL_SCANCODE_Z]) pad.buttons |= pspweb::pad::kUp;
            if (keys[SDL_SCANCODE_R]) pad.buttons |= pspweb::pad::kDown;
            if (keys[SDL_SCANCODE_Q]) pad.buttons |= pspweb::pad::kLeft;
            if (keys[SDL_SCANCODE_E]) pad.buttons |= pspweb::pad::kRight;
            if (keys[SDL_SCANCODE_TAB] || keys[SDL_SCANCODE_M]) pad.buttons |= pspweb::pad::kSelect;
            if (keys[SDL_SCANCODE_RETURN]) pad.buttons |= pspweb::pad::kStart;

            const float key_turn = 0.045f * settings.aim_sensitivity;
            if (keys[SDL_SCANCODE_LEFT]) aim_dx += key_turn;
            if (keys[SDL_SCANCODE_RIGHT]) aim_dx -= key_turn;
            if (keys[SDL_SCANCODE_UP]) aim_dy -= key_turn * 0.75f;
            if (keys[SDL_SCANCODE_DOWN]) aim_dy += key_turn * 0.75f;

            if (mouse_captured) {
                const SDL_MouseButtonFlags mb = SDL_GetMouseState(nullptr, nullptr);
                if (mb & SDL_BUTTON_LMASK) pad.buttons |= pspweb::pad::kR;
                if (mb & SDL_BUTTON_RMASK) pad.buttons |= pspweb::pad::kUp;
                const float mouse_scale = 0.0032f * settings.aim_sensitivity;
                aim_dx -= mouse_dx * mouse_scale;
                aim_dy += mouse_dy * mouse_scale;
            }
        } else {
            // Menu layout
            if (keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W]) pad.buttons |= pspweb::pad::kUp;
            if (keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S]) pad.buttons |= pspweb::pad::kDown;
            if (keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A]) pad.buttons |= pspweb::pad::kLeft;
            if (keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D]) pad.buttons |= pspweb::pad::kRight;
            if (keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_Z] || keys[SDL_SCANCODE_SPACE])
                pad.buttons |= pspweb::pad::kCross;
            if (keys[SDL_SCANCODE_BACKSPACE] || keys[SDL_SCANCODE_X]) pad.buttons |= pspweb::pad::kCircle;
            if (keys[SDL_SCANCODE_ESCAPE]) pad.buttons |= pspweb::pad::kTriangle;
            if (keys[SDL_SCANCODE_Q]) pad.buttons |= pspweb::pad::kL;
            if (keys[SDL_SCANCODE_E]) pad.buttons |= pspweb::pad::kR;
            if (keys[SDL_SCANCODE_P]) pad.buttons |= pspweb::pad::kStart;
            if (keys[SDL_SCANCODE_TAB]) pad.buttons |= pspweb::pad::kSelect;
        }
        if (pad.buttons != 0 || lx != 0 || ly != 0) physical_used = true;
    }

    if (gamepad != nullptr) {
        auto btn = [&](SDL_GamepadButton b) { return SDL_GetGamepadButton(gamepad, b); };
        if (btn(SDL_GAMEPAD_BUTTON_DPAD_UP)) pad.buttons |= pspweb::pad::kUp;
        if (btn(SDL_GAMEPAD_BUTTON_DPAD_DOWN)) pad.buttons |= pspweb::pad::kDown;
        if (btn(SDL_GAMEPAD_BUTTON_DPAD_LEFT)) pad.buttons |= pspweb::pad::kLeft;
        if (btn(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) pad.buttons |= pspweb::pad::kRight;
        if (btn(SDL_GAMEPAD_BUTTON_SOUTH)) pad.buttons |= pspweb::pad::kCross;
        if (btn(SDL_GAMEPAD_BUTTON_EAST)) pad.buttons |= pspweb::pad::kCircle;
        if (btn(SDL_GAMEPAD_BUTTON_WEST)) pad.buttons |= pspweb::pad::kSquare;
        if (btn(SDL_GAMEPAD_BUTTON_NORTH)) pad.buttons |= pspweb::pad::kTriangle;
        if (btn(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) pad.buttons |= pspweb::pad::kL;
        if (btn(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) pad.buttons |= pspweb::pad::kR;
        if (btn(SDL_GAMEPAD_BUTTON_START)) pad.buttons |= pspweb::pad::kStart;
        if (btn(SDL_GAMEPAD_BUTTON_BACK)) pad.buttons |= pspweb::pad::kSelect;
        if (SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 8000) pad.buttons |= pspweb::pad::kL;
        if (SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 8000) pad.buttons |= pspweb::pad::kR;

        const int gx = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX) / 256;
        const int gy = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY) / 256;
        if (std::abs(gx) > 16) lx = gx;
        if (std::abs(gy) > 16) ly = gy;

        // Right stick smooth analog aim
        const float rx = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTX)) / 32768.0f;
        const float ry = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTY)) / 32768.0f;
        const float mag = std::hypot(rx, ry);
        constexpr float kDeadzone = 0.14f;
        if (mag > kDeadzone) {
            const float norm = (mag - kDeadzone) / (1.0f - kDeadzone);
            const float curve = norm * norm * 0.065f * settings.aim_sensitivity;
            aim_dx -= (rx / mag) * curve;
            aim_dy += (ry / mag) * curve * 0.78f;
            physical_used = true;
        }
        if (pad.buttons != 0 || std::abs(gx) > 16 || std::abs(gy) > 16) physical_used = true;
    }

#ifdef __ANDROID__
    const auto touch = coded2k5::android::take_touch_input();
    pad.buttons |= touch.buttons;
    if (touch.x != 128) lx = static_cast<int>(touch.x) - 128;
    if (touch.y != 128) ly = static_cast<int>(touch.y) - 128;
    aim_dx += touch.aim_dx * settings.aim_sensitivity;
    aim_dy += touch.aim_dy * settings.aim_sensitivity;
#endif

    pad.x = static_cast<std::uint8_t>(std::clamp(lx + 128, 0, 255));
    pad.y = static_cast<std::uint8_t>(std::clamp(ly + 128, 0, 255));
    pad.aim_dx = aim_dx;
    pad.aim_dy = aim_dy;
    return pad;
}

}  // namespace

int main(int argc, char** argv) {
#ifdef __ANDROID__
    coded2k5::android::init_logging();
    SDL_SetHint(SDL_HINT_ANDROID_ALLOW_RECREATE_ACTIVITY, "1");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");  // force landscape even when phone is upright: without it SDL overrides the manifest
#endif
    Options opt;
    if (!parse_args(argc, argv, opt)) {
        std::cerr << "usage: coded2k5 [--game ca1|contagion] [--disc dir] [--data dir] [--fps 60|30] [--scale 0..4] [--software] [--skip-intro]\n";
        return 2;
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        std::cerr << "[app] SDL_Init failed: " << SDL_GetError() << '\n';
        return 1;
    }

#ifdef __ANDROID__
    fs::path disc = opt.disc.empty() ? coded2k5::android::disc_path() : opt.disc;
    fs::path memstick = opt.data.empty() ? coded2k5::android::memstick_path() : opt.data;
    fs::path settings_file = memstick.parent_path() / "settings.ini";
    std::cout << "[android] disc=" << disc.string() << " ms=" << memstick.string() << '\n';
#else
    char* pref = SDL_GetPrefPath("coded2k5", "coded2k5");
    fs::path data_root = opt.data.empty() ? (pref ? from_utf8(pref) : fs::current_path() / "data") : opt.data;
    SDL_free(pref);
    fs::path disc_ca1 = data_root / "disc";
    fs::path disc_ca2 = data_root / "disc_contagion";
    if (const char* base = SDL_GetBasePath()) {
        const fs::path exe_dir = from_utf8(base);
        if (!coded2k5::has_coded_arms(disc_ca1) && coded2k5::has_coded_arms(exe_dir / "disc")) {
            disc_ca1 = exe_dir / "disc";
        }
        if (!coded2k5::has_contagion(disc_ca2) && coded2k5::has_contagion(exe_dir / "disc_contagion")) {
            disc_ca2 = exe_dir / "disc_contagion";
        }
    }
    fs::path disc = opt.disc;
    fs::path memstick = data_root / "ms0";
    fs::path settings_file = data_root / "settings.ini";
#endif

    coded2k5::Settings settings;
    settings.load(settings_file);
    if (opt.has_target_fps) settings.target_fps = opt.target_fps;
    if (opt.has_scale) settings.scale = opt.screen.scale;
    if (opt.has_skip_intro) settings.skip_intro = opt.skip_intro;
    if (opt.has_smooth_aim) settings.smooth_aim = opt.smooth_aim;
    if (opt.has_invert_y) settings.invert_y = opt.invert_y;
    if (opt.has_debug) settings.debug_mode = opt.debug;
    if (std::getenv("CODED2K5_DEBUG") && std::string(std::getenv("CODED2K5_DEBUG")) == "1") {
        settings.debug_mode = true;
    }

    // Resolve host system language for Coded Arms (ULES-00124 supports En/Fr/De/Es/It natively).
    std::uint32_t sys_lang = 1u;
    if (!opt.lang.empty()) {
        sys_lang = coded2k5::psp_language_from_code(opt.lang);
    } else {
        int loc_count = 0;
        if (SDL_Locale** locales = SDL_GetPreferredLocales(&loc_count)) {
            if (loc_count > 0 && locales[0] && locales[0]->language) {
                sys_lang = coded2k5::psp_language_from_code(locales[0]->language);
            }
            SDL_free(locales);
        }
    }
#ifndef __ANDROID__
    if (settings.debug_mode) {
        memstick = data_root / "ms0_debug";
        std::cout << "[debug] isolated save root: " << memstick.string() << '\n';
    }
#endif

    if (!opt.iso.empty()) {
        std::string err;
#ifndef __ANDROID__
        if (disc.empty()) {
            const auto title = coded2k5::iso_title(opt.iso);
            disc = (title == coded2k5::GameTitle::Contagion) ? disc_ca2 : disc_ca1;
        }
#endif
        if (!coded2k5::import_iso(opt.iso, disc, err)) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "coded2k5", err.c_str(), nullptr);
            SDL_Quit();
            return 1;
        }
    }

#ifndef __ANDROID__
    if (disc.empty()) {
        if (opt.game == "ca1" || opt.game == "coded-arms") {
            disc = disc_ca1;
        } else if (opt.game == "ca2" || opt.game == "contagion") {
            disc = disc_ca2;
        } else if (opt.screen.hidden || opt.frames > 0) {
            disc = coded2k5::has_coded_arms(disc_ca1) ? disc_ca1 : disc_ca2;
        } else {
            // Auto-import local ISOs in current working directory if present and slot is empty
            if (!coded2k5::has_coded_arms(disc_ca1)) {
                if (const auto local = coded2k5::find_iso(fs::current_path(), coded2k5::GameTitle::CodedArms); !local.empty()) {
                    std::string err;
                    coded2k5::import_iso(local, disc_ca1, err, coded2k5::GameTitle::CodedArms);
                }
            }
            if (!coded2k5::has_contagion(disc_ca2)) {
                if (const auto local = coded2k5::find_iso(fs::current_path(), coded2k5::GameTitle::Contagion); !local.empty()) {
                    std::string err;
                    coded2k5::import_iso(local, disc_ca2, err, coded2k5::GameTitle::Contagion);
                }
            }
            disc = show_dual_launcher(disc_ca1, disc_ca2, settings.debug_mode);
            if (disc.empty()) {
                SDL_Quit();
                return 0;
            }
        }
    }
#endif

    if (!coded2k5::has_game(disc)) {
#ifndef __ANDROID__
        const auto expected = (disc == disc_ca2) ? coded2k5::GameTitle::Contagion : coded2k5::GameTitle::Unknown;
        SDL_Window* prompt = SDL_CreateWindow("coded2k5 — Select PSP ISO", 640, 360, 0);
        const bool ok = ask_for_iso(prompt, disc, expected);
        SDL_DestroyWindow(prompt);
        if (!ok || !coded2k5::has_game(disc)) {
            SDL_Quit();
            return 0;
        }
#else
        std::cerr << "[android] has_game failed for disc=" << disc.string() << '\n';
        SDL_Quit();
        return 0;
#endif
    }

    try {
        coded2k5::Session session({
            .disc = disc,
            .memstick = memstick,
            .manifest = {},
            .jit = opt.jit,
            .jit_in_background = true,
            .skip_intro = settings.skip_intro,
            .simulated_clock = false,
            .target_fps = settings.target_fps,
            .smooth_aim = settings.smooth_aim,
            .system_language = sys_lang,
        });

        if (!settings.skip_intro) {
            if (auto dec = coded2k5::make_system_movie_decoder()) {
                session.kernel().set_movie_decoder(std::move(dec));
            }
        }

        opt.screen.scale = settings.scale;
        auto screen = coded2k5::Screen::create(session, opt.screen);
        SDL_Window* window = screen->window();
        if (settings.fullscreen) SDL_SetWindowFullscreen(window, true);

        static coded2k5::Audio* g_audio = nullptr;
        coded2k5::Audio audio;
        g_audio = &audio;
        session.kernel().set_audio_sink([](const std::int16_t* samples, std::uint32_t frames) {
            if (g_audio) g_audio->play(samples, frames);
        });

        SDL_Gamepad* gamepad = nullptr;
        int pad_count = 0;
        if (SDL_JoystickID* ids = SDL_GetGamepads(&pad_count)) {
            if (pad_count > 0) gamepad = SDL_OpenGamepad(ids[0]);
            SDL_free(ids);
        }

        bool running = true;
        bool mouse_captured = false;
        bool dbg_god = false;
        bool dbg_ammo = false;
        bool dbg_dev = false;
        int frame = 0;
        int displayed_fps = settings.target_fps;
        auto next_vblank = Clock::now();
        auto fps_window = next_vblank;
        std::uint64_t fps_last_flips = session.kernel().display().flips;

        std::vector<std::uint8_t> overlay_rgba;
        std::vector<std::uint8_t> last_overlay_rgba;
        bool overlay_active = false;
        int overlay_tick = 0;

#ifndef __ANDROID__
        const char* env_async = std::getenv("CODED2K5_ASYNC_URL");
        const std::string async_url = (env_async && env_async[0] != '\0') ? std::string(env_async) : std::string(CODED2K5_ASYNC_URL);
        coded2k5::AsyncHttpClient async_http(
            async_url,
            [&session](std::uint64_t id, int status, std::string body) {
                session.async().deliver_http_response(id, status, std::move(body));
            });
#endif

        const bool is_ca1 = session.title() == coded2k5::GameTitle::CodedArms;
        const std::string game_label = is_ca1 ? "Coded Arms" : "Coded Arms: Contagion";
        {
            std::string title = std::string("coded2k5 ") + coded2k5::version() + " — " + game_label +
                                (settings.debug_mode ? " [DEBUG — ms0_debug]" : "");
            SDL_SetWindowTitle(window, title.c_str());
        }

        while (running && (opt.frames == 0 || frame < opt.frames)) {
            float mouse_dx = 0.0f, mouse_dy = 0.0f;
            SDL_Event ev;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_EVENT_QUIT) {
                    running = false;
                } else if (ev.type == SDL_EVENT_KEY_DOWN) {
                    if (ev.key.scancode == SDL_SCANCODE_F11 ||
                        (ev.key.scancode == SDL_SCANCODE_RETURN && (ev.key.mod & SDL_KMOD_ALT))) {
                        settings.fullscreen = !settings.fullscreen;
                        SDL_SetWindowFullscreen(window, settings.fullscreen);
                        settings.save(settings_file);
                    } else if (ev.key.scancode == SDL_SCANCODE_F4 && is_ca1) {
                        session.async().toggle_screen_hotkey();
                        overlay_tick = 0;
                    } else if (ev.key.scancode == SDL_SCANCODE_F5) {
                        settings.target_fps = (settings.target_fps > 30) ? 30 : 60;
                        session.set_target_fps(settings.target_fps);
                        settings.save(settings_file);
                        std::string title = std::string("coded2k5 ") + coded2k5::version() +
                                            (settings.target_fps > 30 ? " — 60 FPS" : " — Original FPS") +
                                            (settings.debug_mode ? " [DEBUG — ms0_debug]" : "");
                        SDL_SetWindowTitle(window, title.c_str());
                        std::cout << "[fps] mode=" << (settings.target_fps > 30 ? "60 FPS" : "Original 20/30 FPS") << '\n';
                    } else if (ev.key.scancode == SDL_SCANCODE_ESCAPE && mouse_captured) {
                        mouse_captured = false;
                        SDL_SetWindowRelativeMouseMode(window, false);
                    } else if (settings.debug_mode && is_ca1 && ev.key.scancode == SDL_SCANCODE_F6) {
                        dbg_god = !dbg_god;
                        std::cout << "[debug] god=" << dbg_god << '\n';
                    } else if (settings.debug_mode && is_ca1 && ev.key.scancode == SDL_SCANCODE_F7) {
                        dbg_ammo = !dbg_ammo;
                        std::cout << "[debug] infammo=" << dbg_ammo << '\n';
                    } else if (settings.debug_mode && is_ca1 && ev.key.scancode == SDL_SCANCODE_F8) {
                        dbg_dev = !dbg_dev;
                        coded2k5::set_dev_flags(session.runtime().memory(), session.addresses(), dbg_dev, dbg_dev, dbg_dev);
                        std::cout << "[debug] dev_flags=" << dbg_dev << " (sector/level select + all weapons)\n";
                    } else if (settings.debug_mode && is_ca1 && ev.key.scancode == SDL_SCANCODE_F9) {
                        const int n = coded2k5::debug_defeat_enemies(session.runtime().memory(), session.addresses());
                        std::cout << "[debug] defeated " << n << " enemies\n";
                    }
                } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && session.in_gameplay() && !mouse_captured) {
                    mouse_captured = true;
                    SDL_SetWindowRelativeMouseMode(window, true);
                } else if (ev.type == SDL_EVENT_MOUSE_MOTION && mouse_captured) {
                    mouse_dx += ev.motion.xrel;
                    mouse_dy += ev.motion.yrel;
                } else if (ev.type == SDL_EVENT_GAMEPAD_ADDED && !gamepad) {
                    gamepad = SDL_OpenGamepad(ev.gdevice.which);
                } else if (ev.type == SDL_EVENT_GAMEPAD_REMOVED && gamepad &&
                           SDL_GetGamepadID(gamepad) == ev.gdevice.which) {
                    SDL_CloseGamepad(gamepad);
                    gamepad = nullptr;
                } else if (ev.type == SDL_EVENT_DID_ENTER_FOREGROUND) {
                    next_vblank = Clock::now();
                }
            }

            const bool gameplay = session.in_gameplay();
            if (!gameplay && mouse_captured) {
                mouse_captured = false;
                SDL_SetWindowRelativeMouseMode(window, false);
            }
#ifdef __ANDROID__
            coded2k5::android::notify_gameplay(gameplay);
            coded2k5::android::notify_async_online(is_ca1 && session.async().is_online());
            coded2k5::android::pump_async_http(session.async());
            session.set_target_fps(coded2k5::android::target_fps());
#else
            while (auto req = session.async().poll_http_request()) {
                async_http.submit(std::move(*req));
            }
#endif
            bool physical_used = false;
            const auto pad = read_input(gamepad, gameplay, mouse_captured, mouse_dx, mouse_dy, settings, physical_used);
#ifdef __ANDROID__
            if (physical_used) coded2k5::android::notify_physical_input();
#else
            (void)physical_used;
#endif
            if (settings.debug_mode && is_ca1) {
                if (dbg_god) coded2k5::apply_debug_god_mode(session.runtime().memory(), session.addresses());
                if (dbg_ammo) coded2k5::apply_debug_inf_ammo(session.runtime().memory(), session.addresses());
            }
            session.set_pad(pad);
            if (!session.frame(22.0)) break;

            // Update 480x272 RGBA async overlay (Main Menu ASYNC ONLINE entry, dedicated screen,
            // Tactical Echo Intel bar, and Desktop top-right [ 60 FPS ] [ ● ONLINE ] pill).
            if (is_ca1 && (overlay_tick == 0 || session.async().is_screen_open())) {
#ifdef __ANDROID__
                const bool show_desktop_pill = false;
#else
                const bool show_desktop_pill = session.async().is_online();
#endif
                const bool has_pixels = session.async().render_overlay(show_desktop_pill, displayed_fps, overlay_rgba);
                if (has_pixels) {
                    if (!overlay_active || overlay_rgba != last_overlay_rgba) {
                        screen->set_overlay(&overlay_rgba);
                        last_overlay_rgba = overlay_rgba;
                        overlay_active = true;
                    }
                } else if (overlay_active) {
                    screen->set_overlay(nullptr);
                    last_overlay_rgba.clear();
                    overlay_active = false;
                }
            }
            overlay_tick = (overlay_tick + 1) % 6;

            screen->present();
            ++frame;
            if (opt.capture_frame > 0 && frame == opt.capture_frame && !opt.capture_path.empty()) {
                screen->capture(opt.capture_path);
            }

            const auto now = Clock::now();
            if (now - fps_window >= std::chrono::seconds(1)) {
                const std::uint64_t flips = session.kernel().display().flips;
                const float fps = static_cast<float>(flips - fps_last_flips) /
                                  std::chrono::duration<float>(now - fps_window).count();
                displayed_fps = static_cast<int>(fps + 0.5f);
#ifdef __ANDROID__
                coded2k5::android::report_fps(fps, regionjit::available());
#else
                if (settings.show_fps) {
                    std::string title = std::string("coded2k5 ") + coded2k5::version() + " — " +
                                        std::to_string(displayed_fps) + " FPS" +
                                        (is_ca1 && session.async().is_online() ? " · ONLINE" : "");
                    SDL_SetWindowTitle(window, title.c_str());
                }
#endif
                fps_last_flips = flips;
                fps_window = now;
            }

            next_vblank += kVblank;
            if (now < next_vblank) {
                const auto wait_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(next_vblank - now).count();
                if (wait_ns > 0) SDL_DelayPrecise(static_cast<std::uint64_t>(wait_ns));
            } else if (now - next_vblank > kVblank * 4) {
                next_vblank = now;
            }
        }

        if (gamepad) SDL_CloseGamepad(gamepad);
        g_audio = nullptr;
        settings.save(settings_file);
    } catch (const std::exception& e) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "coded2k5", e.what(), nullptr);
        SDL_Quit();
        return 1;
    }

    SDL_Quit();
    return 0;
}
