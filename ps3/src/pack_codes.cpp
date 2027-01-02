// A pack's code lists at work. On a Wii a small program walks them at every picture (tools/lift/codes.cpp): what they do to
// code is in this program already, converted; here is the rest, the numbers they write into memory, their conditions and
// their pieces of code that run each time. The walk is that program's, instruction by instruction (USB Loader GX's
// codehandleronly); writes that fall into code are passed over.
#include "game_image.h"
#include "ps3_runtime.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

extern "C" void dirty_mark(uint32_t, uint32_t);
void pack_card_start(); FILE* pack_card_file(const char* name); bool pack_net_load(); bool pack_card_put(const char* beside, const char* name, const std::vector<uint8_t>& data);
namespace {
constexpr uint32_t START = 0x8000192Cu, NEXT = 0x80001930u, REGISTERS = 0x80001808u, BLOCKS = REGISTERS + 0x40u;
constexpr uint32_t LISTS = 0x80550000u, LISTS_END = 0x80580000u, LIST = 0x80566528u, SECOND = 0x80550010u, HEAD = 0x00D0C0DEu;
constexpr uint32_t BACK = 0x800017F0u;  // where such a list goes back to
constexpr uint32_t CARD_READY = 0x805664ECu;  // the list asks here whether there is a card
struct Laid { uint32_t from, to; std::vector<uint8_t> is; };
std::vector<Laid> s_laid; const game::Range* s_code; uint32_t s_codes;
struct State { uint32_t pc, ba, po, off; };

bool code(uint32_t a) {
    uint32_t lo = 0, hi = s_codes;
    while (lo < hi) { const uint32_t m = (lo + hi) / 2; if (s_code[m].to <= a) lo = m + 1; else hi = m; }
    return lo < s_codes && a >= s_code[lo].from;
}
// For every line of the lists, once it is known: 1 writes to memory only, 2 to code only, 3 to both
uint8_t s_kind[(LISTS_END - LISTS) / 8];
bool s_install;  // before the game is entered: the pieces of code are laid down
uint32_t s_wild, s_strange;

inline void one(uint32_t a, const uint8_t* p, uint32_t s) {
    note(a, s);     // going back in a match (rewind.cpp) has to know of it
    if (s == 4 && !(a & 3)) at(a) = game::be32(p); else for (uint32_t k = 0; k < s; k++) at<uint8_t>(a + k) = p[k];
}
void write(uint32_t line, uint32_t a, const uint8_t* p, uint32_t s) {
    if (!inRam(a, s)) { if (s_wild++ < 8) ps3_log("[codes] %08x writes to %08x\n", unsigned(line), unsigned(a)); return; }
    if (s_install) { for (auto& l : s_laid) if (a >= l.from && a < l.to) { note(a, s); std::memcpy(ram(a), p, s); return; }
    }
    uint8_t none = 0; uint8_t& kind = line >= LISTS && line < LISTS_END ? s_kind[(line - LISTS) / 8] : none;
    if (!kind || kind == 3) {
        uint8_t is = 0;
        for (uint32_t k = 0; k < s;) { const uint32_t n = std::min(s - k, 4 - ((a + k) & 3)); const bool c = code(a + k); is |= c ? 2 : 1;
            // Into code too, once: a list keeps numbers between functions, and reads them out of instructions. Not over what the converted code goes by
            if (!c || !ps3_is_place((a + k) & ~3u)) one(a + k, p + k, n);
            k += n; }
        kind = is; return;
    }
    if (kind == 2) return;
    if (s <= 4) one(a, p, s); else { note(a, s); std::memcpy(ram(a), p, s); }
}
// Lines that write to a place that changes from time to time are asked about anew each time
void number(uint32_t line, uint32_t a, uint32_t v, uint32_t s, bool moves) {
    uint8_t b[4]; game::put32(b, v); if (moves && line >= LISTS && line < LISTS_END) s_kind[(line - LISTS) / 8] = 0; write(line, a, b + 4 - s, s);
}
uint32_t safe(uint32_t a, uint32_t s) { if (!inRam(a, s)) return 0; if (s == 4) return at(a); if (s == 2) return at<uint16_t>(a); return at<uint8_t>(a); }
typedef std::remove_reference<decltype(at<uint32_t>(0))>::type Word;  // as it lies in the game's memory
struct Block { Word pc, n; };
Block& block(uint32_t k) { return *reinterpret_cast<Block*>(ram(BLOCKS + 8 * (k & 15))); }
Word& reg(uint32_t k) { return at(REGISTERS + 4 * (k & 15)); }

// Most lines come to nothing at every pass: what they write is code, or their condition does not hold. Where such lines
// follow each other, the first one is told how far to go. "Nothing" for the lines that write code goes for the base they were
// asked about with, the start of memory; while a condition does not hold, everything but conditions and jumps is nothing.
uint16_t s_far[(LISTS_END - LISTS) / 8], s_farOff[(LISTS_END - LISTS) / 8];
void forget() { std::memset(s_kind, 0, sizeof s_kind); std::memset(s_far, 0, sizeof s_far); std::memset(s_farOff, 0, sizeof s_farOff); }

// How far from here on nothing happens; leaves the place there
void learn(State& s) {
    const uint32_t from = s.pc; uint32_t pc = from; const bool off = s.off & 1;
    if (!off && s.ba != 0x80000000u) return;
    while (pc - LISTS < LISTS_END - LISTS && pc - from < 0x60000u) {
        const uint32_t w = at(pc), v = at(pc + 4), kind = w >> 29, t = w >> 25 & 7; uint32_t next = pc + 8;
        if (kind == 0) {
            if (t == 3) next += (v + 7) & ~7u; else if (t > 3) next += 8;
            if (!off && (t < 2 || t > 3 || w >> 28 & 1 || s_kind[(pc - LISTS) / 8] != 2)) break;
        } else if (off && (kind == 2 || kind == 4 || (kind == 3 && t < 2))) {
        } else if (kind == 6 && t < 3 && (off || (t && !(w >> 28 & 1) && s_kind[(pc - LISTS) / 8] == 2))) next += v * 8;
        else if (kind == 6 && t == 3) {
        } else break;
        pc = next;
    }
    if (pc == from || pc > LISTS_END) return;
    (off ? s_farOff : s_far)[(from - LISTS) / 8] = uint16_t((pc - from) / 8); s.pc = pc;
}

// Walks until a piece of code is to run (true: its line is at s.pc - 8) or the list ends.
bool walk(State& s) {
    for (uint32_t steps = 0;; steps++) {
        if (steps > 200000 || !inRam(s.pc, 8)) { if (s_strange++ < 8) ps3_log("[codes] lost at %08x\n", unsigned(s.pc)); return false; }
        const uint32_t line = s.pc, here = line - LISTS;
        if (here < LISTS_END - LISTS) {
            const uint16_t far = s.off & 1 ? s_farOff[here / 8] : s.ba == 0x80000000u ? s_far[here / 8] : 0;
            if (far) { s.pc = line + far * 8u; continue; }
            learn(s); if (s.pc != line) continue;
        }
        const uint32_t w = at(line), v = at(line + 4), kind = w >> 29, t = w >> 25 & 7, by = w & 0x01FFFFFFu; const bool p = w >> 28 & 1, on = !(s.off & 1);
        s.pc += 8; const uint32_t base = p ? s.po : s.ba & 0xFE000000u;
        auto strange = [&] { if (s_strange++ < 8) ps3_log("[codes] %08x: %08x %08x is not known\n", unsigned(line), unsigned(w), unsigned(v)); };
        auto condition = [&](uint32_t x, uint32_t y, uint32_t how) { const bool holds = how == 0 ? x == y : how == 1 ? x != y : how == 2 ? x > y : x < y; if (!holds) s.off |= 1; };
        switch (kind) {
        case 0: {
            const uint32_t a = base + by;
            if (t == 3) { if (on && base != 0x80000000u && line >= LISTS && line < LISTS_END) s_kind[(line - LISTS) / 8] = 0; if (on) write(line, a, ram(s.pc), v); s.pc += (v + 7) & ~7u; break; }
            if (t > 3) { const uint32_t c = at(s.pc), up = at(s.pc + 4), size = c >> 28 == 0 ? 1 : c >> 28 == 1 ? 2 : 4; s.pc += 8; if (on) for (uint32_t q = 0, x = v, o = 0; q <= (c >> 16 & 0xFFF); q++, x += up, o += c & 0xFFFF) number(line, a + o, x, size, true); break; }
            if (!on) break;
            if (t == 2) { number(line, a & ~3u, v, 4, base != 0x80000000u); break; }
            for (uint32_t q = 0, size = t ? 2 : 1; q <= v >> 16; q++) number(line, a + q * size, v, size, true);
            break; }
        case 1: case 5: {
            if (w & 1) s.off >>= 1;
            const bool was = s.off & 1; s.off = s.off << 1 | uint32_t(was); if (was) break;
            if (kind == 1) { const uint32_t a = base + by; if (t < 4) condition(safe(a & ~3u, 4), v, t & 3); else condition(safe(a & ~1u, 2) & ~(v >> 16) & 0xFFFF, v & 0xFFFF, t & 3); break; }
            auto side = [&](uint32_t k) { return k == 15 ? base + (by & ~1u) : uint32_t(reg(k)); }; const uint32_t m = ~v & 0xFFFF;
            if (t >= 4) { strange(); break; }
            condition(safe(side(v >> 24 & 15), 2) & m, safe(side(v >> 28), 2) & m, t & 3); break; }
        case 2: {
            if (!on) break;
            uint32_t& r = t >= 4 ? s.po : s.ba; const uint32_t k = t & 3; uint32_t x = v;
            if (k == 3) x = s.pc + uint32_t(int32_t(int16_t(w)));
            else { if (w >> 12 & 1) x += reg(w); if (k == 2) { number(line, base + x, r, 4, true); break; } if (w >> 16 & 1) x += base; if (k == 0) x = safe(x, 4); }
            if (w >> 20 & 1) x += r;
            r = x; break; }
        case 3: {
            Block& b = block(v); const uint32_t when = w >> 20 & 3;
            if (t >= 2) { if ((when == 0 && !on) || (when == 1 && on)) break; if (t == 2) { s.pc = b.pc; break; } if (t > 3) b.pc = s.pc; s.pc += uint32_t(int32_t(int16_t(w))) * 8; break; }
            if (!on) break;
            if (t == 0) { b.pc = s.pc; b.n = w & 0xFFFF; } else if (b.n) { b.n--; s.pc = b.pc; }
            break; }
        case 4: {
            if (!on) break;
            Word& r = reg(w); const uint32_t how = w >> 20 & 3; const bool from = w >> 16 & 1;
            if (t == 0) { r = v + (from ? base : 0) + (how & 1 ? r : 0); break; }
            if (t <= 2) { uint32_t a = v + (from ? base : 0); const uint32_t size = how == 0 ? 1 : how == 1 ? 2 : 4; if (t == 1) r = safe(a, size); else for (uint32_t q = 0; q <= (w >> 4 & 0xFFF); q++, a += size) number(line, a, r, size, true); break; }
            if (t <= 4) {  // a sum: of a register and the number in the line, or another register; either may be a place in memory
                uint32_t x = r, y = t == 3 ? v : uint32_t(reg(v)), z; Word* to = &r;
                if (w >> 16 & 1) { if (!inRam(r, 4)) { strange(); break; } to = &at(r); x = *to; }
                if (w >> 17 & 1) y = safe(t == 3 ? base + y : y, 4);
                switch (w >> 20 & 15) {
                    case 0: z = y + x; break; case 1: z = y * x; break; case 2: z = y | x; break; case 3: z = y & x; break; case 4: z = y ^ x; break;
                    case 5: z = x & 32 ? 0 : y << (x & 31); break; case 6: z = x & 32 ? 0 : y >> (x & 31); break; case 7: z = x & 31 ? y << (x & 31) | y >> (32 - (x & 31)) : y; break;
                    case 8: z = uint32_t(int32_t(y) >> (x & 32 ? 31 : x & 31)); break;
                    case 9: case 10: { float f, g; std::memcpy(&f, &x, 4); std::memcpy(&g, &y, 4); f = (w >> 20 & 15) == 9 ? g + f : g * f; std::memcpy(&z, &f, 4); break; }
                    default: z = x;
                }
                *to = z; break; }
            const uint32_t n = w >> 8 & 0xFFFF; auto side = [&](uint32_t k) { return k == 15 ? base : uint32_t(reg(k)); }; uint32_t a = side(w >> 4 & 15), b = side(w & 15); (t == 5 ? b : a) += v;
            if (inRam(a, n) && inRam(b, n)) { note(b, n); for (uint32_t k = 0; k < n; k++) at<uint8_t>(b + k) = at<uint8_t>(a + k); } else strange();
            break; }
        case 6:
            if (t == 0) {
                if (on && !(line >= LISTS && line < LISTS_END)) {  // a list that a plug-in has read: it ends with a piece made there and then, that only goes back
                    if (at(s.pc) == 0x81FF17F0u && at(s.pc + 4) == 0x38800000u && at(s.pc + 8) == 0x4E800020u) { static unsigned said; if (said++ < 4) ps3_log("[codes] a list read later ends at %08x, back to %08x\n", unsigned(line), unsigned(at(BACK))); s.pc = at(BACK); break; }
                    strange(); s.pc += v * 8; break;
                }
                if (on) return true;
                s.pc += v * 8; break; }
            if (t <= 3) { if (on && !(line >= LISTS && line < LISTS_END)) strange();
                // A hook. What it does is in the converted code; the jump itself is still put into memory, as plug-ins look there for what a pack can do
                else if (on && t < 3) number(line, (base + by) & ~3u, 0x48000000u | ((s.pc - base - by) & 0x03FFFFFCu), 4, base != 0x80000000u);
                if (t < 3) s.pc += v * 8; break; }
            if (t == 6) { if (on) strange(); break; }  // a switch: no pack has one so far
            if (t == 7) { if (w & 1) s.off >>= 1; const bool was = s.off & 1; s.off = s.off << 1 | uint32_t(was); if (!was) { const uint32_t a = base >> 16; if (a < v >> 16 || a >= (v & 0xFFFF)) s.off |= 1; } break; }
            strange(); break;
        default:
            if (p) { if (t) strange(); return false; }
            if (t == 0) s.off = 0; else { s.off >>= w & 31; if (!(s.off >> 1 & 1)) s.off ^= w >> 20 & 1; }
            if (v >> 16) s.ba = v & 0xFFFF0000u;
            if (v & 0xFFFF) s.po = v << 16;
        }
    }
}
// What the game wipes, or reads anew, loses the places the converted code goes by
void keep() {
    static unsigned said;
    for (auto& l : s_laid) if (std::memcmp(ram(l.from), l.is.data(), std::min<size_t>(l.is.size(), 8))) { note(l.from, l.is.size()); std::memcpy(ram(l.from), l.is.data(), l.is.size()); if (said++ < 6) ps3_log("[codes] %s s: %08x is laid down again\n", ps3_seconds(), unsigned(l.from)); }
}
uint64_t s_time, s_passes;
void begin(State& s, bool first) {
    if (at(CARD_READY) == 0) at(CARD_READY) = 1;
    if (!first) keep();
    s = {LIST + 8, 0x80000000u, 0x80000000u, 0};
    if (at(LIST) != HEAD || at(LIST + 4) != HEAD) { if (s_strange++ < 8) ps3_log("[codes] the list is not at %08x\n", unsigned(LIST)); s.pc = 0; }
}
// Leaves the registers as that program does for a piece of code it calls. Of 14 to 31 nothing we set comes back to the game: the
// way in takes 15 and 16 from 9 and 11
bool give(CpuContext& c, State& s) {
    const bool runs = s.pc && walk(s); c.gpr[5] = runs;
    if (runs) { const uint32_t w = at(s.pc - 8), v = at(s.pc - 4); c.gpr[3] = w & 0x01FFFFFFu; c.gpr[4] = v * 8; c.gpr[6] = s.ba; c.gpr[7] = REGISTERS; c.gpr[8] = s.off; c.gpr[9] = s.pc; c.gpr[11] = s.po; c.gpr[10] = 6; c.gpr[12] = s.ba & 0xFE000000u; c.gpr[15] = s.pc; c.gpr[16] = s.po; c.gpr[26] = v; c.gpr[31] = 0x80000000u; }
    return false;
}
bool s_net;
uint32_t sum(const uint8_t* p, size_t n) { uint32_t h = 0x811C9DC5u; while (n--) h = (h ^ *p++) * 0x01000193u; return h; }
std::vector<uint8_t> whole(FILE* f) { std::vector<uint8_t> v; if (!f) return v; fseek(f, 0, SEEK_END); v.resize(size_t(ftell(f))); fseek(f, 0, SEEK_SET); if (fread(v.data(), 1, v.size(), f) != v.size()) v.clear(); fclose(f); return v; }
// What playing over the network needs is nearly what the player's own files have: it is put together anew out of two of them and
// the little that is different (net/*.bin, two results in each)
bool made(const char* one, const char* two, const char* from_, std::vector<uint8_t> (&to)[2]) {
    const std::vector<uint8_t> file[2] = {whole(pack_card_file(one)), whole(pack_card_file(two))}, d = whole(fopen(from_, "rb"));
    size_t i = 4; const auto word = [&] { uint32_t v = 0; if (i + 4 <= d.size()) std::memcpy(&v, &d[i], 4); i += 4; return v; };
    if (d.size() < 32 || std::memcmp(d.data(), "LST1", 4)) return false;
    for (auto& f : file) { const uint32_t n = word(), h = word(); if (f.size() != n || sum(f.data(), n) != h) ps3_quit("the pack's files are of another version than playing over the network needs"); }
    for (auto& t : to) {
        const uint32_t n = word(), h = word(); uint32_t pieces = word();
        while (pieces--) {
            const uint32_t from = word(), size = word(), at = from & 0x0FFFFFFFu, which = from >> 28; if (t.size() + size > n) return false;
            if (which == 2) { if (i + size > d.size()) return false; t.insert(t.end(), d.begin() + long(i), d.begin() + long(i + size)); i += size; }
            else { if (which > 1 || at + size > file[which].size()) return false; t.insert(t.end(), file[which].begin() + long(at), file[which].begin() + long(at + size)); }
        }
        if (t.size() != n || sum(t.data(), n) != h) return false;
    }
    return true;
}
bool netLists() {
    std::vector<uint8_t> list[2], menu[2];
    if (!made("/rsbe01.gct", "/boost.gct", PS3_USRDIR "/net/lists.bin", list) || !made("/menu3/data.cmnu", "/menu3/data.cmnu", PS3_USRDIR "/net/menu.bin", menu)) return false;
    if (list[0].size() > LISTS_END - LIST || list[1].size() > LIST - SECOND) return false;
    std::memcpy(ram(LIST), list[0].data(), list[0].size()); std::memcpy(ram(SECOND), list[1].data(), list[1].size());
    ps3_log("[codes] made for the network: %u and %u bytes, a menu of %u\n", unsigned(list[0].size()), unsigned(list[1].size()), unsigned(menu[0].size()));
    // The game itself reads these two from the card later on, and cannot go on without them
    if (!pack_card_put("/rsbe01.gct", "/NETBOOST.GCT", list[1]) || !pack_card_put("/menu3/data.cmnu", "/dnet.cmnu", menu[0])) ps3_quit("no room on the disk for the pack's files for the network");
    // and the list of stages for the network, which is the pack's own first one under another name
    std::vector<uint8_t> stages(4096); FILE* f = pack_card_file("/stage/switch/switch00.rss"); stages.resize(f ? fread(stages.data(), 1, stages.size(), f) : 0); if (f) fclose(f);
    if (stages.empty() || !pack_card_put("/stage/switch/switch00.rss", "/SwitchFF.rss", stages)) ps3_quit("the pack's list of stages is not there");
    return true;
}
bool load(const char* name, uint32_t to, uint32_t room) {
    FILE* f = pack_card_file(name); if (!f) return false;
    const size_t n = fread(ram(to), 1, room, f); fclose(f); ps3_log("[codes] %s: %u bytes at %08x\n", name, unsigned(n), unsigned(to)); return n > 16 && at(to) == HEAD;
}
}
GAME_FUNCTION(0x8000192C, CodesBegin) { const uint64_t t = ticks(); State s; begin(s, false); give(c, s); s_time += ticks() - t;
    if (++s_passes % 3600 == 0) ps3_log("[codes] %.3f ms a pass, %u wild, %u strange; hooks seen: %d%d%d%d\n", double(s_time) / double(s_passes) / 79800.0, unsigned(s_wild), unsigned(s_strange),
        at(0x8068478Cu) >> 26 == 18, at(0x800B99FCu) >> 26 == 18, at(0x806DF23Cu) >> 26 == 18, at(0x806DCEF8u) >> 26 == 18); return false; }  // what the plug-in looks for: other costumes, other stages, special rules, teams
