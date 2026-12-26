// Imabikiso PC launcher: first-run setup from the user's own disc image,
// language choice, a few settings, and Play. Dear ImGui on Direct3D 11.
//
//   ImabikisoLauncher.exe [<.iso>]     the window
//   ImabikisoLauncher.exe --install    install without a window, from launcher.ini
//   ImabikisoLauncher.exe --play       play without a window
//   ImabikisoLauncher.exe --update     install a newer version, if there is one
//   ImabikisoLauncher.exe --capture <folder> [<PS3_GAME parent or .iso>]
//                                      draws every screen to PNG files
#define _CRT_SECURE_NO_WARNINGS
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shobjidl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <thread>

#include "imgui.h"
#include "backends/imgui_impl_dx11.h"
#include "backends/imgui_impl_win32.h"
#include "gfx.hpp"
#include "installer.hpp"
#include "resource.h"
#include "text.hpp"
#include "ui.hpp"
#include "update.hpp"
#include "download.hpp"

using namespace launcher;

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {

// --------------------------------------------------------- without window --

// --install / --play: the same steps without a window, using launcher.ini,
// with progress written to the console (for scripted setups and testing).
// The data folder: the one chosen before, wherever this folder was moved since,
// or a good place for a first installation.
void placeData(const Paths& paths, Config& cfg) {
    const fs::path here = paths.base / "data";
    if (cfg.dataDir.empty() || (inspectFolder(cfg.dataDir) == Folder::Empty && inspectFolder(here) == Folder::Ours)) cfg.dataDir = paths.defaultData();
}

// One launcher per folder: the window's and --update both replace its files.
HANDLE claimFolder(const fs::path& base, size_t& folder) {
    folder = std::hash<std::wstring>()(base.wstring());
    return CreateMutexW(nullptr, FALSE, (L"ImabikisoLauncher:" + std::to_wstring(folder)).c_str());
}

// The latest version GitHub has, if newer than this one. False: no usable answer.
bool askGitHub(std::optional<Release>& found) {
    const std::atomic<bool> never{false};
    const auto got = download(kReleasesHost, kReleasesPath, 4 << 20, never, [](std::uint64_t) {}, false);
    if (!got.error.empty()) return false;
    try {
        found = newest(std::string(got.data.begin(), got.data.end()), LAUNCHER_RELEASE);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

int headless(const std::wstring& mode) {
    const bool play = mode == L"--play";
    // Keep a redirected stdout (file or pipe); otherwise write to the console
    // the launcher was started from.
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    const DWORD type = out && out != INVALID_HANDLE_VALUE ? GetFileType(out) : FILE_TYPE_UNKNOWN;
    if (type != FILE_TYPE_DISK && type != FILE_TYPE_PIPE && AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* f = nullptr;
        freopen_s(&f, "CONOUT$", "w", stdout);
    }
    const Paths paths = Paths::fromExe();
    Config cfg = Config::load(paths.ini);
    placeData(paths, cfg);
    State& state = *new State;  // shared with detached workers: lives until exit
    if (mode == L"--update") {
        size_t folder;
        claimFolder(paths.base, folder);
        if (GetLastError() == ERROR_ALREADY_EXISTS) { std::puts("Close the launcher first."); return 1; }
        cleanUpdate(paths.base);
        std::optional<Release> r;
        if (!askGitHub(r)) { std::puts("GitHub did not answer."); return 1; }
        if (!r) { std::puts("Already the latest version: " LAUNCHER_RELEASE); return 0; }
        startUpdate(paths, cfg, state, *r);
    } else if (play) startPlay(paths, cfg, state);
    else startInstall(paths, cfg, state);
    size_t shown = 0;
    float lastP = -2.f;
    for (;;) {
        Sleep(200);
        const bool running = play ? state.gameRunning.load() : state.busy.load();
        {
            std::lock_guard<std::mutex> lk(state.mu);
            // `shown` counts every line ever logged; the deque drops old ones.
            if (shown < state.dropped) shown = state.dropped;
            for (; shown < state.dropped + state.log.size(); ++shown)
                std::printf("%s\n", state.log[shown - state.dropped].c_str());
            if (state.progress < lastP) lastP = -2.f;  // next step
            if (state.progress >= 0 && state.progress - lastP >= 0.05f) {
                std::printf("   %3.0f%%\n", state.progress * 100);
                lastP = state.progress;
            }
        }
        std::fflush(stdout);
        if (!running) break;
    }
    std::lock_guard<std::mutex> lk(state.mu);
    return state.error.empty() ? 0 : 1;
}

// --------------------------------------------------------- dialogs ---------

struct Filter { std::wstring name, spec; };

fs::path pick(HWND owner, const std::string& title, const std::vector<Filter>& filters, const fs::path& start) {
    fs::path result;
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return result;
    std::vector<COMDLG_FILTERSPEC> spec;
    for (const auto& f : filters) spec.push_back({f.name.c_str(), f.spec.c_str()});
    if (filters.empty()) {
        DWORD opts = 0;
        dlg->GetOptions(&opts);
        dlg->SetOptions(opts | FOS_PICKFOLDERS);
    } else dlg->SetFileTypes((UINT)spec.size(), spec.data());
    dlg->SetTitle(toWide(title).c_str());
    std::error_code ec;
    fs::path dir = start;
    while (!dir.empty() && !fs::is_directory(dir, ec) && dir != dir.parent_path()) dir = dir.parent_path();
    IShellItem* item = nullptr;
    if (!dir.empty() && SUCCEEDED(SHCreateItemFromParsingName(dir.c_str(), nullptr, IID_PPV_ARGS(&item)))) {
        dlg->SetFolder(item);
        item->Release();
        item = nullptr;
    }
    if (SUCCEEDED(dlg->Show(owner)) && SUCCEEDED(dlg->GetResult(&item))) {
        PWSTR p = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { result = p; CoTaskMemFree(p); }
        item->Release();
    }
    dlg->Release();
    return result;
}

float g_dpi = 1;

int frameThickness() { return GetSystemMetricsForDpi(SM_CXPADDEDBORDER, (UINT)(g_dpi * 96)) + GetSystemMetricsForDpi(SM_CYSIZEFRAME, (UINT)(g_dpi * 96)); }

// --------------------------------------------------------- application -----

bool systemFrench() { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH; }

// The disc image is read in the background: what it is, and its artwork.
struct Probe {
    std::mutex mu;
    unsigned wanted = 0, done = 0;
    DiscInfo disc;
    fs::path found;           // when none was chosen
    Err system = Err::None;
    bool systemKnown = false;
    gfx::Image art, logo;
};

// What GitHub answered about newer versions.
struct Updates {
    std::mutex mu;
    ui::Update state = ui::Update::Unknown;
    Release release;
};

class App {
public:
    App() : paths_(Paths::fromExe()), state_(*new State), probe_(std::make_shared<Probe>()), updates_(std::make_shared<Updates>()) {
        v.cfg = Config::load(paths_.ini);
        placeData(paths_, v.cfg);
        BOOL animations = TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0);
        v.still = !animations;
        refresh();
        v.page = v.status.playable() ? ui::Page::Home : ui::Page::Setup;
        if (notUnzipped(paths_)) {
            v.page = ui::Page::Problem;
            state_.err = Err::NotUnzipped;
        } else if (v.cfg.checkUpdates) lookForUpdate();
        readDisc();
    }

    ui::View v;

    bool working() const { return state_.busy; }
    bool updated() const { return state_.updated; }
    // Closed during an update: not in the middle of replacing the files.
    void finishUpdate() {
        const auto replacing = [&] { std::lock_guard<std::mutex> lk(state_.mu); return state_.busy && state_.stage == Step::Update; };
        state_.cancel = true;
        for (int i = 0; i < 100 && replacing(); ++i) Sleep(100);
    }
    bool playing() const { return state_.gameRunning; }

    void refresh() {
        v.french = v.cfg.uiLanguage == "fr" || (v.cfg.uiLanguage == "auto" && systemFrench());
        v.status = queryStatus(paths_, v.cfg);
        v.space = querySpace(paths_, v.cfg, v.disc);
        std::error_code ec;
        v.rpcs3 = !v.cfg.rpcs3.empty() && fs::is_regular_file(v.cfg.rpcs3, ec);
        v.resumable = !v.status.installed() && fs::exists(paths_.fileList(v.cfg), ec);
        checked_ = GetTickCount64();
    }

    // Reads state shared with the worker; reacts when it ends. Every frame.
    void update() {
        const unsigned finished = state_.finished;  // before the rest, see runWorker
        const bool busy = state_.busy, playing = state_.gameRunning;
        {
            std::lock_guard<std::mutex> lk(state_.mu);
            v.stage = state_.stage;
            v.progress = state_.progress;
            v.bytesDone = state_.bytesDone;
            v.bytesTotal = state_.bytesTotal;
            v.err = state_.err;
            v.errDetail = state_.errDetail;
            v.secondsLeft = state_.stage == Step::Extract && state_.extractStart > 0
                                ? remaining(state_.extractStart, state_.bytesDone, state_.bytesTotal) : -1;
        }
        {
            std::lock_guard<std::mutex> lk(updates_->mu);
            v.update = updates_->state;
            v.updateTag = updates_->release.tag;
        }
        v.busy = busy;
        v.cancelling = busy && state_.cancel;
        const auto now = GetTickCount64();
        const bool ended = v.gameRunning && !playing;
        if (ended || now - gameChecked_ >= 1000) {
            v.cfg.reloadGame(paths_.ini, ended);
            gameChecked_ = now;
        }
        v.gameRunning = playing;
        if (finished != seen_) {
            seen_ = finished;
            refresh();
            const bool background = v.page == ui::Page::Home || v.page == ui::Page::Settings;
            if (v.err == Err::None || v.err == Err::NoGameExe) {
                if (v.page == ui::Page::Install && v.status.installed()) v.justInstalled = true;
                if (!background) v.page = v.status.installed() ? ui::Page::Home : ui::Page::Setup;
            } else if (!(v.err == Err::Cancelled && background)) v.page = ui::Page::Problem;
            if (!v.hasArt) readDisc();
        } else if (GetTickCount64() - checked_ > 2500 && !busy && !playing) refresh();

        std::lock_guard<std::mutex> lk(probe_->mu);
        v.discReading = probe_->done != probe_->wanted;
        if (!v.discReading && taken_ != probe_->done) {
            taken_ = probe_->done;
            v.disc = probe_->disc;
            v.system = probe_->system;
            if (v.cfg.iso.empty() && !probe_->found.empty()) {  // an image next to the launcher
                v.cfg.iso = probe_->found;
                save();
            }
            art_ = std::move(probe_->art);
            logo_ = std::move(probe_->logo);
            uploadArt();
            v.space = querySpace(paths_, v.cfg, v.disc);
        }
    }

    // Also after the graphics device was lost.
    void uploadArt() {
        gfx::setArt(art_);
        gfx::setLogo(logo_);
        if (logo_) v.logoAspect = (float)logo_.w / (float)logo_.h;
        v.hasArt = (bool)art_;
        v.hasLogo = (bool)logo_;
    }

    void act(const ui::Actions& a, HWND hwnd) {
        if (a.go) v.page = *a.go;
        if (a.tab) v.tab = *a.tab;
        if (a.configChanged) save();
        if (a.languageChanged && v.status.installed() && !v.status.langReady) install(false, false);
        if (a.play && !state_.busy && startPlay(paths_, v.cfg, state_)) v.justInstalled = false;
        if (a.getRuntime) ShellExecuteW(hwnd, L"open", L"https://aka.ms/vs/17/release/vc_redist.x64.exe", nullptr, nullptr, SW_SHOWNORMAL);
        if (a.dropDecrypter) { v.cfg.rpcs3.clear(); v.cfg.eboot.clear(); save(); }
        if (a.install) install(true, false);
        if (a.recheck) install(true, true);
        if (a.pause) state_.cancel = true;
        if (a.checkUpdate) lookForUpdate();
        if (a.update) update_();
        if (a.openGame) openFolder(v.cfg.dataDir);
        if (a.openSaves) openFolder(paths_.saves(v.cfg));
        if (a.openLogs) openFolder(paths_.logs);
        if (a.minimize) ShowWindow(hwnd, SW_MINIMIZE);
        if (a.maximize) ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE);
        const auto t = [&](T id) { return std::string(text(id, v.french)); };
        const Filter all{toWide(t(T::FilterAll)), L"*.*"};
        if (a.pickDisc) use(pick(hwnd, t(T::PickDisc), {{toWide(t(T::FilterDisc)), L"*.iso"}, all}, v.cfg.iso), 1);
        if (a.pickDecrypt) use(pick(hwnd, t(T::PickDecrypt), {{L"rpcs3.exe, EBOOT.ELF", L"rpcs3.exe;*.elf"}, all}, v.cfg.rpcs3), 2);
        if (a.pickFolder)
            if (auto f = pick(hwnd, t(T::PickFolder), {}, v.cfg.dataDir); !f.empty()) {
                // Never into a folder that has other things in it: a new one inside it then.
                if (inspectFolder(f) == Folder::Other) {
                    const fs::path in = f;
                    f = in / "Imabikiso";
                    for (int i = 2; i < 100 && inspectFolder(f) == Folder::Other; ++i) f = in / ("Imabikiso " + std::to_string(i));
                }
                v.cfg.dataDir = f;
                save();
                readDisc();
            }
    }

    // A file chosen or dropped; what 0 = tell by its name. Anything unknown is
    // taken for the disc image, so that the screen says what is wrong with it.
    void use(const fs::path& f, int what) {
        if (f.empty() || state_.busy || state_.gameRunning) return;
        auto x = f.extension().wstring();
        std::transform(x.begin(), x.end(), x.begin(), ::towlower);
        if (what == 0) what = x == L".iso" ? 1 : x == L".elf" || _wcsicmp(f.filename().c_str(), L"rpcs3.exe") == 0 ? 2 : v.status.copied() ? 0 : 1;
        if (what == 1) { v.cfg.iso = f; save(); readDisc(); }
        else if (what == 2) {
            if (x == L".exe") { v.cfg.rpcs3 = f; v.cfg.eboot.clear(); }
            else v.cfg.eboot = f;
            save();
        } else return;
        if ((v.page == ui::Page::Home || v.page == ui::Page::Problem) && !v.status.installed()) v.page = ui::Page::Setup;
    }

    bool mayClose() {
        if (!state_.busy || v.page == ui::Page::Quit || v.page != ui::Page::Install) return true;
        v.page = ui::Page::Quit;
        return false;
    }

    void rememberWindow(HWND hwnd, float dpi) {
        WINDOWPLACEMENT wp{};
        wp.length = sizeof wp;
        if (!GetWindowPlacement(hwnd, &wp)) return;
        const RECT& r = wp.rcNormalPosition;
        v.cfg.windowW = (int)((float)(r.right - r.left - 2 * frameThickness()) / dpi + 0.5f);
        v.cfg.windowH = (int)((float)(r.bottom - r.top - frameThickness()) / dpi + 0.5f);
        v.cfg.windowMax = IsZoomed(hwnd) != 0 || (IsIconic(hwnd) && (wp.flags & WPF_RESTORETOMAXIMIZED));
        v.cfg.save(paths_.ini);
    }

private:
    void save() {
        const bool ok = v.cfg.save(paths_.ini);
        refresh();
        checkElf();
        if (!ok) {
            std::lock_guard<std::mutex> lk(state_.mu);
            state_.err = Err::Settings;
            state_.errDetail = toUtf8(paths_.base.wstring());
            state_.error = "Cannot save settings";
            v.page = ui::Page::Problem;
        }
    }

    // Seconds left at the speed of the last half minute: drives slow down once
    // their memory is full, and an average since the start would not show it.
    double remaining(double start, std::uint64_t done, std::uint64_t total) {
        const double t = (double)GetTickCount64() / 1000;
        if (start != speedStart_) { speedStart_ = start; speed_.clear(); left_ = -1; }
        if (speed_.empty() || t - speed_.back().first >= 1) {
            speed_.emplace_back(t, done);
            while (speed_.size() > 30) speed_.pop_front();
            const double span = t - speed_.front().first, got = (double)(done - speed_.front().second);
            left_ = span >= 4 && got > 0 ? (double)(total - done) * span / got : -1;
        }
        return left_;
    }

    void checkElf() { v.elf = v.cfg.eboot.empty() ? 0 : isSupportedElf(v.cfg.eboot) ? 1 : -1; }

    // Asks GitHub in the background; nothing is fetched or changed yet.
    void lookForUpdate() {
        {
            std::lock_guard<std::mutex> lk(updates_->mu);
            if (updates_->state == ui::Update::Checking) return;
            updates_->state = ui::Update::Checking;
        }
        std::thread([u = updates_] {
            std::optional<Release> found;
            const bool answered = askGitHub(found);
            std::lock_guard<std::mutex> lk(u->mu);
            u->state = !answered ? ui::Update::Unreachable : found ? ui::Update::Ready : ui::Update::Latest;
            u->release = found.value_or(Release{});
        }).detach();
    }

    void update_() {
        Release r;
        {
            std::lock_guard<std::mutex> lk(updates_->mu);
            if (updates_->state != ui::Update::Ready) return;
            r = updates_->release;
        }
        if (startUpdate(paths_, v.cfg, state_, r) && v.page == ui::Page::Problem) v.page = ui::Page::Home;
    }

    void install(bool showScreen, bool recheck) {
        if (!startInstall(paths_, v.cfg, state_, recheck)) return;
        v.recheck = recheck || (v.status.checkPending && !v.status.discReady);
        if (showScreen) v.page = ui::Page::Install;
    }

    // The right disc image next to the launcher, or next to its folder.
    static fs::path findDisc(const fs::path& base) {
        std::error_code ec;
        for (const auto& dir : {base, base.parent_path()})
            for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
                if (_wcsicmp(it->path().extension().c_str(), L".iso") == 0 && probeDisc(it->path()).err == Err::None) return it->path();
        return {};
    }

    void readDisc() {
        checkElf();
        unsigned ticket;
        {
            std::lock_guard<std::mutex> lk(probe_->mu);
            ticket = ++probe_->wanted;
        }
        std::thread([p = probe_, ticket, iso = v.cfg.iso, dir = paths_.disc(v.cfg), base = paths_.base]() mutable {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            DiscInfo d;
            fs::path found;
            gfx::Image art, logo;
            try {
                if (iso.empty()) iso = found = findDisc(base);
                d = probeDisc(iso);
                const auto image = [&](const char* name) {
                    auto i = gfx::decode(readDiscFile(dir, name));
                    if (!i && d.err == Err::None) i = gfx::decode(readDiscFile(iso, name));
                    return i;
                };
                art = image("PIC1.PNG");
                logo = gfx::trim(image("PIC0.PNG"));
            } catch (const std::exception&) {  // out of memory: the launcher works without pictures
                art = logo = {};
            }
            const auto known = [&] { std::lock_guard<std::mutex> lk(p->mu); return p->systemKnown; };
            const Err system = known() ? Err::None : checkSystem();
            {
                std::lock_guard<std::mutex> lk(p->mu);
                if (!p->systemKnown) { p->system = system; p->systemKnown = true; }
                if (p->wanted == ticket) {
                    p->found = found;
                    p->disc = d;
                    p->art = std::move(art);
                    p->logo = std::move(logo);
                    p->done = ticket;
                }
            }
            if (SUCCEEDED(com)) CoUninitialize();
        }).detach();
    }

    Paths paths_;
    State& state_;  // shared with detached workers: lives until exit
    std::shared_ptr<Probe> probe_;
    std::shared_ptr<Updates> updates_;
    unsigned taken_ = 0;
    gfx::Image art_, logo_;
    unsigned seen_ = 0;  // State::finished
    std::deque<std::pair<double, std::uint64_t>> speed_;
    double speedStart_ = 0, left_ = -1;
    ULONGLONG checked_ = 0, gameChecked_ = 0;
};

// --------------------------------------------------------- window ----------

App* g_app = nullptr;
HWND g_hwnd = nullptr;
bool g_sizing = false, g_inFrame = false, g_acting = false, g_quit = false;
bool g_renderer = false;  // Dear ImGui's Direct3D part is running

void startGraphics() {
    g_renderer = ImGui_ImplDX11_Init(gfx::device(), gfx::context());
    g_app->uploadArt();
}

void noGraphics() {
    MessageBoxW(nullptr, g_app->v.french ? L"Ce PC ne permet pas d'utiliser Direct3D 11. Mettez à jour le pilote de la carte graphique."
                                         : L"Direct3D 11 is not available on this PC. Update the graphics driver.",
                L"Imabikis\u014d", MB_ICONERROR);
}

void frame() {
    if (g_inFrame || !g_renderer) return;
    g_inFrame = true;
    RECT r{};
    GetClientRect(g_hwnd, &r);
    if (r.right > 0 && r.bottom > 0) {
        gfx::resize(r.right, r.bottom);
        static auto last = std::chrono::steady_clock::now();
        static double time = 0;
        const auto now = std::chrono::steady_clock::now();
        ui::Frame f;
        f.dt = std::min(0.1f, std::chrono::duration<float>(now - last).count());
        last = now;
        time += f.dt;
        f.time = time;
        f.w = (float)r.right;
        f.h = (float)r.bottom;
        f.unit = ui::unitFor(f.w, f.h, g_dpi);
        g_app->update();
        g_app->v.maximized = IsZoomed(g_hwnd) != 0;
        if (ui::updateFonts(f.unit, g_app->v, g_sizing)) ImGui_ImplDX11_InvalidateDeviceObjects();
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        ui::Actions a;
        const auto scene = ui::draw(g_app->v, a, f);
        ImGui::Render();
        gfx::beginFrame(scene);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        if (!gfx::present(true)) {
            ImGui_ImplDX11_Shutdown();
            g_renderer = false;
            gfx::shutdown();
            if (gfx::init(g_hwnd)) startGraphics();
            if (!g_renderer) {
                gfx::shutdown();
                noGraphics();
                g_quit = true;
                return;
            }
        }
        g_inFrame = false;  // dialogs pump messages, and the window keeps drawing behind them
        if (g_acting) return;  // drawn from within a dialog: a controller must not press anything
        g_acting = true;
        g_app->act(a, g_hwnd);
        g_acting = false;
        if (a.quit || (a.close && g_app->mayClose())) g_quit = true;
    }
    g_inFrame = false;
}

LRESULT WINAPI wndProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(h, msg, w, l)) return 1;
    switch (msg) {
    case WM_NCCALCSIZE:
        // The picture reaches the top edge: no title bar. Sides and bottom keep
        // their (invisible) resize borders.
        if (w) {
            auto& r = ((NCCALCSIZE_PARAMS*)l)->rgrc[0];
            const LONG top = r.top;
            const LRESULT res = DefWindowProcW(h, msg, w, l);
            if (res) return res;
            r.top = IsZoomed(h) ? top + frameThickness() : top;
            return 0;
        }
        break;
    case WM_NCHITTEST: {
        const LRESULT hit = DefWindowProcW(h, msg, w, l);
        if (hit != HTCLIENT) return hit;
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ScreenToClient(h, &p);
        if (ui::overMaximize(p.x, p.y)) return HTMAXBUTTON;  // shows the Windows 11 snap layouts
        if (!IsZoomed(h) && p.y < frameThickness() / 2 + 1) return HTTOP;
        return ui::overCaption(p.x, p.y) ? HTCAPTION : HTCLIENT;
    }
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (w == HTMAXBUTTON) return 0;
        break;
    case WM_NCLBUTTONUP:
        if (w == HTMAXBUTTON) { ShowWindow(h, IsZoomed(h) ? SW_RESTORE : SW_MAXIMIZE); return 0; }
        break;
    case WM_GETMINMAXINFO: {
        MONITORINFO mi{};
        mi.cbSize = sizeof mi;
        GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
        // A small screen at a high scaling may have less room than that.
        ((MINMAXINFO*)l)->ptMinTrackSize = {std::min((LONG)(940 * g_dpi), mi.rcWork.right - mi.rcWork.left),
                                            std::min((LONG)(540 * g_dpi), mi.rcWork.bottom - mi.rcWork.top)};
        return 0;
    }
    case WM_ENTERSIZEMOVE:
        g_sizing = true;
        SetTimer(h, 1, 15, nullptr);
        return 0;
    case WM_EXITSIZEMOVE:
        g_sizing = false;
        KillTimer(h, 1);
        return 0;
    case WM_TIMER:  // while the window is moved or resized
    case WM_SIZE:
        if (g_app && !IsIconic(h) && IsWindowVisible(h)) frame();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DPICHANGED: {
        g_dpi = (float)LOWORD(w) / 96;
        const RECT& r = *(const RECT*)l;
        SetWindowPos(h, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_DROPFILES: {
        wchar_t f[MAX_PATH * 4];
        const auto drop = (HDROP)w;
        const UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < n && g_app; ++i)
            if (DragQueryFileW(drop, i, f, (UINT)std::size(f))) g_app->use(f, 0);
        DragFinish(drop);
        return 0;
    }
    case WM_SYSCOMMAND:
        if ((w & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_CLOSE:
        if (!g_app || g_app->mayClose()) g_quit = true;
        return 0;
    case WM_QUERYENDSESSION:
        return TRUE;  // an interrupted installation resumes
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}

HWND createWindow(HINSTANCE inst, int w, int h, bool visible) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_LAUNCHER));
    wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_LAUNCHER), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), 0);
    wc.lpszClassName = L"ImabikisoLauncher";
    RegisterClassExW(&wc);
    POINT cursor{};
    GetCursorPos(&cursor);
    const HMONITOR mon = MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
    g_dpi = ImGui_ImplWin32_GetDpiScaleForMonitor(mon);
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(mon, &mi);
    const RECT& a = mi.rcWork;
    // w x h is what is drawn; the resize borders come on top (none above, see WM_NCCALCSIZE).
    const int border = frameThickness();
    const int W = std::min((int)((float)w * g_dpi) + 2 * border, (int)(a.right - a.left));
    const int H = std::min((int)((float)h * g_dpi) + border, (int)(a.bottom - a.top));
    const HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Imabikis\u014d Enhanced Edition", WS_OVERLAPPEDWINDOW, a.left + (a.right - a.left - W) / 2,
                                      a.top + (a.bottom - a.top - H) / 2, W, H, nullptr, nullptr, inst, nullptr);
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
    const MARGINS m{0, 0, 1, 0};  // keeps the window's shadow
    DwmExtendFrameIntoClientArea(hwnd, &m);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    if (visible) DragAcceptFiles(hwnd, TRUE);
    return hwnd;
}

