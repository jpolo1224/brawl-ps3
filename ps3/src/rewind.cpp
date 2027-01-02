// Going back: the game's memory as it was when one of the last frames began, and the frames since then played again. For playing
// over the network without waiting for the other machine's buttons: they are guessed, and when the guess was wrong the frame is
// played again with the right ones.
//
// What a frame changes is put by before it is changed: the converted code looks at a mark for every 128 bytes in front of its
// stores (tools/lift/lift.cpp: plan, note.S), and ours says note(). Going back copies them back, the newest frame's first.
//
// Which memory goes back is sarahkittyy's list (data/Sys/Rollback/gp-v29.json), how it is found (GameplayRollback.cpp), and that a
// frame played again hides the scene's layers (hideScene), come from her online service's program and from its Wii version by
// Hero88go and Seimy (GPL-3.0-or-later).
//
// For now a test without a network: debug/rewind.txt has <frames back> <every so many frames> <1: look for what was not put by>.
#include "game_image.h"
#include "online.h"
#include "ps3_runtime.h"
#include "rewind.h"
#include "rewind_set.inc"
#include <algorithm>
#include <altivec.h>
#include <cstdio>
#include <cstdlib>
#include <malloc.h>
#include <string>
#include <vector>
extern "C" void dirty_mark(uint32_t, uint32_t); extern "C" void* vram_memalign(uint32_t align, uint32_t bytes);
uint64_t kernel_idle(); bool frames_in_match(); void gx_hide(bool);
namespace {
constexpr uint32_t NEXT = CTX + 0x920, LIST = CTX + 0x924, LAST = CTX + 0x928;
constexpr uint32_t ROOM = 72000, SPARE = 14000, KEEP = 10;      // lines there is room for, and how many one frame may need
constexpr uint32_t NEAR = game::R13 - 0x8000u, NEAR_END = game::R13 + 0x8000u;   // what the game reaches from r13 without a mark
constexpr uint32_t GAME_COUNTER = 0x901812A4u;
using Row = vector unsigned char;
struct Span { uint32_t from, to; };
struct Edge { uint32_t line; uint8_t ours[128]; };              // a line that is not all in the set
std::vector<Span> s_set, s_near; std::vector<Edge> s_edges; uint32_t s_edgeBits[2048 / 32];
uint8_t* s_rows; uint32_t* s_list; uint8_t* s_nearKept[KEEP]; uint32_t s_nearSize;
struct Frame { uint32_t number, first, count, file, files; } s_frames[KEEP];
constexpr uint32_t FILES = 40960, FAR = 81920;     // one change of a fighter in main memory; what goes beyond that lies with the graphics chip, slow to read
uint8_t *s_fileRows, *s_farRows; uint32_t* s_fileList; uint32_t s_fileUsed, s_filesMost;   // lines that a file came over: note_file()
bool s_open, s_passing, s_again, s_unseen; unsigned s_waited; uint32_t s_sim, s_now, s_lastBack, s_lost;
bool s_net; int64_t s_numbers[KEEP]; uint32_t s_leave, s_leaveSize, s_sp;      // playing over the network: the session says when
int s_wanted = -1, s_back, s_every, s_check;
uint32_t word(uint32_t a) { return inRam(a, 4) ? uint32_t(at(a)) : 0; }
inline uint8_t& mark(uint32_t line) { return *ram(MARKS | line >> 7); }
inline void row(uint8_t* to, const uint8_t* from) {
    __asm__ volatile("dcbz 0,%0" : : "b"(to) : "memory");
    const Row a = vec_ld(0, from), b = vec_ld(16, from), c = vec_ld(32, from), d = vec_ld(48, from), e = vec_ld(64, from), f = vec_ld(80, from), g = vec_ld(96, from), h = vec_ld(112, from);
    vec_st(a, 0, to); vec_st(b, 16, to); vec_st(c, 32, to); vec_st(d, 48, to); vec_st(e, 64, to); vec_st(f, 80, to); vec_st(g, 96, to); vec_st(h, 112, to);
}
inline uint8_t* fileRow(uint32_t i) { return i < FILES ? s_fileRows + 128 * i : s_farRows + 128 * (i - FILES); }
inline void farRow(uint8_t* to, const uint8_t* from) { for (int i = 0; i < 128; i += 16) vec_st(vec_ld(i, from), i, to); }    // no dcbz: graphics memory has no cache
inline uint32_t edgeBit(uint32_t line) { return (line >> 7) * 2654435761u >> 21; }
const Edge* edge(uint32_t line) {
    const uint32_t b = edgeBit(line); if (!(s_edgeBits[b >> 5] >> (b & 31) & 1)) return nullptr;
    auto it = std::lower_bound(s_edges.begin(), s_edges.end(), line, [](const Edge& e, uint32_t l) { return e.line < l; }); return it != s_edges.end() && it->line == line ? &*it : nullptr;
}

// ---- which memory it is
void less(std::vector<Span>& all, uint32_t from, uint32_t to) {
    std::vector<Span> n; for (const Span& s : all) { const Span a = {s.from, std::min(s.to, from)}, b = {std::max(s.from, to), s.to}; if (a.from < a.to) n.push_back(a); if (b.from < b.to) n.push_back(b); } all.swap(n);
}
void find() {
    s_set.clear(); s_near.clear(); s_edges.clear(); std::memset(s_edgeBits, 0, sizeof s_edgeBits);
    const auto add = [](uint32_t a, uint32_t n) { if (n && n < 0x4000000u && inRam(a, n)) s_set.push_back({a, a + n}); };
    for (uint32_t i = 1; i < 0x48; i++) {
        const uint32_t h = 0x80494958u + 16 * i, name = word(h); if (!inRam(name, 32)) continue;
        for (const char* w : set_heaps) if (!std::strncmp(reinterpret_cast<const char*>(ram(name)), w, 32)) { add(word(h + 4), word(h + 8)); break; }
    }
    uint32_t m = word(0x800030C8u); for (int k = 0; m && k < 64; k++, m = word(m + 4)) {
        const uint32_t table = word(m + 16), n = word(m + 12); if (n > 64) break;
        for (uint32_t i = 0; i < n; i++) { const uint32_t a = word(table + 8 * i); if (a && !(a & 1)) add(a, word(table + 8 * i + 4)); }
    }
    const uint32_t sound = word(0x805A01D0u), heaps = word(sound + 0x2D0), groups = word(sound + 0x18C + 0x14);
    if (inRam(heaps, 0x504)) {
        add(heaps, 0x258); for (uint32_t i = 0; i < 12; i++) add(heaps + 0x258 + 0x2C * i + 0x1C, 0x10); add(heaps + 0x468, 0x504 - 0x468);
        for (uint32_t i = 0; i < 12; i++) if (word(heaps + 0x4A4 + 4 * i) <= 0x1000000u) add(word(heaps + 0x474 + 4 * i), word(heaps + 0x4A4 + 4 * i));
    }
    if (inRam(groups, 4) && word(groups) < 4096) add(groups, 4 + 8 * word(groups));
    for (auto& r : set_add) add(r[0], r[1]);
    // The font of the trophy that talks: that it is made ready. Without it a frame that is played again leaves the font as it came from
    // the disc, and the game reads its tables from anywhere
    add(0x80497DCCu, 0x1C); add(0x805A017Cu, 4); add(0x805A0190u, 1);
    std::sort(s_set.begin(), s_set.end(), [](const Span& a, const Span& b) { return a.from < b.from; });
    std::vector<Span> one; for (const Span& s : s_set) if (!one.empty() && one.back().to >= s.from) one.back().to = std::max(one.back().to, s.to); else one.push_back(s);
    s_set.swap(one); for (auto& r : set_less) less(s_set, r[0], r[0] + r[1]);
    // the block that the game's code and ours share, and the stacks of the game's other threads: what they use of them has no marks
    less(s_set, CTX, CTX + 0xD00); if (s_leaveSize) less(s_set, s_leave, s_leave + s_leaveSize);
    for (uint32_t t = word(0x800000DCu), k = 0; t && k < 64; t = word(t + 0x2FC), k++) {
        const uint32_t top = word(t + 0x304), low = word(t + 0x308); if (!(top > low) || (top >= 0x805B5160u && low < 0x805B5160u)) continue;
        uint32_t in = 0; for (const Span& s : s_set) if (s.from < top && s.to > low) in += std::min(s.to, top) - std::max(s.from, low);
        ps3_log("[rewind] a thread at %08x, stack %08x to %08x: %u bytes of it in the set\n", unsigned(t), unsigned(low), unsigned(top), unsigned(in)); if (in) less(s_set, low, top);
    }
    for (const Span& s : s_set) if (s.from < NEAR_END && s.to > NEAR) s_near.push_back({std::max(s.from, NEAR), std::min(s.to, NEAR_END)});
    less(s_set, NEAR, NEAR_END);
    s_near.push_back({0, 0});     // the main loop's own part of its stack: begin()
    s_nearSize = 0x1000; for (const Span& s : s_near) s_nearSize += s.to - s.from;
}
void eachLine(void (*f)(uint32_t line, const uint8_t* ours)) {     // ours: which bytes, for a line that is not all in the set
    for (size_t i = 0, e = 0; i < s_set.size(); i++) for (uint32_t l = s_set[i].from & ~127u; l < s_set[i].to; l += 128) {
        if (i && l < s_set[i - 1].to) continue;    // it was the last one of the span before
        while (e < s_edges.size() && s_edges[e].line < l) e++;
        f(l, e < s_edges.size() && s_edges[e].line == l ? s_edges[e].ours : nullptr);
    }
}
void edges() {
    for (const Span& s : s_set) for (uint32_t l : {s.from & ~127u, (s.to - 1) & ~127u}) {
        if (s.from <= l && s.to >= l + 128) continue;
        Edge* e = !s_edges.empty() && s_edges.back().line == l ? &s_edges.back() : nullptr; if (!e) { s_edges.push_back({}); e = &s_edges.back(); e->line = l; std::memset(e->ours, 0, 128); }
        for (uint32_t a = std::max(s.from, l); a < std::min(s.to, l + 128); a++) e->ours[a - l] = 1;
    }
    for (const Edge& e : s_edges) { const uint32_t b = edgeBit(e.line); s_edgeBits[b >> 5] |= 1u << (b & 31); }
}

// ---- a frame begins, and the way back to one
void place(uint32_t first) { at(NEXT) = uint32_t(uintptr_t(s_rows + 128 * first)); at(LIST) = uint32_t(uintptr_t(s_list + first)); at(LAST) = uint32_t(uintptr_t(s_list + ROOM)); }
uint32_t used() { return (at(LIST) - uint32_t(uintptr_t(s_list))) / 4; }
void wantAgain(const Frame& f) { for (uint32_t i = 0; i < f.count; i++) { if (i + 8 < f.count) __builtin_prefetch(&mark(s_list[f.first + i + 8]), 1); mark(s_list[f.first + i]) = 0; } for (uint32_t i = 0; i < f.files; i++) mark(s_fileList[f.file + i]) = 0; }
void nears(uint8_t* p, bool back) { for (const Span& s : s_near) { const uint32_t n = s.to - s.from; if (back) std::memcpy(ram(s.from), p, n); else std::memcpy(p, ram(s.from), n); p += n; } }
Frame& frame(uint32_t n) { return s_frames[n % KEEP]; }
// The frames whose lines this one has written over are gone: those it really reached, not all it might have
void reached(uint32_t n) { const Frame& f = frame(n); const uint32_t end = used(); if (f.number == n) for (Frame& x : s_frames) if (x.number != ~0u && x.number != n && x.first < end && x.first + x.count > f.first) x.number = ~0u; }
void finish(uint32_t n) { Frame& f = frame(n); if (f.number != n) return; reached(n); f.count = used() - f.first; f.files = s_fileUsed - f.file; s_filesMost = std::max(s_filesMost, f.files); if (used() >= ROOM) { s_lost++; for (Frame& x : s_frames) x.number = ~0u; } }
void begin(uint32_t n, uint32_t sp) {
    uint32_t first = used(); if (first + SPARE > ROOM) first = 0;
    frame(n) = {n, first, 0, 0, 0}; place(first);
    bool held = false; for (const Frame& x : s_frames) held |= x.number != ~0u && x.files; if (!held) s_fileUsed = 0;   // nobody needs what is in there any more
    frame(n).file = s_fileUsed;
    s_near.back() = {sp, std::min(0x805B5160u, sp + 0x1000u)}; nears(s_nearKept[n % KEEP], false);
}
bool there(uint32_t n, uint32_t to) { for (uint32_t k = n; k != to; k++) if (frame(k).number != k) return false; return true; }
uint32_t back(uint32_t n, uint32_t to) {      // before frame `to`, whose own list is done; back to before frame n
    uint32_t rows = 0; bool came = false; for (uint32_t k = n; k != to; k++) came |= frame(k).files != 0;
    for (uint32_t k = to; k-- != n;) {
        const Frame& f = frame(k); rows += f.count;
        for (uint32_t i = 0; i < f.count; i++) {
            if (i + 6 < f.count) __builtin_prefetch(s_rows + 128 * (f.first + i + 6));
            const uint32_t l = s_list[f.first + i]; const uint8_t* const was = s_rows + 128 * (f.first + i);
            if (const Edge* e = edge(l)) { for (int b = 0; b < 128; b++) if (e->ours[b]) ram(l)[b] = was[b]; } else row(ram(l), was);
            if (came) dirty_mark(l, 128);
        }
        for (uint32_t i = 0; i < f.files; i++) { const uint32_t l = s_fileList[f.file + i]; row(ram(l), fileRow(f.file + i)); dirty_mark(l, 128); }     // its pictures are others again
        wantAgain(f);
    }
    nears(s_nearKept[n % KEEP], true); place(frame(n).first); s_fileUsed = frame(n).file; for (uint32_t k = n; k != to; k++) frame(k).number = ~0u;
    return rows;
}

// ---- was everything put by: a number for every line, before and after
std::vector<uint32_t> s_sums, s_before; uint32_t* s_to;
void sum(uint32_t l, const uint8_t* ours) {
    uint32_t h = 0; if (!ours) { const uint32_t* p = &at(l); for (int i = 0; i < 32; i++) h = h * 0x01000193u + p[i]; } else for (int i = 0; i < 128; i++) if (ours[i]) h = h * 0x01000193u + ram(l)[i];
    *s_to++ = h;
}
void sums(std::vector<uint32_t>& v, uint32_t n) { v.resize(n); s_to = v.data(); eachLine(sum); }
uint32_t s_lines; std::vector<uint32_t> s_new; const uint32_t* s_old; bool s_all; uint32_t s_i, s_differ, s_said; const char* s_what;
const char* heapOf(uint32_t a) { for (uint32_t i = 1; i < 0x48; i++) { const uint32_t h = 0x80494958u + 16 * i, p = word(h + 4); if (p && a - p < word(h + 8) && inRam(word(h), 32)) return reinterpret_cast<const char*>(ram(word(h))); } return "-"; }
void compare(uint32_t l, const uint8_t*) {
    const uint32_t i = s_i++; if (s_old[i] == s_new[i] || (!s_all && mark(l))) return;
    s_differ++; static std::vector<uint32_t> said; static uint32_t saidAll; if (s_all ? saidAll++ > 150 : s_said > 400 || std::find(said.begin(), said.end(), l) != said.end()) return; if (!s_all) { said.push_back(l); s_said++; }
    ps3_log("[rewind] %s %08x (%.20s): %08x %08x %08x %08x %08x %08x %08x %08x\n", s_what, unsigned(l), heapOf(l), unsigned(at(l)), unsigned(at(l + 16)), unsigned(at(l + 32)), unsigned(at(l + 48)), unsigned(at(l + 64)), unsigned(at(l + 80)), unsigned(at(l + 96)), unsigned(at(l + 112)));
}
uint32_t differ(const std::vector<uint32_t>& old, bool all, const char* what) { sums(s_new, s_lines); s_old = old.data(); s_i = s_differ = 0; s_all = all; s_what = what; eachLine(compare); return s_differ; }

// ---- the scene's nine layers and the shadows: not drawn in a frame that nobody sees. The effects still go through, because that is
// when the game frees the ones that are over, and a match depends on it: a Pokemon's place is free for the next one only then. The
// renderer leaves them out (gx_hide). The online makers' own program does the same (ResimHide)
struct Byte { uint32_t at; uint8_t was, now; } s_bytes[24]; unsigned s_byteN;
bool s_hides;
void hide(bool on) {
    if (on == s_hides) return;
    s_hides = on; gx_hide(on);
    if (!on) { for (unsigned i = 0; i < s_byteN; i++) if (const Byte& b = s_bytes[i]; *ram(b.at) == b.now) *ram(b.at) = b.was; s_byteN = 0; return; }
    const uint32_t root = word(0x8059FF80u); if (!inRam(root, 0x510)) return;
    const auto set = [](uint32_t a, uint8_t now) { note(a, 1); s_bytes[s_byteN++] = {a, *ram(a), now}; *ram(a) = now; };
    for (uint32_t k = 0; k < 9; k++) { const uint32_t f = root + 0x399 + 0x18 * k, c = root + 0x4F8 + 2 * k; if (*ram(f) & 0x80) set(f, *ram(f) & 0x7F); if (*ram(c) && *ram(c + 1) < 0x80) set(c + 1, 0xFF); }
    if (*ram(root + 0x464) & 0x40) set(root + 0x464, *ram(root + 0x464) & ~0x40);
}

void stop() { if (!s_open) return; s_open = s_passing = false; hide(false); s_again = false; std::memset(ram(0x8D000000u), 1, 1u << 20); std::memset(ram(0x8D200000u), 1, 1u << 20); ps3_log("[rewind] over, after %u frames\n", unsigned(s_sim)); }
bool open() {
    const uint64_t t = ticks(); find(); edges();
    if (!s_rows) { s_rows = static_cast<uint8_t*>(memalign(128, 128 * ROOM)); s_list = static_cast<uint32_t*>(memalign(128, 4 * ROOM)); }
    for (auto& p : s_nearKept) { std::free(p); p = static_cast<uint8_t*>(memalign(128, s_nearSize)); if (!p) { s_wanted = 0; return false; } }
    if (!s_rows || !s_list) { ps3_log("[rewind] no memory\n"); s_wanted = 0; return false; }
    if (!s_fileRows) { s_fileRows = static_cast<uint8_t*>(memalign(128, 128 * FILES)); s_fileList = static_cast<uint32_t*>(memalign(128, 4 * (FILES + FAR))); if (!s_fileRows || !s_fileList) { std::free(s_fileRows); std::free(s_fileList); s_fileRows = nullptr; s_fileList = nullptr; ps3_log("[rewind] no memory for files\n"); } }
    if (!s_farRows && s_fileRows && !(s_farRows = static_cast<uint8_t*>(vram_memalign(128, 128 * FAR)))) ps3_log("[rewind] no graphics memory for files\n");
    s_fileUsed = 0; place(0); for (Frame& f : s_frames) f = {~0u, 0, 0, 0, 0};
    s_lines = 0; eachLine([](uint32_t l, const uint8_t*) { mark(l) = 0; s_lines++; });
    rewind_sounds_reset(); s_open = true; s_sim = s_now = s_lastBack = 0; uint32_t size = 0; for (const Span& s : s_set) size += s.to - s.from;
    ps3_log("[rewind] %u places, %.1f MB, %u edges, %u bytes near; found in %.2f ms\n", unsigned(s_set.size()), size / 1048576.0, unsigned(s_edges.size()), unsigned(s_nearSize - 0x1000), double(ticks() - t) / 79800.0);
    if (s_check) sums(s_sums, s_lines);
    return true;
}
struct Mean { double all; uint32_t n; float most; void add(uint64_t t) { const double v = double(t) / 79800.0; all += v; n++; most = std::max(most, float(v)); } double is() const { return n ? all / n : 0; } } s_frameCost, s_againCost, s_beginCost, s_backCost; uint32_t s_rowsAll, s_rowsMost, s_frameN;
}
// A file is about to come over this: a fighter that changes into another gets megabytes, more than a frame has room for, so they have
// a place of their own. What was there has to come back: going back to before the change, the old fighter needs it
void note_file(uint32_t a, uint32_t n) {
    if (!s_open || a - 0x80000000u >= 0x14000000u || !n) return;
    const uint32_t most = s_farRows ? FILES + FAR : FILES;
    for (uint32_t l = a & ~127u, end = a + n; l < end; l += 128) {
        if (mark(l)) continue;
        if (!s_fileRows || s_fileUsed >= most || edge(l)) { note_line(l); continue; }
        mark(l) = 1; s_fileList[s_fileUsed] = l; (s_fileUsed < FILES ? row : farRow)(fileRow(s_fileUsed), ram(l)); s_fileUsed++;
    }
    __asm__ volatile("sync" : : : "memory");
}
void note_line(uint32_t l) {
    const uint32_t i = at(LIST); if (i >= at(LAST)) return; mark(l) = 1; at(i) = l; at(LIST) = i + 4; uint8_t* const to = ram(at(NEXT)); at(NEXT) += 128; row(to, ram(l));
}
// ---- for a match over the network. What the session calls a frame's number is that of the last one that is done: what it keeps is
// the game as it is between that one and the next
extern "C" char rewind_noted_at[];     // tools/link.sh: 1 when the game's code was converted with the marks in front of its stores
bool noted() { uintptr_t v = uintptr_t(rewind_noted_at); __asm__("" : "+r"(v)); return v != 0; }
int online_back_most() {
    if (!s_rows) { s_rows = static_cast<uint8_t*>(memalign(128, 128 * ROOM)); s_list = static_cast<uint32_t*>(memalign(128, 4 * ROOM)); }
    return s_rows && s_list && noted() ? int(KEEP) - 2 : 0;
}
bool online_back_open(uint32_t leave, uint32_t size) {
    stop(); s_leave = leave; s_leaveSize = size; s_check = 0; s_net = online_back_most() && open(); if (s_net) for (int64_t& n : s_numbers) n = INT64_MIN;
    return s_net;
}
void online_back_close() { if (s_net) { ps3_log("[rewind] at most %u lines a frame and %u of files, %u frames had more than there is room for\n", unsigned(s_rowsMost), unsigned(s_filesMost), unsigned(s_lost)); s_rowsMost = s_filesMost = s_lost = 0; stop(); s_net = false; s_leaveSize = 0; } }
void online_back_keep(int64_t number) {
    if (!s_net) return;
    if (s_passing) { finish(s_sim); wantAgain(frame(s_sim)); s_rowsMost = std::max(s_rowsMost, frame(s_sim).count); s_sim++; }
    // The session runs a frame before it keeps its first: what that one wrote has to be put by anew from here on
    else { for (uint32_t i = 0, n = used(); i < n; i++) mark(s_list[i]) = 0; for (uint32_t i = 0; i < s_fileUsed; i++) mark(s_fileList[i]) = 0; place(0); s_fileUsed = 0; }
    begin(s_sim, s_sp); s_numbers[s_sim % KEEP] = number; s_passing = true;
}
int online_back_find(int64_t number) {
    if (!s_net || !s_passing) return -1;
    reached(s_sim);
    for (uint32_t k = s_sim, n = 0; n < KEEP && frame(k).number == k; k--, n++) if (s_numbers[k % KEEP] == number) return int(n);
    return -1;
}
bool online_back_to(int kept) {
    if (!s_net || !s_passing || kept < 1 || !there(s_sim - kept, s_sim + 1)) return false;
    const uint32_t to = s_sim - kept; finish(s_sim); if (!there(to, s_sim + 1)) return false;
    gx_catch_up(); back(to, s_sim + 1); begin(s_sim = to, s_sp); return true;
}
void online_back_again(bool on) { if (s_net) s_again = on; }
void online_back_unseen(bool on) { s_unseen = on; }
uint64_t online_idle() { return kernel_idle(); }
void online_note(uint32_t address, uint32_t size) { note(address, size); }
bool rewind_net(uint32_t sp) { s_sp = sp; return s_net; }
// The frame that the session runs now: the one behind the last it kept
void rewind_net_frame() { if (s_net && s_passing) rewind_sounds_begin(uint32_t(s_numbers[s_sim % KEEP] + 1)); }
bool rewind_net_calls(CpuContext& c) { return s_net && rewind_calls(c, &s_waited); }

