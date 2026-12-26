#define _CRT_SECURE_NO_WARNINGS
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include "installer.hpp"

#include <windows.h>
#include <bcrypt.h>
#include <shellapi.h>
#include <winioctl.h>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <thread>

#include "core/afs.hpp"
#include "core/file.hpp"
#include "core/game.hpp"
#include "core/sfo.hpp"
#include "download.hpp"
#include "sevenzip.hpp"
#include "system.hpp"
#include "update.hpp"

namespace launcher {

// ---------------------------------------------------------------- text ------

std::string toUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring toWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

static std::string u8(const fs::path& p) { return toUtf8(p.wstring()); }
static fs::path fromU8(const std::string& s) { return fs::path(toWide(s)); }

// ---------------------------------------------------------------- errors ----

// Stops the current operation. `what()` goes to the log, `code` and `detail`
// to the UI, which has its own sentence for each code.
struct Fail : std::runtime_error {
    Err code;
    std::string detail;
    Fail(Err c, const std::string& msg, std::string d = {}) : std::runtime_error(msg), code(c), detail(std::move(d)) {}
};
[[noreturn]] static void fail(Err c, const std::string& msg, const std::string& detail = {}) { throw Fail(c, msg, detail); }

static void checkCancel(State& s) {
    if (s.cancel) fail(Err::Cancelled, "Cancelled.");
}

// ---------------------------------------------------------------- files -----

// Writes a small file so that it is either the old or the new one, never half.
static bool writeAtomic(const fs::path& file, const std::string& text) {
    try {
        const fs::path tmp = fs::path(file).concat(L".part");
        fs::remove(tmp);
        {
            std::ofstream out(tmp, std::ios::binary);
            out << text;
            out.close();
            if (!out) return false;
        }
        imbk::flushToDisk(tmp);
        imbk::replaceFile(tmp, file);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

// key=value lines ("#" comments, optional BOM), used by launcher.ini and install.ini.
static bool readPairs(const fs::path& file, const std::function<void(const std::string&, const std::string&)>& on) {
    std::ifstream in(file, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);  // Notepad's UTF-8 BOM
        const auto eq = line.find('=');
        if (eq == std::string::npos || line[0] == '#') continue;
        on(line.substr(0, eq), line.substr(eq + 1));
    }
    return in.eof() && !in.bad();
}

// Deletes a folder without ever following a junction or symbolic link: the
// language views are mostly junctions into the 9 GB of the extracted disc.
static bool removeTree(const fs::path& p) {
    const DWORD a = GetFileAttributesW(p.c_str());
    if (a == INVALID_FILE_ATTRIBUTES) {
        const DWORD e = GetLastError();
        return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND;
    }
    std::error_code ec;
    if ((a & FILE_ATTRIBUTE_DIRECTORY) && !(a & FILE_ATTRIBUTE_REPARSE_POINT)) {
        std::vector<fs::path> items;
        for (fs::directory_iterator it(p, ec), end; !ec && it != end; it.increment(ec)) items.push_back(it->path());
        for (const auto& i : items)
            if (!removeTree(i)) return false;
    }
    // Removes the name only: neither the target of a link nor the attributes of
    // a hard-linked file change.
    return fs::remove(p, ec) && !ec;
}

static bool isLink(const fs::path& p) {
    const DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT);
}

static bool isRealDir(const fs::path& p) {
    const DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) && !(a & FILE_ATTRIBUTE_REPARSE_POINT);
}

// File names the way Windows compares them.
static bool sameName(const fs::path& a, const fs::path& b) {
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL;
}

static std::string sha256(const std::function<size_t(char*, size_t)>& read) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return {};
    std::string hex;
    if (BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) == 0) {
        std::vector<char> buf(1 << 20);
        while (const size_t n = read(buf.data(), buf.size())) BCryptHashData(h, (PUCHAR)buf.data(), (ULONG)n, 0);
        unsigned char d[32];
        if (BCryptFinishHash(h, d, sizeof d, 0) == 0) {
            char t[3];
            for (unsigned char b : d) { std::snprintf(t, sizeof t, "%02x", b); hex += t; }
        }
        BCryptDestroyHash(h);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return hex;
}

static std::string sha256Text(const std::string& all) {
    size_t at = 0;
    return sha256([&](char* b, size_t n) {
        n = std::min(n, all.size() - at);
        std::memcpy(b, all.data() + at, n);
        at += n;
        return n;
    });
}

static std::string sha256File(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    return sha256([&](char* p, size_t n) { in.read(p, (std::streamsize)n); return (size_t)in.gcount(); });
}

// SHA-256 of a file, remembered until its size or date changes (status is
// polled by the UI).
static std::string cachedSha(const fs::path& file) {
    struct Entry { uintmax_t size; fs::file_time_type time; std::string sha; };
    static std::mutex mu;
    static std::map<fs::path, Entry> cache;
    std::error_code ec;
    const auto size = fs::file_size(file, ec);
    if (ec) return {};
    const auto time = fs::last_write_time(file, ec);
    if (ec) return {};
    std::lock_guard<std::mutex> lk(mu);
    auto& e = cache[file];
    if (e.sha.empty() || e.size != size || e.time != time) e = {size, time, sha256File(file)};
    return e.sha;
}

// ---------------------------------------------------------------- config ----

static fs::path gameIni(const fs::path& file) { return file.parent_path() / "game.ini"; }

IniValues Config::gameValues() const {
    return {{"fullscreen", fullscreen ? "1" : "0"}, {"window_size", windowSize},
            {"vsync", vsync ? "1" : "0"}, {"volume", std::to_string(volume)},
            {"mute", mute ? "1" : "0"}, {"subtitles", subtitles ? "1" : "0"},
            {"confirm", confirmCircle ? "circle" : "cross"}, {"discord", discord ? "1" : "0"}};
}

IniValues Config::launcherValues() const {
    IniValues values{{"iso", u8(iso)}, {"rpcs3", u8(rpcs3)}, {"eboot", u8(eboot)}, {"data_dir", u8(dataDir)},
                     {"language", language}, {"ui_language", uiLanguage}, {"check_updates", checkUpdates ? "1" : "0"}};
    if (windowW) values["window"] = std::to_string(windowW) + "," + std::to_string(windowH) + (windowMax ? ",1" : ",0");
    return values;
}

void Config::readGame(const IniValues& values) {
    const auto get = [&](const char* key) {
        const auto it = values.find(key);
        return it == values.end() ? std::string{} : it->second;
    };
    fullscreen = get("fullscreen") == "1";
    vsync = get("vsync") == "1";
    mute = get("mute") == "1";
    subtitles = get("subtitles") != "0";
    discord = get("discord") != "0";
    confirmCircle = get("confirm") == "circle";
    const auto vol = get("volume");
    const auto end = vol.data() + vol.size();
    unsigned n = 0;
    const auto parsed = std::from_chars(vol.data(), end, n);
    volume = parsed.ec == std::errc{} && parsed.ptr == end && n <= 100 ? (int)n : 100;
    const auto size = get("window_size");
    windowSize = size == "1600x900" || size == "1920x1080" ? size : "1280x720";
}

// Work on fresh lines, including any edits made since the last poll. Empty
// removal set for game.ini: the game alone owns window_pos.
static bool patchIni(const fs::path& file, const IniValues& changes, const IniValues& remove = {}) {
    if (changes.empty() && remove.empty()) return true;
    const fs::path tmp = fs::path(file).concat(L".launcher." + std::to_wstring(GetCurrentProcessId()) + L".tmp");
    for (int attempt = 0; attempt < 5; ++attempt) {
        if (attempt) Sleep(25);
        std::error_code ec;
        const auto stamp = fs::last_write_time(file, ec);
        const bool missing = ec == std::errc::no_such_file_or_directory;
        if (ec && !missing) continue;
        std::string text;
        std::set<std::string> found;
        if (!missing) {
            std::ifstream in(file, std::ios::binary);
            if (!in) continue;
            std::string line;
            while (std::getline(in, line)) {
                if (line.rfind("\xEF\xBB\xBF", 0) == 0) { text += line.substr(0, 3); line.erase(0, 3); }
                const auto eq = line.find('=');
                const auto key = eq == std::string::npos ? "" : line.substr(0, eq);
                if (remove.count(key)) continue;
                if (const auto it = changes.find(key); it != changes.end()) {
                    found.insert(key);
                    line = key + "=" + it->second + (line.back() == '\r' ? "\r" : "");
                }
                text += line;
                if (!in.eof()) text += '\n';
            }
            if (in.bad() || !in.eof()) continue;
        }
        for (const auto& [key, value] : changes) {
            if (found.count(key)) continue;
            if (!text.empty() && text.back() != '\n') text += '\n';
            text += key + "=" + value + "\n";
        }
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << text;
        out.close();
        if (!out) continue;
        if (!missing && (fs::last_write_time(file, ec) != stamp || ec)) continue;
        if (MoveFileExW(tmp.c_str(), file.c_str(), MOVEFILE_WRITE_THROUGH | (missing ? 0 : MOVEFILE_REPLACE_EXISTING))) return true;
    }
    DeleteFileW(tmp.c_str());
    return false;
}