bool startInterface(HWND hwnd) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    ImGui::GetStyle().DisabledAlpha = 1;
    return ImGui_ImplWin32_Init(hwnd);
}

constexpr wchar_t kFolderProp[] = L"ImabikisoFolder";

int run(HINSTANCE inst, const fs::path& dropped, bool afterUpdate) {
    // One window per launcher folder: a second start brings the first one forward.
    const fs::path base = Paths::fromExe().base;
    size_t folder;
    const HANDLE single = claimFolder(base, folder);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        for (HWND other = nullptr; (other = FindWindowExW(nullptr, other, L"ImabikisoLauncher", nullptr)) != nullptr;) {
            if (GetPropW(other, kFolderProp) != (HANDLE)folder) continue;
            if (!IsWindowVisible(other)) ShowWindow(other, SW_SHOW);  // closed while the game runs
            if (IsIconic(other)) ShowWindow(other, SW_RESTORE);
            SetForegroundWindow(other);
            return 0;
        }
    }
    // The replaced launcher, just closing, may still hold its own file for a moment.
    if (!cleanUpdate(base))
        std::thread([base] { for (int i = 0; i < 20 && !cleanUpdate(base); ++i) Sleep(500); }).detach();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    App& app = *new App;  // never destroyed: the process ends with _Exit
    app.v.justUpdated = afterUpdate;
    g_app = &app;
    if (!dropped.empty()) app.use(dropped, 0);
    const auto& c = app.v.cfg;
    g_hwnd = createWindow(inst, c.windowW ? c.windowW : 1280, c.windowH ? c.windowH : 720, true);
    SetPropW(g_hwnd, kFolderProp, (HANDLE)folder);
    if (gfx::init(g_hwnd) && startInterface(g_hwnd)) startGraphics();
    if (!g_renderer) {
        noGraphics();
        std::_Exit(1);
    }
    frame();  // no white flash
    ShowWindow(g_hwnd, c.windowMax ? SW_SHOWMAXIMIZED : SW_SHOWDEFAULT);

    const auto pump = [] {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) g_quit = true;
        }
    };
    for (;;) {
        if (g_quit) {
            if (!app.playing()) break;
            // Closed while the game runs: stay unseen until it ends, to look after
            // its process. Starting the
            // launcher again shows this window.
            ShowWindow(g_hwnd, SW_HIDE);
            while (app.playing() && !IsWindowVisible(g_hwnd)) {
                MsgWaitForMultipleObjects(0, nullptr, FALSE, 250, QS_ALLINPUT);
                pump();
                app.update();
            }
            if (!IsWindowVisible(g_hwnd) || !g_renderer) break;
            g_quit = false;
        }
        // Sixty frames a second in front, fewer behind other windows, and
        // next to nothing while the game needs the machine.
        const bool front = GetForegroundWindow() == g_hwnd;
        if (IsIconic(g_hwnd)) MsgWaitForMultipleObjects(0, nullptr, FALSE, app.working() || app.playing() ? 250 : 1000, QS_ALLINPUT);
        else if (app.playing() && !ui::animating()) MsgWaitForMultipleObjects(0, nullptr, FALSE, 500, QS_ALLINPUT);
        else if (!front) MsgWaitForMultipleObjects(0, nullptr, FALSE, 40, QS_ALLINPUT);
        pump();
        if (g_quit) continue;
        if (IsIconic(g_hwnd)) app.update();
        else frame();
        if (app.updated()) g_quit = true;
    }
    const bool restart = app.updated();
    app.finishUpdate();
    app.rememberWindow(g_hwnd, g_dpi);
    // Closing the process ends the installer's child processes (job object);
    // the installation resumes next time.
    g_app = nullptr;
    ShowWindow(g_hwnd, SW_HIDE);
    if (g_renderer) ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    gfx::shutdown();
    if (restart) {  // the new launcher takes over
        if (single) CloseHandle(single);
        const fs::path exe = base / "ImabikisoLauncher.exe";
        std::wstring cmd = L"\"" + exe.wstring() + L"\" --updated";
        STARTUPINFOW si{};
        si.cb = sizeof si;
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, base.c_str(), &si, &pi)) {
            AllowSetForegroundWindow(pi.dwProcessId);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
    }
    std::_Exit(0);  // workers may still be running: no static destructors under them
}

