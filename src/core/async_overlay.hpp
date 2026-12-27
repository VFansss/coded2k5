#pragma once

#include "async_protocol.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace coded2k5 {

inline constexpr int kOverlayWidth = 480;
inline constexpr int kOverlayHeight = 272;

struct AsyncOverlayView {
    // 1. Dedicated ASYNC ONLINE full-screen matrix menu (opened from Main Menu)
    bool show_async_screen = false;
    // 2. Main Menu extra entry ("ASYNC ONLINE") drawn in Coded Arms cyber-green style
    bool show_main_menu_entry = false;
    bool main_menu_entry_selected = false;
    // 3. Top-right corner ONLINE pill (Desktop renders it in overlay; Android/Web render native/DOM pills)
    bool show_desktop_online_pill = false;
    int desktop_fps = 60;
    // 4. Discreet Tactical Echo Intel bar in 3D gameplay
    std::string intel_banner;
    float intel_alpha = 0.0f;  // 0..1

    bool online_enabled = true;
    bool toggle_locked = false;  // true once save is loaded until returning to Main Menu
    CycleStatus cycle;
    AsyncSidecar sidecar;
    bool sync_in_flight = false;
    std::string status_line;
};

// Renders the active async UI layers into a 480x272 RGBA8 buffer.
// Returns true if any visible pixels were drawn (false means caller can pass nullptr to Screen::set_overlay).
bool render_async_overlay(const AsyncOverlayView& view, std::vector<std::uint8_t>& rgba_out);

}  // namespace coded2k5
