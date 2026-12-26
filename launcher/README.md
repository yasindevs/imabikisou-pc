# Imabikisō Enhanced Edition: launcher

Fan-made and unofficial.

`ImabikisoLauncher.exe` prepares and starts the native port from **your own**
copy of the game (PS3, BLJM60042). The player needs one thing: their decrypted
disc image. This repository contains no game data.

## What it does

1. **Your disc**: drop your decrypted disc image (`.iso`) on the window or on
   the program, choose it, or leave it next to the launcher. It is recognised
   at once and checked (`imbk verify`).
2. **Decryption**: `EBOOT.BIN` is decrypted once with RPCS3. The launcher
   downloads one pinned official build from
   [RPCS3's releases](https://github.com/RPCS3/rpcs3-binaries-win/releases)
   over https (39 MB, said on the screen), checks its SHA-256, unpacks its
   program and libraries into `data/.imbk-tmp`, runs `rpcs3.exe --decrypt`,
   and deletes it. No firmware is needed. A player without internet can choose
   their own `rpcs3.exe` or an already decrypted `EBOOT.ELF`. The result must
   match the supported SHA-256. No key and no decryption code are in this
   project.
3. **Copy**: `imbk unpack` extracts the disc (9.6 GB) into the data folder.
   Everything that can need the player's attention comes before this step.
4. **Language**: English or French fan translation, or the Japanese original.
   A translation builds a view of
   the extracted disc where only the main script archive is patched (folder
   junctions and hard links, nothing copied; needs NTFS), and patches the menu
   labels of the program from `lang/<language>/menu.tsv` (offsets only, no
   original text). `ui.tsv`, if present, holds the labels too long for the
   program; the port swaps them in when they are drawn. In `story.tsv` the keys
   `<scene>@title` are the scene titles shown in the history. Switching takes about a second. `movies.tsv`, if present, is
   copied into that view as `imbk-movies.tsv`: the port shows it as subtitles in
   the videos. It never goes into the extracted disc, so the Japanese version
   stays without subtitles. Files in `files/`, if any, replace the
   entries of the same name in the patched archive (menu pictures, flowchart
   titles, recaps). They hold game art: they are in the download, never in this
   repository.
5. **Play** starts `game/ImabikisoPC.exe`. Each language has its own saves
   under `profiles/<language>/gamedata`: 16 slots, with the previous version of
   each kept beside it in a folder named `.old-...`.

## Updates

At the start (Settings, General turns it off), or from Settings, Installation,
the launcher asks GitHub for the list of releases and offers a later one than
its own. Nothing is fetched before the player clicks. Then it downloads
`Imabikiso-Enhanced-Edition.zip` of that release, compares its SHA-256 with the
one GitHub gives, and puts the files in place of the old ones: programs and
translations, never `data`, `profiles`, `logs` or the settings. What is replaced
waits in `.update`; if a file cannot be replaced, or the PC stops halfway, the
old version comes back. The launcher then starts again, and the translation is
prepared again when the game is started.

For a release to be offered, its tag must be `beta-N`, `vX.Y`, `vX.Y.Z` or
`vX.Y-beta.N`, and `LAUNCHER_RELEASE` in `resource.h` must have been set to that
tag before the package was built. Someone with a final version is not offered
betas.

To try it out, configure with `-DLAUNCHER_RELEASE=beta-0`: that launcher takes
the published release for a newer one. `ImabikisoLauncher.exe --update` does the
same without a window. Work on a copy: it replaces the files beside it.

## Settings and controls

Interface in English and French (follows Windows, can be changed), with mouse,
keyboard (arrows, Enter, Esc) or an XInput controller (A selects, B goes back,
LB and RB change the settings tab).

The launcher and game share `game.ini` across languages. The launcher passes
its full path in `IMBK_SETTINGS`, checks for changes once a second and reloads
when the game exits. Both programs update only the options changed. The game
handles full screen, chooses a size that fits and remembers the window position.

- **Picture and sound** offers windowed or full screen, 1280x720, 1600x900 or
  1920x1080, vertical sync, volume from 0 to 100 in steps of 10, mute and
  video subtitles (translated versions only).
- **General** includes Discord Rich Presence (on by default). Your profile shows
  that you are playing without revealing story details. The launcher language
  and the search for updates are set separately here and stay in `launcher.ini`.
- **Controls** lets you confirm with Cross / A or Circle / B. In the game,
  left-click to confirm or advance a line and right-click to go back or open
  the story menu. Scroll to move in menus. Scroll up during the story to
  review earlier text. F11 or Alt+Enter toggles full screen.

On first use without `game.ini`, the launcher moves existing full screen,
vertical sync, mute, subtitle and confirm settings from `launcher.ini`.
An existing `game.ini` takes precedence.

For scripts and testing, the same settings apply without a launcher window.

```bat
ImabikisoLauncher.exe --install > install.log
ImabikisoLauncher.exe --play
ImabikisoLauncher.exe --update
```

## What is checked before anything is copied

| Check | How |
|---|---|
| Launcher opened from inside its zip | it runs from the temporary folder |
| Windows 10 1903 or later | `RtlGetVersion` (UTF-8 file names need it) |
| Processor with AVX2, FMA, BMI | `cpuid`: the game is compiled with `/arch:AVX2` |
| DirectX 12 card, feature level 11_0 | the same request as the game's; the software renderer is refused |
| Visual C++ runtime and Vulkan, for RPCS3 | files in System32: RPCS3 refuses copies next to it |
| Right disc, right version, decrypted | `PARAM.SFO`, `imbk verify` |
| 10.1 GB free, NTFS | the drive of the data folder; hard links and junctions |

Each has its own sentence, with what to do about it, in `text.cpp`.

The data folder is `data` next to the launcher. If that place has too little
room, is not NTFS, cannot be written or is inside OneDrive, the first choice is
`Games\Imabikiso` on the drive of Windows, or else on the one with the most room.

## Installation details

- **Interruptions**: every file is written as `<name>.part`, flushed, then
  renamed. A pause, a crash or a power cut costs at most the file being copied;
  the next run continues with it.
- **Disk space** is checked before copying, counting what is already there.
- **`data/install.ini`** records what was prepared, from what, and by which
  version of each step. After an update of the launcher or of the translation,
  only the steps that differ run again: a new translation takes a second and
  does not need the disc image. Raise `kDiscVersion` or `kViewVersion` in
  `installer.cpp` when a step starts producing something different.
- **`data/disc.files`** lists the extracted files with size and CRC32.
  Settings > Installation > Check the files compares everything and replaces
  what is damaged.
  A check that was paused is remembered: it leaves the game playable, and an
  installation that has to repair something runs the whole check again.
- An installation made by a launcher without manifest is taken over if it has
  exactly the files of the supported disc (names and sizes).
- The data folder must be empty or recognisably an earlier installation. The
  launcher refuses any other folder, and refuses links in place of the folders
  it deletes and rebuilds (`data/lang`, `data/.imbk-tmp`).
- Before each start the English view is checked: folders still point into the
  extracted disc, files are still the disc's own, the patched archive has its
  checksum. If not, it is rebuilt, which takes a second.
- One launcher at a time can work on a data folder (`data/.imbk-lock`). The
  game inherits that lock, so it holds even if the launcher is ended first.
- Closing the launcher while the game runs only hides it: it leaves with the
  game, and starting it again shows it. When the game's window is closed and its
  process goes on regardless, the launcher ends it.

## Folder layout

```
ImabikisoLauncher.exe
imbk.exe
game/ImabikisoPC.exe        the port, with its DLLs (built separately)
lang/en/story.tsv           English script (from translations/en)
lang/en/menu.tsv            English menu labels
lang/en/movies.tsv          English video subtitles (optional)
lang/en/files/              translated files of the game's archive (in the download only)
lang/fr/                    the same in French, and ui.tsv (long labels)
licences/
launcher.ini                launcher paths, languages and window (created)
game.ini                    shared game options (created on change)
data/                       extracted disc, decrypted program, languages (created)
profiles/<language>/        language-specific saves (created)
logs/                       install.log, and the game's output of the last run (created)
```

`lang/en/story.tsv` is `translations/en/story.tsv`, produced by
`tools/export_translation.py --wrap ... --layout ...` (see
[translations/README.md](../translations/README.md)).

## Source

| File | Contents |
|---|---|
| `installer.*` | Settings, manifest, install steps, game process. No interface code. |
| `download.*` | The pinned RPCS3 build and the https download (WinHTTP). |
| `sevenzip.*` | Reads the .7z it comes in (LZMA, LZMA2, BCJ2). Windows 10 cannot. |
| `system.*` | Windows version, processor, graphics card. |
| `ui.*` | Screens and controls. They read a `View` and fill `Actions`, nothing else. |
| `text.*` | Every sentence, in English and French, and one explanation per error. |
| `scene.hlsl.inc` | The background: one pixel shader for paper, burns and the main button. |
| `gfx.*` | Direct3D 11, noise texture, image decoding, PNG capture. |
| `main.cpp` | Window, input, dialogs, headless modes. |

The background is one image: a sheet of paper, burnt away where the menus are.
The sheet shows the disc's own artwork (`PIC1.PNG`, `PIC0.PNG`), read at run
time from the user's image or installed disc; nothing of it is in this
repository. Until the game is installed a blank sheet covers it, and the hole
burning in that sheet is the progress of the installation.

To look at every screen without installing anything (the second argument, an
image or extracted disc, is optional and provides the artwork):

```bat
ImabikisoLauncher.exe --capture C:\temp\screens "D:\Imabikisou.iso"
```

These pictures contain the game's artwork: do not commit them.

## Build and package

Part of the top-level CMake project on Windows (target `ImabikisoLauncher`).
UI library: [Dear ImGui](https://github.com/ocornut/imgui) 1.91.9 (MIT) on
Direct3D 11, in `third_party/imgui`. Font: EB Garamond (SIL OFL), embedded.
The static C runtime is used, so no Visual C++ redistributable is needed for
the launcher and `imbk.exe`.

```bat
cmake -B build -DIMBK_PACKAGE_GAME=<ImabikisoPC.exe> -DIMBK_PACKAGE_TRANSLATION=<lang\en>
cmake --build build --target launcher_package
```

assembles `build/dist/Imabikiso Enhanced Edition` and
`Imabikiso-Enhanced-Edition.zip`, complete: launcher, `imbk.exe`, game program,
translations and licences. The game program and the finished
translation are built elsewhere and are not in this repository.
`cmake/package_launcher.cmake` works from an exact list of files in a new
folder. Anything else, any link, a known game file signature outside the four
listed pictures, Japanese text in a translation or a folder name of the PC it
was made on stops it. It cannot tell where the bytes of a program come from.
