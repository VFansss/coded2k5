// coded2k5 WebAssembly entry point: WebGL 2 / Software rendering, Region JIT,
// smooth aim (mouse + right stick + FPS touch drag), and 60 Hz pacing.
#include "session.hpp"
#include "version.hpp"

#include "ge_gl.hpp"

#include <emscripten/emscripten.h>
#include <emscripten/html5.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include <vector>

#pragma clang diagnostic ignored "-Wdollar-in-identifier-extension"

namespace {

constexpr int kWidth = 480;
constexpr int kHeight = 272;
constexpr double kVblankMs = 1001.0 / 60.0;  // 59.94 Hz

struct Game {
    std::unique_ptr<coded2k5::Session> session;
    std::unique_ptr<pspweb::GeGl> renderer;
    std::atomic<bool> drawing{false};
    std::atomic<int> wanted_scale{1};
    std::atomic<int> waiting{0};
    int target_fps = 60;
    std::uint32_t system_language = 1u;
    std::string agent_nick;
    double due = 0;
    double graphics_ms = 0;
    double waited_ms = 0;
    coded2k5::Pad pad;
    float pending_aim_dx = 0.0f;
    float pending_aim_dy = 0.0f;
    std::vector<std::uint8_t> picture;
    std::vector<std::uint8_t> overlay_rgba;
    std::vector<std::uint8_t> last_overlay_rgba;
    bool overlay_active = false;
    int overlay_tick = 0;
};
Game g;

void start_renderer(bool threaded) {
    EmscriptenWebGLContextAttributes attr;
    emscripten_webgl_init_context_attributes(&attr);
    attr.majorVersion = 2;
    attr.alpha = attr.depth = attr.stencil = attr.antialias = false;
    attr.powerPreference = EM_WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE;
    if (threaded) attr.proxyContextToMainThread = EMSCRIPTEN_WEBGL_CONTEXT_PROXY_DISALLOW;
    const auto ctx = emscripten_webgl_create_context("#canvas", &attr);
    auto renderer = std::make_unique<pspweb::GeGl>(g.session->runtime().memory());
    if (ctx <= 0 || emscripten_webgl_make_context_current(ctx) != EMSCRIPTEN_RESULT_SUCCESS || !renderer->init()) {
        MAIN_THREAD_ASYNC_EM_ASM({ Module.onGameStopped("WebGL 2 failed to initialize. Try ?video=software."); });
        return;
    }
    g.renderer = std::move(renderer);
    g.session->kernel().ge().set_gl(g.renderer.get());
    g.drawing = true;
}

void show_picture() {
    auto& kernel = g.session->kernel();
    auto& worker = kernel.ge_worker();
    if (!g.picture.empty()) {
        kernel.read_framebuffer(g.picture.data());
        if (g.overlay_active && g.last_overlay_rgba.size() == g.picture.size()) {
            for (std::size_t i = 0; i < g.picture.size(); i += 4u) {
                const int sa = g.last_overlay_rgba[i + 3u];
                if (sa == 0) continue;
                const int inv = 255 - sa;
                g.picture[i + 0u] = static_cast<std::uint8_t>((g.last_overlay_rgba[i + 0u] * sa + g.picture[i + 0u] * inv) / 255);
                g.picture[i + 1u] = static_cast<std::uint8_t>((g.last_overlay_rgba[i + 1u] * sa + g.picture[i + 1u] * inv) / 255);
                g.picture[i + 2u] = static_cast<std::uint8_t>((g.last_overlay_rgba[i + 2u] * sa + g.picture[i + 2u] * inv) / 255);
            }
        }
        EM_ASM({ Module.onPicture(HEAPU8.subarray($0, $0 + $1)); }, g.picture.data(), g.picture.size());
        return;
    }
    if (g.waiting.load() > 1) return;
    ++g.waiting;
    const auto& d = kernel.display();
    worker.post([&worker, fb = d.framebuffer, stride = d.stride, format = d.format] {
        --g.waiting;
        if (!g.drawing) return;
        const int scale = std::clamp(g.wanted_scale.load(), 1, g.renderer->max_render_scale());
        int w = 0, h = 0;
        emscripten_get_canvas_element_size("#canvas", &w, &h);
        if (scale != g.renderer->render_scale() || w != kWidth * scale) {
            const int used = g.renderer->set_render_scale(scale);
            emscripten_set_canvas_element_size("#canvas", kWidth * used, kHeight * used);
        }
        const int used = g.renderer->render_scale();
        g.renderer->present(fb, stride, format, 0, kWidth * used, kHeight * used);
        worker.mark_presented();
    });
}

bool run_vblank() {
    auto& kernel = g.session->kernel();
    const double began = emscripten_get_now();
    coded2k5::Pad pad = g.pad;
    pad.aim_dx = g.pending_aim_dx;
    pad.aim_dy = g.pending_aim_dy;
    g.pending_aim_dx = 0.0f;
    g.pending_aim_dy = 0.0f;
    g.session->set_pad(pad);
    const bool alive = g.session->frame(18.0);
    const double all = emscripten_get_now() - began;
    const bool is_ca1 = g.session->title() == coded2k5::GameTitle::CodedArms;

    // Pump non-blocking Async Multiplayer HTTP requests to JS fetch()
    while (auto req = g.session->async().poll_http_request()) {
        EM_ASM({
            Module.onAsyncHttp?.($0, UTF8ToString($1), UTF8ToString($2), UTF8ToString($3));
        }, static_cast<int>(req->id), req->method.c_str(), req->path.c_str(), req->body.c_str());
    }

    // Update 480x272 RGBA overlay (Main Menu ASYNC ONLINE entry, dedicated screen, Tactical Intel)
    if (is_ca1 && (g.overlay_tick == 0 || g.session->async().is_screen_open())) {
        const bool has_pixels = g.session->async().render_overlay(false, g.target_fps, g.overlay_rgba);
        if (has_pixels) {
            if (!g.overlay_active || g.overlay_rgba != g.last_overlay_rgba) {
                g.last_overlay_rgba = g.overlay_rgba;
                g.overlay_active = true;
                if (g.picture.empty()) {
                    kernel.ge_worker().post([copy = g.last_overlay_rgba] {
                        if (g.drawing && g.renderer) g.renderer->set_top_banner(copy.data(), kWidth, kHeight);
                    });
                }
            }
        } else if (g.overlay_active) {
            g.last_overlay_rgba.clear();
            g.overlay_active = false;
            if (g.picture.empty()) {
                kernel.ge_worker().post([] {
                    if (g.drawing && g.renderer) g.renderer->set_top_banner(nullptr, kWidth, kHeight);
                });
            }
        }
    }
    g.overlay_tick = (g.overlay_tick + 1) % 6;

    if (g.picture.empty())
        kernel.ge_worker().post([] { if (g.drawing) g.renderer->next_frame(); });

    const double waited = kernel.ge_wait_ms();
    const double graphics = kernel.ge_worker().busy_ms();
    const double cpu = all - (waited - g.waited_ms);
    EM_ASM({ Module.onVblank($0, $1, $2, $3, $4, $5); },
           cpu, graphics - g.graphics_ms, static_cast<int>(kernel.display().flips),
           g.target_fps, g.session->in_gameplay() ? 1 : 0,
           (is_ca1 && g.session->async().is_online()) ? 1 : 0);
    g.waited_ms = waited;
    g.graphics_ms = graphics;
    return alive;
}

void tick() {
    const double now = emscripten_get_now();
    if (now - g.due > 100.0) g.due = now;
    int done = 0;
    while (done < 2 && now - g.due >= (done == 0 ? -kVblankMs / 2 : kVblankMs / 2)) {
        g.due += kVblankMs;
        ++done;
        std::string why;
        try {
            if (run_vblank()) continue;
            why = g.session->kernel().halt_reason();
        } catch (const std::exception& e) {
            why = e.what();
        }
        emscripten_cancel_main_loop();
        EM_ASM({ Module.onGameStopped(UTF8ToString($0)); }, why.c_str());
        return;
    }
    if (done > 0) show_picture();
}

}  // namespace

