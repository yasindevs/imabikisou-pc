"""Regenerate docs/assets/progress-<date>.png from docs/progress.json (needs Pillow).
The date is in the name so that browsers never show an older chart kept in their cache."""
from datetime import date
from pathlib import Path
import json
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
data = json.loads((ROOT / 'docs/progress.json').read_text(encoding='utf-8'))
streams = data['streams']
assert sum(s['weight'] for s in streams) == 100
day = lambda iso: f'{date.fromisoformat(iso).day} {date.fromisoformat(iso):%B %Y}'
score = lambda key: round(sum(s[key] * s['weight'] for s in streams) / 100)
now, before = score('percent'), score('previous')

FONTS = {'title': ['launcher/assets/fonts/EBGaramond-Medium.ttf', 'C:/Windows/Fonts/georgia.ttf', '/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf'],
         'text': ['C:/Windows/Fonts/segoeui.ttf', '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'],
         'bold': ['C:/Windows/Fonts/seguisb.ttf', '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf']}
def font(kind, size):
    for p in FONTS[kind]:
        if (ROOT / p).exists(): return ImageFont.truetype(str(ROOT / p), size)   # an absolute path replaces ROOT
    return ImageFont.load_default(size=size)

INK, SOFT, SURFACE, TRACK, EMBER, MARK = '#f2efe9', '#b4aea6', '#121110', '#2c2926', '#e8632b', '#f2efe9'
W, TOP, ROW = 1280, 236, 62
H = TOP + ROW * len(streams) + 84
K = 2                                            # drawn at twice the size, then reduced: smooth edges
img = Image.new('RGB', (W * K, H * K), SURFACE); d = ImageDraw.Draw(img)
def text(x, y, s, kind, size, fill, anchor='ls'): d.text((x * K, y * K), s, font=font(kind, size * K), fill=fill, anchor=anchor)
def box(x0, y0, x1, y1, fill, r=0): d.rounded_rectangle((x0 * K, y0 * K, x1 * K - 1, y1 * K - 1), radius=r * K, fill=fill)

text(56, 148, f'{now}%', 'title', 128, INK)
text(322, 96, 'Estimated overall progress', 'title', 40, INK)
text(322, 138, f'It was {before}% on {day(data['previous_update'])}. A planning estimate, not the share of the story', 'text', 23, SOFT)
text(322, 168, 'that has been played or a release forecast.', 'text', 23, SOFT)
X0, X1 = 430, 1130
for i, s in enumerate(streams):
    y = TOP + i * ROW + 18
    at = lambda p: X0 + (X1 - X0) * p / 100
    text(X0 - 24, y + 8, s['label'], 'text', 25, INK, 'rs')
    box(X0, y - 9, X1, y + 9, TRACK, 4)
    box(X0, y - 9, at(s['percent']), y + 9, EMBER, 4)
    x = max(at(s['previous']), X0 + 2)
    box(x - 4, y - 16, x + 4, y + 16, SURFACE, 3); box(x - 2, y - 15, x + 2, y + 15, MARK, 2)
    text(X1 + 24, y + 9, f"{s['percent']:.0f}%", 'bold', 26, INK)
y = H - 44
box(X0, y - 9, X0 + 34, y + 9, EMBER, 4); text(X0 + 46, y + 8, day(data['updated']), 'text', 22, SOFT)
box(X0 + 262, y - 15, X0 + 266, y + 15, MARK, 2); text(X0 + 280, y + 8, day(data['previous_update']), 'text', 22, SOFT)
out = ROOT / f"docs/assets/progress-{data['updated']}.png"; out.parent.mkdir(parents=True, exist_ok=True)
img.resize((W, H), Image.LANCZOS).save(out, optimize=True)
print(f'{out.name}: {before}% -> {now}%')
