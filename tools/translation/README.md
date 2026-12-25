# Script translation tools

These tools translate the whole story script in batches. **Everything they read and write is extracted from your
own disc** and stays in a private, git-ignored work folder (`out/translation-en` by default). Only the tools are
part of this repository.

## Inputs

```sh
imbk sns text "Imabikisou (Japan).iso" out/st_lines.tsv                  # the Japanese lines
imbk sns layout "Imabikisou (Japan).iso" out/translation-en/layout.tsv   # page / line / cont of each line, x of placed ones
```

In the work folder you also provide:

| File | Content |
|---|---|
| `glossary.md` | style sheet given to the translator: characters, terms, conventions |
| `names.json` | English names for the `<name:XX>` tags, `{"00": "...", "01": "..."}` |
| `font_adv.log` | the `[font-adv] ... scale=48.00` line from a port run with `FONT_ADV_DUMP=1` |
| `terms.tsv` | optional glossary rules for the checker (format below) |

## Steps

```sh
python tools/translation/batches.py                      # cut the script into batches, create state.json
python tools/translation/run_codex.py --codex-home DIR   # translate with the Codex CLI, stops before the quota
python tools/translation/mark.py b0001 --by NAME         # record a batch written by hand into en/b0001.tsv
python tools/translation/run_codex.py --codex-home DIR --review   # second pass, corrections in en/r*.tsv
python tools/translation/harmonize.py                    # same English for repeated passages
python tools/translation/build.py                        # story.en.tsv and the wrapped story.en.game.tsv
python tools/translation/check.py                        # tags, IDs, font, box layout, glossary
python tools/translation/testdisc.py --disc out/disc --out out/translation-en/disc \
    --imbk imbk --iso "Imabikisou (Japan).iso" --lines out/translation-en/story.en.game.tsv [--start LABEL]
```

`batches.py`, `run_codex.py`, `mark.py`, `harmonize.py`, `build.py` and `check.py` take `--work` and `--lines`. Everything can be
stopped and resumed: `state.json` records which batch is done, by whom, and whether it was reviewed. Files in
`en/` are merged in name order, so a later file (`r0001.tsv`, `z-fixes.tsv`) overrides earlier lines.

Rules `check.py` enforces, learned from the game:

- every engine tag of the Japanese line is kept exactly; no tag before the first character unless the original
  has it (the patcher would detach it from the line), except the drawn dash `<3F:..>`;
- ASCII only: the dialogue font shows nothing else reliably, and U+2605 is a command to the engine;
- no word cut by the box. The engine breaks lines by glyph width, so `build.py` pads with spaces.

## terms.tsv

Tab separated. A rule is checked per page, since one sentence is often split over several IDs.

```
<text in the Japanese source>	<regular expression the English of that page must match>
!	<regular expression the English must never match>
```

## Interface texts

The labels, dialogs and titles built into the program are listed in `menu.tsv` (file offset, size, English). Check
one against your own decrypted `EBOOT.ELF`: room of each string, strings sharing their tail, nothing left behind.

```sh
python tools/translation/check_menu.py --elf EBOOT.ELF --menu menu.tsv
```