void Config::reloadGame(const fs::path& file, bool force) {
    const auto path = gameIni(file);
    std::error_code ec;
    const auto stamp = fs::last_write_time(path, ec);
    if (!force && stamp == gameTime) return;
    IniValues values;
    if (!ec) {
        if (!readPairs(path, [&](const auto& k, const auto& v) { values[k] = v; })) return;
    } else if (ec != std::errc::no_such_file_or_directory || migrating) return;
    readGame(values);
    savedGame = gameValues();
    gameTime = stamp;
}

Config Config::load(const fs::path& file) {
    Config c;
    IniValues legacy;
    const auto keys = c.gameValues();
    readPairs(file, [&](const std::string& k, const std::string& v) {
        if (k == "iso") c.iso = fromU8(v);
        else if (k == "rpcs3") c.rpcs3 = fromU8(v);
        else if (k == "eboot") c.eboot = fromU8(v);
        else if (k == "data_dir") c.dataDir = fromU8(v);
        else if (k == "language" && (v == "ja" || v == "en" || v == "fr")) c.language = v;
        else if (k == "ui_language" && (v == "auto" || v == "fr" || v == "en")) c.uiLanguage = v;
        else if (k == "check_updates") c.checkUpdates = v != "0";
        else if (keys.count(k)) legacy[k] = v;
        else if (k == "window") {
            int w = 0, h = 0, m = 0;
            if (std::sscanf(v.c_str(), "%d,%d,%d", &w, &h, &m) == 3 && w >= 400 && h >= 300 && w < 20000 && h < 20000) {
                c.windowW = w; c.windowH = h; c.windowMax = m != 0;
            }
        }
    });
    std::error_code ec;
    if (fs::exists(file, ec)) c.savedLauncher = c.launcherValues();
    else if (PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH) c.language = "fr";  // first start: like the launcher's own words
    c.savedGame = c.gameValues();
    c.migrating = !legacy.empty();
    const bool exists = fs::exists(gameIni(file), ec);
    if (ec) {
        // Unable to tell which file owns the settings. Keep the legacy keys for next start.
        c.migrating = false;
        return c;
    }
    if (c.migrating && !exists) {
        c.readGame(legacy);
        for (const auto& [key, value] : legacy) c.savedGame.erase(key);
    } else {
        c.reloadGame(file, true);
    }
    if (c.migrating) c.save(file); // retry on the next save if either file was busy
    return c;
}

static IniValues changed(const IniValues& now, const IniValues& saved) {
    IniValues edits;
    for (const auto& [key, value] : now) {
        auto it = saved.find(key);
        if (it == saved.end() || it->second != value) edits[key] = value;
    }
    return edits;
}

bool Config::save(const fs::path& file) {
    const auto game = gameValues();
    const auto edits = changed(game, savedGame);
    if (!edits.empty()) {
        if (!patchIni(gameIni(file), edits)) return false;
        savedGame = game;
        reloadGame(file, true);
    }
    const auto local = launcherValues();
    if (!patchIni(file, changed(local, savedLauncher), migrating ? game : IniValues{})) return false;
    savedLauncher = local;
    migrating = false;
    return true;
}

Paths Paths::fromExe() {
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)std::size(buf));
    Paths p;
    p.base = fs::path(std::wstring(buf, n)).parent_path();
    p.imbk = p.base / "imbk.exe";
    p.game = p.base / "game" / "ImabikisoPC.exe";
    p.langDir = p.base / "lang";
    p.ini = p.base / "launcher.ini";
    p.profiles = p.base / "profiles";
    p.logs = p.base / "logs";
    return p;
}

bool notUnzipped(const Paths& p) {
    std::error_code ec;
    wchar_t temp[MAX_PATH + 1] = L"";
    GetTempPathW((DWORD)std::size(temp), temp);
    for (fs::path d = p.base; d != d.parent_path(); d = d.parent_path())
        if (fs::equivalent(d, temp, ec)) return true;
    return false;
}

Err checkSystem() {
    switch (checkPc()) {
    case Pc::OldWindows: return Err::OldWindows;
    case Pc::OldProcessor: return Err::OldProcessor;
    case Pc::NoGraphics: return Err::NoGraphics;
    default: return Err::None;
    }
}

// ---------------------------------------------------------------- manifest --

// data/install.ini: what was prepared, from what, and by which version of each
// step. An update of the launcher or of the translation compares it with what
// it ships and redoes only the steps that differ. Raise a number below when
// that step starts producing something different.
constexpr int kDiscVersion = 1;   // extraction
constexpr int kViewVersion = 1;   // language view + patching
constexpr const char* kTranslations[] = {"en", "fr"};

constexpr const char* kManifestHeader = "# Imabikiso PC: what is installed in this folder.";
constexpr const char* kListHeader = "# imbk file list 1 ";

struct Manifest {
    std::map<std::string, std::string> kv;

    static Manifest load(const fs::path& file) {
        Manifest m;
        readPairs(file, [&](const std::string& k, const std::string& v) { m.kv[k] = v; });
        return m;
    }
    std::string get(const std::string& k) const {
        const auto it = kv.find(k);
        return it == kv.end() ? std::string() : it->second;
    }
    void erasePrefix(const std::string& p) {
        std::erase_if(kv, [&](const auto& e) { return e.first.rfind(p, 0) == 0; });
    }
    void save(const fs::path& file) const {
        std::string out = std::string(kManifestHeader) + " Written by the launcher.\n";
        for (const auto& [k, v] : kv) out += k + "=" + v + "\n";
        if (!writeAtomic(file, out)) fail(Err::NotWritable, "Cannot write " + u8(file), u8(file.parent_path()));
    }
};

struct ListedFile { std::string name; std::uint64_t size = 0; };

// The list `imbk unpack --list` keeps: "<crc32 or ->\t<size>\t<path>".
static std::vector<ListedFile> readFileList(const fs::path& file) {
    std::vector<ListedFile> out;
    std::ifstream in(file, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        const auto a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
        if (line.empty() || line[0] == '#' || b == std::string::npos) continue;
        out.push_back({line.substr(b + 1), std::strtoull(line.c_str() + a + 1, nullptr, 10)});
    }
    return out;
}

static bool sameSize(const fs::path& f, std::uint64_t size) {
    std::error_code ec;
    return fs::file_size(f, ec) == size && !ec;
}

// The names and sizes of all files of the supported disc, as one checksum: a
// list that lacks, repeats or renames anything does not match.
constexpr std::uint64_t kDiscBytes = 9604712120ull;
constexpr const char* kDiscInventory = "beb3e5752d3437d3e1cd136d76f47cdc9c549a630a1789126f2952edd0c41901";
static bool wholeDisc(const std::vector<ListedFile>& files) {
    std::vector<std::string> lines;
    for (const auto& f : files) {
        std::string name = f.name;
        for (char& ch : name) if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a');
        lines.push_back(name + "\t" + std::to_string(f.size) + "\n");
    }
    std::sort(lines.begin(), lines.end());
    std::string all;
    for (const auto& l : lines) all += l;
    return sha256Text(all) == kDiscInventory;
}

// Launchers before the manifest left only a marker. Their extraction is good
// when it has exactly the files of the supported disc.
static bool legacyDisc(const fs::path& disc, std::vector<ListedFile>* files = nullptr) {
    std::error_code ec;
    if (!fs::exists(disc / ".imbk-complete", ec)) return false;
    std::vector<ListedFile> found;
    for (fs::recursive_directory_iterator it(disc, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec) || it->path().filename() == ".imbk-complete" || it->path().extension() == ".part") continue;
        found.push_back({toUtf8(it->path().lexically_relative(disc).generic_wstring()), it->file_size(ec)});
    }
    if (ec || !wholeDisc(found)) return false;
    if (files) *files = std::move(found);
    return true;
}

static bool startsWith(const fs::path& file, const std::string& head) {
    std::string got(head.size(), '\0');
    std::ifstream in(file, std::ios::binary);
    return in.read(got.data(), (std::streamsize)got.size()) && got == head;
}

