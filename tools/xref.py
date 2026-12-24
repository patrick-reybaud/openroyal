#!/usr/bin/env python3
"""xref.py asm pattern... : list instructions matching regex, grouped with enclosing function."""
import re, sys
asm = sys.argv[1]
pats = [re.compile(p) for p in sys.argv[2:]]
func = None
for l in open(asm):
    l = l.rstrip('\n')
    m = re.match(r'^(\w+):$', l)
    if m and not l.startswith('L_'):
        func = m.group(1)
    if any(p.search(l) for p in pats) and l.startswith('  '):
        print('%-14s %s' % (func, l.strip()))
