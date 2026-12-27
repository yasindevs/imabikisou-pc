# Roadmap

As of 27 December 2026, beta 5. No dates are promised.

## Done

- The game starts, plays its videos with sound in step, saves and loads.
- The whole story script (19,018 entries) has an English draft made by AI. Menus, flowchart titles, recaps and videos are covered too.
- The same in French, with accented letters.
- English text wraps between words, and voiced lines are shown.
- 16 save slots, automatic saves, and a question before a save is replaced.
- A first download, beta 1, then betas 2 and 3 with the choices that could block the game repaired.
- Updates from the launcher, in one click.
- PlayStation 5 and Xbox controllers, keyboard and mouse. Vibration since beta 5, not yet tried with a real controller.
- Going back to the title screen or quitting from the game's menu.
- One whole route played from the start to an ending, in French.
- Running on a second PC.
- PC options in the game, full screen, Discord status.
- A launcher that prepares the game from your own disc image, with nothing else to find.

## Next

- Your reports on the beta, above all from other PCs.
- Publishing the newest code around the game, which is ahead of this repository.

## Later

- Playing every route to the end, and fixing what turns up. So far one route has been played to an ending.
- Reading the English and French texts through and correcting them.
- Linux, most likely through Proton. Not tried yet.
- Buttons you can remap freely, and PlayStation 5 controllers in the launcher.
- The skipped frames in the opening video and the rare small gaps in the sound.

## How the percentages work

They are planning estimates, judged by hand from what has been tested. They are not a measure of how much of the story has been played, and not a release date. The weights are the same as in October, so the two totals can be compared.

| Area | October | Now | Weight | Why, and what is left |
|---|---:|---:|---:|---|
| Starting and running | 90% | 95% | 10% | Installs from nothing and runs as one Windows program. Two PCs tried so far. |
| Picture and smoothness | 75% | 85% | 20% | About 59 images per second in the scenes tested, 60 being the goal. One short pause on the very first start. Many effects not seen yet. |
| Controls, saving, loading | 65% | 90% | 10% | Controllers, keyboard, mouse, 16 slots and automatic saves tested. No free remapping, and the mouse cannot point in a few screens. |
| Sound | 55% | 75% | 15% | Crackling gone. A few gaps of 5 to 16 ms per minute remain. |
| Videos | 70% | 85% | 15% | In step with the sound, with subtitles. The opening skips a few frames. |
| Testing the whole game | 10% | 30% | 20% | One whole route played from the start to an ending, in French, with its choices and menus. An automatic run has shown about a third of the text. The other routes and endings have not been played. |
| English story, first draft | 0.17% | 100% | 10% | 19,018 of 19,018 entries drafted by AI. No person has read them all. |

The total is the weighted average, rounded: **51%** in October, **76%** now. To update it, edit [`progress.json`](progress.json) and this table, then run `python tools/render_progress.py` (needs Pillow). The chart carries its date in its name: update the link in the README and delete the old picture.