Folder inspectFolder(const fs::path& dir) {
    std::error_code ec;
    if (!fs::exists(dir, ec)) return ec ? Folder::Other : Folder::Empty;
    if (!fs::is_directory(dir, ec)) return Folder::Other;
    if (startsWith(dir / "install.ini", kManifestHeader) || startsWith(dir / "disc.files", std::string(kListHeader) + kTitleId) ||
        fs::exists(dir / "disc" / ".imbk-complete", ec))
        return Folder::Ours;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const auto name = it->path().filename();
        if (!sameName(name, L"desktop.ini") && !sameName(name, L"Thumbs.db") && !sameName(name, L".imbk-lock")) return Folder::Other;
    }
    return ec ? Folder::Other : Folder::Empty;
}

// ---------------------------------------------------------------- status ----

// Identifies everything the translation is built from, so any changed, added
// or removed file under lang/<l> triggers a rebuild.
static std::string langSource(const Paths& p, const std::string& l) {
    std::set<fs::path> files;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(p.langDir / l, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec)) files.insert(it->path());
    std::string all;
    for (const auto& f : files) all += u8(f.lexically_relative(p.langDir)) + "=" + cachedSha(f) + "\n";
    return sha256Text(all);
}

static const fs::path kPatched = fs::path("PS3_GAME") / "USRDIR" / "data" / "chunk" / "residentchunk.afs";

// Video subtitles: the port shows them when it finds this file in the folder it
// plays from. Optional, and never in the extracted disc itself, which is what
// the Japanese version plays from.
static const wchar_t kSubtitles[] = L"imbk-movies.tsv";
// Interface texts longer than the program has room for: put in place when they are drawn.
static const wchar_t kInterface[] = L"imbk-ui.tsv";

// Whether `rel` is one of the folders on the way to the patched archive.
static bool leadsToPatched(const fs::path& rel) {
    for (fs::path q = kPatched.parent_path(); !q.empty(); q = q.parent_path())
        if (sameName(q, rel)) return true;
    return false;
}

// Left by an interrupted copy or by an older launcher; not part of the disc.
static bool leftover(const fs::path& name) {
    return sameName(name.extension(), L".part") || sameName(name.extension(), L".tmp") || sameName(name, L".imbk-complete");
}

// Every folder of a language view still points into the disc, every file is
// still the disc's own (a repaired one is a new file), and nothing is missing.
static bool viewIntact(const fs::path& src, const fs::path& dst, const fs::path& rel = {}) {
    std::error_code ec;
    if (!isRealDir(dst)) return false;
    for (fs::directory_iterator it(src, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path name = it->path().filename(), r = rel / name, t = dst / name;
        std::error_code e2;
        if (it->is_directory(e2) && leadsToPatched(r)) {
            if (!viewIntact(it->path(), t, r)) return false;
        } else if (!sameName(r, kPatched) && !leftover(name) && !fs::equivalent(it->path(), t, e2)) return false;
    }
    return !ec;
}

// `thorough` also looks inside the prepared files; the UI asks without it, a
// worker does it before starting the game.
static bool langCurrent(const Paths& p, const Config& c, const Manifest& m, bool thorough) {
    if (c.language == "ja") return true;
    const std::string k = "lang." + c.language + ".";
    const auto matches = [&](const char* key, const std::string& value) { return !value.empty() && m.get(k + key) == value; };
    const fs::path disc = p.langDisc(c, c.language);
    std::error_code ec;
    const auto archive = fs::file_size(disc / kPatched, ec);
    if (ec || !matches("version", std::to_string(kViewVersion)) ||
        !matches("folder", u8(c.dataDir)) ||  // junctions hold absolute paths: a moved folder needs new ones
        !matches("source", langSource(p, c.language)) || !matches("archive_size", std::to_string(archive)) ||
        !matches("program", cachedSha(p.langElf(c, c.language))) || !fs::exists(disc / "PS3_GAME" / "PARAM.SFO", ec))
        return false;
    return !thorough || (matches("archive", sha256File(disc / kPatched)) && viewIntact(p.disc(c), disc) &&
                         sha256File(p.langDir / c.language / "movies.tsv") == sha256File(disc / kSubtitles) &&  // both may be missing
                         sha256File(p.langDir / c.language / "ui.tsv") == sha256File(disc / kInterface));
}

static bool discCurrent(const Paths& p, const Config& c, const Manifest& m) {
    if (m.get("disc.version") != std::to_string(kDiscVersion)) return false;
    const auto files = readFileList(p.fileList(c));
    if (!wholeDisc(files)) return false;
    for (const auto& f : files)
        if (!sameSize(p.disc(c) / fromU8(f.name), f.size)) return false;
    return true;
}

Status queryStatus(const Paths& p, const Config& c) {
    Status st;
    std::error_code ec;
    st.gameExe = fs::exists(p.game, ec);
    const auto story = fs::file_size(p.langDir / (c.language == "ja" ? kTranslations[0] : c.language) / "story.tsv", ec);
    st.wholeStory = !ec && story > 500'000;  // the complete script takes over a megabyte
    if (c.dataDir.empty()) return st;
    const auto m = Manifest::load(p.manifest(c));
    st.discReady = discCurrent(p, c, m);
    if (!st.discReady && m.get("disc.version").empty()) st.legacy = legacyDisc(p.disc(c));
    st.checkPending = m.get("check") == "pending";
    st.elfReady = cachedSha(p.elf(c)) == kElfSha256;
    st.langReady = st.discReady && langCurrent(p, c, m, false);
    return st;
}

DiscInfo probeDisc(const fs::path& iso) {
    DiscInfo d;
    std::error_code ec;
    if (iso.empty() || !fs::is_regular_file(iso, ec)) return d;
    try {
        const auto game = imbk::Game::open(iso);
        const auto raw = game.file("PS3_GAME/PARAM.SFO").readAll();
        // An encrypted dump has a readable file table but scrambled files.
        if (raw.size() < 4 || std::memcmp(raw.data(), "\0PSF", 4) != 0) { d.err = Err::Encrypted; return d; }
        const auto sfo = imbk::parseSfo(raw);
        const auto get = [&](const char* k) { const auto it = sfo.find(k); return it == sfo.end() ? std::string() : it->second; };
        d.titleId = get("TITLE_ID");
        d.version = get("APP_VER");
        for (const auto& f : game.allFiles()) { ++d.files; d.bytes += game.file(f).size(); }
        d.err = d.titleId == kTitleId ? Err::None : Err::WrongDisc;
    } catch (const std::exception&) {
        d.err = Err::NotADisc;
    }
    return d;
}

bool isSupportedElf(const fs::path& file) { return cachedSha(file) == kElfSha256; }

std::vector<std::uint8_t> readDiscFile(const fs::path& isoOrDir, const char* name) {
    try {
        const auto f = imbk::Game::open(isoOrDir).file(std::string("PS3_GAME/") + name);
        if (f.size() <= (64u << 20)) return f.readAll();
    } catch (const std::exception&) {
    }
    return {};
}

static fs::path existingAncestor(fs::path d) {
    std::error_code ec;
    d = fs::absolute(d, ec);
    while (!d.empty() && !fs::exists(d, ec) && d != d.parent_path()) d = d.parent_path();
    return d;
}

static std::uint64_t freeSpace(const fs::path& dir) {
    ULARGE_INTEGER avail{};
    return GetDiskFreeSpaceExW(existingAncestor(dir).c_str(), &avail, nullptr, nullptr) ? avail.QuadPart : 0;
}

// Hard links and junctions, which the English version is made of: NTFS.
static bool supportsLinks(const fs::path& dir) {
    wchar_t root[MAX_PATH * 2];
    DWORD flags = 0;
    if (!GetVolumePathNameW(existingAncestor(dir).c_str(), root, (DWORD)std::size(root)) ||
        !GetVolumeInformationW(root, nullptr, 0, nullptr, nullptr, &flags, nullptr, 0)) return true;  // cannot tell
    return (flags & FILE_SUPPORTS_HARD_LINKS) && (flags & FILE_SUPPORTS_REPARSE_POINTS);
}

Space querySpace(const Paths& p, const Config& c, const DiscInfo& disc) {
    Space sp;
    sp.free = freeSpace(c.dataDir);
    // What the disc takes, minus what an earlier run already extracted, plus
    // room for the program, RPCS3 while it is used and the patched archive.
    constexpr std::uint64_t kMargin = 512ull << 20;
    std::uint64_t have = 0;
    const auto total = disc.bytes ? disc.bytes : kDiscBytes;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(p.disc(c), ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e2;
        if (!it->is_regular_file(e2)) continue;
        const auto size = it->file_size(e2);
        if (e2) continue;
        // A file whose copy was interrupted is started again: its space comes back.
        (it->path().extension() == ".part" ? sp.free : have) += size;
    }
    sp.needed = (total > have ? total - have : 0) + kMargin;
    sp.ntfs = supportsLinks(c.dataDir);
    return sp;
}

// data/ next to the launcher, unless that is a poor place for ten gigabytes:
// too little room, no links, not writable, or a folder OneDrive would upload.
// Then the drive of Windows, or else the one with the most room.
fs::path Paths::defaultData() const {
    const fs::path here = base / "data";
    if (inspectFolder(here) == Folder::Ours) return here;
    constexpr std::uint64_t kWanted = kDiscBytes + (1ull << 30);
    const auto good = [](const fs::path& d) { return freeSpace(d) >= kWanted && supportsLinks(d); };
    const auto synced = [&] {
        std::error_code ec;
        for (const wchar_t* name : {L"OneDrive", L"OneDriveConsumer", L"OneDriveCommercial"})
            if (const wchar_t* cloud = _wgetenv(name); cloud && *cloud)
                for (fs::path d = base; d != d.parent_path(); d = d.parent_path()) if (fs::equivalent(d, cloud, ec)) return true;
        return false;
    };
    const auto writable = [&] {
        const fs::path probe = base / (L".imbk-write-" + std::to_wstring(GetCurrentProcessId()));
        const HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        CloseHandle(h);
        return true;
    };
    if (good(here) && !synced() && writable()) return here;
    wchar_t windows[MAX_PATH] = L"";
    GetWindowsDirectoryW(windows, MAX_PATH);
    fs::path best;
    std::uint64_t most = 0;
    const DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        const std::wstring root = std::wstring(1, (wchar_t)(L'A' + i)) + L":\\";
        if (!(drives >> i & 1) || GetDriveTypeW(root.c_str()) != DRIVE_FIXED || !good(root)) continue;
        const fs::path d = fs::path(root) / "Games" / "Imabikiso";
        if (inspectFolder(d) == Folder::Ours) return d;
        if (inspectFolder(d) != Folder::Empty) continue;
        // Any other drive can be a slow or removable one.
        const auto room = towupper(windows[0]) == root[0] ? ~0ull : freeSpace(root);
        if (room > most) { most = room; best = d; }
    }
    return best.empty() ? here : best;
}

