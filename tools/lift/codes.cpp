// The patches of a mod (a Gecko code list, .gct) put into the game before it is converted. On a Wii a small program walks the
// list at every picture: it writes numbers into memory, and into the game's code; a hook becomes a jump out of the game's code
// to instructions that lie in the list itself. Converted code cannot be changed while it runs, so whatever the list does to
// code is done here, once, and the instructions in the list are converted like the game's own. What it does to anything else is
// left for the PS3 to do at every picture; what cannot be told ahead of time is counted and named, never passed over.
#include "lift.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
using namespace std; typedef uint32_t u32;

namespace {
struct Walk {
    Lift& l; const u32 list, size; vector<game::Range> bodies; map<string, int> n; map<string, vector<u32>> where;
    u32 ba = 0x80000000u, po = 0x80000000u, gr[16] = {}; bool baKnown = true, poKnown = true; u32 grKnown = 0;
    // conditions within conditions: 0 it holds, 1 it does not; and whether that is only so in the memory as it is at first
    vector<char> off, guess;
    bool code(u32 a) const { for (int k = 0; k < l.im.codes; k++) if (a >= l.im.code[k].from && a < l.im.code[k].to) return true; return false; }
    bool there(u32 a, u32 s) const { return a >= game::MEM1 && a < game::IMAGE_END && s <= game::IMAGE_END - a; }
    u32 word(u32 a) const { return game::be32(&l.mem[a - game::MEM1]); }
    void say(const char* what, u32 at) { n[what]++; auto& v = where[what]; if (v.size() < 60) v.push_back(at); }
    bool runs() const { for (char c : off) if (c) return false; return true; }
    bool maybe() const { for (char c : guess) if (c) return true; return false; }
    // bytes that the list writes at `a`; `at`: the code in the list
    void write(u32 at, u32 a, const uint8_t* p, u32 s, bool known) {
        if (!known) { say("writes to a place only known while it runs", at); return; }
        bool any = false; if (there(a, s)) for (u32 k = 0; k < s; k++) any |= code(a + k);
        if (!any) { say("writes to memory (left for the console)", at); return; }
        if (!runs()) { say("CHANGES CODE under a condition that does not hold at first", at); return; }
        bool same = true; for (u32 k = 0; k < s; k++) same &= l.mem[a - game::MEM1 + k] == p[k]; if (same) { say("code that is so already", at); return; }
        if (maybe()) say("CHANGES CODE under a condition that holds at first", at);
        for (u32 k = 0; k < s; k++) l.mem[a - game::MEM1 + k] = p[k];
        say("changes of code put in", at);
    }
    void word(u32 at, u32 a, u32 v, bool known) { uint8_t b[4]; game::put32(b, v); write(at, a, b, 4, known); }
    bool walk() {
        u32 k = 8; const u32 end = size;
        while (k + 8 <= end) {
            const u32 at = list + k, w = word(at), v = word(at + 4), type = w >> 24 & 0xEE, by = w & 0x01FFFFFFu; const bool p = w >> 28 & 1; const u32 a = (p ? po : ba) + by; const bool known = p ? poKnown : baKnown; const u32 t = type & 0xEE;
            k += 8; if (w >> 24 == 0xF0) return true;
            switch (t) {
            case 0x00: { const u32 m = (v >> 16) + 1; vector<uint8_t> b(m, uint8_t(v)); write(at, a, b.data(), m, known); break; }
            case 0x02: { const u32 m = (v >> 16) + 1; vector<uint8_t> b(2 * m); for (u32 q = 0; q < m; q++) game::put16(&b[2 * q], v & 0xFFFF); write(at, a, b.data(), 2 * m, known); break; }
            case 0x04: word(at, a, v, known); break;
            case 0x06: { if (v > end - k) return false; const vector<uint8_t> b(&l.mem[list + k - game::MEM1], &l.mem[list + k - game::MEM1] + v); write(at, a, b.data(), v, known); k += (v + 7) & ~7u; break; }
            case 0x08: { const u32 c = word(list + k), up = word(list + k + 4), kind = c >> 28, m = (c >> 16 & 0xFFF) + 1, step = c & 0xFFFF; k += 8; for (u32 q = 0; q < m; q++) { uint8_t b[4]; game::put32(b, v + q * up); const u32 s = kind == 2 ? 4 : kind == 1 ? 2 : 1; write(at, a + q * step, b + 4 - s, s, known); } break; }
            case 0x20: case 0x22: case 0x24: case 0x26: case 0x28: case 0x2A: case 0x2C: case 0x2E: {
                if (by & 1 && !off.empty()) { off.pop_back(); guess.pop_back(); }     // ends the one before first
                const u32 x = (p ? po : ba) + (by & ~1u); bool holds = false; const bool can = (p ? poKnown : baKnown) && there(x, 4);
                if (can) { if (t < 0x28) { const u32 m = word(x); holds = t == 0x20 ? m == v : t == 0x22 ? m != v : t == 0x24 ? m > v : m < v; } else { const u32 m = (word(x & ~3u) >> (x & 2 ? 0 : 16) & 0xFFFF) & ~(v >> 16), y = v & 0xFFFF; holds = t == 0x28 ? m == y : t == 0x2A ? m != y : t == 0x2C ? m > y : m < y; } }
                off.push_back(!holds); guess.push_back(!(can && code(x))); say("conditions", at); break; }
            case 0x40: case 0x48: case 0x42: case 0x4A: case 0x44: case 0x4C: case 0x46: case 0x4E: {
                u32& r = t < 0x48 ? ba : po; bool& rk = t < 0x48 ? baKnown : poKnown; const bool add = w >> 20 & 1, g = w >> 16 & 1; const u32 q = w & 15; u32 x = v; bool xk = true;
                if (t == 0x46 || t == 0x4E) { r = list + k + u32(int32_t(int16_t(w & 0xFFFF))) * 8; rk = true; break; }
                if (g) { x += gr[q]; xk &= grKnown >> q & 1; } if (w >> 12 & 1) { x += p ? po : ba; xk &= p ? poKnown : baKnown; }
                if (t == 0x44 || t == 0x4C) { say("writes to memory (left for the console)", at); break; }
                if (t == 0x40 || t == 0x48) { xk = false; x = 0; }     // what stands in memory by then
                if (!runs() || maybe()) xk = false;
                if (add) { r += x; rk &= xk; } else { r = x; rk = xk; } break; }
            case 0x60: case 0x62: case 0x64: case 0x66: case 0x68: say("JUMPS AND LOOPS IN THE LIST", at); break;
            case 0x80: { const u32 q = w & 15; if (w >> 20 & 1) gr[q] += v; else gr[q] = v, grKnown |= 1u << q; if (w >> 16 & 1 || !runs() || maybe()) grKnown &= ~(1u << q); break; }
            case 0x82: grKnown &= ~(1u << (w & 15)); break;
            case 0x84: say("registers written to memory (left for the console)", at); break;
            case 0x86: case 0x88: grKnown &= ~(1u << (w & 15)); break;
            case 0x8A: case 0x8C: say("memory copied (left for the console)", at); break;
            case 0xA0: case 0xA2: case 0xA4: case 0xA6: case 0xA8: case 0xAA: case 0xAC: case 0xAE: off.push_back(1); guess.push_back(1); say("conditions", at); break;
            case 0xC0: { const u32 m = v * 8; if (m > end - k) return false; bodies.push_back({list + k, list + k + m}); l.entries.insert(list + k); say("pieces of code run at every picture", at); k += m; break; }
            case 0xC2: { const u32 m = v * 8; if (!m || m > end - k) return false; const u32 body = list + k; k += m;
                if (!known) { say("HOOKS AT A PLACE ONLY KNOWN WHILE IT RUNS", at); break; }
                if (!code(a)) { say("HOOKS OUTSIDE THE CODE", at); break; }
                if (!runs()) { say("HOOKS under a condition that does not hold at first", at); break; }
                if (maybe()) say("HOOKS under a condition that holds at first", at);
                game::put32(&l.mem[body + m - 4 - game::MEM1], 0x48000000u | (a + 4 - (body + m - 4) & 0x03FFFFFCu)); game::put32(&l.mem[a - game::MEM1], 0x48000000u | (body - a & 0x03FFFFFCu));
                bodies.push_back({body, body + m}); say("hooks put in", at); break; }
            case 0xC6: if (!known || !code(a) || !runs()) { say("JUMPS that could not be put in", at); break; } if (maybe()) say("JUMPS under a condition that holds at first", at); game::put32(&l.mem[a - game::MEM1], 0x48000000u | (v - a & 0x03FFFFFCu) | (w & 1)); say("jumps put in", at); break;
            case 0xCC: off.push_back(1); guess.push_back(1); say("switches", at); break;
            case 0xCE: { const u32 x = p ? po : ba; const bool holds = x >= (v & 0xFFFF0000u) && x < v << 16; off.push_back(!holds); guess.push_back(!known); say("conditions", at); break; }
            case 0xE0: off.clear(); guess.clear(); if (v >> 16) ba = v & 0xFFFF0000u, baKnown = true; if (v & 0xFFFF) po = v << 16, poKnown = true; break;
            case 0xE2: { u32 m = w & 0xFF; if (w >> 20 & 1 && !off.empty()) off.back() ^= 1; while (m-- && !off.empty()) off.pop_back(), guess.pop_back(); if (v >> 16) ba = v & 0xFFFF0000u, baKnown = true; if (v & 0xFFFF) po = v << 16, poKnown = true; break; }
            default: say("UNKNOWN KINDS", at); fprintf(stderr, "a code list: %08X %08X at %08X is not known\n", w, v, at); return false;
            }
        }
        return true;
    }
};
}

bool Lift::codes(const vector<uint8_t>& gct, uint32_t list, uint32_t room) {
    if (gct.size() < 16 || gct.size() > room || game::be32(&gct[0]) != 0x00D0C0DEu || game::be32(&gct[4]) != 0x00D0C0DEu) { fprintf(stderr, "not a code list, or too long\n"); return false; }
    memcpy(&mem[list - game::MEM1], gct.data(), gct.size());
    Walk w{*this, list, u32(gct.size())}; if (!w.walk()) { fprintf(stderr, "the code list is broken\n"); return false; }
    for (auto& r : w.bodies) { if (im.codes == int(sizeof im.code / sizeof *im.code)) { fprintf(stderr, "too many pieces of code\n"); return false; } im.code[im.codes++] = r; }
    printf("a code list of %zu lines at %08X\n", gct.size() / 8 - 1, list);
    for (auto& e : w.n) { printf("%8d %s", e.second, e.first.c_str()); if (e.first[0] >= 'A' && e.first[0] <= 'Z') for (size_t k = 0; k < w.where[e.first].size() && k < 8; k++) printf(" %08X", w.where[e.first][k]); puts(""); }
    return true;
}
