#include "async_overlay.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace coded2k5 {
namespace {

struct Color {
    std::uint8_t r;
    std::uint8_t g;
    std::uint8_t b;
    std::uint8_t a;
};

// Crisp 5x7 uppercase/ASCII phosphor bitmap font (5 columns x 7 rows, bit 0 = top row).
struct Glyph {
    char ch;
    std::uint8_t col[5];
};

constexpr Glyph kFont[] = {
    {' ', {0x00, 0x00, 0x00, 0x00, 0x00}},
    {'!', {0x00, 0x00, 0x5F, 0x00, 0x00}},
    {'#', {0x14, 0x7F, 0x14, 0x7F, 0x14}},
    {'%', {0x23, 0x13, 0x08, 0x64, 0x62}},
    {'&', {0x36, 0x49, 0x55, 0x22, 0x50}},
    {'\'', {0x00, 0x05, 0x03, 0x00, 0x00}},
    {'(', {0x00, 0x1C, 0x22, 0x41, 0x00}},
    {')', {0x00, 0x41, 0x22, 0x1C, 0x00}},
    {'*', {0x14, 0x08, 0x3E, 0x08, 0x14}},
    {'+', {0x08, 0x08, 0x3E, 0x08, 0x08}},
    {',', {0x00, 0x50, 0x30, 0x00, 0x00}},
    {'-', {0x08, 0x08, 0x08, 0x08, 0x08}},
    {'.', {0x00, 0x60, 0x60, 0x00, 0x00}},
    {'/', {0x20, 0x10, 0x08, 0x04, 0x02}},
    {'0', {0x3E, 0x51, 0x49, 0x45, 0x3E}},
    {'1', {0x00, 0x42, 0x7F, 0x40, 0x00}},
    {'2', {0x42, 0x61, 0x51, 0x49, 0x46}},
    {'3', {0x21, 0x41, 0x45, 0x4B, 0x31}},
    {'4', {0x18, 0x14, 0x12, 0x7F, 0x10}},
    {'5', {0x27, 0x45, 0x45, 0x45, 0x39}},
    {'6', {0x3C, 0x4A, 0x49, 0x49, 0x30}},
    {'7', {0x01, 0x71, 0x09, 0x05, 0x03}},
    {'8', {0x36, 0x49, 0x49, 0x49, 0x36}},
    {'9', {0x06, 0x49, 0x49, 0x29, 0x1E}},
    {':', {0x00, 0x36, 0x36, 0x00, 0x00}},
    {'<', {0x08, 0x14, 0x22, 0x41, 0x00}},
    {'=', {0x14, 0x14, 0x14, 0x14, 0x14}},
    {'>', {0x00, 0x41, 0x22, 0x14, 0x08}},
    {'?', {0x02, 0x01, 0x51, 0x09, 0x06}},
    {'A', {0x7E, 0x11, 0x11, 0x11, 0x7E}},
    {'B', {0x7F, 0x49, 0x49, 0x49, 0x36}},
    {'C', {0x3E, 0x41, 0x41, 0x41, 0x22}},
    {'D', {0x7F, 0x41, 0x41, 0x22, 0x1C}},
    {'E', {0x7F, 0x49, 0x49, 0x49, 0x41}},
    {'F', {0x7F, 0x09, 0x09, 0x09, 0x01}},
    {'G', {0x3E, 0x41, 0x49, 0x49, 0x7A}},
    {'H', {0x7F, 0x08, 0x08, 0x08, 0x7F}},
    {'I', {0x00, 0x41, 0x7F, 0x41, 0x00}},
    {'J', {0x20, 0x40, 0x41, 0x3F, 0x01}},
    {'K', {0x7F, 0x08, 0x14, 0x22, 0x41}},
    {'L', {0x7F, 0x40, 0x40, 0x40, 0x40}},
    {'M', {0x7F, 0x02, 0x0C, 0x02, 0x7F}},
    {'N', {0x7F, 0x04, 0x08, 0x10, 0x7F}},
    {'O', {0x3E, 0x41, 0x41, 0x41, 0x3E}},
    {'P', {0x7F, 0x09, 0x09, 0x09, 0x06}},
    {'Q', {0x3E, 0x41, 0x51, 0x21, 0x5E}},
    {'R', {0x7F, 0x09, 0x19, 0x29, 0x46}},
    {'S', {0x46, 0x49, 0x49, 0x49, 0x31}},
    {'T', {0x01, 0x01, 0x7F, 0x01, 0x01}},
    {'U', {0x3F, 0x40, 0x40, 0x40, 0x3F}},
    {'V', {0x1F, 0x20, 0x40, 0x20, 0x1F}},
    {'W', {0x3F, 0x40, 0x38, 0x40, 0x3F}},
    {'X', {0x63, 0x14, 0x08, 0x14, 0x63}},
    {'Y', {0x07, 0x08, 0x70, 0x08, 0x07}},
    {'Z', {0x61, 0x51, 0x49, 0x45, 0x43}},
    {'[', {0x00, 0x7F, 0x41, 0x41, 0x00}},
    {']', {0x00, 0x41, 0x41, 0x7F, 0x00}},
    {'_', {0x40, 0x40, 0x40, 0x40, 0x40}},
    {'|', {0x00, 0x00, 0x7F, 0x00, 0x00}},
};

const std::uint8_t* lookup_glyph(char raw) {
    const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(raw)));
    for (const auto& g : kFont) {
        if (g.ch == c) return g.col;
    }
    return kFont[0].col;
}