// ---------------------------------------------------------------- state -----

static double now() { return (double)GetTickCount64() / 1000.0; }

void State::setStep(Step st, const std::string& s, float p) {
    {
        std::lock_guard<std::mutex> lk(mu);
        stage = st;
        step = s;
        progress = p;
        bytesDone = bytesTotal = 0;
        extractStart = 0;
    }
    addLog("== " + s);
}

void State::setProgress(float p) {
    std::lock_guard<std::mutex> lk(mu);
    progress = p;
}

void State::setBytes(std::uint64_t done, std::uint64_t total) {
    std::lock_guard<std::mutex> lk(mu);
    if (extractStart == 0) { extractStart = now(); bytesAtStart = done; }
    bytesDone = done;
    bytesTotal = total;
    progress = total ? (float)((double)done / (double)total) : 0.f;
}

void State::addLog(const std::string& line) {
    std::lock_guard<std::mutex> lk(mu);
    log.push_back(line);
    while (log.size() > 400) { log.pop_front(); ++dropped; }
    if (!logFile.empty()) std::ofstream(logFile, std::ios::binary | std::ios::app) << line << "\r\n";
}

// ---------------------------------------------------------------- helpers ---

static std::wstring quote(const fs::path& p) { return L"\"" + p.wstring() + L"\""; }

// Only one launcher at a time may change (or play from) a data folder. The
// game and the tools inherit the handle, so the folder stays locked as long as
// one of them runs, even when the launcher is closed meanwhile.
class DataLock {
public:
    explicit DataLock(const fs::path& dataDir) {
        const fs::path f = dataDir / ".imbk-lock";
        SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
        h_ = CreateFileW(f.c_str(), GENERIC_WRITE, 0, &sa, OPEN_ALWAYS,
                         FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (h_ != INVALID_HANDLE_VALUE) return;
        const DWORD e = GetLastError();
        if (e == ERROR_SHARING_VIOLATION || (e == ERROR_ACCESS_DENIED && fs::exists(f)))
            fail(Err::Busy, "Another launcher or the game is already using " + u8(dataDir), u8(dataDir));
        fail(Err::NotWritable, "Cannot write to " + u8(dataDir) + " (Windows error " + std::to_string(e) + ")", u8(dataDir));
    }
    ~DataLock() { if (h_ != INVALID_HANDLE_VALUE) CloseHandle(h_); }
    HANDLE handle() const { return h_; }
    DataLock(const DataLock&) = delete;
    DataLock& operator=(const DataLock&) = delete;

private:
    HANDLE h_ = INVALID_HANDLE_VALUE;
};

constexpr int kCancelled = -1, kTimedOut = -2, kNotStarted = -3;

// Runs a console program, streaming its output lines to `onLine`. The process
// and anything it starts live in a job object, so cancel (or a timeout, in
// ms, 0 = none) ends all of them. Returns the exit code or one of the k* above.
template <class F>
static int runProcess(const std::wstring& cmdline, const fs::path& cwd, State& s, F onLine, DWORD timeoutMs = 0) {
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return kNotStarted;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim{};
    lim.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (job) SetInformationJobObject(job, JobObjectExtendedLimitInformation, &lim, sizeof lim);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi{};
    std::wstring cmd = cmdline;
    const BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                                   nullptr, cwd.empty() ? nullptr : cwd.c_str(), &si, &pi);
    CloseHandle(wr);
    if (!ok) {
        CloseHandle(rd);
        if (job) CloseHandle(job);
        s.addLog("cannot start: " + toUtf8(cmdline));
        return kNotStarted;
    }
    if (job && !AssignProcessToJobObject(job, pi.hProcess)) {  // then only the process itself can be ended
        CloseHandle(job);
        job = nullptr;
    }
    const bool started = ResumeThread(pi.hThread) != (DWORD)-1;
    std::string pending;
    char buf[4096];
    DWORD got = 0;
    int result = started ? 0 : kNotStarted;
    const ULONGLONG start = GetTickCount64();
    bool pipeOpen = true;
    while (started) {
        if (s.cancel) { result = kCancelled; break; }
        if (timeoutMs && GetTickCount64() - start > timeoutMs) { result = kTimedOut; break; }
        DWORD avail = 0;
        if (pipeOpen && !PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr)) pipeOpen = false;
        if (avail) {
            if (!ReadFile(rd, buf, std::min<DWORD>(avail, sizeof buf), &got, nullptr) || got == 0) { pipeOpen = false; continue; }
            pending.append(buf, got);
            size_t nl;
            while ((nl = pending.find_first_of("\r\n")) != std::string::npos) {
                std::string line = pending.substr(0, nl);
                pending.erase(0, nl + 1);
                if (!line.empty()) onLine(line);
            }
            continue;
        }
        // Nothing to read: done once the process has exited and the pipe is drained.
        if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) {
            if (!pipeOpen || !PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) || avail == 0) break;
        }
    }
    if (!pending.empty()) onLine(pending);
    if (result != 0) {
        if (job) TerminateJobObject(job, 1);
        else TerminateProcess(pi.hProcess, 1);
        // The data folder must not be unlocked while the process may still write.
        WaitForSingleObject(pi.hProcess, 60000);
    } else {
        DWORD code = 1;
        GetExitCodeProcess(pi.hProcess, &code);
        result = (int)code;
    }
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(rd);
    if (job) CloseHandle(job);
    return result;
}

// ---------------------------------------------------------------- steps -----

static void requireNtfs(const Paths& p, const Config& c) {
    if (!querySpace(p, c, {}).ntfs)
        fail(Err::NotNtfs, "The game folder must be on an NTFS drive.", u8(fs::absolute(c.dataDir).root_path()));
}

