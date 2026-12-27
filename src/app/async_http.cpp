#include "async_http.hpp"

#include <utility>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#endif

namespace coded2k5 {
namespace {

#if defined(_WIN32)
std::wstring to_wide(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

int perform_winhttp(const std::string& base_url, const AsyncHttpRequest& req, std::string& out_body) {
    out_body.clear();
    if (base_url.empty()) return 0;
    const std::string full_url = base_url + req.path;
    const std::wstring wurl = to_wide(full_url);

    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{};
    wchar_t path[1024]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(wurl.c_str(), static_cast<DWORD>(wurl.size()), 0, &uc)) return 0;

    HINTERNET session = WinHttpOpen(L"coded2k5/0.2", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return 0;
    WinHttpSetTimeouts(session, 4000, 4000, 4000, 4000);

    HINTERNET connect = WinHttpConnect(session, host, uc.nPort, 0);
    if (!connect) {
        WinHttpCloseHandle(session);
        return 0;
    }

    const std::wstring wmethod = to_wide(req.method);
    const DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0u;
    HINTERNET request = WinHttpOpenRequest(connect, wmethod.c_str(), path, nullptr,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!request) {
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return 0;
    }

    const wchar_t* headers = (req.method == "POST") ? L"Content-Type: application/json\r\n" : WINHTTP_NO_ADDITIONAL_HEADERS;
    const DWORD header_len = (req.method == "POST") ? static_cast<DWORD>(-1) : 0u;
    void* body_ptr = req.body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(req.body.data());
    const DWORD body_len = static_cast<DWORD>(req.body.size());

    int status = 0;
    if (WinHttpSendRequest(request, headers, header_len, body_ptr, body_len, body_len, 0) &&
        WinHttpReceiveResponse(request, nullptr)) {
        DWORD code = 0;
        DWORD code_sz = sizeof(code);
        if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &code, &code_sz, WINHTTP_NO_HEADER_INDEX)) {
            status = static_cast<int>(code);
        }
        DWORD avail = 0;
        while (WinHttpQueryDataAvailable(request, &avail) && avail > 0 && out_body.size() < 65536u) {
            const DWORD chunk = avail > 4096u ? 4096u : avail;
            const std::size_t prev = out_body.size();
            out_body.resize(prev + chunk);
            DWORD read = 0;
            if (!WinHttpReadData(request, out_body.data() + prev, chunk, &read) || read == 0) {
                out_body.resize(prev);
                break;
            }
            out_body.resize(prev + read);
        }
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return status;
}
#endif

}  // namespace

AsyncHttpClient::AsyncHttpClient(std::string base_url, Callback on_response)
    : base_url_(std::move(base_url)), on_response_(std::move(on_response)) {
    while (!base_url_.empty() && base_url_.back() == '/') base_url_.pop_back();
    worker_ = std::thread([this] { worker_loop(); });
}

AsyncHttpClient::~AsyncHttpClient() {
    {
        std::lock_guard lock(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void AsyncHttpClient::submit(AsyncHttpRequest req) {
    {
        std::lock_guard lock(mutex_);
        if (stop_ || queue_.size() >= 16u) return;
        queue_.push_back(std::move(req));
    }
    cv_.notify_one();
}

void AsyncHttpClient::worker_loop() {
    for (;;) {
        AsyncHttpRequest req;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [this] { return stop_ || !queue_.empty(); });
            if (stop_) break;
            req = std::move(queue_.front());
            queue_.pop_front();
        }
        std::string body;
        int status = 0;
#if defined(_WIN32)
        status = perform_winhttp(base_url_, req, body);
#else
        (void)base_url_;
#endif
        if (on_response_) {
            on_response_(req.id, status, std::move(body));
        }
    }
}

}  // namespace coded2k5
