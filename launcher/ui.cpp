#define _CRT_SECURE_NO_WARNINGS
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_map>
#include <vector>

#include "imgui.h"
#include "imgui_internal.h"
#include "download.hpp"
#include "resource.h"
#include "text.hpp"
#include "update.hpp"
#include "ui.hpp"

namespace ui {
namespace {

// ------------------------------------------------------------- palette ----
// Taken from the disc's own artwork: cold grey paper, ochre scorch marks, the
// blue-green of the hand. Ember is only for what is alive: focus and progress.

constexpr ImU32 rgb(int r, int g, int b) { return IM_COL32(r, g, b, 255); }
constexpr ImU32 kText = rgb(208, 213, 215), kSoft = rgb(160, 167, 171), kFaint = rgb(124, 131, 135);
constexpr ImU32 kInk = rgb(16, 15, 14), kEmber = rgb(255, 122, 48), kTeal = rgb(98, 168, 180), kRule = IM_COL32(150, 160, 165, 38);

constexpr float kLeft = 72;  // margin of every screen

struct Fonts {
    ImFont *title, *head, *digits, *button, *strong, *body, *note, *small;
} F{};
float g_fontUnit = 0;
bool g_japanese = false;     // the atlas can write Japanese

// ------------------------------------------------------------- state ------

struct Anim {
    Page shown = Page::Setup;
    bool started = false;
    float leaving = 0;       // seconds since the screen began to leave
    float age = 0;           // seconds since the current screen appeared
    float column = 500, hole = 0, art = 0, logo = 0, dim = 0, heat = 0.25f;
    float holeX = 0, holeY = 0;
    bool moving = true, jump = false;
    std::unordered_map<ImGuiID, float> hot;   // 0..1 per control
} A;

struct Spark { float x, y, vx, vy, age, life, size; };
std::vector<Spark> g_sparks;
float g_sparkDebt = 0;

struct Rect4 { float x0 = 0, y0 = 0, x1 = 0, y1 = 0; bool has(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; } };
Rect4 g_maxRect, g_captionButtons;
float g_captionH = 0;

// Everything the drawing helpers need, valid during draw().
struct Ctx {
    View* v; Actions* a; Frame f;
    ImDrawList* dl;
    gfx::Scene scene;
    float W, H, oy;          // window in units, extra space above the text
    bool live;               // controls react (not while the screen changes)
    bool wantFocus;          // the next suitable control gets the keyboard focus
} C;

float smooth(float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3 - 2 * x); }

// Screens appear from top to bottom, like an image developing.
float appear(float y) {
    if (A.leaving > 0) return 1 - smooth(A.leaving / 0.13f);
    return smooth((A.age - 0.05f - std::clamp(y / 720, 0.f, 1.f) * 0.20f) / 0.28f);
}

ImU32 fade(ImU32 c, float a) {
    const auto alpha = (ImU32)((float)(c >> IM_COL32_A_SHIFT) * std::clamp(a, 0.f, 1.f) + 0.5f);
    return (c & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT);
}
ImU32 mix(ImU32 a, ImU32 b, float t) {
    return ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(a), ImGui::ColorConvertU32ToFloat4(b), t));
}

const char* tr(T id) { return text(id, C.v->french); }

std::string fill(const char* f, const std::string& a, const std::string& b = {}) {
    std::string out;
    int n = 0;
    for (; *f; ++f) {
        if (f[0] == '%' && f[1] == 's') { out += n++ == 0 ? a : b; ++f; }
        else out += *f;
    }
    return out;
}

std::string versionText(const std::string& tag) { return versionName(tag, C.v->french); }

std::string gigabytes(std::uint64_t bytes) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1f", (double)bytes / 1e9);
    if (C.v->french) for (char* p = b; *p; ++p) if (*p == '.') *p = ',';
    return b;
}

// ------------------------------------------------------------- text --------

float px(float units) { return units * C.f.unit; }
float widthOf(ImFont* f, const std::string& s) { return f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, s.c_str()).x / C.f.unit; }

// Text at (x, y) in units; returns the height it took.
float say(ImFont* f, float x, float y, ImU32 color, const std::string& s, float wrap = 0, float alpha = -1) {
    const float a = alpha < 0 ? appear(y) : alpha;
    const float w = wrap > 0 ? px(wrap) : 0;
    const float h = f->CalcTextSizeA(f->FontSize, FLT_MAX, w, s.c_str()).y / C.f.unit;
    if (a > 0.004f) {
        const ImVec2 at(std::floor(px(x)), std::floor(px(y + (1 - a) * 5)));
        C.dl->AddText(f, f->FontSize, at, fade(color, a), s.c_str(), nullptr, w);
    }
    return h;
}

// Shortens the middle of a path so that both the drive and the name stay.
std::string shorten(ImFont* f, const std::string& s, float width) {
    if (widthOf(f, s) <= width) return s;
    std::vector<size_t> at;  // starts of characters
    for (size_t i = 0; i < s.size(); ++i) if (((unsigned char)s[i] & 0xC0) != 0x80) at.push_back(i);
    for (size_t keep = at.size(); keep-- > 8;) {
        const size_t head = keep / 3, tail = keep - head;
        const std::string t = s.substr(0, at[head]) + "\u2026" + s.substr(at[at.size() - tail]);
        if (widthOf(f, t) <= width) return t;
    }
    return s;
}

void rule(float x0, float x1, float y) {
    C.dl->AddRectFilled(ImVec2(px(x0), std::floor(px(y))), ImVec2(px(x1), std::floor(px(y)) + std::max(1.f, std::floor(C.f.unit))),
                        fade(kRule, appear(y)));
}

// ------------------------------------------------------------- controls ----

struct Hit { bool clicked, hot, held; ImGuiID id; float t; };

// The one interactive primitive: a rectangle for mouse, keyboard and pad.
// Focus and hover look the same, whichever device they come from.
Hit area(const char* id, float x, float y, float w, float h, bool enabled = true, bool first = false) {
    Hit r{};
    ImGui::SetCursorScreenPos(ImVec2(px(x), px(y)));
    if (!enabled || !C.live) ImGui::BeginDisabled();
    r.clicked = ImGui::InvisibleButton(id, ImVec2(std::max(1.f, px(w)), std::max(1.f, px(h))), ImGuiButtonFlags_EnableNav);
    if (!enabled || !C.live) ImGui::EndDisabled();
    r.id = ImGui::GetItemID();
    auto& g = *GImGui;
    if (enabled && C.live && C.wantFocus && first) {
        auto* win = ImGui::GetCurrentWindow();
        if (g.NavWindow != win) ImGui::FocusWindow(win);  // SetNavID works on the focused window
        ImGui::SetNavID(r.id, ImGuiNavLayer_Main, g.CurrentFocusScopeId, ImGui::WindowRectAbsToRel(win, g.LastItemData.NavRect));
        g.NavInitRequest = false;  // focusing the window asks for its first item, which would win
        g.NavInitResult.ID = 0;
        C.wantFocus = false;
    }
    const bool hovered = ImGui::IsItemHovered() && !(g.NavCursorVisible && g.NavHighlightItemUnderNav);
    r.hot = enabled && C.live && (hovered || (ImGui::IsItemFocused() && g.NavCursorVisible));
    r.held = ImGui::IsItemActive();
    if (hovered && enabled) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    float& t = A.hot[r.id];
    const float target = r.hot ? 1.f : 0.f;
    t = A.jump ? target : t + (target - t) * (1 - std::exp(-C.f.dt * (r.hot ? 18.f : 9.f)));
    if (std::fabs(t - target) > 0.01f) A.moving = true;
    r.t = t;
    return r;
}

