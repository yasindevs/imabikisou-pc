#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include "update.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstring>
#include <fstream>
#include <stdexcept>

#include "core/file.hpp"
#include "unzip.hpp"

namespace fs = std::filesystem;

namespace launcher {
namespace {

constexpr const char* kPackage = "Imabikiso-Enhanced-Edition.zip";
constexpr const char* kLauncher = "ImabikisoLauncher.exe";
constexpr std::uint64_t kMostPackage = 200'000'000, kMostFiles = 400'000'000;

// ------------------------------------------------------------- versions ----

// Major, minor, patch, 1 for a final version, number of the beta.
using Version = std::array<int, 5>;

std::optional<Version> version(std::string_view s) {
    const auto word = [&](std::string_view w) { const bool ok = s.starts_with(w); if (ok) s.remove_prefix(w.size()); return ok; };
    const auto number = [&](int& n) {
        const auto r = std::from_chars(s.data(), s.data() + s.size(), n);
        if (s.empty() || s[0] < '0' || s[0] > '9' || r.ec != std::errc{}) return false;
        s.remove_prefix((size_t)(r.ptr - s.data()));
        return true;
    };
    Version v{};
    if (!word("beta-")) {
        if (!word("v") || !number(v[0]) || !word(".") || !number(v[1])) return {};
        if (word(".") && !number(v[2])) return {};
        if (s.empty()) { v[3] = 1; return v; }
        if (!word("-beta.")) return {};
    }
    if (!number(v[4]) || !s.empty()) return {};
    return v;
}

// ----------------------------------------------------------------- json ----
// As much of it as GitHub's answer needs. Numbers and words stay text.

struct Json {
    char kind = 0;  // { [ " or 0 for the rest
    std::string text;
    std::vector<std::string> names;  // of `items`, in an object
    std::vector<Json> items;

    const Json& operator[](std::string_view name) const {
        static const Json none;
        for (size_t i = 0; i < names.size(); ++i) if (names[i] == name) return items[i];
        return none;
    }
};

class Reader {
public:
    explicit Reader(std::string_view s) : s_(s) {}
    Json all() {
        Json v = value(0);
        space();
        if (at_ != s_.size()) bad();
        return v;
    }

private:
    [[noreturn]] static void bad() { throw std::runtime_error("The list of versions is unreadable."); }
    void space() { while (at_ < s_.size() && std::strchr(" \t\r\n", s_[at_]) && s_[at_]) ++at_; }
    char peek() {
        space();
        if (at_ >= s_.size()) bad();
        return s_[at_];
    }
    void expect(char c) { if (peek() != c) bad(); ++at_; }

    std::string string() {
        expect('"');
        std::string out;
        for (;;) {
            if (at_ >= s_.size()) bad();
            const char c = s_[at_++];
            if (c == '"') return out;
            if (c != '\\') { out += c; continue; }
            if (at_ >= s_.size()) bad();
            const char e = s_[at_++];
            if (e == 'u') {  // nothing this program looks at has any: a stand-in keeps the text whole
                if (s_.size() - at_ < 4) bad();
                at_ += 4;
                out += '?';
            } else out += e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e;
        }
    }

    Json value(int depth) {
        if (depth > 40) bad();
        Json v;
        const char c = peek();
        if (c == '"') { v.kind = c; v.text = string(); return v; }
        if (c == '{' || c == '[') {
            v.kind = c;
            const char end = c == '{' ? '}' : ']';
            ++at_;
            if (peek() == end) { ++at_; return v; }
            for (;;) {
                if (c == '{') { v.names.push_back(string()); expect(':'); }
                v.items.push_back(value(depth + 1));
                if (peek() == end) { ++at_; return v; }
                expect(',');
            }
        }
        while (at_ < s_.size() && !std::strchr(",]} \t\r\n", s_[at_])) v.text += s_[at_++];
        if (v.text.empty()) bad();
        return v;
    }