class Canvas {
public:
    explicit Canvas(std::vector<std::uint8_t>& buf) : buf_(buf) {
        buf_.assign(static_cast<std::size_t>(kOverlayWidth) * kOverlayHeight * 4u, 0u);
    }

    void blend_px(int x, int y, Color c) {
        if (x < 0 || y < 0 || x >= kOverlayWidth || y >= kOverlayHeight || c.a == 0u) return;
        const std::size_t idx = (static_cast<std::size_t>(y) * kOverlayWidth + static_cast<std::size_t>(x)) * 4u;
        if (c.a == 255u || buf_[idx + 3u] == 0u) {
            buf_[idx + 0u] = c.r;
            buf_[idx + 1u] = c.g;
            buf_[idx + 2u] = c.b;
            buf_[idx + 3u] = c.a;
            return;
        }
        const int sa = c.a;
        const int da = buf_[idx + 3u];
        const int out_a = sa + (da * (255 - sa)) / 255;
        if (out_a <= 0) return;
        buf_[idx + 0u] = static_cast<std::uint8_t>((c.r * sa + buf_[idx + 0u] * (255 - sa)) / 255);
        buf_[idx + 1u] = static_cast<std::uint8_t>((c.g * sa + buf_[idx + 1u] * (255 - sa)) / 255);
        buf_[idx + 2u] = static_cast<std::uint8_t>((c.b * sa + buf_[idx + 2u] * (255 - sa)) / 255);
        buf_[idx + 3u] = static_cast<std::uint8_t>(std::min(255, out_a));
    }

    void fill_rect(int x, int y, int w, int h, Color c) {
        for (int yy = y; yy < y + h; ++yy) {
            for (int xx = x; xx < x + w; ++xx) blend_px(xx, yy, c);
        }
    }

    void draw_rect(int x, int y, int w, int h, Color c) {
        fill_rect(x, y, w, 1, c);
        fill_rect(x, y + h - 1, w, 1, c);
        fill_rect(x, y, 1, h, c);
        fill_rect(x + w - 1, y, 1, h, c);
    }

    void fill_circle(int cx, int cy, int r, Color c) {
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (dx * dx + dy * dy <= r * r) blend_px(cx + dx, cy + dy, c);
            }
        }
    }

    void draw_text_xy(int x, int y, std::string_view text, Color c, int scale_x, int scale_y, int advance_x = 0) {
        int cur_x = x;
        const int step = advance_x > 0 ? advance_x : (6 * scale_x);
        for (const char ch : text) {
            const std::uint8_t* cols = lookup_glyph(ch);
            for (int col = 0; col < 5; ++col) {
                const std::uint8_t bits = cols[col];
                for (int row = 0; row < 7; ++row) {
                    if ((bits & (1u << row)) != 0u) {
                        fill_rect(cur_x + col * scale_x, y + row * scale_y, scale_x, scale_y, c);
                    }
                }
            }
            cur_x += step;
        }
    }

    void draw_text(int x, int y, std::string_view text, Color c, int scale = 1) {
        draw_text_xy(x, y, text, c, scale, scale);
    }

    int text_width(std::string_view text, int scale = 1) const {
        return text.empty() ? 0 : static_cast<int>(text.size()) * 6 * scale - scale;
    }

