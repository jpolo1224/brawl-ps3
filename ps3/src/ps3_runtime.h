// What the files of the PS3 side share: the game's registers and memory, our functions in place of the game's, the log.
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#ifndef PS3_ID
#define PS3_ID "BTSTPS301"
#endif
#define PS3_USRDIR "/dev_hdd0/game/" PS3_ID "/USRDIR"
void ps3_mark_picture();
void ps3_report_counts(double pictures);
void ps3_log(const char* format, ...) __attribute__((format(printf, 1, 2)));
extern char ps3_program[256];
[[noreturn]] void ps3_again();                 // the program from its beginning
void ps3_presence(const char* text, int players, int most);  // ps3_main.cpp; what friends see: nothing, or where the player is and with how many
[[noreturn]] void ps3_quit(const char* why);   // back to the console's own menu
[[noreturn]] void ps3_fatal(const char* format, ...) __attribute__((format(printf, 1, 2)));

// The game's registers when it calls us (glue.S knows this layout)
struct CpuContext { uint32_t gpr[32], cr, lr, ctr, xer, fpscr, pc; double fpr[32]; };
static_assert(offsetof(CpuContext, fpr) == 0x98);

// The block the game's code and ours share: tools/lift/lift.h
constexpr uint32_t CTX = 0x805A5200u;
constexpr uint32_t PS1 = CTX, HLE = CTX + 0x128, TRAP = CTX + 0x12C, FAST = CTX + 0x648, HOOK = CTX + 0x660, BIG = CTX + 0x664, LOOP = CTX + 0x668, DATE = CTX + 0x64C, FIFO = CTX + 0x130, MSR = CTX + 0x134, ONE = CTX + 0x138, HOST_SP = CTX + 0x13C, HOST_TOC = CTX + 0x140, HOST_TLS = CTX + 0x144, PEND = CTX + 0x158, SPR = CTX + 0x200, DYN = CTX + 0x3C0;

// Its memory, and behind that the homes of the modules (game_image.h: HOMES to IMAGE_END), whose pictures and models it draws too
constexpr uint32_t RAM_END = 0x82800000u;
// The game's memory lies at its own addresses, and both consoles store numbers the same way round
template <typename T = uint32_t> inline T& at(uint32_t a) { return *reinterpret_cast<T*>(uintptr_t(a)); }
inline uint8_t* ram(uint32_t a) { return reinterpret_cast<uint8_t*>(uintptr_t(a)); }
inline uint32_t cached(uint32_t a) { return a ? (a & 0x1FFFFFFFu) | 0x80000000u : 0; }  // from a physical or uncached address
inline bool inRam(uint32_t a, uint32_t n) { return (a >= 0x80000000u && a < RAM_END && n <= RAM_END - a) || (a >= 0x90000000u && a < 0x94000000u && n <= 0x94000000u - a); }

// ---- rewind.cpp: before a place in the game's memory is written to the first time in a frame, its 128 bytes are put by. The
// game's own code does that by itself (tools/lift/note.S); everything of ours that writes there says so here.
constexpr uint32_t MARKS = 0x8C000000u;        // a byte for every 128 of the game's memory: 0 when they still have to be put by
void note_line(uint32_t line);
void note_file(uint32_t a, uint32_t n);         // the same for a file that comes in, or a copy of one: megabytes at once
inline void note(uint32_t a, uint32_t n) {
    if (a - 0x80000000u >= 0x14000000u || !n) return;
    if (n >= 65536) { note_file(a, n); return; }
    for (uint32_t l = a & ~127u, end = a + n; l < end; l += 128) if (!*ram(MARKS | l >> 7)) note_line(l);
}
bool rewind_top(CpuContext& c);                // at the head of the main loop
bool rewind_again(); bool rewind_unseen(); void rewind_hide(bool); void gx_catch_up(); void gx_keep_up();                           // a frame is being played again: nobody sees or hears it

// A function of the game's that ours stands in for. It returns true when the context it leaves is to be entered at pc.
struct NativeFunction { uint32_t address; bool (*run)(CpuContext&); const char* name; NativeFunction* next; NativeFunction(uint32_t a, bool (*f)(CpuContext&), const char* n); };
#define GAME_FUNCTION(address, name) __attribute__((section(".hle_list"), used)) static const uint32_t name##_at = address; static bool name(CpuContext& c); static NativeFunction name##_entry(address, name, #name); static bool name(CpuContext& c)

uint64_t ticks();                              // 79.8 million a second
constexpr uint64_t TICKS = 79800000u;
uint32_t host_place(uint32_t address);         // where a function of the game's is now
bool ps3_map_memory();
void ps3_start_runtime();
void ps3_start_shared_block();
namespace game { struct Module; }
const game::Module* ps3_modules(int* count);
void ps3_fill_places(uint32_t from, uint32_t to);
bool ps3_is_place(uint32_t a);
void pack_code_came() __attribute__((weak));  // a module's code has been read
void pack_module_came(const char* name, uint32_t code, uint32_t end) __attribute__((weak));  // and where it goes from and to
bool pack_caller(uint32_t place, uint32_t* address) __attribute__((weak));  // the game's address of where a call comes back to in our code
const uint32_t* ps3_tables_rest();             // what the converter says of a pack's lists (pack_codes.cpp)
void pack_net_start() __attribute__((weak));   // and right before that
void pack_start() __attribute__((weak));       // only in a program that is made for a pack: before the game is entered
void pad_file_came(uint32_t to, uint32_t n);    // the same, for the menu that shows the controller (pad_art.cpp)
void pack_was_read(uint32_t to, uint32_t n);   // a file has just been read there
void ps3_drain_fifo();
const char* ps3_seconds();

// ---- kernel.cpp: interrupts, which the game takes when it allows them
void kernel_ring();                            // something may have happened: from any thread
void kernel_call(uint32_t function, uint32_t first, uint32_t second);  // one of the game's functions, as an interrupt: from the game's thread
bool kernel_returned(CpuContext& c);
void kernel_decrement(uint32_t value);
void kernel_status();
bool kernel_waiting(CpuContext& c);            // in front of a loop that waits (game_image.h: WAITS)
// ---- hw.cpp: the Wii's registers
uint32_t hw_read(uint32_t address, unsigned size);
void hw_write(uint32_t address, uint32_t value, unsigned size);
uint32_t hw_causes();                          // what asks for attention, as in the Wii's PI_INTSR
void hw_start();
// ---- ios.cpp: the other processor's services
uint32_t ipc_read(uint32_t reg);
void ipc_write(uint32_t reg, uint32_t value);
bool ipc_wants();
// ---- input.cpp
void input_field();
// ---- sound.cpp
void sound_start(uint32_t rate);
void sound_push(const uint8_t* bigEndianRightLeft, uint32_t bytes);
void ps3_sound_quiet();
void ps3_sound_volume(float gain);
uint32_t ps3_sound_gaps();
