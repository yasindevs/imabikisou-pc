// Reads the few kinds of .7z archives RPCS3 is published as (LZMA, LZMA2 and
// BCJ2). Windows 11 can open them by itself; Windows 10 cannot.
#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace launcher {

// Gives every file accepted by `wanted` to `write`. Names are UTF-16 with '/'
// between folders, exactly as stored: the caller decides which are safe.
// Blocks without a wanted file are not decoded. Throws std::runtime_error.
void unpack7z(std::span<const std::uint8_t> archive, const std::function<bool(const std::wstring&)>& wanted,
              const std::function<void(const std::wstring&, std::span<const std::uint8_t>)>& write);

} // namespace launcher
