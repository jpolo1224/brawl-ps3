// The game's matrix products and turns for a PS3 (see fast.cpp). The Wii calculates two floats at once and turns
// bytes into floats while it loads them; on a PS3 both take many steps through memory. The sums are the game's own, in its
// order, so that what comes out is the same to the last bit.
#ifndef FAST_TEST
#include "estimate.h"
#include "game_image.h"
#include "ps3_runtime.h"
#include <altivec.h>
// This compiler makes a trip through memory of vec_splat (see VSPLAT in gx_render.c)
#undef vec_splat
#define vec_splat(v, n) __extension__ ({ vector float all_; __asm__("vspltw %0,%1,%2" : "=v"(all_) : "v"((vector float)(v)), "i"(n)); all_; })
#endif
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <type_traits>

#ifdef FAST_TEST
#define note(a, n) ((void)0)   // tools/lift: nothing is taken back there
#endif
typedef vector float VF; typedef vector unsigned char VB; typedef vector signed int VI; typedef vector signed short VS; typedef vector signed char VC;
namespace {
inline VF load(uint32_t a) { const float* p = reinterpret_cast<const float*>(ram(a)); return (VF)vec_or(vec_lvlx(0, p), vec_lvrx(16, p)); }
inline void store(VF v, uint32_t a) { note(a, 16); float* p = reinterpret_cast<float*>(ram(a)); if (a & 15) { vec_stvlx(v, 0, p); vec_stvrx(v, 16, p); } else vec_st(v, 0, p); }
inline float madd(float a, float b, float c) { return __builtin_fmaf(a, b, c); }
inline float msub(float a, float b, float c) { return __builtin_fmaf(a, b, -c); }
inline float nmadd(float a, float b, float c) { return -__builtin_fmaf(a, b, c); }
inline float nmsub(float a, float b, float c) { return -__builtin_fmaf(a, b, -c); }
const uint32_t s_last[4] __attribute__((aligned(16))) = {0, 0, 0, 0x3F800000u};
const uint32_t s_minus[4] __attribute__((aligned(16))) = {0x80000000u, 0x80000000u, 0x80000000u, 0x80000000u};
inline float about(float x) { return float(estimate_res(x)); }  // the guess that the game betters next
inline VF constant(const uint32_t* p) { return (VF)vec_ld(0, reinterpret_cast<const unsigned int*>(p)); }
}

// a x b, three rows of four each
uint32_t fast_concat(uint32_t a, uint32_t b, uint32_t to) {
    const VF b0 = load(b), b1 = load(b + 16), b2 = load(b + 32), last = constant(s_last), none = constant(s_minus);
    const VF r0 = load(a), r1 = load(a + 16), r2 = load(a + 32);
    VF x0 = vec_madd(b0, vec_splat(r0, 0), none), x1 = vec_madd(b0, vec_splat(r1, 0), none), x2 = vec_madd(b0, vec_splat(r2, 0), none);
    x0 = vec_madd(b1, vec_splat(r0, 1), x0); x1 = vec_madd(b1, vec_splat(r1, 1), x1); x2 = vec_madd(b1, vec_splat(r2, 1), x2);
    x0 = vec_madd(b2, vec_splat(r0, 2), x0); x1 = vec_madd(b2, vec_splat(r1, 2), x1); x2 = vec_madd(b2, vec_splat(r2, 2), x2);
    x0 = vec_madd(last, vec_splat(r0, 3), x0); x1 = vec_madd(last, vec_splat(r1, 3), x1); x2 = vec_madd(last, vec_splat(r2, 3), x2);
    store(x0, to); store(x1, to + 16); store(x2, to + 32); return 0;
}

// The matrix that turns back; 0 when there is none
uint32_t fast_inverse(uint32_t m, uint32_t to, uint32_t) {
    const float a = at<float>(m), b = at<float>(m + 4), c = at<float>(m + 8), x = at<float>(m + 12), d = at<float>(m + 16), e = at<float>(m + 20), f = at<float>(m + 24), y = at<float>(m + 28);
    const float g = at<float>(m + 32), h = at<float>(m + 36), i = at<float>(m + 40), z = at<float>(m + 44);
    float k00 = msub(b, f, e * c), k01 = msub(c, d, f * a), k10 = msub(h, c, b * i), k11 = msub(i, a, c * g), k20 = msub(e, i, h * f), k21 = msub(f, g, i * d);
    float l0 = msub(d, h, e * g), l1 = msub(b, g, a * h), l2 = msub(a, e, b * d);
    const float det = madd(g, k00, madd(d, k10, a * k20));
    if (det == 0.0f) return 0;
    float r = about(det); r = nmsub(det, r * r, r + r);
    k20 *= r; k21 *= r; k10 *= r; k11 *= r; k00 *= r; k01 *= r; l0 *= r; l1 *= r; l2 *= r;
    const float t0 = nmadd(k00, z, madd(k10, y, k20 * x)), t1 = nmadd(k01, z, madd(k11, y, k21 * x)), t2 = nmadd(l2, z, madd(l1, y, l0 * x));
    note(to, 48); at<float>(to) = k20; at<float>(to + 4) = k10; at<float>(to + 8) = k00; at<float>(to + 12) = t0;
    at<float>(to + 16) = k21; at<float>(to + 20) = k11; at<float>(to + 24) = k01; at<float>(to + 28) = t1;
    at<float>(to + 32) = l0; at<float>(to + 36) = l1; at<float>(to + 40) = l2; at<float>(to + 44) = t2;
    return 1;
}

