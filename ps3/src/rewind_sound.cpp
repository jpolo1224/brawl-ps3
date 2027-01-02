// What a frame that is played again must not do twice: start its sounds. A sound that the first time through started already plays
// on, one that only comes now begins, and one that should not have been there fades out. And loads: what a frame asks for is there
// before the next one begins, every time it is played.
//
// From the Wii version of the online service's program by Hero88go and Seimy (GPL-3.0-or-later): its sounds and its waits.
#include "game_image.h"
#include "ps3_runtime.h"
#include "rewind.h"
#include "ios.h"
namespace {
constexpr unsigned FRAMES = 16, A_FRAME = 24, SOUNDS = 48;
struct Sound { uint32_t id, sound, handle, age; };
struct List { uint32_t frame, count; Sound at_[A_FRAME]; };
struct Age { uint32_t sound, age; };
List played[FRAMES], fresh, earlier;      // each frame's newest run, this pass's, and the run before, as far as it has not come again
Age ages[SOUNDS]; uint32_t ageNext, player, again, againAge, newest; bool passing, first, stopping, no_song; unsigned s_waits;
bool there(uint32_t a) { return !(a & 3) && inRam(a, 4); }
uint32_t word(uint32_t a) { return there(a) ? uint32_t(at(a)) : 0; }
void put(uint32_t a, uint32_t v) { note(a, 4); at(a) = v; }
bool main_thread(const CpuContext& c) { return c.gpr[1] >= 0x805A5160u && c.gpr[1] < 0x805B5160u; }   // others' sounds are not a frame's
bool listed(uint32_t sound, uint32_t manager) {
    if (!player) return false;
    const uint32_t end = player + manager + 8; uint32_t node = word(end); for (int i = 0; i < 256 && there(node) && node != end; i++, node = word(node)) if (node - 0xB8 == sound) return true;
    return false;
}
Age* age_of(uint32_t sound, bool make) { for (Age& a : ages) if (a.sound == sound) return &a; if (!make) return nullptr; Age* a = &ages[ageNext++ % SOUNDS]; a->sound = sound; return a; }
bool alive(const Sound& e) { const Age* a = age_of(e.sound, false); return a && a->age == e.age && there(e.sound) && word(e.sound + 0x78) == e.id && (listed(e.sound, 0x38) || listed(e.sound, 0x60) || listed(e.sound, 0x88)); }
bool holds(const List& l, uint32_t sound, uint32_t age) { for (uint32_t i = 0; i < l.count; i++) if (l.at_[i].sound == sound && l.at_[i].age == age) return true; return false; }
uint32_t songs() {
    uint32_t n = 0; const uint32_t end = player + 0x60 + 8; uint32_t node = word(end);
    for (int i = 0; i < 16 && there(node) && node != end; i++, node = word(node)) { const uint32_t f = word(node - 0xB8 + 0x190), e = word(node - 0xB8 + 0x194); if (f >> 24 && f >> 16 & 255 && !(f & 255) && !(e >> 24)) n++; }
    return n;
}
uint32_t loading() {
    uint32_t n = 0;
    if (const uint32_t m = word(0x8059FFF4u)) for (uint32_t o = 8; o <= 12; o += 4) { const uint32_t q = word(m + o), u = q ? word(q + 0x18) : 0; if (u) n += word(u) & 0xFFFF; }
    if (const uint32_t snd = word(0x805A01D0u)) {
        if (const uint32_t l = word(snd + 0xB98)) { const uint32_t a = word(l + 0xCC8), b = word(l + 0xCCC); if (a <= 0x95 && b <= 0x95) n += a + b; }
        if (player && !no_song) n += songs();
    }
    return n;
}
}
bool rewind_voice(uint32_t a) { return passing && rewind_holds(a); }
// A sound is about to get its memory. 0: as always, 1: none, it has sounded already; else the one that still plays from before
uint32_t rewind_sound(const CpuContext& c) {
    const uint32_t id = c.gpr[8], handle = c.gpr[28]; if (!passing || !main_thread(c)) return 0;
    // The trophy that talks brings a player of its own for its voice, in memory that is put back: the sound's thread would go on with
    // what is no longer there. Nothing in the match asks for the voice, so while frames are played again it stays silent
    if (rewind_voice(c.gpr[27])) return 1;
    player = c.gpr[27]; if (first) return 0;
    for (uint32_t i = 0; i < earlier.count; i++) {
        if (earlier.at_[i].id != id) continue;
        const Sound e = earlier.at_[i]; earlier.at_[i] = earlier.at_[--earlier.count]; if (!alive(e)) return 1;
        const uint32_t back = word(e.sound + 8); if (back && back != handle && there(back) && word(back) == e.sound) put(back, 0);
        put(e.sound + 8, 0); again = e.sound; againAge = e.age; return e.sound;
    }
    return 0;
}
void rewind_sound_begins(const CpuContext& c) {
    const uint32_t handle = c.gpr[3], sound = c.gpr[4], id = c.gpr[29]; if (!passing || !main_thread(c)) return;
    uint32_t age; if (again == sound) { age = againAge; again = 0; } else age = ++age_of(sound, true)->age;
    if (fresh.count < A_FRAME) fresh.at_[fresh.count++] = {id, sound, handle, age};
}
// A frame that is played again stops a sound that only starts later: it has to be left alone
bool rewind_sound_stays(const CpuContext& c) {
    const uint32_t sound = c.gpr[3]; if (!passing || first || stopping || !main_thread(c)) return false;
    const Age* a = age_of(sound, false); if (!a) return false; if (holds(earlier, sound, a->age)) return true;
    for (const List& l : played) if (int32_t(l.frame - fresh.frame) > 0 && int32_t(l.frame - newest) <= 0 && holds(l, sound, a->age)) return true;
    return false;
}
void rewind_sounds_reset() { std::memset(played, 0, sizeof played); std::memset(ages, 0, sizeof ages); for (List& l : played) l.frame = ~0u; fresh.count = earlier.count = 0; newest = ~0u; player = again = ageNext = 0; passing = stopping = no_song = false; }
void rewind_sounds_begin(uint32_t frame) {
    List& l = played[frame % FRAMES]; first = int32_t(frame - newest) > 0; earlier.count = 0; if (first) newest = frame; else if (l.frame == frame) earlier = l;
    fresh.frame = frame; fresh.count = 0; passing = true; s_waits = 0;
}
// Before rewinding begins, in the countdown, the match's first items load. Where a file ends up in the items' memory depends on what
// came before it, and that decides much later whether there is room for the next one: every machine has to come to the same. On a
// PC the first read from the disc takes longer than the game needs to ask for all of them, so the disc does not answer here
// either until frame 13; from then on, and before, what was asked for is there before the next frame.
bool rewind_files(CpuContext& c, bool on) {
    static bool looked, held; static unsigned waits; const uint32_t frame = on ? word(0x901812A4u) : 0;
    const bool hold = frame >= 2 && frame < 13; if (hold != held) disc_waits(held = hold);
    if (!on || hold || waits >= 600 || !loading()) { if (waits >= 600) ps3_log("[rewind] a file in the countdown takes too long\n"); looked = false; waits = 0; return false; }
    if (!looked) { looked = true; c.gpr[3] = word(0x8059FFF4u); c.pc = host_place(0x80022F84u); return true; }   // hands requests on, and lets go of what is done
    looked = false; waits++; c.pc = host_place(game::NEXT_PICTURE); return true;
}
// After a frame. True: the game has to run a function of its own first, which is in c, and comes back to where it was
bool rewind_calls(CpuContext& c, unsigned* waits) {
    if (!passing) return false;
    static bool looked; 
    if (const uint32_t n = s_waits < 600 ? loading() : 0) {
        (void)n; if (!looked) { looked = true; c.gpr[3] = word(0x8059FFF4u); c.pc = host_place(0x80022F84u); return true; }   // hands requests on, and lets go of what is done
        looked = false; if (++s_waits == 60 && player && songs()) no_song = true;
        ++*waits; c.pc = host_place(game::NEXT_PICTURE); return true;
    }
    looked = false;
    if (!first) while (earlier.count) {
        const Sound e = earlier.at_[--earlier.count]; if (listed(e.sound, 0x60) || !alive(e)) continue;   // the music plays on
        for (uint32_t k = 8; k <= 12; k += 4) { const uint32_t h = word(e.sound + k); if (h && (!there(h) || word(h) != e.sound)) put(e.sound + k, 0); }
        const uint32_t does = word(word(e.sound) + 0x18); if (!does) continue;
        stopping = true; c.gpr[3] = e.sound; c.gpr[4] = 3; c.pc = host_place(does); return true;
    }
    stopping = false; passing = false; earlier.count = 0; played[fresh.frame % FRAMES] = fresh; return false;
}