static void stepVerify(const Paths& p, const Config& c, State& s) {
    s.setStep(Step::Check, "Checking your disc image", -1.f);
    const auto d = probeDisc(c.iso);
    if (d.err == Err::Encrypted) fail(d.err, "This disc image is still encrypted. A decrypted one is needed.", u8(c.iso));
    if (d.err == Err::NotADisc) fail(d.err, "This file is not a PS3 disc image.", u8(c.iso));
    if (d.err == Err::WrongDisc) fail(d.err, "This disc is " + d.titleId + ", not Imabikiso (BLJM60042).", d.titleId);
    const int rc = runProcess(quote(p.imbk) + L" verify " + quote(c.iso), {}, s,
                              [&](const std::string& l) { s.addLog(l); });
    checkCancel(s);
    if (rc == kNotStarted) fail(Err::NoTool, "imbk.exe does not start.", u8(p.imbk));
    if (rc != 0) fail(Err::AlteredDisc, "This disc image differs from the supported release (Imabikiso, BLJM60042 01.00).", d.titleId);
}

// What the launcher deletes or fills must really be inside the data folder.
static void refuseLinks(std::initializer_list<fs::path> dirs) {
    for (const auto& d : dirs)
        if (isLink(d)) fail(Err::OtherFolder, u8(d) + " is a link to another folder: remove it.", u8(d));
}

static void checkSpace(const Paths& p, const Config& c, const DiscInfo& d) {
    const auto sp = querySpace(p, c, d);
    if (sp.free >= sp.needed) return;
    const auto mb = [](std::uint64_t b) { return std::to_string((b + (1u << 20) - 1) >> 20); };
    fail(Err::NoSpace, "Not enough disk space: " + mb(sp.needed) + " MB needed, " + mb(sp.free) + " MB free in " + u8(c.dataDir),
         mb(sp.needed) + "/" + mb(sp.free));
}

static void stepUnpack(const Paths& p, const Config& c, State& s, Manifest& m, bool recheck) {
    const fs::path disc = p.disc(c);
    refuseLinks({disc, c.dataDir / "lang"});
    const auto info = probeDisc(c.iso);
    // Files may be replaced: the language views hold links to the old ones (and
    // keep their space), so they go first and are rebuilt afterwards. A check
    // that is interrupted leaves the disc usable but is not forgotten.
    m.erasePrefix("lang.");
    if (recheck) m.kv["check"] = "pending";
    else m.erasePrefix("disc.");
    m.save(p.manifest(c));
    for (const char* l : kTranslations)
        if (const auto root = p.langRoot(c, l); !removeTree(root)) fail(Err::Locked, "Cannot remove " + u8(root) + ": a file in it is in use.", u8(root));
    checkSpace(p, c, info);
    s.setStep(Step::Extract, recheck ? "Checking every game file" : "Extracting the game files (about 9 GB)", 0.f);
    std::error_code ec;
    fs::create_directories(disc, ec);
    if (ec) fail(Err::NotWritable, "Cannot create " + u8(disc), u8(c.dataDir));
    if (!recheck) fs::remove(disc / ".imbk-complete", ec);  // marker of older launchers
    // Files are written under a temporary name and renamed when complete, so a
    // run that stops anywhere continues with the first missing file.
    const int rc = runProcess(quote(p.imbk) + L" unpack " + quote(c.iso) + L" " + quote(disc) + L" --progress --list " +
                                  quote(p.fileList(c)) + (recheck ? L" --check" : L""),
                              {}, s, [&](const std::string& l) {
                                  unsigned long long done = 0, total = 0;
                                  if (std::sscanf(l.c_str(), "@ %llu %llu", &done, &total) == 2) s.setBytes(done, total);
                                  else s.addLog(l);
                              });
    checkCancel(s);
    if (rc == kNotStarted) fail(Err::NoTool, "imbk.exe does not start.", u8(p.imbk));
    if (rc != 0) {
        checkSpace(p, c, info);
        fail(Err::Extract, "Extraction failed (exit code " + std::to_string(rc) + "). It will resume where it stopped.");
    }
    const auto files = readFileList(p.fileList(c));
    m.kv["disc.version"] = std::to_string(kDiscVersion);
    m.kv["disc.title"] = kTitleId;
    m.kv["disc.files"] = std::to_string(files.size());
    m.kv.erase("check");
    if (!discCurrent(p, c, m)) fail(Err::Extract, "The extracted files are incomplete.");
    m.save(p.manifest(c));
    fs::remove(disc / ".imbk-complete", ec);
}

// Takes over the files of a launcher that had no manifest yet.
static bool adoptLegacy(const Paths& p, const Config& c, State& s, Manifest& m) {
    std::vector<ListedFile> files;
    if (!m.get("disc.version").empty() || !legacyDisc(p.disc(c), &files)) return false;
    std::string list = std::string(kListHeader) + kTitleId + "\n";
    for (const auto& f : files) list += "-\t" + std::to_string(f.size) + "\t" + f.name + "\n";
    if (!writeAtomic(p.fileList(c), list)) return false;
    m.kv["disc.version"] = std::to_string(kDiscVersion);
    m.kv["disc.title"] = kTitleId;
    m.kv["disc.files"] = std::to_string(files.size());
    m.save(p.manifest(c));
    s.addLog("Keeping the game files extracted by an earlier version of the launcher.");
    return true;
}

// The official RPCS3 build, for the time of one decryption: its program and
// libraries only, which is all `--decrypt` needs.
static fs::path fetchRpcs3(const fs::path& dir, State& s) {
    s.setStep(Step::Fetch, std::string("Downloading RPCS3 ") + Rpcs3Build::version + " from github.com/RPCS3", 0.f);
    s.setBytes(0, Rpcs3Build::size);
    Download got;
    for (int attempt = 1; ; ++attempt) {
        got = download(Rpcs3Build::host, Rpcs3Build::path, Rpcs3Build::size, s.cancel, [&](std::uint64_t n) { s.setBytes(n, Rpcs3Build::size); });
        checkCancel(s);
        if (got.error.empty()) break;
        s.addLog("Download failed: " + got.error);
        if (attempt == 3) fail(Err::Download, "RPCS3 could not be downloaded: " + got.error, got.error);
        for (int i = 0; i < 10 * attempt && !s.cancel; ++i) Sleep(100);
    }
    const auto hash = sha256Text(std::string(got.data.begin(), got.data.end()));
    s.addLog("RPCS3 archive sha256 " + hash);
    if (hash != Rpcs3Build::sha256) fail(Err::DownloadAltered, "The downloaded file is not the expected RPCS3 build. It was not used.");

    s.setStep(Step::Program, "Preparing the game executable", -1.f);
    std::error_code ec;
    fs::create_directories(dir, ec);
    try {
        const auto wanted = [](const std::wstring& name) {
            if (name.find_first_of(L"/\\:") != std::wstring::npos) return false;
            return sameName(name, L"rpcs3.exe") || sameName(fs::path(name).extension(), L".dll");
        };
        unpack7z(got.data, wanted, [&](const std::wstring& name, std::span<const std::uint8_t> data) {
            checkCancel(s);
            std::ofstream out(dir / name, std::ios::binary);
            out.write((const char*)data.data(), (std::streamsize)data.size());
            out.close();
            if (!out) throw std::runtime_error("cannot write " + toUtf8(name));
        });
    } catch (const Fail&) {
        throw;
    } catch (const std::exception& e) {
        fail(Err::Unpack, std::string("RPCS3 could not be unpacked: ") + e.what(), u8(dir));
    }
    return dir / "rpcs3.exe";
}