private:
    std::vector<std::uint8_t>& buf_;
};

void draw_async_screen(Canvas& cv, const AsyncOverlayView& view) {
    // Full-screen dark cyber-matrix backdrop with subtle scanlines (Coded Arms aesthetic)
    cv.fill_rect(0, 0, kOverlayWidth, kOverlayHeight, Color{3, 10, 8, 232});
    for (int y = 0; y < kOverlayHeight; y += 3) {
        cv.fill_rect(0, y, kOverlayWidth, 1, Color{0, 28, 18, 42});
    }

    // Main terminal panel
    constexpr int px = 22;
    constexpr int py = 14;
    constexpr int pw = 436;
    constexpr int ph = 244;
    cv.fill_rect(px, py, pw, ph, Color{6, 18, 14, 244});
    cv.draw_rect(px, py, pw, ph, Color{0, 230, 118, 220});
    cv.draw_rect(px + 2, py + 2, pw - 4, ph - 4, Color{0, 120, 74, 140});

    // Header bar
    cv.fill_rect(px + 3, py + 3, pw - 6, 22, Color{0, 56, 36, 220});
    cv.draw_text(px + 10, py + 10, "A.I.D.A. // ASYNC ONLINE NETWORK", Color{110, 255, 180, 255}, 1);
    const std::string badge = view.online_enabled ? "ONLINE" : "OFFLINE";
    const int bw = cv.text_width(badge) + 18;
    cv.fill_rect(px + pw - bw - 10, py + 7, bw, 14,
                 view.online_enabled ? Color{0, 90, 48, 230} : Color{45, 52, 50, 220});
    cv.fill_circle(px + pw - bw - 2, py + 14, 3,
                   view.online_enabled ? Color{0, 255, 130, 255} : Color{140, 155, 150, 255});
    cv.draw_text(px + pw - bw + 4, py + 10, badge,
                 view.online_enabled ? Color{190, 255, 220, 255} : Color{190, 200, 198, 255}, 1);

    // Concise, expressive explanation (Offline vs Online Async + echo reward)
    cv.draw_text(px + 12, py + 34, "OFFLINE: STANDARD CODED ARMS - LEVELS RANDOMIZED EACH TIME.",
                 Color{170, 225, 200, 255}, 1);
    cv.draw_text(px + 12, py + 45, "ONLINE: ROTATING SHARED SEEDS - MEET OTHER PLAYERS' ECHOES.",
                 Color{120, 255, 190, 255}, 1);
    cv.draw_text(px + 12, py + 56, "FIND AN ECHO FOR +10 HP OR AMMO. ZERO CALLS WHEN OFFLINE.",
                 Color{140, 210, 180, 255}, 1);

    // Monthly cycle telemetry box
    constexpr int bx = px + 12;
    constexpr int by = py + 70;
    constexpr int bw_box = pw - 24;
    constexpr int bh_box = 68;
    cv.fill_rect(bx, by, bw_box, bh_box, Color{4, 24, 18, 230});
    cv.draw_rect(bx, by, bw_box, bh_box, Color{0, 165, 95, 180});

    const std::string month_str = view.cycle.month_id.empty() ? "----" : view.cycle.month_id;
    const std::string seed_str = view.cycle.seed_code.empty() ? "---" : view.cycle.seed_code;
    const std::string timer_str = format_countdown(view.cycle.remaining_sec);

    cv.draw_text(bx + 10, by + 9, "MONTHLY CYCLE: " + month_str, Color{110, 255, 180, 255}, 1);
    cv.draw_text(bx + 215, by + 9, "SEED: " + seed_str, Color{255, 235, 130, 255}, 1);

    const char* sync_label = !view.online_enabled ? "OFFLINE" : (view.sync_in_flight ? "UPDATING" : (view.cycle.synced ? "LIVE" : "LOCAL"));
    cv.draw_text(bx + 10, by + 24, "EXPIRES IN: " + timer_str, Color{190, 245, 220, 255}, 1);
    cv.draw_text(bx + 215, by + 24, std::string("SYNC: ") + sync_label,
                 (view.online_enabled && view.cycle.synced) ? Color{0, 245, 135, 255} : Color{165, 195, 180, 255}, 1);

    const std::string ghosts_line = "GHOSTS: " + std::to_string(view.cycle.total_echoes) +
                                    "  AGENTS: " + std::to_string(view.cycle.unique_agents) +
                                    "  NICK: " + sanitize_agent_name(view.sidecar.agent_name);
    cv.draw_text(bx + 10, by + 39, ghosts_line, Color{180, 245, 215, 255}, 1);

    const std::string stats_line = "YOUR STATS - SEEN: " + std::to_string(view.sidecar.echoes_seen) +
                                   "  AVENGED: " + std::to_string(view.sidecar.echoes_avenged) +
                                   "  SHARED: " + std::to_string(view.sidecar.echoes_shared);
    cv.draw_text(bx + 10, by + 53, stats_line, Color{125, 200, 175, 255}, 1);

    // Interactive mode toggle box
    constexpr int tx = px + 12;
    constexpr int ty = py + 148;
    constexpr int tw = pw - 24;
    constexpr int th = 44;
    const Color border_col = view.toggle_locked
                                 ? Color{180, 120, 45, 200}
                                 : (view.online_enabled ? Color{0, 255, 135, 240} : Color{120, 155, 145, 200});
    cv.fill_rect(tx, ty, tw, th, view.toggle_locked ? Color{26, 20, 10, 225} : Color{6, 36, 24, 235});
    cv.draw_rect(tx, ty, tw, th, border_col);

    cv.draw_text(tx + 10, ty + 9, "MODE:", Color{185, 235, 210, 255}, 1);
    const std::string mode_val = view.online_enabled ? "> ONLINE ASYNC (ACTIVE) <" : "> OFFLINE (LOCAL ONLY) <";
    cv.draw_text(tx + 54, ty + 9, mode_val,
                 view.online_enabled ? Color{0, 255, 140, 255} : Color{210, 220, 215, 255}, 1);

    if (view.toggle_locked) {
        cv.draw_text(tx + 10, ty + 25, "LOCKED: SAVE LOADED - RETURN TO MAIN MENU TO CHANGE",
                     Color{255, 195, 95, 255}, 1);
    } else {
        cv.draw_text(tx + 10, ty + 25, "PRESS [CROSS / ENTER] TO SWITCH ONLINE / OFFLINE",
                     Color{140, 225, 185, 255}, 1);
    }

    if (!view.status_line.empty()) {
        cv.draw_text(px + 12, py + 202, view.status_line, Color{140, 220, 190, 230}, 1);
    }

    // Footer bar
    cv.fill_rect(px + 3, py + ph - 22, pw - 6, 19, Color{4, 28, 20, 220});
    cv.draw_text(px + 12, py + ph - 16, "[X/ENTER] TOGGLE   [O/ESC] BACK TO MAIN MENU",
                 Color{150, 235, 195, 255}, 1);
}

