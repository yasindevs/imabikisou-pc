#!/usr/bin/env python3
"""Validate a hand-translated batch file and record it (or a review) in the state file."""
import argparse

from common import Work, add_args, line_problems, read_tsv

p = argparse.ArgumentParser(description=__doc__)
add_args(p)
p.add_argument('batch')
p.add_argument('--by', default='claude')
p.add_argument('--reviewed', action='store_true', help='mark as reviewed instead of translated')
a = p.parse_args()
work = Work(a.work, a.lines)
state = work.state()
entry = next(b for b in state['batches'] if b['name'] == a.batch)
if a.reviewed:
    entry['reviewed'] = True
else:
    got = dict(read_tsv(work.en / f'{a.batch}.tsv'))
    lines = work.batch_range(entry)
    bad = [(k, ['missing'] if k not in got else line_problems(t, got[k])) for k, t in lines]
    bad = [(k, why) for k, why in bad if why]
    for k, why in bad[:40]:
        print(k, '; '.join(why))
    extra = set(got) - {k for k, _ in lines}
    print(f'{a.batch}: {len(lines) - len(bad)}/{len(lines)} clean, {len(extra)} unknown ids')
    entry.update(status='done' if not bad and not extra else 'partial', by=a.by, problems=len(bad))
work.save_state(state)