static void stepElf(const Paths& p, const Config& c, State& s, Manifest& m, bool disc) {
    const fs::path out = p.elf(c), tmp = p.temp(c);
    s.setStep(Step::Program, "Preparing the game executable", -1.f);
    std::error_code ec;
    // Whatever happens, neither RPCS3 nor the decrypted copy stays behind.
    struct Cleaner { fs::path dir; ~Cleaner() { for (int i = 0; i < 20 && !removeTree(dir); ++i) Sleep(100); } } const cleaner{tmp};
    fs::path elf;
    if (!c.eboot.empty()) {
        elf = c.eboot;
        if (!fs::exists(elf, ec)) fail(Err::WrongElf, "EBOOT.ELF not found: " + u8(elf), u8(elf));
    } else {
        if (!removeTree(tmp)) fail(Err::Locked, "Cannot remove " + u8(tmp) + ": a file in it is in use.", u8(tmp));
        fs::create_directories(tmp);
        const auto program = readDiscFile(disc ? p.disc(c) : c.iso, "USRDIR/EBOOT.BIN");
        if (program.empty()) fail(Err::AlteredDisc, "EBOOT.BIN cannot be read from the disc.");
        const fs::path bin = tmp / "EBOOT.BIN";
        if (!writeAtomic(bin, std::string(program.begin(), program.end()))) fail(Err::NotWritable, "Cannot write " + u8(bin), u8(c.dataDir));
        if (sha256File(bin) == kElfSha256) elf = bin;  // an image whose program was decrypted beforehand
        else {
            const bool own = !c.rpcs3.empty() && fs::is_regular_file(c.rpcs3, ec);
            const fs::path rpcs3 = own ? c.rpcs3 : fetchRpcs3(tmp / "rpcs3", s);
            s.addLog("Decrypting EBOOT.BIN with " + std::string(own ? "the RPCS3 you chose" : "RPCS3") + "...");
            // A missing library is reported here, not in a Windows box of its own.
            const UINT mode = SetErrorMode(SEM_FAILCRITICALERRORS);
            const int rc = runProcess(quote(rpcs3) + L" --decrypt " + quote(bin), tmp, s, [&](const std::string& l) { s.addLog(l); }, 2 * 60 * 1000);
            SetErrorMode(mode);
            checkCancel(s);
            if (rc == kTimedOut) fail(Err::DecryptTimeout, "RPCS3 did not finish decrypting within 2 minutes.");
            elf = tmp / "EBOOT.elf";
            if (!fs::exists(elf, ec)) {
                char code[24];
                std::snprintf(code, sizeof code, "0x%X", (unsigned)rc);
                fail(Err::DecryptFailed, std::string("RPCS3 did not produce EBOOT.elf (exit code ") + code + ").", code);
            }
        }
    }
    const auto hash = sha256File(elf);
    s.addLog("EBOOT.ELF sha256 " + hash);
    if (hash != kElfSha256) {
        if (c.eboot.empty()) fail(Err::AlteredDisc, "The decrypted program is not the supported one (BLJM60042 v01.00).");
        fail(Err::WrongElf, "This EBOOT.ELF is not the supported one (BLJM60042 v01.00).", u8(elf));
    }
    if (!fs::equivalent(elf, out, ec)) imbk::Slice::wholeFile(elf).copyTo(out);
    m.kv["program.sha256"] = hash;
    m.save(p.manifest(c));
    fs::remove(c.dataDir / ".elf-verified", ec);  // marker of older launchers
}

// A directory junction (no admin rights needed, unlike symbolic links).
static bool createJunction(const fs::path& link, const fs::path& target) {
    const std::wstring print = fs::absolute(target).wstring();
    const std::wstring sub = L"\\??\\" + print;
    if (16 + (sub.size() + print.size() + 2) * 2 > MAXIMUM_REPARSE_DATA_BUFFER_SIZE) return false;
    if (!CreateDirectoryW(link.c_str(), nullptr)) return false;
    HANDLE h = CreateFileW(link.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                           FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h == INVALID_HANDLE_VALUE) { RemoveDirectoryW(link.c_str()); return false; }
    const WORD subBytes = (WORD)(sub.size() * 2), printBytes = (WORD)(print.size() * 2);
    const WORD dataLen = (WORD)(8 + subBytes + 2 + printBytes + 2);
    std::vector<BYTE> buf(8 + dataLen, 0);
    auto put16 = [&](size_t at, WORD v) { std::memcpy(&buf[at], &v, 2); };
    const DWORD tag = IO_REPARSE_TAG_MOUNT_POINT;
    std::memcpy(&buf[0], &tag, 4);
    put16(4, dataLen);
    put16(8, 0);                      // substitute name offset
    put16(10, subBytes);
    put16(12, (WORD)(subBytes + 2));  // print name offset
    put16(14, printBytes);
    std::memcpy(&buf[16], sub.c_str(), subBytes);
    std::memcpy(&buf[16 + subBytes + 2], print.c_str(), printBytes);
    DWORD ret = 0;
    const BOOL ok = DeviceIoControl(h, FSCTL_SET_REPARSE_POINT, buf.data(), (DWORD)buf.size(), nullptr, 0, &ret, nullptr);
    CloseHandle(h);
    if (!ok) RemoveDirectoryW(link.c_str());
    return ok != 0;
}

// A per-language disc view: every directory is a junction to the extracted
// disc except those on the way to the one patched archive, whose files are
// hard links. Nothing of the 9 GB is copied; it needs NTFS (checked beforehand).
static void mirror(const fs::path& src, const fs::path& dst, const fs::path& rel, State& s) {
    fs::create_directories(dst);
    for (const auto& e : fs::directory_iterator(src)) {
        const fs::path name = e.path().filename(), r = rel / name, t = dst / name;
        checkCancel(s);
        if (e.is_directory() && leadsToPatched(r)) {
            mirror(e.path(), t, r, s);
            continue;
        }
        if (!e.is_directory() && leftover(name)) continue;
        if (e.is_directory()) {
            if (!createJunction(t, e.path())) fail(Err::NotNtfs, "Cannot create a folder junction in " + u8(dst) + " (NTFS needed).", u8(dst.root_path()));
        } else if (!CreateHardLinkW(t.c_str(), e.path().c_str(), nullptr)) {
            fail(Err::NotNtfs, "Cannot create a hard link in " + u8(dst) + " (Windows error " + std::to_string(GetLastError()) + ")",
                 u8(dst.root_path()));
        }
    }
}

static void applyMenu(const fs::path& tsv, const fs::path& elfIn, const fs::path& elfOut) {
    std::ifstream in(elfIn, std::ios::binary);
    std::vector<char> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::ifstream m(tsv, std::ios::binary);
    if (!m) fail(Err::LangFiles, "Missing menu translation " + u8(tsv), u8(tsv));
    std::string line;
    while (std::getline(m, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ls(line);
        std::string a, b, text;
        std::getline(ls, a, '\t');
        std::getline(ls, b, '\t');
        std::getline(ls, text);
        if (a == "elf_sha256") {
            if (b != kElfSha256) fail(Err::LangFiles, "menu.tsv targets another EBOOT.ELF", u8(tsv));
            continue;
        }
        const size_t off = std::strtoul(a.c_str(), nullptr, 16), size = std::strtoul(b.c_str(), nullptr, 10);
        if (!off || !size || text.size() > size || off > data.size() || size > data.size() - off)
            fail(Err::LangFiles, "menu.tsv entry does not fit: " + line, u8(tsv));
        std::fill(data.begin() + off, data.begin() + off + size, '\0');
        std::copy(text.begin(), text.end(), data.begin() + off);
    }
    if (m.bad()) fail(Err::LangFiles, "Cannot read " + u8(tsv), u8(tsv));
    if (!writeAtomic(elfOut, std::string(data.begin(), data.end())))
        fail(Err::NotWritable, "Cannot write " + u8(elfOut), u8(elfOut.parent_path()));
}

// Translated files of the patched archive other than the script: menu pictures,
// flowchart titles, recaps. A file in lang/<language>/files takes the place of
// the archive entry of the same name. The game reads pictures at fixed places,
// so their size and header must match. Optional, like the subtitles.
static void applyFiles(const fs::path& dir, const fs::path& archive) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return;
    imbk::Bytes whole;
    {
        const auto afs = imbk::Afs::parse(imbk::Slice::wholeFile(archive));
        std::map<std::string, imbk::Bytes> parts;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string name = u8(it->path().filename());
            const auto* e = afs.find(name);
            if (!e) fail(Err::LangFiles, "The game has no such file: " + u8(it->path()), u8(it->path()));
            auto data = imbk::Slice::wholeFile(it->path()).readAll();
            const auto old = afs.data(*e).readAll();
            if (sameName(it->path().extension(), L".dds") &&
                (data.size() != old.size() || data.size() < 128 || std::memcmp(data.data(), old.data(), 128) != 0))
                fail(Err::LangFiles, "This picture does not match the game's: " + u8(it->path()), u8(it->path()));
            parts[name] = std::move(data);
        }
        if (ec) fail(Err::LangFiles, "Cannot read " + u8(dir), u8(dir));
        if (parts.empty()) return;
        whole = afs.rebuild(parts);
    }
    if (!writeAtomic(archive, std::string(whole.begin(), whole.end())))
        fail(Err::NotWritable, "Cannot write " + u8(archive), u8(archive.parent_path()));
}

