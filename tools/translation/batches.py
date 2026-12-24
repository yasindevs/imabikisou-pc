#!/usr/bin/env python3
"""Cut the exported script into translation batches that start on a new page, and create the state file.

A batch file holds a few lines of preceding context, then the lines to translate, each as
`<flag>\\t<id>\\t<source>` where flag is P (new page), L (new line) or C (continues the previous text).
"""
import argparse

from common import Work, add_args

p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
add_args(p)
p.add_argument('--size', type=int, default=300, help='lines per batch (a batch ends at the next new page)')
p.add_argument('--context', type=int, default=12, help='preceding lines shown for context')
a = p.parse_args()
work = Work(a.work, a.lines)
if work.state_path.exists():
    p.error(f'{work.state_path} already exists; delete it to cut the script again')
work.batches.mkdir(parents=True, exist_ok=True)
work.en.mkdir(parents=True, exist_ok=True)

flag = {'page': 'P', 'line': 'L', 'cont': 'C'}
starts = [0]
for i, (key, _) in enumerate(work.source):
    if i - starts[-1] >= a.size and work.layout.get(key) == 'page':
        starts.append(i)
if len(starts) > 1 and len(work.source) - starts[-1] < a.size // 3:
    starts.pop()
state = {'batches': []}
for n, start in enumerate(starts):
    end = starts[n + 1] if n + 1 < len(starts) else len(work.source)
    name = f'b{n + 1:04d}'
    text = ['## CONTEXT (translated in another batch: do NOT output these)']
    text += [f'{flag[work.layout[k]]}\t{k}\t{t}' for k, t in work.source[max(0, start - a.context):start]]
    text.append('## TRANSLATE (output every one of these)')
    text += [f'{flag[work.layout[k]]}\t{k}\t{t}' for k, t in work.source[start:end]]
    (work.batches / f'{name}.src').write_text('\n'.join(text) + '\n', encoding='utf-8')
    state['batches'].append({'name': name, 'first': work.source[start][0], 'last': work.source[end - 1][0],
                             'count': end - start, 'status': 'todo', 'by': None, 'reviewed': False})
work.save_state(state)
print(f'{len(starts)} batches, {len(work.source)} lines')
