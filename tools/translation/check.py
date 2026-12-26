#!/usr/bin/env python3
"""Check the translated script. Run build.py first: the layout checks read what it wrote.

Errors (exit status 1): unknown or repeated IDs, damaged tags, leftover Japanese, characters the dialogue font
cannot show (U+2605 is also a command to the engine), words the box would cut in two.
Warnings: missing IDs, pages taller than the box, glossary drift, placed (centred) lines too long for one row.

The glossary terms are a private file, terms.tsv in the work folder. One rule per line, tab separated:
    <text in the Japanese source> <TAB> <regular expression the English of that page must match>
    ! <TAB> <regular expression the English must never match>
The page, not the line, is compared, because one sentence is often split over several IDs.
"""
import argparse
import collections
import json
import math
import re
import sys
from pathlib import Path

from common import ACCENTED, ANY_TAG, CHOICE_OPTION, JAPANESE, NAME_TAG, Work, add_args, line_problems, read_tsv, target

DASH = re.compile(r'<3F:([0-9A-Fa-f]{2})[0-9A-Fa-f]*>')
TOKEN = re.compile(r'<[0-9A-Fa-f]{2}(?::[0-9A-Fa-f]*)?>|\\n|.')
ELLIPSIS = re.compile(r'\.\.\.[A-Za-z0-9\'"]')


def load_advances(path, scale):
    for line in path.read_text(encoding='utf-8', errors='replace').splitlines():
        m = re.search(r'\[font-adv\] slot=\d+ scale=([0-9.]+)(.*)', line)
        if m and abs(float(m[1]) - scale) < 0.01:
            return {chr(int(k, 16)): math.ceil(float(v))
                    for k, v in re.findall(r'([0-9A-F]{2}):([0-9.]+)', m[2])}
    sys.exit(f'no [font-adv] line with scale={scale} in {path}')


class Box:
    """Replays the engine's line breaking: a glyph that does not fit starts a new line, mid-word or not."""

    def __init__(self, advances, scale, width):
        self.adv, self.scale, self.width = advances, scale, width

    def walk(self, text, x, starts):
        """Returns (x after the text, lines added, words cut in two). starts: see word_starts()."""
        lines = 0
        cuts = []
        previous, glyph = ' ', 0
        for i, match in enumerate(TOKEN.finditer(text)):
            token = match[0]
            if token == '\\n':
                if i == 0:
                    x, lines = 0.0, lines + 1
                continue
            dash = DASH.fullmatch(token)
            if dash:
                w = int(dash[1], 16) * self.scale
            elif len(token) > 1:
                continue
            else:
                w = self.scale / 2 if token == ' ' else self.adv.get(token, self.scale)
            if x + w > self.width and x > 0:
                x, lines = 0.0, lines + 1
                if token != ' ' and glyph not in starts and previous != '-':
                    cuts.append(text[max(0, match.start() - 8):match.start() + 8])
            x += w
            previous = token if len(token) == 1 else 'x'
            glyph += previous != ' '
        return x, lines, cuts


def word_starts(text):
    """Which of the visible glyphs (spaces not counted) begin a word in the unpadded text."""
    starts, glyph, previous = set(), 0, ' '
    for match in TOKEN.finditer(text):
        token = match[0]
        if len(token) > 1 and not DASH.fullmatch(token):
            continue
        if token != ' ':
            if previous == ' ' and (token not in ',.;:!?)' or ELLIPSIS.match(text, match.start())):
                starts.add(glyph)
            glyph += 1
        previous = token if len(token) == 1 else 'x'
    return starts


