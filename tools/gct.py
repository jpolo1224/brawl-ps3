#!/usr/bin/env python3
# gct.py <codes.ini> <out.gct> [name]...: a code list from a cheat file in Dolphin's format; all of it, or what begins with one of the names
import sys, re, struct
on = False; w = []
for l in open(sys.argv[1]):
    l = l.strip()
    if l[:1] == '$': on = len(sys.argv) < 4 or any(l[1:].startswith(n) for n in sys.argv[3:]); continue
    m = re.match(r'([0-9A-Fa-f]{8}) ([0-9A-Fa-f]{8})$', l)
    if on and m: w += [int(m[1], 16), int(m[2], 16)]
w = [0x00D0C0DE] * 2 + w + [0xF0000000, 0]; open(sys.argv[2], 'wb').write(struct.pack('>%dI' % len(w), *w)); print(len(w) // 2 - 2, 'lines')
