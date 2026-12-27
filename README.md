<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/logo-horizontal-on-dark.png">
  <img src="docs/assets/logo-horizontal-on-light.png" alt="Imabikisō Enhanced Edition" width="560">
</picture>

**A fan-made PC edition of a Japanese horror visual novel, in English and French.**

Windows · Bring your own disc · Unofficial · Estimated progress: 76% · **[Download the beta](https://github.com/yassdevs/imabikisou-pc/releases/tag/beta-5)**

[What's new](#whats-new-in-this-version) · [What you need](#what-you-need) · [Progress](#where-it-stands) · [Roadmap](docs/roadmap.md) · [Discord](https://discord.gg/dMC5RDDbz4)

</div>

![Title screen with the Enhanced Edition mention](docs/screenshots/01-title.png)

*Imabikisō* (忌火起草) is a sound novel by Chunsoft, released on PlayStation 3 and never published outside Japan. This project turns the PS3 disc you own into a PC game, with English and French translations, modern controls and its own launcher.

It is made by fans. It is not an official release, a remaster or a remake: the story, artwork, voices and music are the original ones.

**It can be played from the opening to an ending.** One whole route has been finished on PC, in French. The story has several, and the others are being played now.

## What it adds

- **English text.** The whole story script, the menus, the flowchart, the recaps, and subtitles for videos. Lines that the original only speaks aloud are also written on screen, in step with the voice.
- **French text.** The same, in French.
- **Japanese stays available.** Pick the language in the launcher. Each one keeps its own saves.
- **Your controls.** PlayStation 5 and Xbox controllers, keyboard, or mouse alone. The button pictures follow the device in your hands, and you choose which button confirms.
- **Saving that can be trusted.** 16 slots, automatic saves, a question before a save is replaced, and a spare copy of the previous one.
- **PC options inside the game.** Full screen, window size, vertical sync, volume, subtitles, Discord status.
- **A launcher.** It checks your disc image, prepares everything once, then it is just Play. It also installs new versions, when you click. In English and French.

| An early scene | The game's settings |
|:---:|:---:|
| ![An early scene in English](docs/screenshots/02-early-scene.png) | ![The settings page in English](docs/screenshots/03-settings.png) |
| **PC options** | **The launcher** |
| ![The PC options page](docs/screenshots/04-pc-options.png) | ![The launcher](docs/screenshots/05-launcher.png) |

## What's new in this version

*Beta 5, 27 December 2026.*

- **Controller vibration.** The original game has about 200 of them, and a PlayStation 5 controller felt none in the PC version. They now go to PlayStation 5 controllers (cable or Bluetooth) and Xbox controllers, and you can turn them off in PC options. New, and not yet tried with a real controller in hand: tell us how it feels.
- **Quit from the menu.** The right-click menu has a Quit button: keep playing, go back to the title screen, or close the game. Escape asks the same question.
- **The question after an ending is readable.** Its answers were written over each other in French, and the mouse could not choose. It now asks where to resume, with short answers side by side.

*Beta 4, 26 December 2026.*

- **The project has a new address**, `github.com/yassdevs`. The launcher now finds updates by the project's number, so a change of name can no longer get in the way.

*Beta 3, the same day.*

- **You can go back up in the choices with hidden answers.** The original game only lets you go down, one answer after the other, and never back. Now you move freely with the keys, a controller or the mouse, read every answer, then take the red one.

*Beta 2, the same day.*

- **Choices with hidden answers are repaired.** In a few choices, only one answer can be read and the others are question marks. A mouse click did nothing there, the lines ran off the screen, and stray pieces of letters could cover the text: it was easy to get stuck.
- **Updates from the launcher.** It tells you when a new version is out and installs it with one click. Saves and settings stay. Coming from beta 1, download this one by hand a last time.

*Beta 1, the same day.* The October version of this page showed a prototype that reached the first classroom. It has since become the Enhanced Edition:

| | October prototype | Now |
|---|---|---|
| **English story** | 33 lines out of 19,018 | All 19,018, as an AI draft |
| **French story** | None | All 19,018, as an AI draft |
| **Menus and videos** | 27 labels | Menus, flowchart and recaps in English and French, subtitles on the videos |
| **Voice-only lines** | Heard, never written | Written on screen, in step with the voice |
| **Controls** | Keyboard and basic controller support | PlayStation 5 and Xbox controllers, keyboard, mouse |
| **Saving** | One slot, replaced without asking | 16 slots, automatic saves, a spare copy |
| **PC options** | None | Full screen, window size, vertical sync, volume, subtitles, Discord status |
| **Setting it up** | Your disc image, plus RPCS3 to find yourself | Your disc image: the launcher fetches the rest |
| **Opening video** | Picture up to 8 seconds behind the sound | Picture and sound in step |
| **Freezes** | The game could stop for good when the PC was very busy | Cause found and fixed |

## What you need

- Your own copy of the Japanese PS3 game (**BLJM60042**, version 01.00) as a decrypted disc image. It is not offered here, so please don't ask for one.
- An internet connection for the first setup: the launcher downloads the free emulator [RPCS3](https://rpcs3.net/), uses it once to prepare the game program, then deletes it. That step needs the Microsoft Visual C++ runtime, which many PCs already have; the launcher tells you if it is missing.
- Windows 10 or 11, 64-bit. Linux has not been tried.
- A processor with AVX2 and a graphics card that supports DirectX 12.
- About 10 GB free on an NTFS drive, besides the disc image itself.

## Download

**[Beta 5, 27 December 2026](https://github.com/yassdevs/imabikisou-pc/releases/tag/beta-5)**: `Imabikiso-Enhanced-Edition.zip`, 14 MB. It does nothing without your own disc image.

1. Extract the whole zip into a folder.
2. Start `ImabikisoLauncher.exe` and drop your `.iso` on its window.
3. Press Install, wait a few minutes, choose the language, press Play.

Already have beta 2, 3 or 4? Open the launcher and click the update line. From beta 1, extract the new zip over its folder: the saves stay, and only what changed is prepared again.

Windows may warn about an unknown publisher, because the programs are not signed. **This is a beta:** one route has been played from the start to an ending, the others have not, and we only know of two PCs it has run on. Please [tell us what goes wrong](https://github.com/yassdevs/imabikisou-pc/issues), or [ask for help on Discord](https://discord.gg/dMC5RDDbz4).

## Where it stands

![Estimated overall progress: 76%, up from 51% in October. Starting and running 95%, picture and smoothness 85%, controls, saving and loading 90%, sound 75%, videos 85%, testing the whole game 30%, English story first draft 100%.](docs/assets/progress-2026-12-26.png)

The game runs, and it is still being tested. These figures are our own estimates, made the same way as in October: [how they are worked out](docs/roadmap.md#how-the-percentages-work).

- **Translation:** all 19,018 entries of the story script have an English draft and a French one. Both were made by AI, and no person has read them all through. Expect odd phrasing and mistakes.
- **Tested:** one whole route, from the opening to an ending, in French, with its choices, menus, saving and loading. An automatic run has shown about a third of all the text without a crash since the last fix. **The other routes and endings have not been played yet**, so they may still freeze or show something wrong. The English version has only been played in part.
- **Known flaws:** the opening video skips a few frames, there are rare tiny gaps in the sound, and long flowchart titles are cut short.
- **Picture:** the original 1280 × 720, scaled to your screen. Only the menu pictures that held Japanese words were redrawn, in English and French; nothing is upscaled.
- **PCs:** it runs on the developer's and on a friend's. Reports from others are very welcome.
- **Not tried yet:** an Xbox controller by hand (a PlayStation 5 controller was used, over Bluetooth).

The [roadmap](docs/roadmap.md) lists what comes next.

## How it is made

The PS3 program is translated ahead of time into a Windows program, a method called static recompilation, with [ps3recomp](https://github.com/sp00nznet/ps3recomp). The original game logic runs as it is. Around it, this project adds its own code for videos, English text layout, controls, the options page and the launcher.

This is a human-directed project built with a lot of help from AI: **Claude** (Anthropic) and **Codex** (OpenAI) for code, reverse engineering and testing, and AI models for the translations. Neither company endorses it.

<details>
<summary><b>For developers</b></summary>

| Folder | Contents |
|---|---|
| [`src/`](src/) | `imbk`, a command-line tool that reads the disc's archives and scripts and applies a translation |
| [`native/`](native/) | The code around the recompiled game, and how to build it |
| [`launcher/`](launcher/) | The Windows launcher |
| [`patches/ps3recomp/`](patches/ps3recomp/) | Our changes to ps3recomp, against a pinned version |
| [`tools/translation/`](tools/translation/) | The scripts that translate and check the whole story, from your own disc |
| [`translations/`](translations/) | An early sample of the English text, and the workflow |
| [`docs/`](docs/) | Notes on the game's file formats |

The launcher, `imbk` and the translation tools are those of beta 5. The code around the game (`native/`, `patches/`) is still behind the beta: the newest work there has not been published yet. The recompiled game code is never included.

Build the tools with CMake 3.20+, a C++20 compiler and Ninja:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

For the game itself, see [native/README.md](native/README.md).

</details>

## Helping

Bug reports and corrections to the English and French texts are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md).

**Want to make your own translation?** The tools here export the Japanese story script from your own copy of the game and put your text back in: [how to do it](docs/patching.md). Accented letters show up since beta 1.

Please never upload game files, extracted text or generated game code.

## Credits

- **Chunsoft**, who made Imabikisō, and **SEGA**, who published it.
- **sp00nznet and the ps3recomp contributors**, for the tool that makes this possible.
- [pl_mpeg](https://github.com/phoboslab/pl_mpeg), [Dear ImGui](https://github.com/ocornut/imgui) and the EB Garamond typeface.

**Not affiliated with or endorsed by SEGA or Spike Chunsoft.** Imabikisō, its artwork and its logo belong to their owners; the screenshots only show the project at work. The project's own code is under the [MIT license](LICENSE), with [third-party notices](THIRD_PARTY_NOTICES.md).
