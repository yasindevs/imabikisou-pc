"""Shared helpers for the script translation tools.

Everything these tools read or write beside this folder is extracted from the user's own disc and stays in a
private, git-ignored work folder (default: out/translation-en).
"""
import json
import re
from pathlib import Path

ENGINE_TAG = re.compile(r'<(?!name:|ruby:)[0-9A-Fa-f]{2}(?::[0-9A-Fa-f]*)?>')
NAME_TAG = re.compile(r'<name:([0-9A-Fa-f]{2})>')
RUBY_TAG = re.compile(r'<ruby:[^>]*>')
ANY_TAG = re.compile(r'<(?:name|ruby):[^>]*>|<[0-9A-Fa-f]{2}(?::[0-9A-Fa-f]*)?>')
CHOICE_OPTION = re.compile(r'_SEL_[0-9]{2}[A-Z]_[0-9]{4}_[0-9]{2}#')
JAPANESE = re.compile('[\u3000-\u30ff\u3400-\u9fff\uff00-\uffef]')
LEADING_TAG = re.compile(r'(?:\\n)*<([0-9A-Fa-f]{2})[:>]')
NBSP = '\u00a0'
# What the port draws beside ASCII (font_latin.h): accented Latin letters, guillemets, inverted marks, joined letters.
ACCENTED = {NBSP, *'\u00ab\u00bb\u00bf\u00a1'} | {chr(c) for c in range(0xC0, 0x17F) if c not in (0xD7, 0xF7)}
target = {'language': 'English', 'folder': 'en', 'accents': False}   # target.json of the work folder


def read_tsv(path):
    """Ordered list of (id, text) pairs; blank lines and # comments are skipped."""
    out = []
    for line in Path(path).read_text(encoding='utf-8-sig').splitlines():
        if not line.strip() or line.startswith('#'):
            continue
        key, sep, text = line.partition('\t')
        if sep:
            out.append((key.strip(), text))
    return out


def write_tsv(path, pairs):
    Path(path).write_text(''.join(f'{k}\t{v}\n' for k, v in pairs), encoding='utf-8', newline='\n')


class Work:
    """The private work folder."""

    def __init__(self, root, lines):
        self.root = Path(root)
        self.batches = self.root / 'batches'
        if (self.root / 'target.json').exists():
            target.update(json.loads((self.root / 'target.json').read_text(encoding='utf-8')))
        self.en = self.root / target['folder']
        self.state_path = self.root / 'state.json'
        self.source = read_tsv(lines)
        layout = read_tsv(self.root / 'layout.tsv')
        self.layout = {k: v.split('\t')[0] for k, v in layout}
        # lines a script instruction places on screen: id -> x in pixels
        self.positions = {k: int(v.split('\t')[1]) for k, v in layout if '\t' in v}

    def state(self):
        return json.loads(self.state_path.read_text(encoding='utf-8'))

    def save_state(self, state):
        tmp = self.state_path.with_suffix('.tmp')
        tmp.write_text(json.dumps(state, indent=1), encoding='utf-8')
        tmp.replace(self.state_path)

    def batch_range(self, batch):
        ids = [k for k, _ in self.source]
        return self.source[ids.index(batch['first']):ids.index(batch['last']) + 1]

    def translated(self):
        """Every translated line found in en/, later files (fixes) winning. Returns {id: text}."""
        done = {}
        for path in sorted(self.en.glob('*.tsv')):
            done.update(read_tsv(path))
        return done


def add_args(parser):
    parser.add_argument('--work', default='out/translation-en', help='private work folder')
    parser.add_argument('--lines', default='out/st_lines.tsv', help='output of `imbk sns text`')


def leading_tag(text):
    m = LEADING_TAG.match(text)
    return m[1].upper() if m else None


def line_problems(source, english):
    """Problems of one translated line that do not depend on its neighbours."""
    problems = []
    if not english.strip():
        return ['empty']
    if sorted(ENGINE_TAG.findall(source)) != sorted(ENGINE_TAG.findall(english)):
        problems.append('engine tags differ')
    if sorted(NAME_TAG.findall(source)) != sorted(NAME_TAG.findall(english)):
        problems.append('name tags differ')
    if '<ruby:' in english:
        problems.append('ruby tag left')
    # An instruction before the first character is not part of the line any more once patched. Only the drawn
    # dash <3F> counts as a character.
    if leading_tag(english) not in (None, '3F', leading_tag(source)):
        problems.append('engine tag at line start')
    if source.startswith('\\n') != english.startswith('\\n') or source.count('\\n') != english.count('\\n'):
        problems.append('newline differs')
    bare = ENGINE_TAG.sub('', NAME_TAG.sub('N', english)).replace('\\n', '')
    bad = sorted({c for c in bare if not (' ' <= c <= '~' or target['accents'] and c in ACCENTED)})
    if bad:
        problems.append('character not allowed ' + ' '.join(f'U+{ord(c):04X}' for c in bad))
    if re.search(r'[<>\\\t{}|^`~]', bare):
        problems.append('stray markup character')
    if target['language'] == 'French' and '"' in bare:
        problems.append('straight double quote')
    if bare != bare.strip() and not english.startswith('\\n'):
        problems.append('leading or trailing space')
    return problems


def tidy(source, english):
    """Mechanical repairs that never change meaning."""
    for a, b in (('\u2026', '...'), ('\u2018', "'"), ('\u2019', "'"), ('\u201c', '"'), ('\u201d', '"'),
                 ('\u2014', ' - '), ('\u2015', ' - '), ('\u2013', '-'), ('\u3000', ' '), ('\u4edd', ' '),
                 ('\uff1f', '?'), ('\uff01', '!'), ('\u202f', ' '), ('\u00a0', ' ')):
        english = english.replace(a, b)
    english = RUBY_TAG.sub('', english)
    english = re.sub(r'(?<=\S)  +', ' ', english).strip()
    if source.startswith('\\n'):
        rest = english[2:] if english.startswith('\\n') else english
        english = '\\n' + rest.lstrip()
    elif english.startswith('\\n'):
        english = english[2:].lstrip()
    return french_spaces(english) if target['language'] == 'French' else english


def french_spaces(text):
    """Unbreakable spaces before ? ! ; : and inside guillemets. Tags are left alone."""
    out = []
    for part in re.split(r'(<[^>]*>)', text):
        if not part.startswith('<'):
            part = re.sub(r'\u00ab ?', '\u00ab' + NBSP, part)
            part = re.sub(r' ?\u00bb', NBSP + '\u00bb', part)
            part = re.sub(r'(?<=[^\W_]) ?(?=[?!;])|(?<=[)\].\'\u00bb]) ?(?=[?!;])| (?=[?!;:])', NBSP, part)
        out.append(part)
    return ''.join(out)
