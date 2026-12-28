// The plug-in for playing over the network. On a Wii a loader reads it in while the game starts and puts its hooks into the
// game's code; here the hooks are converted along with the game (tools/lift/codes.cpp, "room" and "start"), so all that is
// left is to put it together in its home and to run its first function once, before the game is entered.
#include "game_image.h"
#include "ps3_runtime.h"
#include <cstdio>
#include <memory>

extern "C" void ps3_call_game(uint32_t address, CpuContext*);
namespace {
constexpr uint32_t PLUGIN = 20560, START = 0x827F0000u;
const game::Module* s_module;
}
// A program that was made with the plug-in needs its file; one that was made without has none
bool pack_net_load() {
    { int count; const game::Module* m = ps3_modules(&count); if (!game::find(m, count, PLUGIN, 0)) return false; }
    FILE* in = fopen(PS3_USRDIR "/net/plugin.rel", "rb"); if (!in) ps3_quit("the files for playing over the network are not there");
    fseek(in, 0, SEEK_END); const size_t n = size_t(ftell(in)); fseek(in, 0, SEEK_SET);
    std::unique_ptr<uint8_t[]> file(new uint8_t[n]); const bool all = fread(file.get(), 1, n, in) == n; fclose(in);
    if (!all || n < 0x100) ps3_quit("the files for playing over the network cannot be read");
    int count; const game::Module *m = ps3_modules(&count), *mine = game::find(m, count, PLUGIN, game::file_sum(file.get(), game::be32(file.get() + 0x48)));
    if (!mine) ps3_quit("the files for playing over the network are of another version");
    game::Image im{}; im.mem = ram(game::MEM1);
    if (!game::link(im, m, count, *mine, {file.get(), n})) ps3_fatal("[net] %s", im.error);
    ps3_fill_places(mine->image, mine->bss); s_module = mine; return true;
}
void pack_net_start() {
    if (!s_module) return;
    static CpuContext cpu; cpu.gpr[1] = 0x817C0000u; ps3_call_game(START, &cpu);
    ps3_log("[net] the plug-in is at %08x\n", unsigned(s_module->image));
}
