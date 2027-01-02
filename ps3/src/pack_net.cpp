// The plug-in for playing over the network. On a Wii a loader reads it in while the game starts and puts its hooks into the
// game's code; here the hooks are converted along with the game (tools/lift/codes.cpp, "room" and "start"), so all that is
// left is to put it together in its home and to run its first function once, before the game is entered.
#include "game_image.h"
#include "menu.h"
#include "online.h"
#include "ps3_runtime.h"
#include "rewind.h"
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <memory>

bool frames_in_match(); extern "C" void ps3_call_game(uint32_t address, CpuContext*); extern bool ps3_one_step;  // frames.cpp: a test match
namespace {
constexpr uint32_t PLUGIN = 20560, START = 0x827F0000u;
const game::Module* s_module; bool s_on;
constexpr uint32_t TOP = 0x800171B4u, END = 0x80017508u;

// The system's list of linked modules, where the plug-in stands on a Wii and is looked for. Its loader is not here, so it is put
// in once the system has made its list, with the header as a link leaves it (modules.cpp)
void list_plugin() {
    constexpr uint32_t FIRST = 0x800030C8u, LAST = 0x800030CCu; const uint32_t mod = s_module->image, last = at(LAST), table = mod + at(mod + 0x10);
    at(mod + 4) = 0; at(mod + 8) = last; at(last ? last + 4 : FIRST) = mod; at(LAST) = mod;
    at(mod + 0x10) = table; at(mod + 0x24) += mod; at(mod + 0x28) += mod; at(mod + 0x48) += mod; at(mod + 0x2C) = 0;
    for (uint32_t i = 1; i < s_module->sections; i++) if (s_module->at[i]) at(table + 8 * i) = s_module->at[i];
}
OnlineState state(CpuContext& c) { return {c.gpr, &c.lr, &c, uint32_t(sizeof c)}; }
bool goes_on(CpuContext& c) { c.pc = host_place(c.pc) + game::WAIT_SKIP; return true; }

// The places where the game stops for us (game::STOPS), in their order there
bool top(CpuContext& c) {
    static bool listed; if (!listed) { listed = true; list_plugin(); s_on = online_start && online_start(PS3_USRDIR "/net"); ps3_log("[net] playing over the network: %s\n", s_on ? "there" : "not in this program"); }
    if (rewind_net(c.gpr[1])) { if (rewind_net_calls(c)) { c.lr = host_place(TOP); return true; } }
    else if (rewind_top(c)) { c.lr = host_place(TOP); return true; } else if (rewind_again()) return goes_on(c);
    if (!s_on) return goes_on(c);
    if (rewind_files(c, !rewind_net(c.gpr[1]) && online_drives() && frames_in_match())) { c.lr = host_place(TOP); return true; }
    uint32_t target = 0;
    switch (online_top(state(c), &target)) {
    case ONLINE_SKIP: c.lr = host_place(END); c.pc = host_place(game::NEXT_PICTURE); return true;  // the game's other threads go on meanwhile
    case ONLINE_CALL: c.lr = host_place(TOP); c.pc = host_place(target); return true;
    }
    rewind_net_frame();
    return goes_on(c);
}
// The game runs as many steps for a picture as the screen had pictures since the last one. The fighters' bones are only laid out
// anew with a drawing, so a step more or less changes where a hit lands: for two machines to agree it has to be one, always
bool one() { return ps3_one_step || (s_on && online_drives()); }
bool elapsed(CpuContext& c) { if (one()) c.gpr[20] = 1; return goes_on(c); }
bool steps(CpuContext& c) { if (one()) { c.gpr[20] = 1; note(c.gpr[23] + 0xFC, 4); at(c.gpr[23] + 0xFC) = at<uint16_t>(c.gpr[23] + 0xF8); } return goes_on(c); }
template <void (*ask)(const OnlineState&)> bool tell(CpuContext& c) { if (s_on) ask(state(c)); return goes_on(c); }
bool frame_end(CpuContext& c) {
    if (!s_on) return goes_on(c);
    online_frame_end(state(c)); 
    static int wait, in, of; static const char* where;
    if (online_where && ++wait >= 60) { wait = 0; int p = 0, m = 0; const char* const w = online_where(&p, &m); if (w != where || p != in || m != of) ps3_presence(where = w, in = p, of = m); }
    if (menu_account_wanted()) { if (FILE* f = fopen(PS3_USRDIR "/data/account.txt", "w")) fclose(f); ps3_again(); }  // ps3_main.cpp reads it
    return goes_on(c);
}
#define STOP(n, name, does) NativeFunction s_stop##n(game::STOPS[n], does, name)
STOP(0, "MainLoop", top); STOP(1, "MainLoopElapsed", elapsed); STOP(2, "MainLoopSteps", steps); STOP(3, "MainLoopFrameEnd", frame_end); STOP(4, "MainLoopEnd", tell<online_loop_end>);
STOP(5, "PadsRead", tell<online_pads_read>); STOP(6, "PadsDone", tell<online_pads_done>); STOP(7, "MatchMade", tell<online_match_made>); STOP(8, "StageFile", tell<online_stage_file>);
// A letter is drawn before its font has come from the disc (the stage select's, straight from the character select). A Wii
// reads nothing much at address 16 then and draws nothing; here that is no memory at all. It is drawn once the font is there
bool letter(CpuContext& c) {
    const uint32_t font = inRam(c.gpr[3], 0x4C) ? at(c.gpr[3] + 0x48) : 0;
    if (!inRam(font, 0x18) || !at(font + 0x14)) { static unsigned said; if (said++ < 5) ps3_log("[net] a letter has no font yet (%08x)\n", unsigned(font)); return false; }
    return goes_on(c);
}
STOP(9, "TextLetter", letter);
// "Has it loaded?", asked of nothing at all when a screen had no memory for its files: no, as a Wii would read it
bool loaded(CpuContext& c) { if (!inRam(c.gpr[3], 0x20)) { c.gpr[3] = 0; return false; } return goes_on(c); }
STOP(10, "HasLoaded", loaded);
// A frame that is played again is not shown: no picture is begun and none is waited for
bool drawing(CpuContext& c) { if (rewind_unseen()) { gx_keep_up(); rewind_hide(true); } return goes_on(c); }     // also in a frame that nobody sees: the game frees its effects as it draws them
bool drawing_begins(CpuContext& c) { return rewind_unseen() ? false : goes_on(c); }
bool drawing_ends(CpuContext& c) { rewind_hide(false); if (!rewind_unseen()) return goes_on(c); note(c.gpr[3] + 32, 4); at(c.gpr[3] + 32) = 2; return false; }
// Sounds, and the functions that give them memory for each of three kinds
template <uint32_t BEHIND> bool sound(CpuContext& c) { const uint32_t s = rewind_sound(c); if (!s) return goes_on(c); if (s == 1) { c.gpr[3] = 0; c.pc = host_place(BEHIND); } else { c.gpr[24] = s; c.pc = host_place(game::STOP_TO[3]); } return true; }
bool sound_begins(CpuContext& c) { rewind_sound_begins(c); return goes_on(c); }
bool sound_stops(CpuContext& c) { return rewind_sound_stays(c) ? false : goes_on(c); }
STOP(13, "SoundSequence", sound<game::STOP_TO[0]>); STOP(14, "SoundStream", sound<game::STOP_TO[1]>); STOP(15, "SoundWave", sound<game::STOP_TO[2]>); STOP(16, "SoundBegins", sound_begins); STOP(17, "SoundStops", sound_stops);
// The players of sounds that want to hear when sounds go from memory are in a list of the program's own, which is not put back. The
// trophy's one, which has no sounds then, stays out of it, and what never went in does not come out
bool player_listed(CpuContext& c) { return rewind_voice(c.gpr[4]) ? false : goes_on(c); }
bool player_leaves(CpuContext& c) { return at(c.gpr[4]) ? goes_on(c) : false; }
STOP(19, "PlayerListed", player_listed); STOP(20, "PlayerLeaves", player_leaves);
STOP(18, "Drawing", drawing); STOP(11, "DrawingBegins", drawing_begins); STOP(12, "DrawingEnds", drawing_ends);
}
bool online_on() { return s_on; }
const uint32_t ONLINE_TICKS = uint32_t(TICKS);
uint8_t* online_ram(uint32_t a, uint32_t n) { if (a < 0x20000000u) a |= 0x80000000u; else if (a >= 0xC0000000u) a -= 0x40000000u; return inRam(a, n ? n : 1) ? ram(a) : nullptr; }
uint64_t online_ticks() { return ticks() + (uint64_t(at(DATE)) << 32); }
void online_say(const char* text) { ps3_log("[net] %s%s", text, *text && text[strlen(text) - 1] == '\n' ? "" : "\n"); }
void online_message(const char* text, uint32_t ms, uint32_t colour) {  // comes as 0xAARRGGBB
    menu_note(text, ms, colour << 8 | colour >> 24);
    if (strncmp(text, "Ping", 4)) ps3_log("[net] on the screen: %s\n", text);
}
void online_quit(const char* why) { ps3_quit(why); }
void online_need_account(const char* question) { if (!menu_ask_account(question)) menu_note("Playing online needs an account: Triangle in the version menu", 6000, 0xFFE9A8FFu); }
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