// An ember line that burns from left to right under the focused text.
void underline(float x, float y, float w, float t, ImU32 color = kEmber) {
    if (t < 0.01f) return;
    const float th = std::max(1.f, std::round(1.6f * C.f.unit));
    const float y0 = std::floor(px(y)), x0 = px(x), x1 = px(x + w * smooth(t));
    C.dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y0 + th), fade(color, appear(y)));
    if (t < 0.97f) C.dl->AddCircleFilled(ImVec2(x1, y0 + th * 0.5f), 2.4f * C.f.unit, fade(rgb(255, 205, 140), (1 - t) * 1.2f));
}

// A text command.
bool link(const char* id, const std::string& label, float x, float y, ImFont* f = nullptr, bool enabled = true, bool first = false) {
    if (!f) f = F.body;
    const float w = widthOf(f, label), h = f->FontSize / C.f.unit;
    const Hit r = area(id, x - 8, y - 6, w + 16, h + 12, enabled, first);
    say(f, x, y, enabled ? mix(kSoft, kText, 0.35f + 0.65f * r.t) : kFaint, label);
    underline(x, y + h + 1, w, r.t);
    return r.clicked;
}

// Options side by side; the current one is bright. Returns the new index or -1.
int choice(const char* id, const std::vector<std::string>& options, int current, float x, float y, bool enabled = true,
           ImFont* f = nullptr, float gap = 26) {
    if (!f) f = F.body;
    int picked = -1;
    ImGui::PushID(id);
    for (int i = 0; i < (int)options.size(); ++i) {
        const float w = widthOf(f, options[(size_t)i]), h = f->FontSize / C.f.unit;
        const Hit r = area(std::to_string(i).c_str(), x - 8, y - 6, w + 16, h + 12, enabled);
        const bool on = i == current;
        say(f, x, y, !enabled ? kFaint : on ? kText : mix(kFaint, kText, 0.25f + 0.75f * r.t), options[(size_t)i]);
        if (on) underline(x, y + h + 1, w, 1, mix(kTeal, kEmber, r.t));
        else underline(x, y + h + 1, w, r.t);
        if (r.clicked && !on) picked = i;
        x += w + gap;
    }
    ImGui::PopID();
    return picked;
}

float choiceWidth(const std::vector<std::string>& options, ImFont* f = nullptr, float gap = 26) {
    float w = -gap;
    for (const auto& o : options) w += widthOf(f ? f : F.body, o) + gap;
    return w;
}

// The main button of a screen: the scrap of paper drawn by the scene shader.
bool slab(const std::string& label, float x, float y, float w, float h, bool enabled) {
    const Hit r = area("slab", x, y, w, h, enabled, true);
    const float a = appear(y), press = r.held ? 1.f : 0.f;
    const float slab4[4] = {px(x), px(y + press * 1.5f), px(w), px(h)};
    std::copy(slab4, slab4 + 4, C.scene.slab);
    float& on = A.hot[r.id + 1];
    on = A.jump ? (float)enabled : on + ((float)enabled - on) * (1 - std::exp(-C.f.dt * 7));
    if (std::fabs(on - (float)enabled) > 0.01f) A.moving = true;
    C.scene.slabState[0] = r.t;
    C.scene.slabState[1] = press;
    C.scene.slabState[2] = on;
    C.scene.slabState[3] = a;
    const float tw = widthOf(F.button, label), th = F.button->FontSize / C.f.unit;
    say(F.button, x + (w - tw) * 0.5f, y + (h - th) * 0.5f - 1.5f + press * 1.5f, mix(kSoft, kInk, smooth(on * 1.6f - 0.3f)), label, 0, a);
    return r.clicked;
}

void checkMark(float x, float y, float size, ImU32 color) {
    const ImVec2 p[3] = {{px(x), px(y + size * 0.55f)}, {px(x + size * 0.36f), px(y + size * 0.9f)}, {px(x + size), px(y + size * 0.1f)}};
    C.dl->AddPolyline(p, 3, fade(color, appear(y)), 0, std::max(1.5f, 1.9f * C.f.unit));
}

// PlayStation button symbols, drawn: 0 circle, 1 cross, 2 square, 3 triangle.
void padSymbol(int kind, float x, float y, float s, ImU32 color) {
    const float t = std::max(1.2f, 1.7f * C.f.unit);
    const ImU32 c = fade(color, appear(y));
    const auto P = [&](float u, float v) { return ImVec2(px(x + s * u), px(y + s * v)); };
    if (kind == 0) C.dl->AddCircle(P(0.5f, 0.5f), px(s * 0.48f), c, 0, t);
    else if (kind == 1) { C.dl->AddLine(P(0.08f, 0.08f), P(0.92f, 0.92f), c, t); C.dl->AddLine(P(0.92f, 0.08f), P(0.08f, 0.92f), c, t); }
    else if (kind == 2) C.dl->AddRect(P(0.06f, 0.06f), P(0.94f, 0.94f), c, 0, 0, t);
    else C.dl->AddTriangle(P(0.5f, 0.04f), P(0.98f, 0.9f), P(0.02f, 0.9f), c, t);
}

// ------------------------------------------------------------- screens -----

std::string japanese() { return g_japanese ? "\u65e5\u672c\u8a9e" : tr(T::JapaneseFallback); }
std::string languageName(const std::string& code) { return code == "ja" ? japanese() : tr(code == "fr" ? T::French : T::English); }