def pages(source_ids, layout):
    """Group IDs as the screen shows them: a 'page' entry starts a new group. Menu items stand alone."""
    group = []
    for key in source_ids:
        if CHOICE_OPTION.search(key):
            yield [key]
            continue
        if layout.get(key) == 'page' and group:
            yield group
            group = []
        group.append(key)
    if group:
        yield group


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    add_args(parser)
    parser.add_argument('--font', help='font_adv.log (default: in the work folder)')
    parser.add_argument('--terms', help='glossary rules (default: terms.tsv in the work folder)')
    parser.add_argument('--scale', type=float, default=48.0)
    parser.add_argument('--line-width', type=float, default=1022.5)
    parser.add_argument('--box-left', type=float, default=128, help='screen x where the text box starts')
    parser.add_argument('--page-lines', type=int, default=10, help='lines the box can show')
    parser.add_argument('--report', help='write every finding here (default: check.txt in the work folder)')
    args = parser.parse_args()

    work = Work(args.work, args.lines)
    source = dict(work.source)
    errors, warnings = collections.defaultdict(list), collections.defaultdict(list)

    english = {}
    for path in sorted(work.en.glob('*.tsv')):
        seen = set()
        for key, text in read_tsv(path):
            if key not in source:
                errors['unknown ID'].append(f'{path.name} {key}')
            elif key in seen:
                errors['ID repeated in a file'].append(f'{path.name} {key}')
            seen.add(key)
            english[key] = text
    english = {k: english[k] for k, _ in work.source if k in english}

    font = args.font or work.root / 'font_adv.log'
    box = Box(load_advances(Path(font), args.scale), args.scale, args.line_width)

    for key, text in english.items():
        for problem in line_problems(source[key], text):
            errors[problem.split(' U+')[0]].append(f'{key}: {text}')
        bare = ANY_TAG.sub('', text).replace('\\n', '')
        if JAPANESE.search(bare):
            errors['leftover Japanese'].append(f'{key}: {text}')
        missing = sorted({c for c in bare if c not in box.adv and not (target['accents'] and c in ACCENTED)})
        if missing:
            errors['not in the font'].append(f'{key}: ' + ' '.join(f'U+{ord(c):04X}' for c in missing))
    for key in source:
        if key not in english:
            warnings['missing ID'].append(key)

    names = work.root / 'names.json'
    names = json.loads(names.read_text(encoding='utf-8')) if names.exists() else {}
    spelled = {k: NAME_TAG.sub(lambda m: names.get(m[1].upper(), m[0]), t) for k, t in english.items()}
    game_path = work.root / f"story.{target['folder']}.game.tsv"
    game = dict(read_tsv(game_path)) if game_path.exists() else {}
    if game.keys() != english.keys():
        errors['the game file is out of date (run build.py)'].append(str(game_path))
    for key, text in game.items():
        if NAME_TAG.search(text):
            errors['name tag left in the game file'].append(key)

    for page in pages([k for k, _ in work.source], work.layout):
        x, height = 0.0, 0
        complete = all(k in game for k in page)
        for key in page:
            if key not in game:
                x = 0.0
                continue
            placed = key in work.positions
            if placed:
                x = max(0.0, work.positions[key] - args.box_left)
                height += 1
            elif work.layout.get(key) != 'cont' or CHOICE_OPTION.search(key):
                x = 0.0
                height += 1
            x, added, cuts = box.walk(game[key], x, word_starts(spelled.get(key, game[key])))
            if placed and added:
                warnings['placed line wraps (shorten it)'].append(key)
            height += added
            for cut in cuts:
                errors['word cut by the box'].append(f'{key}: ...{cut}...')
        if complete and height > args.page_lines:
            warnings['page taller than the box'].append(f'{page[0]}: {height} lines')

    terms = Path(args.terms) if args.terms else work.root / 'terms.tsv'
    if terms.exists():
        rules, banned = [], []
        for term, pattern in read_tsv(terms):
            if term == '!':
                banned.append(re.compile(pattern))
            else:
                rules.append((term, re.compile(pattern, re.I)))
        for key, text in english.items():
            for pattern in banned:
                if pattern.search(text):
                    warnings['banned wording'].append(f'{key}: {text}')
        for page in pages([k for k, _ in work.source], work.layout):
            if not all(k in english for k in page):
                continue
            original = ''.join(ANY_TAG.sub('', source[k]) for k in page)
            translated = ' '.join(english[k] for k in page)
            for term, pattern in rules:
                if term in original and not pattern.search(translated):
                    warnings['glossary drift'].append(f'{page[0]}: {term} without /{pattern.pattern}/')

    report = Path(args.report) if args.report else work.root / 'check.txt'
    with report.open('w', encoding='utf-8') as out:
        for title, found in (('ERROR', errors), ('WARNING', warnings)):
            for kind, items in found.items():
                out.write(f'== {title}: {kind} ({len(items)})\n')
                out.writelines(item + '\n' for item in items)
    print(f'{len(english)}/{len(source)} lines translated')
    for title, found in (('error', errors), ('warning', warnings)):
        for kind, items in found.items():
            print(f'{title}: {kind}: {len(items)}')
    print('no errors' if not errors else f'{sum(map(len, errors.values()))} errors', f'- details in {report}')
    sys.exit(1 if errors else 0)


if __name__ == '__main__':
    main()