// --------------------------------------------------------- capture ---------

// Draws every screen from made-up data into PNG files, for design work and
// documentation. Does not read or change the installation.
int capture(HINSTANCE inst, const fs::path& dir, const fs::path& disc) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const HWND hwnd = createWindow(inst, 640, 360, false);
    if (!gfx::init(hwnd) || !startInterface(hwnd)) return 1;
    ImGui_ImplDX11_Init(gfx::device(), gfx::context());
    fs::create_directories(dir);
    ui::View base;
    base.french = true;
    base.cfg.uiLanguage = "fr";
    base.cfg.language = "fr";
    base.cfg.iso = L"D:\\Jeux\\PS3\\忌火起草 (Japan).iso";
    base.cfg.dataDir = L"D:\\Jeux\\Imabikisou PC\\data";
    base.disc.err = Err::None;
    base.disc.version = "01.00";
    base.space = {9870000000ull, 214000000000ull, true};
    const auto art = gfx::decode(readDiscFile(disc, "PIC1.PNG")), logo = gfx::trim(gfx::decode(readDiscFile(disc, "PIC0.PNG")));
    const auto installed = [](ui::View& v) { v.status = {true, true, true, true, false, true}; v.page = ui::Page::Home; };
    const auto extracting = [](ui::View& v, float p) {
        v.page = ui::Page::Install;
        v.busy = true;
        v.stage = Step::Extract;
        v.progress = p;
        v.bytesTotal = 9604712120ull;
        v.bytesDone = (std::uint64_t)((double)v.bytesTotal * p);
        v.secondsLeft = 150 * (1 - p);
    };
    struct Shot { const char* name; int w, h; float dpi; bool art; std::function<void(ui::View&)> set; };
    const Shot shots[] = {
        {"01-setup-empty", 1280, 720, 1, false, [](ui::View& v) { v.cfg.iso.clear(); v.disc.err = Err::NoIso; }},
        {"01-setup-empty-en", 1280, 720, 1, false, [](ui::View& v) { v.french = false; v.cfg.iso.clear(); v.disc.err = Err::NoIso; }},
        {"02-setup-ready-en", 1280, 720, 1, true, [](ui::View& v) { v.french = false; }},
        {"02-setup-own-rpcs3", 1280, 720, 1, true, [](ui::View& v) { v.rpcs3 = true; v.cfg.rpcs3 = L"C:\\Emulateurs\\RPCS3\\rpcs3.exe"; }},
        {"03-setup-wrong-disc", 1280, 720, 1, false, [](ui::View& v) { v.disc.err = Err::WrongDisc; v.disc.titleId = "BLES00000"; v.space.ntfs = false; }},
        {"03-setup-processor", 1280, 720, 1, true, [](ui::View& v) { v.system = Err::OldProcessor; }},
        {"03-setup-graphics-en", 1280, 720, 1, true, [](ui::View& v) { v.french = false; v.system = Err::NoGraphics; }},
        {"04-install-fetch", 1280, 720, 1, true, [&](ui::View& v) { extracting(v, 0.6f); v.stage = Step::Fetch; v.bytesTotal = 38944468; v.bytesDone = 23000000; }},
        {"18-problem-download", 1280, 720, 1, true, [](ui::View& v) { v.page = ui::Page::Problem; v.err = Err::Download; }},
        {"18-problem-download-en", 1280, 720, 1, true, [](ui::View& v) { v.french = false; v.page = ui::Page::Problem; v.err = Err::Download; }},
        {"18-problem-runtime", 1280, 720, 1, true, [](ui::View& v) { v.page = ui::Page::Problem; v.err = Err::NoRuntime; }},
        {"18-problem-zip", 1280, 720, 1, false, [](ui::View& v) { v.page = ui::Page::Problem; v.err = Err::NotUnzipped; }},
        {"09-home-installed", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.justInstalled = true; }},
        {"09-home-installed-en", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.french = false; v.justInstalled = true; }},
        {"02-setup-ready", 1280, 720, 1, true, [](ui::View&) {}},
        {"03-setup-errors", 1280, 720, 1, false, [](ui::View& v) { v.disc.err = Err::Encrypted; v.cfg.eboot = L"D:\\EBOOT.ELF"; v.elf = -1; v.space.free = 4100000000ull; }},
        {"04-install-check", 1280, 720, 1, true, [&](ui::View& v) { extracting(v, 0); v.stage = Step::Check; v.progress = -1; }},
        {"05-install-43", 1280, 720, 1, true, [&](ui::View& v) { extracting(v, 0.43f); }},
        {"06-install-88", 1280, 720, 1, true, [&](ui::View& v) { extracting(v, 0.88f); }},
        {"07-install-program", 1280, 720, 1, true, [&](ui::View& v) { extracting(v, 1); v.stage = Step::Program; v.progress = -1; }},
        {"08-quit", 1280, 720, 1, true, [&](ui::View& v) { extracting(v, 0.43f); v.page = ui::Page::Quit; }},
        {"09-home-fr", 1280, 720, 1, true, installed},
        {"10-home-en", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.french = false; v.cfg.language = "ja"; }},
        {"11-home-no-art", 1280, 720, 1, false, installed},
        {"12-home-running", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.gameRunning = true; }},
        {"13-home-no-game", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.status.gameExe = false; }},
        {"14-settings-display", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.page = ui::Page::Settings; }},
        {"15-settings-controls", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.page = ui::Page::Settings; v.tab = ui::Tab::Controls; }},
        {"14-settings-general", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.page = ui::Page::Settings; v.tab = ui::Tab::General; }},
        {"14-settings-display-en", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.page = ui::Page::Settings; v.tab = ui::Tab::Display; v.french = false; v.cfg.uiLanguage = "en"; }},
        {"14-settings-general-en", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.page = ui::Page::Settings; v.tab = ui::Tab::General; v.french = false; v.cfg.uiLanguage = "en"; }},
        {"15-settings-controls-en", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.page = ui::Page::Settings; v.tab = ui::Tab::Controls; v.french = false; v.cfg.uiLanguage = "en"; }},
        {"16-settings-folders-en", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.page = ui::Page::Settings; v.tab = ui::Tab::Folders; v.french = false; v.cfg.uiLanguage = "en"; }},
        {"17-settings-install-en", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.page = ui::Page::Settings; v.tab = ui::Tab::Install; v.french = false; v.cfg.uiLanguage = "en"; }},
        {"16-settings-folders", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.page = ui::Page::Settings; v.tab = ui::Tab::Folders; }},
        {"17-settings-install", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.page = ui::Page::Settings; v.tab = ui::Tab::Install; }},
        {"18-problem-space", 1280, 720, 1, true, [](ui::View& v) { v.page = ui::Page::Problem; v.err = Err::NoSpace; v.errDetail = "9400/3910"; }},
        {"19-problem-paused", 1280, 720, 1, true, [](ui::View& v) { v.page = ui::Page::Problem; v.err = Err::Cancelled; }},
        {"20-problem-crash", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.page = ui::Page::Problem; v.err = Err::GameCrash; v.errDetail = "0xC0000005"; }},
        {"21-home-4k-200", 3840, 2160, 2, true, installed},
        {"31-home-whole-story", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.status.wholeStory = true; }},
        {"32-home-update", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.status.wholeStory = true; v.update = ui::Update::Ready; v.updateTag = "beta-2"; }},
        {"32-home-update-en", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.french = false; v.update = ui::Update::Ready; v.updateTag = "beta-2"; }},
        {"32-home-update-small", 940, 540, 1, true, [&](ui::View& v) { installed(v); v.update = ui::Update::Ready; v.updateTag = "v1.0-beta.2"; }},
        {"33-home-updating", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.busy = true; v.stage = Step::Update; v.progress = 0.43f; }},
        {"34-home-updated", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.justUpdated = true; }},
        {"35-settings-latest", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.page = ui::Page::Settings; v.tab = ui::Tab::Install; v.update = ui::Update::Latest; }},
        {"35-settings-update-en", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.french = false; v.page = ui::Page::Settings; v.tab = ui::Tab::Install; v.update = ui::Update::Ready; v.updateTag = "beta-2"; }},
        {"36-problem-update", 1280, 720, 1, true, [&](ui::View& v) { installed(v); v.page = ui::Page::Problem; v.err = Err::UpdateFiles; v.errDetail = "D:\\Jeux\\Imabikisou\\imbk.exe"; }},
        {"22-home-ultrawide", 2560, 1080, 1, true, installed},
        {"23-home-small", 940, 540, 1, true, installed},
        {"24-home-4x3", 1200, 900, 1, true, installed},
        {"25-setup-small-en", 940, 540, 1, false, [](ui::View& v) { v.french = false; }},
        {"27-problem-folder", 1280, 720, 1, true, [](ui::View& v) { v.page = ui::Page::Problem; v.err = Err::OtherFolder; v.errDetail = "D:\\Photos"; }},
        {"28-setup-copied", 1280, 720, 1, true, [](ui::View& v) { v.cfg.iso.clear(); v.disc.err = Err::NoIso; v.status.discReady = true; }},
        {"29-home-small-screen", 1366, 720, 1.75f, true, installed},
        {"30-problem-altered", 1280, 720, 1, true, [](ui::View& v) { v.page = ui::Page::Problem; v.err = Err::AlteredDisc; }},
        {"26-settings-1440", 2560, 1440, 1.5f, true, [&](ui::View& v) { installed(v); v.page = ui::Page::Settings; v.french = false; }},
    };
    int failed = 0;
    for (const auto& s : shots) {
        ui::View v = base;
        s.set(v);
        gfx::setArt(s.art ? art : gfx::Image{});
        gfx::setLogo(s.art ? logo : gfx::Image{});
        v.hasArt = s.art && art;
        v.hasLogo = s.art && logo;
        if (v.hasLogo) v.logoAspect = (float)logo.w / (float)logo.h;
        ui::Frame f;
        f.w = (float)s.w;
        f.h = (float)s.h;
        f.unit = ui::unitFor(f.w, f.h, s.dpi);
        f.dt = 1.f / 30;
        if (ui::updateFonts(f.unit, v, false)) ImGui_ImplDX11_InvalidateDeviceObjects();
        gfx::Scene scene;
        for (int i = 0; i < 90; ++i) {  // three seconds: transitions end, sparks fly
            f.time = 60 + i * f.dt;
            ImGui_ImplDX11_NewFrame();
            ImGui_ImplWin32_NewFrame();
            ImGui::GetIO().DisplaySize = ImVec2(f.w, f.h);
            ImGui::GetIO().AddMousePosEvent(-1000, -1000);
            ImGui::NewFrame();
            ui::Actions ignored;
            if (i < 3) ui::settle();
            scene = ui::draw(v, ignored, f);
            ImGui::Render();
        }
        const bool ok = gfx::beginCapture(s.w, s.h) && (gfx::drawCapture(scene), ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData()), true) &&
                        gfx::endCapture(dir / (std::string(s.name) + ".png"));
        failed += !ok;
    }
    return failed;
}

} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const std::wstring mode = argc > 1 ? argv[1] : L"";
    if (mode == L"--install" || mode == L"--play" || mode == L"--update") return headless(mode);
    if (mode == L"--capture" && argc > 2) return capture(inst, argv[2], argc > 3 ? argv[3] : L"");
    return run(inst, mode.rfind(L"--", 0) == 0 ? L"" : mode, mode == L"--updated");  // or a file dropped on the program itself
}