void home() {
    View& v = *C.v;
    Actions& a = *C.a;
    const float y = C.oy;
    say(F.title, kLeft - 3, y + 92, kText, "Imabikis\u014d");
    say(F.strong, kLeft, y + 170, kText, "Enhanced Edition");
    say(F.note, kLeft, y + 203, kSoft, tr(T::Tagline));

    const bool idle = !v.busy && !v.gameRunning, usable = v.status.gameExe && idle;
    const char* label = tr(v.gameRunning ? T::Running : v.busy ? T::Preparing : T::Play);
    if (slab(label, kLeft, y + 268, 300, 80, usable)) a.play = true;

    const bool ja = v.cfg.language == "ja";
    say(F.note, kLeft, y + 390, kSoft, tr(T::GameText));
    // The language of the interface comes first.
    const std::vector<std::string> codes = v.french ? std::vector<std::string>{"fr", "en", "ja"} : std::vector<std::string>{"en", "fr", "ja"};
    std::vector<std::string> names;
    for (const auto& code : codes) names.push_back(languageName(code));
    const int pick = choice("language", names, (int)(std::find(codes.begin(), codes.end(), v.cfg.language) - codes.begin()), kLeft, y + 414, idle);
    if (pick >= 0) { v.cfg.language = codes[pick]; a.languageChanged = a.configChanged = true; }
    if (v.justInstalled && v.status.gameExe) {
        checkMark(kLeft, y + 455, 12, kTeal);
        say(F.note, kLeft + 22, y + 450, kText, tr(T::Installed), 380);
    } else if (v.justUpdated && v.status.gameExe) {
        checkMark(kLeft, y + 455, 12, kTeal);
        say(F.note, kLeft + 22, y + 450, kText, fill(tr(T::UpdateDone), versionText(LAUNCHER_RELEASE)), 380);
    } else say(F.note, kLeft, y + 450, v.status.gameExe ? kFaint : kEmber,
        v.status.gameExe ? tr(ja ? T::JapaneseNote : v.status.wholeStory ? T::EnglishNoteAll : T::EnglishNote) : tr(T::MissingGame), 300);

    const float by = C.H - 176;
    const auto dot = [&](float at) { C.dl->AddCircleFilled(ImVec2(px(kLeft + 4), px(at + 14)), px(4), fade(kEmber, appear(at))); };
    if (v.busy && v.stage == Step::Update) {
        const std::string now = fill(tr(T::UpdateRunning), std::to_string(std::clamp((int)(v.progress * 100), 0, 100)));
        dot(by - 40);
        say(F.body, kLeft + 18, by - 40, kText, now);
        if (v.progress < 1 && link("cancel", tr(T::Cancel), kLeft + 18 + widthOf(F.body, now) + 26, by - 40, nullptr, !v.cancelling)) a.pause = true;
    } else if (v.update == Update::Ready) {
        dot(by - 40);
        if (link("update", fill(tr(T::UpdateTo), versionText(v.updateTag)), kLeft + 18, by - 40, nullptr, idle)) a.update = true;
    }
    if (link("settings", tr(T::Settings), kLeft, by)) a.go = Page::Settings;
    if (link("saves", tr(T::Saves), kLeft, by + 40)) a.openSaves = true;
    if (link("quit", tr(T::Quit), kLeft, by + 80)) a.quit = true;
}

void setup() {
    View& v = *C.v;
    Actions& a = *C.a;
    const float top = C.oy * 0.7f, col = 236, wide = 480;
    say(F.head, kLeft - 2, top + 62, kText, tr(T::SetupTitle));
    say(F.note, kLeft, top + 120, kSoft, tr(T::SetupIntro), 640);

    float y = top + 166;
    const auto row = [&](T title) {
        rule(kLeft, col + wide, y);
        say(F.strong, kLeft, y + 17, kText, tr(title));
    };
    // Each row: one sentence, a smaller line under it, a command.
    const auto good = [&](const std::string& s) { checkMark(col, y + 25, 13, kTeal); say(F.note, col + 22, y + 21, kText, s); };
    const auto path = [&](const fs::path& p) { say(F.small, col, y + 48, kFaint, shorten(F.small, toUtf8(p.wstring()), wide)); };

    // The disc image
    row(T::DiscTitle);
    // A check that could not start for lack of the image needs it after all.
    const bool copied = v.status.copied() && !v.recheck, disc = copied || (v.disc.err == Err::None && !v.discReading);
    float link1 = 76;
    if (copied) good(tr(T::DiscCopied));
    else if (v.discReading) say(F.note, col, y + 21, kSoft, tr(T::DiscReading));
    else if (disc) {
        good(fill(tr(T::DiscFound), v.disc.version));
        path(v.cfg.iso);
    } else if (!v.cfg.iso.empty()) {
        const auto p = problem(v.disc.err, v.french);
        say(F.note, col, y + 21, kEmber, p.title);
        const std::string body = fill(p.body, v.disc.titleId);
        say(F.small, col, y + 48, kSoft, body, wide);
        link1 = 60 + F.small->CalcTextSizeA(F.small->FontSize, FLT_MAX, px(wide), body.c_str()).y / C.f.unit;
    } else say(F.note, col, y + 21, kSoft, tr(T::DiscAsk), wide);
    if (!copied && link("disc", tr(v.cfg.iso.empty() ? T::Choose : T::Change), col, y + link1, F.note, true, !disc)) a.pickDisc = true;
    y += 142;

    // Decryption: nothing to do, unless the player prefers their own tool.
    row(T::DecryptTitle);
    const bool hasElf = !v.cfg.eboot.empty(), decrypt = v.status.elfReady || !hasElf || v.elf == 1;
    if (v.status.elfReady) good(tr(T::DecryptDone));
    else {
        float x = col;
        const auto command = [&](const char* id, T label) {
            const bool hit = link(id, tr(label), x, y + (hasElf || v.rpcs3 ? 76 : 88), F.note);
            x += widthOf(F.note, tr(label)) + 30;
            return hit;
        };
        if (hasElf && v.elf != 1) say(F.note, col, y + 21, kEmber, tr(T::DecryptWrongElf), wide);
        else if (hasElf || v.rpcs3) {
            good(tr(hasElf ? T::DecryptElf : T::DecryptRpcs3));
            path(hasElf ? v.cfg.eboot : v.cfg.rpcs3);
        } else say(F.note, col, y + 17, kSoft, fill(tr(T::DecryptAsk), std::string(Rpcs3Build::version), std::to_string((Rpcs3Build::size + 500000) / 1000000)), wide);
        const bool own = hasElf || v.rpcs3;
        if (command("decrypt", own ? T::Change : T::DecryptOwn)) a.pickDecrypt = true;
        if (own && command("fetch", T::DecryptFetch)) a.dropDecrypter = true;
    }
    y += 126;

    // The folder
    row(T::FolderTitle);
    const bool space = v.space.free >= v.space.needed || v.status.discReady, ntfs = v.space.ntfs;
    if (space && ntfs) good(fill(tr(T::SpaceOk), gigabytes(v.space.needed), gigabytes(v.space.free)));
    else say(F.note, col, y + 21, kEmber, ntfs ? fill(tr(T::SpaceBad), gigabytes(v.space.needed), gigabytes(v.space.free)) : tr(T::NtfsBad), wide);
    if (space && ntfs) path(v.cfg.dataDir);
    if (link("folder", tr(T::Change), col, y + 76, F.note)) a.pickFolder = true;
    y += 116;

    const bool ready = disc && decrypt && space && ntfs && v.system == Err::None && !v.busy;
    static bool wasReady = false;
    if (ready && !wasReady) C.wantFocus = true;  // the only thing left to press
    wasReady = ready;
    if (slab(tr(v.resumable ? T::Resume : T::Install), kLeft, y + 10, 260, 70, ready)) (v.recheck ? a.recheck : a.install) = true;
    if (v.system != Err::None) {  // nothing else matters then
        const auto p = problem(v.system, v.french);
        say(F.note, kLeft + 286, y + 2, kEmber, p.title);
        say(F.small, kLeft + 286, y + 27, kSoft, p.body, 370);
    } else if (!ready && (disc || !v.discReading))
        say(F.note, kLeft + 290, y + 34, kSoft, tr(!disc ? T::NeedDisc : !decrypt ? T::NeedDecrypt : !ntfs ? T::NeedNtfs : T::NeedSpace), 320);

    const int ui = choice("ui", {"English", "Fran\u00e7ais"}, v.french ? 1 : 0, kLeft, C.H - 44, true, F.small, 18);
    if (ui >= 0) { v.cfg.uiLanguage = ui ? "fr" : "en"; a.configChanged = true; }
}

