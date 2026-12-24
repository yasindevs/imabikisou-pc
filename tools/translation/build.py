#!/usr/bin/env python3
"""Merge the translated batches and prepare the file `imbk patch` reads.

Writes in the work folder:
  story.en.tsv       every translated line in script order, name tags kept (the master copy);
  story.en.game.tsv  the same with character names spelled out and lines laid out for the dialogue box.

The engine's <name:XX> inserts the Japanese name, so English text must carry the names itself. names.json in the
work folder maps the two hexadecimal digits to the English name.
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path

from common import NAME_TAG, Work, add_args, write_tsv

p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
add_args(p)
p.add_argument('--font', help='font_adv.log (default: in the work folder)')
a = p.parse_args()
work = Work(a.work, a.lines)
names = json.loads((work.root / 'names.json').read_text(encoding='utf-8'))
done = work.translated()
master = [(k, done[k]) for k, _ in work.source if k in done]
write_tsv(work.root / 'story.en.tsv', master)
entries = {k: NAME_TAG.sub(lambda m: names[m[1].upper()], t) for k, t in master}
json_path = work.root / 'story.en.json'
json_path.write_text(json.dumps(entries), encoding='utf-8')
exporter = Path(__file__).resolve().parents[1] / 'export_translation.py'
subprocess.run([sys.executable, str(exporter), str(json_path), str(work.root / 'story.en.game.tsv'),
                '--wrap', a.font or str(work.root / 'font_adv.log'), '--layout', str(work.root / 'layout.tsv')],
               check=True)
print(f'{len(master)}/{len(work.source)} lines translated')
