#include "core/file.hpp"

#include "core/crc32.hpp"

#include <algorithm>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace imbk {

File::File(const std::filesystem::path& path) : path_(path), in_(path, std::ios::binary) {
    if (!in_) throw std::runtime_error("cannot open " + path.string());
    size_ = std::filesystem::file_size(path);
}

void File::read(std::uint64_t offset, void* dst, std::size_t size) const {
    if (offset > size_ || size > size_ - offset) throw FormatError("read past end of " + path_.string());
    in_.clear();
    in_.seekg(static_cast<std::streamoff>(offset));
    in_.read(static_cast<char*>(dst), static_cast<std::streamsize>(size));
    if (!in_) throw std::runtime_error("I/O error while reading " + path_.string());
}

Slice::Slice(std::shared_ptr<const File> file, std::uint64_t offset, std::uint64_t size)
    : file_(std::move(file)), offset_(offset), size_(size) {
    if (offset > file_->size() || size > file_->size() - offset)
        throw FormatError("slice out of bounds in " + file_->path().string());
}

Slice Slice::wholeFile(const std::filesystem::path& path) {
    auto file = std::make_shared<const File>(path);
    const auto size = file->size();
    return Slice(std::move(file), 0, size);
}

Bytes Slice::read(std::uint64_t offset, std::size_t size) const {
    if (offset > size_ || size > size_ - offset) throw FormatError("read past end of slice");
    Bytes out(size);
    if (size) file_->read(offset_ + offset, out.data(), size);
    return out;
}

Bytes Slice::readAll() const { return read(0, static_cast<std::size_t>(size_)); }

Slice Slice::sub(std::uint64_t offset, std::uint64_t size) const {
    if (offset > size_ || size > size_ - offset) throw FormatError("sub-slice out of bounds");
    return Slice(file_, offset_ + offset, size);
}

std::uint32_t Slice::copyTo(const std::filesystem::path& dst, const std::function<void(std::size_t)>& onBytes) const {
    const auto part = std::filesystem::path(dst).concat(".part");
    std::uint32_t crc = 0;
    // A name left behind may be a hard link to something else: writing starts with a new file.
    std::filesystem::remove(part);
    {
        std::ofstream out(part, std::ios::binary);
        if (!out) throw std::runtime_error("cannot create " + part.string());
        constexpr std::size_t kChunk = 8 << 20;
        Bytes buf;
        for (std::uint64_t done = 0; done < size_;) {
            const auto n = static_cast<std::size_t>(std::min<std::uint64_t>(kChunk, size_ - done));
            buf.resize(n);
            file_->read(offset_ + done, buf.data(), n);
            crc = crc32(buf, crc);
            out.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(n));
            if (!out) break; // disk full: stop at once
            done += n;
            if (onBytes) onBytes(n);
        }
        out.close();
        if (!out) {
            std::error_code ec;
            std::filesystem::remove(part, ec); // give the space back
            throw std::runtime_error("write error on " + part.string() + " (disk full?)");
        }
    }
    flushToDisk(part);
    replaceFile(part, dst);
    return crc;
}

std::uint32_t Slice::crc(const std::function<void(std::size_t)>& onBytes) const {
    constexpr std::size_t kChunk = 8 << 20;
    std::uint32_t c = 0;
    Bytes buf;
    for (std::uint64_t done = 0; done < size_;) {
        const auto n = static_cast<std::size_t>(std::min<std::uint64_t>(kChunk, size_ - done));
        buf.resize(n);
        file_->read(offset_ + done, buf.data(), n);
        c = crc32(buf, c);
        done += n;
        if (onBytes) onBytes(n);
    }
    return c;
}

#ifdef _WIN32

void flushToDisk(const std::filesystem::path& file) {
    const HANDLE h = CreateFileW(file.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                 nullptr, OPEN_EXISTING, 0, nullptr);
    // Some file systems have nothing to flush; a real write error must not pass for a complete file.
    DWORD err = h == INVALID_HANDLE_VALUE || !FlushFileBuffers(h) ? GetLastError() : 0;
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    if (err && err != ERROR_INVALID_FUNCTION && err != ERROR_NOT_SUPPORTED)
        throw std::runtime_error("write error on " + file.string() + " (Windows error " + std::to_string(err) + ")");
}

void replaceFile(const std::filesystem::path& from, const std::filesystem::path& to) {
    // Files copied from a mounted disc keep the read-only attribute, which blocks replacing them.
    const DWORD attr = GetFileAttributesW(to.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_READONLY))
        SetFileAttributesW(to.c_str(), attr & ~static_cast<DWORD>(FILE_ATTRIBUTE_READONLY));
    DWORD err = 0;
    for (int attempt = 0; attempt < 30; ++attempt) {
        if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return;
        err = GetLastError();
        if (err != ERROR_ACCESS_DENIED && err != ERROR_SHARING_VIOLATION && err != ERROR_LOCK_VIOLATION) break;
        Sleep(100);
    }
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_READONLY)) SetFileAttributesW(to.c_str(), attr);
    throw std::runtime_error("cannot replace " + to.string() + " (Windows error " + std::to_string(err) + ")");
}

#else

void flushToDisk(const std::filesystem::path&) {}
void replaceFile(const std::filesystem::path& from, const std::filesystem::path& to) { std::filesystem::rename(from, to); }

#endif

} // namespace imbk