    std::string_view s_;
    size_t at_ = 0;
};

// ---------------------------------------------------------------- files ----

std::string lower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return s;
}

// A path below the launcher's folder which is none of the player's own.
bool safe(const std::string& path) {
    if (path.empty() || path.size() > 200) return false;
    size_t from = 0;
    for (;;) {
        const size_t to = std::min(path.find('/', from), path.size());
        const std::string part = path.substr(from, to - from);
        if (part.empty() || part.front() == '.' || part.back() == '.' || part.back() == ' ') return false;
        for (const char c : part) if (c < 0x20 || c > 0x7E || std::strchr("\\:*?\"<>|", c)) return false;
        if (from == 0)
            for (const char* own : {"data", "profiles", "logs", "launcher.ini", "game.ini"}) if (lower(part) == own) return false;
        if (to == path.size()) return true;
        from = to + 1;
    }
}

bool same(const fs::path& file, const std::vector<std::uint8_t>& data) {
    std::error_code ec;
    if (fs::file_size(file, ec) != data.size() || ec) return false;
    std::ifstream in(file, std::ios::binary);
    std::vector<char> b((size_t)1 << 20);
    for (size_t at = 0; at < data.size();) {
        in.read(b.data(), (std::streamsize)std::min(b.size(), data.size() - at));
        const auto n = (size_t)in.gcount();
        if (!n || std::memcmp(b.data(), data.data() + at, n) != 0) return false;
        at += n;
    }
    return true;
}

// Within one drive, so a rename: works for a program that is running. An
// antivirus may hold a new file for a moment.
bool move(const fs::path& from, const fs::path& to) {
    for (int i = 0;; ++i) {
        if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        const DWORD e = GetLastError();
        if (i == 20 || (e != ERROR_SHARING_VIOLATION && e != ERROR_ACCESS_DENIED && e != ERROR_LOCK_VIOLATION)) return false;
        Sleep(100);
    }
}

struct Places {
    fs::path root, fresh, old, done;  // `done`: from here on the new version counts
    explicit Places(const fs::path& base) : root(base / L".update"), fresh(root / L"new"), old(root / L"old"), done(root / L"done") {}
};

// Everything set aside goes back. The launcher first: without it nobody could try again.
bool putBack(const fs::path& base, const Places& at) {
    std::error_code ec;
    std::vector<fs::path> files;
    for (fs::recursive_directory_iterator it(at.old, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec)) files.push_back(it->path().lexically_relative(at.old));
    std::stable_partition(files.begin(), files.end(), [](const fs::path& f) { return f == kLauncher; });
    bool all = true;
    for (const auto& f : files) all &= move(at.old / f, base / f);
    return all;
}

} // namespace

// ------------------------------------------------------------- releases ----

std::wstring Release::path() const {
    const std::string s = "/yasindevs/imabikisou-pc/releases/download/" + tag + "/" + kPackage;
    return {s.begin(), s.end()};  // ASCII: see version()
}

bool newer(const std::string& a, const std::string& b) {
    const auto x = version(a), y = version(b);
    return x && y && *x > *y;
}

std::string versionName(const std::string& tag, bool french) {
    const std::string beta = french ? "b\u00eata " : "beta ";
    if (tag.starts_with("beta-")) return beta + tag.substr(5);
    std::string s = tag.starts_with("v") ? tag.substr(1) : tag;
    if (const auto at = s.find("-beta."); at != std::string::npos) s = s.substr(0, at) + " " + beta + s.substr(at + 6);
    return s;
}

std::optional<Release> newest(const std::string& json, const std::string& current) {
    const Json list = Reader(json).all();
    if (list.kind != '[') throw std::runtime_error("The list of versions is unreadable.");
    std::optional<Release> best;
    for (const Json& r : list.items) {
        Release found;
        found.tag = r["tag_name"].text;
        if (r["draft"].text == "true" || !newer(found.tag, best ? best->tag : current)) continue;
        if ((*version(current))[3] && !(*version(found.tag))[3]) continue;  // betas only for who has one
        for (const Json& a : r["assets"].items) {
            const std::string &digest = a["digest"].text, &size = a["size"].text;
            if (a["name"].text != kPackage || a["state"].text != "uploaded" || !digest.starts_with("sha256:")) continue;
            const auto n = std::from_chars(size.data(), size.data() + size.size(), found.size);
            found.sha256 = digest.substr(7);
            if (n.ec != std::errc{} || !found.size || found.size > kMostPackage || found.sha256.size() != 64) continue;
            best = found;
            break;
        }
    }
    return best;
}

