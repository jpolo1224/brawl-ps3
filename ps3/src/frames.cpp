// What a frame of a match came to, as one number: two machines that play the same match have to agree on it after every frame.
// The number is the one that the online service's program calculates (sarahkittyy's, GPL-2.0-or-later:
// FrameChecksum and ReadFighterFields), so that its recorded matches can be compared with ours.
//
// For now a test: with debug/frames.txt there (a number to begin from), every match begins from the same random numbers and every
// frame of it goes to debug/frames.log.
#include "ps3_runtime.h"
#include "game_image.h"
#include "menu.h"
#include <algorithm>
#include <cstdio>
#include <stdio.h>
#include <cstring>
#include <string>
#include <sys/stat.h>
extern char ps3_program[256]; extern "C" uint32_t ps3_ours; bool ps3_one_step; uint64_t kernel_idle();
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
int s_on = -1; unsigned s_seed, s_watch, s_keep; std::string s_text; FILE* s_file;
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
// debug/items.txt: how often items come in the next match, 0 to 6, and which kinds (four words in hex, a bit for each; all when
// they are left out): going back has to be right with them too
void testItems() {
    static int often = -1; static uint32_t kinds[4] = {~0u, ~0u, ~0u, ~0u};
    if (often < 0) { unsigned v = 0; FILE* f = std::fopen(DEBUG "items.txt", "r"); often = f && std::fscanf(f, "%u %x %x %x %x", &v, &kinds[0], &kinds[1], &kinds[2], &kinds[3]) >= 1 ? int(std::min(v, 6u)) : 0; if (f) std::fclose(f); }
    if (!often || inMatch()) return;
    if (const uint32_t records = get(get(GLOBAL) + 0x24)) { note(records + 0x810, 1); *ram(records + 0x810) = uint8_t(often); }
    if (const uint32_t mode = get(get(GLOBAL) + 8)) { note(mode + 0x16, 1); *ram(mode + 0x16) = uint8_t(often); note(mode + 0x30, 16); std::memcpy(ram(mode + 0x30), kinds, 16); }
}
void begin() {
    items(); testItems(); compare();
    if (s_on < 0) { FILE* f = std::fopen(DEBUG "frames.txt", "r"); s_on = f && std::fscanf(f, "%u %x %u", &s_seed, &s_watch, &s_keep) >= 1; if (f) std::fclose(f); if (s_on) { s_file = std::fopen(DEBUG "frames.log", "w"); s_on = s_file != nullptr; } }
    if (!s_on) return;
    ps3_one_step = true;
    static bool was = true; const bool match = inMatch(), first = get(FRAMES + 4) == 1 && get(FRAMES + 0x14) > 1;
    if (s_seed && (!match || !was || first)) { for (int i = 0; i < 3; i++) at(RANDOM[i]) = (s_seed * 2654435761u + unsigned(i) * 40503u) & 0x7FFFFFFFu; if (first || !was) at(SERIAL) = serial(); }
    was = match;
}
void end() {
    if (s_on <= 0) return;
    if (!inMatch()) { if (!s_text.empty()) { std::fwrite(s_text.data(), 1, s_text.size(), s_file); std::fflush(s_file); s_text.clear(); } return; }
    if (s_keep && get(FRAMES + 4) == s_keep && !rewind_again()) {   // the third number: a frame after which the game's memory is written down, for a comparison with a PC's
        s_keep = 0; const struct { const char* name; uint32_t from, size; } parts[] = {{DEBUG "mem1.bin", 0x80000000u, 24u << 20}, {DEBUG "mem2.bin", 0x90000000u, 64u << 20}};
        for (auto& m : parts) if (FILE* o = std::fopen(m.name, "wb")) { std::fwrite(ram(m.from), 1, m.size, o); std::fclose(o); } ps3_log("[frames] the memory after frame %u was written down\n", unsigned(get(FRAMES + 4))); }
    // debug/regions.txt: places ("address bytes", hex) that go to debug/regions.bin after every frame, behind the frame's number
    static struct { uint32_t from, size; } places[16]; static int many = -1; static FILE* kept;
    if (many < 0) { many = 0; if (FILE* o = std::fopen(DEBUG "regions.txt", "r")) { while (many < 16 && std::fscanf(o, "%x %x", &places[many].from, &places[many].size) == 2) many++; std::fclose(o); } if (many) kept = std::fopen(DEBUG "regions.bin", "wb"); }
    if (kept) { std::fwrite(ram(FRAMES + 4), 1, 4, kept); for (int i = 0; i < many; i++) std::fwrite(ram(places[i].from), 1, places[i].size, kept); }
    const Fighters f = fighters(); const uint32_t all[5] = {get(FRAMES + 4), get(RANDOM[0]), get(RANDOM[1]), get(RANDOM[2]), crc(&f.f[0][0], 24)};
    char line[400]; int n = snprintf(line, sizeof line, "%u %08x %08x %08x %08x %08x", unsigned(all[0]), unsigned(crc(all, 5)), unsigned(all[1]), unsigned(all[2]), unsigned(all[3]), unsigned(all[4]));
    for (auto& p : f.f) if (p[0] != 255) for (uint32_t v : p) n += snprintf(line + n, sizeof line - n, " %x", unsigned(v));
    if (s_watch && s_watch >= 0x80000000u) n += snprintf(line + n, sizeof line - n, " w %08x %08x %d", unsigned(get(s_watch)), unsigned(get(s_watch + 4)), rewind_again());
    s_text += line; s_text += '\n'; if (s_text.size() > 60000) { std::fwrite(s_text.data(), 1, s_text.size(), s_file); std::fflush(s_file); s_text.clear(); }
}
}
bool frames_in_match() { return inMatch(); }
// The game's main loop says here that its frames begin, and here that they are done
// The game's two pictures take turns: 1 is being drawn, 2 is through, 3 is on the screen, 0 is free. One signal of the graphics chip
// says "through", for the one before as well: when the drawing was a picture late once, the game can take the wrong one for it.
// Then it waits for the next picture forever, and what it does with each new one (a pack's settings are copied there) never comes
// again. While the next is being drawn the one before it is on the screen, except then
static void pictures() {
    const uint32_t q = get(game::SDA - 17444), n = q ? *ram(q + 4) : 0, now = q ? *ram(q + 5) : 0; if (n < 2 || now >= n) return;
    uint32_t &shown = at(q + 12 + 8 * now), &next = at(q + 12 + 8 * ((now + 1) % n));
    if (next != 1 || (shown != 0 && shown != 2)) return;
    shown = 3; next = 2; static unsigned said; if (said++ < 20) ps3_log("[gx] the game took one picture for another: put right\n");
}
GAME_FUNCTION(0x80147394, FramesBegin) { if (menu_leave_wanted()) { ps3_program[0] = 0; ps3_again(); } pictures(); *ram(game::SDA - 16464) = 1; begin(); (void)c; return false; }
GAME_FUNCTION(0x801473A0, FramesEnd) { *ram(game::SDA - 16464) = 0; end(); (void)c; return false; }
