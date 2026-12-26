#include "settings.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace coded2k5 {

void Settings::load(const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in) return;
    std::string line;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string val = line.substr(eq + 1);
        if (key == "frame_rate") target_fps = (val == "30") ? 30 : 60;
        else if (key == "scale") scale = std::clamp(std::atoi(val.c_str()), 0, 4);
        else if (key == "show_fps") show_fps = (val == "1" || val == "true");
        else if (key == "fullscreen") fullscreen = (val == "1" || val == "true");
        else if (key == "skip_intro") skip_intro = (val == "1" || val == "true");
        else if (key == "smooth_aim") smooth_aim = !(val == "0" || val == "false");
        else if (key == "invert_y") invert_y = (val == "1" || val == "true");
        else if (key == "aim_sensitivity") aim_sensitivity = std::clamp(std::strtof(val.c_str(), nullptr), 0.2f, 4.0f);
        else if (key == "debug_mode") debug_mode = (val == "1" || val == "true");
    }
}

void Settings::save(const std::filesystem::path& file) const {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::trunc);
    if (!out) return;
    out << "frame_rate=" << (target_fps <= 30 ? 30 : 60) << '\n'
        << "scale=" << scale << '\n'
        << "show_fps=" << (show_fps ? 1 : 0) << '\n'
        << "fullscreen=" << (fullscreen ? 1 : 0) << '\n'
        << "skip_intro=" << (skip_intro ? 1 : 0) << '\n'
        << "smooth_aim=" << (smooth_aim ? 1 : 0) << '\n'
        << "invert_y=" << (invert_y ? 1 : 0) << '\n'
        << "aim_sensitivity=" << aim_sensitivity << '\n'
        << "debug_mode=" << (debug_mode ? 1 : 0) << '\n';
}

}  // namespace coded2k5
