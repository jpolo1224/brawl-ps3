// frame <disc folder> <memory from 80000000> <memory from 90000000> [frames]: the game goes on for some pictures from a recorded
// memory, instruction by instruction as a Wii does it. Where it comes to a function that ours can do (game::FIRST), ours does it
// on a copy, and all it has written and the answer must be the same: with the arguments and the data of a real match.
#define main sim_main
#include "sim.cpp"
#undef main
#include <map>
#include <set>
#include <chrono>
static vector<uint8_t> A1, A2, LC(0x4000), GP(0x100); static uint8_t s_none[16];
static vector<uint8_t> CHIP(1 << 26); static size_t s_chip;     // what goes to the graphics chip, byte after byte
// the pages that have been asked for since the last look: only they can have changed
static vector<uint8_t> s_seen(0x20000); static vector<u32> s_pages; static void see(u32 a) { const u32 p = (a >> 12 & 0xFFFF) | (a >> 28 == 9) << 16; if (!s_seen[p]) { s_seen[p] = 1; s_pages.push_back(p); } }
// CACHE=<converted folder>: what a PS3's caches would miss of a frame: 32 KB for code (2 ways), 32 KB for data (4), 512 KB for both (8).
// Every second frame is as one that is played again (the scene hidden). Waits for memory are most of a frame's time there.
struct Cache { u32 sets, ways; vector<u32> tag; vector<uint64_t> at; uint64_t now = 0; Cache(u32 size, u32 w) : sets(size / 128 / w), ways(w), tag(sets * w, ~0u), at(sets * w) {}
    bool touch(u32 line) { u32 s = line % sets * ways, old = s; now++; for (u32 i = s; i < s + ways; i++) { if (tag[i] == line) { at[i] = now; return true; } if (at[i] < at[old]) old = i; } tag[old] = line; at[old] = now; return false; } };
// SKIP=<places>: functions a frame that is played again leaves out; what the match comes to (SUMS) must stay the same
static bool s_replay; static long long s_skipped; static const set<u32> s_skips = [] { set<u32> r; if (const char* e = getenv("SKIP")) for (char* q = const_cast<char*>(e); *q;) { r.insert(strtoul(q, &q, 16)); while (*q == ',' || *q == ' ') q++; } return r; }();
// STALE=1: after going back and playing again, which bytes are not what they were, and does the game's own half of a frame (not its
// drawing) ever read one of them before it writes it? Then leaving something out would tell in a match
static bool s_stale; static unordered_map<u32, u32> s_bad; static map<pair<u32, u32>, long> s_reads; static u32 s_pcNow; static bool s_stores_; static int s_size;
static void touched(u32 a) { auto q = s_bad.find(a & ~31u); if (q == s_bad.end()) return; u32 m = 0; for (int b = 0; b < s_size; b++) if ((a & 31) + b < 32) m |= 1u << ((a & 31) + b); if (!(q->second & m)) return; if (s_stores_) { q->second &= ~m; if (!q->second) s_bad.erase(q); } else s_reads[{s_pcNow, a & ~31u}]++; }
static bool s_cached = getenv("CACHE") != nullptr, s_live; static Cache I1(32768, 2), D1(32768, 4), L2(524288, 8); struct Miss { long long ins, i1, d1, i2, d2, frames; }; static Miss s_miss[2]; static int s_kind; static vector<u32> s_host; static u32 s_pc;
static std::map<u32, long> s_missAt[2][2]; static u32 s_dline = ~0u, s_iline = ~0u;
static void data(u32 a) { const u32 l = a >> 7; if (l == s_dline) return; s_dline = l; if (D1.touch(l)) return; s_miss[s_kind].d1++; if (!L2.touch(l)) { s_miss[s_kind].d2++; s_missAt[s_kind][1][s_pc >> 6]++; } }
static void code_(u32 h) { const u32 l = h >> 7; if (l == s_iline) return; s_iline = l; if (I1.touch(l)) return; s_miss[s_kind].i1++; if (!L2.touch(l)) { s_miss[s_kind].i2++; s_missAt[s_kind][0][s_pc >> 6]++; } }
static uint8_t* spot(u32 a) { if (s_live) data(a); if (s_stale) touched(a); if (a - 0x80000000u < 0x20000000u) { see(a); if ((a & 4095) > 3500) see(a + 4095); } if (a - 0x80000000u < A1.size()) return &A1[a - 0x80000000u]; if (a - 0x90000000u < A2.size()) return &A2[a - 0x90000000u]; if (a - 0xE0000000u < LC.size()) return &LC[a - 0xE0000000u]; if (a >> 8 == 0xCC0080) return &CHIP[s_chip++ & (CHIP.size() - 1)]; char t[40]; snprintf(t, 40, "memory at %08X", a); throw Bad{t}; }
static uint8_t* ram(u32 a) { return spot(a); }
// WROTE=<file>: which 128 bytes each half of a frame (0: the game's step, 1: its drawing) writes to, and with how many stores
static FILE* s_wrote = getenv("WROTE") ? fopen(getenv("WROTE"), "wb") : nullptr; static std::map<u32, u32> s_lines; static long long s_stores;
static void wrote(u32 a, int n) { if (a - 0x80000000u >= 0x14000000u) return; s_stores++; s_lines[a >> 7]++; if ((a + n - 1) >> 7 != a >> 7) s_lines[(a + n - 1) >> 7]++; }
// what noting each store would take: not those next to the stack's or a small-data register, nor in the stack; and of the rest
// not the ones where the same straight piece of code has just noted the same 128 bytes from the same register
static long long s_plain, s_fixed, s_stack, s_need, s_again; static u32 s_last[4], s_lastAt; static int s_lastN;
template <class I> static void note_kind(const I& i, u32 pc, u32 sp, u32 a) {
    s_plain++; if (i.op >= 36 && i.op != 31 && (i.a == 13 || i.a == 2)) { s_fixed++; return; } if (i.op >= 36 && i.a == 1) { s_stack++; return; } if (a >= 0x805A5160u && a < 0x805B5160u) s_again += 0, s_need++; else s_need++;
    if (pc - s_lastAt < 64) { for (u32 l : s_last) if (l == a >> 7) { s_again++; s_lastAt = pc; return; } } else for (u32& l : s_last) l = 0;
    s_last[s_lastN++ & 3] = a >> 7; s_lastAt = pc; }