GAME_FUNCTION(0x80001930, CodesNext) { const uint64_t t = ticks(); State s{(c.gpr[15] + c.gpr[4] + 7) & ~7u, c.gpr[6], c.gpr[16], c.gpr[8]}; give(c, s); s_time += ticks() - t; return false; }

void pack_was_read(uint32_t to, uint32_t n) { if (to < LISTS_END && to + n > LISTS) { ps3_fill_places(LISTS, LISTS_END); std::memset(s_kind, 0, sizeof s_kind); } }
void pack_code_came() { forget(); }
// The plug-in's clock is told where the code of the stage lies: a Wii's loader says it to its listeners, and there is none here
void pack_module_came(const char* name, uint32_t code, uint32_t end) { if (s_net && !std::strncmp(name, "st_", 3)) { at(game::STAGE_CODE) = code; at(game::STAGE_CODE + 4) = end; } }
extern "C" const uint8_t ps3_game_code[];
static std::vector<game::Range> s_calls;  // from: the game's address, to: where that is in our code; in the order of the latter
bool pack_caller(uint32_t place, uint32_t* address) {
    const uint32_t h = place - uint32_t(uintptr_t(ps3_game_code));
    const auto e = std::lower_bound(s_calls.begin(), s_calls.end(), h, [](const game::Range& r, uint32_t v) { return r.to < v; });
    if (e == s_calls.end() || e->to != h) return false;
    *address = e->from; return true;
}
void pack_start() {
    pack_card_start();
    const uint32_t* t = ps3_tables_rest(); const uint32_t n = *t++;
    for (uint32_t k = 0; k < n; k++, t += 2) s_laid.push_back({t[0], t[1], {}});
    s_codes = *t++; s_code = reinterpret_cast<const game::Range*>(t);
    t += 2 * s_codes; { const uint32_t calls = *t++; for (uint32_t k = 0; k < calls; k++, t += 2) s_calls.push_back({t[0], t[1]}); std::sort(s_calls.begin(), s_calls.end(), [](auto& x, auto& y) { return x.to < y.to; }); }
    s_net = pack_net_load();  // the lists for playing over the network are nearly the same, and this program is made for one of the two
    if (s_net) { if (!netLists()) ps3_quit("the pack's lists for the network cannot be made"); }
    else {
        if (!load("/rsbe01.gct", LIST, LISTS_END - LIST)) ps3_quit("the pack's files are not there");
        if (!load("/boost.gct", SECOND, LIST - SECOND)) ps3_log("[codes] no second list\n");
    }
    State s; s_install = true;
    begin(s, true); while (walk(s)) s.pc += at(s.pc - 4) * 8;
    s = {SECOND + 8, 0x80000000u, 0x80000000u, 0}; while (walk(s)) s.pc += at(s.pc - 4) * 8;
    s_install = false; forget();
    ps3_fill_places(LISTS, LISTS_END);
    for (auto& l : s_laid) { ps3_fill_places(l.from, l.to); l.is.assign(ram(l.from), ram(l.to)); }
    ps3_log("[codes] %u pieces of code laid down, %u stretches of code in all\n", unsigned(n), unsigned(s_codes));
}
