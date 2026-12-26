// Headless side of the launcher: settings, the install steps and the game
// process. The UI only reads State and calls the entry points; all long work
// runs on a worker thread and reports through State.
#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace launcher {

struct Release;  // update.hpp

namespace fs = std::filesystem;

using IniValues = std::map<std::string, std::string>;

// Settings next to the exe. Only game.ini is shared with the game.
struct Config {
    fs::path iso;          // the user's own disc image
    fs::path rpcs3;        // the player's own rpcs3.exe; empty = the launcher fetches one for a moment
    fs::path eboot;        // or an already decrypted EBOOT.ELF
    fs::path dataDir;      // extracted disc and prepared languages
    std::string language = "en"; // game text: "ja", "en" or "fr"
    std::string uiLanguage = "auto"; // launcher: "auto" (follows Windows), "fr" or "en"
    int volume = 100;
    std::string windowSize = "1280x720";
    bool discord = true;
    bool vsync = false;
    bool mute = false;
    bool subtitles = true; // in the game's videos, translated versions only
    bool fullscreen = false;
    bool checkUpdates = true; // ask GitHub for a newer version at the start
    bool confirmCircle = false; // controllers: confirm on circle / B, as on Japanese consoles, instead of cross / A
    int windowW = 0, windowH = 0; // launcher window, in 96-dpi units; 0 = default
    bool windowMax = false;

    static Config load(const fs::path& file);
    bool save(const fs::path& file);
    void reloadGame(const fs::path& file, bool force = false);

private:
    IniValues gameValues() const;
    IniValues launcherValues() const;
    void readGame(const IniValues& values);
    IniValues savedGame, savedLauncher;
    fs::file_time_type gameTime{};
    bool migrating = false;
};

// Where everything lives, derived from the launcher's own folder.
struct Paths {
    fs::path base;      // launcher folder
    fs::path imbk;      // base/imbk.exe
    fs::path game;      // base/game/ImabikisoPC.exe
    fs::path langDir;   // base/lang (story.tsv, menu.tsv and optionally movies.tsv per language)
    fs::path ini;       // base/launcher.ini
    fs::path profiles;  // base/profiles/<language>: working dir, saves in gamedata/
    fs::path logs;      // base/logs

    static Paths fromExe();
    fs::path disc(const Config& c) const { return c.dataDir / "disc"; }
    fs::path elf(const Config& c) const { return c.dataDir / "EBOOT.ELF"; }
    fs::path manifest(const Config& c) const { return c.dataDir / "install.ini"; }
    fs::path fileList(const Config& c) const { return c.dataDir / "disc.files"; }
    fs::path langRoot(const Config& c, const std::string& l) const { return c.dataDir / "lang" / l; }
    fs::path langDisc(const Config& c, const std::string& l) const { return langRoot(c, l) / "disc"; }
    fs::path defaultData() const;
    fs::path temp(const Config& c) const { return c.dataDir / ".imbk-tmp"; }
    fs::path langElf(const Config& c, const std::string& l) const { return langRoot(c, l) / "EBOOT.ELF"; }
    fs::path saves(const Config& c) const { return profiles / c.language / "gamedata"; }
};

// The parts of an installation, in order. What can need the player comes before
// the long copy.
// `Update` stands alone: a new version of the launcher and what comes with it.
enum class Step { None, Check, Fetch, Program, Extract, Language, Done, Update };

// Why something stopped. The UI has a sentence for each; `State::error` keeps
// the technical text for the log.
enum class Err {
    None, Cancelled, Internal,
    OldWindows, OldProcessor, NoGraphics, NotUnzipped,  // this PC, and how the launcher was started
    NoIso, NotADisc, Encrypted, WrongDisc, AlteredDisc, // the disc image
    NoTool, Settings, NotWritable, OtherFolder, NoSpace, NotNtfs, Busy, Locked, // the launcher's folder and the data folder
    Extract,                                        // copying the disc
    NoRuntime, NoVulkan, Download, DownloadAltered, Unpack, DecryptTimeout, DecryptFailed, WrongElf, // the program
    LangFiles, Patch,                               // the translation
    UpdateDownload, UpdateFiles,                    // a new version
    NotInstalled, NoGameExe, GameStart, GameCrash,  // playing
};

