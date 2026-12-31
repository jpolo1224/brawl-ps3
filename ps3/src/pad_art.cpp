// The controller the game shows is a PS3's: its pictures of a GameCube controller and of that one's buttons are drawn as a
// DualShock 3 and its buttons, by what each does in the player's own settings, three times as fine. In the menu for the
// controls the lines go to where those buttons are, and the controllers there are none of are gone from it.
#include "hd_textures.h"
#include "menu.h"
#include "ps3_runtime.h"
#include "pad_art.inc"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <rsx/rsx.h>
#include <zlib.h>
#include "../gx/src/video/rsx/vram.h"  // after rsx.h: all graphics memory is handed out by the renderer
extern "C" uint32_t pad_picture_mark(const uint8_t* raw, uint32_t bytes);
extern "C" void dirty_mark(uint32_t, uint32_t);

namespace {
// ---- the game's pictures: by format, size and a mark of a few of their bytes
enum Kind { SHEET, ONE, TITLE };
const struct { uint8_t fmt; uint16_t w, h; uint32_t mark; Kind kind; Art art; uint8_t scale; } GAMES[] = {
    {9, 120, 132, 0xEA417952u, SHEET, ARTS, 3}, {9, 120, 132, 0x8DD65385u, SHEET, ARTS, 3},
    {9, 200, 148, 0x12F3CA27u, ONE, ART_BIG, 3}, {9, 200, 148, 0x5FD93799u, ONE, ART_BIG, 3},
    {9, 72, 56, 0x2F22F3F3u, ONE, ART_PAUSE, 3}, {9, 72, 56, 0x35E72F5Eu, ONE, ART_PAUSE, 3},
    {9, 72, 56, 0x1DBED809u, ONE, ART_MENU, 3}, {9, 72, 56, 0x3020C639u, ONE, ART_MENU, 3},
    {9, 80, 60, 0x0361501Du, ONE, ART_TOUR, 3}, {0, 184, 112, 0xACDF5D46u, TITLE, ART_TITLE, 2}};
constexpr int N = sizeof GAMES / sizeof *GAMES;
struct Made { uint32_t* data; HdView v; uint32_t drawn, again; std::unique_ptr<uint32_t[]> was; };
Made s_made[N];
struct Old { void* p; uint32_t frame; } s_old[2 * N];  // free once no picture on its way to the screen can use them
uint32_t s_frame; int s_set[S_COUNT];

using Row = void (*)(void* to, uint32_t y, const uint32_t* dots, uint32_t w);
bool unpack(Art a, void* to, Row row) {  // row by row: graphics memory is slow to read back
    z_stream z{}; z.next_in = const_cast<Bytef*>(k_art[a].z); z.avail_in = k_art[a].n; if (inflateInit(&z) != Z_OK) return false;
    static uint32_t line[600]; const uint32_t w = k_art[a].w; uint8_t was[4] = {}; bool ok = true;
    for (uint32_t y = 0; y < k_art[a].h && ok; y++) {
        uint8_t* b = reinterpret_cast<uint8_t*>(line); z.next_out = b; z.avail_out = w * 4; const int r = inflate(&z, Z_SYNC_FLUSH); ok = !z.avail_out && (r == Z_OK || r == Z_STREAM_END);
        for (uint32_t i = 0; i < w * 4; i++) b[i] = was[i & 3] = uint8_t(b[i] + was[i & 3]);
        if (ok) row(to, y, line, w);
    }
    inflateEnd(&z); return ok;
}

// ---- the sheet of buttons: where each is on it, and what stays (the stick, the directions, an arrow) from the game's own
struct Place { int act; uint8_t x, y, w, h; };   // act -1: the yellow stick
const Place PLACES[] = {{ACT_Y, 4, 27, 33, 22}, {ACT_X, 40, 40, 23, 33}, {ACT_A, 1, 94, 38, 37}, {ACT_B, 40, 106, 25, 25}, {-1, 40, 78, 25, 25}, {ACT_L, 70, 46, 48, 31}, {ACT_R, 70, 79, 49, 31}, {ACT_Z, 67, 113, 52, 16}};
const struct { int id; Art art; } BUTTONS[] = {{S_CROSS, ART_CROSS}, {S_CIRCLE, ART_CIRCLE}, {S_SQUARE, ART_SQUARE}, {S_TRIANGLE, ART_TRIANGLE}, {S_L1, ART_L1}, {S_R1, ART_R1}, {S_L2, ART_L2}, {S_R2, ART_R2}};
constexpr uint32_t SW = 120, SH = 132, F = 3;

void put(uint32_t* to, Art a, float x, float y, float w, float h) {  // in the middle of a place, as large as fits
    const uint32_t aw = k_art[a].w, ah = k_art[a].h; std::unique_ptr<uint32_t[]> from(new uint32_t[aw * ah]);
    if (!unpack(a, from.get(), [](void* t, uint32_t r, const uint32_t* d, uint32_t n) { std::memcpy(static_cast<uint32_t*>(t) + r * n, d, n * 4); })) return;
    const float k = std::min(w / aw, h / ah); const uint32_t dw = uint32_t(aw * k), dh = uint32_t(ah * k), x0 = uint32_t(x + (w - dw) / 2), y0 = uint32_t(y + (h - dh) / 2);
    for (uint32_t v = 0; v < dh; v++) for (uint32_t u = 0; u < dw; u++) {
        const float l = u / k, r = (u + 1) / k, t = v / k, b = (v + 1) / k; float c[4] = {}, all = 0;
        for (uint32_t q = uint32_t(t); q < ah && q < b; q++) for (uint32_t p = uint32_t(l); p < aw && p < r; p++) {
            const float part = (std::min(r, p + 1.0f) - std::max(l, float(p))) * (std::min(b, q + 1.0f) - std::max(t, float(q))); if (part <= 0) continue;
            const uint32_t d = from[q * aw + p]; const float o = (d >> 24) * part; all += part; c[0] += o; for (int i = 1; i < 4; i++) c[i] += o * (d >> (24 - 8 * i) & 255); }
        const uint32_t o = all > 0 ? uint32_t(c[0] / all + 0.5f) : 0;
        to[(y0 + v) * SW * F + x0 + u] = c[0] > 0 ? o << 24 | uint32_t(c[1] / c[0] + 0.5f) << 16 | uint32_t(c[2] / c[0] + 0.5f) << 8 | uint32_t(c[3] / c[0] + 0.5f) : 0;
    }
}
bool sheet(const uint32_t* was, uint32_t* out) {
    std::unique_ptr<uint32_t[]> all(new uint32_t[SW * SH * F * F]); uint32_t* to = all.get();
    for (uint32_t y = 0; y < SH * F; y++) for (uint32_t x = 0; x < SW * F; x++) {
        const float u = std::clamp((x + 0.5f) / F - 0.5f, 0.0f, SW - 1.0f), v = std::clamp((y + 0.5f) / F - 0.5f, 0.0f, SH - 1.0f); const uint32_t a = uint32_t(u), b = uint32_t(v), a1 = std::min(a + 1, SW - 1), b1 = std::min(b + 1, SH - 1); const float fu = u - a, fv = v - b;
        const uint32_t d[4] = {was[b * SW + a], was[b * SW + a1], was[b1 * SW + a], was[b1 * SW + a1]}; const float k[4] = {(1 - fu) * (1 - fv), fu * (1 - fv), (1 - fu) * fv, fu * fv}; float c[4] = {};
        for (int i = 0; i < 4; i++) { const float o = k[i] * (d[i] >> 24); c[0] += o; for (int j = 1; j < 4; j++) c[j] += o * (d[i] >> (24 - 8 * j) & 255); }
        to[y * SW * F + x] = c[0] < 0.5f ? 0 : uint32_t(c[0] + 0.5f) << 24 | uint32_t(c[1] / c[0] + 0.5f) << 16 | uint32_t(c[2] / c[0] + 0.5f) << 8 | uint32_t(c[3] / c[0] + 0.5f);
    }
    for (const Place& p : PLACES) {
        const uint32_t x0 = p.x ? p.x - 1u : 0, x1 = std::min<uint32_t>(p.x + p.w + 1u, SW);
        for (uint32_t y = (p.y - 1u) * F; y < std::min<uint32_t>(p.y + p.h + 1u, SH) * F; y++) std::memset(to + y * SW * F + x0 * F, 0, (x1 - x0) * F * 4);
        Art has[2]; int n = 0; if (p.act < 0) has[n++] = ART_STICK; else for (auto& b : BUTTONS) if (n < 2 && set[b.id] == p.act) has[n++] = b.art;
        if (!n && p.act == ACT_L) for (auto& b : BUTTONS) if (n < 2 && set[b.id] == ACT_WALK) has[n++] = b.art;  // which ends a match in its place (input.cpp)
        const float x = p.x * F, y = p.y * F, w = p.w * F, h = p.h * F;
        if (n == 2 && p.w > 2 * p.h) { put(to, has[0], x, y, w / 2 - 2, h); put(to, has[1], x + w / 2 + 2, y, w / 2 - 2, h); } else if (n) put(to, has[0], x, y, w, h);
    }
    std::memcpy(out, to, SW * SH * F * F * 4); return true;
}
void drop(Made& m) { for (Old& o : s_old) if (!o.p) { o = {m.data, s_frame}; m.data = nullptr; return; } }
bool fill(int id) {
    Made& m = s_made[id]; const auto& g = GAMES[id];
    if (g.kind == SHEET) return m.was && sheet(m.was.get(), m.data);
    if (g.kind == ONE) return unpack(g.art, m.data, [](void* t, uint32_t y, const uint32_t* d, uint32_t w) { std::memcpy(static_cast<uint32_t*>(t) + y * w, d, w * 4); });
    std::memset(m.data, 0, m.v.pitch * m.v.h);  // letters: light and opacity are one, and the first of the names is the only one left
    return unpack(g.art, m.data, [](void* t, uint32_t y, const uint32_t* d, uint32_t w) { uint32_t* o = static_cast<uint32_t*>(t) + y * w; for (uint32_t x = 0; x < w; x++) o[x] = (d[x] >> 24) * 0x01010101u; });
}
bool make(int id) {
    Made& m = s_made[id]; const auto& g = GAMES[id]; if (m.data) return true; if (int32_t(s_frame - m.again) < 0) return false;
    const uint32_t w = g.w * g.scale, h = g.h * g.scale; uint32_t offset; m.again = s_frame + 600; const uint64_t t = ticks();
    m.data = static_cast<uint32_t*>(rsxMemalign(128, w * h * 4)); if (!m.data) return false;
    m.v = {}; m.v.w = w; m.v.h = h; m.v.pitch = w * 4; m.v.levels = 1; m.v.linear = 1; m.v.argb = 1;
    if (rsxAddressToOffset(m.data, &offset) || !fill(id)) { rsxFree(m.data); m.data = nullptr; return false; }
    m.v.offset = offset; m.drawn = s_frame; ps3_log("[pad] picture %d made in %.1f ms\n", id, double(ticks() - t) / 79800.0); return true;
}

// ---- the menu's shapes: the file they are in is the same in both games up to its colors
constexpr uint32_t FILE_SIZE = 0xAF980u, CONTROLLER = 0x7EEE0u, SHAPES_END = 0x19FC0u, LINES = 0x199C0u, LINE_SIZE = 0x80u;
const struct { uint32_t at; int points; } GONE[] = {{0x9360, 4}, {0x93C0, 4}, {0x9420, 4}, {0x9480, 4}, {0x9540, 6}, {0x95C0, 6}, {0x9640, 4}, {0x96A0, 4}};  // arrows, the others and their names
// Each line's own middle, width and turn; what it leads to; which end is which: the one at the name keeps its place
const struct { float x, y, wide, turn; int act; } LINE[12] = {{-25.28f, 14.14f, 0.95f, 90.0f, ACT_L}, {-8.37f, 14.18f, 0.94f, 90.0f, ACT_R}, {-8.10f, 13.49f, 0.87f, 0.23f, ACT_Z}, {-9.58f, 11.71f, 0.90f, -31.26f, ACT_Y},
    {-6.27f, 9.39f, 0.85f, -62.64f, ACT_X}, {-8.65f, 7.99f, 1.0f, -65.97f, ACT_A}, {-11.59f, 6.95f, 0.98f, -60.84f, ACT_B}, {-12.56f, 3.10f, 0.99f, -59.25f, -1},
    {-21.16f, 4.28f, 0.82f, -111.63f, -2}, {-22.24f, 3.26f, 1.42f, -97.83f, -3}, {-19.74f, 3.26f, 1.52f, -110.79f, -4}, {-21.16f, 1.98f, 1.96f, -100.48f, -5}};
struct Spot { int what; float x, y, r; };  // on the controller's picture, 200 by 148
const Spot SPOTS[] = {{S_CROSS, 164, 73.6f, 7}, {S_CIRCLE, 181.4f, 57.4f, 7}, {S_SQUARE, 145.9f, 57.4f, 7}, {S_TRIANGLE, 163.6f, 40.9f, 7}, {S_L1, 40, 21, 3}, {S_R1, 161.6f, 21, 3}, {S_L2, 40, 14.5f, 1}, {S_R2, 161.6f, 14.5f, 1},
    {-1, 133, 87.2f, 13}, {-2, 38.4f, 45.9f, 3}, {-3, 27.3f, 57.9f, 3}, {-4, 50.4f, 57.9f, 3}, {-5, 38, 69.4f, 3}};
void shapes(uint8_t* file) {
    for (auto& g : GONE) std::memset(file + g.at, 0, g.points * 8u);
    for (int i = 0; i < 12; i++) {
        float* v = reinterpret_cast<float*>(file + LINES + LINE_SIZE * i); const auto& l = LINE[i]; const float t = l.turn * 3.14159265f / 180, c = cosf(t), s = sinf(t);
        float far = 0; for (int k = 0; k < 8; k++) far = std::max(far, v[2 * k]);
        const float ex = l.x + far * l.wide * c, ey = l.y + far * l.wide * s; const Spot* best = nullptr; float bx = 0, by = 0, near = 1e9f;
        for (const Spot& p : SPOTS) { if (l.act < 0 ? p.what != l.act : p.what < 0 || set[p.what] != l.act) continue;
            const float x = -17.36f + (p.x - 100) / 8.16f, y = 5.43f - (p.y - 74) / 8.16f, d = hypotf(x - ex, y - ey); if (d < near) { near = d; best = &p; bx = x; by = y; } }
        if (!best) { std::memset(v, 0, 8 * 8); continue; }  // no button does this
        const float r = best->r / 8.16f, dx = (ex - bx) / near, dy = (ey - by) / near, x = bx + dx * r - l.x, y = by + dy * r - l.y;
        const float lx = (x * c + y * s) / l.wide, ly = -x * s + y * c, along = hypotf(far - lx, ly), nx = ly / along, ny = (far - lx) / along;
        float mean = 0; int n = 0; for (int k = 0; k < 8; k++) if (v[2 * k] < 2.0f) mean += v[2 * k + 1], n++;
        if (n != 4) continue; mean /= 4;
        for (int k = 0; k < 8; k++) if (v[2 * k] < 2.0f) { const float o = v[2 * k + 1] - mean; v[2 * k] = lx + nx * o; v[2 * k + 1] = ly + ny * o; }
    }
}
}
// A file of the game's has just been read: is it the one with the menu for the controls?
void pad_file_came(uint32_t to, uint32_t n) {
    if (n < SHAPES_END || at(to) != 0x62726573u || at(to + 8) != FILE_SIZE || at<uint8_t>(to + 0x9360 + 1) == 0 && !at(to + 0x9360)) return;
    if (at<float>(to + LINES) != at<float>(to + LINES + 8) || std::memcmp(ram(to + 0x8E0), "MDL0", 4)) return;
    shapes(ram(to)); dirty_mark(to, SHAPES_END); ps3_log("[pad] the menu for the controls is at %08x\n", unsigned(to));
}

