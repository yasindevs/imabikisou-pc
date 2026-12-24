# Imabikiso PC launcher

`ImabikisoLauncher.exe` prepares and starts the native port from **your own**
copy of the game (PS3, BLJM60042). It contains no game data.

## What it does

1. **Your disc**: choose your decrypted disc image (`.iso`), or drop it on the
   window. The launcher recognises it at once, checks the supported release
   (`imbk verify`) and extracts it (`imbk unpack`, about 9.6 GB) into the data
   folder.
2. **Decryption**: `EBOOT.BIN` is decrypted once with your own RPCS3
   (`rpcs3.exe --decrypt`), or you can give an already decrypted `EBOOT.ELF`.
   It must match the supported SHA-256.
3. **Language**: English draft or Japanese original. English builds a view of
   the extracted disc where only the main script archive is patched (folder
   junctions and hard links, nothing copied; needs NTFS), and patches the menu
   labels of the program from `lang/en/menu.tsv` (offsets only, no original
   text). Switching takes about a second. `lang/en/movies.tsv`, if present, is
   copied into that view as `imbk-movies.tsv`: the port shows it as subtitles in
   the videos. It never goes into the extracted disc, so the Japanese version
   stays without subtitles.
4. **Play**: starts `game/ImabikisoPC.exe` with the settings (full screen,
   vertical sync, sound, video subtitles). Each language has its own profile folder, so saves
   stay separate: `profiles/<language>/gamedata`.

Interface in English and French (follows Windows, can be changed), with mouse,
keyboard (arrows, Enter, Esc) or an XInput controller (A selects, B goes back,
LB and RB change the settings tab).

Without a window, for scripts and testing (uses `launcher.ini`):

```bat
ImabikisoLauncher.exe --install > install.log
ImabikisoLauncher.exe --play
```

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
- Full screen is applied from outside to the runtime's window, found by its
  class name (`ps3recomp...`): if the runtime renames it, change `FullScreen`
  in `installer.cpp` too.

## Folder layout

```
ImabikisoLauncher.exe
imbk.exe
game/ImabikisoPC.exe        the port, with its DLLs (built separately)
lang/en/story.tsv           English script (from translations/en)
lang/en/menu.tsv            English menu labels
lang/en/movies.tsv          English video subtitles (optional)
licences/
launcher.ini                settings (created)
data/                       extracted disc, decrypted program, languages (created)
profiles/<language>/        saves and game settings (created)
logs/                       install.log, and the game's output of the last run (created)
```

`lang/en/story.tsv` is `translations/en/story.tsv`, produced by
`tools/export_translation.py --wrap ... --layout ...` (see
[translations/README.md](../translations/README.md)).

## Source

| File | Contents |
|---|---|
| `installer.*` | Settings, manifest, install steps, game process. No interface code. |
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
cmake --build build --target launcher_package
```

assembles `build/dist/ImabikisoPC` and a zip with the launcher, `imbk.exe`, the
translation and the licences. `cmake/package_launcher.cmake` works from a list
of allowed files in a new folder: anything else, any link, a known game file
signature or Japanese text in a translation stops it. It cannot tell where the
bytes of a program come from. The port itself is not included.
