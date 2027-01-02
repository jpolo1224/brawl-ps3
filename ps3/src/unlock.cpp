// "Unlock everything" (menu.h: S_UNLOCK). The save stays out of it: only the menus are told that all is there. Where they look for
// what has been unlocked (tools/link.sh: LIFT_POKES) they call one of these instead, which stand in the place of a function that the
// game never uses. What decides about unlocking asks the save as before, so that whatever is earned meanwhile still counts.
// The places: USA, revisions 1 and 2 (what each is for was found by Kapedani, Magus and Spigel)
#include "menu.h"
#include "ps3_runtime.h"
namespace {
bool all() { return !pack_start && set[S_UNLOCK]; }
// A list with every bit set. The menus also write here, that a fighter has been shown: in a list that is full nothing changes
alignas(16) uint32_t s_full[64];
bool list(CpuContext& c, uint32_t by) {
    if (!all()) { c.gpr[3] = at(uint32_t(c.gpr[3]) + 0x24) + by; return false; }
    for (uint32_t& w : s_full) w = ~0u;
    c.gpr[3] = uint32_t(uintptr_t(s_full)); return false;
}
bool mode(CpuContext& c, uint32_t bit) { c.gpr[3] = all() ? 1 : at(at(uint32_t(c.gpr[3]) + 0x24) + 0x268) >> bit & 1; return false; }
}
GAME_FUNCTION(0x800B66D0, UnlockedFighters) { return list(c, 0); }
GAME_FUNCTION(0x800B66D4, UnlockedStages) { return list(c, 0x18); }
GAME_FUNCTION(0x800B66D8, UnlockedMusic) { return list(c, 0x24C); }
GAME_FUNCTION(0x800B66DC, UnlockedAssists) { return list(c, 0x26C); }
GAME_FUNCTION(0x800B66E0, UnlockedAllStar) { return mode(c, 0); }
GAME_FUNCTION(0x800B66E4, UnlockedBosses) { return mode(c, 1); }
GAME_FUNCTION(0x800B66E8, UnlockedRules) { return mode(c, 2); }
GAME_FUNCTION(0x800B66EC, UnlockedRandom) { return mode(c, 3); }