// ---- for the renderer, on its thread
int hd_find(const void* data, uint32_t bytes, uint32_t fmt, uint32_t w, uint32_t h, int, const void* tlut, uint32_t tlutBytes) {
    uint32_t mark = 0; bool have = false;
    for (int i = 0; i < N; i++) {
        const auto& g = GAMES[i]; if (g.w != w || g.h != h || g.fmt != fmt) continue;
        const uint8_t* raw = static_cast<const uint8_t*>(data); if (!have) { mark = pad_picture_mark(raw, bytes); have = true; }
        if (mark != g.mark) continue;
        Made& m = s_made[i];
        if (g.kind == SHEET && !m.was) {  // C8 with RGB5A3, in blocks of 8 by 4
            if (tlutBytes < 512) return -1;
            const uint16_t* pal = static_cast<const uint16_t*>(tlut); m.was.reset(new uint32_t[SW * SH]); const uint8_t* p = raw;
            for (uint32_t by = 0; by < SH; by += 4) for (uint32_t bx = 0; bx < SW; bx += 8) for (uint32_t y = 0; y < 4; y++) for (uint32_t x = 0; x < 8; x++) {
                const uint32_t c = pal[*p++], r = c >> 10 & 31, q = c >> 5 & 31, b = c & 31;
                m.was[(by + y) * SW + bx + x] = c & 0x8000 ? 0xFF000000u | (r * 255 / 31) << 16 | (q * 255 / 31) << 8 | b * 255 / 31 : ((c >> 12 & 7) * 255 / 7) << 24 | ((c >> 8 & 15) * 17) << 16 | ((c >> 4 & 15) * 17) << 8 | (c & 15) * 17; }
        }
        make(i); return i;
    }
    return -1;
}
int hd_view(int id, uint32_t, uint32_t, HdView* v) { Made& m = s_made[id]; if (!make(id)) return 0; m.drawn = s_frame; *v = m.v; return 1; }
int hd_drop(void) { int any = 0; for (Made& m : s_made) if (m.data && s_frame - m.drawn >= 4) { drop(m); m.again = s_frame + 600; any = 1; } return any; }
int hd_tick(uint32_t frame) {
    s_frame = frame; for (Old& o : s_old) if (o.p && frame - o.frame > 6) { rsxFree(o.p); o.p = nullptr; }
    int fresh = 0;
    if (std::memcmp(s_set + S_CROSS, set + S_CROSS, (S_R2 - S_CROSS + 1) * sizeof(int))) {  // other buttons do these things now
        std::memcpy(s_set, set, sizeof s_set); for (int i = 0; i < N; i++) if (s_made[i].data && GAMES[i].kind == SHEET) { fill(i); fresh = 1; } }
    static uint32_t made; uint32_t now = 0;
    for (Made& m : s_made) { if (m.data && frame - m.drawn > 900) { drop(m); m.again = frame; } now += m.data != nullptr; }
    if (now != made) { made = now; fresh = 1; }
    return fresh;
}