// How far the installation is, 0 to 1, all steps together.
float overall(const View& v) {
    switch (v.stage) {
    case Step::Fetch: return 0.02f * std::max(0.f, v.progress);
    case Step::Program: return 0.02f;
    case Step::Extract: return (v.recheck ? 0.f : 0.03f) + (v.recheck ? 0.99f : 0.95f) * std::max(0.f, v.progress);
    case Step::Language: return 0.99f;
    case Step::Done: return 1;
    default: return 0;
    }
}

void install() {
    View& v = *C.v;
    Actions& a = *C.a;
    const float y = C.oy;
    const T names[] = {T::StepCheck, T::StepProgram, v.recheck ? T::StepRecheck : T::StepExtract, T::StepLanguage};
    const Step steps[] = {Step::Check, Step::Program, Step::Extract, Step::Language};
    const bool fetching = v.stage == Step::Fetch;  // part of preparing the program
    int now = fetching ? 1 : 0;
    for (int i = 0; i < 4; ++i) if (steps[i] == v.stage) now = i;
    if (v.stage == Step::Done) now = 4;
    say(F.head, kLeft - 2, y + 92, kText, tr(fetching ? T::StepFetch : names[std::min(now, 3)]), 420);

    // Big digits, each in a cell of the same width so that they do not jitter.
    // They count the whole installation: the copy is nearly all of it.
    const bool counting = v.stage == Step::Extract && v.progress >= 0;
    const int percent = std::clamp((int)(overall(v) * 100), 0, 100);
    const std::string n = std::to_string(percent);
    const float cell = widthOf(F.digits, "0");
    float x = kLeft - 6;
    for (const char d : n) {
        const std::string one(1, d);
        say(F.digits, x + (cell - widthOf(F.digits, one)) * 0.5f, y + 176, kText, one);
        x += cell;
    }
    say(F.head, x + 6, y + 196, kSoft, "%");

    if (counting && v.bytesTotal) {
        say(F.body, kLeft, y + 338, kText, fill(tr(T::Copied), gigabytes(v.bytesDone), gigabytes(v.bytesTotal)));
        if (v.secondsLeft >= 0) {
            const int min = (int)std::ceil(v.secondsLeft / 60);
            char b[64];
            std::snprintf(b, sizeof b, tr(T::LeftMin), min);
            say(F.note, kLeft, y + 367, kSoft, v.secondsLeft < 60 ? tr(T::LeftSec) : b);
        }
    } else if (fetching && v.bytesTotal) {
        const auto mb = [](std::uint64_t n) { return std::to_string((n + 500000) / 1000000); };
        say(F.body, kLeft, y + 338, kText, fill(tr(T::Megabytes), mb(v.bytesDone), mb(v.bytesTotal)));
        say(F.note, kLeft, y + 367, kSoft, std::string(tr(T::FetchFrom)) + ". " + tr(T::FetchOnce), 420);
    }

    float sy = y + 424;
    for (int i = 0; i < 4; ++i, sy += 33) {
        if (steps[i] == Step::Language && v.cfg.language == "ja") continue;
        if (i < now) checkMark(kLeft, sy + 6, 12, kTeal);
        else if (i == now) {
            const float beat = v.still ? 1 : 0.55f + 0.45f * (float)std::sin(C.f.time * 3.4);
            C.dl->AddCircleFilled(ImVec2(px(kLeft + 6), px(sy + 13)), px(4), fade(kEmber, appear(sy) * beat));
        }
        say(F.note, kLeft + 26, sy, i < now ? kSoft : i == now ? kText : kFaint, tr(names[i]));
    }
    if (link("pause", tr(v.cancelling ? T::Pausing : T::Pause), kLeft, C.H - 92, nullptr, !v.cancelling, true)) a.pause = true;
}

void problemScreen() {
    View& v = *C.v;
    Actions& a = *C.a;
    const Problem p = problem(v.err, v.french);
    std::string d = v.errDetail, e;
    if (v.err == Err::NoSpace) {
        const auto cut = d.find('/');
        if (cut != std::string::npos) {
            e = gigabytes(std::strtoull(d.c_str() + cut + 1, nullptr, 10) << 20);
            d = gigabytes(std::strtoull(d.c_str(), nullptr, 10) << 20);
        }
    }
    float y = C.oy + 120;
    y += say(F.head, kLeft - 2, y, kText, p.title, 520) + 22;
    y += say(F.body, kLeft, y, kSoft, fill(p.body, d, e), 500) + 44;

    const bool game = v.err == Err::GameCrash || v.err == Err::GameStart;
    const bool update = v.err == Err::UpdateDownload || v.err == Err::UpdateFiles;
    const bool installed = v.status.installed();
    if (v.err == Err::NotUnzipped) {  // nothing can be done from here
        if (slab(tr(T::Quit), kLeft, y, 300, 74, true)) a.quit = true;
        return;
    }
    if (slab(tr(game ? T::PlayAgain : v.err == Err::Cancelled ? T::Resume : p.choices ? T::ChangeChoices : T::Retry), kLeft, y, 300, 74, true)) {
        if (game) a.play = true;
        else if (update) a.update = true;
        else if (p.choices) a.go = Page::Setup;
        else (v.recheck ? a.recheck : a.install) = true;
    }
    y += 112;
    if (!game && !update && !p.choices && !installed) {
        if (link("choices", tr(T::ChangeChoices), kLeft, y)) a.go = Page::Setup;
        y += 40;
    } else if (p.choices) {
        if (link("retry", tr(T::Retry), kLeft, y)) (v.recheck ? a.recheck : a.install) = true;
        y += 40;
    }
    if (v.err == Err::Download || v.err == Err::DownloadAltered || v.err == Err::Unpack || v.err == Err::DecryptTimeout || v.err == Err::DecryptFailed) {
        if (link("own", tr(T::ChooseDecrypter), kLeft, y)) a.pickDecrypt = true;
        y += 40;
    }
    if (v.err == Err::NoRuntime) {
        if (link("runtime", tr(T::GetRuntime), kLeft, y)) a.getRuntime = true;
        y += 40;
    }
    if (link("logs", tr(T::OpenLogs), kLeft, y)) a.openLogs = true;
    y += 40;
    if (installed && link("back", tr(T::Back), kLeft, y)) a.go = Page::Home;
}

