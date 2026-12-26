#pragma once

#include "async_runtime.hpp"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace coded2k5 {

// Minimal non-blocking HTTP client for Desktop async multiplayer (WinHTTP on Windows,
// silent offline-safe fallback elsewhere). Makes 0 network calls unless submit() is called.
class AsyncHttpClient {
public:
    using Callback = std::function<void(std::uint64_t id, int status, std::string body)>;

    AsyncHttpClient(std::string base_url, Callback on_response);
    ~AsyncHttpClient();

    AsyncHttpClient(const AsyncHttpClient&) = delete;
    AsyncHttpClient& operator=(const AsyncHttpClient&) = delete;

    void submit(AsyncHttpRequest req);

private:
    void worker_loop();

    std::string base_url_;
    Callback on_response_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<AsyncHttpRequest> queue_;
    bool stop_ = false;
    std::thread worker_;
};

}  // namespace coded2k5
