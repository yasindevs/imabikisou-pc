#!/usr/bin/env python3
"""Check menu.tsv (offset, size, text) against the decrypted EBOOT.ELF it patches.

Each entry must start on a string of the program (or on a shared tail of one), stay inside that string's room with
its final NUL, not overlap another and keep the %-format codes. The patch is then applied in memory and every
pointer into the interface strings is followed: Japanese must have become English, anything else (a shorter string
sharing the end of a longer one) must be unchanged. Only offsets are listed here, no text of the game.
"""
import argparse
import hashlib
import re
import struct
import sys

AREA = (0x3c0000, 0x3c5480)  # file offsets of the interface strings
LEFT = {  # Japanese strings deliberately not translated
    'debug message': [0x3c3f58, 0x3c3f80, 0x3c4100, 0x3c4138, 0x3c4170, 0x3c41a8, 0x3c41d0, 0x3c41f8, 0x3c4220,
                      0x3c4248, 0x3c4270, 0x3c4298, 0x3c42c0],
    'full-width digits, some read two bytes at a time': [*range(0x3c4b68, 0x3c4bb8, 8), 0x3c4ca8],
    'row of stars': [0x3c2330],
}
TEXT = re.compile(r'[ -~\n　-〿ぁ-ゖ゛-ヿ一-鿿！-｠“”‘’…※■□★☆]+')
JAPANESE = re.compile(r'[　-〿ぁ-ヿ一-鿿！-｠“”■-◿]')
FORMAT = re.compile(r'%[-+ #0-9.]*[a-zA-Z%]')


def cstring(data, off):
    return bytes(data[off:data.index(0, off)])


def text_of(data, off):
    """The string at off if it is readable text, else ''."""
    try:
        s = cstring(data, off).decode('cp932')
    except UnicodeDecodeError:
        return ''
    return s if TEXT.fullmatch(s) else ''


def room(data, off):
    """Bytes from off that belong to this string: its text, NUL and alignment padding."""
    n = len(cstring(data, off))
    nxt = off + n
    while nxt < len(data) and data[nxt] == 0:
        nxt += 1
    nxt -= nxt % 4  # an integer that follows begins with zero bytes
    return min(nxt - off, (n + 8) // 8 * 8)


def pointers(data):
    """File offsets that the data segments point to."""
    phoff = struct.unpack_from('>Q', data, 0x20)[0]
    size, count = struct.unpack_from('>HH', data, 0x36)
    segments = []
    for i in range(count):
        kind, flags, off, va, _, length = struct.unpack_from('>IIQQQQ', data, phoff + i * size)
        if kind == 1 and length:
            segments.append((off, va, length, flags))
    targets = set()
    for off, _, length, flags in segments:
        if flags & 1:  # code
            continue
        for p in range(off, off + length - 3, 4):
            value = struct.unpack_from('>I', data, p)[0]
            for o, va, n, _ in segments:
                if va <= value < va + n:
                    targets.add(value - va + o)
    return targets


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--elf', required=True, help='decrypted, unpatched EBOOT.ELF')
    p.add_argument('--menu', required=True)
    p.add_argument('--list-left', action='store_true', help='print the offsets left in Japanese and why')
    a = p.parse_args()
    data = open(a.elf, 'rb').read()
    errors, entries, sha = [], {}, None
    for n, line in enumerate(open(a.menu, encoding='utf-8'), 1):
        line = line.rstrip('\r\n')
        if not line or line.startswith('#'):
            continue
        parts = line.split('\t', 2)
        if parts[0] == 'elf_sha256':
            sha = parts[1]
            continue
        try:
            off, size, text = int(parts[0], 16), int(parts[1]), parts[2]
        except (ValueError, IndexError):
            errors.append(f'line {n}: not offset<TAB>size<TAB>text')
            continue
        if off in entries:
            errors.append(f'{off:#x}: listed twice')
        entries[off] = (size, text)
    if sha != hashlib.sha256(data).hexdigest():
        sys.exit('menu.tsv does not target this EBOOT.ELF')

    targets = pointers(data)
    patched, end = bytearray(data), 0
    for off, (size, text) in sorted(entries.items()):
        if off < end:
            errors.append(f'{off:#x}: overlaps the entry before it')
        end = off + size
        start = data[off] != 0 and (data[off - 1] == 0 or off in targets)
        if not start:
            errors.append(f'{off:#x}: not the start of a string')
            continue
        if not text.isascii() or not text.isprintable():
            errors.append(f'{off:#x}: not plain ASCII')
            continue
        # a shared tail may be overwritten by the longer string it ends, up to that string's room
        if len(text) > size or size >= room(data, off):
            errors.append(f'{off:#x}: does not fit ({len(text)} characters, size {size}, room {room(data, off) - 1})')
            continue
        old = text_of(data, off)
        if FORMAT.findall(old) != FORMAT.findall(text):
            errors.append(f'{off:#x}: format codes changed')
        patched[off:off + size] = text.encode('ascii').ljust(size, b'\0')

    left = {off: why for why, offs in LEFT.items() for off in offs}
    starts = {o for o in range(*AREA, 4) if data[o] and not data[o - 1]}
    remaining = set()
    for off in sorted(starts | {t for t in targets if AREA[0] <= t < AREA[1]}):
        old = text_of(data, off) if data[off] else ''
        if not old:
            continue
        new = cstring(patched, off)
        if JAPANESE.search(old):
            if JAPANESE.search(new.decode('cp932', 'replace')):
                if off in left:
                    remaining.add(off)
                else:
                    errors.append(f'{off:#x}: still Japanese')
            elif not new:
                errors.append(f'{off:#x}: empty after patching')
        elif off in targets and new != cstring(data, off):
            errors.append(f'{off:#x}: a string the program uses as it is was changed')

    for e in errors:
        print('error:', e)
    if a.list_left:
        for off in sorted(remaining):
            print(f'left: {off:#x}\t{left[off]}')
    print(f'{len(entries)} entries, {len(remaining)} strings left in Japanese, '
          f'{str(len(errors)) + " errors" if errors else "no errors"}')
    sys.exit(1 if errors else 0)


if __name__ == '__main__':
    main()
