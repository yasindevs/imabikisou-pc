#!/usr/bin/env python3
"""Translate batches with the Codex CLI of one account, several at a time, stopping before the quota runs out.

Each batch goes to `codex exec` with the private style sheet (glossary.md) and the batch source. Lines that come
back missing or damaged are asked again, up to twice. The state file is updated after every batch, so the run can
be stopped and started again at any time.

--review is a second pass over translated batches (Codex's by default, others with --by): it gets the Japanese with the English and sends
back only the lines it corrects, which are written to en/r<batch>.tsv (merged after, so they win).
"""
import argparse
import itertools
import json
import os
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor

from common import Work, add_args, line_problems, read_tsv, target, tidy, write_tsv

INSTRUCTIONS = """You translate part of a Japanese horror visual novel into {language}.
Follow the style sheet exactly. In the batch, each line is `flag<TAB>id<TAB>Japanese`; flag P = starts a new
page, L = starts a new line, C = continues on the same line as the previous entry.
Read the whole batch first so that speakers, tone and split sentences are right.
Answer with ONLY the translated lines, one per entry of the TRANSLATE section, in order, each as
`id<TAB>{language}` with a real tab character. No flags, no commentary, no code fences.
Do not run commands or read files: everything you need is here."""

REVIEW = """You proofread a draft {language} translation of part of a Japanese horror visual novel.
Below are the style sheet, the Japanese batch (flag<TAB>id<TAB>Japanese; flag P = new page, L = new line,
C = continues on the same line as the previous entry) and the current {language} (id<TAB>{language}).
Correct only real faults: mistranslation or omission, wrong speaker, gender or pronoun, broken glossary or
convention, a split sentence whose pieces do not read as one in order, unnatural or clumsy {language}, choices
that do not match the lines repeating them. Do not rephrase lines that are already good.
Answer with ONLY the corrected lines as `id<TAB>{language}` (real tab), each complete, with every tag of the
Japanese kept. If nothing needs correcting, answer with the single word NONE. No commentary, no code fences.
Do not run commands or read files: everything you need is here."""

p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
add_args(p)
p.add_argument('--codex-home', required=True, action='append',
               help='CODEX_HOME of the account to use; repeat it to share the batches between accounts')
p.add_argument('--model', default='gpt-6.2-sol')
p.add_argument('--effort', default='low')
p.add_argument('--jobs', type=int, default=3)
p.add_argument('--max-batches', type=int, default=1000)
p.add_argument('--from-batch', default='b0001')
p.add_argument('--stop-weekly', type=float, default=85, help='stop when this percentage of the weekly quota is used')
p.add_argument('--review', action='store_true', help='second pass over translated batches')
p.add_argument('--by', default='codex', help='with --review: whose batches, as recorded in state.json (comma list)')
p.add_argument('--quota', action='store_true', help='only print the quota and exit')
a = p.parse_args()
work = Work(a.work, a.lines)
codex = ['cmd', '/c', 'codex'] if os.name == 'nt' else ['codex']
sandbox = work.root / 'codex-cwd'
logs = work.root / 'logs'
sandbox.mkdir(exist_ok=True)
logs.mkdir(exist_ok=True)
lock = threading.Lock()
stop = threading.Event()


def quota(home):
    """(weekly percent, short-window percent, short-window reset time) of the account, or None."""
    proc = subprocess.Popen(codex + ['app-server'], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            stderr=subprocess.DEVNULL, env=dict(os.environ, CODEX_HOME=home), text=True, encoding='utf-8')
    timer = threading.Timer(45, proc.kill)
    timer.start()
    try:
        for msg in ({'id': 1, 'method': 'initialize',
                     'params': {'clientInfo': {'name': 'quota-check', 'version': '1.0'}}},
                    {'method': 'initialized'}, {'id': 2, 'method': 'account/rateLimits/read'}):
            proc.stdin.write(json.dumps(msg) + '\n')
        proc.stdin.flush()
        for line in proc.stdout:
            try:
                msg = json.loads(line)
            except ValueError:
                continue
            if msg.get('id') == 2:
                limits = msg['result']['rateLimits']
                return (limits['secondary']['usedPercent'], limits['primary']['usedPercent'],
                        limits['primary']['resetsAt'])
    except (OSError, KeyError, TypeError):
        return None
    finally:
        timer.cancel()
        proc.kill()
    return None


def tag(home):
    return f'[account {a.codex_home.index(home) + 1}] ' if len(a.codex_home) > 1 else ''


def wait_for_quota(home):
    """False when the weekly budget is spent (or cannot be read)."""
    while not stop.is_set():
        q = quota(home) or quota(home)
        if q is None:
            print(tag(home) + 'quota unreadable: stopping', flush=True)
            return False
        weekly, short, reset = q
        if weekly >= a.stop_weekly:
            print(tag(home) + f'weekly quota at {weekly}%: stopping', flush=True)
            return False
        if short < 92:
            print(tag(home) + f'quota: weekly {weekly}%, 5h {short}%', flush=True)
            return True
        wait = max(60, min(reset - time.time() + 30, 6 * 3600))
        print(tag(home) + f'5h window at {short}%: waiting {wait / 60:.0f} min', flush=True)
        stop.wait(wait)
    return False