// A turn as a matrix
uint32_t fast_turn(uint32_t to, uint32_t q, uint32_t) {
    const float x = at<float>(q), y = at<float>(q + 4), z = at<float>(q + 8), w = at<float>(q + 12);
    const float xx = x * x, yy = y * y, zz = z * z, zw = z * w, yw = y * w, xw = x * w;
    const float n = madd(z, z, xx) + madd(w, w, yy), i = about(n), s = i * nmsub(n, i, 2.0f) * 2.0f;
    const float p01 = madd(x, y, zw), m01 = msub(x, y, zw), p02 = madd(x, z, yw), p12 = madd(y, z, xw), m02 = nmsub(yw, 2.0f, p02), m12 = nmsub(xw, 2.0f, p12);
    const float d0 = madd(z, z, xx), d1 = zz + yy, d2 = xx + yy;
    note(to, 48); at<float>(to) = nmsub(d1, s, 1.0f); at<float>(to + 4) = m01 * s; at<float>(to + 8) = p02 * s; at<float>(to + 12) = 0;
    at<float>(to + 16) = p01 * s; at<float>(to + 20) = nmsub(d0, s, 1.0f); at<float>(to + 24) = m12 * s; at<float>(to + 28) = 0;
    at<float>(to + 32) = m02 * s; at<float>(to + 36) = p12 * s; at<float>(to + 40) = nmsub(d2, s, 1.0f); at<float>(to + 44) = 0;
    return 0;
}

// Three rows of four times four rows of four. The game's code writes each row before it reads for the next one.
uint32_t fast_project(uint32_t a, uint32_t b, uint32_t to) {
    const VF none = constant(s_minus);
    for (int i = 0; i < 3; i++, a += 16, to += 16) {
        const VF r = load(a);
        store(vec_madd(load(b + 48), vec_splat(r, 3), vec_madd(load(b + 32), vec_splat(r, 2), vec_madd(load(b + 16), vec_splat(r, 1), vec_madd(load(b), vec_splat(r, 0), none)))), to);
    }
    return 0;
}

// The same matrix times n others in a row
uint32_t fast_concats(uint32_t a, uint32_t b, uint32_t to, uint32_t n) { do { fast_concat(a, b, to); b += 48; to += 48; } while (--n); return 0; }

// The matrix that turns directions as another one turns places: three rows of three and a zero; 0 when there is none
uint32_t fast_normals(uint32_t m, uint32_t to, uint32_t) {
    const float a = at<float>(m), b = at<float>(m + 4), c = at<float>(m + 8), d = at<float>(m + 16), e = at<float>(m + 20), f = at<float>(m + 24), g = at<float>(m + 32), h = at<float>(m + 36), i = at<float>(m + 40);
    float o20 = msub(b, f, e * c), o21 = msub(c, d, f * a), o00 = msub(e, i, h * f), o01 = msub(f, g, i * d), o10 = msub(h, c, b * i), o11 = msub(i, a, c * g);
    float o02 = msub(d, h, e * g), o12 = msub(b, g, a * h), o22 = msub(a, e, b * d);
    const float det = madd(g, o20, madd(d, o10, a * o00));
    if (det == 0.0f) return 0;
    float r = about(det); r = nmsub(det, r * r, r + r);
    const float all[12] = {o00 * r, o01 * r, o02 * r, 0, o10 * r, o11 * r, o12 * r, 0, o20 * r, o21 * r, o22 * r, 0};
    note(to, 48); for (int k = 0; k < 12; k++) at<float>(to + 4 * k) = all[k];
    return 1;
}

