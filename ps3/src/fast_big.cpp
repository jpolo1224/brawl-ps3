// Whole functions of the game's in one go, and the loops around small ones: a scene's cameras and lights, and the matrices
// of a model's skin. The game does them with a call for every few numbers. Here every number is made by the same sums in the same order,
// and goes straight to where it belongs. tools/lift/frame.cpp holds each of them against the game's own instructions, with
// the arguments of a real match.
// Whole functions (game::BIG) answer NOT_OURS before they have written anything when there is something in it that they
// leave to the game's code. The loops (game::HOOKS) say where the game's code goes on.
#ifndef FAST_TEST
#include "estimate.h"
#include "game_image.h"
#include "ps3_runtime.h"
#include <cmath>
#include <cstdint>
#endif

uint32_t fast_concat(uint32_t, uint32_t, uint32_t), fast_inverse(uint32_t, uint32_t, uint32_t), fast_normals(uint32_t, uint32_t, uint32_t), fast_concats(uint32_t, uint32_t, uint32_t, uint32_t);
constexpr uint64_t NOT_OURS = ~0ull;
namespace big_ones {
#ifndef FAST_TEST
using W4 = uint32_t __attribute__((may_alias, aligned(1))); using W2 = uint16_t __attribute__((may_alias, aligned(1)));
inline uint32_t r32(uint32_t a) { return *reinterpret_cast<const W4*>(uintptr_t(a)); }
inline uint32_t r16(uint32_t a) { return *reinterpret_cast<const W2*>(uintptr_t(a)); }
inline uint32_t r8(uint32_t a) { return *ram(a); }
inline void w32(uint32_t a, uint32_t v) { *reinterpret_cast<W4*>(uintptr_t(a)) = v; }
inline void w16(uint32_t a, uint32_t v) { *reinterpret_cast<W2*>(uintptr_t(a)) = uint16_t(v); }
inline void w8(uint32_t a, uint32_t v) { *ram(a) = uint8_t(v); }
inline void soon(uint32_t a) { __builtin_prefetch(reinterpret_cast<const void*>(uintptr_t(a))); }
struct Fifo {
    uint8_t* p; Fifo() : p(reinterpret_cast<uint8_t*>(uintptr_t(at(FIFO)))) {}
    void end() { at(FIFO) = uint32_t(uintptr_t(p)); }
    void b(uint32_t v) { *p++ = uint8_t(v); }
    void w(uint32_t v) { *reinterpret_cast<W4*>(p) = v; p += 4; }
};
inline double root(double x) { return __builtin_sqrt(x); }
#endif
inline float f(uint32_t a) { return at<float>(a); }
inline void f(uint32_t a, float v) { at<float>(a) = v; }
inline float sum(float a, float b, float c) { return __builtin_fmaf(a, b, c); }
inline float minus(float a, float b, float c) { return __builtin_fmaf(a, b, -c); }
inline float less(float a, float b, float c) { return -__builtin_fmaf(a, b, -c); }
// Eight bytes at a time, as they are
inline void copy(uint32_t from, uint32_t to, int eights) { for (int i = 0; i < eights; i += 2, from += 16, to += 16) { const double a = at<double>(from), b = at<double>(from + 8); at<double>(to) = a; at<double>(to + 8) = b; } }

// ---- a scene's 32 cameras
// What the game keeps of each for drawing: +0 flags, +2 which one is in use, +52 the view, +1588 the projection, +3636 the
// projection as lights and +5172 as shadows need it
constexpr uint32_t CAMERAS = 0x804A7F40u, LIGHTS = 0x804A4F00u;
// The third takes a tangent. It only depends on 12 numbers of the camera and two of its flags, and hardly ever changes: the
// game makes it, and it is kept here for the next time
struct Kept { uint32_t from[13], made[12]; }; Kept s_kept[32]; uint32_t s_done, s_scene; int s_waits = -1;
inline uint32_t kind(uint32_t camera) { return (r32(camera + 112) & 0x50) | 1; }
bool one_camera(uint32_t c, uint32_t i, bool in_use) {
    if ((r32(c + 112) & 0x88) != 0x88) return false;
    const Kept& k = s_kept[i]; if (k.from[12] != kind(c)) return false;
    for (int n = 0; n < 12; n++) if (k.from[n] != r32(c + 172 + 4 * n)) return false;
    const uint32_t a = CAMERAS + 3636 + 48 * i, b = CAMERAS + 5172 + 48 * i;
    copy(c, CAMERAS + 52 + 48 * i, 6); copy(c + 48, CAMERAS + 1588 + 64 * i, 8);
    for (int n = 0; n < 12; n++) w32(a + 4 * n, k.made[n]);
    w32(b, k.from[8]); w32(b + 4, 0); w32(b + 8, 0); w32(b + 12, k.from[10]); w32(b + 16, 0); w32(b + 20, k.from[9] ^ 0x80000000u); w32(b + 24, 0); w32(b + 28, k.from[11]); w32(b + 32, 0); w32(b + 36, 0); w32(b + 40, 0); w32(b + 44, 0x3F800000u);
    if (in_use) { w16(CAMERAS + 2, i); w16(CAMERAS, r16(CAMERAS) & 0xFFFE); }
    return true;
}
constexpr uint32_t CAMERA = 248, CAMERA_SIZE = 268, IN_USE = 244;
}
// b which camera is next, d the scene. 1: all are done, 2: this one is, 0: the game does it
uint32_t fast_cameras(uint32_t, uint32_t b, uint32_t, uint32_t d, uint32_t, uint32_t, uint32_t, uint32_t) {
    using namespace big_ones; const uint32_t first = d + CAMERA;
    if (s_waits >= 0 && b == uint32_t(s_waits) + 1 && s_scene == d) {
        Kept& k = s_kept[s_waits]; const uint32_t c = first + CAMERA_SIZE * s_waits;
        for (int n = 0; n < 12; n++) { k.from[n] = r32(c + 172 + 4 * n); k.made[n] = r32(CAMERAS + 3636 + 48 * s_waits + 4 * n); } k.from[12] = kind(c);
    }
    s_waits = -1;
    if (!b) { s_done = 0; s_scene = d; const uint32_t used = r8(d + IN_USE); for (uint32_t i = 0, c = first; i < 32; i++, c += CAMERA_SIZE) { soon(c + 2 * CAMERA_SIZE); soon(c + 2 * CAMERA_SIZE + 128); if (one_camera(c, i, i == used)) s_done |= 1u << i; } }
    if (s_scene == d) { if ((s_done >> b) + 1 == (b ? 1u << (32 - b) : 0u)) return 1; if (s_done >> b & 1) return 2; }
    s_waits = int(b); s_scene = d; return 0;
}