def ask(home, name, attempt, prompt):
    out = logs / f'{name}.{attempt}.out'
    out.unlink(missing_ok=True)
    cmd = codex + ['exec', '--ephemeral', '--skip-git-repo-check', '-s', 'read-only', '--ignore-user-config',
                   '-c', 'approval_policy=never', '-c', 'windows.sandbox="unelevated"',
                   '-m', a.model, '-c', f'model_reasoning_effort={a.effort}', '--color', 'never',
                   '-C', str(sandbox.resolve()), '-o', str(out.resolve()), '-']
    with open(logs / f'{name}.{attempt}.log', 'wb') as log:
        try:
            subprocess.run(cmd, input=prompt.encode('utf-8'), stdout=log, stderr=log,
                           env=dict(os.environ, CODEX_HOME=home), timeout=1500)
        except subprocess.TimeoutExpired:
            return {}
    return dict(read_tsv(out)) if out.exists() else {}


def run(home, batch):
    if stop.is_set():
        return
    name = batch['name']
    lines = work.batch_range(batch)
    style = (work.root / 'glossary.md').read_text(encoding='utf-8')
    body = (work.batches / f'{name}.src').read_text(encoding='utf-8')
    good, todo = {}, [k for k, _ in lines]
    source = dict(lines)
    for attempt in range(3):
        prompt = f'{INSTRUCTIONS.format(language=target["language"])}\n\n=== STYLE SHEET ===\n{style}\n=== BATCH ===\n{body}'
        if attempt:
            prompt += ('\n=== CORRECTION PASS ===\nOutput ONLY these entries (the others are already done); they '
                       'were missing or broke a rule:\n' +
                       '\n'.join(f'{k}\t{why}' for k, why in why_bad) + '\n')
        got = ask(home, name, attempt, prompt)
        why_bad = []
        for k in todo:
            text = tidy(source[k], got[k]) if k in got else ''
            problems = line_problems(source[k], text) if text else ['missing']
            if problems:
                why_bad.append((k, '; '.join(problems)))
                if text and problems != ['empty']:
                    good.setdefault(k, text)
            else:
                good[k] = text
        todo = [k for k, _ in why_bad]
        if not todo:
            break
        if not got and attempt:
            break
    with lock:
        state = work.state()
        entry = next(b for b in state['batches'] if b['name'] == name)
        missing = [k for k, _ in lines if k not in good]
        if len(missing) > len(lines) // 10:
            entry['status'] = 'failed'
        else:
            write_tsv(work.en / f'{name}.tsv', [(k, good[k]) for k, _ in lines if k in good])
            entry.update(status='done' if not todo else 'partial', by='codex', model=a.model, problems=len(todo))
        work.save_state(state)
        print(f'{name}: {entry["status"]}, {len(good)}/{len(lines)} lines, {len(todo)} to fix', flush=True)


def review(home, batch):
    if stop.is_set():
        return
    name = batch['name']
    source = dict(work.batch_range(batch))
    draft = dict(read_tsv(work.en / f'{name}.tsv'))
    style = (work.root / 'glossary.md').read_text(encoding='utf-8')
    body = (work.batches / f'{name}.src').read_text(encoding='utf-8')
    current = ''.join(f'{k}\t{v}\n' for k, v in draft.items())
    got = ask(home, f'r{name}', 0, f'{REVIEW.format(language=target["language"])}\n\n=== STYLE SHEET ===\n{style}\n=== JAPANESE ===\n{body}'
                             f'\n=== CURRENT TRANSLATION ===\n{current}')
    out = logs / f'r{name}.0.out'
    answered = bool(got) or (out.exists() and out.read_text(encoding='utf-8').strip() == 'NONE')
    fixes, refused = [], 0
    for k, v in got.items():
        if k not in draft:
            continue
        v = tidy(source[k], v)
        if line_problems(source[k], v):
            refused += 1
        elif v != draft[k]:
            fixes.append((k, v))
    with lock:
        if not answered:
            print(f'{name}: review failed', flush=True)
            return
        if fixes:
            write_tsv(work.en / f'r{name}.tsv', fixes)
        state = work.state()
        entry = next(b for b in state['batches'] if b['name'] == name)
        entry.update(reviewed=True, review_by='codex', review_model=a.model, corrections=len(fixes))
        work.save_state(state)
        print(f'{name}: reviewed, {len(fixes)} corrections, {refused} refused', flush=True)


if a.quota:
    print(*(quota(h) for h in a.codex_home))
    sys.exit(0)
if a.review:
    wanted = lambda b: b['status'] in ('done', 'partial') and b.get('by') in a.by.split(',') and not b.get('reviewed')
else:
    wanted = lambda b: b['status'] in ('todo', 'failed')
pending = [b for b in work.state()['batches'] if wanted(b) and b['name'] >= a.from_batch][:a.max_batches]
print(f'{len(pending)} batches to {"review" if a.review else "translate"}', flush=True)
queue = iter(pending)


def account(home):
    """Takes rounds of --jobs batches from the queue until it is empty or the account's quota is spent."""
    failures = 0
    with ThreadPoolExecutor(a.jobs) as pool:
        while not stop.is_set():
            with lock:
                chunk = list(itertools.islice(queue, a.jobs))
            if not chunk:
                return
            if not wait_for_quota(home):
                with lock:
                    left.extend(chunk)
                return
            list(pool.map(lambda b: (review if a.review else run)(home, b), chunk))
            names = {b['name'] for b in chunk}
            if not a.review and all(b['status'] == 'failed' for b in work.state()['batches'] if b['name'] in names):
                failures += 1
                if failures >= 2:
                    print(tag(home) + 'two rounds failed completely: stopping', flush=True)
                    return
            else:
                failures = 0


left = []
threads = [threading.Thread(target=account, args=(h,)) for h in a.codex_home]
for t in threads:
    t.start()
for t in threads:
    t.join()
rest = [b['name'] for b in left + list(queue)]
print('finished', *(quota(h) for h in a.codex_home), f'not done: {" ".join(rest)}' if rest else '')
