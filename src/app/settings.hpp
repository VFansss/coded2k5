#pragma once

#include <filesystem>
#include <string>

namespace coded2k5 {

struct Settings {
    int target_fps = 60;       // 60 FPS preselected everywhere
    int scale = 0;             // 0 = auto, 1..4 = internal multiplier
    bool show_fps = false;
    bool fullscreen = false;
    bool skip_intro = false;
    bool smooth_aim = true;    // analog right-stick / mouse / touch-drag aim
    bool invert_y = false;
    float aim_sensitivity = 1.0f;
    bool debug_mode = false;   // isolated ms0_debug save root + debug hotkeys

    void load(const std::filesystem::path& file);
    void save(const std::filesystem::path& file) const;
};

}  // namespace coded2k5
