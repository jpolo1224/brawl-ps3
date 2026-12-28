// What a frame of a match came to, as one number: two machines that play the same match have to agree on it after every frame.
// The number is the one that the online service's program calculates (sarahkittyy's, GPL-2.0-or-later:
// FrameChecksum and ReadFighterFields), so that its recorded matches can be compared with ours.
//
// For now a test: with debug/frames.txt there (a number to begin from), every match begins from the same random numbers and every
// frame of it goes to debug/frames.log.
#include "ps3_runtime.h"
#include "game_image.h"
#include <algorithm>
#include <cstdio>
#include <stdio.h>
#include <cstring>
#include <string>
#include <vector>
#include <sys/stat.h>
extern "C" uint32_t ps3_ours; uint64_t kernel_idle();
namespace {
constexpr uint32_t SCENES = 0x805A0060u, FRAMES = 0x901812A0u, RANDOM[3] = {0x805A00BCu, 0x805A0424u, 0x8059FF58u}, SERIAL = 0x8059C668u, GLOBAL = 0x805A00E0u, ENTRIES = 0x80624780u;
#define DEBUG "/dev_hdd0/game/" PS3_ID "/USRDIR/debug/"
bool real(uint32_t a) { return !(a & 3) && ((a >= 0x80000000u && a < 0x81800000u) || (a >= 0x90000000u && a < 0x94000000u)); }
uint32_t get(uint32_t a) { return real(a) ? uint32_t(at(a)) : 0; }
uint32_t crc(const uint32_t* v, int n) {   // the words' bytes the other way round, as a PC has them
    uint32_t c = ~0u; for (int i = 0; i < n; i++) for (int k = 0; k < 4; k++) { c ^= v[i] >> 8 * k & 255; for (int b = 0; b < 8; b++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); } return ~c;
}
bool named(uint32_t scene, const char* name) { const uint32_t p = get(scene); return p >= 0x80000000u && p < 0x94000000u && !std::strncmp(reinterpret_cast<const char*>(ram(p)), name, 16); }
bool inMatch() { return named(get(get(SCENES) + 4), "scMelee"); }
struct Fighters { uint32_t f[4][6]; };
Fighters fighters() {
    Fighters r{}; for (auto& f : r.f) f[0] = 255;
    const uint32_t mode = get(get(GLOBAL) + 8), entries = get(ENTRIES); if (!mode || !entries) return r;
    unsigned ports = 0, seen = 0, players = 0; for (unsigned p = 0; p < 4; p++) if (*ram(mode + 0x99 + p * 0x5C) < 2) ports |= 1u << p, players++;
    const unsigned n = std::min(std::min(get(ENTRIES + 4), 9u), players);
    for (unsigned k = 0; k < n; k++) {
        const uint32_t e = entries + k * 0x244, who = get(e + 0x58); if (get(e + 4) == ~0u || who >= 4 || !(ports >> who & 1) || seen >> who & 1) continue;
        seen |= 1u << who; auto& f = r.f[who]; f[0] = *ram(e + 10);
        if (const uint32_t data = get(get(e + 0x28))) f[1] = get(data + 0x24), f[2] = get(data + 0x34);
        if (f[0] >= 4) continue;
        const uint32_t all = get(get(get(e + 0x34 + 8 * f[0]) + 0x60) + 0xD8); if (!all) continue;
        const uint32_t place = get(all + 12), status = get(all + 0x70); if (place) f[3] = get(place + 12), f[4] = get(place + 16); if (status) f[5] = get(status + 0x34);
    }
    return r;
}
// The number that the match's next object gets. It has to be above the ones that are there: objects are looked up by it, and two
// with the same one end the game
uint32_t serial() {
    const uint32_t tasks = get(game::SDA - 17336); uint32_t most = 0xFFFF; if (!tasks) return at(SERIAL);
    for (int i = 0; i < 18; i++) { int n = 0; for (uint32_t t = get(tasks + (i < 17 ? 0x14 + 4 * i : 0x130)); t && n < 4096; t = get(t + 8), n++) { const uint32_t id = get(t + 0x28); if (id < 0x20000 && id > most) most = id; } }
    return most + 1;
}
// The game's objects stand in lists, those with the same turn in the order in which they were made. Some are made when their file has
// been read, so two loads of one match can leave them in two orders, and a hit then counts a frame sooner or later. Two machines have to
// begin with the same order: here by name, those of one name as they are (the online service's program does the same, with one
// machine's order for all: ApplyTaskOrder)
int put_in_order() {
    static const struct { uint32_t head, before, next, lists; } KINDS[3] = {{0x14, 4, 8, 17}, {0x58, 0xC, 0x10, 40}, {0xF8, 0x14, 0x18, 14}};
    const uint32_t tasks = get(game::SDA - 17336); if (!tasks) return -1; int changed = 0;
    auto name = [](uint32_t t) { const uint32_t p = get(t); return p ? reinterpret_cast<const char*>(ram(p)) : ""; };
    for (auto& k : KINDS) for (uint32_t i = 0; i < k.lists; i++) {
        std::vector<uint32_t> was, now; for (uint32_t t = get(tasks + k.head + 4 * i); t && was.size() < 4096; t = get(t + k.next)) was.push_back(t);
        now = was; std::stable_sort(now.begin(), now.end(), [&](uint32_t a, uint32_t b) { return std::strncmp(name(a), name(b), 48) < 0; });
        for (size_t n = 0; n < was.size(); n++) if (was[n] != now[n]) ps3_log("[order] list %x.%u place %u: %.40s, now %.40s\n", unsigned(k.head), unsigned(i), unsigned(n), name(was[n]), name(now[n]));
        if (was == now) continue;
        changed++; at(tasks + k.head + 4 * i) = now[0];
        for (size_t n = 0; n < now.size(); n++) { at(now[n] + k.before) = n ? now[n - 1] : 0; at(now[n] + k.next) = n + 1 < now.size() ? now[n + 1] : 0; }
    }
    return changed;
}
int s_on = -1; unsigned s_seed; std::string s_text; FILE* s_file;
// The disc's own setting for items is "medium", and a new saved game begins with it. A pack is played without: its makers give out a
// saved game that says so. This comes before the saved game is read, so whoever wants items keeps them.
void items() {
    static bool done; if (done || !pack_start) return;
    const uint32_t records = get(get(GLOBAL) + 0x24); if (!records) return;
    uint8_t* often = ram(records + 0x810); if (*often != 2) return; *often = 0; done = true;
}
// debug/pieces.txt: every other frame the game does all itself that our pieces (fast_big.cpp, fast_draw.cpp) do, and the log says
// how long both kinds took. One match, one clock speed: what stays between them is what the pieces are worth
void compare() {
    static int on = -1; if (on < 0) { FILE* f = std::fopen(DEBUG "pieces.txt", "r"); on = f != nullptr; if (f) std::fclose(f); } if (!on) return;
    static uint64_t from, idle, took[2]; static uint32_t many[2]; const uint64_t t = ticks(), i = kernel_idle();
    if (from) { const uint64_t w = (t - from) - (i - idle); if (w < 79800000 / 20) { took[ps3_ours] += w; many[ps3_ours]++; } }
    from = t; idle = i; ps3_ours ^= 1;
    if (many[1] == 600) { ps3_log("[pieces] a frame of the game's side: %.3f ms with our pieces, %.3f without\n", double(took[1]) / 79800.0 / many[1], double(took[0]) / 79800.0 / (many[0] ? many[0] : 1)); took[0] = took[1] = 0; many[0] = many[1] = 0; }
}
void begin() {
    items(); compare();
    if (s_on < 0) { FILE* f = std::fopen(DEBUG "frames.txt", "r"); s_on = f && std::fscanf(f, "%u", &s_seed) == 1; if (f) std::fclose(f); if (s_on) { s_file = std::fopen(DEBUG "frames.log", "w"); s_on = s_file != nullptr; } }
    if (!s_on) return;
    static bool was = true; const bool match = inMatch(), first = get(FRAMES + 4) == 1 && get(FRAMES + 0x14) > 1;
    if (!match || !was || first) { for (int i = 0; i < 3; i++) at(RANDOM[i]) = (s_seed * 2654435761u + unsigned(i) * 40503u) & 0x7FFFFFFFu; if (first || !was) at(SERIAL) = serial(); if (first) ps3_log("[order] %d lists changed\n", put_in_order()); }
    was = match;
}
void end() {
    if (s_on <= 0 || !inMatch()) return;
    const Fighters f = fighters(); const uint32_t all[5] = {get(FRAMES + 4), get(RANDOM[0]), get(RANDOM[1]), get(RANDOM[2]), crc(&f.f[0][0], 24)};
    char line[400]; int n = snprintf(line, sizeof line, "%u %08x %08x %08x %08x %08x", unsigned(all[0]), unsigned(crc(all, 5)), unsigned(all[1]), unsigned(all[2]), unsigned(all[3]), unsigned(all[4]));
    for (auto& p : f.f) if (p[0] != 255) for (uint32_t v : p) n += snprintf(line + n, sizeof line - n, " %x", unsigned(v));
    s_text += line; s_text += '\n'; if (s_text.size() > 60000) { std::fwrite(s_text.data(), 1, s_text.size(), s_file); std::fflush(s_file); s_text.clear(); }
}
}
// The game's main loop says here that its frames begin, and here that they are done
GAME_FUNCTION(0x80147394, FramesBegin) { *ram(game::SDA - 16464) = 1; begin(); (void)c; return false; }
GAME_FUNCTION(0x801473A0, FramesEnd) { *ram(game::SDA - 16464) = 0; end(); (void)c; return false; }
