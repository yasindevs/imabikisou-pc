#!/usr/bin/env python3
"""Merge the translated batches and prepare the file `imbk patch` reads.

Writes in the work folder:
  story.<folder>.tsv       every translated line in script order, name tags kept (the master copy);
  story.<folder>.game.tsv  the same with character names spelled out and lines laid out for the dialogue box.

The engine's <name:XX> inserts the Japanese name, so English text must carry the names itself. names.json in the
work folder maps the two hexadecimal digits to the English name.
"""
import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

from common import NAME_TAG, Work, add_args, target, write_tsv

p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
add_args(p)
p.add_argument('--no-pad', action='store_true', help='for the PC port, which breaks lines between words itself')
p.add_argument('--font', help='font_adv.log (default: in the work folder)')
a = p.parse_args()
work = Work(a.work, a.lines)
names = json.loads((work.root / 'names.json').read_text(encoding='utf-8'))
done = work.translated()
master = [(k, done[k]) for k, _ in work.source if k in done]
base = 'story.' + target['folder']
write_tsv(work.root / f'{base}.tsv', master)


def spell_names(text):
    """A name may be a description ("the old man"): capital at the start of a sentence, "de le" -> "du", "à le" -> "au" in French."""
    if target['folder'] == 'fr':
        text = re.sub(r'\b(de|à) (<name:(\w\w)>)', lambda m: {'de': 'du ', 'à': 'au '}[m[1]] + names[m[3].upper()][3:] if names[m[3].upper()].startswith('le ') else m[0], text)

    def name(m):
        n = names[m[1].upper()]
        before = re.sub(r'<[^>]*>|\\n', '', text[:m.start()]).rstrip(' "\'[(\u00ab\u00a0-')
        return n[0].upper() + n[1:] if not before or before[-1] in '.!?' else n
    return NAME_TAG.sub(name, text)


entries = {k: spell_names(t) for k, t in master}
json_path = work.root / f'{base}.json'
json_path.write_text(json.dumps(entries), encoding='utf-8')
exporter = Path(__file__).resolve().parents[1] / 'export_translation.py'
subprocess.run([sys.executable, str(exporter), str(json_path), str(work.root / f'{base}.game.tsv'),
                '--wrap', a.font or str(work.root / 'font_adv.log'), '--layout', str(work.root / 'layout.tsv')] +
               ['--no-pad'] * a.no_pad + ['--french'] * (target['language'] == 'French'),
               check=True)
print(f'{len(master)}/{len(work.source)} lines translated')
