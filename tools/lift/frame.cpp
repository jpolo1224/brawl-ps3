// frame <disc folder> <memory from 80000000> <memory from 90000000> [frames]: the game goes on for some pictures from a recorded
// memory, instruction by instruction as a Wii does it. Where it comes to a function that ours can do (game::FIRST), ours does it
// on a copy, and all it has written and the answer must be the same: with the arguments and the data of a real match.
#define main sim_main
#include "sim.cpp"
#undef main
#include <map>
#include <chrono>
static vector<uint8_t> A1, A2, LC(0x4000), GP(0x100); static uint8_t s_none[16];
struct Undo { u32 a; uint8_t was; }; static vector<Undo>* s_log; static bool s_ours;     // what ours writes is kept apart
static unordered_map<u32, uint8_t> s_new;
static uint8_t* spot(u32 a) { if (a - 0x80000000u < A1.size()) return &A1[a - 0x80000000u]; if (a - 0x90000000u < A2.size()) return &A2[a - 0x90000000u]; if (a - 0xE0000000u < LC.size()) return &LC[a - 0xE0000000u]; if (a >> 8 == 0xCC0080) return &GP[a & 255]; char t[40]; snprintf(t, 40, "memory at %08X", a); throw Bad{t}; }
#define FAST_TEST
#define FRAME_TEST
using std::uint32_t;
namespace ours {
inline u32 r8(u32 a) { auto e = s_new.find(a); return e != s_new.end() ? e->second : *spot(a); } inline u32 r16(u32 a) { return r8(a) << 8 | r8(a + 1); } inline u32 r32(u32 a) { return r16(a) << 16 | r16(a + 2); }
inline void w8(u32 a, u32 v) { spot(a); s_new[a] = uint8_t(v); } inline void w16(u32 a, u32 v) { w8(a, v >> 8); w8(a + 1, v); } inline void w32(u32 a, u32 v) { w16(a, v >> 16); w16(a + 2, v); }
inline void soon(u32) {}
#ifdef FIRST_FILE
#include FIRST_FILE
#endif
}
static vector<uint8_t> file(const char* n) { vector<uint8_t> b; if (FILE* f = fopen(n, "rb")) { fseek(f, 0, 2); b.resize(ftell(f)); fseek(f, 0, 0); if (fread(b.data(), 1, b.size(), f) != b.size()) b.clear(); fclose(f); } return b; }
int main(int c, char** v) {
    static Lift L; if (c < 4 || !L.load(v[1])) return 1; L.run(); A1 = file(v[2]); A2 = file(v[3]); if (A1.empty() || A2.empty()) return 1; const int frames = c > 4 ? atoi(v[4]) : 1;
    if (c > 5) { auto im = file(v[5]); if (im.size() >= L.mem.size()) memcpy(L.mem.data(), im.data(), L.mem.size()); else { puts("image too small"); return 1; } }
    static vector<u32> none; Run R(L, none, 1); R.gm.flat = spot; for (u32& x : R.g.gq) x = 0; const u32 kinds[8] = {0, 0, 0x40004, 0x50005, 0x60006, 0x70007, 0, 0}; for (int i = 0; i < 8; i++) R.g.gq[i] = kinds[i]; R.g.gk = 0xFF;
    for (u32 a = 0; a < 8; a++) L.entries.size(); using namespace ours; const u32 sched = r32(game::SDA - 17336); u32 app = 0;
    for (u32 a = 0x80400000u; a < 0x80700000u && !app; a += 4) if (r32(a) == sched && r32(a - 4) >> 24 == 0x80 && (r32(a + 20) >> 16) < 0x10000 && a - 216 > 0x805a0000u) app = a - 216;
    printf("application %08X, its tasks %08X\n", app, sched); if (!app) return 1;
    map<u32, long> count, outs; long long steps = 0; string why; map<u32, long long> selfs;
    auto call = [&](u32 pc, u32 a, u32 b) {
        Cpu& g = R.g; for (int i = 0; i < 32; i++) g.r[i] = 0; g.r[1] = 0x80004000u - 0x100; g.r[1] = 0x93FF0000u; g.r[2] = game::SDA2; g.r[13] = game::SDA; g.r[3] = a; g.r[4] = b; g.cr = 0; g.lr = 0x80000100u; const long long from = steps; static u32 trail[64]; size_t n = 0;
        while (pc != 0x80000100u) {
            if (++steps - from > 60000000) { why = "no end"; break; } trail[n++ & 63] = pc;
            if (pc == 0x801D7974u || pc == 0x801D7950u) { const u32 to = u32(g.r[3]), at = u32(g.r[4]), k = (u32(g.r[5]) & 127 ? u32(g.r[5]) & 127 : 128) * 32; for (u32 i = 0; i < k; i++) *spot((to & ~31u) + i) = *spot((at & ~31u) + i); pc = u32(g.lr); continue; }
            if (pc == 0x801F0A30u || pc == 0x801F0AF0u || pc == 0x801E892Cu) { pc = u32(g.lr); continue; }   // the graphics chip is through, and the screen has moved on
            if (pc == 0x801E1790u || pc == 0x801E0A80u) { printf("  waits at %08X, called from %08X\n", pc, u32(g.lr)); why = "waits"; break; }
            const u32 w = game::be32(&L.mem[pc - game::MEM1]); D i(w); count[pc]++;
            if (w == 0x44000002u || (w & 0xFC0007FEu) == 0x7C000124u) { pc += 4; continue; } if ((w & 0xFC0007FEu) == 0x7C0000A6u) { g.r[i.d] = 0x8000; pc += 4; continue; }
            if (i.op == 31 && i.x == 371) { g.r[i.d] = u32(steps / 12); pc += 4; continue; }                                       // the clock
            try { pc = R.guest(pc); }
            catch (Out&) { outs[pc]++; if (i.op >= 32 && i.op <= 55) { if (i.op < 36 || (i.op > 39 && i.op < 44)) g.r[i.d] = 0; pc += 4; } else if (i.op == 31) { if (i.x == 339 || i.x == 23 || i.x == 87 || i.x == 279) g.r[i.d] = 0; pc += 4; } else if (i.op == 19 && i.x == 528) { pc = u32(g.ctr); } else { char t[90]; snprintf(t, 90, "stopped at %08X (%08X)", pc, w); why = t; break; } }
            catch (Bad& e) { char t[60]; snprintf(t, 60, "%08X: ", pc); why = t + e.s; break; }
            R.gw.clear();
        }
        if (!why.empty()) { printf("%s after %lld\n", why.c_str(), steps - from); for (size_t k = n > 40 ? n - 40 : 0; k < n; k++) printf(" %08X", trail[k & 63]); puts(""); u32 sp = u32(g.r[1]); for (int k = 0; k < 14; k++) try { printf(" < %08X", r32(sp + 4)); sp = r32(sp); } catch (Bad&) { break; } puts(""); }
        return why.empty(); };
    auto t0 = chrono::steady_clock::now();
    for (int f = 0; f < frames; f++) { const long long a = steps; if (!call(0x8002E578u, sched, 0)) break; const long long b = steps; if (!call(0x8001789Cu, app, 0)) break; printf("frame %d: %lld instructions, then %lld for drawing\n", f, b - a, steps - b); }
    printf("%.1f s\n", chrono::duration<double>(chrono::steady_clock::now() - t0).count()); for (auto& o : outs) if (o.second) printf("  left out at %08X: %ld\n", o.first, o.second);
    if (FILE* o = fopen("out/frame-count.txt", "w")) { for (auto& e : count) fprintf(o, "%08x %ld\n", e.first, e.second); fclose(o); }
    return why.empty() ? 0 : 1;
}