static void stepLanguage(const Paths& p, const Config& c, State& s, Manifest& m) {
    const std::string l = c.language;
    if (l == "ja") return;
    const fs::path story = p.langDir / l / "story.tsv", root = p.langRoot(c, l);
    std::error_code ec;
    if (!fs::exists(story, ec)) fail(Err::LangFiles, "Missing translation file " + u8(story), u8(story));
    s.setStep(Step::Language, "Preparing the " + std::string(l == "en" ? "English" : l == "fr" ? "French" : l) + " version", -1.f);
    requireNtfs(p, c);
    // Always rebuilt from scratch: it takes a second or two, and a view that is
    // half old and half new cannot happen. The manifest vouches for it last.
    refuseLinks({c.dataDir / "lang", root});
    m.erasePrefix("lang." + l + ".");
    m.save(p.manifest(c));
    if (!removeTree(root)) fail(Err::Locked, "Cannot replace " + u8(root) + ": a file in it is in use.", u8(root));
    mirror(p.disc(c), p.langDisc(c, l), {}, s);
    checkCancel(s);
    // The patch is written into the view, never through a link into the disc.
    for (fs::path rel = kPatched.parent_path(); ; rel = rel.parent_path()) {
        if (!isRealDir(p.langDisc(c, l) / rel)) fail(Err::Internal, u8(p.langDisc(c, l) / rel) + " is not a folder of its own.");
        if (rel.empty()) break;
    }
    // The untouched script comes from the extracted disc, so the image is not needed any more.
    const int rc = runProcess(quote(p.imbk) + L" patch " + quote(p.disc(c)) + L" " + quote(story) + L" " + quote(p.langDisc(c, l)),
                              {}, s, [&](const std::string& x) { s.addLog(x); });
    checkCancel(s);
    if (rc == kNotStarted) fail(Err::NoTool, "imbk.exe does not start.", u8(p.imbk));
    if (rc != 0) fail(Err::Patch, "Applying the translation failed (see the log).");
    applyFiles(p.langDir / l / "files", p.langDisc(c, l) / kPatched);
    applyMenu(p.langDir / l / "menu.tsv", p.elf(c), p.langElf(c, l));
    for (const auto& [name, to] : {std::pair("movies.tsv", kSubtitles), std::pair("ui.tsv", kInterface)}) {
        std::ifstream texts(p.langDir / l / name, std::ios::binary);
        if (!texts) continue;
        const fs::path out = p.langDisc(c, l) / to;
        if (!writeAtomic(out, std::string(std::istreambuf_iterator<char>(texts), {})))
            fail(Err::NotWritable, "Cannot write " + u8(out), u8(out.parent_path()));
    }
    const std::string k = "lang." + l + ".";
    m.kv[k + "version"] = std::to_string(kViewVersion);
    m.kv[k + "folder"] = u8(c.dataDir);
    m.kv[k + "source"] = langSource(p, l);
    m.kv[k + "archive"] = sha256File(p.langDisc(c, l) / kPatched);
    m.kv[k + "archive_size"] = std::to_string(fs::file_size(p.langDisc(c, l) / kPatched));
    m.kv[k + "program"] = cachedSha(p.langElf(c, l));
    if (!langCurrent(p, c, m, true)) fail(Err::Patch, "The prepared files cannot be read back.");
    m.save(p.manifest(c));
}

// Runs `work` on its own thread and turns whatever stops it into State.
static void runWorker(State& s, std::atomic<bool>& flag, std::function<void()> work) {
    std::thread([&s, &flag, work = std::move(work)] {
        std::string msg, detail;
        Err code = Err::None;
        try {
            work();
        } catch (const Fail& e) {
            code = e.code; msg = e.what(); detail = e.detail;
        } catch (const std::exception& e) {
            code = Err::Internal; msg = e.what();
        }
        if (code != Err::None) {
            s.addLog("ERROR: " + msg);
            std::lock_guard<std::mutex> lk(s.mu);
            s.error = msg;
            s.errDetail = detail;
            s.err = code;
            s.step = "Stopped";
        }
        flag = false;
        ++s.finished;  // last: whoever sees it also sees the result and the flag
    }).detach();
}

static void resetErrors(State& s) {
    s.cancel = false;
    std::lock_guard<std::mutex> lk(s.mu);
    s.error.clear();
    s.errDetail.clear();
    s.err = Err::None;
    s.stage = Step::None;
    s.step.clear();
    s.progress = -1.f;
}

static void openLog(const Paths& p, State& s) {
    std::error_code ec;
    fs::create_directories(p.logs, ec);
    std::lock_guard<std::mutex> lk(s.mu);
    s.logFile = p.logs / "install.log";
    std::ofstream(s.logFile, std::ios::binary | std::ios::trunc);
}

static void checkFolder(const Paths& p, const Config& c) {
    std::error_code ec;
    // The launcher's own folder has a lang/ too: the shipped translations.
    if (inspectFolder(c.dataDir) == Folder::Other || fs::equivalent(c.dataDir, p.base, ec))
        fail(Err::OtherFolder, u8(c.dataDir) + " holds other files. Choose an empty folder.", u8(c.dataDir));
}

bool startInstall(const Paths& p, const Config& c, State& s, bool recheck) {
    if (s.gameRunning || s.busy.exchange(true)) return false;
    resetErrors(s);
    runWorker(s, s.busy, [p, c, &s, recheck] {
        openLog(p, s);
        std::error_code ec;
        if (notUnzipped(p)) fail(Err::NotUnzipped, "The launcher was started from inside its zip file.");
        if (!fs::exists(p.imbk, ec)) fail(Err::NoTool, "imbk.exe is missing next to the launcher.", u8(p.imbk));
        s.setStep(Step::Check, "Checking this PC", -1.f);
        if (const Err e = checkSystem(); e != Err::None)
            fail(e, e == Err::OldWindows ? "Windows 10 version 1903 or later is needed."
                  : e == Err::OldProcessor ? "This processor lacks AVX2, which the game needs."
                                           : "No DirectX 12 graphics card (feature level 11_0) was found.");
        checkFolder(p, c);
        fs::create_directories(c.dataDir, ec);
        if (ec) fail(Err::NotWritable, "Cannot create " + u8(c.dataDir), u8(c.dataDir));
        const DataLock lock(c.dataDir);
        auto m = Manifest::load(p.manifest(c));
        if (m.kv.empty()) m.save(p.manifest(c));  // from here on the folder is ours
        const bool disc = discCurrent(p, c, m) || adoptLegacy(p, c, s, m);
        const bool decrypt = cachedSha(p.elf(c)) != kElfSha256;
        if (decrypt && c.eboot.empty()) switch (checkRpcs3Parts()) {
        case Parts::NoRuntime: fail(Err::NoRuntime, "Microsoft's Visual C++ runtime is missing: RPCS3 needs it.");
        case Parts::NoVulkan: fail(Err::NoVulkan, "vulkan-1.dll is missing: RPCS3 needs a complete graphics driver.");
        default: break;
        }
        if (!disc || recheck) {
            if (c.iso.empty() || !fs::exists(c.iso, ec))
                fail(Err::NoIso, "Choose your Imabikiso disc image (.iso) first.", u8(c.iso));
            stepVerify(p, c, s);
            if (!disc) {
                requireNtfs(p, c);
                checkSpace(p, c, probeDisc(c.iso));
            }
        }
        if (decrypt) stepElf(p, c, s, m, disc);
        if (!disc || recheck) stepUnpack(p, c, s, m, recheck || m.get("check") == "pending");
        if (!langCurrent(p, c, m, true)) stepLanguage(p, c, s, m);
        if (!fs::exists(p.game, ec))
            fail(Err::NoGameExe, "Game files ready, but game\\ImabikisoPC.exe is missing next to the launcher.", u8(p.game));
        s.setStep(Step::Done, "Ready to play", 1.f);
    });
    return true;
}

// ---------------------------------------------------------------- play ------

static std::wstring environmentWith(const std::map<std::wstring, std::wstring>& set) {
    // Windows environment names are case-insensitive, including inherited overrides.
    const auto less = [](const std::wstring& a, const std::wstring& b) {
        return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    };
    std::map<std::wstring, std::wstring, decltype(less)> env(less);
    if (wchar_t* block = GetEnvironmentStringsW()) {
        for (const wchar_t* e = block; *e; e += wcslen(e) + 1) {
            const std::wstring kv = e;
            const auto eq = kv.find(L'=', 1);
            if (eq != std::wstring::npos) env[kv.substr(0, eq)] = kv.substr(eq + 1);
        }
        FreeEnvironmentStringsW(block);
    }
    // Strip test hooks and legacy settings inherited from the parent process.
    for (const wchar_t* k : {L"PAD_SCRIPT", L"PAD_FILE", L"LD_FRAME_DUMP", L"AUDIO_WAV",
                             L"IMBK_SUBTITLES", L"IMBK_CONFIRM", L"RSX_VSYNC", L"AUDIO_HOST_MUTE"}) env.erase(k);
    for (const auto& [k, v] : set) env[k] = v;
    std::wstring out;
    for (const auto& [k, v] : env) out += k + L"=" + v + L'\0';
    out += L'\0';
    return out;
}