// ---- what a match of four calls all the time
namespace {
typedef std::remove_reference<decltype(at<float>(0))>::type Fl;     // a float as it lies in the game's memory
// Whole numbers and floats change places through memory, where a PS3 waits some 40 steps when it reads what it has only just
// written. So all of them are written first, and read together.
#ifdef FAST_TEST
inline double cut(double x, int32_t& to) { to = int32_t(x); return double(to); }
inline void settle(const int64_t*) {}
inline float made(const int64_t& x) { return float(x); }
#else
inline double cut(double x, int32_t& to) { double w, back; __asm__("fctidz %0,%1" : "=d"(w) : "d"(x)); __asm__("stfiwx %1,0,%2" : "=m"(to) : "d"(w), "b"(&to)); __asm__("fcfid %0,%1" : "=d"(back) : "d"(w)); return back; }
inline void settle(const int64_t* p) { __asm__ volatile("" : : "r"(p) : "memory"); }
typedef double AliasD __attribute__((may_alias));
inline float made(const int64_t& x) { const double b = *reinterpret_cast<const AliasD*>(&x); double r; __asm__("fcfid %0,%1" : "=d"(r) : "d"(b)); return float(r); }
#endif
inline uint32_t onward(uint32_t i, uint32_t size) { return ++i < size ? i : 0; }
}

