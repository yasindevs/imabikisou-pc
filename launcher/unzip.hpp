// Reads the project's own release package, a plain .zip (stored or deflated).
#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace launcher {

// Gives every file to `on`, with its name exactly as stored: the caller decides
// which names are safe. Every size and checksum is verified. Throws
// std::runtime_error, also when the files would take more than `most` bytes.
void unzip(std::span<const std::uint8_t> archive, std::uint64_t most,
           const std::function<void(const std::string&, std::vector<std::uint8_t>)>& on);

} // namespace launcher