PackageFiles packageFiles(std::span<const std::uint8_t> zip) {
    PackageFiles files;
    std::string outer;
    unzip(zip, kMostFiles, [&](const std::string& name, std::vector<std::uint8_t> data) {
        const auto cut = name.find('/');
        if (cut == std::string::npos || cut == 0 || (!outer.empty() && name.substr(0, cut) != outer))
            throw std::runtime_error("The package has an unexpected layout.");
        outer = name.substr(0, cut);
        const std::string path = name.substr(cut + 1);
        if (!safe(path)) throw std::runtime_error("The package has a file that does not belong there.");
        files[path] = std::move(data);
    });
    for (const char* need : {kLauncher, "imbk.exe", "game/ImabikisoPC.exe"}) {
        const auto it = files.find(need);
        if (it == files.end() || it->second.size() < 2 || it->second[0] != 'M' || it->second[1] != 'Z')
            throw std::runtime_error(std::string("The package lacks ") + need);
    }
    return files;
}

// -------------------------------------------------------------- replace ----

std::size_t replaceFiles(const fs::path& base, const PackageFiles& files) {
    const Places at(base);
    if (!cleanUpdate(base)) throw UpdateError("A previous update is still in use", at.root);
    std::error_code ec;
    // First everything is written beside the files in use, where a full drive harms nothing.
    std::vector<fs::path> changed;
    try {
        for (const auto& [name, data] : files) {
            const fs::path file = fs::path(name).make_preferred();
            if (same(base / file, data)) continue;
            const fs::path to = at.fresh / file;
            fs::create_directories(to.parent_path());
            {
                std::ofstream out(to, std::ios::binary);
                out.write((const char*)data.data(), (std::streamsize)data.size());
                out.close();
                if (!out) throw std::runtime_error("cannot write");
            }
            imbk::flushToDisk(to);
            changed.push_back(file);
        }
    } catch (const std::exception&) {
        fs::remove_all(at.root, ec);
        throw UpdateError("Cannot write the new files", base);
    }
    SetFileAttributesW(at.root.c_str(), FILE_ATTRIBUTE_HIDDEN);
    // The launcher last: as long as it is the old one, it can undo the rest.
    std::stable_partition(changed.begin(), changed.end(), [](const fs::path& f) { return f != kLauncher; });
    std::vector<fs::path> added;
    const auto undo = [&](const fs::path& f) {
        fs::remove(at.done, ec);
        for (const auto& a : added) fs::remove(base / a, ec);
        if (putBack(base, at)) cleanUpdate(base);
        throw UpdateError("Cannot replace a file", base / f);
    };
    for (const auto& f : changed) {
        if (f == kLauncher && !std::ofstream(at.done)) undo(f);
        fs::create_directories((at.old / f).parent_path(), ec);
        fs::create_directories((base / f).parent_path(), ec);
        const bool replaces = fs::exists(base / f, ec);
        if (replaces && !move(base / f, at.old / f)) undo(f);
        if (!move(at.fresh / f, base / f)) undo(f);
        if (!replaces) added.push_back(f);
    }
    if (!changed.empty() && !fs::exists(at.done, ec) && !std::ofstream(at.done)) undo(changed.back());
    return changed.size();
}

bool cleanUpdate(const fs::path& base) {
    const Places at(base);
    std::error_code ec;
    if (!fs::exists(at.root, ec)) return !ec;
    if (fs::is_directory(at.old, ec) && !fs::exists(at.done, ec) && !putBack(base, at)) return false;
    // `done` goes last: a set-aside file without it would be put back.
    for (const auto& p : {at.old, at.fresh}) {
        fs::remove_all(p, ec);
        if (fs::exists(p, ec)) return false;
    }
    fs::remove(at.done, ec);
    fs::remove_all(at.root, ec);
    return !fs::exists(at.root, ec);
}

} // namespace launcher