// The echo of the game's sound: 96 values for each of three sides, through three combs and three all-pass filters, then a
// little of the two others into each. The same sums in the same order, but the three sides next to each other, because a
// float is only there ten steps after its sum began.
static uint32_t echo_single(uint32_t sides, uint32_t e) {
    constexpr int N = 96;
    if (const uint32_t skip = at(e + 268)) { at(e + 268) = skip & ~2u; return 0; }
    static Fl in[3][N] __attribute__((aligned(16))), out[3][N] __attribute__((aligned(16)));
    const uint32_t more = at(e + 312), other = at(e + 316), side[3] = {at(sides), at(sides + 4), at(sides + 8)};
    for (int c = 0; c < 3; c++) for (int i = 0; i < N; i += 4) {
        VI v = (VI)load(side[c] + 4 * i); if (more) v = vec_add(v, (VI)load(at(more + 4 * c) + 4 * i));
        vec_st(vec_ctf(v, 0), 0, reinterpret_cast<float*>(in[c] + i));
    }
    const float g0 = at<float>(e + 32), g1 = at<float>(e + 36), g2 = at<float>(e + 40), k0 = at<float>(e + 140), k1 = at<float>(e + 144), k2 = at<float>(e + 148);
    const float pass = at<float>(e + 248), lowBy = at<float>(e + 264), keep = 1.0f - lowBy, late = 0.6f * at<float>(e + 308), across = 0.5f * at<float>(e + 300);
    uint32_t t0 = at(e + 12), t1 = at(e + 16), t2 = at(e + 20), ip = at(e + 56), i0 = at(e + 104), i1 = at(e + 108), i2 = at(e + 112), p0 = at(e + 176), p1 = at(e + 180);
    const uint32_t nt = at(e + 24), np = at(e + 60), n0 = at(e + 116), n1 = at(e + 120), n2 = at(e + 124), m0 = at(e + 184), m1 = at(e + 188);
    Fl *T[3], *B[3] = {}, *C[3], *D[3], *E[3], *P[3], *Q[3], *R[3]; uint32_t q0 = at(e + 212), q1 = at(e + 216), q2 = at(e + 220); const uint32_t o0 = at(e + 224), o1 = at(e + 228), o2 = at(e + 232);
    for (uint32_t c = 0; c < 3; c++) {
        T[c] = &at<float>(at(e + 4 * c)); if (np) B[c] = &at<float>(at(e + 44 + 4 * c)); C[c] = &at<float>(at(e + 68 + 12 * c)); D[c] = &at<float>(at(e + 72 + 12 * c)); E[c] = &at<float>(at(e + 76 + 12 * c));
        P[c] = &at<float>(at(e + 152 + 8 * c)); Q[c] = &at<float>(at(e + 156 + 8 * c)); R[c] = &at<float>(at(e + 200 + 4 * c));
    }
    float low0 = at<float>(e + 252), low1 = at<float>(e + 256), low2 = at<float>(e + 260);
#define EACH(X) X(0) X(1) X(2)
    for (int i = 0; i < N; i++) {
#define X(c) const float x##c = in[c][i], a##c = T[c][t0], b##c = T[c][t1], d##c = T[c][t2], u##c = C[c][i0], v##c = D[c][i1], w##c = E[c][i2], r##c = P[c][p0], s##c = Q[c][p1], z##c = R[c][q##c]; float y##c = x##c;
        EACH(X)
#undef X
        if (np) {
#define X(c) y##c = B[c][ip]; B[c][ip] = x##c;
            EACH(X)
#undef X
            ip = onward(ip, np);
        }
#define X(c) const float early##c = (g0 * a##c + g1 * b##c) + g2 * d##c; C[c][i0] = y##c + u##c * k0; D[c][i1] = y##c + v##c * k1; E[c][i2] = y##c + w##c * k2;
        EACH(X)
#undef X
#define X(c) const float f##c = ((0.0f + u##c + v##c) + w##c) + r##c * pass;
        EACH(X)
#undef X
#define X(c) P[c][p0] = f##c; const float g##c = (r##c - f##c * pass) + s##c * pass;
        EACH(X)
#undef X
#define X(c) Q[c][p1] = g##c; low##c = keep * (s##c - g##c * pass) + lowBy * low##c;
        EACH(X)
#undef X
#define X(c) const float h##c = low##c + z##c * pass;
        EACH(X)
#undef X
#define X(c) R[c][q##c] = h##c; q##c = onward(q##c, o##c);
        EACH(X)
#undef X
#define X(c) out[c][i] = (z##c - h##c * pass) * late + early##c;
        EACH(X)
#undef X
        t0 = onward(t0, nt); t1 = onward(t1, nt); t2 = onward(t2, nt); i0 = onward(i0, n0); i1 = onward(i1, n1); i2 = onward(i2, n2); p0 = onward(p0, m0); p1 = onward(p1, m1);
    }
#undef EACH
    at<float>(e + 252) = low0; at<float>(e + 256) = low1; at<float>(e + 260) = low2;
    at(e + 12) = t0; at(e + 16) = t1; at(e + 20) = t2; if (np) at(e + 56) = ip; at(e + 104) = i0; at(e + 108) = i1; at(e + 112) = i2; at(e + 176) = p0; at(e + 180) = p1; at(e + 212) = q0; at(e + 216) = q1; at(e + 220) = q2;
    const float by = at<float>(e + 320), otherBy = at<float>(e + 324);
    static Fl all[3][N] __attribute__((aligned(16))), rest[3][N] __attribute__((aligned(16)));
    for (int i = 0; i < N; i++) {
        const float l = out[0][i], r = out[1][i], s = out[2][i], x = l + (r + s) * across, y = r + (l + s) * across, z = s + (l + r) * across;
        all[0][i] = x * by; all[1][i] = y * by; all[2][i] = z * by; if (other) { rest[0][i] = x * otherBy; rest[1][i] = y * otherBy; rest[2][i] = z * otherBy; }
    }
    for (int c = 0; c < 3; c++) for (int i = 0; i < N; i += 4) store((VF)vec_cts(vec_ld(0, reinterpret_cast<const float*>(all[c] + i)), 0), side[c] + 4 * i);
    if (other) for (int c = 0; c < 3; c++) { const uint32_t to = at(other + 4 * c); for (int i = 0; i < N; i += 4) store((VF)vec_cts(vec_ld(0, reinterpret_cast<const float*>(rest[c] + i)), 0), to + 4 * i); }
    return 0;
}
// The same with four values at a time. Every line is longer than what is worked on at once, so that no value read was written
// just before: "at once" is as many as the shortest line has, up to all 96. Only the filter behind the second all-pass needs
// its last value: there the three sides go together.
namespace {
inline VF floats(const Fl* p) { const float* q = reinterpret_cast<const float*>(p); return (VF)vec_or(vec_lvlx(0, q), vec_lvrx(16, q)); }
inline void floats(VF v, Fl* p) { float* q = reinterpret_cast<float*>(p); vec_stvlx(v, 0, q); vec_stvrx(v, 16, q); }
inline VF all(float x) { static Fl one[4] __attribute__((aligned(16))); one[0] = one[1] = one[2] = one[3] = x; return vec_ld(0, reinterpret_cast<const float*>(one)); }
struct Part {   // a piece of a line that goes round; one over its end lies elsewhere meanwhile
    Fl* p; Fl* line; uint32_t at_, size, n; Fl buffer[96] __attribute__((aligned(16)));
    void read(Fl* l, uint32_t a, uint32_t s, uint32_t many) { line = l; at_ = a; size = s; n = many; if (a + many <= s) { p = l + a; return; } p = buffer; const uint32_t first = s - a; std::memcpy(buffer, l + a, 4 * first); std::memcpy(buffer + first, l, 4 * (many - first)); }
    void write() { if (p != buffer) return; const uint32_t first = size - at_; std::memcpy(line + at_, buffer, 4 * first); std::memcpy(line, buffer + first, 4 * (n - first)); }
};
}
uint32_t fast_echo(uint32_t sides, uint32_t e) {
    constexpr uint32_t N = 96; const uint32_t nt = at(e + 24), np = at(e + 60); uint32_t step = N;
    const uint32_t n[3] = {at(e + 116), at(e + 120), at(e + 124)}, m[2] = {at(e + 184), at(e + 188)}, o[3] = {at(e + 224), at(e + 228), at(e + 232)};
    for (uint32_t x : {nt, np ? np : N, n[0], n[1], n[2], m[0], m[1], o[0], o[1], o[2]}) if (x < step) step = x;
    if (at(e + 268) || (step &= ~3u) < 16) return echo_single(sides, e);
    static Fl in[3][N] __attribute__((aligned(16))), out[3][N] __attribute__((aligned(16))), early[3][N] __attribute__((aligned(16))), low[4][N] __attribute__((aligned(16)));
    static Part T0, T1, T2, B, C, D, E, P, Q, R;
    const uint32_t more = at(e + 312), other = at(e + 316), side[3] = {at(sides), at(sides + 4), at(sides + 8)};
    for (int c = 0; c < 3; c++) for (uint32_t i = 0; i < N; i += 4) {
        VI v = (VI)load(side[c] + 4 * i); if (more) v = vec_add(v, (VI)load(at(more + 4 * c) + 4 * i));
        vec_st(vec_ctf(v, 0), 0, reinterpret_cast<float*>(in[c] + i));
    }
    const float lowBy_ = at<float>(e + 264);
    const VF g0 = all(at<float>(e + 32)), g1 = all(at<float>(e + 36)), g2 = all(at<float>(e + 40)), k0 = all(at<float>(e + 140)), k1 = all(at<float>(e + 144)), k2 = all(at<float>(e + 148));
    const VF pass = all(at<float>(e + 248)), lowBy = all(lowBy_), keep = all(1.0f - lowBy_), late = all(0.6f * at<float>(e + 308)), across = all(0.5f * at<float>(e + 300)), none = constant(s_minus);
#define MUL(a, b) vec_madd(a, b, none)
#define V(x) vec_ld(0, reinterpret_cast<const float*>(x))
#define PUT(v, x) vec_st(v, 0, reinterpret_cast<float*>(x))
    uint32_t t0 = at(e + 12), t1 = at(e + 16), t2 = at(e + 20), ip = at(e + 56), i0 = at(e + 104), i1 = at(e + 108), i2 = at(e + 112), p0 = at(e + 176), p1 = at(e + 180), q[3] = {at(e + 212), at(e + 216), at(e + 220)};
    static Fl was[4] __attribute__((aligned(16))); for (int c = 0; c < 3; c++) was[c] = at<float>(e + 252 + 4 * c); was[3] = 0.0f;
    VF last = V(was); const auto on = [](uint32_t a, uint32_t by, uint32_t size) { a += by; return a >= size ? a - size : a; };
    for (uint32_t from = 0; from < N; ) {
        const uint32_t many = N - from < step ? N - from : step;
        for (uint32_t c = 0; c < 3; c++) {
            Fl* const line = &at<float>(at(e + 4 * c));
            T0.read(line, t0, nt, many); T1.read(line, t1, nt, many); T2.read(line, t2, nt, many); if (np) B.read(&at<float>(at(e + 44 + 4 * c)), ip, np, many);
            C.read(&at<float>(at(e + 68 + 12 * c)), i0, n[0], many); D.read(&at<float>(at(e + 72 + 12 * c)), i1, n[1], many); E.read(&at<float>(at(e + 76 + 12 * c)), i2, n[2], many);
            P.read(&at<float>(at(e + 152 + 8 * c)), p0, m[0], many); Q.read(&at<float>(at(e + 156 + 8 * c)), p1, m[1], many);
            const Fl* const x_ = in[c] + from;
            for (uint32_t i = 0; i < many; i += 4) {
                const VF u = floats(C.p + i), v = floats(D.p + i), w = floats(E.p + i), r = floats(P.p + i), s_ = floats(Q.p + i); VF y = V(x_ + i);
                PUT(vec_add(vec_add(MUL(g0, floats(T0.p + i)), MUL(g1, floats(T1.p + i))), MUL(g2, floats(T2.p + i))), early[c] + from + i);
                if (np) { const VF x = y; y = floats(B.p + i); floats(x, B.p + i); }
                floats(vec_add(y, MUL(u, k0)), C.p + i); floats(vec_add(y, MUL(v, k1)), D.p + i); floats(vec_add(y, MUL(w, k2)), E.p + i);
                const VF f = vec_add(vec_add(vec_add(u, v), w), MUL(r, pass)), g = vec_add(vec_sub(r, MUL(f, pass)), MUL(s_, pass));
                floats(f, P.p + i); floats(g, Q.p + i); PUT(MUL(keep, vec_sub(s_, MUL(g, pass))), low[c] + from + i);
            }
            if (np) B.write(); C.write(); D.write(); E.write(); P.write(); Q.write();
        }
        for (uint32_t i = from; i < from + many; i += 4) {
            const VF a = V(low[0] + i), b = V(low[1] + i), c = V(low[2] + i), ac = vec_mergeh(a, c), ac2 = vec_mergel(a, c), b0 = vec_mergeh(b, none), b2 = vec_mergel(b, none);
            const VF x0 = vec_add(vec_mergeh(ac, b0), MUL(lowBy, last)), x1 = vec_add(vec_mergel(ac, b0), MUL(lowBy, x0)), x2 = vec_add(vec_mergeh(ac2, b2), MUL(lowBy, x1)), x3 = vec_add(vec_mergel(ac2, b2), MUL(lowBy, x2)); last = x3;
            const VF h0 = vec_mergeh(x0, x2), h1 = vec_mergeh(x1, x3), l0 = vec_mergel(x0, x2), l1 = vec_mergel(x1, x3);
            PUT(vec_mergeh(h0, h1), low[0] + i); PUT(vec_mergel(h0, h1), low[1] + i); PUT(vec_mergeh(l0, l1), low[2] + i);
        }
        for (uint32_t c = 0; c < 3; c++) {
            R.read(&at<float>(at(e + 200 + 4 * c)), q[c], o[c], many);
            for (uint32_t i = 0; i < many; i += 4) { const VF z = floats(R.p + i), h = vec_add(V(low[c] + from + i), MUL(z, pass)); floats(h, R.p + i); PUT(vec_add(MUL(vec_sub(z, MUL(h, pass)), late), V(early[c] + from + i)), out[c] + from + i); }
            R.write(); q[c] = on(q[c], many, o[c]);
        }
        t0 = on(t0, many, nt); t1 = on(t1, many, nt); t2 = on(t2, many, nt); if (np) ip = on(ip, many, np); i0 = on(i0, many, n[0]); i1 = on(i1, many, n[1]); i2 = on(i2, many, n[2]); p0 = on(p0, many, m[0]); p1 = on(p1, many, m[1]); from += many;
    }
    PUT(last, was); for (int c = 0; c < 3; c++) at<float>(e + 252 + 4 * c) = float(was[c]);
    at(e + 12) = t0; at(e + 16) = t1; at(e + 20) = t2; if (np) at(e + 56) = ip; at(e + 104) = i0; at(e + 108) = i1; at(e + 112) = i2; at(e + 176) = p0; at(e + 180) = p1; at(e + 212) = q[0]; at(e + 216) = q[1]; at(e + 220) = q[2];
    const VF by = all(at<float>(e + 320)), otherBy = all(at<float>(e + 324)); uint32_t to[3] = {}; if (other) for (int c = 0; c < 3; c++) to[c] = at(other + 4 * c);
    for (uint32_t i = 0; i < N; i += 4) {
        const VF l = V(out[0] + i), r = V(out[1] + i), s_ = V(out[2] + i), x = vec_add(l, MUL(vec_add(r, s_), across)), y = vec_add(r, MUL(vec_add(l, s_), across)), z = vec_add(s_, MUL(vec_add(l, r), across));
        store((VF)vec_cts(MUL(x, by), 0), side[0] + 4 * i); store((VF)vec_cts(MUL(y, by), 0), side[1] + 4 * i); store((VF)vec_cts(MUL(z, by), 0), side[2] + 4 * i);
        if (other) { store((VF)vec_cts(MUL(x, otherBy), 0), to[0] + 4 * i); store((VF)vec_cts(MUL(y, otherBy), 0), to[1] + 4 * i); store((VF)vec_cts(MUL(z, otherBy), 0), to[2] + 4 * i); }
    }
#undef MUL
#undef V
#undef PUT
    return 0;
}

