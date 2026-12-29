#!/usr/bin/env python3
"""lists.py <RSBE01.GCT> <BOOST.GCT> <list-one> <list-two> <out>: what Brawl Online's two code lists have that the player's own
two files do not. Big endian: "LST1", then for the two files their length and FNV-1a sum; then for each list its length, its
sum, the number of pieces, and the pieces: (file << 28 | offset, length) out of a file, or (2 << 28, length) and the bytes themselves."""
import struct, sys
def fnv(d):
    h = 0x811C9DC5
    for b in d: h = (h ^ b) * 0x01000193 & 0xFFFFFFFF
    return h
files = [open(p, 'rb').read() for p in sys.argv[1:3]]; lists = [open(p, 'rb').read() for p in sys.argv[3:5]]
at = {}
for f, d in enumerate(files):
    for i in range(0, len(d) - 11, 4): at.setdefault(d[i:i + 12], []).append((f, i))
out = b'LST1' + b''.join(struct.pack('>II', len(d), fnv(d)) for d in files); own = 0
for d in lists:
    ops = []; i = 0; new = b''
    while i < len(d):
        best, where = 0, None
        for f, j in at.get(d[i:i + 12], []):
            s = files[f]; k = 12
            while i + k < len(d) and j + k < len(s) and d[i + k:i + k + 4] == s[j + k:j + k + 4] and len(d[i + k:i + k + 4]) == 4: k += 4
            if k > best: best, where = k, (f, j)
        if best >= 12:
            if new: ops.append((2 << 28, len(new), new)); own += len(new); new = b''
            ops.append((where[0] << 28 | where[1], best, b'')); i += best
        else: new += d[i:i + 4]; i += 4
    if new: ops.append((2 << 28, len(new), new)); own += len(new)
    out += struct.pack('>III', len(d), fnv(d), len(ops)) + b''.join(struct.pack('>II', a, n) + b for a, n, b in ops)
    back = b''.join(b or files[a >> 28][a & 0xFFFFFFF:][:n] for a, n, b in ops); assert back == d
open(sys.argv[5], 'wb').write(out); print(len(out), 'bytes,', own, 'of them the lists\' own')