void quitScreen() {
    Actions& a = *C.a;
    float y = C.oy + 170;
    y += say(F.head, kLeft - 2, y, kText, tr(T::QuitTitle), 480) + 22;
    y += say(F.body, kLeft, y, kSoft, tr(T::QuitText), 460) + 44;
    if (slab(tr(T::KeepInstalling), kLeft, y, 300, 74, true)) a.go = Page::Install;
    if (link("leave", tr(T::Quit), kLeft, y + 112)) a.quit = true;
}

void settings() {
    View& v = *C.v;
    Actions& a = *C.a;
    const float top = C.oy * 0.7f, x0 = 316;
    const float x1 = v.tab == Tab::Controls ? 982.f : (v.tab == Tab::General || v.tab == Tab::Display) ? 892.f : 800.f;
    say(F.head, kLeft - 2, top + 70, kText, tr(T::Settings));

    const T tabs[] = {T::TabDisplay, T::TabGeneral, T::TabControls, T::TabFolders, T::TabInstall};
    const float ty = top + 172;
    for (int i = 0; i < (int)Tab::Count; ++i) {
        const float y = ty + (float)i * 44;
        const bool on = v.tab == (Tab)i;
        const std::string name = tr(tabs[i]);
        const float w = widthOf(F.body, name), h = F.body->FontSize / C.f.unit;
        const Hit r = area(("tab" + std::to_string(i)).c_str(), kLeft - 8, y - 6, 200, h + 12, true, on);
        say(F.body, kLeft, y, on ? kText : mix(kFaint, kText, 0.3f + 0.7f * r.t), name);
        if (on) underline(kLeft, y + h + 1, w, 1, mix(kTeal, kEmber, r.t));
        else underline(kLeft, y + h + 1, w, r.t);
        if (r.clicked) a.tab = (Tab)i;
    }
    const int step = (ImGui::IsKeyPressed(ImGuiKey_GamepadR1) ? 1 : 0) - (ImGui::IsKeyPressed(ImGuiKey_GamepadL1) ? 1 : 0);
    if (step && C.live) {
        a.tab = (Tab)(((int)v.tab + step + (int)Tab::Count) % (int)Tab::Count);
        C.wantFocus = true;  // the marker follows to the new tab
    }
    if (link("back", tr(T::Back), kLeft, C.H - 92)) a.go = Page::Home;

    float y = top + 160;
    const auto row = [&](const std::string& name, const char* hint, float height) {
        rule(x0, x1, y);
        say(F.body, x0, y + 14, kText, name);
        if (hint) say(F.note, x0, y + 42, kFaint, hint, 300);
        const float at = y;
        y += height;
        return at;
    };
    const auto pick = [&](const char* id, float at, const std::vector<std::string>& o, int cur) {
        return choice(id, o, cur, x1 - choiceWidth(o), at + 14);
    };
    const std::vector<std::string> onOff = {tr(T::On), tr(T::Off)};
    switch (v.tab) {
    case Tab::Display: {
        const int full = pick("full", row(tr(T::Display), nullptr, 66), {tr(T::Windowed), tr(T::FullScreen)}, v.cfg.fullscreen);
        if (full >= 0) { v.cfg.fullscreen = full == 1; a.configChanged = true; }
        const std::vector<std::string> sizes = {"1280x720", "1600x900", "1920x1080"};
        const int size = pick("size", row(tr(T::WindowSize), nullptr, 66), sizes,
                              (int)(std::find(sizes.begin(), sizes.end(), v.cfg.windowSize) - sizes.begin()));
        if (size >= 0) { v.cfg.windowSize = sizes[size]; a.configChanged = true; }
        const int vs = pick("vsync", row(tr(T::VSync), tr(T::VSyncHint), 108), onOff, v.cfg.vsync ? 0 : 1);
        if (vs >= 0) { v.cfg.vsync = vs == 0; a.configChanged = true; }
        std::vector<std::string> levels;
        for (int n = 0; n <= 100; n += 10) levels.push_back(std::to_string(n));
        const bool between = v.cfg.volume % 10 != 0;
        const auto label = std::string(tr(T::Volume)) + (between ? "  " + std::to_string(v.cfg.volume) : "");
        const float at = row(label, nullptr, 66);
        const int volume = choice("volume", levels, between ? -1 : v.cfg.volume / 10,
                                  x1 - choiceWidth(levels, F.note, 20), at + 16, true, F.note, 20);
        if (volume >= 0) { v.cfg.volume = volume * 10; a.configChanged = true; }
        const int snd = pick("sound", row(tr(T::Sound), nullptr, 66), {tr(T::SoundOn), tr(T::SoundOff)}, v.cfg.mute);
        if (snd >= 0) { v.cfg.mute = snd == 1; a.configChanged = true; }
        const int sub = pick("subtitles", row(tr(T::Subtitles), tr(T::SubtitlesHint), 88), onOff, v.cfg.subtitles ? 0 : 1);
        if (sub >= 0) { v.cfg.subtitles = sub == 0; a.configChanged = true; }
        say(F.note, x0, y + 10, kFaint, tr(T::InGame));
        break;
    }
    case Tab::General: {
        const float discord = row("Discord", nullptr, 82);
        const int presence = pick("discord", discord, onOff, v.cfg.discord ? 0 : 1);
        if (presence >= 0) { v.cfg.discord = presence == 0; a.configChanged = true; }
        say(F.note, x0, discord + 42, kFaint, tr(T::DiscordHint));
        say(F.note, x0, y, kFaint, tr(T::DiscordGame));
        y += 52;
        const char* codes[] = {"auto", "en", "fr"};
        const float at = row(tr(T::LauncherLanguage), nullptr, 100);
        const std::vector<std::string> langs = {tr(T::Automatic), "English", "Fran\u00e7ais"};
        const int cur = v.cfg.uiLanguage == "en" ? 1 : v.cfg.uiLanguage == "fr" ? 2 : 0;
        const int l = pick("uilang", at, langs, cur);
        if (l >= 0) { v.cfg.uiLanguage = codes[l]; a.configChanged = true; }
        const int up = pick("updates", row(tr(T::UpdateStart), tr(T::UpdateStartHint), 108), onOff, v.cfg.checkUpdates ? 0 : 1);
        if (up >= 0) { v.cfg.checkUpdates = up == 0; a.configChanged = true; }
        break;
    }
    case Tab::Controls: {
        y -= 14;
        const int with = pick("confirm", row(tr(T::ConfirmWith), tr(T::ConfirmHint), 72), {tr(T::CrossA), tr(T::CircleB)}, v.cfg.confirmCircle);
        if (with >= 0) { v.cfg.confirmCircle = with == 1; a.configChanged = true; }
        const float k = 528, mouse = 650, p = 810, xb = 906;
        say(F.note, mouse, y, kFaint, tr(T::Mouse));
        say(F.note, k, y, kFaint, tr(T::Keyboard));
        say(F.note, p, y, kFaint, "PlayStation");
        say(F.note, xb, y, kFaint, "Xbox");
        y += 26;
        // symbol: 0 circle, 1 cross, 2 square, 3 triangle, after the text of the PlayStation column
        struct Line { const char* name; std::string key, ps; int symbol; std::string xbox, mouse = {}; };
        const bool o = v.cfg.confirmCircle;
        const Line lines[] = {
            {tr(T::CtlConfirm), "X", "", o ? 0 : 1, o ? "B" : "A", tr(T::LeftClick)},
            {tr(T::CtlBack), "Z", "", o ? 1 : 0, o ? "A" : "B", tr(T::RightClick)},
            {tr(T::CtlMove), tr(T::CtlArrows), tr(T::CtlDpad), -1, tr(T::CtlDpad), tr(T::Wheel)},
            {tr(T::CtlMenu), "S", "Options, ", 3, "Menu, Y", tr(T::RightClick)},
            {tr(T::CtlSettings), tr(T::CtlEnter), "Create", -1, "View"},
            {tr(T::CtlDefaults), "A", "", 2, "X"},
            {tr(T::CtlHistory), tr(T::CtlUp), tr(T::CtlUp), -1, tr(T::CtlUp), tr(T::WheelUp)},
            {tr(T::CtlOther), "Q, W", "L1, R1", -1, "LB, RB"},
            {tr(T::FullScreen), tr(T::FullKeys), "", -1, ""},
            {tr(T::CtlClose), tr(T::CtlEsc), "", -1, ""},
        };
        for (const auto& l : lines) {
            rule(x0, x1, y);
            say(F.note, x0, y + 6, kText, l.name);
            say(F.note, k, y + 6, kText, l.key);
            say(F.note, mouse, y + 6, kText, l.mouse);
            say(F.note, p, y + 6, kText, l.ps);
            if (l.symbol >= 0) padSymbol(l.symbol, p + widthOf(F.note, l.ps) + 1, y + 10, 13, kText);
            say(F.note, xb, y + 6, kText, l.xbox);
            y += 34;
        }
        say(F.note, x0, y + 10, kFaint, tr(T::CtlNote), x1 - x0);
        break;
    }
    case Tab::Folders: {
        const auto folder = [&](const char* id, const std::string& name, const fs::path& path) {
            const float at = row(name, nullptr, 92);
            say(F.small, x0, at + 45, kFaint, shorten(F.small, toUtf8(path.wstring()), x1 - x0));
            const std::string open = tr(T::Open);
            return link(id, open, x1 - widthOf(F.body, open), at + 14);
        };
        const Paths paths = Paths::fromExe();
        if (folder("game", tr(T::FolderGame), v.cfg.dataDir)) a.openGame = true;
        if (folder("saves", fill(tr(T::FolderSaves), languageName(v.cfg.language)), paths.saves(v.cfg))) a.openSaves = true;
        if (folder("logs", tr(T::FolderLogs), paths.logs)) a.openLogs = true;
        break;
    }
    default: {
        const float at = row(tr(T::DiscImage), nullptr, 122);
        say(F.small, x0, at + 45, kFaint, v.cfg.iso.empty() ? tr(T::NotChosen) : shorten(F.small, toUtf8(v.cfg.iso.wstring()), x1 - x0));
        say(F.note, x0, at + 70, kFaint, tr(T::DiscImageHint));
        const std::string change = tr(v.cfg.iso.empty() ? T::Choose : T::Change), start = tr(T::VerifyStart);
        if (link("iso", change, x1 - widthOf(F.body, change), at + 14)) a.pickDisc = true;
        const float at2 = row(tr(T::Verify), tr(T::VerifyHint), 126);
        if (link("verify", start, x1 - widthOf(F.body, start), at2 + 14, nullptr, !v.busy && !v.gameRunning && v.disc.err == Err::None))
            a.recheck = true;
        const float at3 = row(tr(T::Updates), nullptr, 96);
        const std::string have = versionText(LAUNCHER_RELEASE);
        const bool ready = v.update == Update::Ready, running = v.busy && v.stage == Step::Update;
        say(F.note, x0, at3 + 42, ready ? kText : kFaint,
            running ? fill(tr(T::UpdateRunning), std::to_string(std::clamp((int)(v.progress * 100), 0, 100)))
            : ready ? fill(tr(T::UpdateReady), versionText(v.updateTag), have)
            : fill(tr(v.update == Update::Checking ? T::UpdateChecking : v.update == Update::Latest ? T::UpdateLatest
                      : v.update == Update::Unreachable ? T::UpdateUnreachable : T::UpdateHave), have), 460);
        const std::string look = tr(ready ? T::UpdateNow : T::UpdateCheck);
        if (link("look", look, x1 - widthOf(F.body, look), at3 + 14, nullptr, !v.busy && !v.gameRunning && v.update != Update::Checking))
            (ready ? a.update : a.checkUpdate) = true;
        rule(x0, x1, y);
        say(F.note, x0, y + 14, kFaint, fill(tr(T::Version), LAUNCHER_VERSION));
        break;
    }
    }
}