extern "C" {

EMSCRIPTEN_KEEPALIVE int coded_start(int webgl, int threaded, int jit, int skip_intro, int target_fps, int debug_saves) {
    g.target_fps = target_fps <= 30 ? 30 : 60;
    try {
        g.session = std::make_unique<coded2k5::Session>(coded2k5::Session::Config{
            .disc = "/disc",
            .memstick = debug_saves != 0 ? "/coded2k5/ms0_debug" : "/coded2k5/ms0",
            .manifest = "/disc.manifest",
            .jit = jit != 0,
            .jit_in_background = true,
            .skip_intro = skip_intro != 0,
            .simulated_clock = false,
            .target_fps = g.target_fps,
            .smooth_aim = true,
            .system_language = g.system_language,
            .agent_nick = g.agent_nick,
        });
    } catch (const std::exception& e) {
        EM_ASM({ Module.onGameStopped(UTF8ToString($0)); }, e.what());
        return 0;
    }
    auto& kernel = g.session->kernel();
    if (webgl == 0) g.picture.resize(static_cast<std::size_t>(kWidth) * kHeight * 4);
    else if (threaded != 0) kernel.ge_worker().start([] { start_renderer(true); }, "#canvas");
    else start_renderer(false);
    kernel.set_audio_sink([](const std::int16_t* samples, std::uint32_t frames) {
        EM_ASM({ Module.onSound(HEAP16.subarray($0 >> 1, ($0 >> 1) + $1 * 2)); }, samples, frames);
    });
    g.due = emscripten_get_now();
    emscripten_set_main_loop(tick, 0, false);
    return 1;
}

EMSCRIPTEN_KEEPALIVE void coded_pad(int buttons, int x, int y, double aim_dx, double aim_dy, int invert_y) {
    g.pad.buttons = static_cast<std::uint32_t>(buttons);
    g.pad.x = static_cast<std::uint8_t>(x);
    g.pad.y = static_cast<std::uint8_t>(y);
    g.pad.invert_y = invert_y != 0;
    g.pending_aim_dx += static_cast<float>(aim_dx);
    g.pending_aim_dy += static_cast<float>(aim_dy);
}

EMSCRIPTEN_KEEPALIVE void coded_scale(int scale) { g.wanted_scale = scale; }
EMSCRIPTEN_KEEPALIVE void coded_rate(int rate) {
    g.target_fps = rate <= 30 ? 30 : 60;
    if (g.session) g.session->set_target_fps(g.target_fps);
}
EMSCRIPTEN_KEEPALIVE void coded_smooth_aim(int on) {
    if (g.session) g.session->set_smooth_aim(on != 0);
}
EMSCRIPTEN_KEEPALIVE void coded_jit(int on) {
    if (g.session) g.session->set_jit(on != 0);
}
EMSCRIPTEN_KEEPALIVE void coded_set_language(int lang) {
    g.system_language = (lang >= 0 && lang <= 11) ? static_cast<std::uint32_t>(lang) : 1u;
}
EMSCRIPTEN_KEEPALIVE void coded_set_nick(const char* nick) {
    g.agent_nick = nick ? nick : "";
}
EMSCRIPTEN_KEEPALIVE int coded_in_gameplay() {
    return (g.session && g.session->in_gameplay()) ? 1 : 0;
}
EMSCRIPTEN_KEEPALIVE void coded_async_response(int id, int status, const char* body) {
    if (g.session) {
        g.session->async().deliver_http_response(static_cast<std::uint64_t>(id), status, body ? body : "");
    }
}
EMSCRIPTEN_KEEPALIVE void coded_toggle_async_screen() {
    if (g.session && g.session->title() == coded2k5::GameTitle::CodedArms) {
        g.session->async().toggle_screen_hotkey();
        g.overlay_tick = 0;
    }
}

}  // extern "C"

int main() {
    const std::string version(coded2k5::version());
    EM_ASM({ Module.onProgramReady(UTF8ToString($0)); }, version.c_str());
    return 0;
}