static void wrote_out(int f, int half, long long ins) { if (!s_wrote) return; fprintf(s_wrote, "F %d %d %lld %lld\n", f, half, ins, s_stores); for (auto& l : s_lines) fprintf(s_wrote, "%x %u\n", l.first << 7, l.second); s_lines.clear(); s_stores = 0; fprintf(s_wrote, "K %lld %lld %lld %lld %lld\n", s_plain, s_fixed, s_stack, s_need, s_again); s_plain = s_fixed = s_stack = s_need = s_again = 0; }
#define FAST_TEST
using std::uint32_t; using std::uint64_t;
namespace ours {
#include "vmx_host.h"
struct Words { uint8_t b[16]; Words(u32 a, u32 b_, u32 c, u32 d) { u32 v[4] = {a, b_, c, d}; for (int i = 0; i < 4; i++) big<u32>(b + 4 * i, v[i]); } operator const u32*() const { return reinterpret_cast<const u32*>(b); } };
#include "../../out/lift/fast_math_host.inc"
inline u32 r8(u32 a) { return *spot(a); } inline u32 r16(u32 a) { return at<uint16_t>(a); } inline u32 r32(u32 a) { return at<u32>(a); }
inline void w8(u32 a, u32 v) { *spot(a) = uint8_t(v); } inline void w16(u32 a, u32 v) { at<uint16_t>(a) = uint16_t(v); } inline void w32(u32 a, u32 v) { at<u32>(a) = v; }
inline void soon(u32) {}
static vector<uint8_t> s_sent; struct Fifo { vector<uint8_t> o; void end() { s_sent.insert(s_sent.end(), o.begin(), o.end()); o.clear(); } void b(u32 v) { o.push_back(uint8_t(v)); } void h(u32 v) { b(v >> 8); b(v); } void w(u32 v) { h(v >> 16); h(v); } void bp(u32 v) { b(0x61); w(v); } void xf(u32 r, u32 v) { b(0x10); w(r); w(v); } };
inline double root(double x) { return sqrt(x); }
#include "../../ps3/src/fast_big.cpp"
namespace draws {
#include "../../ps3/src/fast_draw.cpp"
}
}
// ---- ours against the game's: ours goes first, on the memory itself; what it wrote is noted and put back
typedef uint64_t Any(u32, u32, u32, u32, u32, u32, u32, u32, u32); typedef u32 Loop(u32, u32, u32, u32, u32, u32, u32, u32);
struct Ours { const char* name; u32 at; Any* whole; Loop* loop; const u32* to; uint32_t (*turns)(uint32_t*, uint32_t); vector<int> keeps; }; static const Ours OURS[] = {
    {"light set", 0x8019EBACu, ours::fast_light_set}, {"skin", 0x801A3D68u, ours::fast_skin}, {"bone of an animation", 0x8019B74Cu, ours::fast_bone_of}, {"bone of a mix", 0x8019A874u, ours::fast_mixed_bone}, {"bone", 0x801A85D8u, ours::fast_bone},
    {"material", 0x801A1A8Cu, nullptr, ours::draws::fast_material, game::HOOK_TO[0]}, {"colours", 0x801A1D2Cu, nullptr, ours::draws::fast_colours, game::HOOK_TO[1]}, {"shape", 0x801A1ED8u, nullptr, ours::draws::fast_shape, game::HOOK_TO[2]},
    {"some bones", 0x80047048u, nullptr, nullptr, game::LOOP_TO[0], ours::fast_some_bones, {19, 16}}, {"all bones", 0x801A534Cu, nullptr, nullptr, game::LOOP_TO[1], ours::fast_all_bones, {20, 17, 29}}, {"shapes", 0x801A60C4u, nullptr, nullptr, game::LOOP_TO[2], ours::draws::fast_shapes, {22, 25}}, {"sorted shapes", 0x801A6358u, nullptr, nullptr, game::LOOP_TO[3], ours::draws::fast_sorted_shapes, {21, 22, 23}},
    {"cameras", 0x801AC838u, nullptr, ours::fast_cameras, game::HOOK_TO[3]}, {"lights", 0x801AC8ACu, nullptr, ours::fast_lights, game::HOOK_TO[4]}};
