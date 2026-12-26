#pragma once

#include "core/binary.hpp"

#include <filesystem>
#include <functional>
#include <fstream>
#include <memory>

namespace imbk {

// Read-only random access to a file on disk (the ISO can be ~10 GB, so nothing is loaded eagerly).
class File {
public:
    explicit File(const std::filesystem::path& path);

    const std::filesystem::path& path() const { return path_; }
    std::uint64_t size() const { return size_; }
    void read(std::uint64_t offset, void* dst, std::size_t size) const;

private:
    std::filesystem::path path_;
    std::uint64_t size_ = 0;
    mutable std::ifstream in_;
};

// A byte range inside a File: a whole file on disk, a file inside the ISO, or an entry inside an archive.
class Slice {
public:
    Slice() = default;
    Slice(std::shared_ptr<const File> file, std::uint64_t offset, std::uint64_t size);
    static Slice wholeFile(const std::filesystem::path& path);

    std::uint64_t size() const { return size_; }
    Bytes read(std::uint64_t offset, std::size_t size) const;
    Bytes readAll() const;
    Slice sub(std::uint64_t offset, std::uint64_t size) const;
    // Copies to `dst` through a temporary "<dst>.part" that is flushed to disk and then renamed, so a file under
    // its final name is always complete. `onBytes` (optional) is called after each block with its size.
    // Returns the CRC32 of the data.
    std::uint32_t copyTo(const std::filesystem::path& dst, const std::function<void(std::size_t)>& onBytes = {}) const;
    std::uint32_t crc(const std::function<void(std::size_t)>& onBytes = {}) const; // CRC32 without copying

private:
    std::shared_ptr<const File> file_;
    std::uint64_t offset_ = 0;
    std::uint64_t size_ = 0;
};

// Forces a finished file's contents to the disk (no-op where unsupported).
// Throws when Windows reports that the data could not be written.
void flushToDisk(const std::filesystem::path& file);
// Atomically renames `from` over `to`. Waits out short locks by antivirus or indexing software.
void replaceFile(const std::filesystem::path& from, const std::filesystem::path& to);

} // namespace imbk
