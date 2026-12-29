// Up to four PS3 controllers as GameCube controllers, which the game knows by itself: it reads them all through one function,
// PADRead. The Wii Remote's library is told that there is no remote; what the game calls of its driver is ours, which is
// never started.
#include "menu.h"
#include "online.h"
#include "ps3_runtime.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <io/pad.h>

namespace {
enum : uint16_t { LEFT = 1, RIGHT = 2, DOWN = 4, UP = 8, Z = 0x10, R = 0x20, L = 0x40, A = 0x100, B = 0x200, X = 0x400, Y = 0x800, START = 0x1000 };
struct Step { int fields = 0; char buttons[16] = {}; int lx = 0, ly = 0, rx = 0, ry = 0; };
struct Player {
    int port = -1; bool here = false, motor = false, shaking = false; padData pad = {}, real = {};
    Step steps[256] = {}; int stepCount = 0, step = 0, stepDone = 0, wait = 0;
};
Player s_players[4]; bool s_taken;

bool does(const padData& p, int act) {  // is one of the buttons held that do this?
    const auto is = [&](unsigned on, int button) { return on && set[button] == act; };
    return is(p.BTN_CROSS, S_CROSS) || is(p.BTN_CIRCLE, S_CIRCLE) || is(p.BTN_SQUARE, S_SQUARE) || is(p.BTN_TRIANGLE, S_TRIANGLE) || is(p.BTN_L1, S_L1) || is(p.BTN_R1, S_R1) || is(p.BTN_L2, S_L2) || is(p.BTN_R2, S_R2);
}
// Moving with the D-pad: it pushes the left stick all the way, or half way while a button is held that is set to Walk, and the
// stick is nothing (it may be broken) or the D-pad
void directions(padData& p) {
    if (!set[S_MOVE] || p.len <= 0) return;
    const int x = int(p.ANA_L_H & 255) - 128, y = int(p.ANA_L_V & 255) - 128, right = !!p.BTN_RIGHT - !!p.BTN_LEFT, down = !!p.BTN_DOWN - !!p.BTN_UP;
    const int far = (right && down ? 90 : 127) * (does(p, ACT_WALK) ? 55 : 100) / 100;
    p.ANA_L_H = unsigned(128 + right * far); p.ANA_L_V = unsigned(127 + down * far); const bool swapped = set[S_MOVE] == 2;
    p.BTN_LEFT = swapped && x < -70; p.BTN_RIGHT = swapped && x > 70; p.BTN_UP = swapped && y < -70; p.BTN_DOWN = swapped && y > 70;
}
uint16_t buttons(const padData& p) {
    uint16_t b = 0; if (p.len <= 0) return 0;
    if (does(p, ACT_A)) b |= A; if (does(p, ACT_B)) b |= B; if (does(p, ACT_X)) b |= X; if (does(p, ACT_Y)) b |= Y;
    if (does(p, ACT_Z)) b |= Z; if (does(p, ACT_L)) b |= L; if (does(p, ACT_R)) b |= R; if (p.BTN_START) b |= START;
    if (p.BTN_UP) b |= UP; if (p.BTN_DOWN) b |= DOWN; if (p.BTN_LEFT) b |= LEFT; if (p.BTN_RIGHT) b |= RIGHT;
    return b;
}
// A round stick with a dead middle, as far as a GameCube controller's goes: about 100 to each side
void stick(const padData& pad, unsigned x, unsigned y, int8_t* out) {
    const float a = (int(x & 255) - 128) / 127.0f, b = (127 - int(y & 255)) / 127.0f, l = sqrtf(a * a + b * b); out[0] = out[1] = 0;
    const float dead = set[S_DEAD] / 100.0f; if (pad.len <= 0 || l < dead || l <= 0.0f) return;
    const float k = std::min((l - dead) / (0.92f - dead), 1.0f) * 100.0f / l; out[0] = int8_t(lrintf(a * k)); out[1] = int8_t(lrintf(b * k));
}
// debug/pad1.txt to pad4.txt: what is pressed, for tests nobody plays: lines of "refreshes buttons leftX leftY rightX rightY",
// the buttons letters (X O S T cross, circle, square, triangle, L R 1, l2 and r2 as 2 and 3, + start, ^ v < > the cross of
// directions, or . for none), the sticks -100 to 100 with up positive. The file is removed when read.
bool played(int n) {
    Player& s = s_players[n]; static int asks = -1; struct stat st;
    if (asks < 0) asks = !stat("/dev_hdd0/game/" PS3_ID "/USRDIR/debug", &st);
    if (!asks) return false;
    if (s.step >= s.stepCount) {
        if (++s.wait < 15) return false;
        char file[80]; snprintf(file, sizeof file, "/dev_hdd0/game/" PS3_ID "/USRDIR/debug/pad%d.txt", n + 1);
        s.wait = 0; FILE* f = std::fopen(file, "r"); if (!f) return false;
        s.stepCount = s.step = s.stepDone = 0; Step p;
        while (s.stepCount < 256 && std::fscanf(f, "%d %15s %d %d %d %d", &p.fields, p.buttons, &p.lx, &p.ly, &p.rx, &p.ry) == 6) s.steps[s.stepCount++] = p;
        std::fclose(f); std::remove(file); ps3_log("[pad] %d steps to play\n", s.stepCount); if (!s.stepCount) return false;
    }
    const Step& p = s.steps[s.step]; std::memset(&s.pad, 0, sizeof s.pad); s.pad.len = 24; const auto has = [&](char c) { return std::strchr(p.buttons, c) != nullptr; };
    s.pad.BTN_CROSS = has('X'); s.pad.BTN_CIRCLE = has('O'); s.pad.BTN_SQUARE = has('S'); s.pad.BTN_TRIANGLE = has('T'); s.pad.BTN_L1 = has('L'); s.pad.BTN_R1 = has('R'); s.pad.BTN_L2 = has('2'); s.pad.BTN_R2 = has('3');
    s.pad.BTN_START = has('+'); s.pad.BTN_UP = has('^'); s.pad.BTN_DOWN = has('v'); s.pad.BTN_LEFT = has('<'); s.pad.BTN_RIGHT = has('>');
    s.pad.ANA_L_H = unsigned(128 + p.lx * 127 / 100); s.pad.ANA_L_V = unsigned(127 - p.ly * 127 / 100); s.pad.ANA_R_H = unsigned(128 + p.rx * 127 / 100); s.pad.ANA_R_V = unsigned(127 - p.ry * 127 / 100);
    if (++s.stepDone >= p.fields) { s.step++; s.stepDone = 0; if (s.step == s.stepCount) ps3_log("[pad] played\n"); }
    return true;
}
void nothing(padData& p) { const auto len = p.len; std::memset(&p, 0, sizeof p); p.len = len; p.ANA_L_H = p.ANA_L_V = p.ANA_R_H = p.ANA_R_V = 128; }
// Select and Start together open the settings: anyone's, but the game hears of nobody while they are open
void settingsMenu() {
    static bool swallow; unsigned m = 0; bool ends = false;
    for (const Player& s : s_players) {
        const padData& p = s.pad; if (p.len <= 0) continue;
        if (p.BTN_SELECT && p.BTN_START) m |= M_OPEN;
        const int x = int(p.ANA_L_H & 255) - 128, y = int(p.ANA_L_V & 255) - 128; ends |= p.BTN_START || p.BTN_SELECT;
        if (p.BTN_UP || y < -70) m |= M_UP; if (p.BTN_DOWN || y > 70) m |= M_DOWN; if (p.BTN_LEFT || x < -70) m |= M_LEFT; if (p.BTN_RIGHT || x > 70) m |= M_RIGHT;
        if (p.BTN_CROSS) m |= M_OK; if (p.BTN_CIRCLE) m |= M_BACK; if (p.BTN_L1) m |= M_PREV; if (p.BTN_R1) m |= M_NEXT; if (p.BTN_TRIANGLE) m |= M_MORE;
    }
    const bool was = menu_open; menu_input(m);
    if (menu_open || was || menu_asking) swallow = true; else if (!m && !ends) swallow = false;  // what closed it is not the game's
    if (swallow) for (Player& s : s_players) nothing(s.pad);
}
}
// Once for every refresh
void input_field() {
    static bool begun; if (!begun) { begun = true; ps3_log("[pad] controllers: %x\n", unsigned(ioPadInit(7))); }
    static padInfo info; static padData now; if (ioPadGetInfo(&info)) return;
    s_taken = info.info & 1;
    for (int n = 0; n < 4; n++) {  // each keeps the controller they have; the first one without gets the next that is free
        Player& s = s_players[n];
        if (s.port >= 0 && !(info.status[s.port] & 1)) s.port = -1;
        for (int i = 0; i < 7 && s.port < 0; i++) if ((info.status[i] & 1) && std::none_of(s_players, s_players + 4, [&](const Player& o) { return o.port == i; })) s.port = i;
        if ((s.port >= 0) != s.here) {
            s.here = s.port >= 0; std::memset(&s.real, 0, sizeof s.real); s.real.len = 0; s.shaking = false;
            ps3_log("[pad] controller %d %s\n", n + 1, s.here ? "here" : "gone");
        }
        if (s.here && ioPadGetData(s.port, &now) == 0 && now.len > 0) s.real = now;
        if (played(n)) { directions(s.pad); continue; }
        s.pad = s.real; if (s_taken) nothing(s.pad); directions(s.pad);
    }
    settingsMenu();
    for (Player& s : s_players) if (s.here && s.shaking != (s.motor && !s_taken && !menu_open && set[S_RUMBLE])) {
        s.shaking = !s.shaking; padActParam a; std::memset(&a, 0, sizeof a); a.small_motor = s.shaking; a.large_motor = s.shaking ? 160 * set[S_RUMBLE_SIZE] / 100 : 0; ioPadSetActDirect(s.port, &a);
    }
}
#define GIVE(v) { c.gpr[3] = uint32_t(v); return false; }

