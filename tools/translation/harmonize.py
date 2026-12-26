#!/usr/bin/env python3
"""Give the same English to the same Japanese where the context is the same.

Routes repeat whole passages, translated in different batches. A line is rewritten when it, the line before it
and its place on the screen (page, line, cont) are identical to an earlier occurrence; the earliest wins. A
sentence split over two lines is only touched when the line before is also the same in English, so that the
pieces still fit. The changes go to en/z-harmonize.tsv, merged last.
"""
import argparse
import re

from common import ANY_TAG, Work, add_args, line_problems, write_tsv


def whole(before, line):
    """Whether line is a sentence of its own after before (which finished its sentence)."""
    opens = re.match(r"""(?:\\n)?(?:<[^>]*>)*(?:["'\[(]|\u00ab\u00a0)?[A-Z\u00c0-\u00dd\u0152]""", line)
    return bool(opens) and (not before or before.rstrip().endswith(('.', '!', '?', '"', "'", ']', ')', '\u00bb')))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    add_args(parser)
    parser.add_argument('--min-length', type=int, default=8, help='shortest Japanese line considered')
    args = parser.parse_args()
    work = Work(args.work, args.lines)
    target = work.en / 'z-harmonize.tsv'
    target.unlink(missing_ok=True)
    english = work.translated()
    first, changes, previous, before = {}, [], '', ''
    for key, source in work.source:
        context = (previous, source, work.layout.get(key))
        previous = source
        current = english.get(key, '')
        if current and len(ANY_TAG.sub('', source).replace('\\n', '')) >= args.min_length:
            wanted, its_before = first.setdefault(context, (current, before))
            if wanted != current and not line_problems(source, wanted):
                if before == its_before or (whole(before, current) and whole(its_before, wanted)):
                    changes.append((key, wanted))
                    current = wanted
        before = current
    if changes:
        write_tsv(target, changes)
    print(f'{len(changes)} lines harmonised')


if __name__ == '__main__':
    main()
