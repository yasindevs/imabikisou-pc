<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/logo-horizontal-on-dark.png">
  <img src="docs/assets/logo-horizontal-on-light.png" alt="Imabikisō Enhanced Edition" width="560">
</picture>

**A fan-made PC edition of a Japanese horror visual novel, in English.**

Windows · Bring your own disc · Unofficial · Estimated progress: 72% · Download: coming

[What's new](#whats-new-in-this-version) · [What you need](#what-you-need) · [Progress](#where-it-stands) · [Roadmap](docs/roadmap.md)

</div>

![Title screen with the Enhanced Edition mention](docs/screenshots/01-title.png)

*Imabikisō* (忌火起草) is a sound novel by Chunsoft, released on PlayStation 3 and never published in English. This project turns the PS3 disc you own into a PC game, with an English translation, modern controls and its own launcher.

It is made by fans. It is not an official release, a remaster or a remake: the story, artwork, voices and music are the original ones.

## What it adds

- **English text.** The whole story script, the menus, the flowchart, the recaps, and subtitles for videos. Lines that the original only speaks aloud are also written on screen, in step with the voice.
- **Japanese stays available.** Pick the language in the launcher. Each one keeps its own saves.
- **Your controls.** PlayStation 5 and Xbox controllers, keyboard, or mouse alone. The button pictures follow the device in your hands, and you choose which button confirms.
- **PC options inside the game.** Full screen, window size, vertical sync, volume, subtitles, Discord status.
- **A launcher.** It checks your disc image, prepares everything once, then it is just Play. In English and French.

| An early scene | The game's settings |
|:---:|:---:|
| ![An early scene in English](docs/screenshots/02-early-scene.png) | ![The settings page in English](docs/screenshots/03-settings.png) |
| **PC options** | **The launcher** |
| ![The PC options page](docs/screenshots/04-pc-options.png) | ![The launcher](docs/screenshots/05-launcher.png) |

## What's new in this version

*25 December 2026.* The previous version of this page, in October, showed a prototype that reached the first classroom. It has since become the Enhanced Edition:

| | October prototype | Now |
|---|---|---|
| **English story** | 33 lines out of 19,018 | All 19,018, as an AI draft |
| **Menus and videos** | 27 labels | Menus, flowchart and recaps in English, subtitles on the videos |
| **Voice-only lines** | Heard, never written | Written on screen, in step with the voice |
| **Controls** | Keyboard and basic controller support | PlayStation 5 and Xbox controllers, keyboard, mouse |
| **PC options** | None | Full screen, window size, vertical sync, volume, subtitles, Discord status |
| **Setting it up** | Your disc image, plus RPCS3 to find yourself | Your disc image: the launcher fetches the rest |
| **Opening video** | Picture up to 8 seconds behind the sound | Picture and sound in step |
| **Freezes** | The game could stop for good when the PC was very busy | Cause found and fixed |

## What you need

- Your own copy of the Japanese PS3 game (**BLJM60042**, version 01.00) as a decrypted disc image. No game file is offered here, so please don't ask for one.
- An internet connection for the first setup: the launcher downloads the free emulator [RPCS3](https://rpcs3.net/), uses it once to prepare the game program, then deletes it. That step needs the Microsoft Visual C++ runtime, which many PCs already have; the launcher tells you if it is missing.
- Windows 10 or 11, 64-bit.
- A processor with AVX2 and a graphics card that supports DirectX 12.
- About 10 GB free on an NTFS drive, besides the disc image itself.

**There is no download yet: it is coming.** This page will link to it when it is ready.

## Where it stands

![Estimated overall progress: 72%, up from 51% in October. Starting and running 95%, picture and smoothness 85%, controls, saving and loading 85%, sound 75%, videos 85%, testing the whole game 15%, English story first draft 100%.](docs/assets/progress-2026-12-25.png)

The game runs, and it is still being tested. These figures are our own estimates, made the same way as in October: [how they are worked out](docs/roadmap.md#how-the-percentages-work).

- **Translation:** all 19,018 entries of the story script have an English draft. It was made by AI, and no person has read it all through. Expect odd phrasing and mistakes.
- **Tested:** the opening, some scenes, choices, menus, saving and loading. **The game has not been played from start to end**, so later chapters may still freeze or show something wrong.
- **Known flaws:** the opening video skips a few frames, there are rare tiny gaps in the sound, and long flowchart titles are cut short.
- **Picture:** the original 1280 × 720, scaled to your screen. Only the menu pictures that held Japanese words were redrawn, in English; nothing is upscaled.
- **Not tried yet:** other PCs than the developer's, and an Xbox controller by hand (a PlayStation 5 controller was used, over Bluetooth).

The [roadmap](docs/roadmap.md) lists what comes next.

## How it is made

The PS3 program is translated ahead of time into a Windows program, a method called static recompilation, with [ps3recomp](https://github.com/sp00nznet/ps3recomp). The original game logic runs as it is. Around it, this project adds its own code for videos, English text layout, controls, the options page and the launcher.

This is a human-directed project built with a lot of help from AI: **Claude** (Anthropic) and **Codex** (OpenAI) for code, reverse engineering and testing, and AI models for the English translation. Neither company endorses it.

<details>
<summary><b>For developers</b></summary>

| Folder | Contents |
|---|---|
| [`src/`](src/) | `imbk`, a command-line tool that reads the disc's archives and scripts and applies a translation |
| [`native/`](native/) | The code around the recompiled game, and how to build it |
| [`launcher/`](launcher/) | The Windows launcher |
| [`patches/ps3recomp/`](patches/ps3recomp/) | Our changes to ps3recomp, against a pinned version |
| [`translations/`](translations/) | An early sample of the English text, and the workflow |
| [`docs/`](docs/) | Notes on the game's file formats |

The code here is behind the version described above: the newest work has not been published yet. The recompiled game code is never included.

Build the tools with CMake 3.20+, a C++20 compiler and Ninja:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

For the game itself, see [native/README.md](native/README.md).

</details>

## Helping

Bug reports and corrections to the English text are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md).

**Want to make your own translation?** The tools here export the Japanese story script from your own copy of the game and put your text back in: [how to do it](docs/patching.md). Accented letters do not show up in the game yet.

Please never upload game files, extracted text or generated game code.

## Credits

- **Chunsoft**, who made Imabikisō, and **SEGA**, who published it.
- **sp00nznet and the ps3recomp contributors**, for the tool that makes this possible.
- [pl_mpeg](https://github.com/phoboslab/pl_mpeg), [Dear ImGui](https://github.com/ocornut/imgui) and the EB Garamond typeface.

**Not affiliated with or endorsed by SEGA or Spike Chunsoft.** Imabikisō, its artwork and its logo belong to their owners; the screenshots only show the project at work. The project's own code is under the [MIT license](LICENSE), with [third-party notices](THIRD_PARTY_NOTICES.md).
