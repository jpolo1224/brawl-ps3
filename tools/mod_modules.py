#!/usr/bin/env python3
"""mod_modules.py <pack's pf folder> <out folder>: every code module (.rel) that a pack brings, those that lie in its archives
too, one file each by the module's own name on the disc: for LIFT_MODULES (tools/lift/lift.cpp)."""
import os, struct, sys

NAMES = {16: "sora_menu_name", 17: "sora_menu_sel_char_access", 10: "sora_menu_sel_char", 18: "sora_menu_rule", 11: "sora_menu_sel_stage", 1: "sora_scene", 27: "sora_melee",
         22: "sora_menu_boot", 24: "sora_menu_title", 25: "sora_menu_title_sunset", 224: "sy_core"}
u32 = lambda b, o: struct.unpack(">I", b[o:o + 4])[0]


def unpack(b):
    kind, n, p, o = b[0], b[1] | b[2] << 8 | b[3] << 16, 4, bytearray()
    if n == 0: n, p = struct.unpack("<I", b[4:8])[0], 8
    while len(o) < n:
        flags = b[p]; p += 1
        for k in range(8):
            if len(o) >= n: break
            if not flags >> (7 - k) & 1: o.append(b[p]); p += 1; continue
            h = b[p] >> 4
            if kind == 0x10 or h > 1: length, back, p = h + (3 if kind == 0x10 else 1), (b[p] & 15) << 8 | b[p + 1], p + 2
            elif h == 0: length, back, p = ((b[p] & 15) << 4 | b[p + 1] >> 4) + 0x11, (b[p + 1] & 15) << 8 | b[p + 2], p + 3
            else: length, back, p = ((b[p] & 15) << 12 | b[p + 1] << 4 | b[p + 2] >> 4) + 0x111, (b[p + 2] & 15) << 8 | b[p + 3], p + 4
            s = len(o) - back - 1
            for q in range(length): o.append(o[s + q])
    return bytes(o[:n])


def archive(b):
    if b[:1] in (b"\x10", b"\x11"): b = unpack(b)
    if b[:4] != b"ARC\0": return
    o = 0x40
    for _ in range(struct.unpack(">H", b[6:8])[0]):
        n = u32(b, o + 4); yield b[o + 32:o + 32 + n]; o = (o + 32 + n + 31) & ~31


def main():
    pf, out = sys.argv[1:3]; os.makedirs(out, exist_ok=True); n = 0
    for d in ("module", "plugins"):
        for f in sorted(os.listdir(f"{pf}/{d}")) if os.path.isdir(f"{pf}/{d}") else []:
            if f.lower().endswith(".rel"): open(f"{out}/{f[:-4].lower()}.rel", "wb").write(open(f"{pf}/{d}/{f}", "rb").read()); n += 1
    for f in ("common2.pac", "common3.pac"):
        if not os.path.exists(f"{pf}/system/{f}"): continue
        for x in archive(open(f"{pf}/system/{f}", "rb").read()):
            if len(x) > 0x4C and u32(x, 0x1C) == 3 and 0x40 <= u32(x, 0x10) < 0x60 and u32(x, 0) in NAMES: open(f"{out}/{NAMES[u32(x, 0)]}.rel", "wb").write(x); n += 1
    print(n, "modules")


main()
