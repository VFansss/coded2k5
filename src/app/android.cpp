#ifdef __ANDROID__
#include "android.hpp"

#include <android/log.h>
#include <jni.h>

#include <atomic>
#include <iostream>
#include <mutex>
#include <streambuf>
#include <string>

namespace {

class LogcatBuf final : public std::streambuf {
public:
    explicit LogcatBuf(int prio) : prio_(prio) {}
protected:
    int overflow(int c) override {
        if (c == '\n' || c == EOF) {
            if (!line_.empty()) {
                __android_log_write(prio_, "coded2k5", line_.c_str());
                line_.clear();
            }
        } else {
            line_.push_back(static_cast<char>(c));
        }
        return c;
    }
private:
    int prio_;
    std::string line_;
};

std::mutex g_mutex;
std::string g_disc_path;
std::string g_ms_path;
std::uint32_t g_touch_buttons = 0;
std::uint8_t g_touch_x = 128;
std::uint8_t g_touch_y = 128;
float g_aim_dx = 0.0f;
float g_aim_dy = 0.0f;
std::atomic<bool> g_in_gameplay{false};
std::atomic<bool> g_physical_pulse{false};
std::atomic<float> g_fps{0.0f};
std::atomic<bool> g_jit{false};
std::atomic<int> g_target_fps{60};

}  // namespace

namespace coded2k5::android {

void init_logging() {
    static LogcatBuf out_buf(ANDROID_LOG_INFO);
    static LogcatBuf err_buf(ANDROID_LOG_WARN);
    std::cout.rdbuf(&out_buf);
    std::cerr.rdbuf(&err_buf);
}

std::filesystem::path disc_path() {
    std::lock_guard lock(g_mutex);
    return g_disc_path;
}

std::filesystem::path memstick_path() {
    std::lock_guard lock(g_mutex);
    return g_ms_path;
}

AndroidInput take_touch_input() {
    std::lock_guard lock(g_mutex);
    AndroidInput out{g_touch_buttons, g_touch_x, g_touch_y, g_aim_dx, g_aim_dy};
    g_aim_dx = 0.0f;
    g_aim_dy = 0.0f;
    return out;
}

void notify_gameplay(bool in_gameplay) { g_in_gameplay.store(in_gameplay, std::memory_order_relaxed); }
void notify_physical_input() { g_physical_pulse.store(true, std::memory_order_relaxed); }
void report_fps(float fps, bool jit_active) {
    g_fps.store(fps, std::memory_order_relaxed);
    g_jit.store(jit_active, std::memory_order_relaxed);
}
int target_fps() { return g_target_fps.load(std::memory_order_relaxed); }

}  // namespace coded2k5::android

extern "C" {

JNIEXPORT void JNICALL Java_org_coded2k5_app_GameActivity_nativeSetPaths(
    JNIEnv* env, jclass, jstring disc, jstring ms) {
    const char* d = env->GetStringUTFChars(disc, nullptr);
    const char* m = env->GetStringUTFChars(ms, nullptr);
    {
        std::lock_guard lock(g_mutex);
        g_disc_path = d ? d : "";
        g_ms_path = m ? m : "";
    }
    if (d) env->ReleaseStringUTFChars(disc, d);
    if (m) env->ReleaseStringUTFChars(ms, m);
}

JNIEXPORT void JNICALL Java_org_coded2k5_app_GameActivity_nativeSetTouchPad(
    JNIEnv*, jclass, jint buttons, jint lx, jint ly, jfloat aim_dx, jfloat aim_dy) {
    std::lock_guard lock(g_mutex);
    g_touch_buttons = static_cast<std::uint32_t>(buttons);
    g_touch_x = static_cast<std::uint8_t>(lx);
    g_touch_y = static_cast<std::uint8_t>(ly);
    g_aim_dx += aim_dx;
    g_aim_dy += aim_dy;
}

JNIEXPORT jboolean JNICALL Java_org_coded2k5_app_GameActivity_nativeInGameplay(JNIEnv*, jclass) {
    return g_in_gameplay.load(std::memory_order_relaxed) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_org_coded2k5_app_GameActivity_nativeConsumePhysicalInput(JNIEnv*, jclass) {
    return g_physical_pulse.exchange(false, std::memory_order_relaxed) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jfloat JNICALL Java_org_coded2k5_app_GameActivity_nativeGetFps(JNIEnv*, jclass) {
    return g_fps.load(std::memory_order_relaxed);
}

JNIEXPORT void JNICALL Java_org_coded2k5_app_GameActivity_nativeSetTargetFps(JNIEnv*, jclass, jint fps) {
    g_target_fps.store(fps <= 30 ? 30 : 60, std::memory_order_relaxed);
}

}  // extern "C"
#endif
