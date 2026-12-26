#include "unzip.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>

#include "core/crc32.hpp"

namespace launcher {
namespace {

using Bytes = std::vector<std::uint8_t>;
using View = std::span<const std::uint8_t>;

[[noreturn]] void broken(const char* what) { throw std::runtime_error(std::string("The archive is damaged: ") + what); }

// --------------------------------------------------------------- deflate ---
// RFC 1951, one bit at a time: a release is small enough.

class Bits {
public:
    explicit Bits(View in) : in_(in) {}
    unsigned take(int n) {
        while (have_ < n) {
            if (at_ == in_.size()) broken("it ends too early");
            bits_ |= (std::uint32_t)in_[at_++] << have_;
            have_ += 8;
        }
        const unsigned v = bits_ & ((1u << n) - 1);
        bits_ >>= n;
        have_ -= n;
        return v;
    }
    View bytes() {  // a stored block: starts at the next whole byte
        bits_ = 0;
        have_ = 0;
        if (in_.size() - at_ < 4) broken("it ends too early");
        const unsigned n = in_[at_] | in_[at_ + 1] << 8, check = in_[at_ + 2] | in_[at_ + 3] << 8;
        at_ += 4;
        if ((n ^ check) != 0xFFFF || in_.size() - at_ < n) broken("a stored block has the wrong length");
        at_ += n;
        return in_.subspan(at_ - n, n);
    }

private:
    View in_;
    size_t at_ = 0;
    std::uint32_t bits_ = 0;
    int have_ = 0;
};

class Codes {
public:
    explicit Codes(std::span<const std::uint8_t> lengths) {
        for (const auto n : lengths) ++count_[n];
        count_[0] = 0;
        int left = 1;
        std::array<int, 16> next{};
        for (int n = 1; n < 16; ++n) {
            left = left * 2 - count_[(size_t)n];
            if (left < 0) broken("impossible codes");
            if (n < 15) next[(size_t)n + 1] = next[(size_t)n] + count_[(size_t)n];
        }
        symbols_.resize(lengths.size());
        for (size_t s = 0; s < lengths.size(); ++s)
            if (lengths[s]) symbols_[(size_t)next[lengths[s]]++] = (std::uint16_t)s;
    }
    unsigned read(Bits& in) const {
        int code = 0, first = 0, index = 0;
        for (size_t n = 1; n < 16; ++n) {
            code |= (int)in.take(1);
            const int count = count_[n];
            if (code - count < first) return symbols_[(size_t)(index + code - first)];
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        broken("an unknown code");
    }

private:
    std::array<int, 16> count_{};
    std::vector<std::uint16_t> symbols_;
};

void compressed(Bits& in, const Codes& letters, const Codes& distances, Bytes& out, size_t size) {
    static constexpr std::array<std::uint16_t, 29> kLength{3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr std::array<std::uint8_t, 29> kLengthBits{0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static constexpr std::array<std::uint16_t, 30> kDistance{1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static constexpr std::array<std::uint8_t, 30> kDistanceBits{0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    for (;;) {
        unsigned s = letters.read(in);
        if (s == 256) return;
        if (s < 256) {
            if (out.size() == size) broken("a file is larger than announced");
            out.push_back((std::uint8_t)s);
            continue;
        }
        if ((s -= 257) >= kLength.size()) broken("an unknown length");
        const size_t length = kLength[s] + in.take(kLengthBits[s]);
        const unsigned d = distances.read(in);
        if (d >= kDistance.size()) broken("an unknown distance");
        const size_t back = kDistance[d] + in.take(kDistanceBits[d]);
        if (back > out.size()) broken("it refers to nothing");
        if (length > size - out.size()) broken("a file is larger than announced");
        for (size_t i = 0; i < length; ++i) out.push_back(out[out.size() - back]);  // may overlap
    }
}

Bytes inflate(View data, size_t size) {
    Bytes out;
    out.reserve(size);
    Bits in(data);
    for (bool last = false; !last;) {
        last = in.take(1) != 0;
        const unsigned kind = in.take(2);
        if (kind == 0) {
            const View raw = in.bytes();
            if (raw.size() > size - out.size()) broken("a file is larger than announced");
            out.insert(out.end(), raw.begin(), raw.end());
        } else if (kind == 1) {
            std::array<std::uint8_t, 288> l{};
            std::array<std::uint8_t, 30> d{};
            for (size_t i = 0; i < l.size(); ++i) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            d.fill(5);
            compressed(in, Codes(l), Codes(d), out, size);
        } else if (kind == 2) {
            static constexpr std::array<std::uint8_t, 19> kOrder{16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            const size_t letters = in.take(5) + 257, distances = in.take(5) + 1, n = in.take(4) + 4;
            if (letters > 286 || distances > 30) broken("impossible codes");
            std::array<std::uint8_t, 19> order{};
            for (size_t i = 0; i < n; ++i) order[kOrder[i]] = (std::uint8_t)in.take(3);
            const Codes lengths(order);
            std::vector<std::uint8_t> all;
            while (all.size() < letters + distances) {
                const unsigned s = lengths.read(in);
                if (s < 16) { all.push_back((std::uint8_t)s); continue; }
                if (s == 16 && all.empty()) broken("impossible codes");
                const std::uint8_t value = s == 16 ? all.back() : 0;
                const size_t times = s == 16 ? 3 + in.take(2) : s == 17 ? 3 + in.take(3) : 11 + in.take(7);
                all.insert(all.end(), times, value);
            }
            if (all.size() != letters + distances || !all[256]) broken("impossible codes");
            compressed(in, Codes(std::span(all).first(letters)), Codes(std::span(all).subspan(letters)), out, size);
        } else broken("an unknown kind of block");
    }
    return out;
}

// ------------------------------------------------------------------- zip ---

std::uint32_t number(View b, size_t at, int n) {
    if (at > b.size() || b.size() - at < (size_t)n) broken("it ends too early");
    std::uint32_t v = 0;
    for (int i = n; i-- > 0;) v = v << 8 | b[at + (size_t)i];
    return v;
}

} // namespace

void unzip(View zip, std::uint64_t most, const std::function<void(const std::string&, Bytes)>& on) {
    constexpr std::uint32_t kEnd = 0x06054B50, kEntry = 0x02014B50, kFile = 0x04034B50;
    if (zip.size() < 22) broken("it is too short");
    size_t end = zip.size() - 22;
    while (number(zip, end, 4) != kEnd || end + 22 + number(zip, end + 20, 2) != zip.size())
        if (end-- == 0 || zip.size() - end > 22 + 0xFFFF) broken("it has no list of files");
    const unsigned files = number(zip, end + 10, 2);
    size_t at = number(zip, end + 16, 4);
    std::uint64_t total = 0;
    for (unsigned i = 0; i < files; ++i) {
        if (number(zip, at, 4) != kEntry) broken("its list of files is unreadable");
        const unsigned flags = number(zip, at + 8, 2), method = number(zip, at + 10, 2);
        const std::uint32_t crc = number(zip, at + 16, 4), packed = number(zip, at + 20, 4), size = number(zip, at + 24, 4);
        const size_t nameSize = number(zip, at + 28, 2), local = number(zip, at + 42, 4);
        const size_t next = at + 46 + nameSize + number(zip, at + 30, 2) + number(zip, at + 32, 2);
        if (next > zip.size()) broken("it ends too early");
        const std::string name(zip.begin() + (std::ptrdiff_t)at + 46, zip.begin() + (std::ptrdiff_t)(at + 46 + nameSize));
        at = next;
        if (name.empty() || name.back() == '/') continue;  // a folder
        if (flags & 1) broken("a file is encrypted");
        if ((total += size) > most) broken("it is too large");
        if (number(zip, local, 4) != kFile) broken("a file is not where the list says");
        const size_t start = local + 30 + number(zip, local + 26, 2) + number(zip, local + 28, 2);
        if (start > zip.size() || zip.size() - start < packed) broken("it ends too early");
        const View data = zip.subspan(start, packed);
        Bytes out;
        if (method == 0) out.assign(data.begin(), data.end());
        else if (method == 8) out = inflate(data, size);
        else broken("an unknown compression");
        if (out.size() != size || imbk::crc32(out) != crc) broken("a file does not match its checksum");
        on(name, std::move(out));
    }
}

} // namespace launcher