static vector<uint8_t> K1, K2;       // the memory as it was
struct Diff { u32 a; uint8_t was, now; };
template <class F> static void differ(F f) { const vector<u32> pages = s_pages; for (u32 q : pages) { const int m = q >> 16; auto& A = m ? A2 : A1; auto& K = m ? K2 : K1; const u32 base = m ? 0x90000000u : 0x80000000u; if (size_t p = size_t(q & 0xFFFF) << 12; p < A.size()) { const size_t n = min<size_t>(4096, A.size() - p); if (memcmp(&A[p], &K[p], n)) for (size_t i = p; i < p + n; i++) if (A[i] != K[i]) f(base + u32(i), K[i], A[i]); } } }
struct Trial { u32 w[32]; uint64_t gives = 0; const Ours* o = nullptr; vector<Diff> ours; vector<uint8_t> sent; vector<u32> ends; u32 back = 0, sp = 0, answer = 0; size_t chip = 0; long long at = 0; };
struct Score { long ran = 0, left = 0, wrong = 0; long long steps = 0; }; static map<string, Score> s_score;
static vector<uint8_t> file(const char* n) { vector<uint8_t> b; if (FILE* f = fopen(n, "rb")) { fseek(f, 0, 2); b.resize(ftell(f)); fseek(f, 0, 0); if (fread(b.data(), 1, b.size(), f) != b.size()) b.clear(); fclose(f); } return b; }
static const char* s_only = getenv("ONLY"); static bool s_test = getenv("TEST") != nullptr;
int main(int c, char** v) {
    static Lift L; if (c < 4 || !L.load(v[1])) return 1; L.run(); A1 = file(v[2]); A2 = file(v[3]); if (A1.empty() || A2.empty()) return 1; const int frames = c > 4 ? atoi(v[4]) : 1;
    // RAW=1: a memory from elsewhere (a Wii's, an emulator's), whose modules lie where it put them: its own code runs
    if (getenv("RAW")) { L.mem.assign(0x14000000u, 0); memcpy(L.mem.data(), A1.data(), A1.size()); memcpy(&L.mem[0x10000000u], A2.data(), A2.size()); fill(L.index.begin(), L.index.end(), 0); fill(L.save.begin(), L.save.end(), 0); }
    if (c > 5) { auto im = file(v[5]); if (im.size() >= L.mem.size()) { memcpy(L.mem.data(), im.data(), L.mem.size()); if (im.size() > A1.size()) A1.insert(A1.end(), im.begin() + A1.size(), im.end()); for (u32 k = 0x1C7450; k < 0x1C745C; k++) A1[k] = im[k]; /* the recording is older than this fix */ } else { puts("image too small"); return 1; } }
    static vector<u32> none; Run R(L, none, 1); R.gm.flat = spot; for (u32& x : R.g.gq) x = 0; const u32 kinds[8] = {0, 0, 0x40004, 0x50005, 0x60006, 0x70007, 0x05070507, 0x08070807}; for (int i = 0; i < 8; i++) R.g.gq[i] = kinds[i]; R.g.gk = 0xFF;
    for (u32 a = 0; a < 8; a++) L.entries.size(); using namespace ours; const u32 sched = r32(game::SDA - 17336); u32 app = 0;
    for (u32 a = 0x80400000u; a < 0x80700000u && !app; a += 4) if (r32(a) == sched && r32(a - 4) >> 24 == 0x80 && (r32(a + 20) >> 16) < 0x10000 && a - 216 >= 0x805B4FD0u) app = a - 216;
    setvbuf(stdout, nullptr, _IOLBF, 0); printf("application %08X, its tasks %08X\n", app, sched); if (!app) return 1;
    map<u32, long> count, outs; long long steps = 0; string why; map<u32, long long> selfs;
    struct Fn { long calls = 0; long long own = 0, all = 0; }; unordered_map<u32, Fn> fns; struct Up { u32 fn, back; long long at; bool outer; }; vector<Up> up; unordered_map<u32, int> open; map<pair<u32, u32>, pair<long, long long>> edges;
    auto down = [&](size_t to) { while (up.size() > to) { Up& t = up.back(); Fn& f = fns[t.fn]; if (!--open[t.fn]) f.all += steps - t.at; if (up.size() > 1) { auto& e = edges[{up[up.size() - 2].fn, t.fn}]; e.first++; e.second += steps - t.at; } up.pop_back(); } };
    auto into = [&](u32 fn, u32 back) { fns[fn].calls++; open[fn]++; up.push_back({fn, back, steps, false}); };
    auto call = [&](u32 pc, u32 a, u32 b) {
        Cpu& g = R.g; for (int i = 0; i < 32; i++) g.r[i] = 0; g.r[1] = 0x80004000u - 0x100; g.r[1] = 0x93FF0000u; g.r[2] = game::SDA2; g.r[13] = game::SDA; g.r[3] = a; g.r[4] = b; g.cr = 0; g.lr = 0x80000100u; const long long from = steps; static u32 trail[64]; Trial T; size_t n = 0; down(0); into(pc, 0x80000100u);
        while (pc != 0x80000100u) {
            if (s_live) { s_pc = pc; s_miss[s_kind].ins++; if (const u32 k = (pc - 0x80000000u) >> 2; k + 1 < s_host.size() && s_host[k]) { const u32 h = s_host[k], n = s_host[k + 1]; code_(h); if (n > h + 4 && n - h < 256) code_(n - 4); } }
            if (s_stale) { s_pcNow = pc; s_stale = false; u32 w_ = 0; if (pc - game::MEM1 < L.mem.size()) w_ = game::be32(&L.mem[pc - game::MEM1]); const u32 o_ = w_ >> 26, x_ = w_ >> 1 & 1023; s_stores_ = (o_ >= 36 && o_ <= 39) || o_ == 44 || o_ == 45 || o_ == 47 || (o_ >= 52 && o_ <= 55) || o_ == 60 || o_ == 61 || (o_ == 31 && (x_ == 151 || x_ == 183 || x_ == 215 || x_ == 247 || x_ == 407 || x_ == 439 || x_ == 1014 || x_ == 983 || x_ == 663));
                s_size = o_ == 31 && x_ == 1014 ? 32 : o_ == 34 || o_ == 35 || o_ == 38 || o_ == 39 || (o_ == 31 && (x_ == 87 || x_ == 215)) ? 1 : o_ == 40 || o_ == 41 || o_ == 42 || o_ == 44 || o_ == 45 || (o_ == 31 && (x_ == 279 || x_ == 343 || x_ == 407)) ? 2 : o_ == 50 || o_ == 51 || o_ == 54 || o_ == 55 ? 8 : 4; s_stale = true; }
            if (s_replay && !s_skips.empty() && s_skips.count(pc)) { s_skipped++; pc = u32(g.lr); continue; }
            if (++steps - from > 8000000) { why = "no end"; break; } trail[n++ & 63] = pc; if (up.size() > 1 && pc == up.back().back) down(up.size() - 1); fns[up.back().fn].own++;
            const auto same = [&] { for (int k : T.o->keeps) if (T.w[k] != u32(g.r[k])) return false; return true; };   // a loop comes by the same place at every turn
            if (T.o && pc == T.back && u32(g.r[1]) == T.sp && same()) {
                Score& k = s_score[T.o->name]; k.steps += steps - T.at; map<u32, uint8_t> mine; for (auto& d : T.ours) mine[d.a] = d.now; bool ok = true; int shown = 0; char t[160];
                auto say = [&](u32 a, int want, int got) { if (!(a & 3) && !((want | got) & 127) && !((r32(a) | r32(a)) & 0x7FFFFFFFu)) return; /* a zero is a zero */ ok = false; if (k.wrong < 4 && shown++ < 12) { snprintf(t, 160, "  %s, call %ld: at %08X the game's %02X, ours %02X\n", T.o->name, k.ran, a, want, got); fputs(t, stdout); } };
                differ([&](u32 a, uint8_t was, uint8_t now) { if (a - (T.sp - 0x3000) < (T.o->to ? 0x30C0u : 0x3008u)) return; for (auto& e : T.ends) if (a >= e && a < ((e + 31) & ~31u)) return; /* the game copies whole lines */ auto e = mine.find(a); const int got = e == mine.end() ? was : e->second; if (e != mine.end()) mine.erase(e); if (got != now) say(a, now, got); });
                for (auto& e : mine) if (e.first - (T.sp - 0x3000) >= (T.o->to ? 0x30C0u : 0x3008u)) say(e.first, K1[0] * 0 + (e.first < 0x90000000u ? K1[e.first - 0x80000000u] : K2[e.first - 0x90000000u]), e.second);
                const size_t n = s_chip - T.chip; if (n != T.sent.size() || memcmp(&CHIP[T.chip & (CHIP.size() - 1)], T.sent.data(), n)) { ok = false; printf("  %s, call %ld: %zu bytes to the chip, ours %zu, or others\n", T.o->name, k.ran, n, T.sent.size()); }
                if (!T.o->to && T.o->at != 0x8019EBACu && T.o->at != 0x801A3D68u && u32(T.gives) != u32(g.r[3])) { ok = false; if (k.wrong < 4) printf("  %s, call %ld: the game answers %08X, ours %08X\n", T.o->name, k.ran, u32(g.r[3]), u32(T.gives)); }
                if (!ok) k.wrong++; T.o = nullptr;
            }
            if (s_test && !T.o) for (auto& o : OURS) if (pc == o.at && (!s_only || !strcmp(s_only, o.name))) {
                Score& k = s_score[o.name]; k.ran++; if (K1.empty()) { K1 = A1; K2 = A2; } else differ([&](u32 a, uint8_t, uint8_t now) { (a < 0x90000000u ? K1[a - 0x80000000u] : K2[a - 0x90000000u]) = now; }); for (u32 q : s_pages) s_seen[q] = 0; s_pages.clear();
                s_sent.clear(); u32 x[8]; u32 w[32]; for (int i = 0; i < 32; i++) w[i] = u32(g.r[i]); for (int i = 0; i < 8; i++) x[i] = u32(g.r[(o.loop ? 25 : 3) + i]); if (o.loop) x[7] = u32(g.r[1]);
                const uint64_t r = o.turns ? o.turns(w + 14, u32(g.r[1])) : o.loop ? o.loop(x[0], x[1], x[2], x[3], x[4], x[5], x[6], x[7]) : o.whole(x[0], x[1], x[2], x[3], x[4], x[5], x[6], x[7], u32(g.r[1]));
                if (o.to ? r == 0 : r == ~0ull) { k.left++; differ([&](u32 a, uint8_t, uint8_t) { printf("  %s wrote at %08X and left it\n", o.name, a); k.wrong++; }); break; }
                T.ends.clear(); if (o.at == 0x801A3D68u) { T.ends = {x[0] + 48 * x[4]}; if (x[1]) T.ends.push_back(x[1] + 36 * x[4]); if (x[7]) T.ends.push_back(x[7] + 48 * x[4]); }
                T.ours.clear(); differ([&](u32 a, uint8_t was, uint8_t now) { T.ours.push_back({a, was, now}); }); for (auto& d : T.ours) *spot(d.a) = d.was;
                static const bool fault = getenv("FAULT") != nullptr; if (fault && k.ran % 50 == 7 && !T.ours.empty()) T.ours.back().now ^= 1;   // is a wrong byte found?
                T.sent = s_sent; T.chip = s_chip; T.o = &o; T.back = o.to ? o.to[r - 1] : u32(g.lr); T.sp = u32(g.r[1]); T.at = steps; T.gives = r; memcpy(T.w, w, sizeof w); break;
            }
            static const bool s_own = getenv("OWN") != nullptr; bool done = false;                  // ours does it, and the game goes on
            if (s_own) for (auto& o : OURS) if (pc == o.at) {
                s_sent.clear(); u32 x[8]; u32 w[32]; for (int i = 0; i < 32; i++) w[i] = u32(g.r[i]); for (int i = 0; i < 8; i++) x[i] = u32(g.r[(o.loop ? 25 : 3) + i]); if (o.loop) x[7] = u32(g.r[1]);
                const uint64_t r = o.turns ? o.turns(w + 14, u32(g.r[1])) : o.loop ? o.loop(x[0], x[1], x[2], x[3], x[4], x[5], x[6], x[7]) : o.whole(x[0], x[1], x[2], x[3], x[4], x[5], x[6], x[7], u32(g.r[1]));
                Score& k = s_score[o.name]; k.ran++; if (o.to ? r == 0 : r == ~0ull) { k.left++; break; }
                for (uint8_t b : s_sent) CHIP[s_chip++ & (CHIP.size() - 1)] = b; if (!o.to) g.r[3] = r; if (o.turns) for (int i = 14; i < 32; i++) g.r[i] = w[i]; pc = o.to ? o.to[r - 1] : u32(g.lr); done = true; break;
            }
            if (done) continue;
            if (pc == 0x801D7974u || pc == 0x801D7950u) { const u32 to = u32(g.r[3]), at = u32(g.r[4]), k = (u32(g.r[5]) & 127 ? u32(g.r[5]) & 127 : 128) * 32; if (s_stale) { for (u32 i = 0; i < k; i += 32) { auto q = s_bad.find((at & ~31u) + i); if (q == s_bad.end()) s_bad.erase((to & ~31u) + i); else { const u32 m = q->second; s_bad[(to & ~31u) + i] = m; } } const bool was = s_stale; s_stale = false; for (u32 i = 0; i < k; i++) *spot((to & ~31u) + i) = *spot((at & ~31u) + i); s_stale = was; } else for (u32 i = 0; i < k; i++) *spot((to & ~31u) + i) = *spot((at & ~31u) + i); pc = u32(g.lr); continue; }
            if (pc == 0x801E187Cu || pc == 0x801F0A30u || pc == 0x801F0AF0u || pc == 0x801E892Cu || pc == 0x80023AE4u || pc == 0x801D7AE4u) { pc = u32(g.lr); continue; }   // the graphics chip is through, and the screen has moved on
            if (pc == 0x801E1790u || pc == 0x801E0A80u) { printf("  waits at %08X, called from %08X\n", pc, u32(g.lr)); why = "waits"; break; }
            if (pc - game::MEM1 >= L.mem.size() || pc < 0x80001000u) { char t[40]; snprintf(t, 40, "went to %08X", pc); why = t; break; }
            const u32 w = game::be32(&L.mem[pc - game::MEM1]); D i(w); count[pc]++;
            if (w == 0x44000002u || (w & 0xFC0007FEu) == 0x7C000124u) { pc += 4; continue; } if ((w & 0xFC0007FEu) == 0x7C0000A6u) { g.r[i.d] = 0x8000; pc += 4; continue; }
            if (i.op == 31 && i.x == 371) { g.r[i.d] = u32(steps / 12); pc += 4; continue; }                                       // the clock
            if (i.op == 31 && i.x == 339) if (const int n = (w >> 16 & 31) | (w >> 6 & 0x3E0); n >= 912 && n < 920) { g.r[i.d] = g.gq[n - 912]; pc += 4; continue; }
            if (const u32 x = w >> 1 & 63; i.op == 4 && (x == 6 || x == 7 || x == 38 || x == 39)) {   // packed, with the place in two registers
                const u32 at = (i.a ? u32(g.r[i.a]) : 0) + u32(g.r[i.b]), k = (x & 1 ? 60u : 56u) << 26 | u32(i.d) << 21 | 12u << 16 | (w >> 10 & 1) << 15 | (w >> 7 & 7) << 12; for (int q = 0; q < 4; q++) L.mem[0x200 + q] = uint8_t(k >> (24 - 8 * q));
                const u64 was = g.r[12]; g.r[12] = at; try { R.guest(0x80000200u); } catch (Out&) { char t[120]; snprintf(t, 120, "packed at %08X, format %08X, last %08X", at, u32(g.gq[w >> 7 & 7]), R.last); why = t; break; } g.r[12] = was; if (x > 32) g.r[i.a] = at; pc += 4; R.gw.clear(); continue; }
            const u32 at_ = pc; try { pc = R.guest(pc); if (w & 1 && (i.op == 18 || i.op == 16 || i.op == 19) && pc != at_ + 4) into(pc, at_ + 4); }
            catch (Out&) { outs[pc]++; if (i.op >= 32 && i.op <= 55) { if (i.op < 36 || (i.op > 39 && i.op < 44)) g.r[i.d] = 0; pc += 4; } else if (i.op == 31) { if (i.x == 339 || i.x == 23 || i.x == 87 || i.x == 279) g.r[i.d] = 0; pc += 4; } else if (i.op == 19 && i.x == 528) { pc = u32(g.ctr); if (w & 1) into(pc, at_ + 4); } else { char t[90]; snprintf(t, 90, "stopped at %08X (%08X)", pc, w); why = t; break; } }
            catch (Bad& e) { char t[60]; snprintf(t, 60, "%08X: ", pc); why = t + e.s; break; }
            if (s_wrote) for (auto& x : R.gw) wrote(x.a, x.n);
            if (s_wrote && !R.gw.empty()) note_kind(i, at_, u32(g.r[1]), R.gw[0].a);
            for (auto& x : R.gw) if (x.a >> 8 == 0xCC0080) for (int b = x.n - 1; b >= 0; b--) CHIP[s_chip++ & (CHIP.size() - 1)] = uint8_t(x.v >> 8 * b);
            R.gw.clear();
        }
        down(0);
        if (!why.empty()) { printf("%s after %lld\n", why.c_str(), steps - from); for (size_t k = n > 40 ? n - 40 : 0; k < n; k++) printf(" %08X", trail[k & 63]); puts(""); u32 sp = u32(g.r[1]); for (int k = 0; k < 14; k++) try { printf(" < %08X", r32(sp + 4)); sp = r32(sp); } catch (Bad&) { break; } puts(""); }
        return why.empty(); };
    int ran = 0; auto t0 = chrono::steady_clock::now();
    // REWIND=<n>: after every frame back by n frames (SET=<file>: the places that go back, tools-local/regions.py) and the n played
    // again, with the scene hidden as rb_replay.cpp of brawl-online-wii does it (Hero88go and Seimy, GPL-3.0-or-later). EVERY=<k>:
    // only every k-th frame. SUMS=<file>: what each frame came to (ps3/src/frames.cpp); with and without going back it must be the same
    if (const char* sums = getenv("SUMS")) {
        vector<pair<u32, u32>> set; if (FILE* q = fopen(getenv("SET"), "r")) { u32 x, y; while (fscanf(q, "%x %x", &x, &y) == 2) set.push_back({x, y}); fclose(q); } const int back = getenv("REWIND") ? atoi(getenv("REWIND")) : 0, every = getenv("EVERY") ? atoi(getenv("EVERY")) : 1;
        struct Kept { vector<uint8_t> a, b; }; vector<Kept> kept(back + 1); auto of = [](Kept& k, u32 a) { return a < 0x90000000u ? &k.a[a - 0x80000000u] : &k.b[a - 0x90000000u]; };
        struct Hid { u32 at; uint8_t was, now; }; vector<Hid> hid;
        auto hide = [&](bool on) { if (!on) { for (auto& h : hid) if (*spot(h.at) == h.now) *spot(h.at) = h.was; hid.clear(); return; }
            const u32 root = r32(0x8059FF80u); auto c_ = [&](u32 a, uint8_t v) { hid.push_back({a, *spot(a), v}); *spot(a) = v; };
            for (u32 k = 0; k < 9; k++) { const u32 x = root + 0x399 + 0x18 * k, y = root + 0x4F8 + 2 * k; if (*spot(x) & 0x80) c_(x, *spot(x) & 0x7F); if (*spot(y) && *spot(y + 1) < 0x80) c_(y + 1, 0xFF); } if (*spot(root + 0x464) & 0x40) c_(root + 0x464, *spot(root + 0x464) & ~0x40); };
        auto good = [&](u32 a) { return !(a & 3) && ((a >= 0x80000000u && a < 0x81800000u) || (a >= 0x90000000u && a < 0x94000000u)); }; auto get = [&](u32 a) { return good(a) ? r32(a) : 0u; };
        auto sum = [&](FILE* o, int f) { fprintf(o, "%d %u %08x %08x %08x", f, get(0x901812A4u), get(0x805A00BCu), get(0x805A0424u), get(0x8059FF58u)); const u32 en = get(0x80624780u);
            for (u32 k = 0; k < 4 && k < get(0x80624784u); k++) { const u32 e = en + k * 0x244, who = *spot(e + 10); fprintf(o, " | %u %x %x", who, get(get(get(e + 0x28)) + 0x24), get(get(get(e + 0x28)) + 0x34)); if (who >= 4) continue; const u32 all = get(get(get(e + 0x34 + 8 * who) + 0x60) + 0xD8), pl = get(all + 12), st = get(all + 0x70); fprintf(o, " %08x %08x %x", get(pl + 12), get(pl + 16), get(st + 0x34)); } fprintf(o, "\n"); };
        FILE* o = fopen(sums, "w"); long long logic = 0, draw = 0, alogic = 0, adraw = 0; int again = 0; map<u32, int> differs_;
        auto frame = [&](long long& l, long long& d) { const long long x = steps; s_stale = !s_bad.empty(); const bool went = call(0x80017618u, app, 0); s_stale = false; if (!went) return false; const long long y = steps; if (!call(0x8001789Cu, app, 0)) return false; l += y - x; d += steps - y; return true; };
        int f = 0; for (; f < frames; f++) {
            if (back) { Kept& k = kept[f % (back + 1)]; k.a = A1; k.b = A2; } if (!frame(logic, draw)) break;
            if (back && f >= back && f % every == 0) { static vector<uint8_t> e1, e2; e1 = A1; e2 = A2; const int from = f - back + 1; for (auto& r : set) for (u32 a = r.first; a < r.second;) { const u32 n = r.second - a; memcpy(spot(a), of(kept[from % (back + 1)], a), n); a += n; }
                bool ok = true; for (int g = from; g <= f && ok; g++) { if (g != from) { Kept& k = kept[g % (back + 1)]; k.a = A1; k.b = A2; } hide(true); s_replay = true; ok = frame(alogic, adraw); s_replay = false; hide(false); again++; } if (!ok) break;
                for (auto& r : set) for (u32 a = r.first & ~127u; a < r.second; a += 128) { const uint8_t *x = spot(a), *y = a < 0x90000000u ? &e1[a - 0x80000000u] : &e2[a - 0x90000000u]; if (memcmp(x, y, 128)) { differs_[a]++; if (getenv("STALE")) for (int b = 0; b < 128; b++) if (x[b] != y[b]) s_bad[(a + b) & ~31u] |= 1u << (b & 31); } } }
            else s_bad.clear();
            sum(o, f); }
        fclose(o); printf("%d frames: %lld instructions of the game's, %lld for drawing; %d played again: %lld and %lld. %.1f s\n", f, logic / max(f, 1), draw / max(f, 1), again, alogic / max(again, 1), adraw / max(again, 1), chrono::duration<double>(chrono::steady_clock::now() - t0).count());
        { map<u32, pair<long, ::std::set<u32>>> by; for (auto& r : s_reads) { by[r.first.first].first += r.second; by[r.first.first].second.insert(r.first.second); } for (auto& b : by) { printf("  stale bytes read at %08X, %ld times, %zu places:", b.first, b.second.first, b.second.second.size()); int n = 0; for (u32 x : b.second.second) if (n++ < 4) printf(" %08X", x); puts(""); } }
        for (auto& d : differs_) printf("  differs %08X %d\n", d.first, d.second); return why.empty() ? 0 : 1;
    }
    // HID=1: every frame as one that is played again (the scene's layers hidden), for frame-fns.txt and frame-count.txt
    if (s_cached) { const string d = getenv("CACHE"); auto m = file((d + "/map.bin").c_str()); s_host.assign(0x2800000 / 4, 0); for (size_t i = 0; i + 8 <= m.size(); i += 8) { const u32 a = game::be32(&m[i]), h = game::be32(&m[i + 4]) & ~1u; if (a - 0x80000000u < 0x2800000u) s_host[(a - 0x80000000u) >> 2] = 0x20000000u + h; }
        static vector<pair<u32, uint8_t>> was; for (int f = 0; f < frames; f++) { s_kind = f & 1; was.clear(); if (s_kind) { const u32 root = r32(0x8059FF80u); auto c_ = [&](u32 a, uint8_t v) { was.push_back({a, *spot(a)}); *spot(a) = v; }; for (u32 k = 0; k < 9; k++) { const u32 x = root + 0x399 + 0x18 * k, y = root + 0x4F8 + 2 * k; c_(x, *spot(x) & 0x7F); if (*spot(y)) c_(y + 1, 0xFF); } c_(root + 0x464, *spot(root + 0x464) & ~0x40); }
            s_replay = s_kind; s_live = f >= 2; const bool ok = call(0x80017618u, app, 0) && call(0x8001789Cu, app, 0); s_live = false; for (auto& w : was) *spot(w.first) = w.second; if (!ok) return 1; if (f >= 2) s_miss[s_kind].frames++; }
        for (int k = 0; k < 2; k++) { const Miss& m = s_miss[k]; const double n = max(1ll, m.frames); printf("%s: %.0f instructions, misses: code %.0f (from memory %.0f), data %.0f (from memory %.0f); waits about %.2f ms\n", k ? "again " : "normal", m.ins / n, m.i1 / n, m.i2 / n, m.d1 / n, m.d2 / n, ((m.i1 + m.d1 - m.i2 - m.d2) * 30 + (m.i2 + m.d2) * 450) / n / 3.2e6);
            if (FILE* o = fopen(k ? "out/miss-again.txt" : "out/miss-normal.txt", "w")) { for (int t = 0; t < 2; t++) for (auto& e : s_missAt[k][t]) fprintf(o, "%c %08x %.2f\n", t ? 'd' : 'i', e.first << 6, e.second / n); fclose(o); } }
        return 0; }
    const auto hid_ = [&] { if (!getenv("HID")) return; const u32 root = r32(0x8059FF80u); for (u32 k = 0; k < 9; k++) { const u32 x = root + 0x399 + 0x18 * k, y = root + 0x4F8 + 2 * k; *spot(x) &= 0x7F; if (*spot(y)) *spot(y + 1) = 0xFF; } *spot(root + 0x464) &= ~0x40; };
    for (int f = 0; f < frames; f++) { hid_(); s_replay = getenv("HID") != nullptr; const long long a = steps; if (!call(0x80017618u, app, 0)) break; const long long b = steps; wrote_out(f, 0, b - a); if (!call(0x8001789Cu, app, 0)) break; wrote_out(f, 1, steps - b); ran++; printf("frame %d: %lld instructions, then %lld for drawing\n", f, b - a, steps - b); }
    printf("%.1f s\n", chrono::duration<double>(chrono::steady_clock::now() - t0).count()); for (auto& o : outs) if (o.second) printf("  left out at %08X (%08X): %ld\n", o.first, game::be32(&L.mem[o.first - game::MEM1]), o.second);
    if (!L.checks.empty()) { double n = 0, places = 0; for (auto& e : count) if (int k = L.at(e.first); k >= 0) if (auto q = L.checks.find(k); q != L.checks.end()) n += double(e.second) * q->second.size(), places += q->second.size(); printf("looks: %.0f a frame, at %.0f places\n", n / max(ran, 1), places); }
    for (auto& e : s_score) printf("%s: %ld calls, %ld left to the game, %ld wrong; %.0f of the game's instructions a picture\n", e.first.c_str(), e.second.ran, e.second.left, e.second.wrong, double(e.second.steps) / max(ran, 1));
    if (FILE* o = fopen("out/frame-fns.txt", "w")) { fprintf(o, "frames %d\n", ran); for (auto& f : fns) fprintf(o, "f %08x %ld %lld %lld\n", f.first, f.second.calls, f.second.own, f.second.all); for (auto& e : edges) fprintf(o, "e %08x %08x %ld %lld\n", e.first.first, e.first.second, e.second.first, e.second.second); fclose(o); }
    if (FILE* o = fopen("out/frame-count.txt", "w")) { for (auto& e : count) fprintf(o, "%08x %ld\n", e.first, e.second); fclose(o); }
    return why.empty() ? 0 : 1;
}