// ------------------------------------------------------------- frame -------

void windowButtons() {
    // Ink on the paper, in the corner Windows users expect them.
    const float w = 46, h = 34;
    float x = C.W - 3 * w;
    g_captionH = px(44);
    g_captionButtons = {px(x), 0, px(C.W), px(h)};
    const ImGuiItemFlags noNav = ImGuiItemFlags_NoNav;
    ImGui::PushItemFlag(noNav, true);
    const bool live = C.live;
    C.live = true;
    for (int i = 0; i < 3; ++i, x += w) {
        const char* ids[] = {"min", "max", "close"};
        Hit r = area(ids[i], x, 0, w, h);
        if (i == 1) g_maxRect = {px(x), 0, px(x + w), px(h)};
        const ImVec2 c(std::floor(px(x + w / 2)) + 0.5f, std::floor(px(h / 2)) + 0.5f);
        if (r.t > 0.01f)
            C.dl->AddRectFilled(ImVec2(px(x), 0), ImVec2(px(x + w), px(h)), fade(i == 2 ? rgb(120, 34, 16) : IM_COL32(20, 20, 20, 90), r.t));
        const ImU32 ink = mix(rgb(20, 20, 20), rgb(225, 228, 230), std::max(r.t, C.scene.dim));
        const float s = std::floor(px(4.6f)), t = std::max(1.f, std::floor(1.25f * C.f.unit));
        if (i == 0) C.dl->AddLine(ImVec2(c.x - s, c.y), ImVec2(c.x + s, c.y), ink, t);
        else if (i == 1 && C.v->maximized) {
            const float o = std::floor(px(2));
            C.dl->AddRect(ImVec2(c.x - s, c.y - s + o), ImVec2(c.x + s - o, c.y + s), ink, 0, 0, t);
            C.dl->AddLine(ImVec2(c.x - s + o, c.y - s), ImVec2(c.x + s, c.y - s), ink, t);
            C.dl->AddLine(ImVec2(c.x + s, c.y - s), ImVec2(c.x + s, c.y + s - o), ink, t);
        } else if (i == 1) C.dl->AddRect(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), ink, 0, 0, t);
        else {
            C.dl->AddLine(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), ink, t);
            C.dl->AddLine(ImVec2(c.x + s, c.y - s), ImVec2(c.x - s, c.y + s), ink, t);
        }
        if (r.clicked) (i == 0 ? C.a->minimize : i == 1 ? C.a->maximize : C.a->close) = true;
    }
    C.live = live;
    ImGui::PopItemFlag();
}

