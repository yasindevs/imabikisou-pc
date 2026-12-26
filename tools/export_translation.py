"""Convert an ID-to-English JSON mapping to imbk patch UTF-8 TSV input.

--wrap FONT_ADV_LOG lays text out at word boundaries. The engine breaks a
line by glyph width, wherever the next glyph no longer fits, and ignores the
newline instruction in mid-sentence. So the tool pads the end of a line with
spaces until the next word cannot fit and moves to the next line whole.

Widths come from the game's dialogue font, measured on your own machine: run
the native port once with FONT_ADV_DUMP=1 and keep the
`[font-adv] slot=.. scale=48.00 ...` line (the log is not part of this repo).

--layout LAYOUT_TSV (from `imbk sns layout <game>`) says where each entry
starts: on a new page, a new line, or right after the previous text. Without
it every entry is assumed to start a line. Text that continues a line gets the
joining space Japanese does not have; choice menu items are laid out alone.
A third column is the screen x of a line a script instruction places by itself
(centred Japanese sentences): it has that much less room on its first line.
"""
import argparse
import json
import math
import re
from pathlib import Path

p=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
p.add_argument('input',type=Path)
p.add_argument('output',type=Path)
p.add_argument('--wrap',type=Path,metavar='FONT_ADV_LOG',help='file holding a FONT_ADV_DUMP line for the dialogue font')
p.add_argument('--layout',type=Path,metavar='LAYOUT_TSV',help='output of `imbk sns layout`')
p.add_argument('--no-pad',action='store_true',help='only join continued text with a space; the PC port breaks lines between words itself')
p.add_argument('--scale',type=float,default=48.0,help='dialogue font pixel scale (default 48)')
# Fitted on 15 line breaks of the first classroom pages: the engine advances
# each glyph by its advance rounded up to whole pixels, a space by half the
# font scale (24 px, not the font's own space advance), and a line holds
# 1022-1023 px.
p.add_argument('--space-width',type=float,default=None,help='width of a space in px (default scale/2)')
p.add_argument('--line-width',type=float,default=1022.5,help='usable line width in px (default 1022.5)')
p.add_argument('--box-left',type=float,default=128,help='screen x where the text box starts (default 128)')
p.add_argument('--french',action='store_const',const='\u00a0',default='',help='no space after an elision (l\', qu\')')
args=p.parse_args()
if args.no_pad: args.line_width=1e9
entries=json.loads(args.input.read_text(encoding='utf-8'))
if not isinstance(entries,dict): p.error('Expected an object mapping stable IDs to text.')

TAG=re.compile(r'<[0-9A-Fa-f]{2}(?::[0-9A-Fa-f]*)?>|\\n')
DASH=re.compile(r'<3F:([0-9A-Fa-f]{2})[0-9A-Fa-f]*>')  # the engine draws a dash this many glyphs long
OPTION=re.compile(r'_SEL_[0-9]{2}[A-Z]_[0-9]{4}_[0-9]{2}#')  # a menu item, not part of the running text
ELLIPSIS=re.compile(r'\.\.\.\s?[^\W_]' if args.french else r'\.\.\.[A-Za-z0-9\'"]')              # "...Wait": an ellipsis that opens a sentence
LEAD=re.compile(r'(?:\\n|<[0-9A-Fa-f]{2}:[0-9A-Fa-f]*>)*')

def load_advances(path, scale):
    for line in path.read_text(encoding='utf-8',errors='replace').splitlines():
        m=re.search(r'\[font-adv\] slot=\d+ scale=([0-9.]+)(.*)',line)
        if m and abs(float(m.group(1))-scale)<0.01:
            return {chr(int(k,16)):math.ceil(float(v)) for k,v in re.findall(r'([0-9A-F]{2}):([0-9.]+)',m.group(2))}
    p.error(f'No [font-adv] line with scale={scale} in {path}')

