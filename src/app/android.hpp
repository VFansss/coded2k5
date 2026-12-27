#pragma once

#include <cstdint>
#include <filesystem>

namespace coded2k5 {

class AsyncRuntime;

struct AndroidInput {
    std::uint32_t buttons = 0;
    std::uint8_t x = 128;
    std::uint8_t y = 128;
    float aim_dx = 0.0f;
    float aim_dy = 0.0f;
};

namespace android {

void init_logging();
std::filesystem::path disc_path();
std::filesystem::path memstick_path();
AndroidInput take_touch_input();
void notify_gameplay(bool in_gameplay);
void notify_physical_input();
void report_fps(float fps, bool jit_active);
int target_fps();
void notify_async_online(bool online);
void pump_async_http(AsyncRuntime& async);

}  // namespace android

}  // namespace coded2k5