// Sparks leave the burning edge and die on their way up.
void sparks(float edge) {
    if (C.v->still || C.v->gameRunning) { g_sparks.clear(); return; }
    static unsigned seed = 0x9E3779B9u;
    const auto rnd = [&] { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float)(seed & 0xFFFFFF) / 16777216.f; };
    g_sparkDebt += C.f.dt * (1.6f + 9 * A.heat);
    while (g_sparkDebt > 1) {
        g_sparkDebt -= 1;
        if (g_sparks.size() > 90) continue;
        g_sparks.push_back({edge - 46 + rnd() * 60, C.H * (0.15f + 0.95f * rnd()), -7 + rnd() * 14, -14 - rnd() * 30, 0,
                            1.6f + rnd() * 2.6f, 0.5f + rnd() * 0.8f});
    }
    for (auto& s : g_sparks) {
        s.age += C.f.dt;
        s.vx += (std::sin((float)C.f.time * 1.7f + s.y * 0.021f) * 16 - s.vx * 0.5f) * C.f.dt;
        s.x += s.vx * C.f.dt;
        s.y += s.vy * C.f.dt;
        const float t = s.age / s.life, a = std::min(1.f, t * 8) * (1 - t);
        const ImU32 c = mix(rgb(255, 196, 110), rgb(214, 62, 18), t);
        const ImVec2 p(px(s.x), px(s.y));
        C.dl->AddCircleFilled(p, px(s.size * 3.2f), fade(c, a * 0.10f), 10);
        C.dl->AddCircleFilled(p, std::max(0.7f, px(s.size)), fade(c, a), 8);
    }
    std::erase_if(g_sparks, [](const Spark& s) { return s.age >= s.life; });
}

void ease(float& value, float target, float speed, float eps) {
    if (A.jump) value = target;
    else value += (target - value) * (1 - std::exp(-C.f.dt * speed));
    if (std::fabs(target - value) < eps) value = target;
    else A.moving = true;
}

void background() {
    const View& v = *C.v;
    auto& s = C.scene;
    s.res[0] = C.f.w;
    s.res[1] = C.f.h;
    s.time = v.still ? 40.f : (float)std::fmod(C.f.time, 3600.0) + 40.f;
    s.unit = C.f.unit;

    const float extra = std::max(0.f, C.W - 1280) * 0.10f;
    float column = 500;
    switch (v.page) {
    case Page::Setup: column = 780; break;
    case Page::Settings: column = 1060; break;
    case Page::Problem: column = 660; break;
    case Page::Quit: column = 610; break;
    default: break;
    }
    ease(A.column, column + extra, 5.2f, 0.3f);

    // Artwork: covers the window, moved right so that the hand clears the column.
    const float scale = std::max(C.f.w / 1920, C.f.h / 1080), aw = 1920 * scale, ah = 1080 * scale;
    const float shift = std::max(C.f.w - aw, std::min(px(500 + extra) - 652 * scale, px(500)));
    s.artMap[0] = shift;
    s.artMap[1] = (C.f.h - ah) * 0.5f;
    s.artMap[2] = aw;
    s.artMap[3] = ah;
    ease(A.art, v.hasArt ? 1.f : 0.f, 3, 0.004f);
    s.artMix = A.art;

    // Title artwork: on the free paper right of the thumb.
    const float lh = std::min(450.f, C.H * 0.62f), lw = lh * v.logoAspect;
    float lx = (shift + 1396 * scale) / C.f.unit + 22, ly = 56, lk = 1;
    if (lx + lw > C.W - 24) {  // no room there in a narrow window: above the hand instead
        lk = std::min(1.f, (((C.f.h - ah) * 0.5f + 430 * scale) / C.f.unit - 74) / lh);
        lx = 500 + extra + 92;
        ly = 44;
    }
    s.logoRect[0] = px(lx);
    s.logoRect[1] = px(ly);
    s.logoRect[2] = px(lw * lk);
    s.logoRect[3] = px(lh * lk);
    ease(A.logo, v.hasLogo ? 1.f : 0.f, 3, 0.004f);
    s.logoMix = A.logo;

    // A blank sheet lies over the artwork. It has a small burnt hole, which
    // opens a little when the disc is recognised, then with the progress of the
    // installation until nothing is left of it.
    const bool installed = v.status.installed() || v.status.legacy;
    const bool installing = v.busy && (v.page == Page::Install || v.page == Page::Quit) && !(v.recheck && installed);
    const float handX = (shift + 1130 * scale) / C.f.unit, handY = ((C.f.h - ah) * 0.5f + 640 * scale) / C.f.unit;
    const float cx = std::max(handX, column + extra + 215), cy = v.page == Page::Setup ? C.H * 0.47f : handY;
    ease(A.holeX, cx, 3, 0.3f);
    ease(A.holeY, cy, 3, 0.3f);
    const float fx = std::max(cx - 300, C.W - cx), fy = std::max(cy, C.H - cy);
    const float whole = std::sqrt(fx * fx + fy * fy * 1.26f) + 130;
    float r = 62;
    if (installing) {
        const float p = overall(v);
        r = 90 + (whole - 90) * p;
    } else if (v.hasArt) r = installed ? whole : 150;
    ease(A.hole, r, installed && !installing ? 2.2f : 1.6f, 0.3f);
    s.hole[0] = px(A.holeX);
    s.hole[1] = px(A.holeY);
    s.hole[2] = px(A.hole);
    s.hole[3] = A.hole >= whole - 1 ? 0.f : 1.f;

    ease(A.dim, v.gameRunning ? 1.f : 0.f, 3, 0.004f);
    s.dim = A.dim;
    ease(A.heat, v.gameRunning || v.page == Page::Problem ? 0.f : installing ? 0.85f : 0.22f, 2, 0.004f);
    s.heat = A.heat;
    s.column = px(A.column);
}

} // namespace

// ------------------------------------------------------------- fonts -------

float unitFor(float w, float h, float dpi) { return std::clamp(std::min(w / 1280, h / 720), 0.5f, 3.0f * dpi); }