def wrap(text, x, adv, space, limit):
    """Pad so that no word is cut by the engine's break; returns (text, end x)."""
    def width(word):
        dashes=sum(int(n,16) for n in DASH.findall(word))*args.scale
        return dashes+sum(space if c==' ' else adv.get(c, args.scale) for c in TAG.sub('', word))
    def pad(at, word):
        """(spaces that still fit after x=at, whether one more is needed to move word to the next line)."""
        k=int((limit-at)//space)
        first=TAG.sub('',word)[:1]
        # If the word's first letter would still fit after them, one more space is needed, which itself breaks
        # the line and starts the next one: a one-space indent.
        return k, adv.get(first,args.scale)<=limit-at-k*space
    lead=LEAD.match(text).group(0)
    if '\\n' in lead: x=0.0
    x+=sum(int(n,16) for n in DASH.findall(lead.split('\\n')[-1]))*args.scale  # a dash that opens the line
    out=lead
    words=text[len(lead):].split(' ')
    marks=[]                             # (index, len(out), x) before each word that follows another on the line
    i=0; forced=None
    while i<len(words):
        word=words[i]; w=width(word)
        if i or x>0:
            sep=' ' if i else ''
            if word and x>0 and (i==forced or (x+len(sep)*space+w>limit and w<=limit)):
                k,indent=pad(x,word)
                if indent and i!=forced:
                    # Break one or two words earlier if no indent is needed there.
                    back=next(((j,n,at) for j,n,at in reversed(marks[-2:])
                               if at>limit*0.6 and not pad(at,words[j])[1]),None)
                    if back:
                        forced,n,x=back; out=out[:n]; i=forced; marks=[]
                        continue
                out+=' '*(k+indent); x=space if indent else 0.0
                marks=[]
            elif sep:
                if word: marks.append((i,len(out),x))
                out+=sep; x+=space
        out+=word; x+=w
        if x>limit: x=w; marks=[]        # an over-long word broke anyway; rough
        i+=1
    return out,x

adv=load_advances(args.wrap,args.scale) if args.wrap else None
space=args.space_width if args.space_width is not None else args.scale/2
order=[]; breaks={}; placed={}
if args.layout:
    for line in args.layout.read_text(encoding='utf-8').splitlines():
        if '\t' in line:
            k,b,*pos=line.split('\t'); order.append(k); breaks[k]=b.strip()
            if pos: placed[k]=int(pos[0])
for key,value in entries.items():
    if not isinstance(key,str) or not isinstance(value,str): p.error('IDs and text must be strings.')
    if not key or key.startswith('#') or any(c in key for c in '\r\n\t'): p.error('Invalid script ID.')
    if any(c in value for c in '\r\n\t'): p.error('Use literal \\n / \\t escapes inside script text.')

def joins(text,before=''):
    """Whether continued text needs a space before it (the Japanese original has none to copy)."""
    bare=TAG.sub('',text)
    if not bare or text.startswith((' ','\\n')): return False
    # French: a guillemet closes, an elided word ("l'", "qu'") holds on to the next one.
    if bare[0] in '\u00bb\u00a0' or re.search(r"[A-Za-z]'$",TAG.sub('',before)) and '\u00a0' in args.french: return False
    return bare[0] not in ',.;:!?)' or bool(ELLIPSIS.match(bare))

out={}
if adv:
    # Walk entries in script order so a continued line knows where it starts. "cont" carries on from the
    # previous entry when that one is translated. Menu items (choices) are drawn on their own: the text after
    # them carries on from the entry before the menu.
    end={}; prev=None
    for key in order+[k for k in entries if k not in breaks]:
        option=bool(OPTION.search(key))
        if key not in entries:
            if not option: prev=None
            continue
        if key in out: continue
        text=entries[key]; x=0.0
        if key in placed:
            x=max(0.0,placed[key]-args.box_left)  # less room than in the text box
        elif not option and breaks.get(key)=='cont' and prev:
            x=end[prev]
            if x>0 and joins(text,entries.get(prev,'')): text=' '+text
        out[key],end[key]=wrap(text,x,adv,space,args.line_width)
        if not option: prev=key
else:
    out=dict(entries)
lines=[key+'\t'+out[key] for key in entries]
args.output.parent.mkdir(parents=True,exist_ok=True)
args.output.write_text('\n'.join(lines)+'\n',encoding='utf-8')
print(f'Exported {len(lines)} draft entries to {args.output}'+(' (word-wrapped)' if adv else ''))