// The other echo of the game's sound: one line for each side, 96 whole numbers through it. What comes out goes back in by one
// share and on by another, in parts of 128.
namespace {
typedef vector unsigned short VH; typedef vector unsigned int VU;
typedef std::remove_reference<decltype(at<uint32_t>(0))>::type Wd;
const uint32_t s_seven[4] __attribute__((aligned(16))) = {7, 7, 7, 7};
const uint32_t s_sixteen[4] __attribute__((aligned(16))) = {16, 16, 16, 16};
const uint32_t s_none[4] __attribute__((aligned(16))) = {0, 0, 0, 0};
struct Share { VH by, turned; };
inline Share share(uint32_t x) { static Wd w[8] __attribute__((aligned(16))); for (int i = 0; i < 4; i++) { w[i] = x; w[4 + i] = x << 16 | x >> 16; } return {(VH)vec_ld(0, reinterpret_cast<const unsigned int*>(w)), (VH)vec_ld(16, reinterpret_cast<const unsigned int*>(w))}; }
// The low 32 bits of a product, which vectors have no instruction for: low halves, and the two crossed ones above them
inline VI times(VI a, const Share& s, VU sixteen, VU zero) { return (VI)vec_add(vec_mulo((VH)a, s.by), vec_sl(vec_msum((VH)a, s.turned, zero), sixteen)); }
}
uint32_t fast_delay(uint32_t sides, uint32_t e) {
    constexpr uint32_t N = 96;
    if (const uint32_t skip = at(e + 60)) { at(e + 60) = skip & ~2u; return 0; }
    const VU seven = (VU)constant(s_seven), sixteen = (VU)constant(s_sixteen), zero = (VU)constant(s_none); static Part line;
    for (uint32_t c = 0; c < 3; c++) {
        const uint32_t side = at(sides + 4 * c), size = at(e + 24 + 4 * c), back = at(e + 36 + 4 * c), on = at(e + 48 + 4 * c), lies = at(e + 4 * c); uint32_t i = at(e + 12 + 4 * c);
        const uint32_t step = (size < N ? size : N) & ~3u;
        if (step < 16 || i >= size) {
            for (uint32_t k = 0; k < N; k++) { const uint32_t was = at(lies + 4 * i), to = side + 4 * k; at(lies + 4 * i) = at(to) + uint32_t(int32_t(was * back) >> 7); if (++i >= size) i = 0; at(to) = uint32_t(int32_t(was * on) >> 7); }
        } else {
            const Share backBy = share(back), onBy = share(on);
            for (uint32_t from = 0; from < N; ) {
                const uint32_t many = N - from < step ? N - from : step; line.read(&at<float>(lies), i, size, many);
                for (uint32_t k = 0; k < many; k += 4) { const uint32_t to = side + 4 * (from + k); const VI was = (VI)floats(line.p + k), in = (VI)load(to);
                    floats((VF)vec_add(in, vec_sra(times(was, backBy, sixteen, zero), seven)), line.p + k); store((VF)vec_sra(times(was, onBy, sixteen, zero), seven), to); }
                line.write(); from += many; i += many; if (i >= size) i -= size;
            }
        }
        at(e + 12 + 4 * c) = i;
    }
    return 0;
}