bool rewind_holds(uint32_t a) {
    const auto it = std::upper_bound(s_set.begin(), s_set.end(), a, [](uint32_t x, const Span& s) { return x < s.from; }); if (it != s_set.begin() && a < it[-1].to) return true;
    for (const Span& s : s_near) if (a >= s.from && a < s.to) return true;
    return false;
}
bool rewind_again() { return s_again; }
void rewind_hide(bool on) { hide(on && (s_again || s_unseen)); }
bool rewind_unseen() { return s_again || s_unseen; }
bool rewind_top(CpuContext& c) {
    if (s_wanted < 0) { FILE* f = std::fopen(PS3_USRDIR "/debug/rewind.txt", "r"); s_wanted = f && std::fscanf(f, "%d %d %d", &s_back, &s_every, &s_check) >= 2; if (f) std::fclose(f); if (s_wanted) s_back = std::min(std::max(s_back, 0), int(KEEP) - 2); }
    if (!s_wanted || s_net) return false;
    static uint64_t from, idle; const uint64_t here = ticks(), rest = kernel_idle();
    if (!frames_in_match() || word(GAME_COUNTER) < 60) { stop(); return false; }
    if (!s_open && !open()) return false;
    if (s_passing) {
        if (rewind_calls(c, &s_waited)) return true;
        const uint64_t took = (here - from) - (rest - idle); finish(s_sim);
        const uint32_t n = frame(s_sim).count; s_rowsAll += n; s_frameN++; s_rowsMost = std::max(s_rowsMost, n); (s_again ? s_againCost : s_frameCost).add(took);
        if (s_check && s_sim < 400) { const uint32_t d = differ(s_sums, false, "not put by:"); if (d) ps3_log("[rewind] frame %u: %u lines were not put by\n", unsigned(s_sim), unsigned(d)); s_sums.swap(s_new); }
        wantAgain(frame(s_sim)); s_sim++;
        if (s_again && s_sim == s_now) {
            s_again = false;
            if (s_check) { const uint32_t d = differ(s_before, true, "came out otherwise:"); ps3_log("[rewind] back %d from %u: %u lines came out otherwise\n", s_back, unsigned(s_now), unsigned(d)); }
        }
        if (s_frameN >= 600) {
            ps3_log("[rewind] a frame %.2f ms (most %.2f), played again %.2f (most %.2f), beginning %.3f, going back %.3f; %u lines a frame, most %u; lost %u, waited %u\n", s_frameCost.is(), s_frameCost.most, s_againCost.is(), s_againCost.most, s_beginCost.is(), s_backCost.is(), unsigned(s_rowsAll / s_frameN), unsigned(s_rowsMost), unsigned(s_lost), s_waited);
            s_frameCost = s_againCost = s_beginCost = s_backCost = {}; s_rowsAll = s_rowsMost = s_frameN = 0;
        }
    }
    if (!s_again && s_back && s_sim >= uint32_t(s_back) + 10 && s_sim - s_lastBack >= uint32_t(s_every) && there(s_sim - s_back, s_sim)) {
        if (s_check) sums(s_before, s_lines);
        gx_catch_up(); const uint64_t t = ticks(); back(s_sim - s_back, s_sim); s_backCost.add(ticks() - t);
        s_now = s_lastBack = s_sim; s_sim -= s_back; s_again = true; if (s_check) sums(s_sums, s_lines);
    }
    const uint64_t t = ticks(); begin(s_sim, c.gpr[1]); s_beginCost.add(ticks() - t);
    rewind_sounds_begin(s_sim); s_passing = true; idle = kernel_idle(); from = ticks();
    return false;
}