// The runtime's picture window (class ps3recomp_null or ps3recomp_d3d12), or with
// `any` whatever the game shows, a message box for example.
static HWND gameWindow(DWORD pid, bool any = false) {
    struct Find { DWORD pid; bool any; HWND found; } f{pid, any, nullptr};
    EnumWindows([](HWND h, LPARAM l) -> BOOL {
        auto& f = *(Find*)l;
        DWORD pid = 0;
        wchar_t cls[64] = L"";
        GetWindowThreadProcessId(h, &pid);
        if (pid != f.pid || !IsWindowVisible(h)) return TRUE;
        GetClassNameW(h, cls, 64);
        if (!f.any && wcsncmp(cls, L"ps3recomp", 9) != 0) return TRUE;
        f.found = h;
        return FALSE;
    }, (LPARAM)&f);
    return f.found;
}

bool startPlay(const Paths& p, const Config& c, State& s) {
    if (s.busy || s.gameRunning.exchange(true)) return false;
    resetErrors(s);
    runWorker(s, s.gameRunning, [p, c, &s] {
        std::error_code ec;
        if (!fs::exists(p.game, ec)) fail(Err::NoGameExe, "game\\ImabikisoPC.exe is missing next to the launcher.", u8(p.game));
        if (inspectFolder(c.dataDir) != Folder::Ours) fail(Err::NotInstalled, "The game is not installed yet.");
        const DataLock lock(c.dataDir);
        {
            auto m = Manifest::load(p.manifest(c));
            const bool disc = discCurrent(p, c, m) || adoptLegacy(p, c, s, m);
            if (!disc || cachedSha(p.elf(c)) != kElfSha256) fail(Err::NotInstalled, "The game is not (completely) installed.");
            if (!langCurrent(p, c, m, true)) stepLanguage(p, c, s, m);
        }
        const bool ja = c.language == "ja";
        const fs::path vfs = ja ? p.disc(c) : p.langDisc(c, c.language);
        const fs::path elf = ja ? p.elf(c) : p.langElf(c, c.language);
        const fs::path profile = p.profiles / c.language;
        fs::create_directories(profile);
        fs::create_directories(p.logs);
        std::map<std::wstring, std::wstring> settings{
            {L"PS3_VFS_ROOT", vfs.wstring()},
            {L"PS3_TITLE", L"Imabikis\u014d Enhanced Edition"},
            {L"PS3_ENTER_BUTTON", L"circle"},   // what the game is told; the game program swaps the buttons itself
            {L"IMBK_SETTINGS", gameIni(p.ini).wstring()},
            {L"IMBK_LANGUAGE", fromU8(c.language).wstring()},
            {L"RSX_LIVE_DRAW", L"1"},
            {L"PS3_VERBOSE", L"0"},
            {L"AUDIO_FILL_CURSOR", L"1"},
            {L"AUDIO_HOST_PRIORITY", L"1"},
            {L"SPU_HOST_PRIORITY", L"1"},
            // Crash / hang reports (minidumps) go next to the game logs.
            {L"IMBK_DUMP_DIR", p.logs.wstring()},
        };
        const std::wstring env = environmentWith(settings);
        SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
        const auto openLogFile = [&](const char* name) {
            const HANDLE h = CreateFileW((p.logs / name).c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS,
                                         FILE_ATTRIBUTE_NORMAL, nullptr);
            return h == INVALID_HANDLE_VALUE ? nullptr : h;  // the game runs without a log rather than not at all
        };
        const HANDLE out = openLogFile("game.out.txt"), err = openLogFile("game.err.txt");
        // The game gets its logs and the folder's lock, and no other handle of ours.
        std::vector<HANDLE> inherit{lock.handle()};
        for (const HANDLE h : {out, err}) if (h) inherit.push_back(h);
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        std::vector<char> attributes(size);
        STARTUPINFOEXW six{};
        six.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)attributes.data();
        const bool listed = InitializeProcThreadAttributeList(six.lpAttributeList, 1, 0, &size) &&
                            UpdateProcThreadAttribute(six.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit.data(),
                                                      inherit.size() * sizeof(HANDLE), nullptr, nullptr);
        STARTUPINFOW& si = six.StartupInfo;
        si.cb = listed ? sizeof six : sizeof si;
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = out;
        si.hStdError = err;
        PROCESS_INFORMATION pi{};
        std::wstring cmd = quote(p.game) + L" " + quote(elf);
        s.setStep(Step::Done, "Starting the game (" + c.language + ")", 1.f);
        const BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE,
                                       CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW | (listed ? EXTENDED_STARTUPINFO_PRESENT : 0),
                                       (LPVOID)env.c_str(), profile.c_str(), &si, &pi);
        const DWORD why = ok ? 0 : GetLastError();
        if (listed) DeleteProcThreadAttributeList(six.lpAttributeList);
        if (out) CloseHandle(out);
        if (err) CloseHandle(err);
        if (!ok) fail(Err::GameStart, "Cannot start game\\ImabikisoPC.exe (Windows error " + std::to_string(why) + ")", std::to_string(why));
        CloseHandle(pi.hThread);
        {
            HWND window = nullptr;
            ULONGLONG gone = 0;
            bool opened = false;
            for (;;) {
                const DWORD w = WaitForSingleObject(pi.hProcess, opened ? 250 : 50);
                if (w == WAIT_OBJECT_0 || w == WAIT_FAILED) break;
                DWORD owner = 0;
                if (window && GetWindowThreadProcessId(window, &owner) && owner == pi.dwProcessId) continue;
                window = gameWindow(pi.dwProcessId);
                if (window) {
                    opened = true;
                    gone = 0;
                } else if (opened && !gameWindow(pi.dwProcessId, true)) {
                    // Closing the port's window (or Esc) stops the picture, but the
                    // program can go on unseen for ever: end it.
                    if (!gone) gone = GetTickCount64();
                    else if (GetTickCount64() - gone > 1500) {
                        s.addLog("The game's window was closed; ending its process.");
                        TerminateProcess(pi.hProcess, 0);
                        break;
                    }
                }
            }
        }
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD code = 0;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hProcess);
        char hex[16];
        std::snprintf(hex, sizeof hex, "0x%lX", (unsigned long)code);
        const std::string msg = std::string("Game closed (exit code ") + hex + "). Logs: logs\\game.err.txt";
        if (code != 0) {
            if (const Err e = checkSystem(); e != Err::None) fail(e, msg);  // the likely reason
            fail(Err::GameCrash, msg, hex);
        }
        s.addLog(msg);
    });
    return true;
}

// ---------------------------------------------------------------- update ----

bool startUpdate(const Paths& p, const Config& c, State& s, const Release& r) {
    if (s.gameRunning || s.busy.exchange(true)) return false;
    resetErrors(s);
    runWorker(s, s.busy, [p, c, &s, r] {
        openLog(p, s);
        s.setStep(Step::Update, "Downloading version " + r.tag + " from github.com", 0.f);
        s.setBytes(0, r.size);
        Download got;
        for (int attempt = 1; ; ++attempt) {
            got = download(L"github.com", r.path().c_str(), r.size, s.cancel, [&](std::uint64_t n) { s.setBytes(n, r.size); });
            checkCancel(s);
            if (got.error.empty()) break;
            s.addLog("Download failed: " + got.error);
            if (attempt == 3) fail(Err::UpdateDownload, "The new version could not be downloaded: " + got.error, got.error);
            for (int i = 0; i < 10 * attempt && !s.cancel; ++i) Sleep(100);
        }
        if (sha256Text(std::string(got.data.begin(), got.data.end())) != r.sha256)
            fail(Err::UpdateDownload, "The downloaded file is not the published one. It was not used.");
        PackageFiles files;
        try {
            files = packageFiles(got.data);
        } catch (const std::exception& e) {
            fail(Err::UpdateDownload, e.what());
        }
        checkCancel(s);
        // Not beside a game started from another launcher folder on the same data.
        std::optional<DataLock> lock;
        if (inspectFolder(c.dataDir) == Folder::Ours) lock.emplace(c.dataDir);
        s.setStep(Step::Update, "Replacing the files", 1.f);
        try {
            s.addLog(std::to_string(replaceFiles(p.base, files)) + " files replaced");
        } catch (const UpdateError& e) {
            fail(Err::UpdateFiles, std::string(e.what()) + ": " + u8(e.file), u8(e.file));
        }
        s.updated = true;
    });
    return true;
}

void openFolder(const fs::path& dir) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

} // namespace launcher
