#ifdef __ANDROID__
#include "android.hpp"
#include "async_runtime.hpp"

#include <android/log.h>
#include <jni.h>

#include <atomic>
#include <deque>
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
std::atomic<bool> g_async_online{false};

struct AsyncHttpResp {
    std::uint64_t id = 0;
    int status = 0;
    std::string body;
};
std::deque<coded2k5::AsyncHttpRequest> g_async_out;
std::deque<AsyncHttpResp> g_async_in;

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
void notify_async_online(bool online) { g_async_online.store(online, std::memory_order_relaxed); }

void pump_async_http(coded2k5::AsyncRuntime& async) {
    while (auto req = async.poll_http_request()) {
        std::lock_guard lock(g_mutex);
        if (g_async_out.size() < 16u) g_async_out.push_back(std::move(*req));
    }
    std::deque<AsyncHttpResp> incoming;
    {
        std::lock_guard lock(g_mutex);
        incoming.swap(g_async_in);
    }
    for (auto& resp : incoming) {
        async.deliver_http_response(resp.id, resp.status, std::move(resp.body));
    }
}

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

JNIEXPORT jboolean JNICALL Java_org_coded2k5_app_GameActivity_nativeIsAsyncOnline(JNIEnv*, jclass) {
    return g_async_online.load(std::memory_order_relaxed) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jobjectArray JNICALL Java_org_coded2k5_app_GameActivity_nativePollAsyncRequest(JNIEnv* env, jclass) {
    coded2k5::AsyncHttpRequest req;
    {
        std::lock_guard lock(g_mutex);
        if (g_async_out.empty()) return nullptr;
        req = std::move(g_async_out.front());
        g_async_out.pop_front();
    }
    jclass str_cls = env->FindClass("java/lang/String");
    jobjectArray arr = env->NewObjectArray(4, str_cls, nullptr);
    const std::string id_str = std::to_string(req.id);
    env->SetObjectArrayElement(arr, 0, env->NewStringUTF(id_str.c_str()));
    env->SetObjectArrayElement(arr, 1, env->NewStringUTF(req.method.c_str()));
    env->SetObjectArrayElement(arr, 2, env->NewStringUTF(req.path.c_str()));
    env->SetObjectArrayElement(arr, 3, env->NewStringUTF(req.body.c_str()));
    return arr;
}

JNIEXPORT void JNICALL Java_org_coded2k5_app_GameActivity_nativeDeliverAsyncResponse(
    JNIEnv* env, jclass, jlong id, jint status, jstring body) {
    std::string text;
    if (body != nullptr) {
        const char* chars = env->GetStringUTFChars(body, nullptr);
        if (chars != nullptr) {
            text = chars;
            env->ReleaseStringUTFChars(body, chars);
        }
    }
    std::lock_guard lock(g_mutex);
    if (g_async_in.size() < 16u) {
        g_async_in.push_back(AsyncHttpResp{static_cast<std::uint64_t>(id), static_cast<int>(status), std::move(text)});
    }
}

}  // extern "C"
#endif