// ---- the GameCube controllers' library
GAME_FUNCTION(0x801E74C8, SISetSamplingRate) { (void)c; return false; }
GAME_FUNCTION(0x80215C54, PADReset) GIVE(1)
GAME_FUNCTION(0x80215D5C, PADRecalibrate) GIVE(1)
GAME_FUNCTION(0x80215E68, PADInit) GIVE(1)
// (four records of 12 bytes): which of them can shake
void online_local_pad(int i, uint8_t* r) {
    const Player& s = s_players[i & 3]; std::memset(r, 0, 12); if (!s.here && s.step >= s.stepCount) { r[10] = 0xFF; return; }  // none there
    const padData& p = s.pad; const uint16_t b = buttons(p); r[0] = uint8_t(b >> 8); r[1] = uint8_t(b);
    stick(p, p.ANA_L_H, p.ANA_L_V, reinterpret_cast<int8_t*>(r + 2)); stick(p, p.ANA_R_H, p.ANA_R_V, reinterpret_cast<int8_t*>(r + 4));
    r[6] = b & L ? 255 : 0; r[7] = b & R ? 255 : 0; r[8] = b & A ? 255 : 0; r[9] = b & B ? 255 : 0;
}
GAME_FUNCTION(0x80215FC4, PADRead) {
    uint32_t can = 0;
    for (uint32_t i = 0; i < 4; i++) {
        uint8_t* const r = ram(c.gpr[3] + 12 * i); online_local_pad(int(i), r); if (online_on()) online_pad(int(i), r);
        if (r[10] != 0xFF) can |= 0x80000000u >> i;
    }
    GIVE(can)
}
GAME_FUNCTION(0x802162A4, PADControlMotor) {
    const int n = c.gpr[3] < 4 ? online_on() ? online_motor(int(c.gpr[3])) : int(c.gpr[3]) : -1; if (n >= 0 && n < 4) s_players[n].motor = c.gpr[4] == 1;
    return false;
}

