#!/usr/bin/env python3
"""Make a throw-away disc folder carrying a translation, to check it in the game.

Every file of an unpacked disc is hard-linked, except the one archive `imbk patch`
rewrites, which is a real copy. No junctions: removing the folder can then never
reach into the source disc.

    testdisc.py --disc <unpacked disc> --out <new folder> --imbk imbk.exe \\
                --iso game.iso --lines story.en.game.tsv [--start LABEL]
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

PATCHED = Path('PS3_GAME/USRDIR/data/chunk/residentchunk.afs')


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    for name in ('disc', 'out', 'imbk', 'iso', 'lines'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--start', help='make New Game start at this label')
    args = parser.parse_args()

    source, out = args.disc.resolve(), args.out.resolve()
    if out == source or source in out.parents or out in source.parents:
        sys.exit('the output folder must be apart from the source disc')
    marker = out / '.imbk-test-disc'
    if out.exists() and any(out.iterdir()) and not marker.exists():
        sys.exit(f'{out} exists and was not made by this script')
    out.mkdir(parents=True, exist_ok=True)
    marker.touch()

    for folder, _, files in os.walk(source):
        relative = Path(folder).relative_to(source)
        (out / relative).mkdir(parents=True, exist_ok=True)
        for name in files:
            target = out / relative / name
            if target.exists():
                continue
            if relative / name == PATCHED:
                shutil.copy2(Path(folder) / name, target)
            else:
                os.link(Path(folder) / name, target)

    if os.path.samefile(source / PATCHED, out / PATCHED):
        sys.exit(f'{out / PATCHED} is the source file itself, not a copy')

    command = [str(args.imbk), 'patch', str(args.iso), str(args.lines), str(out)]
    if args.start:
        command += ['--start', args.start]
    sys.exit(subprocess.run(command).returncode)


if __name__ == '__main__':
    main()