// Progress shared with the UI. Guarded by `mu` except the atomics.
struct State {
    std::mutex mu;
    std::string step;              // current step, for the console
    float progress = 0.f;          // 0..1 within the step, <0 = indeterminate
    std::deque<std::string> log;   // recent lines (bounded)
    std::size_t dropped = 0;            // lines removed from the front so far
    std::string error;             // last failure, empty on success
    Err err = Err::None;
    std::string errDetail;         // path or value the message talks about
    Step stage = Step::None;
    std::uint64_t bytesDone = 0, bytesTotal = 0; // Fetch, Extract and Update only
    double extractStart = 0;       // seconds, for the remaining time
    std::uint64_t bytesAtStart = 0;
    fs::path logFile;              // install.log, also receives every line
    std::atomic<bool> busy{false};
    std::atomic<bool> cancel{false};
    std::atomic<bool> gameRunning{false};
    std::atomic<bool> updated{false};  // a new version is in place: this one has to give way
    std::atomic<unsigned> finished{0}; // workers that ended, so that even the shortest one is noticed

    void setStep(Step st, const std::string& s, float p = -1.f);
    void setProgress(float p);
    void setBytes(std::uint64_t done, std::uint64_t total);
    void addLog(const std::string& line);
};

// What is already prepared on disk. Computed from the install manifest and the
// files themselves, never from a bare marker.
struct Status {
    bool discReady = false;   // every extracted file is there with its size
    bool elfReady = false;    // EBOOT.ELF is the supported decrypted executable
    bool langReady = false;   // the selected language matches the shipped translation
    bool gameExe = false;     // game/ImabikisoPC.exe is present
    bool legacy = false;      // extracted by an older launcher: can be adopted without copying again
    bool wholeStory = false;  // the shipped translation is more than a sample of the first scenes
    bool checkPending = false; // a check of every file was started and did not reach the end
    bool copied() const { return discReady || legacy; }           // the disc image is not needed any more
    bool playable() const { return copied() && elfReady; }
    bool installed() const { return discReady && elfReady; }
    bool ready() const { return installed() && langReady && gameExe; }
};
Status queryStatus(const Paths& p, const Config& c);

// Whether a folder may become (or is) the data folder. Only one that is empty or
// certainly ours is ever written to: parts of it are deleted and rebuilt.
enum class Folder { Empty, Ours, Other };
Folder inspectFolder(const fs::path& dir);

// None when this PC can run the game. Asks the graphics driver, so it takes a
// moment: for worker threads.
Err checkSystem();
// Started from inside its zip: Windows runs a lone copy in a temporary folder,
// WinRAR a whole one that it deletes afterwards. RPCS3 refuses to run there too.
bool notUnzipped(const Paths& p);

// Quick look at a disc image (no full verification).
struct DiscInfo {
    Err err = Err::NoIso;
    std::string titleId, version;
    std::uint64_t bytes = 0;  // total size of its files
    std::size_t files = 0;
};
DiscInfo probeDisc(const fs::path& iso);
// PIC1.PNG and similar, from the installed disc or straight from the image.
std::vector<std::uint8_t> readDiscFile(const fs::path& isoOrDir, const char* name);

// EBOOT.ELF is the supported decrypted program.
bool isSupportedElf(const fs::path& file);

// Disk space for the data folder (works before it exists).
struct Space {
    std::uint64_t needed = 0, free = 0;
    bool ntfs = true;
};
Space querySpace(const Paths& p, const Config& c, const DiscInfo& disc);

// Worker entry points; each starts a thread and returns at once.
// Install does only what is missing or out of date. `recheck` also compares
// every extracted file with its checksum and replaces damaged ones.
// Both return false, and do nothing, while another worker is running.
bool startInstall(const Paths& p, const Config& c, State& s, bool recheck = false);
// Prepares the language first when the shipped translation has changed.
bool startPlay(const Paths& p, const Config& c, State& s);
// Replaces the launcher and everything that came with it. The game data, the
// saves and the settings are not touched; the translation is prepared again
// when the game is started next.
bool startUpdate(const Paths& p, const Config& c, State& s, const Release& r);

// Helpers for the UI.
std::string toUtf8(const std::wstring& w);
std::wstring toWide(const std::string& s);
void openFolder(const fs::path& dir);

// Supported input: SHA-256 of the decrypted EBOOT.ELF of BLJM60042 v01.00.
constexpr const char* kElfSha256 = "735d34f943b13788a7a776226181e1ae456b0bcaf3e6e495f6f542bb3fd143db";
constexpr const char* kTitleId = "BLJM60042";

} // namespace launcher