// The matrices of a model's bones, by the model's own list: 2, which matrix, which bone: that bone's place times what turns it
// back. 3, which matrix, how many: the sum of so many others by their shares. 1: the end.
uint32_t fast_blend(uint32_t to, uint32_t flags, uint32_t model, uint32_t list) {
    if (!list) return 0;
    const uint32_t m = at(model), nodes = m + at(m + 20);
    for (uint32_t kind; (kind = *ram(list)) != 1;) {
        const uint32_t which = at<uint16_t>(list + 1);
        if (kind != 3) { fast_concat(to + 48 * which, nodes + at(nodes + 20 + 16 * (at<uint16_t>(list + 3) + 1)) + 160, game::BLEND_WORK + 48 * which); list += 5; continue; }
        uint32_t n = *ram(list + 3), flag = 0xF0000000u; const VF none = constant(s_minus); VF a = vec_sub(none, none), b = a, c = a;
        for (list += 4; n; n--, list += 6) {
            const uint32_t from = at<uint16_t>(list), p = game::BLEND_WORK + 48 * from; const VF by = vec_splat(load(list + 2), 0); const float* r = reinterpret_cast<const float*>(ram(p));
            a = vec_madd(vec_ld(0, r), by, a); b = vec_madd(vec_ld(16, r), by, b); c = vec_madd(vec_ld(32, r), by, c); flag &= from == which ? flag : uint32_t(at(flags + 4 * from));
        }
        note(flags + 4 * which, 4); at(flags + 4 * which) = flag; const uint32_t p = to + 48 * which; store(a, p); store(b, p + 16); store(c, p + 32);
    }
    return 0;
}