void draw_main_menu_entry(Canvas& cv, const AsyncOverlayView& view) {
    // Matches Coded Arms' native Title Disp::GameSelect typography and palette:
    //   Row 0 "New Game"     : x=210, y=177
    //   Row 1 "Load Game"    : x=210, y=197
    //   Row 2 "Async Online" : x=210, y=217 (20px spacing, 1x2 tall condensed phosphor font,
    //                          Konami exact colors: #77FFAC unselected, #FFA737 selected,
    //                          with Konami's own real animated 3x3 dot cursor at x=194..206!)
    constexpr int x = 210;
    constexpr int y = 216;
    const bool sel = view.main_menu_entry_selected;
    const Color fg = sel ? Color{255, 167, 55, 255} : Color{119, 255, 172, 245};
    const Color shadow{0, 12, 8, 170};

    cv.draw_text_xy(x + 1, y + 1, "ASYNC ONLINE", shadow, 1, 2, 7);
    cv.draw_text_xy(x, y, "ASYNC ONLINE", fg, 1, 2, 7);

    // Subtle live status tag to the right of the entry ("● ON" / "OFF")
    const bool on = view.online_enabled;
    const int tag_x = x + 12 * 7 + 8;
    cv.fill_circle(tag_x + 2, y + 6, 2, on ? Color{0, 255, 130, 255} : Color{125, 155, 145, 200});
    cv.draw_text(tag_x + 8, y + 3, on ? "ON" : "OFF",
                 on ? Color{119, 255, 172, 235} : Color{145, 175, 165, 200}, 1);
}