bool updateFonts(float unit, const View& v, bool resizing) {
    // Characters beyond the bundled fonts: "Japanese" in Japanese, and whatever
    // the user's folders are called.
    static std::string lastPaths;
    std::string paths;
    for (const auto* p : {&v.cfg.iso, &v.cfg.rpcs3, &v.cfg.eboot, &v.cfg.dataDir}) paths += toUtf8(p->wstring());
    paths += toUtf8(Paths::fromExe().base.wstring());
    const float off = std::fabs(unit / std::max(g_fontUnit, 0.01f) - 1);
    if (off < 0.002f && paths == lastPaths) return false;
    if (resizing && off < 0.20f) return false;  // text catches up when the window is let go
    g_fontUnit = unit;
    lastPaths = paths;

    auto& io = ImGui::GetIO();
    io.Fonts->Clear();
    static ImVector<ImWchar> latin, extra;
    latin.clear();
    extra.clear();
    ImFontGlyphRangesBuilder b;
    static const ImWchar base[] = {0x20, 0x7E, 0xA0, 0x17F, 0x2010, 0x2026, 0x2190, 0x2193, 0};
    b.AddRanges(base);
    b.BuildRanges(&latin);
    b.Clear();
    b.AddText("\u65e5\u672c\u8a9e");
    b.AddText(paths.c_str());
    for (int c = 0; c < 0x180; ++c) if (b.GetBit((size_t)c)) b.UsedChars[c >> 5] &= ~(1u << (c & 31));
    b.BuildRanges(&extra);

    wchar_t dir[MAX_PATH] = L"";
    GetWindowsDirectoryW(dir, MAX_PATH);
    const auto system = [&](const char* name) {
        const fs::path f = fs::path(dir) / "Fonts" / name;
        std::error_code ec;
        return fs::exists(f, ec) ? toUtf8(f.wstring()) : std::string();
    };
    std::string cjk;
    for (const char* n : {"YuGothM.ttc", "meiryo.ttc", "msgothic.ttc"}) if (cjk.empty()) cjk = system(n);
    const std::string segoe = system("segoeui.ttf");
    g_japanese = !cjk.empty();

    const auto bundled = [&](int id, float size, const ImWchar* ranges) {
        const HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
        ImFontConfig fc;
        fc.FontDataOwnedByAtlas = false;
        return io.Fonts->AddFontFromMemoryTTF(LockResource(LoadResource(nullptr, r)), (int)SizeofResource(nullptr, r),
                                              std::round(size * unit), &fc, ranges);
    };
    const auto addExtra = [&](float size, bool everything) {
        ImFontConfig fc;
        fc.MergeMode = true;
        if (everything && !segoe.empty()) io.Fonts->AddFontFromFileTTF(segoe.c_str(), std::round(size * unit), &fc, extra.Data);
        if (!cjk.empty()) io.Fonts->AddFontFromFileTTF(cjk.c_str(), std::round(size * unit), &fc, extra.Data);
    };
    static const ImWchar digits[] = {'0', '9', 0};
    F.title = bundled(IDR_FONT_MEDIUM, 72, latin.Data);
    F.head = bundled(IDR_FONT_MEDIUM, 43, latin.Data);
    F.digits = bundled(IDR_FONT_MEDIUM, 158, digits);
    F.button = bundled(IDR_FONT_SEMIBOLD, 37, latin.Data);
    F.strong = bundled(IDR_FONT_SEMIBOLD, 24, latin.Data);
    F.body = bundled(IDR_FONT_MEDIUM, 23, latin.Data);
    addExtra(20, true);
    F.note = bundled(IDR_FONT_MEDIUM, 19, latin.Data);
    addExtra(17, true);
    if (segoe.empty()) F.small = bundled(IDR_FONT_MEDIUM, 16, latin.Data);
    else F.small = io.Fonts->AddFontFromFileTTF(segoe.c_str(), std::round(15 * unit), nullptr, latin.Data);
    addExtra(15, true);
    io.FontDefault = F.note;
    io.Fonts->Flags |= ImFontAtlasFlags_NoPowerOfTwoHeight;
    io.Fonts->Build();
    return true;
}

// ------------------------------------------------------------- frame -------

void settle() { A.jump = true; }
bool animating() { return A.moving || !g_sparks.empty(); }
bool overMaximize(int x, int y) { return g_maxRect.has((float)x, (float)y); }
bool overCaption(int x, int y) { return (float)y < g_captionH && !g_captionButtons.has((float)x, (float)y); }

gfx::Scene draw(View& v, Actions& a, const Frame& f) {
    C = Ctx{};
    C.v = &v;
    C.a = &a;
    C.f = f;
    C.W = f.w / f.unit;
    C.H = f.h / f.unit;
    C.oy = std::max(0.f, (C.H - 720) * 0.4f);
    if (v.still) A.jump = true;

    // One screen leaves before the next one appears.
    static bool wantFocus = false;
    A.moving = false;
    if (!A.started) { A.started = true; A.shown = v.page; A.jump = true; wantFocus = true; }
    if (A.shown != v.page) {
        A.leaving += f.dt;
        A.moving = true;
        if (A.leaving > 0.13f || A.jump) { A.shown = v.page; A.leaving = 0; A.age = 0; A.hot.clear(); wantFocus = true; }
    } else {
        A.leaving = 0;
        A.age += f.dt;
        if (A.age < 0.8f) A.moving = true;
    }
    if (A.jump) A.age = 10;
    C.live = A.shown == v.page && A.age > 0.12f;
    C.wantFocus = wantFocus;

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(f.w, f.h));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleColor(ImGuiCol_NavCursor, 0);
    ImGui::Begin("launcher", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse);
    C.dl = ImGui::GetWindowDrawList();
    background();
    sparks(A.column);
    ImGui::PushID((int)A.shown);
    switch (A.shown) {
    case Page::Setup: setup(); break;
    case Page::Install: install(); break;
    case Page::Home: home(); break;
    case Page::Settings: settings(); break;
    case Page::Problem: problemScreen(); break;
    case Page::Quit: quitScreen(); break;
    }
    ImGui::PopID();
    windowButtons();
    wantFocus = C.wantFocus;

    // Dear ImGui ignores the first Enter, Space or A after the mouse was used or
    // a screen appeared, and only shows the focus. Here it presses at once.
    auto& g = *GImGui;
    if (C.live && !g.NavCursorVisible && g.NavId && !g.ActiveId &&
        (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false) ||
         ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false))) {
        ImGui::SetNavCursorVisible(true);
        ImGui::ActivateItemByID(g.NavId);
    }

    // Escape or B goes back.
    if (C.live && !a.go && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))) {
        const bool installed = v.status.installed();
        if (A.shown == Page::Settings || ((A.shown == Page::Problem || A.shown == Page::Setup) && installed)) a.go = Page::Home;
        else if (A.shown == Page::Quit) a.go = Page::Install;
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
    A.jump = false;
    return C.scene;
}

} // namespace ui