// Three angles, a full turn being 256, as a matrix: around x, then y, then z. The game keeps the sine and the cosine of each of
// the 256 parts, and how much they rise to the next.
uint32_t fast_angles(uint32_t to, float x, float y, float z) {
    float ax = std::fabs(x), ay = std::fabs(y), az = std::fabs(z);
    while (ax > 65536.0f) ax -= 65536.0f;
    while (ay > 65536.0f) ay -= 65536.0f;
    while (az > 65536.0f) az -= 65536.0f;
    int32_t ix, iy, iz; double wx = cut(ax, ix), wy = cut(ay, iy), wz = cut(az, iz);
    if (ax == 65536.0f) { ix = 65535; wx = 65535; }
    if (ay == 65536.0f) { iy = 65535; wy = 65535; }
    if (az == 65536.0f) { iz = 65535; wz = 65535; }
    const float fx = float(ax - wx), fy = float(ay - wy), fz = float(az - wz);
    const uint32_t X = game::SINES + (ix & 255) * 16, Y = game::SINES + (iy & 255) * 16, Z = game::SINES + (iz & 255) * 16;
    float sx = madd(at<float>(X + 8), fx, at<float>(X)), sy = madd(at<float>(Y + 8), fy, at<float>(Y)), sz = madd(at<float>(Z + 8), fz, at<float>(Z));
    const float cx = madd(at<float>(X + 12), fx, at<float>(X + 4)), cy = madd(at<float>(Y + 12), fy, at<float>(Y + 4)), cz = madd(at<float>(Z + 12), fz, at<float>(Z + 4));
    if (x < 0) sx = -sx;
    if (y < 0) sy = -sy;
    if (z < 0) sz = -sz;
    const float a = sx * cz, b = cx * cz, c = sx * sz, d = cx * sz;
    note(to, 48); at<float>(to) = cz * cy; at<float>(to + 4) = madd(a, sy, -d); at<float>(to + 8) = madd(b, sy, c); at<float>(to + 12) = 0;
    at<float>(to + 16) = sz * cy; at<float>(to + 20) = madd(c, sy, b); at<float>(to + 24) = madd(d, sy, -a); at<float>(to + 28) = 0;
    at<float>(to + 32) = -sy; at<float>(to + 36) = sx * cy; at<float>(to + 40) = cx * cy; at<float>(to + 44) = 0;
    return 0;
}