// ---- the remotes' library: there is none
constexpr int NO_REMOTE = -1; constexpr uint32_t NOTHING = 253;
static bool refused(uint32_t function, uint32_t channel) { if (function) kernel_call(function, channel, uint32_t(NO_REMOTE)); return true; }
GAME_FUNCTION(0x80227728, KPADRead) GIVE(0)
GAME_FUNCTION(0x80218D00, WPADInit) { (void)c; return false; }
GAME_FUNCTION(0x80218D54, WPADStartSimpleSync) GIVE(0)
GAME_FUNCTION(0x80218D58, WPADStopSimpleSync) GIVE(0)
GAME_FUNCTION(0x80218D5C, WPADCancelSync) GIVE(0)
GAME_FUNCTION(0x80218D60, WPADRegisterAllocator) { (void)c; return false; }
GAME_FUNCTION(0x80218D64, WPADGetWorkMemorySize) GIVE(0)
GAME_FUNCTION(0x80218D68, WPADGetLibraryStatus) GIVE(0)
GAME_FUNCTION(0x80218D6C, WPADGetStatus) GIVE(0)
GAME_FUNCTION(0x80218DB0, WPADGetSensorBarPosition) GIVE(1)
GAME_FUNCTION(0x80219E64, WPADGetAccGravityUnit) { if (c.gpr[5]) for (int i = 0; i < 3; i++) at<int16_t>(c.gpr[5] + 2 * i) = 100; return false; }
GAME_FUNCTION(0x80219F60, WPADDisconnect) { (void)c; return false; }
GAME_FUNCTION(0x8021A024, WPADProbe) { if (c.gpr[4]) at(c.gpr[4]) = NOTHING; GIVE(NO_REMOTE) }
GAME_FUNCTION(0x8021A0B0, WPADSetSamplingCallback) GIVE(0)
GAME_FUNCTION(0x8021A118, WPADSetConnectCallback) GIVE(0)
GAME_FUNCTION(0x8021A180, WPADSetExtensionCallback) GIVE(0)
GAME_FUNCTION(0x8021A1E8, WPADGetDataFormat) GIVE(0)
GAME_FUNCTION(0x8021A230, WPADSetDataFormat) GIVE(NO_REMOTE)
GAME_FUNCTION(0x8021A338, WPADGetInfoAsync) { refused(c.gpr[5], c.gpr[3]); GIVE(NO_REMOTE) }
GAME_FUNCTION(0x8021A558, WPADControlMotor) { (void)c; return false; }
// A pack's own code may take a function's first instruction, which makes its frame, and go on at the second
GAME_FUNCTION(0x802162A8, PADControlMotor_2nd) { c.gpr[1] += 32; return PADControlMotor(c); }
GAME_FUNCTION(0x8021A55C, WPADControlMotor_2nd) { c.gpr[1] += 16; return false; }
GAME_FUNCTION(0x8021AE80, WPADIsSpeakerEnabled) GIVE(0)
GAME_FUNCTION(0x8021AEC4, WPADControlSpeaker) { refused(c.gpr[5], c.gpr[3]); GIVE(NO_REMOTE) }
GAME_FUNCTION(0x8021C4E0, WPADGetSpeakerVolume) GIVE(0x59)
GAME_FUNCTION(0x8021C69C, WPADCanSendStreamData) GIVE(0)
GAME_FUNCTION(0x8021C720, WPADSendStreamData) GIVE(NO_REMOTE)
GAME_FUNCTION(0x8021C930, WPADGetDpdSensitivity) GIVE(3)
GAME_FUNCTION(0x8021C938, WPADIsDpdEnabled) GIVE(0)
GAME_FUNCTION(0x8021C9AC, WPADControlDpd) { refused(c.gpr[5], c.gpr[3]); GIVE(NO_REMOTE) }