void draw_desktop_online_pill(Canvas& cv, const AsyncOverlayView& view) {
    // Top-left corner: [ 60 FPS ] [ ● ONLINE ] so Coded Arms' top-right minimap & level stay 100% clear.
    const std::string fps_str = std::to_string(std::max(0, view.desktop_fps)) + " FPS";
    const int fps_w = cv.text_width(fps_str) + 12;
    const int on_w = cv.text_width("ONLINE") + 20;
    const int gap = 4;
    constexpr int fps_x = 6;
    const int on_x = fps_x + fps_w + gap;
    constexpr int y = 5;
    constexpr int h = 15;

    cv.fill_rect(fps_x, y, fps_w, h, Color{5, 18, 14, 185});
    cv.draw_rect(fps_x, y, fps_w, h, Color{0, 190, 110, 180});
    cv.draw_text(fps_x + 6, y + 4, fps_str, Color{190, 250, 220, 240}, 1);

    cv.fill_rect(on_x, y, on_w, h, Color{4, 34, 20, 205});
    cv.draw_rect(on_x, y, on_w, h, Color{0, 240, 125, 230});
    cv.fill_circle(on_x + 7, y + 7, 3, Color{0, 255, 130, 255});
    cv.draw_text(on_x + 14, y + 4, "ONLINE", Color{175, 255, 210, 255}, 1);
}

void draw_intel_banner(Canvas& cv, const AsyncOverlayView& view) {
    if (view.intel_banner.empty() || view.intel_alpha <= 0.02f) return;
    const auto a = static_cast<std::uint8_t>(std::clamp(view.intel_alpha, 0.0f, 1.0f) * 235.0f);
    std::string text = view.intel_banner;
    if (text.size() > 68u) text.resize(68u);
    const int tw = cv.text_width(text);
    const int bw = std::min(kOverlayWidth - 20, tw + 22);
    const int bx = (kOverlayWidth - bw) / 2;
    constexpr int by = 24;
    constexpr int bh = 18;

    cv.fill_rect(bx, by, bw, bh, Color{4, 22, 16, static_cast<std::uint8_t>(a * 85 / 100)});
    cv.draw_rect(bx, by, bw, bh, Color{0, 245, 130, a});
    cv.fill_circle(bx + 8, by + 9, 2, Color{0, 255, 140, a});
    cv.draw_text(bx + 15, by + 6, text, Color{205, 255, 225, a}, 1);
}

}  // namespace

bool render_async_overlay(const AsyncOverlayView& view, std::vector<std::uint8_t>& rgba_out) {
    const bool any_visible = view.show_async_screen || view.show_main_menu_entry ||
                             (view.show_desktop_online_pill && view.online_enabled) ||
                             (!view.intel_banner.empty() && view.intel_alpha > 0.02f);
    if (!any_visible) {
        rgba_out.clear();
        return false;
    }

    Canvas cv(rgba_out);
    if (view.show_async_screen) {
        draw_async_screen(cv, view);
        return true;
    }
    if (view.show_main_menu_entry) {
        draw_main_menu_entry(cv, view);
    }
    if (view.show_desktop_online_pill && view.online_enabled) {
        draw_desktop_online_pill(cv, view);
    }
    if (!view.intel_banner.empty() && view.intel_alpha > 0.02f) {
        draw_intel_banner(cv, view);
    }
    return true;
}

}  // namespace coded2k5
