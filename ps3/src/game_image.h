// The game's code files as the Wii has them in memory: main.dol and the 126 modules (.rel) from the player's disc.
// The same code runs on the PS3 and in the tools on a computer.
//
// A Wii loads most modules into the same few places in turn: every fighter, every stage. Code converted ahead of time
// needs one address for each instruction, so here every module has a home of its own, behind the game's memory. When the
// game links one (OSLink), it is put together in its home instead of where the file was read to. The seven that the game
// loads once at its start, and never lets go, stay where it puts them.
#pragma once
#include <cstdint>
#include <cstddef>

namespace game {
constexpr uint32_t MEM1 = 0x80000000u, HOMES = 0x81800000u, IMAGE_END = 0x82800000u;  // everything the files fill lies in this range

struct Range { uint32_t from, to; };
struct Module {
    char name[28]; uint32_t id, image, bss, bss_size, fixed, sum;  // fixed: what is left of the file once it is linked; sum: of the file before that
    uint32_t sections, at[32];  // where each lies; the lowest bit: code
    bool stays;                 // one of the seven
};
constexpr int MODULES = 224;
struct Stays { const char* name; uint32_t image, bss; };
// USA, revisions 1 and 2, with a Wii's own memory limits (the addresses: EmissaryRecomp)
constexpr Stays STAYS[] = {{"sora_menu_name", 0x80673FA0u, 0x80680AA0u}, {"sora_menu_sel_char_access", 0x80680C40u, 0x80682720u}, {"sora_menu_sel_char", 0x80682800u, 0x806A3960u},
    {"sora_menu_rule", 0x806A3A60u, 0x806B07E0u}, {"sora_menu_sel_stage", 0x806B08C0u, 0x806BB380u}, {"sora_scene", 0x806BB480u, 0x80708C40u}, {"sora_melee", 0x8070A940u, 0x80B84DC0u}};
// Where a branch leads. The image is larger than the 32 MB one reaches, but smaller than the 64 MB its 26 bits can tell
// apart: one that seems to leave the image has gone round.
constexpr uint32_t branch(uint32_t from, uint32_t w) {
    uint32_t t = (w & 2 ? 0 : from) + (uint32_t(int32_t(w << 6) >> 6) & ~3u);
    if (!(w & 2)) { if (t < MEM1) t += 0x04000000u; else if (t >= IMAGE_END) t -= 0x04000000u; }
    return t;
}
constexpr uint32_t ENTRY = 0x8000403Cu, SDA = 0x805A4420u, SDA2 = 0x805A9320u;
// What r13 holds on the PS3. The game's own value leaves no free place in its reach for what our code and the game's share
// (tools/lift/lift.h), so ours is this much further down, and every use of r13 is moved up by as much.
constexpr uint32_t R13 = 0x8059DF00u;
// what the start code copies and clears: a table that lies among the code, and has to stay as it is
constexpr Range START_TABLE = {0x80006420u, 0x800064E0u};
// The Wii's processor can turn part of its cache into 16 KB of memory at 0xE0000000. Here that memory lies elsewhere for the
// functions that use it: archives and models, and films.
constexpr uint32_t LOCKED_CACHE = 0x93700000u, WII_LOCKED_CACHE = 0xE0000000u;
constexpr Range LOCKED_CACHE_USERS[] = {{0x800471A4u, 0x80047900u}, {0x801A3D68u, 0x801AE400u}, {0x8025F46Cu, 0x8025F800u}};
// The game wipes the unused part of its main stack when it sets up threads. The shared block lies at the bottom of that
// stack, so the stack ends above it: the place that makes the address, and the new end.
constexpr uint32_t STACK_END_AT = 0x801E050Cu, STACK_END = 0x805A5F00u, WII_STACK_END = 0x805A5154u;
// Runs a function with the processor's address translation off, only to set that translation up: it returns at once.
constexpr uint32_t REAL_MODE = 0x801DE964u;

// Functions of the game's that run as they are unless something waits for the game (the shared block's PEND): then ours is
// called instead (kernel.cpp).
// Places in the middle of a function where ours (ps3_hooks, fast.cpp) is asked first. It gets the game's r25 to r31 and its
// stack, and says where the game's code goes on: 0 where it was, as nothing has been done, 1 to 5 at that place of HOOK_TO.
constexpr uint32_t HOOKS[] = {0x801A1A8Cu, 0x801A1D2Cu, 0x801A1ED8u, 0x801AC838u, 0x801AC8ACu};
constexpr uint32_t HOOK_TO[][5] = {{0x801A1C7Cu, 0x801A1E3Cu, 0x801A1ED8u, 0x801A1FF8u, 0x801A1D2Cu}, {0x801A1C7Cu, 0x801A1E3Cu, 0x801A1ED8u, 0x801A1FF8u, 0x801A1D2Cu}, {0x801A1C7Cu, 0x801A1E3Cu, 0x801A1ED8u, 0x801A1FF8u, 0x801A1D2Cu},
    {0x801AC86Cu, 0x801AC85Cu}, {0x801AC9A8u}};
// Whole functions that ours (ps3_big, fast_big.cpp) stand in for, unless they say that this time the game's is needed
constexpr uint32_t BIG[] = {0x8019EBACu, 0x801A3D68u, 0x8019B74Cu, 0x8019A874u, 0x801A85D8u};
// The heads of loops where ours (ps3_loops, fast_big.cpp) does as many turns as it can: it may change the game's r14 to r31
constexpr uint32_t LOOPS[] = {0x80047048u, 0x801A534Cu, 0x801A60C4u, 0x801A6358u};
constexpr uint32_t LOOP_TO[][2] = {{0x80046B40u, 0x80047054u}, {0x801A4F1Cu, 0x801A5358u}, {0x801A5FA0u, 0x801A60D0u}, {0x801A629Cu, 0x801A6360u}};
constexpr uint32_t SOFT[] = {0x801DCF24u, 0x801DCF38u};
// Small functions that ours in fast.cpp stand in for, in their order: a copy, a fill, lines of zeros, and the four that write
// lines of the cache back; the product of two matrices, the matrix that turns back, a turn as a matrix, a product with four
// rows, one matrix times many, the matrix for directions. 0: this game has none.
// Then this game's own: the echo of its sound, a model's bones blended by shares, three angles as a matrix, and a number between
// two keys of an animation, of four bytes a key and of six; the other echo
constexpr uint32_t FAST[] = {0x80004338u, 0x80004388u, 0x801D77A0u, 0x801D76E8u, 0x801D7718u, 0x801D7748u, 0x801D7774u,
    0x801EC1B8u, 0x801EC41Cu, 0x801EC934u, 0, 0x801EC284u, 0x801EC514u,
    0x80202A58u, 0x801A5414u, 0x801629ACu, 0x801943DCu, 0x8019426Cu, 0x80203A10u};
// Where the blended bones are made, and the sines and cosines of 256 parts of a turn with how much they rise
constexpr uint32_t BLEND_WORK = 0x804A9A80u, SINES = 0x804097C8u;
// What throws lines of the cache away: the PS3's caches agree with memory by themselves
// (and a wait of so many microseconds for the chip that makes a Wii's television signal, which is not there)
constexpr uint32_t CACHE[] = {0x801D76BCu, 0x801EA098u};
constexpr uint32_t ROOT = 0x80400B48u;  // a square root bit by bit, rounded as the PS3's own instruction does it
// Places that our code enters: the idle loop, and the handlers for interrupts and the clock
constexpr uint32_t IDLE = 0x801E0BCCu, IDLE_DONE = 0x801E0BD8u, DISPATCH = 0x801DD3A0u, DECREMENTER = 0x801D6B04u, RESCHEDULE = 0x801E0CA8u;
constexpr uint32_t INSIDE[] = {IDLE, IDLE_DONE, DISPATCH, DECREMENTER, RESCHEDULE};

// Loops that wait for an interrupt to change something, without a call to the system: each turn passes through our code
// first (kernel.cpp: Waiting), where interrupts are taken. Found by tools-local/scan.py: they load, compare and go back
constexpr uint32_t WAITS[] = {0x801D93A0u, 0x801D93F4u, 0x801D9448u, 0x801D9584u, 0x801D95CCu, 0x801D97D8u, 0x801D986Cu, 0x801DA5E8u, 0x801FB35Cu, 0x801FB428u, 0x801FB678u,
    0x801FC578u, 0x801FC5B4u, 0x801FC620u, 0x801FC65Cu, 0x801FEFD8u, 0x801FF01Cu, 0x80200E58u};
// Places where the part for playing over the network is asked before the game goes on (pack_net.cpp; only in a program with the
// plug-in for it), made like the waits: the head of the main loop, two places where it settles how many frames to run, where its
// frame counter is kept, its end; where the controllers have been read and where that thread goes round; where a match and its
// stage begin. And the function that waits for the next picture
constexpr uint32_t STOPS[] = {0x800171B4u, 0x800172D0u, 0x8001730Cu, 0x80017504u, 0x80017508u, 0x80029468u, 0x8002BA84u, 0x809435F0u, 0x80949C20u, 0x80071118u, 0x806BF3A4u, 0x80023AE4u, 0x80023C70u, 0x801C9AACu, 0x801C9B54u, 0x801C9BFCu, 0x801C9C78u, 0x801BC684u, 0x8001789Cu, 0x801BE8A0u, 0x801BE8D0u}, NEXT_PICTURE = 0x801E892Cu;
constexpr uint32_t STOP_TO[] = {0x801C9AB0u, 0x801C9B58u, 0x801C9C00u, 0x801C9C70u, 0x80022F84u};   // where the game may go on behind a stop (rewind_sound.cpp)
constexpr uint32_t MAKE_JPEG = 0x8026045Cu;  // begins to make a JPEG of a picture in memory: it stops there for us too, in both programs
constexpr uint32_t WAIT_SKIP = 16;  // bytes of ours in front of the loop's own first instruction

// The game's own way of playing over the network is never begun with the plug-in, but its screens still go through the objects
// that begin it. A Wii would stop there; where the plug-in is made for, what is read through no address at all is 0 and what is
// written is gone. So the loads and stores of that part of the game are ours (runtime.cpp), which look at the address first.
// The camera at a match's start (the last two) asks for a fighter in every place, and in an empty one for one of a kind that
// was never written; the network code fills unused memory with CC, so its address is any number.
struct Part { uint32_t from, to; };
constexpr Part UNSURE[] = {{0x800C7000u, 0x800D5000u}, {0x8013D000u, 0x8014C000u}, {0x808155ECu, 0x80815720u}, {0x8084FEE0u, 0x8084FF28u}};
inline bool nowhere(uint32_t a) {  // no memory of a Wii is there, nor its hardware
    const uint32_t m = a >= 0xC0000000u ? a - 0x40000000u : a;
    return m - 0x80000000u >= 0x01800000u && m - 0x90000000u >= 0x04000000u && a >> 25 != 0xCC000000u >> 25 && a < 0xE0000000u;
}
// Places in the plug-in that read where their caller goes on, to know who asks. Our code lies elsewhere, so they get the game's own
// address of it; and the functions whose callers they want to know. The last one is the clock: a stage gets the same time everywhere
constexpr uint32_t CALLERS[] = {0x826E4CE4u, 0x826F519Cu, 0x826F53A0u, 0x826F53E4u, 0x826F5474u, 0x827211D8u, 0x827280B0u};
constexpr uint32_t CALLED[] = {0x8014FEDCu, 0x80018EC4u, 0x801E1B34u, 0x800B91B8u, 0x800B8EE8u, 0x800B8930u, 0x800B9230u};
constexpr uint32_t STAGE_CODE = 0x82774CC4u;  // where the clock looks up from where to where a stage's code goes
inline bool wants_caller(uint32_t pc) { for (uint32_t a : CALLERS) if (a == pc) return true; return false; }
inline bool unsure(uint32_t pc) { for (const Part& p : UNSURE) if (pc >= p.from && pc < p.to) return true; return false; }

// Where the game walks along a list, the next things in it are asked for ahead of time: a PS3 waits some 450 steps for a line
// of 128 bytes that is in none of its caches (tools/cache.cpp says where it waits). Before the instruction at `at`: the word
// at reg + index + offset is an address (when `follow`), and the lines at that + near and that + far are asked for (far 0:
// only the one). It may be any number: asking for a line that does not exist does nothing. The word itself has to lie in memory.
struct Ahead { uint32_t at; uint8_t reg, index; int16_t offset; bool follow; int16_t near, far; };
constexpr Ahead AHEAD[] = {{0, 0, 0, 0, false, 0, 0}};

struct Image {
    uint8_t* mem;          // stands for MEM1
#ifdef __PPU__
    Range code[512]; int codes = 0;
#else
    Range code[8192]; int codes = 0;   // a mod's hooks are a piece each (tools/lift/codes.cpp)
#endif
    Range bss[MODULES + 1]; int bsses = 0;
    // called for every word a module's relocations fill with an address
    void (*pointer)(void* user, uint32_t at, uint32_t value) = nullptr; void* user = nullptr;
    const char* error = nullptr;
};
inline uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
inline uint32_t be16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
inline void put32(uint8_t* p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
inline void put16(uint8_t* p, uint32_t v) { p[0] = v >> 8; p[1] = v; }

bool load_dol(Image& im, const uint8_t* dol, size_t n);
bool describe(Module& m, const char* name, const uint8_t* file, size_t n);  // what the file says of itself
bool give_homes(Module* m, int count);                                     // sorts them by number and settles where each goes
const Module* find(const Module* all, int count, uint32_t id, uint32_t sum = 0);  // sum 0: the first of that number
uint32_t file_sum(const uint8_t* file, uint32_t fixed);
// Puts a module together in its home.
struct File { const uint8_t* at; size_t size; };  // size 0: in the game's memory, where its tables may lie elsewhere
bool link(Image& im, const Module* all, int count, const Module& m, File file);
}