// Its 32 lights, all of them unless one is a spot light. a is a flag for them, b which one is next, d the scene, h the stack
uint32_t fast_lights(uint32_t a, uint32_t b, uint32_t, uint32_t d, uint32_t, uint32_t, uint32_t, uint32_t h) {
    using namespace big_ones; if (b) return 0;
    const uint32_t first = d + 8824, camera = r32(h + 40), y = r32(camera + 180), z = r32(camera + 184);
    for (int i = 0; i < 32; i++) if (r8(first + 48 * i + 24) == 1) return 0;
    for (uint32_t i = 0, p = first, to = LIGHTS + 8; i < 32; i++, p += 48, to += 48) {
        w32(p + 12, y); w32(p + 16, z); if (const uint32_t w = r32(p)) w32(p, (w & ~8u) | a);
        if (r32(LIGHTS + 4) == i) { bool same = true; for (int n = 0; n < 48; n += 4) same &= r32(p + n) == r32(to + n); if (same) continue; w32(LIGHTS, 0); }
        copy(p, to, 6);
    }
    return 1;
}

// ---- the lights as the graphics chip needs them: taken over from the scene's, turned to the view, and the first eight sent
uint64_t fast_light_set(uint32_t s, uint32_t from, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {
    using namespace big_ones; const uint32_t many = r16(from), mine = r16(s), lights = r32(s + 4);
    if (mine >= many && r16(s + 2) >= r16(from + 2)) {
        uint32_t a = r32(from + 4), b = lights, c = r32(from + 8), e = r32(s + 8);
        for (uint32_t i = 0; i < many; i++, a += 68, b += 68, c += 4, e += 4) {
            const uint32_t w = r32(a); if (!(w & 4)) w32(b, r32(b) & ~4u); else if (a != b) { w32(b, w); copy(a + 4, b + 4, 8); }
            w32(e, r32(c));
        }
        c = r32(from + 12); e = r32(s + 12); for (uint32_t i = 0; i < r16(from + 2); i++, c += 12, e += 12) { const uint32_t x = r32(c), y = r32(c + 4), z = r32(c + 8); w32(e, x); w32(e + 4, y); w32(e + 8, z); }
    }
    const uint32_t v = CAMERAS + 52 + 48 * r16(CAMERAS + 2); const float m0 = f(v), m1 = f(v + 4), m2 = f(v + 8), m3 = f(v + 12), m4 = f(v + 16), m5 = f(v + 20), m6 = f(v + 24), m7 = f(v + 28), m8 = f(v + 32), m9 = f(v + 36), m10 = f(v + 40), m11 = f(v + 44);
    const uint32_t both = many < mine ? many : mine; const float one = f(game::SDA2 - 23328), none = f(game::SDA2 - 23352), far = f(game::SDA2 - 23304);
    for (uint32_t i = 0, l = lights; i < both; i++, l += 68) {
        const uint32_t w = r32(l), o = l + 4; if (!(w & 4)) continue;
        const float x = -f(o + 52), y = -f(o + 56), z = -f(o + 60), a = (m0 * x + m1 * y) + m2 * z, b = (m4 * x + m5 * y) + m6 * z, c = (m8 * x + m9 * y) + m10 * z;
        if (w & 8) {
            const float p = -a, q = -b, r = one + -c; float n = r * r + (p * p + q * q); if (none != n) n = float(root(n)); n = one / n;
            f(o + 52, p * n); f(o + 56, q * n); f(o + 60, r * n); f(o + 40, far * a); f(o + 44, far * b); f(o + 48, far * c);
        } else {
            const float p = f(o + 40), q = f(o + 44), r = f(o + 48);
            f(o + 40, sum(m2, r, m0 * p) + (m3 + m1 * q)); f(o + 44, sum(m6, r, m4 * p) + (m7 + m5 * q)); f(o + 48, sum(m10, r, m8 * p) + (m11 + m9 * q)); f(o + 52, -a); f(o + 56, -b); f(o + 60, -c);
        }
    }
    w32(s + 16, ~0u); for (int n = 20; n < 36; n += 4) w32(s + n, 0); w32(s + 36, ~0u); w32(s + 40, ~0u);
    Fifo to; uint32_t n = 0;
    for (uint32_t i = 0, l = lights; n < 8 && i < mine; i++, l += 68) if (r32(l) & 4) {
        w8(s + 36 + n, i); to.b(0x10); to.w(0xF0600u + 16 * n); for (int k = 0; k < 3; k++) to.w(0); for (int k = 12; k < 64; k += 4) to.w(r32(l + 4 + k)); n++;
    }
    to.end(); if (n) w16(r32(game::SDA2 - 23408) + 2, 1); return 0;
}

// ---- a model's matrices for drawing: the view times each of them, and what turns its directions
namespace big_ones {
// A node of the model by its number, 0 when it has none
inline uint32_t node(uint32_t model, uint32_t i) { const uint32_t o = r32(model + 20); if (!o) return 0; const uint32_t d = model + o, e = r32(d + 16 * (i + 1) + 20); return e ? d + e : 0; }
inline void turn_only(uint32_t from, uint32_t to) { for (int i = 0; i < 3; i++, from += 16, to += 12) { const uint32_t a = r32(from), b = r32(from + 4), c = r32(from + 8); w32(to, a); w32(to + 4, b); w32(to + 8, c); } }
// The matrix for directions, three rows of three, with the guess bettered twice
inline void directions(uint32_t m, uint32_t to) {
    const float a = f(m), b = f(m + 4), c = f(m + 8), d = f(m + 16), e = f(m + 20), g = f(m + 24), h = f(m + 32), i = f(m + 36), j = f(m + 40);
    float o00 = minus(e, j, i * g), o01 = minus(g, h, j * d), o10 = minus(i, c, b * j), o11 = minus(j, a, c * h), o20 = minus(b, g, e * c), o21 = minus(c, d, g * a), o02 = minus(d, i, e * h), o12 = minus(b, h, a * i), o22 = minus(a, e, b * d);
    const float det = sum(h, o20, sum(d, o10, a * o00)); if (det == 0.0f) return;
    float r = float(estimate_res(det)); r = less(det, r * r, r + r); r = less(det, r * r, r + r);
    f(to, o00 * r); f(to + 4, o01 * r); f(to + 8, o02 * r); f(to + 12, o10 * r); f(to + 16, o11 * r); f(to + 20, o12 * r); f(to + 24, o20 * r); f(to + 28, o21 * r); f(to + 32, o22 * r);
}
}
uint64_t fast_skin(uint32_t to, uint32_t turns, uint32_t from, uint32_t flags, uint32_t many, uint32_t view, uint32_t model_at, uint32_t normals, uint32_t) {
    using namespace big_ones; if (!many) return 0;
    for (uint32_t i = 0; i < many; i++) if (r32(flags + 4 * i) & 255) return NOT_OURS;     // turned to the camera: the game's own
    const uint32_t model = r32(model_at), nodes = model + 64 + r32(model + 100) + 4, W = game::BLEND_WORK;
    if (many > 1) fast_concats(view, from, to, many); else fast_concat(view, from, to);
    for (uint32_t i = 0; i < many; i++) {
        const uint32_t id = r32(nodes + 4 * i), out = to + 48 * i; if (!(id >> 31)) if (const uint32_t n = node(model, id); n && r32(n + 20) & 0x400) { const uint32_t up = node(model, r32(n + 28)); fast_concat(W + 48 * (up ? r32(up + 16) : 0), from + 48 * i, out); }
        if (!turns) continue;
        const uint32_t t = turns + 36 * i, s = normals + 48 * i;
        if (r32(flags + 4 * i) & 0x20000000u) { if (normals) { copy(out, s, 6); w32(s + 12, 0); w32(s + 28, 0); w32(s + 44, 0); } turn_only(out, t); }
        else if (normals) { fast_normals(out, s, 0); turn_only(s, t); } else directions(out, t);
    }
    return 0;
}
