#include "sevenzip.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <stdexcept>

namespace launcher {
namespace {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using Bytes = std::vector<u8>;
using View = std::span<const u8>;

[[noreturn]] void bad(const char* what) { throw std::runtime_error(std::string("7z archive: ") + what); }

constexpr u64 kMaxBlock = 1ull << 30;  // larger than anything expected here

u32 crc32(View data) {
    static const auto table = [] {
        std::array<u32, 256> t{};
        for (u32 i = 0; i < 256; ++i) {
            u32 c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    u32 c = ~0u;
    for (const u8 b : data) c = table[(c ^ b) & 0xFF] ^ (c >> 8);
    return ~c;
}

// ---------------------------------------------------------------- LZMA ------

struct RangeDecoder {
    const u8 *p = nullptr, *end = nullptr;
    u32 range = 0, code = 0;

    void start(View in) {
        if (in.size() < 5 || in[0] != 0) bad("damaged stream");
        p = in.data() + 1;
        end = in.data() + in.size();
        range = ~0u;
        code = 0;
        for (int i = 0; i < 4; ++i) code = code << 8 | *p++;
    }
    void normalize() {
        if (range >> 24) return;
        if (p == end) bad("unexpected end");
        range <<= 8;
        code = code << 8 | *p++;
    }
    u32 bit(u16& prob) {
        normalize();
        const u32 bound = (range >> 11) * prob;
        if (code < bound) {
            range = bound;
            prob = (u16)(prob + ((2048 - prob) >> 5));
            return 0;
        }
        range -= bound;
        code -= bound;
        prob = (u16)(prob - (prob >> 5));
        return 1;
    }
    u32 direct(int count) {
        u32 v = 0;
        while (count--) {
            normalize();
            range >>= 1;
            const u32 one = code >= range;
            if (one) code -= range;
            v = v << 1 | one;
        }
        return v;
    }
    u32 tree(u16* probs, int bits) {
        u32 m = 1;
        for (int i = 0; i < bits; ++i) m = m << 1 | bit(probs[m]);
        return m - (1u << bits);
    }
    u32 reverseTree(u16* probs, int bits) {
        u32 m = 1, v = 0;
        for (int i = 0; i < bits; ++i) {
            const u32 b = bit(probs[m]);
            m = m << 1 | b;
            v |= b << i;
        }
        return v;
    }
};

// Decodes straight into the finished block, which is also the dictionary.
class Lzma {
public:
    explicit Lzma(Bytes& out) : out_(out) {}

    void properties(u8 d) {
        if (d >= 9 * 5 * 5) bad("unknown settings");
        lc_ = d % 9;
        lp_ = d / 9 % 5;
        pb_ = d / 45;
        literal_.resize((size_t)0x300 << (lc_ + lp_));
        reset();
    }
    void reset() {
        std::fill(literal_.begin(), literal_.end(), (u16)1024);
        std::fill_n((u16*)&p_, sizeof p_ / sizeof(u16), (u16)1024);
        state_ = 0;
        std::fill(std::begin(rep_), std::end(rep_), 0u);
    }
    void forget() { base_ = at; }  // earlier output is no longer referred to

    void copy(View in) {
        if (in.size() > out_.size() - at) bad("too much data");
        std::memcpy(out_.data() + at, in.data(), in.size());
        at += in.size();
    }

    void decode(View in, u64 count) {
        if (literal_.empty()) bad("settings missing");
        if (count > out_.size() - at) bad("too much data");
        RangeDecoder rc;
        rc.start(in);
        const size_t limit = at + (size_t)count;
        while (at < limit) {
            const u32 pos = (u32)(at - base_), ps = pos & ((1u << pb_) - 1);
            if (!rc.bit(p_.isMatch[state_][ps])) {
                const u32 prev = at > base_ ? out_[at - 1] : 0;
                u16* probs = &literal_[(size_t)0x300 * (((pos & ((1u << lp_) - 1)) << lc_) + (prev >> (8 - lc_)))];
                u32 sym = 1;
                if (state_ >= 7) {
                    u32 match = byteBack(rep_[0]);
                    while (sym < 0x100) {
                        const u32 mb = match >> 7 & 1;
                        match <<= 1;
                        const u32 b = rc.bit(probs[((1 + mb) << 8) + sym]);
                        sym = sym << 1 | b;
                        if (mb != b) break;
                    }
                }
                while (sym < 0x100) sym = sym << 1 | rc.bit(probs[sym]);
                out_[at++] = (u8)sym;
                state_ = state_ < 4 ? 0 : state_ < 10 ? state_ - 3 : state_ - 6;
                continue;
            }
            u32 len;
            if (!rc.bit(p_.isRep[state_])) {
                rep_[3] = rep_[2];
                rep_[2] = rep_[1];
                rep_[1] = rep_[0];
                len = length(rc, p_.match, ps);
                state_ = state_ < 7 ? 7 : 10;
                const u32 slot = rc.tree(p_.slot[std::min(len, 3u)], 6);
                if (slot < 4) rep_[0] = slot;
                else {
                    const int bits = (int)(slot >> 1) - 1;
                    u32 d = (2 | (slot & 1)) << bits;
                    if (slot < 14) d += rc.reverseTree(p_.special + d - slot, bits);
                    else {
                        d += rc.direct(bits - 4) << 4;
                        d += rc.reverseTree(p_.align, 4);
                    }
                    rep_[0] = d;
                }
            } else {
                if (!rc.bit(p_.isRep0[state_])) {
                    if (!rc.bit(p_.isRep0Long[state_][ps])) {
                        state_ = state_ < 7 ? 9 : 11;
                        const u8 b = byteBack(rep_[0]);
                        out_[at++] = b;
                        continue;
                    }
                } else {
                    u32 d;
                    if (!rc.bit(p_.isRep1[state_])) d = rep_[1];
                    else {
                        if (!rc.bit(p_.isRep2[state_])) d = rep_[2];
                        else {
                            d = rep_[3];
                            rep_[3] = rep_[2];
                        }
                        rep_[2] = rep_[1];
                    }
                    rep_[1] = rep_[0];
                    rep_[0] = d;
                }
                len = length(rc, p_.rep, ps);
                state_ = state_ < 7 ? 8 : 11;
            }
            len += 2;
            if (rep_[0] >= at - base_ || len > limit - at) bad("damaged data");
            const u8* from = out_.data() + at - rep_[0] - 1;
            u8* to = out_.data() + at;
            for (u32 i = 0; i < len; ++i) to[i] = from[i];
            at += len;
        }
    }

    size_t at = 0;

private:
    struct Length { u16 choice, choice2, low[16][8], mid[16][8], high[256]; };
    struct Probs {
        u16 isMatch[12][16], isRep[12], isRep0[12], isRep1[12], isRep2[12], isRep0Long[12][16];
        u16 slot[4][64], special[128], align[16];
        Length match, rep;
    };

    u8 byteBack(u32 distance) const {
        if (distance >= at - base_) bad("damaged data");
        return out_[at - distance - 1];
    }
    static u32 length(RangeDecoder& rc, Length& l, u32 ps) {
        if (!rc.bit(l.choice)) return rc.tree(l.low[ps], 3);
        if (!rc.bit(l.choice2)) return 8 + rc.tree(l.mid[ps], 3);
        return 16 + rc.tree(l.high, 8);
    }

    Bytes& out_;
    size_t base_ = 0;
    int lc_ = 0, lp_ = 0, pb_ = 0;
    u32 state_ = 0, rep_[4]{};
    std::vector<u16> literal_;
    Probs p_{};
};

Bytes lzma(View props, View in, u64 size) {
    if (props.size() != 5) bad("unknown settings");
    Bytes out((size_t)size);
    const auto d = std::make_unique<Lzma>(out);
    d->properties(props[0]);
    d->decode(in, size);
    return out;
}

Bytes lzma2(View in, u64 size) {
    Bytes out((size_t)size);
    const auto d = std::make_unique<Lzma>(out);
    size_t i = 0;
    const auto next = [&]() -> u32 { if (i >= in.size()) bad("unexpected end"); return in[i++]; };
    const auto take = [&](size_t n) { if (n > in.size() - i) bad("unexpected end"); i += n; return in.subspan(i - n, n); };
    while (const u32 control = next()) {
        if (control < 0x80) {
            if (control > 2) bad("damaged stream");
            if (control == 1) d->forget();
            const u32 high = next(), n = (high << 8 | next()) + 1;
            d->copy(take(n));
            continue;
        }
        const u32 u1 = next(), u2 = next(), c1 = next(), c2 = next();
        const u32 unpacked = ((control & 0x1F) << 16 | u1 << 8 | u2) + 1, packed = (c1 << 8 | c2) + 1;
        const u32 mode = control >> 5 & 3;
        if (mode == 3) d->forget();
        if (mode >= 2) d->properties((u8)next());
        else if (mode == 1) d->reset();
        d->decode(take(packed), unpacked);
    }
    if (d->at != size) bad("unexpected end");
    return out;
}

// x86 programs: the targets of calls and jumps are kept in streams of their own.
Bytes bcj2(View main, View call, View jump, View range, u64 size) {
    Bytes out;
    out.reserve((size_t)size);
    u16 probs[2 + 256];
    std::fill(std::begin(probs), std::end(probs), (u16)1024);
    RangeDecoder rc;
    rc.start(range);
    u8 prev = 0;
    size_t i = 0;
    while (out.size() < size) {
        if (i == main.size()) bad("unexpected end");
        const u8 b = main[i++];
        out.push_back(b);
        const bool branch = (b & 0xFE) == 0xE8 || (prev == 0x0F && (b & 0xF0) == 0x80);
        if (!branch || out.size() == size) { prev = b; continue; }
        if (!rc.bit(probs[b == 0xE8 ? 2 + prev : b == 0xE9 ? 1 : 0])) { prev = b; continue; }
        View& s = b == 0xE8 ? call : jump;
        if (s.size() < 4) bad("unexpected end");
        const u32 absolute = (u32)s[0] << 24 | (u32)s[1] << 16 | (u32)s[2] << 8 | s[3];
        s = s.subspan(4);
        const u32 relative = absolute - (u32)(out.size() + 4);
        for (int k = 0; k < 4 && out.size() < size; ++k) out.push_back((u8)(relative >> (8 * k)));
        prev = (u8)(relative >> 24);
    }
    return out;
}

// -------------------------------------------------------------- container ---

struct Reader {
    View d;
    size_t at = 0;

    u8 byte() { if (at >= d.size()) bad("unexpected end"); return d[at++]; }
    View take(u64 n) { if (n > d.size() - at) bad("unexpected end"); at += (size_t)n; return d.subspan(at - (size_t)n, (size_t)n); }
    u32 word() { const auto b = take(4); return (u32)b[0] | (u32)b[1] << 8 | (u32)b[2] << 16 | (u32)b[3] << 24; }
    u64 number() {
        const u8 first = byte();
        u64 v = 0;
        u8 mask = 0x80;
        for (int i = 0; i < 8; ++i, mask >>= 1) {
            if (!(first & mask)) return v | (u64)(first & (mask - 1)) << (8 * i);
            v |= (u64)byte() << (8 * i);
        }
        return v;
    }
    size_t count() { const u64 n = number(); if (n > 100000) bad("too many entries"); return (size_t)n; }
    void expect(u8 id) { if (byte() != id) bad("unknown layout"); }
    std::vector<bool> bits(size_t n) {
        std::vector<bool> v(n);
        u8 b = 0;
        for (size_t i = 0; i < n; ++i) {
            if (i % 8 == 0) b = byte();
            v[i] = b >> (7 - i % 8) & 1;
        }
        return v;
    }
    struct Crc { bool known = false; u32 value = 0; };
    std::vector<Crc> crcs(size_t n) {
        const auto known = byte() ? std::vector<bool>(n, true) : bits(n);
        std::vector<Crc> v(n);
        for (size_t i = 0; i < n; ++i) if (known[i]) v[i] = {true, word()};
        return v;
    }
};

struct Coder { u32 method = 0; size_t in = 1, firstIn = 0; View props; };
struct Folder {
    std::vector<Coder> coders;                       // each has one output
    std::vector<std::pair<size_t, size_t>> bonds;    // input, output
    std::vector<size_t> packed;                      // inputs read from the archive
    std::vector<u64> sizes;                          // per output
    size_t firstPack = 0, main = 0;
    Reader::Crc crc;
};
struct Streams {
    std::vector<View> packs;
    std::vector<Folder> folders;
    std::vector<std::vector<u64>> files;             // sizes, per folder
    std::vector<std::vector<Reader::Crc>> crcs;
};

Folder readFolder(Reader& r) {
    Folder f;
    const size_t n = r.count();
    if (n == 0 || n > 8) bad("unknown layout");
    size_t inputs = 0;
    for (size_t i = 0; i < n; ++i) {
        const u8 flags = r.byte();
        if (flags & 0xC0) bad("unknown layout");
        Coder c;
        for (const u8 b : r.take(flags & 15)) c.method = c.method << 8 | b;
        if (flags & 0x10) { c.in = r.count(); if (r.number() != 1 || c.in > 4) bad("unknown layout"); }
        if (flags & 0x20) c.props = r.take(r.number());
        c.firstIn = inputs;
        inputs += c.in;
        f.coders.push_back(c);
    }
    for (size_t i = 0; i + 1 < n; ++i) { const size_t in = r.count(), out = r.count(); f.bonds.emplace_back(in, out); }
    if (inputs < f.bonds.size() + 1) bad("unknown layout");
    const size_t packs = inputs - f.bonds.size();
    const auto among = [](const auto& list, auto test) { return std::any_of(list.begin(), list.end(), test); };
    if (packs == 1) {
        for (size_t i = 0; i < inputs; ++i)
            if (!among(f.bonds, [&](const auto& b) { return b.first == i; })) f.packed.push_back(i);
    } else for (size_t i = 0; i < packs; ++i) f.packed.push_back(r.count());
    bool found = false;
    for (size_t i = 0; i < n && !found; ++i)
        if (!among(f.bonds, [&](const auto& b) { return b.second == i; })) { f.main = i; found = true; }
    if (!found || f.packed.size() != packs) bad("unknown layout");
    return f;
}

Streams readStreams(Reader& r, View archive) {
    Streams s;
    u8 id = r.byte();
    if (id == 0x06) {
        u64 at = 32 + r.number();
        const size_t n = r.count();
        r.expect(0x09);
        for (size_t i = 0; i < n; ++i) {
            const u64 size = r.number();
            if (at > archive.size() || size > archive.size() - at) bad("unexpected end");
            s.packs.push_back(archive.subspan((size_t)at, (size_t)size));
            at += size;
        }
        if ((id = r.byte()) == 0x0A) { r.crcs(n); id = r.byte(); }
        if (id != 0) bad("unknown layout");
        id = r.byte();
    }
    if (id == 0x07) {
        r.expect(0x0B);
        const size_t n = r.count();
        r.expect(0);
        size_t pack = 0;
        for (size_t i = 0; i < n; ++i) {
            s.folders.push_back(readFolder(r));
            s.folders.back().firstPack = pack;
            pack += s.folders.back().packed.size();
        }
        if (pack > s.packs.size()) bad("unexpected end");
        r.expect(0x0C);
        for (auto& f : s.folders)
            for (size_t i = 0; i < f.coders.size(); ++i) {
                f.sizes.push_back(r.number());
                if (f.sizes.back() > kMaxBlock) bad("too large");
            }
        if ((id = r.byte()) == 0x0A) {
            const auto c = r.crcs(n);
            for (size_t i = 0; i < n; ++i) s.folders[i].crc = c[i];
            id = r.byte();
        }
        if (id != 0) bad("unknown layout");
        id = r.byte();
    }
    std::vector<size_t> counts(s.folders.size(), 1);
    const bool sub = id == 0x08;
    if (sub && (id = r.byte()) == 0x0D) {
        for (auto& c : counts) c = r.count();
        id = r.byte();
    }
    size_t unknown = 0;
    for (size_t i = 0; i < counts.size(); ++i) {
        std::vector<u64> sizes;
        u64 left = s.folders[i].sizes[s.folders[i].main];
        for (size_t k = 0; k + 1 < counts[i]; ++k) {
            if (id != 0x09) bad("unknown layout");
            sizes.push_back(r.number());
            if (sizes.back() > left) bad("unknown layout");
            left -= sizes.back();
        }
        if (counts[i]) sizes.push_back(left);
        s.files.push_back(std::move(sizes));
        s.crcs.emplace_back(counts[i]);
        if (counts[i] == 1 && s.folders[i].crc.known) s.crcs[i][0] = s.folders[i].crc;
        else unknown += counts[i];
    }
    if (sub) {
        if (id == 0x09) id = r.byte();
        if (id == 0x0A) {
            const auto c = r.crcs(unknown);
            size_t k = 0;
            for (size_t i = 0; i < counts.size(); ++i)
                if (!(counts[i] == 1 && s.folders[i].crc.known)) for (auto& x : s.crcs[i]) x = c[k++];
            id = r.byte();
        }
        if (id != 0) bad("unknown layout");
        id = r.byte();
    }
    if (id != 0) bad("unknown layout");
    return s;
}

Bytes output(const Streams& s, const Folder& f, size_t index, int depth = 0) {
    if (index >= f.coders.size() || depth > 8) bad("unknown layout");
    const Coder& c = f.coders[index];
    std::vector<Bytes> made(c.in);
    std::vector<View> in(c.in);
    for (size_t i = 0; i < c.in; ++i) {
        const size_t id = c.firstIn + i;
        const auto bond = std::find_if(f.bonds.begin(), f.bonds.end(), [&](const auto& b) { return b.first == id; });
        if (bond != f.bonds.end()) {
            made[i] = output(s, f, bond->second, depth + 1);
            in[i] = made[i];
            continue;
        }
        const auto p = std::find(f.packed.begin(), f.packed.end(), id);
        if (p == f.packed.end()) bad("unknown layout");
        in[i] = s.packs[f.firstPack + (size_t)(p - f.packed.begin())];
    }
    const u64 size = f.sizes[index];
    if (c.method == 0x030101 && c.in == 1) return lzma(c.props, in[0], size);
    if (c.method == 0x21 && c.in == 1) return lzma2(in[0], size);
    if (c.method == 0x0303011B && c.in == 4) return bcj2(in[0], in[1], in[2], in[3], size);
    bad("unknown compression");
}

struct Entry { std::wstring name; bool hasData = true; };

std::vector<Entry> readNames(Reader& r) {
    std::vector<Entry> files(r.count());
    while (const u8 type = r.byte()) {
        Reader p{r.take(r.number())};
        if (type == 0x0E) {
            const auto empty = p.bits(files.size());
            for (size_t i = 0; i < files.size(); ++i) files[i].hasData = !empty[i];
        } else if (type == 0x11) {
            p.expect(0);
            for (auto& f : files)
                for (;;) {
                    const auto b = p.take(2);
                    const auto ch = (wchar_t)(b[0] | b[1] << 8);
                    if (!ch) break;
                    f.name += ch;
                }
        }
    }
    return files;
}

} // namespace

void unpack7z(View archive, const std::function<bool(const std::wstring&)>& wanted,
              const std::function<void(const std::wstring&, View)>& write) {
    static constexpr u8 kMagic[] = {'7', 'z', 0xBC, 0xAF, 0x27, 0x1C};
    if (archive.size() < 32 || !std::equal(std::begin(kMagic), std::end(kMagic), archive.begin())) bad("not an archive");
    u64 offset, size;
    std::memcpy(&offset, archive.data() + 12, 8);
    std::memcpy(&size, archive.data() + 20, 8);
    if (offset > archive.size() - 32 || size > archive.size() - 32 - offset) bad("incomplete");
    Bytes unpacked;
    Reader r{archive.subspan(32 + (size_t)offset, (size_t)size)};
    u8 id = r.byte();
    if (id == 0x17) {  // the table of contents is compressed as well
        const auto s = readStreams(r, archive);
        if (s.folders.size() != 1) bad("unknown layout");
        unpacked = output(s, s.folders[0], s.folders[0].main);
        r = Reader{unpacked};
        id = r.byte();
    }
    if (id != 0x01) bad("unknown layout");
    r.expect(0x04);
    const auto s = readStreams(r, archive);
    r.expect(0x05);
    const auto files = readNames(r);

    size_t next = 0;
    const auto nextFile = [&]() -> const std::wstring& {
        while (next < files.size() && !files[next].hasData) ++next;
        if (next == files.size()) bad("unknown layout");
        return files[next++].name;
    };
    for (size_t i = 0; i < s.folders.size(); ++i) {
        std::vector<const std::wstring*> names;
        bool any = false;
        for (size_t k = 0; k < s.files[i].size(); ++k) {
            names.push_back(&nextFile());
            any = any || wanted(*names.back());
        }
        if (!any) continue;
        const Bytes data = output(s, s.folders[i], s.folders[i].main);
        size_t at = 0;
        for (size_t k = 0; k < names.size(); ++k) {
            const auto part = View(data).subspan(at, (size_t)s.files[i][k]);
            at += part.size();
            if (!wanted(*names[k])) continue;
            if (s.crcs[i][k].known && crc32(part) != s.crcs[i][k].value) bad("wrong checksum");
            write(*names[k], part);
        }
    }
}

} // namespace launcher
