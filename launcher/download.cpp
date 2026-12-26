#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include "download.hpp"

#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <memory>

namespace launcher {

Download download(const wchar_t* host, const wchar_t* path, std::uint64_t size, const std::atomic<bool>& cancel,
                  const std::function<void(std::uint64_t)>& progress, bool exact) {
    struct Close { void operator()(void* h) const { WinHttpCloseHandle(h); } };
    using Handle = std::unique_ptr<void, Close>;
    Download d;
    const auto failed = [&](const char* what) {
        d.error = std::string(what) + " (Windows error " + std::to_string(GetLastError()) + ")";
        d.data.clear();
        return d;
    };
    const Handle session(WinHttpOpen(L"Launcher/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) return failed("no network functions");
    // Short enough that a dead connection is reported while the player is still there.
    WinHttpSetTimeouts(session.get(), 10000, 10000, 15000, 15000);
    const Handle connection(WinHttpConnect(session.get(), host, INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (!connection) return failed("cannot connect");
    const Handle request(WinHttpOpenRequest(connection.get(), L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!request) return failed("cannot connect");
    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    if (!WinHttpSetOption(request.get(), WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof policy)) return failed("cannot connect");
    if (!WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr))
        return failed("cannot reach the server");
    DWORD status = 0, n = sizeof status;
    WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                        &status, &n, WINHTTP_NO_HEADER_INDEX);
    if (status != 200) {
        d.error = "the server answered " + std::to_string(status);
        return d;
    }
    if (exact) d.data.reserve((size_t)size);
    std::vector<std::uint8_t> buffer(64 << 10);
    while (!cancel) {
        DWORD got = 0;
        if (!WinHttpReadData(request.get(), buffer.data(), (DWORD)buffer.size(), &got)) return failed("the connection was lost");
        if (got == 0) break;
        if (got > size - d.data.size()) {
            d.error = "the file is larger than expected";
            d.data.clear();
            return d;
        }
        d.data.insert(d.data.end(), buffer.begin(), buffer.begin() + got);
        progress(d.data.size());
    }
    if (!cancel && exact && d.data.size() != size) {
        d.error = "the file is incomplete";
        d.data.clear();
    }
    return d;
}

} // namespace launcher
