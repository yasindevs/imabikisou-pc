// The official RPCS3 build the launcher can fetch by itself, and the download.
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace launcher {

// One published build, tested with this game and pinned: the file is used only
// if it is exactly this one. Its address, size and SHA-256 come from
// https://github.com/RPCS3/rpcs3-binaries-win/releases
struct Rpcs3Build {
    static constexpr const char* version = "0.0.43";
    static constexpr const wchar_t* host = L"github.com";
    static constexpr const wchar_t* path =
        L"/RPCS3/rpcs3-binaries-win/releases/download/build-ce1077893a07011b42085a49ced82c0678828f66/"
        L"rpcs3-v0.0.43-20288-ce107789_win64_msvc.7z";
    static constexpr std::uint64_t size = 38944468;
    static constexpr const char* sha256 = "143b310ac2b4b09efdd598cfdbd4a8c1e59c1e997bd640eaf8c09425734dc7c7";
};

struct Download {
    std::vector<std::uint8_t> data;
    std::string error;   // empty on success
};

// Fetches https://<host><path> into memory, following https redirections only.
// Never reads more than `size` bytes, and fails if fewer come unless `exact` is
// false. `progress` gets the bytes so far.
Download download(const wchar_t* host, const wchar_t* path, std::uint64_t size, const std::atomic<bool>& cancel,
                  const std::function<void(std::uint64_t)>& progress, bool exact = true);

} // namespace launcher
