#!/bin/sh
# show.sh FROM TO : print disassembly between two hex addresses (compact, without raw words)
D="$(dirname "$0")/../analysis/roypro7_356.asm"
python3 -I - "$D" "$1" "$2" <<'PY'
import re,sys
lo,hi=int(sys.argv[2],16),int(sys.argv[3],16)
on=False
for l in open(sys.argv[1]):
    m=re.match(r'  ([0-9a-f]{4}): (?:[0-9a-f]{4} ?)+\s+(.*)',l)
    if m:
        a=int(m.group(1),16); on = lo<=a<=hi
        if on: print('%04x %s'%(a,m.group(2)))
    elif on and l.strip(): print(l.rstrip())
PY
