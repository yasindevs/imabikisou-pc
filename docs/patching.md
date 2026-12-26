# Making your own translation

You can export the whole Japanese story script from **your own copy of the game**, translate it, and put your text
back in. The script itself is not in this repository. Please don't upload it, in full or in large parts: share your
translated lines with their IDs instead.

## Before you start

- **It covers the story only:** 19,018 lines, and the scene titles of the history (`<label>@title`). The menus, the flowchart titles and the video subtitles are handled
  separately, and there is no public tool for them yet.
- **Accented letters show up in the PC version since beta 1** (26 December 2026). The whole game is in French there: `é`, `à`, `ç`, `«`
  and the like. Letters used by other languages, such as `ł` or `ã`, have not been looked at again since the fix. In RPCS3
  they still leave a blank space.
- **The launcher only offers English, French and Japanese.** To see your own translation today, use RPCS3 as shown below.

## What you need

- The Japanese PS3 game (**BLJM60042**, version 01.00) as a decrypted disc image.
- `imbk`, the command-line tool of this repository. It needs CMake 3.20+, a C++20 compiler and Ninja:

  ```sh
  cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
  cmake --build build --target imbk
  ```

- [RPCS3](https://rpcs3.net) and about 10 GB of free space, to try the result.

## Steps

```sh
# 1. Copy the disc into a folder RPCS3 can start (about 9.6 GB, only once)
imbk unpack "Imabikisou (Japan).iso" out/disc

# 2. Export the lines, then edit a copy (you can keep only the lines you changed)
imbk sns text "Imabikisou (Japan).iso" out/lines.tsv

# 3. Put your translation into the folder (always starting from the original disc image)
imbk patch "Imabikisou (Japan).iso" out/my_translation.tsv out/disc

# 4. Start the game
rpcs3.exe "out/disc/PS3_GAME/USRDIR/EBOOT.BIN"
```

`imbk patch` only rewrites `out/disc/PS3_GAME/USRDIR/data/chunk/residentchunk.afs`. Your disc image is never changed.
To go back to the original text, run `imbk patch` again with an empty file.

## The translation file

A UTF-8 text file with one entry per line: `<id>`, a tab, then the text. Empty lines and lines starting with `#` are
ignored. Any line you leave out keeps its original text.

Inside the text:

| Written as | Effect |
|---|---|
| `\n` | New line (instruction `1A`). Keep it only at the start of an entry, where the original has it: in the middle of a sentence the game ignores it and glues the two words together |
| `\t`, `\\` | Tab, backslash |
| `<ruby:reading>` | Furigana, placed before the text it belongs to |
| `<name:00>` | Inserts the name of character number 00 (`00` is the hero) |
| `<XX>` / `<XX:hex>` | Any other instruction (pauses `<29:…>`, `<3F:…>`…): keep it exactly as it is |

A `<` that does not open a valid tag is written as it is.

## What `imbk patch` checks

Nothing is written **unless everything is consistent**:

- every ID exists;
- the changed script can be read back, and every label points to an instruction;
- every line reads back **exactly** as in your file. For example, a `<17>` tag (wait) added in the middle of a line
  would cut it in two and shift the IDs, so it is refused;
- the script still fits in the game's memory: 3,072,000 bytes at most (0x2EE000, from the game's loader). The original
  takes 2,416,367 bytes, which leaves about 640 KB.

These checks cannot tell whether a sentence is right, or whether it looks good on screen.

What happens inside: the changed lines are encoded again; the label targets, the sizes of the 60 files, the container's
directory and the pointers to the resource tables are recalculated; then the script is encrypted again and
`residentchunk.afs` is rebuilt with the same layout. Rebuilt without any change, it is identical to the original, byte
for byte.

## Layout tips

- The game cuts long lines by width, not between words. [`translations/README.md`](../translations/README.md) shows how
  to pad English lines so that words stay whole.
- In the film-like scenes, such as the prologue, each sentence has a fixed place on screen (instruction `12`: `u16 x,
  u16 y`, big-endian, before the `1F` block). A translation longer than the original wraps onto a second line and
  overlaps the next sentence. Keep these sentences short.
- Avoid full-width letters and digits (`ＡＢＣ ａｂｃ １２３`). In RPCS3 a line using them made the game much slower to
  start: about 95 seconds to reach the auto-save notice. The exact cause is not known.

## Starting at a given scene (for testing)

```sh
imbk patch "Imabikisou (Japan).iso" out/test.tsv out/disc --start S00A_0000_0000
```

New Game then jumps to the label you choose. The flags that the skipped scenes would have set are missing: this is
meant for checking text, not for playing. Run the command again without `--start` to get the normal start back.

How it works: the startup script (`TOP_0000_0100` in `scenario_top.xml`) prepares the settings, then jumps (`4A`) to
`S00A_0000_PROLOGUE_GOAROUND_CHK`. That part prepares the scene (`96`, `1E`, `4E`), then branches (`49`) either to
`S00A_0000_0000` (prologue skipped) or to `S00A_0000_PROLOGUE_0100` (prologue played). `--start` only redirects this
second branch, so the game still goes through its own preparation. An earlier attempt redirected the `4A` jump itself:
the scene started without that preparation, and the screen stayed black after the Sega logo.

## What has been tested

| Test | Result |
|---|---|
| Replaced text shows up, and the game goes on to the next scenes (RPCS3, 14 October 2026) | ✅ |
| English letters, digits and punctuation | ✅ |
| All 19,018 lines replaced by the English draft (PC version) | ✅ It loads; only some scenes have been looked at |
| Accented letters in the prologue (RPCS3) | ❌ Blank |
| French letters in the prologue, the text box and the menus (PC version, beta 1) | ✅ |
| Accented letters in the normal text box (RPCS3) | Not checked |

The other technical notes in this folder ([script format](sns-format.md), [instructions](opcodes.md)) are still in
French.