namespace {
// A number at a time between two keys, each with its time, its number and its slope: the curve the game draws between them
inline float between(uint32_t data, float t, float t0, float t1, float v0, float v1, float s0, float s1) {
    const float by = at<float>(data + 8), from = at<float>(data + 12), a = madd(by, v0, from), b = madd(by, v1, from);
    if (t == t0) return a;
    const float x = t - t0, d = t1 - t0; float r = about(d); r = nmsub(d, r * r, r + r);
    const float u = x * r, w = msub(x, r, 1.0f), h = x * w;
    return madd(h, madd(w, s0, u * s1), madd(u, u * (msub(2.0f, u, 3.0f) * (a - b)), a));
}
}

// The number that an animation has at a time. Keys of four bytes: the time in eight bits, the number in twelve, the slope in twelve
float fast_key4(uint32_t data, float t) {
    const uint32_t n = at<uint16_t>(data), keys = data + 16; int32_t now; const bool same = cut(t, now) == double(t);
    const auto only = [&](uint32_t k) { int64_t v[1] __attribute__((aligned(16))) = {int64_t(at(k) >> 12 & 0xFFF)}; settle(v); return madd(at<float>(data + 8), made(v[0]), at<float>(data + 12)); };
    const int32_t first = *ram(keys), last = *ram(keys + 4 * n - 4);
    if (t <= 0.0f || now < first || (now == first && same)) return only(keys);
    if (last <= now) return only(keys + 4 * n - 4);
    uint32_t k = keys; for (uint32_t left = n; left > 1;) { const uint32_t half = left >> 1; k += (half << 2) & ~uint32_t((now - int32_t(*ram(k + 4 * half))) >> 31); left -= half; }
    const uint32_t a = at(k), b = at(k + 4);
    int64_t v[6] __attribute__((aligned(16))) = {int64_t(a >> 24), int64_t(b >> 24), int64_t(a >> 12 & 0xFFF), int64_t(b >> 12 & 0xFFF), int64_t(int32_t(a << 20) >> 20), int64_t(int32_t(b << 20) >> 20)}; settle(v);
    return between(data, t, made(v[0]), made(v[1]), made(v[2]), made(v[3]), made(v[4]) * 0.03125f, made(v[5]) * 0.03125f);
}

// Keys of six bytes: the time in 32nd parts, the number, and the slope in 256th parts
float fast_key6(uint32_t data, float t) {
    const uint32_t n = at<uint16_t>(data), keys = data + 16; const float t32 = t * 32.0f; int32_t now; const double whole = cut(t32, now); const bool same = whole == double(t32), below = whole > double(t32);
    const auto only = [&](uint32_t k) { int64_t v[1] __attribute__((aligned(16))) = {int64_t(at<uint16_t>(k + 2))}; settle(v); return madd(at<float>(data + 8), made(v[0]), at<float>(data + 12)); };
    now -= below;
    const int32_t first = at<int16_t>(keys), last = at<int16_t>(keys + 6 * n - 6);
    if (now < first || (now == first && same)) return only(keys);
    if (last <= now) return only(keys + 6 * n - 6);
    uint32_t k = keys; for (uint32_t left = n; left > 1;) { const uint32_t half = left >> 1; k += (half * 6) & ~uint32_t((now - int32_t(at<int16_t>(k + 6 * half))) >> 31); left -= half; }
    int64_t v[6] __attribute__((aligned(16))) = {int64_t(at<int16_t>(k)), int64_t(at<int16_t>(k + 6)), int64_t(at<uint16_t>(k + 2)), int64_t(at<uint16_t>(k + 8)), int64_t(at<int16_t>(k + 4)), int64_t(at<int16_t>(k + 10))}; settle(v);
    return between(data, t, made(v[0]) * 0.03125f, made(v[1]) * 0.03125f, made(v[2]), made(v[3]), made(v[4]) * 0.00390625f, made(v[5]) * 0.00390625f);
}
