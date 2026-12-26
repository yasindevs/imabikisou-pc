// The launcher's screens. They only read `View` and fill `Actions`; main.cpp
// carries the actions out after the frame, so every screen can also be drawn
// from made-up data (`--capture`).
#pragma once

#include <optional>
#include <string>

#include "gfx.hpp"
#include "installer.hpp"

namespace ui {

using namespace launcher;

enum class Page { Setup, Install, Home, Settings, Problem, Quit };
enum class Tab { Display, General, Controls, Folders, Install, Count };
enum class Update { Unknown, Checking, Latest, Ready, Unreachable };

struct View {
    Page page = Page::Setup;
    Tab tab = Tab::Display;
    Config cfg;
    Status status;
    DiscInfo disc;            // of cfg.iso
    bool discReading = false;
    int elf = 0;              // cfg.eboot: 0 none, 1 recognised, -1 wrong
    bool rpcs3 = false;       // cfg.rpcs3 exists
    Space space;
    Err system = Err::None;   // why this PC cannot run the game
    bool justInstalled = false;
    bool resumable = false;   // an earlier installation was interrupted
    Update update = Update::Unknown;
    std::string updateTag;    // the version that is Ready
    bool justUpdated = false;

    bool busy = false, gameRunning = false, cancelling = false, recheck = false;
    Step stage = Step::None;
    float progress = -1;      // of the current step, <0 unknown
    std::uint64_t bytesDone = 0, bytesTotal = 0;
    double secondsLeft = -1;  // <0 unknown
    Err err = Err::None;
    std::string errDetail;

    bool french = false;
    bool hasArt = false, hasLogo = false;
    float logoAspect = 0.36f; // width / height
    bool maximized = false;
    bool still = false;       // Windows is set to show no animations
};

struct Actions {
    std::optional<Page> go;
    std::optional<Tab> tab;
    bool configChanged = false, languageChanged = false;
    bool play = false, install = false, recheck = false, pause = false, quit = false;
    bool checkUpdate = false, update = false;
    bool pickDisc = false, pickDecrypt = false, pickFolder = false, dropDecrypter = false, getRuntime = false;
    bool openGame = false, openSaves = false, openLogs = false;
    bool minimize = false, maximize = false, close = false;
};

// Screens are laid out in units: 1280 x 720 of them in a 16:9 window.
struct Frame {
    float w = 1280, h = 720;  // pixels
    float unit = 1;
    float dt = 0;
    double time = 0;
};
float unitFor(float w, float h, float dpi);

// (Re)creates the font atlas for this scale when it or the characters needed
// for paths have changed. Call between frames; true: the font texture must be
// uploaded again.
bool updateFonts(float unit, const View& v, bool resizing);

// Draws one frame into Dear ImGui and describes the background.
gfx::Scene draw(View& v, Actions& a, const Frame& f);

// Jumps to the end of all transitions.
void settle();
// Something still moves (transitions, not the idle flicker).
bool animating();

// Title-bar areas in client pixels, for window hit testing.
bool overMaximize(int x, int y);
bool overCaption(int x, int y);

} // namespace ui
