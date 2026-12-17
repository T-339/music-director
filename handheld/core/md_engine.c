/* md_engine.c: md-core's engine: automation, oscillators, filters, voices and the mixing graph.
 * A port of buildGraph() and the Web Audio building blocks used by js/01-audio.js. */
#include "md_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI_F 3.14159265358979f
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ================================================================ automation */

void md_param_init(MdParam *p, float v)
{
    p->base_t = 0.0; p->base_v = v; p->base_target = 0; p->tgt = v; p->tc = 1.0f; p->n = 0;
}

static void param_insert(MdParam *p, int type, double t, float v, float tc)
{
    int i;
    if (p->n >= MD_MAX_PEV) return;      /* full: a recipe never needs this many */
    i = p->n;
    while (i > 0 && p->ev[i - 1].time > t) { p->ev[i] = p->ev[i - 1]; i--; }
    p->ev[i].type = type; p->ev[i].time = t; p->ev[i].value = v; p->ev[i].tc = tc;
    p->n++;
}
void md_param_set(MdParam *p, double t, float v) { param_insert(p, EV_SET, t, v, 0); }
void md_param_lin(MdParam *p, double t, float v) { param_insert(p, EV_LIN, t, v, 0); }
void md_param_exp(MdParam *p, double t, float v) { param_insert(p, EV_EXP, t, v, 0); }
void md_param_target(MdParam *p, double t, float v, float tc) { param_insert(p, EV_TARGET, t, v, tc > 1e-5f ? tc : 1e-5f); }
void md_param_cancel(MdParam *p, double t)
{
    while (p->n > 0 && p->ev[p->n - 1].time >= t) p->n--;
}

static float base_value(const MdParam *p, double t)
{
    if (p->base_target && t > p->base_t)
        return p->tgt + (p->base_v - p->tgt) * expf(-(float)(t - p->base_t) / p->tc);
    return p->base_v;
}

/* Move the known starting point up to time t, applying every event that has happened. */
static void param_advance(MdParam *p, double t)
{
    while (p->n > 0 && p->ev[0].time <= t) {
        MdPEv ev = p->ev[0];
        int i;
        if (ev.type == EV_TARGET) {
            p->base_v = base_value(p, ev.time);
            p->base_target = 1; p->tgt = ev.value; p->tc = ev.tc;
        } else {
            p->base_v = ev.value; p->base_target = 0;
        }
        p->base_t = ev.time;
        for (i = 1; i < p->n; i++) p->ev[i - 1] = p->ev[i];
        p->n--;
    }
}

float md_param_get(MdParam *p, double t)
{
    param_advance(p, t);
    if (p->n > 0 && (p->ev[0].type == EV_LIN || p->ev[0].type == EV_EXP)) {
        double t0 = p->base_t, t1 = p->ev[0].time;
        float v0 = base_value(p, t0), v1 = p->ev[0].value;
        float f = (t1 > t0) ? (float)((t - t0) / (t1 - t0)) : 1.0f;
        if (f < 0) f = 0;
        if (p->ev[0].type == EV_LIN) return v0 + (v1 - v0) * f;
        if (v0 * v1 > 0) return v0 * powf(v1 / v0, f);
        return v0;
    }
    return base_value(p, t);
}

/* ================================================================ random numbers */

static uint32_t xs32(uint32_t *s)
{
    uint32_t x = *s ? *s : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}
float md_rand(MdEngine *e) { return (xs32(&e->rng) >> 8) * (1.0f / 16777216.0f); }
float md_rnd(MdEngine *e, float a, float b) { return a + md_rand(e) * (b - a); }
float md_mtof(float m) { return 440.0f * powf(2.0f, (m - 69.0f) / 12.0f); }

/* ================================================================ sine table */

#define SIN_N 4096
static float g_sin[SIN_N + 1];
static inline float sin_tab(float ph)   /* ph in cycles, 0..1 */
{
    float x = ph * SIN_N;
    int i = (int)x;
    float f = x - (float)i;
    i &= SIN_N - 1;
    return g_sin[i] + (g_sin[i + 1] - g_sin[i]) * f;
}

/* ================================================================ filters (Web Audio's BiquadFilterNode) */

void md_filter_init(MdFilter *f, int type, float freq, float q)
{
    memset(f, 0, sizeof *f);
    f->type = type; f->q = q; f->gain_db = 0;
    md_param_init(&f->freq, freq);
    f->last_f = -1;
}

/* Web Audio's formulas, worked out in single precision from the sine table: called every block while a
   filter sweeps, and double-precision sin, cos and pow cost thousands of cycles each on the RG280V. */
void md_filter_coefs(MdFilter *f, float freq, int sr)
{
    float fr = freq, nyq = sr * 0.5f, ph, s, sh, omc, c, alpha, A, b0, b1, b2, a0, a1, a2, inv;
    if (fr < 1.0f) fr = 1.0f;
    if (fr > nyq * 0.999f) fr = nyq * 0.999f;
    if (f->q != f->cq || f->gain_db != f->cgain || f->ql == 0.0f) {
        f->cq = f->q; f->cgain = f->gain_db;
        f->ql = powf(10.0f, f->q / 20.0f);      /* Web Audio: Q in dB for lowpass and highpass */
        f->A = powf(10.0f, f->gain_db / 40.0f);
    }
    A = f->A;
    ph = fr / (float)sr;                         /* w0 / 2 pi */
    s = sin_tab(ph);
    sh = sin_tab(ph * 0.5f);
    omc = 2.0f * sh * sh;                        /* 1 - cos w0, accurate for low frequencies too */
    c = 1.0f - omc;
    switch (f->type) {
    case FT_LOWPASS:
    case FT_HIGHPASS:
        alpha = s / (2.0f * f->ql);
        if (f->type == FT_LOWPASS) { b0 = omc * 0.5f; b1 = omc; b2 = omc * 0.5f; }
        else { b0 = (2.0f - omc) * 0.5f; b1 = -(2.0f - omc); b2 = (2.0f - omc) * 0.5f; }
        a0 = 1.0f + alpha; a1 = -2.0f * c; a2 = 1.0f - alpha;
        break;
    case FT_BANDPASS:
        alpha = s / (2.0f * (f->q > 1e-4f ? f->q : 1e-4f));
        b0 = alpha; b1 = 0; b2 = -alpha; a0 = 1.0f + alpha; a1 = -2.0f * c; a2 = 1.0f - alpha;
        break;
    case FT_PEAKING:
        alpha = s / (2.0f * (f->q > 1e-4f ? f->q : 1e-4f));
        b0 = 1.0f + alpha * A; b1 = -2.0f * c; b2 = 1.0f - alpha * A;
        a0 = 1.0f + alpha / A; a1 = -2.0f * c; a2 = 1.0f - alpha / A;
        break;
    case FT_HIGHSHELF:
    case FT_LOWSHELF: {
        float sa;
        alpha = s * 0.70710678f;                 /* s / 2 * sqrt(2): shelf slope S = 1 */
        sa = 2.0f * sqrtf(A) * alpha;
        if (f->type == FT_HIGHSHELF) {
            b0 = A * ((A + 1) + (A - 1) * c + sa); b1 = -2 * A * ((A - 1) + (A + 1) * c); b2 = A * ((A + 1) + (A - 1) * c - sa);
            a0 = (A + 1) - (A - 1) * c + sa; a1 = 2 * ((A - 1) - (A + 1) * c); a2 = (A + 1) - (A - 1) * c - sa;
        } else {
            b0 = A * ((A + 1) - (A - 1) * c + sa); b1 = 2 * A * ((A - 1) - (A + 1) * c); b2 = A * ((A + 1) - (A - 1) * c - sa);
            a0 = (A + 1) + (A - 1) * c + sa; a1 = -2 * ((A - 1) + (A + 1) * c); a2 = (A + 1) + (A - 1) * c - sa;
        }
        break;
    }
    default:
        b0 = 1; b1 = b2 = 0; a0 = 1; a1 = a2 = 0;
    }
    /* The top of the range. Web Audio: a low-pass at Nyquist passes everything, a high-pass passes nothing. Just
       below it the formulas put a pole next to -1, and with the frequency moving block by block (a sampled hi-hat's
       filter sweeps to 21.9 kHz) that rings at Nyquist here; a low-pass that high changes nothing anyone can hear,
       so from 98% of Nyquist it passes everything too. */
    if ((f->type == FT_LOWPASS && freq >= nyq * 0.98f) || (f->type == FT_HIGHPASS && freq >= nyq)) {
        b0 = f->type == FT_LOWPASS ? 1.0f : 0.0f; b1 = b2 = 0; a0 = 1; a1 = a2 = 0;
    }
    inv = 1.0f / a0;
    f->b0 = b0 * inv; f->b1 = b1 * inv; f->b2 = b2 * inv; f->a1 = a1 * inv; f->a2 = a2 * inv;
    f->last_f = freq;
    {   /* the fixed-point copy: Q28 holds -8..8, enough for all but the steepest shelf boosts (those stay in float) */
        float c[5];
        int k;
        c[0] = f->b0; c[1] = f->b1; c[2] = f->b2; c[3] = -f->a1; c[4] = -f->a2;
        f->q_ok = 1;
        for (k = 0; k < 5; k++) {
            float v = c[k] * 268435456.0f;
            if (fabsf(c[k]) >= 7.99f) { f->q_ok = 0; break; }
            f->qc[k] = (int32_t)(v + (v >= 0.0f ? 0.5f : -0.5f));
        }
    }
}

/* Filters run in fixed point by default: on the RG280V's MIPS chip a floating-point operation waits about 7 cycles for
   the one before it, and a biquad is a chain of them, so the whole-number version runs about 2.5 times faster. One
   switch for the whole program, so the engine test can time both ways. */
static int g_fixed = 1;
void md_fixed_filters(int on) { g_fixed = on ? 1 : 0; }
int md_fixed_filters_on(void) { return g_fixed; }

static void filter_update(MdFilter *f, double t, int sr)
{
    float fr = md_param_get(&f->freq, t);
    if (fr != f->last_f) md_filter_coefs(f, fr, sr);
}

/* ================================================================ oscillators */


static inline float poly_blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

/* ================================================================ mixing, four samples at a time */
/* The RG280V's chip runs one instruction after another and each floating-point result takes several cycles, so a
   plain loop (load, multiply-add, store, next) waits on every step: 25 cycles a sample on the device. Four samples
   loaded together, worked together and stored together let the waits overlap. `restrict` tells the compiler the
   buffers don't overlap, so it may load the next ones before storing these. Each kernel does what its plain loop did,
   in the same order, so the sound is the same. */

static void mix_in(float *restrict o, const float *restrict x, float g, int m)   /* o += x * g */
{
    int i = 0;
    for (; i + 4 <= m; i += 4) {
        float x0 = x[i], x1 = x[i + 1], x2 = x[i + 2], x3 = x[i + 3];
        float o0 = o[i], o1 = o[i + 1], o2 = o[i + 2], o3 = o[i + 3];
        o[i] = o0 + x0 * g; o[i + 1] = o1 + x1 * g; o[i + 2] = o2 + x2 * g; o[i + 3] = o3 + x3 * g;
    }
    for (; i < m; i++) o[i] += x[i] * g;
}

static void mix_in2(float *restrict L, float *restrict R, const float *restrict x, float gl, float gr, int m)   /* a mono source into L and R */
{
    int i = 0;
    for (; i + 4 <= m; i += 4) {
        float x0 = x[i], x1 = x[i + 1], x2 = x[i + 2], x3 = x[i + 3];
        float l0 = L[i], l1 = L[i + 1], l2 = L[i + 2], l3 = L[i + 3];
        float r0 = R[i], r1 = R[i + 1], r2 = R[i + 2], r3 = R[i + 3];
        L[i] = l0 + x0 * gl; L[i + 1] = l1 + x1 * gl; L[i + 2] = l2 + x2 * gl; L[i + 3] = l3 + x3 * gl;
        R[i] = r0 + x0 * gr; R[i + 1] = r1 + x1 * gr; R[i + 2] = r2 + x2 * gr; R[i + 3] = r3 + x3 * gr;
    }
    for (; i < m; i++) { L[i] += x[i] * gl; R[i] += x[i] * gr; }
}

static void mix_in_st(float *restrict L, float *restrict R, const float *restrict sl, const float *restrict sr, float g, int m)   /* stereo, one gain */
{
    mix_in(L, sl, g, m);
    mix_in(R, sr, g, m);
}

static void scale_into(float *restrict o, const float *restrict x, float g, int m)   /* o = x * g */
{
    int i = 0;
    for (; i + 4 <= m; i += 4) {
        float x0 = x[i], x1 = x[i + 1], x2 = x[i + 2], x3 = x[i + 3];
        o[i] = x0 * g; o[i + 1] = x1 * g; o[i + 2] = x2 * g; o[i + 3] = x3 * g;
    }
    for (; i < m; i++) o[i] = x[i] * g;
}

static void add_in(float *restrict o, const float *restrict x, int m)   /* o += x */
{
    int i = 0;
    for (; i + 4 <= m; i += 4) {
        float x0 = x[i], x1 = x[i + 1], x2 = x[i + 2], x3 = x[i + 3];
        float o0 = o[i], o1 = o[i + 1], o2 = o[i + 2], o3 = o[i + 3];
        o[i] = o0 + x0; o[i + 1] = o1 + x1; o[i + 2] = o2 + x2; o[i + 3] = o3 + x3;
    }
    for (; i < m; i++) o[i] += x[i];
}

/* x *= a gain moving in a straight line from g by dg a sample (the envelope across a block). Four gains step along
   side by side instead of one waiting on the last: the same line, to within the last bit of rounding. */
static void ramp_mul(float *restrict x, float g, float dg, int m)
{
    int i = 0;
    float g0 = g, g1 = g + dg, g2 = g + 2.0f * dg, g3 = g + 3.0f * dg, d4 = 4.0f * dg;
    for (; i + 4 <= m; i += 4) {
        float x0 = x[i], x1 = x[i + 1], x2 = x[i + 2], x3 = x[i + 3];
        x[i] = x0 * g0; x[i + 1] = x1 * g1; x[i + 2] = x2 * g2; x[i + 3] = x3 * g3;
        g0 += d4; g1 += d4; g2 += d4; g3 += d4;
    }
    for (; i < m; i++) { x[i] *= g0; g0 += dg; }
}

/* A note's last step in one pass: the envelope (a gain moving in a straight line, as ramp_mul) times the note,
   into L and R at their pan gains, and into up to two sends. On the RG280V writing memory is the slow part, so
   doing this in one pass, rather than storing the note back after the envelope and then reading it once per
   bus, saves most of the time this step took. The same sums as ramp_mul then mix_in2 and mix_in, so the sound is
   the same. s1/s2 may be NULL. */
static void voice_out(const float *restrict x, float g, float dg, float *restrict L, float *restrict R, float gl, float gr,
                      float *restrict s1, float g1, float *restrict s2, float g2, int m)
{
    int i = 0;
    float g0 = g, gg1 = g + dg, gg2 = g + 2.0f * dg, gg3 = g + 3.0f * dg, d4 = 4.0f * dg;
    if (!s1) {
        for (; i + 4 <= m; i += 4) {
            float a0 = x[i] * g0, a1 = x[i + 1] * gg1, a2 = x[i + 2] * gg2, a3 = x[i + 3] * gg3;
            float l0 = L[i], l1 = L[i + 1], l2 = L[i + 2], l3 = L[i + 3];
            float r0 = R[i], r1 = R[i + 1], r2 = R[i + 2], r3 = R[i + 3];
            L[i] = l0 + a0 * gl; L[i + 1] = l1 + a1 * gl; L[i + 2] = l2 + a2 * gl; L[i + 3] = l3 + a3 * gl;
            R[i] = r0 + a0 * gr; R[i + 1] = r1 + a1 * gr; R[i + 2] = r2 + a2 * gr; R[i + 3] = r3 + a3 * gr;
            g0 += d4; gg1 += d4; gg2 += d4; gg3 += d4;
        }
    } else if (!s2) {
        for (; i + 4 <= m; i += 4) {
            float a0 = x[i] * g0, a1 = x[i + 1] * gg1, a2 = x[i + 2] * gg2, a3 = x[i + 3] * gg3;
            float l0 = L[i], l1 = L[i + 1], l2 = L[i + 2], l3 = L[i + 3];
            float r0 = R[i], r1 = R[i + 1], r2 = R[i + 2], r3 = R[i + 3];
            float v0 = s1[i], v1 = s1[i + 1], v2 = s1[i + 2], v3 = s1[i + 3];
            L[i] = l0 + a0 * gl; L[i + 1] = l1 + a1 * gl; L[i + 2] = l2 + a2 * gl; L[i + 3] = l3 + a3 * gl;
            R[i] = r0 + a0 * gr; R[i + 1] = r1 + a1 * gr; R[i + 2] = r2 + a2 * gr; R[i + 3] = r3 + a3 * gr;
            s1[i] = v0 + a0 * g1; s1[i + 1] = v1 + a1 * g1; s1[i + 2] = v2 + a2 * g1; s1[i + 3] = v3 + a3 * g1;
            g0 += d4; gg1 += d4; gg2 += d4; gg3 += d4;
        }
    } else {
        for (; i + 4 <= m; i += 4) {
            float a0 = x[i] * g0, a1 = x[i + 1] * gg1, a2 = x[i + 2] * gg2, a3 = x[i + 3] * gg3;
            float l0 = L[i], l1 = L[i + 1], l2 = L[i + 2], l3 = L[i + 3];
            float r0 = R[i], r1 = R[i + 1], r2 = R[i + 2], r3 = R[i + 3];
            L[i] = l0 + a0 * gl; L[i + 1] = l1 + a1 * gl; L[i + 2] = l2 + a2 * gl; L[i + 3] = l3 + a3 * gl;
            R[i] = r0 + a0 * gr; R[i + 1] = r1 + a1 * gr; R[i + 2] = r2 + a2 * gr; R[i + 3] = r3 + a3 * gr;
            l0 = s1[i]; l1 = s1[i + 1]; l2 = s1[i + 2]; l3 = s1[i + 3];
            r0 = s2[i]; r1 = s2[i + 1]; r2 = s2[i + 2]; r3 = s2[i + 3];
            s1[i] = l0 + a0 * g1; s1[i + 1] = l1 + a1 * g1; s1[i + 2] = l2 + a2 * g1; s1[i + 3] = l3 + a3 * g1;
            s2[i] = r0 + a0 * g2; s2[i + 1] = r1 + a1 * g2; s2[i + 2] = r2 + a2 * g2; s2[i + 3] = r3 + a3 * g2;
            g0 += d4; gg1 += d4; gg2 += d4; gg3 += d4;
        }
    }
    for (; i < m; i++) {
        float a = x[i] * g0;
        L[i] += a * gl; R[i] += a * gr;
        if (s1) s1[i] += a * g1;
        if (s2) s2[i] += a * g2;
        g0 += dg;
    }
}

static void ramp_mix_st(float *restrict L, float *restrict R, const float *restrict sl, const float *restrict sr, float g, float dg, int m)
{
    int i = 0;
    float g0 = g, g1 = g + dg, g2 = g + 2.0f * dg, g3 = g + 3.0f * dg, d4 = 4.0f * dg;
    for (; i + 4 <= m; i += 4) {
        float a0 = sl[i], a1 = sl[i + 1], a2 = sl[i + 2], a3 = sl[i + 3];
        float l0 = L[i], l1 = L[i + 1], l2 = L[i + 2], l3 = L[i + 3];
        L[i] = l0 + a0 * g0; L[i + 1] = l1 + a1 * g1; L[i + 2] = l2 + a2 * g2; L[i + 3] = l3 + a3 * g3;
        a0 = sr[i]; a1 = sr[i + 1]; a2 = sr[i + 2]; a3 = sr[i + 3];
        l0 = R[i]; l1 = R[i + 1]; l2 = R[i + 2]; l3 = R[i + 3];
        R[i] = l0 + a0 * g0; R[i + 1] = l1 + a1 * g1; R[i + 2] = l2 + a2 * g2; R[i + 3] = l3 + a3 * g3;
        g0 += d4; g1 += d4; g2 += d4; g3 += d4;
    }
    for (; i < m; i++) { L[i] += sl[i] * g0; R[i] += sr[i] * g0; g0 += dg; }
}

/* ================================================================ plucked strings (ksBuffer / ksBufferV, run live) */

/* Read the string at a playback rate (twang slides up into the note), with linear interpolation: a block at a time,
   into dst (times g; added to it unless `first`), with the string's state held in local variables (kept in registers
   rather than written back to the voice every sample). The position is k whole samples plus fraction f; at the usual
   rate of exactly 1 only the whole part moves. The same sums as ks_gen, in the same order. */
static void ks_block(MdVoice *v, float rate, float g, float *restrict dst, int m, int first)
{
    float *ring = v->ks_ring;
    float last = v->ks_last, lp = v->ks_lp, damp = v->ks_damp, prev = v->ks_prev_out, cur_o = v->ks_cur_out, f = v->ks_fr;
    int idx = v->ks_idx, p = v->ks_p, gi = v->ks_i, len = v->ks_len, k = v->ks_k, gen = v->ks_gen, n;
    float ca, cl, fade, lc, od, ol;
    switch (v->ks_variant) {
    case KS_SOFT: ca = 0.45f; cl = 0.55f; fade = 30; lc = 0.18f; od = 0.0f; ol = 1.1f; break;
    case KS_BRIGHT: ca = 0.5f; cl = 0.5f; fade = 30; lc = 0.6f; od = 0.75f; ol = 0.35f; break;
    default: ca = 0.5f; cl = 0.5f; fade = 40; lc = 0.35f; od = 0.6f; ol = 0.7f; break;
    }
    n = 0;
    /* The usual case, most of a note: rate 1, past the fade-in, the string still sounding. Then each sample read
       makes exactly one new sample of the string, so the loop needs none of the general one's tests, and two
       samples are worked side by side (the string is at least two samples long, so they never touch the same
       place in it). The same sums as the general loop, but for the smoothing's rounding. */
    if (rate == 1.0f && gen == k + 1 && gi == gen && (float)gi >= fade) {
        int run = len - gi, j;
        float y0, y1, lk = 1.0f - lc;   /* the smoothing written as one multiply-add on the last value, not two steps */
        if (run > m) run = m;
        for (j = 0; j + 2 <= run; j += 2) {
            float c0, c1, o0, o1;
            int i1 = idx + 1 >= p ? 0 : idx + 1;
            c0 = ring[idx]; c1 = ring[i1];
            ring[idx] = (c0 * ca + last * cl) * damp;
            ring[i1] = (c1 * ca + c0 * cl) * damp;
            last = c1;
            idx = i1 + 1 >= p ? 0 : i1 + 1;
            lp = c0 * lc + lp * lk; o0 = c0 * od + lp * ol;
            lp = c1 * lc + lp * lk; o1 = c1 * od + lp * ol;
            y0 = (cur_o + (o0 - cur_o) * f) * g;
            y1 = (o0 + (o1 - o0) * f) * g;
            prev = o0; cur_o = o1;
            if (first) { dst[j] = y0; dst[j + 1] = y1; }
            else { dst[j] += y0; dst[j + 1] += y1; }
        }
        for (; j < run; j++) {
            float c0 = ring[idx], o0;
            ring[idx] = (c0 * ca + last * cl) * damp;
            last = c0;
            if (++idx >= p) idx = 0;
            lp = c0 * lc + lp * lk; o0 = c0 * od + lp * ol;
            y0 = (cur_o + (o0 - cur_o) * f) * g;
            prev = cur_o; cur_o = o0;
            dst[j] = first ? y0 : dst[j] + y0;
        }
        gi += run; gen += run; k += run; n = run;
    }
    for (; n < m; n++) {
        float y = 0.0f;
        if (k < len) {
            while (gen <= k + 1) {   /* the string's next sample (ks_gen) */
                float o = 0.0f;
                if (gi < len) {
                    float cur = ring[idx], d;
                    ring[idx] = (cur * ca + last * cl) * damp;
                    last = cur;
                    d = gi < fade ? cur * ((float)gi / fade) : cur;
                    if (++idx >= p) idx = 0;
                    gi++;
                    lp += (d - lp) * lc;
                    o = d * od + lp * ol;
                }
                prev = cur_o; cur_o = o; gen++;
            }
            y = prev + (cur_o - prev) * f;
            if (rate == 1.0f) k++;
            else {
                f += rate;
                if (f >= 1.0f) { int w = (int)f; k += w; f -= (float)w; }
            }
        }
        y *= g;
        dst[n] = first ? y : dst[n] + y;
    }
    v->ks_last = last; v->ks_lp = lp; v->ks_prev_out = prev; v->ks_cur_out = cur_o; v->ks_fr = f;
    v->ks_idx = idx; v->ks_i = gi; v->ks_k = k; v->ks_gen = gen;
}

void md_voice_ks(MdEngine *e, MdVoice *v, int m, int variant)
{
    float fr = md_mtof((float)m);
    int p = (int)floorf(e->sr / fr + 0.5f), i;
    uint32_t r = (e->seed0 * 2654435761u) ^ (0x12345u + (uint32_t)m * 7919u + (uint32_t)variant * 104729u);   /* same note, same string */
    if (p < 2) p = 2;
    if (p > MD_KS_MAX) p = MD_KS_MAX;
    v->ks_variant = variant; v->ks_p = p; v->ks_idx = 0; v->ks_i = 0;
    v->ks_last = 0; v->ks_lp = 0; v->ks_k = 0; v->ks_fr = v->sub;   /* read between samples, as for noise */ v->ks_gen = 0; v->ks_prev_out = v->ks_cur_out = 0;
    for (i = 0; i < p; i++) {
        float rn = (xs32(&r) >> 8) * (2.0f / 16777216.0f) - 1.0f;
        v->ks_ring[i] = variant == KS_SOFT ? rn * 0.6f + (i < p / 2 ? 0.4f : -0.4f) : rn;
    }
    switch (variant) {
    case KS_SOFT: v->ks_len = (int)(e->sr * 2.6f); v->ks_damp = 0.997f - (m - 40) * 0.0002f; break;
    case KS_BRIGHT: v->ks_len = (int)(e->sr * 1.8f); v->ks_damp = 0.9975f - (m - 40) * 0.00025f; break;
    default: v->ks_len = (int)(e->sr * 2.2f); v->ks_damp = 0.996f - (m - 40) * 0.0003f; break;
    }
    md_param_init(&v->ks_rate, 1.0f);
    md_voice_add_src(v, SRC_KS, 1, 0, 1, 0, 0);
    {   /* the voice can't outlast its string */
        int64_t end = v->start + v->ks_len + 2;
        if (v->stop > end) v->stop = end;
    }
}

/* ================================================================ pad channel strips */

static float pad_tone_hz(float x) { float f = 180.0f * powf(2.0f, x * 6.8f); return f < 20000.0f ? f : 20000.0f; }   /* toneHz */
static void make_drive(float *c, int n, float k);

/* applyPadFx: the strip's settings */
static void strip_apply(MdEngine *e, MdStrip *s, const MdPadFx *fx)
{
    int c;
    float da = floorf(fx->drive * 20.0f + 0.5f) / 20.0f;
    s->fx = *fx;
    for (c = 0; c < 2; c++) {
        s->low[c].gain_db = fx->low; md_filter_coefs(&s->low[c], 220, e->sr);
        s->mid[c].gain_db = fx->mid; md_filter_coefs(&s->mid[c], 1000, e->sr);
        s->high[c].gain_db = fx->high; md_filter_coefs(&s->high[c], 3500, e->sr);
        s->tone[c].q = 0.7f + fx->res * 16.0f; md_filter_coefs(&s->tone[c], pad_tone_hz(fx->tone), e->sr);
    }
    if (da != s->drv_amt || !s->drv_on) {
        s->drv_amt = da; s->drv_on = da > 0.0f;
        if (s->drv_on) make_drive(s->drv_tab, 2048, da * 0.6f);
    }
}

/* the strip for this pad and destination: the one it already has, or a free one (padRig's r.strip) */
static int strip_for(MdEngine *e, int owner, int graph, int dest)
{
    int i, free_i = -1;
    for (i = 0; i < MD_MAX_STRIPS; i++) {
        MdStrip *s = &e->strips[i];
        if (s->used && s->owner == owner && s->graph == graph && s->dest == dest) {
            if (memcmp(&s->fx, &e->ctx_fx, sizeof s->fx)) strip_apply(e, s, &e->ctx_fx);
            if (s->fxc_on != e->ctx_chain_on || (s->fxc_on && memcmp(&s->fxc, &e->ctx_chain, sizeof s->fxc))) {
                int k;
                for (k = 0; k < MD_FX_SLOTS; k++) if (s->fxc.slot[k].type != e->ctx_chain.slot[k].type) s->fx_reset = 1;
                s->fxc = e->ctx_chain; s->fxc_on = e->ctx_chain_on;
            }
            return i;
        }
        if (!s->used && free_i < 0) free_i = i;
    }
    if (free_i < 0) return -1;   /* all in use: the note plays straight into the pads' path */
    {
        MdStrip *s = &e->strips[free_i];
        int c;
        s->used = 1; s->owner = owner; s->graph = graph; s->dest = dest;
        s->stereo = 0; s->touched = 0; s->hold = 0; s->drv_on = 0; s->drv_amt = -1.0f;
        for (c = 0; c < 2; c++) {
            md_filter_init(&s->low[c], FT_LOWSHELF, 220, 1.0f);
            md_filter_init(&s->mid[c], FT_PEAKING, 1000, 0.9f);
            md_filter_init(&s->high[c], FT_HIGHSHELF, 3500, 1.0f);
            md_filter_init(&s->tone[c], FT_LOWPASS, 20000, 0.7f);
        }
        memset(s->L, 0, sizeof s->L); memset(s->R, 0, sizeof s->R);
        strip_apply(e, s, &e->ctx_fx);
        s->fxc = e->ctx_chain; s->fxc_on = e->ctx_chain_on; s->fx_reset = 1;
    }
    return free_i;
}

/* ================================================================ voices */

MdVoice *md_voice_new(MdEngine *e, double t, double stop, int dest)
{
    MdVoice *v = NULL;
    int i;
    for (i = 0; i < e->nvoices; i++) if (!e->voices[i].active) { v = &e->voices[i]; break; }
    if (!v) {
        /* Pool full: the quietest recording that has let go of its note, or else the voice that will end soonest
           (it's usually fading out). */
        int64_t best = 0; int bi = -1;
        double now = (double)e->now / e->sr;
        float qb = 0.0f;
        for (i = 0; i < e->nvoices; i++) {
            MdVoice *u = &e->voices[i];
            if (u->rel_t > 0.0 && now > u->rel_t) {
                float g = fabsf(md_param_get(&u->env, now));
                if (bi < 0 || g < qb) { qb = g; bi = i; }
            }
        }
        if (bi < 0)
            for (i = 0; i < e->nvoices; i++)
                if (bi < 0 || e->voices[i].stop < best) { best = e->voices[i].stop; bi = i; }
        if (bi < 0) { e->stats.notes_dropped++; return NULL; }
        v = &e->voices[bi];
        e->stats.voices_stolen++;
    }
    {
        float *ring = v->ks_ring;
        memset(v, 0, sizeof *v);
        v->ks_ring = ring;
    }
    v->active = 1;
    v->smp_hq = e->hh;
    /* Like Web Audio, a sound starts on the first sample at or after its time. Rounding to the nearest
       sample could start it just before its own gain events, at the GainNode's default of 1: a loud click. */
    v->start = (int64_t)ceil(t * e->sr - 1e-6);
    v->sub = (float)((double)v->start - t * e->sr);
    if (v->sub < 0.0f || v->sub >= 1.0f) v->sub = 0.0f;
    if (v->start < e->now) { v->start = e->now; v->sub = 0.0f; }
    v->stop = (int64_t)ceil(stop * e->sr - 1e-6);
    if (v->stop <= v->start) v->stop = v->start + 1;
    v->dest = dest;
    md_param_init(&v->pitch, 440.0f);
    md_param_init(&v->vib_depth, 0.0f);
    md_param_init(&v->env, 1.0f);           /* a GainNode starts at 1 */
    md_param_init(&v->send_verb, 0.0f);
    md_param_init(&v->send_dly, 0.0f);
    md_param_init(&v->send_gate, 0.0f);
    md_param_init(&v->ks_rate, 1.0f);
    v->pre = 1.0f; v->post = 1.0f; v->postA = 1.0f; v->postB = 1.0f; v->dry = 1.0f;
    v->rng = xs32(&e->rng);
    v->graph = e->cur;
    v->dry_mul = e->ctx_dry;
    v->send_scale = e->ctx_send;
    v->tag = e->ctx_tag;
    v->tune = e->ctx_tune;
    v->strip = e->ctx_strip_owner >= 0 ? strip_for(e, e->ctx_strip_owner, e->cur, dest) : -1;
    v->meter = e->cur == MD_GRAPH_PADS ? (e->ctx_meter >= 0 ? MD_METER_PAD + e->ctx_meter : -1)
             : dest >= 0 && dest < 8 ? MD_METER_LAY + dest
             : dest == DEST_DUCK ? MD_METER_LAY + MD_LAY_BASS : dest == DEST_DUCKPAD ? MD_METER_LAY + MD_LAY_PAD
             : dest == DEST_GUITARIN ? MD_METER_LAY + MD_LAY_GUITAR : -1;   /* (the bass and pad go through the ducking, as dest_layer says) */
    if (v->strip >= 0) {
        MdStrip *st = &e->strips[v->strip];
        int hold = (int)(v->start - e->now) + e->sr / 2;   /* keep the strip until the note starts (it may be planned ahead) */
        if (st->hold < hold) st->hold = hold;
        v->send_scale *= e->ctx_fx.vol;   /* the strip's sends (r.sends) carry the pad's volume */
    }
    if (e->ctx_pan_on) md_voice_pan(e, v, 0);   /* md_note_pan: the note goes through a panner of its own */
    if (e->ctx_dry_lp > 0.0f) {
        v->dry_lp_on = 1;
        md_filter_init(&v->dry_lp, FT_LOWPASS, e->ctx_dry_lp, 1.0f);   /* a BiquadFilterNode's Q starts at 1 */
        md_filter_coefs(&v->dry_lp, e->ctx_dry_lp, e->sr);
    }
    return v;
}

void md_voice_add_src(MdVoice *v, int type, float ratio, float cents, float gain, int route, int vib)
{
    MdSrc *s;
    if (!v || v->nsrc >= MD_MAX_SRC) return;
    s = &v->src[v->nsrc++];
    /* Chromium's built-in saw and square waves are scaled so the band-limited ripple (Gibbs overshoot,
       about 18% over) stays inside full scale: 1/1.1785 and 1/1.1790 for 2048 partials */
    if (type == SRC_SAW) gain *= 0.8485f;
    else if (type == SRC_SQUARE) gain *= 0.8482f;
    s->type = type; s->ratio = ratio; s->cents = cents; s->gain = gain; s->route = route; s->vib = vib;
    /* Web Audio's waves start at zero, rising: match their starting phase. */
    s->phase = type == SRC_SAW ? 0.5f : 0.0f;
    s->frac = v->sub;
    if (type == SRC_NOISE) s->phase = (xs32(&v->rng) >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

MdFilter *md_voice_add_filter(MdVoice *v, int type, float freq, float q)
{
    MdFilter *f;
    if (!v || v->nf >= MD_MAX_FILT) return NULL;
    f = &v->f[v->nf];
    md_filter_init(f, type, freq, q);
    v->fgain[v->nf] = 1.0f;
    v->nf++;
    return f;
}

void md_voice_pan(MdEngine *e, MdVoice *v, float p)
{
    float x = p * e->st.width, xx;   /* st.fx.width of the note's sound path */
    if (!v) return;
    if (e->ctx_pan_on) x += e->ctx_pan * e->st.width;   /* and md_note_pan's panner after the sound's own */
    if (x < -1) x = -1;
    if (x > 1) x = 1;
    xx = (x + 1.0f) * 0.5f;                  /* StereoPanner, mono in: equal power */
    v->panned = 1; v->pan_l = cosf(xx * PI_F * 0.5f); v->pan_r = sinf(xx * PI_F * 0.5f);
}

void md_env(MdParam *g, double t, float a, float peak, float d, float sus, float rel, double end)
{
    md_param_set(g, t, 0.0001f);
    md_param_lin(g, t + a, peak);
    md_param_target(g, t + a, peak * sus, d);
    md_param_target(g, end, 0.0001f, rel);
}

void md_duck(MdEngine *e, double t)
{
    float sc = e->st.sidechain;
    double now = (double)e->now / e->sr;
    MdParam *ps[2];
    int i;
    ps[0] = &MD_G(e)->duck; ps[1] = &MD_G(e)->duck_pad;   /* duckNodes(): the pads' own while a pad plays */
    for (i = 0; i < 2; i++) {
        md_param_cancel(ps[i], t - 0.001 > now ? t - 0.001 : now);
        md_param_target(ps[i], t, 1.0f - sc * 0.8f, 0.004f);
        md_param_target(ps[i], t + 0.03, 1.0f, 0.09f);
    }
}

/* Each stage of a voice works through the whole block in its own loop, with what it needs held in local
   variables. Writing into a float buffer one sample at a time would make the compiler reload every filter
   setting and state from the voice after each write (it can't rule out that they share memory), which is
   slow on the RG280V's chip. */

/* a recording (AudioBufferSourceNode): read at the playback rate, between samples by straight lines, looping
   from the loop's end back to its start; silent after the end of a recording that doesn't loop */
static void smp_block(MdVoice *v, float g, float *restrict dst, int m, int first)
{
    const int16_t *x = v->smp;
    uint32_t p = v->smp_pos, len = v->smp_len, ls = v->smp_ls, le = v->smp_le;
    float fr = v->smp_frac, inc = v->smp_inc, sc = g * (1.0f / 32768.0f), y;
    int i, loop = v->smp_loop;
    if (v->smp_hq) {   /* the handheld: four samples and a curve through them (Hermite), much less grit than a line */
        for (i = 0; i < m; i++) {
            if (p < len) {
                uint32_t q = p + 1, r = p + 2;
                float a = p ? x[p - 1] : x[p], b = x[p], c, d, c1, c2, c3;
                if (loop) { if (q >= le) q -= le - ls; if (r >= le) r -= le - ls; }
                c = q < len ? x[q] : 0.0f; d = r < len ? x[r] : 0.0f;
                c1 = 0.5f * (c - a); c2 = a - 2.5f * b + 2.0f * c - 0.5f * d; c3 = 0.5f * (d - a) + 1.5f * (b - c);
                y = (((c3 * fr + c2) * fr + c1) * fr + b) * sc;
            } else y = 0.0f;
            dst[i] = first ? y : dst[i] + y;
            fr += inc;
            if (fr >= 1.0f) {
                uint32_t w = (uint32_t)fr;
                p += w; fr -= (float)w;
                if (loop) while (p >= le) p -= le - ls;
            }
        }
        if (!loop && p >= len) v->smp_done = 1;
        v->smp_pos = p; v->smp_frac = fr;
        return;
    }
    for (i = 0; i < m; i++) {
        if (p < len) {
            uint32_t q = p + 1;
            float a = x[p], b;
            if (loop && q >= le) q = ls;
            b = q < len ? x[q] : 0.0f;
            y = (a + (b - a) * fr) * sc;
        } else y = 0.0f;
        dst[i] = first ? y : dst[i] + y;
        fr += inc;
        if (fr >= 1.0f) {
            uint32_t w = (uint32_t)fr;
            p += w; fr -= (float)w;
            if (loop) while (p >= le) p -= le - ls;
        }
    }
    if (!loop && p >= len) v->smp_done = 1;
    v->smp_pos = p; v->smp_frac = fr;
}

static void src_block(MdVoice *v, MdSrc *s, float inc, float rate, float *restrict dst, int m, int first)
{
    float ph = s->phase, g = s->gain, y;
    int i;
    switch (s->type) {
    case SRC_SINE:
        for (i = 0; i < m; i++) {
            float x = ph * SIN_N; int j = (int)x; float f = x - (float)j;
            j &= SIN_N - 1;
            y = (g_sin[j] + (g_sin[j + 1] - g_sin[j]) * f) * g;
            dst[i] = first ? y : dst[i] + y;
            ph += inc; if (ph >= 1.0f) ph -= 1.0f;
        }
        break;
    case SRC_SAW:
        for (i = 0; i < m; i++) {
            y = (2.0f * ph - 1.0f - poly_blep(ph, inc)) * g;
            dst[i] = first ? y : dst[i] + y;
            ph += inc; if (ph >= 1.0f) ph -= 1.0f;
        }
        break;
    case SRC_SQUARE:
        for (i = 0; i < m; i++) {
            float p2 = ph + 0.5f; if (p2 >= 1.0f) p2 -= 1.0f;
            y = ((ph < 0.5f ? 1.0f : -1.0f) + poly_blep(ph, inc) - poly_blep(p2, inc)) * g;
            dst[i] = first ? y : dst[i] + y;
            ph += inc; if (ph >= 1.0f) ph -= 1.0f;
        }
        break;
    case SRC_TRI:
        for (i = 0; i < m; i++) {
            y = (ph < 0.25f ? 4.0f * ph : (ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f)) * g;
            dst[i] = first ? y : dst[i] + y;
            ph += inc; if (ph >= 1.0f) ph -= 1.0f;
        }
        break;
    case SRC_NOISE: {
        uint32_t r = v->rng; float fr = s->frac;
        for (i = 0; i < m; i++) {
            float nx;
            r ^= r << 13; r ^= r >> 17; r ^= r << 5;
            nx = (r >> 8) * (2.0f / 16777216.0f) - 1.0f;
            y = (ph + (nx - ph) * fr) * g;      /* read between samples: see md_voice_new */
            dst[i] = first ? y : dst[i] + y;
            ph = nx;
        }
        v->rng = r ? r : 0x9E3779B9u;
        s->phase = ph;
        return;
    }
    case SRC_KS:
        ks_block(v, rate, g, dst, m, first);
        return;
    case SRC_SAMPLE:
        smp_block(v, g, dst, m, first);
        return;
    default:
        if (first) for (i = 0; i < m; i++) dst[i] = 0.0f;
        return;
    }
    if (ph >= 1.0f || ph < 0.0f) ph -= floorf(ph);
    s->phase = ph;
}

/* Changing between the two kinds of state (the engine test's switch, or a filter whose coefficients stop fitting Q28)
   carries the filter's memory across, so nothing clicks. Fixed point uses direct form I (the last two inputs and
   outputs), float the transposed direct form II (two sums). */
static void filter_to_float(MdFilter *f)
{
    if (f->q_state == 2) {
        float x1 = f->x1 * (1.0f / 16777216.0f), x2 = f->x2 * (1.0f / 16777216.0f);
        float y1 = f->y1 * (1.0f / 16777216.0f), y2 = f->y2 * (1.0f / 16777216.0f);
        f->z1 = f->b1 * x1 - f->a1 * y1 + f->b2 * x2 - f->a2 * y2;
        f->z2 = f->b2 * x1 - f->a2 * y1;
    }
    f->q_state = 1;
}

static int32_t q24(float v)
{
    if (v > 127.0f) v = 127.0f;
    if (v < -127.0f) v = -127.0f;
    return (int32_t)(v * 16777216.0f);
}

static void filter_to_fixed(MdFilter *f)
{
    f->x1 = f->x2 = f->y1 = f->y2 = 0; f->err = 0;
    if (f->q_state == 1 && fabsf(f->a2) > 1e-6f) {   /* the outputs that give the same two sums, with no past input */
        float y1 = -f->z2 / f->a2, y2 = -(f->z1 + f->a1 * y1) / f->a2;
        f->y1 = q24(y1); f->y2 = q24(y2);
    }
    f->q_state = 2;
}

/* Signals are Q24 in the fixed-point version (-128..128, far more than any point in the engine reaches), the sums 64-bit.
   The bits each shift drops are added into the next sample, so the rounding noise is pushed up out of the way: without
   that a low cutoff (a filter with a lot of gain at the bottom) lifts it into earshot. The conversions to and from
   float are separate passes, four samples at a time: the RG280V's floating-point unit waits several cycles for each
   result, and four at once lets the waits overlap. Several filters in a row convert once (filters_series). */
static void to_q24(const float *in, int32_t *out, int m)
{
    const float k = 16777216.0f;
    int i = 0;
    for (; i + 4 <= m; i += 4) {
        float a = in[i] * k, b = in[i + 1] * k, c = in[i + 2] * k, d = in[i + 3] * k;
        out[i] = (int32_t)a; out[i + 1] = (int32_t)b; out[i + 2] = (int32_t)c; out[i + 3] = (int32_t)d;
    }
    for (; i < m; i++) out[i] = (int32_t)(in[i] * k);
}

static void from_q24(const int32_t *in, float *out, int m)
{
    const float k = 1.0f / 16777216.0f;
    int i = 0;
    for (; i + 4 <= m; i += 4) {
        float a = (float)in[i], b = (float)in[i + 1], c = (float)in[i + 2], d = (float)in[i + 3];
        out[i] = a * k; out[i + 1] = b * k; out[i + 2] = c * k; out[i + 3] = d * k;
    }
    for (; i < m; i++) out[i] = (float)in[i] * k;
}

static void filter_q(MdFilter *f, int32_t *buf, int m)
{
    const int32_t c0 = f->qc[0], c1 = f->qc[1], c2 = f->qc[2], c3 = f->qc[3], c4 = f->qc[4];
    int32_t x1, x2, y1, y2;
    uint32_t err;
    int i;
    if (f->q_state != 2) filter_to_fixed(f);
    x1 = f->x1; x2 = f->x2; y1 = f->y1; y2 = f->y2; err = f->err;
    for (i = 0; i < m; i++) {
        int32_t x = buf[i], y;
        int64_t acc = (int64_t)err + (int64_t)c0 * x + (int64_t)c1 * x1 + (int64_t)c2 * x2 + (int64_t)c3 * y1 + (int64_t)c4 * y2;
        y = (int32_t)(acc >> 28);
        err = (uint32_t)acc & 0x0fffffffu;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        buf[i] = y;
    }
    f->x1 = x1; f->x2 = x2; f->y1 = y1; f->y2 = y2; f->err = err;
}

static void filter_float(MdFilter *f, const float *in, float *out, int m)
{
    float b0, b1, b2, a1, a2, z1, z2;
    int i;
    if (f->q_state != 1) filter_to_float(f);
    b0 = f->b0; b1 = f->b1; b2 = f->b2; a1 = f->a1; a2 = f->a2; z1 = f->z1; z2 = f->z2;
    for (i = 0; i < m; i++) {
        float x = in[i], y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        out[i] = y;
    }
    f->z1 = z1; f->z2 = z2;
}

static void filter_block(MdFilter *f, const float *in, float *out, int m)
{
    if (g_fixed && f->q_ok) {
        int32_t q[MD_BLOCK];
        to_q24(in, q, m);
        filter_q(f, q, m);
        from_q24(q, out, m);
    } else {
        filter_float(f, in, out, m);
    }
}

/* filters one after another on buf, converted to fixed point once */
static void filters_series(MdFilter *const *fl, int n, float *buf, int m)
{
    int k, all = g_fixed;
    for (k = 0; k < n && all; k++) if (!fl[k]->q_ok) all = 0;
    if (all && n > 1) {
        int32_t q[MD_BLOCK];
        to_q24(buf, q, m);
        for (k = 0; k < n; k++) filter_q(fl[k], q, m);
        from_q24(q, buf, m);
    } else {
        for (k = 0; k < n; k++) filter_block(fl[k], buf, buf, m);
    }
}

void md_filter_run(MdFilter *f, float *buf, int n) { filter_block(f, buf, buf, n); }

/* the reverb going back to one channel: the two filters' memories averaged */
static void filter_mix(MdFilter *a, const MdFilter *b)
{
    a->z1 = (a->z1 + b->z1) * 0.5f; a->z2 = (a->z2 + b->z2) * 0.5f;
    a->x1 = (int32_t)(((int64_t)a->x1 + b->x1) / 2); a->x2 = (int32_t)(((int64_t)a->x2 + b->x2) / 2);
    a->y1 = (int32_t)(((int64_t)a->y1 + b->y1) / 2); a->y2 = (int32_t)(((int64_t)a->y2 + b->y2) / 2);
    a->err = 0;
}

static void shape_block(MdCurve cv, float *buf, int m, float post)
{
    int i;
    for (i = 0; i < m; i++) buf[i] = md_shape(cv, buf[i]) * post;
}

static void voice_render(MdEngine *e, MdVoice *v, int64_t bstart, int n)
{
    int s0 = (int)(v->start - bstart), s1 = (int)(v->stop - bstart), i, k, m, hasA = 0, hasB = 0;
    double t0, t1;
    float pitch, vibc = 0.0f, inc[MD_MAX_SRC], e0, e1, tr0 = 1, tr1 = 1, sv, sd, sg, rate = 1.0f, de;
    float A[MD_BLOCK], B[MD_BLOCK], P[MD_BLOCK];
    float *L, *R;
    MdGraph *gr_;
    if (v->stop <= bstart) { v->active = 0; return; }
    if (s0 < 0) s0 = 0;
    if (s1 > n) s1 = n;
    if (s0 >= s1) return;
    m = s1 - s0;
    t0 = (double)(bstart + s0) / e->sr;
    t1 = (double)(bstart + s1) / e->sr;

    pitch = md_param_get(&v->pitch, t0);
    if (v->tune != 1.0f) pitch *= v->tune;   /* md_note_tune (1 for every note but a pitch shifter's) */
    if (v->vib_rate > 0) {
        vibc = md_param_get(&v->vib_depth, t0) * sin_tab(v->vib_phase);
        v->vib_phase += v->vib_rate * m / e->sr;
        v->vib_phase -= (float)(int)v->vib_phase;
    }
    for (k = 0; k < v->nsrc; k++) {
        MdSrc *s = &v->src[k];
        float c = s->cents + (s->vib ? vibc : 0.0f);
        inc[k] = pitch * s->ratio * (c != 0.0f ? exp2f(c / 1200.0f) : 1.0f) / e->sr;
        if (inc[k] > 0.49f) inc[k] = 0.49f;
    }
    if (v->fdet_on && v->nf) {   /* a recording's filter: its frequency times 2^(detune/1200), at most half the rate */
        float c = md_param_get(&v->fdet, t0), fq = v->fdet_base * exp2f(c / 1200.0f);
        if (fq > e->sr * 0.5f) fq = e->sr * 0.5f;
        md_param_init(&v->f[0].freq, fq);
    }
    for (k = 0; k < v->nf; k++) filter_update(&v->f[k], t0, e->sr);
    if (v->nsrc && v->src[0].type == SRC_KS) { rate = md_param_get(&v->ks_rate, t0); if (v->tune != 1.0f) rate *= v->tune; }
    e0 = md_param_get(&v->env, t0);
    e1 = md_param_get(&v->env, t1);
    if (v->trem_rate > 0) {
        tr0 = 1.0f + v->trem_depth * sin_tab(v->trem_phase);
        v->trem_phase += v->trem_rate * m / e->sr;
        v->trem_phase -= (float)(int)v->trem_phase;
        tr1 = 1.0f + v->trem_depth * sin_tab(v->trem_phase);
    }
    sv = md_param_get(&v->send_verb, t0);
    sd = md_param_get(&v->send_dly, t0);
    sg = md_param_get(&v->send_gate, t0);
    e0 *= tr0; e1 *= tr1;
    de = (e1 - e0) / (float)m;

    /* sources, into route A (through the shaper and filters) and route B (straight to the envelope) */
    for (k = 0; k < v->nsrc; k++) {
        MdSrc *s = &v->src[k];
        if (s->route) { src_block(v, s, inc[k], rate, B, m, !hasB); hasB = 1; }
        else { src_block(v, s, inc[k], rate, A, m, !hasA); hasA = 1; }
    }
    if (!hasA) for (i = 0; i < m; i++) A[i] = 0.0f;
    if (v->pre != 1.0f) for (i = 0; i < m; i++) A[i] *= v->pre;
    if (v->shape.c && !v->shape_after_env) shape_block(v->shape, A, m, 1.0f);
    if (v->nf) {
        if (v->fpar) {
            for (i = 0; i < m; i++) P[i] = 0.0f;
            for (k = 0; k < v->nf; k++) {
                float fg = v->fgain[k];
                {
                    float tmp[MD_BLOCK];
                    filter_block(&v->f[k], A, tmp, m);
                    for (i = 0; i < m; i++) P[i] += fg * tmp[i];
                }
            }
            for (i = 0; i < m; i++) A[i] = P[i];
        } else {
            MdFilter *fl[MD_MAX_FILT];
            for (k = 0; k < v->nf; k++) fl[k] = &v->f[k];
            filters_series(fl, v->nf, A, m);
        }
    }
    /* the two routes, the envelope, the shaper after it */
    {
        float pa = v->postA, pb = v->postB;
        if (hasB) {
            if (pa != 1.0f) for (i = 0; i < m; i++) A[i] *= pa;
            mix_in(A, B, pb, m);
        } else if (pa != 1.0f) for (i = 0; i < m; i++) A[i] *= pa;
    }
    /* the level meters: every fourth block (8 ms at 32 kHz; the screen reads them 20 times a second), the loudest of
       4 points in it, at the envelope's larger end */
    if (v->meter >= 0 && !(e->meter_blk & 3)) {
        float pk = 0.0f, ee = fabsf(e0) > fabsf(e1) ? fabsf(e0) : fabsf(e1);
        for (i = 0; i < m; i += 16) { float a = fabsf(A[i]); if (a > pk) pk = a; }
        pk *= ee * v->dry * v->dry_mul;
        if (pk > e->meter[v->meter]) e->meter[v->meter] = pk;
    }
    /* into the destination (or the pad's channel strip), and the sends */
    gr_ = &e->g[v->graph];
    if (v->strip >= 0) {
        MdStrip *st = &e->strips[v->strip];
        L = st->L + s0; R = st->R + s0;
        st->touched = 1;
        if (v->panned) st->stereo = 1;
    } else {
        L = gr_->bufL[v->dest] + s0; R = gr_->bufR[v->dest] + s0;
        gr_->touched[v->dest] = 1;
    }
    sv *= v->send_scale; sd *= v->send_scale; sg *= v->send_scale;
    {
        float gl = v->dry * v->dry_mul * (v->panned ? v->pan_l : 1.0f), gr = v->dry * v->dry_mul * (v->panned ? v->pan_r : 1.0f);
        float *snd[3], sgn[3];
        int ns = 0;
        if (sv != 0.0f) { snd[ns] = gr_->verb_in + s0; sgn[ns++] = sv; gr_->verb_touched = 1; }
        if (sd != 0.0f) { snd[ns] = gr_->dly_in + s0; sgn[ns++] = sd; gr_->dly_touched = 1; }
        if (sg != 0.0f) { snd[ns] = gr_->gate_in + s0; sgn[ns++] = sg; gr_->gate_touched = 1; }
        if (!v->dry_lp_on && !(v->shape_after_env && v->shape.c) && ns < 3) {   /* the usual case: one pass */
            voice_out(A, e0, de, L, R, gl, gr, ns > 0 ? snd[0] : NULL, ns > 0 ? sgn[0] : 0.0f, ns > 1 ? snd[1] : NULL, ns > 1 ? sgn[1] : 0.0f, m);
        } else {
            ramp_mul(A, e0, de, m);
            if (v->shape_after_env && v->shape.c) shape_block(v->shape, A, m, v->post);
            if (v->dry_lp_on) {
                filter_block(&v->dry_lp, A, P, m);
                mix_in2(L, R, P, gl, gr, m);
            } else {
                mix_in2(L, R, A, gl, gr, m);
            }
            for (k = 0; k < ns; k++) mix_in(snd[k], A, sgn[k], m);
        }
    }
    /* a recording that has run out: nothing more comes from it (a block more for the filter to settle) */
    if (v->smp_done && v->stop > bstart + n + MD_BLOCK) v->stop = bstart + n + MD_BLOCK;
    /* a recording's note that has let go and faded below -80 dB: the web app keeps it to the end of its release
       time, but nothing more of it can be heard, and the voice is wanted (a full sampled band needs about 85) */
    if (v->rel_t > 0.0 && t1 > v->rel_t && v->stop > bstart + n + MD_BLOCK && fabsf(md_param_get(&v->env, t1)) < 1e-4f)
        v->stop = bstart + n + MD_BLOCK;
    if (v->stop <= bstart + n) v->active = 0;
}

/* ================================================================ effects */

static void make_drive(float *c, int n, float k)   /* driveCurve(k) */
{
    int i;
    float d = tanhf(1 + k * 30);
    for (i = 0; i < n; i++) { float x = (float)i / (n - 1) * 2 - 1; c[i] = tanhf(x * (1 + k * 30)) / d; }
}

static int verb_init(struct MdVerb *r, int sr, float sec, int bright)
{
    static const float dl[4] = { 0.0297f, 0.0371f, 0.0411f, 0.0437f }, pn[4] = { -0.7f, 0.7f, -0.35f, 0.35f };
    int k;
    md_filter_init(&r->pre, FT_LOWPASS, bright ? 7000.0f : 5200.0f, 1.0f);
    md_filter_coefs(&r->pre, bright ? 7000.0f : 5200.0f, sr);
    for (k = 0; k < 4; k++) {
        float xx = (pn[k] + 1) * 0.5f;
        r->len[k] = (int)(dl[k] * sr + 0.5f); r->size[k] = r->len[k] + 128; r->pos[k] = 0;
        r->line[k] = (float *)calloc((size_t)r->size[k], sizeof(float));
        r->line_r[k] = (float *)calloc((size_t)r->size[k], sizeof(float));
        if (!r->line[k] || !r->line_r[k]) return -1;
        md_filter_init(&r->lp[k], FT_LOWPASS, bright ? 6000.0f : 3800.0f, -6.0f);
        md_filter_coefs(&r->lp[k], bright ? 6000.0f : 3800.0f, sr);
        r->fb[k] = powf(10.0f, -3.0f * dl[k] / sec); if (r->fb[k] > 0.85f) r->fb[k] = 0.85f;
        r->pl[k] = cosf(xx * PI_F * 0.5f); r->pr[k] = sinf(xx * PI_F * 0.5f);
        if (pn[k] <= 0.0f) {   /* StereoPanner, stereo in: the left keeps its side, the right is shared out */
            float a = (pn[k] + 1.0f) * PI_F * 0.5f;
            r->sm[k][0] = 1.0f; r->sm[k][1] = 0.0f; r->sm[k][2] = cosf(a); r->sm[k][3] = sinf(a);
        } else {
            float a = pn[k] * PI_F * 0.5f;
            r->sm[k][0] = cosf(a); r->sm[k][1] = sinf(a); r->sm[k][2] = 0.0f; r->sm[k][3] = 1.0f;
        }
        r->ul[k] = r->sm[k][0] + r->sm[k][2]; r->ur[k] = r->sm[k][1] + r->sm[k][3];
    }
    r->out = 0.55f;
    return 0;
}

/* One loop of the reverb (delay -> lowpass -> feedback), its output added into y */
static float verb_line(float *line, MdFilter *f, float fb, int *pos, int len, int size, const float *x, float *y, int n)
{
    float d[MD_BLOCK], peak = 0.0f;
    int i, p = *pos;
    /* Chromium runs a feedback loop one 128-sample block late: the input comes out after len samples,
       each trip round the loop takes len + 128. The line is len + 128 long; the input is written len
       ahead of the read point, the feedback at it. len is far longer than a block, so a block's reads
       never see its own writes: read them all, filter, then write. */
    for (i = 0; i < n; i++) { d[i] = line[p]; if (++p >= size) p = 0; }
    filter_block(f, d, y, n);
    p = *pos;
    for (i = 0; i < n; i++) {
        int ah = p + len;
        float o = y[i];
        if (ah >= size) ah -= size;
        line[p] = o * fb;
        line[ah] += x[i];
        if (fabsf(o) > peak) peak = fabsf(o);
        if (++p >= size) p = 0;
    }
    *pos = p;
    return peak;
}

/* cheapVerb. Its taps are StereoPanners, which treat a mono and a stereo input differently. The main reverb's input
   is always stereo in the app (the band's layer strips send to it, at zero), so a mono send arrives on both sides
   (upmix: no extra work, other gains). in_r is the right channel when the two sides differ (a pad's channel strip
   sending to it), else NULL: then the reverb runs a second set of loops for the right. */
static void verb_block(struct MdVerb *r, const float *in, const float *in_r, int has_in, float *L, float *R, int n)
{
    float x[MD_BLOCK], xr[MD_BLOCK], y[MD_BLOCK], yr[MD_BLOCK], peak = 0.0f, pk;
    int i, k, st = has_in && in_r;
    if (!has_in) {
        if (r->idle) return;                  /* silent and nothing coming in: nothing to do */
        for (i = 0; i < n; i++) x[i] = xr[i] = 0.0f;
        st = r->stereo;                       /* the tail keeps the channels it had */
    } else {
        r->idle = 0;
        memcpy(x, in, sizeof(float) * n);
        if (st) memcpy(xr, in_r, sizeof(float) * n);
    }
    if (st && !r->stereo) {                   /* turning stereo: the right starts as a copy of the left */
        r->pre_r = r->pre;
        for (k = 0; k < 4; k++) { memcpy(r->line_r[k], r->line[k], sizeof(float) * r->size[k]); r->lp_r[k] = r->lp[k]; }
    } else if (!st && r->stereo) {            /* back to mono: the two channels mixed down */
        filter_mix(&r->pre, &r->pre_r);
        for (k = 0; k < 4; k++) {
            float *a = r->line[k], *b = r->line_r[k];
            for (i = 0; i < r->size[k]; i++) a[i] = (a[i] + b[i]) * 0.5f;
            filter_mix(&r->lp[k], &r->lp_r[k]);
        }
    }
    r->stereo = st;
    filter_block(&r->pre, x, x, n);
    if (st) filter_block(&r->pre_r, xr, xr, n);
    for (k = 0; k < 4; k++) {
        int pos = r->pos[k];
        pk = verb_line(r->line[k], &r->lp[k], r->fb[k], &pos, r->len[k], r->size[k], x, y, n);
        if (pk > peak) peak = pk;
        if (!st) {
            float gl = (r->upmix ? r->ul[k] : r->pl[k]) * r->out, gr = (r->upmix ? r->ur[k] : r->pr[k]) * r->out;
            mix_in2(L, R, y, gl, gr, n);
        } else {
            const float *m = r->sm[k];
            float ll = m[0] * r->out, lr = m[1] * r->out, rl = m[2] * r->out, rr = m[3] * r->out;
            pos = r->pos[k];
            pk = verb_line(r->line_r[k], &r->lp_r[k], r->fb[k], &pos, r->len[k], r->size[k], xr, yr, n);
            if (pk > peak) peak = pk;
            for (i = 0; i < n; i++) { L[i] += y[i] * ll + yr[i] * rl; R[i] += y[i] * lr + yr[i] * rr; }   /* (rare: a pad strip's stereo send) */
        }
        r->pos[k] = pos;
    }
    if (!has_in && peak < 1e-5f) r->idle = 1;   /* below -100 dB: stop until something comes in */
}

/* ---- The handheld's reverb: a feedback delay network. The input is filtered, delayed a little, then smeared by
   four allpass diffusers so it arrives as a wash rather than as repeats; eight loops of different lengths feed one
   another through a Hadamard matrix (every loop hears every other, with no loss), each with a lowpass that makes the
   top end die away first, as in a real room. Two loops' lengths drift slowly so the tail never rings on one note. The
   left and right are taken from different loops, so it is wide in headphones and still whole when summed to one
   speaker. */
static int room_init(struct MdRoom *r, int sr, float sec, int bright)
{
    static const float ap_ms[4] = { 4.77f, 3.59f, 12.73f, 9.30f };
    static const float ln_ms[8] = { 31.7f, 37.1f, 41.3f, 46.9f, 52.3f, 58.1f, 64.7f, 71.3f };
    float scale = bright ? 0.62f : 1.0f, pre_ms = bright ? 2.0f : 11.0f, fc = bright ? 7600.0f : 5600.0f;
    int k, total, off;
    memset(r, 0, sizeof *r);
    r->pre_len = (int)(pre_ms * 0.001f * sr) + 1;
    total = r->pre_len;
    for (k = 0; k < 4; k++) { r->ap_len[k] = (int)(ap_ms[k] * 0.001f * sr * (bright ? 0.7f : 1.0f)) | 1; total += r->ap_len[k]; }
    for (k = 0; k < 8; k++) {
        r->ln_len[k] = (int)(ln_ms[k] * scale * 0.001f * sr) | 1;
        r->ln_size[k] = r->ln_len[k] + 24;            /* room for the drift */
        total += r->ln_size[k];
    }
    r->mem = (float *)calloc((size_t)total, sizeof(float));
    if (!r->mem) return -1;
    r->total = total;
    r->pre = r->mem; off = r->pre_len;
    for (k = 0; k < 4; k++) { r->ap[k] = r->mem + off; off += r->ap_len[k]; }
    for (k = 0; k < 8; k++) {
        r->ln[k] = r->mem + off; off += r->ln_size[k];
        r->g[k] = powf(10.0f, -3.0f * (float)r->ln_len[k] / ((float)sr * sec));
    }
    r->in_a = 1.0f - expf(-2.0f * PI_F * (bright ? 9000.0f : 7000.0f) / (float)sr);
    r->damp = 1.0f - expf(-2.0f * PI_F * fc / (float)sr);
    r->mod_inc = 2.0f * PI_F * 0.31f / (float)sr; r->mod_depth = bright ? 0.0f : 6.0f;
    r->out = bright ? 0.80f : 1.45f;   /* about the same energy as the web app's reverb (a touch under), so the same Reverb setting */
    r->idle = 1;
    return 0;
}

/* Read n samples from a loop, d samples behind its write point (d may have a fraction: two neighbours mixed). Every
   loop is longer than a block, so a block reads only what earlier blocks wrote. */
static void room_take(const float *buf, int size, int wpos, float d, float *out, int n)
{
    int di = (int)d, i, p;
    float f = d - (float)di;
    p = wpos - di; if (p < 0) p += size;
    if (f == 0.0f) {
        for (i = 0; i < n; i++) { out[i] = buf[p]; if (++p >= size) p = 0; }
    } else {
        int q = p - 1; if (q < 0) q += size;   /* one further back */
        for (i = 0; i < n; i++) {
            out[i] = buf[p] + (buf[q] - buf[p]) * f;
            if (++p >= size) p = 0;
            if (++q >= size) q = 0;
        }
    }
}

static void room_block(struct MdRoom *r, const float *in, const float *in_r, int has_in, float *L, float *R, int n)
{
    float X[MD_BLOCK], Y[8][MD_BLOCK], peak = 0.0f, m1, m2;
    int i, k;
    if (!has_in) { if (r->idle) return; }
    else r->idle = 0;
    /* the drift moves a few thousandths of a sample a block: worked out once a block */
    r->mod_ph += r->mod_inc * (float)n; if (r->mod_ph > 2.0f * PI_F) r->mod_ph -= 2.0f * PI_F;
    m1 = r->mod_depth * (1.0f + sinf(r->mod_ph)) * 0.5f;
    m2 = r->mod_depth * (1.0f + cosf(r->mod_ph * 1.37f)) * 0.5f;

    /* the input: lowpass, pre-delay, then the four diffusers */
    for (i = 0; i < n; i++) {
        float x = has_in ? (in_r ? 0.5f * (in[i] + in_r[i]) : in[i]) : 0.0f, o;
        r->in_lp += r->in_a * (x - r->in_lp); x = r->in_lp;
        o = r->pre[r->pre_pos]; r->pre[r->pre_pos] = x; if (++r->pre_pos >= r->pre_len) r->pre_pos = 0; x = o;
        for (k = 0; k < 4; k++) {   /* allpass: w = x - g*buf; y = buf + g*w */
            float *bk = r->ap[k], b = bk[r->ap_pos[k]], w = x - 0.6f * b;
            bk[r->ap_pos[k]] = w; x = b + 0.6f * w;
            if (++r->ap_pos[k] >= r->ap_len[k]) r->ap_pos[k] = 0;
        }
        X[i] = x;
    }
    /* what comes round each loop this block */
    for (k = 0; k < 8; k++)
        room_take(r->ln[k], r->ln_size[k], r->ln_pos[k], (float)r->ln_len[k] + (k == 2 ? m1 : k == 5 ? m2 : 0.0f), Y[k], n);
    /* damping, the outputs, then the loops mixed into one another (8-point Hadamard, scaled to keep the energy),
       each at its decay, with the input added */
    {
        float lp0 = r->lp[0], lp1 = r->lp[1], lp2 = r->lp[2], lp3 = r->lp[3], lp4 = r->lp[4], lp5 = r->lp[5], lp6 = r->lp[6], lp7 = r->lp[7];
        float dm = r->damp, o = r->out, s = 0.35355339f;
        float g0 = r->g[0] * s, g1 = r->g[1] * s, g2 = r->g[2] * s, g3 = r->g[3] * s, g4 = r->g[4] * s, g5 = r->g[5] * s, g6 = r->g[6] * s, g7 = r->g[7] * s;
        for (i = 0; i < n; i++) {
            float a, b, c, d, e2, f, g, h, p0, p1, p2, p3, p4, p5, p6, p7, x = X[i] * 0.35f;
            lp0 += dm * (Y[0][i] - lp0); lp1 += dm * (Y[1][i] - lp1); lp2 += dm * (Y[2][i] - lp2); lp3 += dm * (Y[3][i] - lp3);
            lp4 += dm * (Y[4][i] - lp4); lp5 += dm * (Y[5][i] - lp5); lp6 += dm * (Y[6][i] - lp6); lp7 += dm * (Y[7][i] - lp7);
            L[i] += (lp0 - lp2 + lp4 - lp6 + 0.5f * (lp1 - lp7)) * o;
            R[i] += (lp1 - lp3 + lp5 - lp7 + 0.5f * (lp0 - lp6)) * o;
            a = lp0 + lp1; b = lp0 - lp1; c = lp2 + lp3; d = lp2 - lp3;
            e2 = lp4 + lp5; f = lp4 - lp5; g = lp6 + lp7; h = lp6 - lp7;
            p0 = a + c; p2 = a - c; p1 = b + d; p3 = b - d;
            p4 = e2 + g; p6 = e2 - g; p5 = f + h; p7 = f - h;
            Y[0][i] = (p0 + p4) * g0 + x; Y[4][i] = (p0 - p4) * g4 + x;
            Y[1][i] = (p1 + p5) * g1 - x; Y[5][i] = (p1 - p5) * g5 - x;
            Y[2][i] = (p2 + p6) * g2 + x; Y[6][i] = (p2 - p6) * g6 + x;
            Y[3][i] = (p3 + p7) * g3 - x; Y[7][i] = (p3 - p7) * g7 - x;
        }
        r->lp[0] = lp0; r->lp[1] = lp1; r->lp[2] = lp2; r->lp[3] = lp3; r->lp[4] = lp4; r->lp[5] = lp5; r->lp[6] = lp6; r->lp[7] = lp7;
        peak = fabsf(lp0) + fabsf(lp3) + fabsf(lp5);
    }
    /* back into the loops */
    for (k = 0; k < 8; k++) {
        float *bk = r->ln[k];
        int p = r->ln_pos[k], sz = r->ln_size[k];
        for (i = 0; i < n; i++) { bk[p] = Y[k][i]; if (++p >= sz) p = 0; }
        r->ln_pos[k] = p;
    }
    if (!has_in && peak < 1e-5f) {   /* below -100 dB: stop until something comes in (and start again from silence) */
        r->idle = 1;
        for (k = 0; k < 8; k++) r->lp[k] = 0.0f;
    }
}

int md_room_init(struct MdRoom *r, int sr, float sec, int bright) { return room_init(r, sr, sec, bright); }
void md_room_block(struct MdRoom *r, const float *in, const float *in_r, int has_in, float *L, float *R, int n) { room_block(r, in, in_r, has_in, L, R, n); }

/* ---- DynamicsCompressorNode: Chromium's static curve and make-up gain, simpler timing ---- */
static float lin2db(float x) { return x > 1e-9f ? 20.0f * log10f(x) : -180.0f; }
static float db2lin(float d) { return powf(10.0f, d / 20.0f); }
static float knee_curve(const struct MdComp *c, float x, float k)
{
    if (x < c->lin_thr) return x;
    return c->lin_thr + (1.0f - expf(-k * (x - c->lin_thr))) / k;
}
static float comp_sat(const struct MdComp *c, float x)
{
    if (x < c->knee_thr) return knee_curve(c, x, c->k);
    return db2lin(c->yknee_thr_db + c->slope * (lin2db(x) - c->knee_thr_db));
}
static float slope_at(const struct MdComp *c, float x, float k)
{
    float x2, xdb, x2db, ydb, y2db;
    if (x < c->lin_thr) return 1.0f;
    x2 = x * 1.001f; xdb = lin2db(x); x2db = lin2db(x2);
    ydb = lin2db(knee_curve(c, x, k)); y2db = lin2db(knee_curve(c, x2, k));
    return (y2db - ydb) / (x2db - xdb);
}
static int comp_init(struct MdComp *c, int sr, float thr, float knee, float ratio, float att, float rel)
{
    float mink = 0.1f, maxk = 10000.0f, k = 5.0f, x;
    int i;
    c->lin_thr = db2lin(thr); c->slope = 1.0f / ratio;
    x = db2lin(thr + knee);
    for (i = 0; i < 15; i++) {
        float s = slope_at(c, x, k);
        if (s < c->slope) maxk = k; else mink = k;
        k = sqrtf(mink * maxk);
    }
    c->k = k;
    c->knee_thr_db = thr + knee; c->knee_thr = db2lin(c->knee_thr_db);
    c->yknee_thr_db = lin2db(knee_curve(c, c->knee_thr, k));
    c->makeup = powf(1.0f / comp_sat(c, 1.0f), 0.6f);
    c->att = 1.0f - expf(-1.0f / (att * sr));
    c->rel = 1.0f - expf(-1.0f / (rel * sr));
    c->gain = 1.0f;
    /* The target gain for a level x is comp_sat(x) / x: 1 below the threshold, then a smooth curve. Tabulated
       from the threshold to 4 (12 dB over full scale), so the per-sample work needs no log or pow. */
    c->gx0 = c->lin_thr; c->gxmax = 4.0f;
    c->gstep_inv = 1024.0f / (c->gxmax - c->gx0);
    for (i = 0; i <= 1024; i++) {
        float xx = c->gx0 + (c->gxmax - c->gx0) * i / 1024.0f, g = xx > 1e-6f ? comp_sat(c, xx) / xx : 1.0f;
        c->gtab[i] = g > 1.0f ? 1.0f : g;
    }
    c->dlen = (int)(0.006f * sr);              /* Chromium looks 6 ms ahead */
    c->dpos = 0;
    c->dl = (float *)calloc((size_t)c->dlen, sizeof(float));
    c->dr = (float *)calloc((size_t)c->dlen, sizeof(float));
    return (c->dl && c->dr) ? 0 : -1;
}
/* One block through the compressor (or limiter), then times `post` (the master level after the compressor). */
static void comp_block(struct MdComp *c, float *L, float *R, int n, float post)
{
    float gain = c->gain, att = c->att, rel = c->rel, mk = c->makeup * post, x0 = c->gx0, xm = c->gxmax, si = c->gstep_inv;
    float *dl = c->dl, *dr = c->dr;
    int pos = c->dpos, dlen = c->dlen, i;
    for (i = 0; i < n; i++) {
        float al = fabsf(L[i]), ar = fabsf(R[i]), in = al > ar ? al : ar, tg, ol, or_;
        if (in <= x0) tg = 1.0f;
        else if (in < xm) {
            float u = (in - x0) * si; int j = (int)u;
            tg = c->gtab[j] + (c->gtab[j + 1] - c->gtab[j]) * (u - (float)j);
        } else {
            tg = comp_sat(c, in) / in;
            if (tg > 1.0f) tg = 1.0f;
        }
        gain += (tg - gain) * (tg < gain ? att : rel);
        ol = dl[pos]; or_ = dr[pos];
        dl[pos] = L[i]; dr[pos] = R[i];
        if (++pos >= dlen) pos = 0;
        L[i] = ol * gain * mk; R[i] = or_ * gain * mk;
    }
    c->gain = gain; c->dpos = pos;
}

/* ================================================================ engine */

void md_default_settings(MdSettings *s)
{
    static const float mix[MD_LAY_COUNT] = { 0.8f, 0.75f, 0.5f, 0.35f, 0.55f, 0.7f, 0.7f, 0.7f, 0.8f, 0.0f };
    memset(s, 0, sizeof *s);
    memcpy(s->mix, mix, sizeof mix);
    s->reverb = 0.35f; s->delay = 0.25f; s->feedback = 0.35f; s->drive = 0.6f;
    s->sidechain = 0.6f; s->width = 0.6f; s->warmth = 0.5f;
    s->bpm = 118; s->filter = 0.5f; s->gate = 1;
    s->pad_inst = MD_PAD_SAW; s->bass_inst = MD_BASS_PULSE; s->kit = MD_KIT_GATED;
    s->gtr_tone = -1;
}

/* applyFx and applyMix for one sound path */
static void graph_apply(MdEngine *e, MdGraph *g)
{
    const MdSettings *s = &g->st;
    int k;
    float wet = g == &e->g[MD_GRAPH_PADS] ? g->out_gain : 1.0f;   /* the Pads volume reaches their reverb too */
    for (k = 0; k < MD_LAY_COUNT; k++) g->lay_gain[k] = s->mix[k];
    g->verb_in_gain = s->reverb * 0.9f * wet;
    g->gate_in_gain = wet;
    g->dly_in_gain = s->delay * 0.7f;
    g->dly_fb = s->feedback * 0.8f;
    {
        double exact = 60.0 / (s->bpm > 20 ? s->bpm : 20) * 0.75 * e->sr;
        int len = (int)exact;
        if (len < 1) len = 1;
        if (len > e->sr * 2 - 1) len = e->sr * 2 - 1;
        g->dly_len = len;
        g->dly_frac = (float)(exact - len);
        if (g->dly_frac < 0 || len == e->sr * 2 - 1) g->dly_frac = 0;
        if (g->dly_pos >= len) g->dly_pos = 0;
    }
    make_drive(g->drive_tab, 2048, s->drive);
    make_drive(g->lead_tab, 2048, s->drive * 0.8f);
}

/* the sound path new notes go into; the instrument choices (padInst and so on) aren't part of a path */
static void use_graph(MdEngine *e, int k)
{
    MdSettings keep = e->st;
    e->cur = k;
    e->st = e->g[k].st;
    e->st.pad_inst = keep.pad_inst; e->st.bass_inst = keep.bass_inst; e->st.kit = keep.kit; e->st.filter = keep.filter;
}

void md_set_settings(MdEngine *e, const MdSettings *s)
{
    static const float pad_mix[MD_LAY_COUNT] = { 0.8f, 0.75f, 0.5f, 0.35f, 0.55f, 0.7f, 0.7f, 0.7f, 0.8f, 0.7f };   /* MIX_DEFAULT */
    MdGraph *b = &e->g[MD_GRAPH_BAND], *p = &e->g[MD_GRAPH_PADS];
    b->st = *s;
    /* the pads' path: the factory settings (PAD_FX_DEFAULT, MIX_DEFAULT, gated snare on); the tempo, the
       filter and the sounds are shared */
    md_default_settings(&p->st);
    memcpy(p->st.mix, pad_mix, sizeof pad_mix);
    p->st.bpm = s->bpm; p->st.filter = s->filter;
    p->st.pad_inst = s->pad_inst; p->st.bass_inst = s->bass_inst; p->st.kit = s->kit;
    graph_apply(e, b);
    graph_apply(e, p);
    e->warmL.gain_db = e->warmR.gain_db = (0.5f - s->warmth) * 14.0f;
    md_filter_coefs(&e->warmL, 6000, e->sr);
    md_filter_coefs(&e->warmR, 6000, e->sr);
    e->st = e->g[e->cur].st;
    e->st.pad_inst = s->pad_inst; e->st.bass_inst = s->bass_inst; e->st.kit = s->kit; e->st.filter = s->filter;
}

const MdSettings *md_settings(const MdEngine *e) { return &e->g[MD_GRAPH_BAND].st; }
double md_time(const MdEngine *e) { return (double)e->now / e->sr; }
int md_sample_rate(const MdEngine *e) { return e->sr; }

void md_route_band(MdEngine *e)
{
    e->ctx_chain_on = 0; e->ctx_tune = 1.0f;
    e->ctx_strip_owner = -1;
    e->ctx_meter = -1;
    if (e->cur != MD_GRAPH_BAND) use_graph(e, MD_GRAPH_BAND);
}

void md_route_pads(MdEngine *e, int owner, const MdPadFx *fx)
{
    e->ctx_strip_owner = fx && owner >= 0 ? owner : -1;
    e->ctx_meter = owner >= 0 && owner < 16 ? owner : -1;
    if (fx) e->ctx_fx = *fx;
    if (e->cur != MD_GRAPH_PADS) use_graph(e, MD_GRAPH_PADS);
}

void md_lay_loudness(MdEngine *e, float *out)
{
    int k;
    for (k = 0; k < 8; k++) {
        out[k] = e->lay_n[k] ? (float)(e->lay_pow[k] / e->lay_n[k]) : 0.0f;
        e->lay_pow[k] = 0; e->lay_n[k] = 0;
    }
}

void md_set_lay_trim(MdEngine *e, const float *trim)
{
    MdGraph *b = &e->g[MD_GRAPH_BAND];
    int k;
    for (k = 0; k < 8; k++) {
        e->lay_trim[k] = trim ? (trim[k] < 0 ? 0 : trim[k]) : 1.0f;
    }
    (void)b;
}

void md_meters(MdEngine *e, float *out)
{
    int k;
    for (k = 0; k < MD_METERS; k++) {
        out[k] = e->meter[k];
        if (k >= MD_METER_LAY) out[k] *= e->g[MD_GRAPH_BAND].lay_gain[k - MD_METER_LAY] * (k - MD_METER_LAY < 8 ? e->lay_trim[k - MD_METER_LAY] : 1.0f);
        e->meter[k] = 0.0f;
    }
}

void md_set_pad_volume(MdEngine *e, float v)
{
    MdGraph *p = &e->g[MD_GRAPH_PADS];
    p->out_gain = v < 0 ? 0 : v;
    graph_apply(e, p);
}

void md_note_dry(MdEngine *e, float gain, float lowpass_hz) { e->ctx_dry = gain; e->ctx_dry_lp = lowpass_hz; }
void md_note_pan(MdEngine *e, int on, float pan) { e->ctx_pan_on = on; e->ctx_pan = pan; }
void md_note_sends(MdEngine *e, float gain) { e->ctx_send = gain; }

/* A note let go of (the handheld's Chords screen, Build 5.9): its notes carry a tag while they play, and letting go
   fades them from the next sample on, from wherever their level is (an attack still rising stops rising), with time
   constant tc. Notes of that tag that haven't started yet (a strum's later strings) never start. */
void md_note_tag(MdEngine *e, int tag) { e->ctx_tag = tag; }
void md_release_tag(MdEngine *e, int tag, float tc)
{
    double t = (double)e->now / e->sr;
    int64_t stop = (int64_t)ceil((t + 7.0 * tc + 0.01) * e->sr);
    int i;
    if (!tag) return;
    if (tc < 0.002f) tc = 0.002f;
    for (i = 0; i < e->nvoices; i++) {
        MdVoice *v = &e->voices[i];
        float now_v;
        if (!v->active || v->tag != tag) continue;
        v->tag = 0;
        if (v->start > e->now) { v->active = 0; continue; }
        now_v = md_param_get(&v->env, t);
        md_param_cancel(&v->env, t);
        md_param_set(&v->env, t, now_v);
        md_param_target(&v->env, t, 0.0f, tc);
        if (v->stop > stop) v->stop = stop;
        if (v->rel_t > t || v->rel_t == 0.0) v->rel_t = t;
    }
}

/* st.layFx: a band layer's channel strip (applyLayFx). Its volume stays on the mixer. */
void md_set_layer_fx(MdEngine *e, MdLayer lay, const MdPadFx *fx)
{
    MdStrip *s;
    MdPadFx d;
    int c;
    if ((int)lay < 0 || (int)lay >= 8) return;
    s = &e->lay_strip[lay];
    md_pad_fx_default(&d);
    if (fx) { d = *fx; d.vol = 1; }
    if (!s->used) {
        s->used = 1; s->drv_on = 0; s->drv_amt = -1.0f;
        for (c = 0; c < 2; c++) {
            md_filter_init(&s->low[c], FT_LOWSHELF, 220, 1.0f);
            md_filter_init(&s->mid[c], FT_PEAKING, 1000, 0.9f);
            md_filter_init(&s->high[c], FT_HIGHSHELF, 3500, 1.0f);
            md_filter_init(&s->tone[c], FT_LOWPASS, 20000, 0.7f);
        }
    }
    strip_apply(e, s, &d);
    e->lay_fx_on[lay] = md_pad_fx_on(&d);
}

void md_pad_fx_default(MdPadFx *f)
{
    memset(f, 0, sizeof *f);
    f->vol = 1; f->tone = 1;
}

int md_pad_fx_on(const MdPadFx *f)
{
    MdPadFx d;
    const float *a = (const float *)f, *b = (const float *)&d;
    size_t i;
    md_pad_fx_default(&d);
    for (i = 0; i < sizeof d / sizeof(float); i++) if (fabsf(a[i] - b[i]) > 0.001f) return 1;
    return 0;
}

static int graph_init(MdGraph *g, int sr)
{
    md_param_init(&g->duck, 1.0f);
    md_param_init(&g->duck_pad, 1.0f);
    g->drive_curve.c = g->drive_tab; g->drive_curve.n = 2048;
    g->lead_curve.c = g->lead_tab; g->lead_curve.n = 2048;
    /* guitar: drive -> cabinet low-pass -> presence peak */
    md_filter_init(&g->cab, FT_LOWPASS, 3800, 0.9f); md_filter_coefs(&g->cab, 3800, sr);
    md_filter_init(&g->cab2, FT_PEAKING, 1500, 1.0f); g->cab2.gain_db = 4; md_filter_coefs(&g->cab2, 1500, sr);
    md_filter_init(&g->dly_lp, FT_LOWPASS, 3200, 1.0f); md_filter_coefs(&g->dly_lp, 3200, sr);
    {   /* mixAttach: each band layer's auto mix stage starts with a high-pass, at 10 Hz while auto mix is off */
        int k, c;
        for (k = 0; k < 8; k++) for (c = 0; c < 2; c++) { md_filter_init(&g->lay_hp[k][c], FT_HIGHPASS, 10, 0.6f); md_filter_coefs(&g->lay_hp[k][c], 10, sr); }
    }
    g->dly_line = (float *)calloc((size_t)sr * 2 + 1, sizeof(float));
    g->out_gain = 1.0f;
    g->dly_quiet = 1 << 30; g->quiet = 1 << 30;
    return g->dly_line ? 0 : -1;
}

/* Memory from calloc isn't really there until first written: the first write to each 4 KB page stops the program
   while the system finds one. Mid-song, when a part first uses more voices, that is a burst of stops in one buffer.
   So write to every page now, putting back the byte that is there (some already hold settings). */
static void prefault(void *mem, size_t bytes)
{
    volatile char *c = (volatile char *)mem;
    size_t i;
    if (!mem || !bytes) return;
    for (i = 0; i < bytes; i += 4096) c[i] = c[i];
    c[bytes - 1] = c[bytes - 1];
}

static void prefault_all(MdEngine *e)
{
    int k, i;
    prefault(e, sizeof *e);
    prefault(e->voices, sizeof(MdVoice) * (size_t)e->nvoices);
    prefault(e->ks_pool, sizeof(float) * (size_t)e->nvoices * MD_KS_MAX);
    for (i = 0; i < MD_NGRAPH; i++) prefault(e->g[i].dly_line, sizeof(float) * ((size_t)e->sr * 2 + 1));
    for (k = 0; k < 4; k++) {
        prefault(e->verb.line[k], sizeof(float) * (size_t)e->verb.size[k]);
        prefault(e->verb.line_r[k], sizeof(float) * (size_t)e->verb.size[k]);
        prefault(e->gate_verb.line[k], sizeof(float) * (size_t)e->gate_verb.size[k]);
        prefault(e->gate_verb.line_r[k], sizeof(float) * (size_t)e->gate_verb.size[k]);
    }
    prefault(e->comp.dl, sizeof(float) * (size_t)e->comp.dlen); prefault(e->comp.dr, sizeof(float) * (size_t)e->comp.dlen);
    prefault(e->lim.dl, sizeof(float) * (size_t)e->lim.dlen); prefault(e->lim.dr, sizeof(float) * (size_t)e->lim.dlen);
    prefault(e->room.mem, sizeof(float) * (size_t)e->room.total); prefault(e->gate_room.mem, sizeof(float) * (size_t)e->gate_room.total);
    prefault(e->outst.comp.dl, sizeof(float) * (size_t)e->outst.comp.dlen); prefault(e->outst.comp.dr, sizeof(float) * (size_t)e->outst.comp.dlen);
}

MdEngine *md_create(int sample_rate, int max_voices, uint32_t seed)
{
    MdEngine *e = (MdEngine *)calloc(1, sizeof(MdEngine));
    MdSettings s;
    int i;
    if (!e) return NULL;
    for (i = 0; i <= SIN_N; i++) g_sin[i] = (float)sin(2 * M_PI * i / SIN_N);
    e->sr = sample_rate;
    e->rng = seed ? seed : 1;
    e->seed0 = seed;
    for (i = 0; i < 8; i++) xs32(&e->rng);   /* small seeds give small first numbers: stir them */
    e->nvoices = max_voices > 0 ? max_voices : 1;
    e->voices = (MdVoice *)calloc((size_t)e->nvoices, sizeof(MdVoice));
    e->ks_pool = (float *)calloc((size_t)e->nvoices * MD_KS_MAX, sizeof(float));
    if (!e->voices || !e->ks_pool) { md_destroy(e); return NULL; }
    for (i = 0; i < e->nvoices; i++) e->voices[i].ks_ring = e->ks_pool + (size_t)i * MD_KS_MAX;
    for (i = 0; i < MD_NGRAPH; i++) if (graph_init(&e->g[i], sample_rate)) { md_destroy(e); return NULL; }
    for (i = 0; i < 8; i++) e->lay_trim[i] = 1.0f;
    e->lay_wc = (float)(1 - exp(-2 * M_PI * 1500.0 / sample_rate));
    e->g[MD_GRAPH_BAND].lay_strips = 1;   /* the pads' path has no layer strips (29-padbus.js) */
    e->cur = MD_GRAPH_BAND;
    e->ctx_strip_owner = -1; e->ctx_meter = -1; e->ctx_dry = 1.0f; e->ctx_dry_lp = 0.0f; e->ctx_pan_on = 0; e->ctx_pan = 0; e->ctx_send = 1.0f;
    md_pad_fx_default(&e->ctx_fx);
    e->ctx_tune = 1.0f;
    md_fx_chain_init(&e->ctx_chain);

    make_drive(e->grit_tab, 2048, 0.85f); e->grit_curve.c = e->grit_tab; e->grit_curve.n = 2048;
    make_drive(e->ind_tab, 2048, 0.9f); e->ind_curve.c = e->ind_tab; e->ind_curve.n = 2048;
    for (i = 0; i < 1024; i++) { float x = (float)i / 1023 * 2 - 1; e->crush_tab[i] = roundf(x * 6) / 6; }
    e->crush_curve.c = e->crush_tab; e->crush_curve.n = 1024;
    md_filter_init(&e->warmL, FT_HIGHSHELF, 6000, 1.0f);
    md_filter_init(&e->warmR, FT_HIGHSHELF, 6000, 1.0f);

    if (verb_init(&e->verb, sample_rate, 2.2f, 0) || verb_init(&e->gate_verb, sample_rate, 0.4f, 1) ||
        comp_init(&e->comp, sample_rate, -16, 30, 4, 0.004f, 0.2f) ||
        comp_init(&e->lim, sample_rate, -4, 0, 20, 0.001f, 0.08f) ||
        room_init(&e->room, sample_rate, 1.9f, 0) || room_init(&e->gate_room, sample_rate, 0.38f, 1) ||
        comp_init(&e->outst.comp, sample_rate, -22, 10, 3, 0.003f, 0.22f)) { md_destroy(e); return NULL; }
    /* the speaker's low cut: 4th-order Butterworth at 170 Hz (Q 0.54 and 1.31, in dB as the filters take it) */
    md_filter_init(&e->outst.hp1, FT_HIGHPASS, 170.0f, -5.33f); md_filter_coefs(&e->outst.hp1, 170.0f, sample_rate);
    md_filter_init(&e->outst.hp2, FT_HIGHPASS, 170.0f, 2.32f); md_filter_coefs(&e->outst.hp2, 170.0f, sample_rate);
    e->outst.rng = 0x2545F491u;
    e->master = 0.6f;
    e->verb.upmix = 1;   /* the band's layer strips make its input stereo (the gated reverb's stays mono) */

    md_default_settings(&s);
    md_set_settings(e, &s);
    prefault_all(e);
    return e;
}

void md_destroy(MdEngine *e)
{
    int k;
    if (!e) return;
    for (k = 0; k < 4; k++) { free(e->verb.line[k]); free(e->gate_verb.line[k]); free(e->verb.line_r[k]); free(e->gate_verb.line_r[k]); }
    free(e->comp.dl); free(e->comp.dr); free(e->lim.dl); free(e->lim.dr); free(e->glue.dl); free(e->glue.dr);
    free(e->room.mem); free(e->gate_room.mem); free(e->outst.comp.dl); free(e->outst.comp.dr);
    for (k = 0; k < MD_NGRAPH; k++) free(e->g[k].dly_line);
    if (e->fx) { for (k = 0; k < 3; k++) free(e->fx->rv[k].mem); free(e->fx->mem); free(e->fx); }
    free(e->ks_pool); free(e->voices);
    free(e);
}

/* A pad's channel strip: EQ -> drive -> tone -> volume -> pan, into its destination, plus its own reverb and
   echo sends. Chromium's panner works one way for a mono input and another for stereo (StereoPannerNode). */
static void strip_block(MdEngine *e, MdStrip *s, int n)
{
    MdGraph *g = &e->g[s->graph];
    float *ol = g->bufL[s->dest], *or_ = g->bufR[s->dest];
    float pan = s->fx.pan < -1 ? -1 : (s->fx.pan > 1 ? 1 : s->fx.pan), vol = s->fx.vol;
    float rev = s->fx.reverb * 0.9f, del = s->fx.delay * 0.8f;
    int c, i, nc;
    if (s->touched) s->hold = e->fx && s->fxc_on && md_fx_tail(&s->fxc) ? e->sr * 4 : e->sr / 2;   /* an echo rings on */
    else if ((s->hold -= n) <= 0) { s->used = 0; return; }
    if (e->fx && s->fxc_on) {   /* the effect slots, in stereo (a mono input at the centre, as the panner below would) */
        if (!s->stereo) {   /* (a strip made only for the effects passes a mono sound at its level, as the pads' path would) */
            float k = md_pad_fx_on(&s->fx) ? 0.70710678f : 1.0f;
            for (i = 0; i < n; i++) s->R[i] = s->L[i] *= k;
            s->stereo = 1;
        }
        md_fx_strip(e, (int)(s - e->strips), s, n);
        vol *= s->fxc.level;
    }
    nc = s->stereo ? 2 : 1;
    for (c = 0; c < nc; c++) {
        float *x = c ? s->R : s->L;
        MdFilter *fl[4];
        int nf = 0;
        if (s->fx.low != 0.0f) fl[nf++] = &s->low[c];
        if (s->fx.mid != 0.0f) fl[nf++] = &s->mid[c];
        if (s->fx.high != 0.0f) fl[nf++] = &s->high[c];
        if (s->drv_on) {
            MdCurve cv; cv.c = s->drv_tab; cv.n = 2048;
            filters_series(fl, nf, x, n);
            shape_block(cv, x, n, 1.0f);
            nf = 0;
        }
        fl[nf++] = &s->tone[c];
        filters_series(fl, nf, x, n);
    }
    if (!s->stereo) {   /* keep the right channel's filters in step for when it turns stereo */
        s->low[1] = s->low[0]; s->mid[1] = s->mid[0]; s->high[1] = s->high[0]; s->tone[1] = s->tone[0];
        {
            float xx = (pan + 1.0f) * 0.5f, gl = cosf(xx * PI_F * 0.5f) * vol, gr = sinf(xx * PI_F * 0.5f) * vol;
            for (i = 0; i < n; i++) { float x = s->L[i]; s->L[i] = x * gl; s->R[i] = x * gr; }
        }
    } else if (pan <= 0.0f) {
        float xx = pan + 1.0f, gl = cosf(xx * PI_F * 0.5f), gr = sinf(xx * PI_F * 0.5f);
        for (i = 0; i < n; i++) { float l = s->L[i] * vol, r = s->R[i] * vol; s->L[i] = l + r * gl; s->R[i] = r * gr; }
    } else {
        float gl = cosf(pan * PI_F * 0.5f), gr = sinf(pan * PI_F * 0.5f);
        for (i = 0; i < n; i++) { float l = s->L[i] * vol, r = s->R[i] * vol; s->L[i] = l * gl; s->R[i] = r + l * gr; }
    }
    add_in(ol, s->L, n); add_in(or_, s->R, n);
    g->touched[s->dest] = 1;
    /* the echo takes a mono input here (the web app's runs in stereo: the same level, a little less width) */
    /* its reverb send is stereo, so the reverb runs in stereo while the strip is in use (even at 0) */
    if (!g->verb_stereo) {
        if (g->verb_touched) memcpy(g->verb_in_r, g->verb_in, sizeof(float) * n);
        else { memset(g->verb_in, 0, sizeof(float) * n); memset(g->verb_in_r, 0, sizeof(float) * n); }
        g->verb_stereo = 1;
    }
    if (rev != 0.0f) mix_in_st(g->verb_in, g->verb_in_r, s->L, s->R, rev, n);
    g->verb_touched = 1;
    if (del != 0.0f) { for (i = 0; i < n; i++) g->dly_in[i] += (s->L[i] + s->R[i]) * 0.5f * del; g->dly_touched = 1; }
    memset(s->L, 0, sizeof(float) * n); memset(s->R, 0, sizeof(float) * n);
    s->touched = 0; s->stereo = 0;
}

/* A band layer through its channel strip (buildLayerStrips: the layer's fader, then EQ -> drive -> tone -> pan into the
   bus, and the reverb and echo sends after the panner). first: L/R are set rather than added to. */
/* Auto mix's ears on a band layer (every fourth block): its loudness after its level and its strip, before Auto mix's own
   ride, weighted as the phone's K-weighting (a low cut near 75 Hz, +4 dB above about 1.5 kHz) */
static void lay_listen(MdEngine *e, int l, const float *sl, const float *sr, float scale, int n)
{
    float x0 = e->lay_wx[l], y = e->lay_wy[l], lp = e->lay_wl[l], c = e->lay_wc;
    double p = 0;
    int i;
    for (i = 0; i < n; i++) {
        float x = (sl[i] + sr[i]) * 0.5f * scale, w;
        y = 0.985f * (y + x - x0); x0 = x;
        lp += c * (y - lp); w = lp + 1.585f * (y - lp);
        p += (double)w * w;
    }
    e->lay_wx[l] = x0; e->lay_wy[l] = y; e->lay_wl[l] = lp;
    e->lay_pow[l] += p / n; e->lay_n[l]++;
}

static void lay_strip_block(MdEngine *e, MdGraph *g, MdStrip *s, const float *sl, const float *sr, int stereo, float gain,
                            MdFilter *hp, float *L, float *R, int first, int n, int listen, float trim)
{
    float pan = s->fx.pan < -1 ? -1 : (s->fx.pan > 1 ? 1 : s->fx.pan), rev = s->fx.reverb * 0.9f, del = s->fx.delay * 0.8f;
    int c, i, nc = stereo ? 2 : 1;
    (void)e;
    for (i = 0; i < n; i++) { s->L[i] = sl[i] * gain; s->R[i] = sr[i] * gain; }
    for (c = 0; c < nc; c++) {
        float *x = c ? s->R : s->L;
        MdFilter *fl[4];
        int nf = 0;
        if (s->fx.low != 0.0f) fl[nf++] = &s->low[c];
        if (s->fx.mid != 0.0f) fl[nf++] = &s->mid[c];
        if (s->fx.high != 0.0f) fl[nf++] = &s->high[c];
        if (s->drv_on) {
            MdCurve cv; cv.c = s->drv_tab; cv.n = 2048;
            filters_series(fl, nf, x, n);
            shape_block(cv, x, n, 1.0f);
            nf = 0;
        }
        fl[nf++] = &s->tone[c];
        filters_series(fl, nf, x, n);
    }
    if (!stereo) {   /* a mono input: equal-power panning; the right channel's filters kept in step */
        float xx = (pan + 1.0f) * 0.5f, gl = cosf(xx * PI_F * 0.5f), gr = sinf(xx * PI_F * 0.5f);
        s->low[1] = s->low[0]; s->mid[1] = s->mid[0]; s->high[1] = s->high[0]; s->tone[1] = s->tone[0];
        for (i = 0; i < n; i++) { float x = s->L[i]; s->L[i] = x * gl; s->R[i] = x * gr; }
    } else if (pan <= 0.0f) {
        float xx = pan + 1.0f, gl = cosf(xx * PI_F * 0.5f), gr = sinf(xx * PI_F * 0.5f);
        for (i = 0; i < n; i++) { float l = s->L[i], r = s->R[i]; s->L[i] = l + r * gl; s->R[i] = r * gr; }
    } else {
        float gl = cosf(pan * PI_F * 0.5f), gr = sinf(pan * PI_F * 0.5f);
        for (i = 0; i < n; i++) { float l = s->L[i], r = s->R[i]; s->L[i] = l * gl; s->R[i] = r + l * gr; }
    }
    filter_float(&hp[0], s->L, s->L, n); filter_float(&hp[1], s->R, s->R, n);   /* the mixer's low cut, before the sends too */
    if (listen >= 0) lay_listen(e, listen, s->L, s->R, 1.0f, n);
    if (trim != 1.0f) for (i = 0; i < n; i++) { s->L[i] *= trim; s->R[i] *= trim; }   /* Auto mix's ride, before the sends too */
    if (first) { memcpy(L, s->L, sizeof(float) * n); memcpy(R, s->R, sizeof(float) * n); }
    else { add_in(L, s->L, n); add_in(R, s->R, n); }
    if (rev != 0.0f) {   /* the reverb's input is stereo already (the layer strips) */
        if (!g->verb_stereo) {
            if (g->verb_touched) memcpy(g->verb_in_r, g->verb_in, sizeof(float) * n);
            else { memset(g->verb_in, 0, sizeof(float) * n); memset(g->verb_in_r, 0, sizeof(float) * n); }
            g->verb_stereo = 1;
        }
        mix_in_st(g->verb_in, g->verb_in_r, s->L, s->R, rev, n);
        g->verb_touched = 1;
    }
    if (del != 0.0f) { for (i = 0; i < n; i++) g->dly_in[i] += (s->L[i] + s->R[i]) * 0.5f * del; g->dly_touched = 1; }
}

/* One sound path's layers, ducks, guitar and echo, mixed into L/R. Returns 1 if anything reached it. */
static int graph_block(MdEngine *e, MdGraph *g, float *L, float *R, int n)
{
    int i, k, d, nl = 0, lays[MD_LAY_COUNT];
    double t0 = (double)e->now / e->sr, t1 = (double)(e->now + n) / e->sr;

    /* sidechain ducks into the bass and pad layers */
    for (d = 0; d < 2; d++) {
        int src = d ? DEST_DUCKPAD : DEST_DUCK, dst = d ? MD_LAY_PAD : MD_LAY_BASS;
        MdParam *p = d ? &g->duck_pad : &g->duck;
        float g0 = md_param_get(p, t0), g1 = md_param_get(p, t1), dg = (g1 - g0) / n, gg = g0;
        const float *sl = g->bufL[src], *sr = g->bufR[src];
        float *ol = g->bufL[dst], *or_ = g->bufR[dst];
        if (!g->touched[src]) continue;
        ramp_mix_st(ol, or_, sl, sr, gg, dg, n);
        g->touched[dst] = 1;
    }
    /* guitar: drive, cabinet, presence (mono); keeps running a little after the last note for the tail */
    if (g->touched[DEST_GUITARIN]) g->guitar_hold = 4096;
    if (g->guitar_hold > 0) {
        float x[MD_BLOCK];
        const float *sl = g->bufL[DEST_GUITARIN], *sr = g->bufR[DEST_GUITARIN];
        float *ol = g->bufL[MD_LAY_GUITAR], *or_ = g->bufR[MD_LAY_GUITAR];
        for (i = 0; i < n; i++) x[i] = md_shape(g->drive_curve, (sl[i] + sr[i]) * 0.5f);
        {
            MdFilter *fl[2];
            fl[0] = &g->cab; fl[1] = &g->cab2;
            filters_series(fl, 2, x, n);
        }
        add_in(ol, x, n); add_in(or_, x, n);
        g->touched[MD_LAY_GUITAR] = 1;
        g->guitar_hold -= n;
    }

    /* the layers, at their levels, into the bus */
    for (k = 0; k < MD_LAY_COUNT; k++) if (g->touched[k] && g->lay_gain[k] != 0.0f) lays[nl++] = k;
    for (k = 0; k < 8; k++) if (!(g->touched[k] && g->lay_gain[k] != 0.0f)) {   /* a silent layer's low cut starts afresh */
        g->lay_hp[k][0].z1 = g->lay_hp[k][0].z2 = g->lay_hp[k][1].z1 = g->lay_hp[k][1].z2 = 0.0f;
    }
    if (nl == 0) for (i = 0; i < n; i++) L[i] = R[i] = 0.0f;
    for (k = 0; k < nl; k++) {
        const float *sl = g->bufL[lays[k]], *sr = g->bufR[lays[k]];
        float gg = g->lay_gain[lays[k]];
        int band = g == &e->g[MD_GRAPH_BAND] && lays[k] < 8, listen = band && !(e->meter_blk & 3) ? lays[k] : -1;
        float trim = band ? e->lay_trim[lays[k]] : 1.0f;
        /* the layer strip's StereoPanner, centred: a stereo input passes through; a mono one (no panned note in
           the layer just now) comes out at cos(pi/4) on each side, 3 dB down */
        if (g->lay_strips && lays[k] < 8 && e->lay_fx_on[lays[k]]) {   /* st.layFx: the strip shapes it */
            lay_strip_block(e, g, &e->lay_strip[lays[k]], sl, sr, g->lay_stereo[lays[k]], g->lay_gain[lays[k]], g->lay_hp[lays[k]], L, R, k == 0, n, listen, trim);
            continue;
        }
        if (g->lay_strips && lays[k] < 8) {   /* the mixer's low cut (it takes out any offset); linear, so before the level */
            filter_float(&g->lay_hp[lays[k]][0], g->bufL[lays[k]], g->bufL[lays[k]], n);
            filter_float(&g->lay_hp[lays[k]][1], g->bufR[lays[k]], g->bufR[lays[k]], n);
        }
        if (g->lay_strips && !g->lay_stereo[lays[k]]) gg *= 0.70710678f;
        if (listen >= 0) lay_listen(e, listen, sl, sr, gg, n);
        gg *= trim;
        if (k == 0) { scale_into(L, sl, gg, n); scale_into(R, sr, gg, n); }
        else mix_in_st(L, R, sl, sr, gg, n);
    }

    /* the echo returns to the same bus */
    if (g->dly_touched || g->dly_quiet < g->dly_len + 256) {
        float *line = g->dly_line, gin = g->dly_touched ? g->dly_in_gain : 0.0f, fr = g->dly_frac, fbk = g->dly_fb;
        int size = e->sr * 2 + 1, pos = g->dly_pos, len = g->dly_len, q = g->dly_q, quiet = g->dly_quiet;
        MdFilter *f = &g->dly_lp;
        float b0 = f->b0, b1 = f->b1, b2 = f->b2, a1 = f->a1, a2 = f->a2, z1 = f->z1, z2 = f->z2;
        for (i = 0; i < n; i++) {
            int rp = pos - len, rp2;
            float din = g->dly_in[i] * gin, dout, y;
            if (rp < 0) rp += size;
            rp2 = rp - 1; if (rp2 < 0) rp2 += size;   /* the fraction of a sample, like the web's DelayNode */
            dout = line[rp] + (line[rp2] - line[rp]) * fr;
            y = b0 * dout + z1;
            z1 = b1 * dout - a1 * y + z2;
            z2 = b2 * dout - a2 * y;
            /* the feedback arrives one 128-sample block late, as in Chromium's loop */
            line[pos] = din + g->dly_fbq[q];
            g->dly_fbq[q] = y * fbk;
            if (++q >= 128) q = 0;
            if (++pos >= size) pos = 0;
            L[i] += y; R[i] += y;
            if (din != 0.0f || fabsf(y) > 1e-5f) quiet = 0; else quiet++;
        }
        f->z1 = z1; f->z2 = z2;
        g->dly_pos = pos; g->dly_q = q; g->dly_quiet = quiet;
        nl++;
    }
    return nl > 0;
}

/* The reverb sends of both paths, at their levels, into the shared reverbs' input. Returns 1 if there is any,
   2 if it is stereo (xr then holds the right; a mono send goes to both sides, as Chromium mixes it up). */
static int verb_input(MdEngine *e, int gate, float *x, float *xr, int n)
{
    int k, i, any = 0, st = 0;
    if (!gate) for (k = 0; k < MD_NGRAPH; k++) {
        MdGraph *g = &e->g[k];
        if (g->verb_touched && g->verb_stereo && g->verb_in_gain != 0.0f) st = 1;
    }
    for (k = 0; k < MD_NGRAPH; k++) {
        MdGraph *g = &e->g[k];
        const float *in = gate ? g->gate_in : g->verb_in;
        const float *in_r = !gate && g->verb_stereo ? g->verb_in_r : in;
        float gain = gate ? g->gate_in_gain : g->verb_in_gain;
        if (!(gate ? g->gate_touched : g->verb_touched) || gain == 0.0f) continue;
        if (!any) { for (i = 0; i < n; i++) x[i] = in[i] * gain; if (st) for (i = 0; i < n; i++) xr[i] = in_r[i] * gain; }
        else { for (i = 0; i < n; i++) x[i] += in[i] * gain; if (st) for (i = 0; i < n; i++) xr[i] += in_r[i] * gain; }
        any = 1;
    }
    return any ? 1 + st : 0;
}

static void graph_clear(MdGraph *g, int n)
{
    int d;
    for (d = 0; d < MD_NBUF; d++) if (g->touched[d]) {
        memset(g->bufL[d], 0, sizeof(float) * n); memset(g->bufR[d], 0, sizeof(float) * n); g->touched[d] = 0;
    }
    if (g->verb_touched) {
        memset(g->verb_in, 0, sizeof(float) * n); g->verb_touched = 0;
        if (g->verb_stereo) memset(g->verb_in_r, 0, sizeof(float) * n);
    }
    g->verb_stereo = 0;
    if (g->gate_touched) { memset(g->gate_in, 0, sizeof(float) * n); g->gate_touched = 0; }
    if (g->dly_touched) { memset(g->dly_in, 0, sizeof(float) * n); g->dly_touched = 0; }
}

/* Run a path's compressor, or skip it once nothing has reached it for a second (its gain is back at rest and
   its look-ahead empty by then). */
static int comp_path(MdEngine *e, struct MdComp *c, int *quiet, int any, float *L, float *R, int n)
{
    if (any) *quiet = 0;
    else if (*quiet > e->sr) return 0;
    else *quiet += n;
    if (!any) { int i; for (i = 0; i < n; i++) L[i] = R[i] = 0.0f; }
    comp_block(c, L, R, n, e->master);
    if (*quiet > e->sr) { c->gain = 1.0f; memset(c->dl, 0, sizeof(float) * c->dlen); memset(c->dr, 0, sizeof(float) * c->dlen); }
    return 1;
}

/* the layer a destination ends up in (the ducks and the guitar's amp feed one) */
static int dest_layer(int d)
{
    return d == DEST_DUCK ? MD_LAY_BASS : d == DEST_DUCKPAD ? MD_LAY_PAD : d == DEST_GUITARIN ? MD_LAY_GUITAR : d;
}

void md_master_default(MdMaster *m) { memset(m, 0, sizeof *m); m->width = 1; }
void md_set_master(MdEngine *e, const MdMaster *m)
{
    MdMaster x = *m;
    int c;
    x.low = x.low < -12 ? -12 : x.low > 12 ? 12 : x.low; x.mid = x.mid < -12 ? -12 : x.mid > 12 ? 12 : x.mid;
    x.high = x.high < -12 ? -12 : x.high > 12 ? 12 : x.high;
    x.glue = x.glue < 0 ? 0 : x.glue > 1 ? 1 : x.glue; x.loud = x.loud < 0 ? 0 : x.loud > 1 ? 1 : x.loud;
    x.width = x.width < 0 ? 0 : x.width > 2 ? 2 : x.width;
    for (c = 0; c < 2; c++) {
        if (x.low != e->mst.low || !e->mst_inited) { md_filter_init(&e->mlo[c], FT_LOWSHELF, 120, 1.0f); e->mlo[c].gain_db = x.low; md_filter_coefs(&e->mlo[c], 120, e->sr); }
        if (x.mid != e->mst.mid || !e->mst_inited) { md_filter_init(&e->mmid[c], FT_PEAKING, 1000, 0.8f); e->mmid[c].gain_db = x.mid; md_filter_coefs(&e->mmid[c], 1000, e->sr); }
        if (x.high != e->mst.high || !e->mst_inited) { md_filter_init(&e->mhi[c], FT_HIGHSHELF, 6000, 1.0f); e->mhi[c].gain_db = x.high; md_filter_coefs(&e->mhi[c], 6000, e->sr); }
    }
    if (x.glue > 0 && (x.glue != e->mst.glue || !e->glue.dl)) {   /* threshold -6 to -24 dB, ratio 1.5 to 4: from a touch to firm */
        struct MdComp g;
        memset(&g, 0, sizeof g);
        if (!comp_init(&g, e->sr, -6 - 18 * x.glue, 8, 1.5f + 2.5f * x.glue, 0.02f, 0.3f)) {
            if (e->glue.dl) { g.gain = e->glue.gain; }
            free(e->glue.dl); free(e->glue.dr);
            e->glue = g;
        } else { free(g.dl); free(g.dr); x.glue = e->mst.glue; }
    }
    e->mst = x; e->mst_inited = 1;
    e->mst_gain = powf(10.0f, x.loud * 9.0f / 20.0f);
    e->mst_on = x.low != 0 || x.mid != 0 || x.high != 0 || x.glue > 0 || x.loud > 0 || x.width != 1;
}
static void master_block(MdEngine *e, float *L, float *R, int n)
{
    const MdMaster *m = &e->mst;
    int i;
    if (m->low != 0) { filter_block(&e->mlo[0], L, L, n); filter_block(&e->mlo[1], R, R, n); }
    if (m->mid != 0) { filter_block(&e->mmid[0], L, L, n); filter_block(&e->mmid[1], R, R, n); }
    if (m->high != 0) { filter_block(&e->mhi[0], L, L, n); filter_block(&e->mhi[1], R, R, n); }
    if (m->glue > 0 && e->glue.dl) comp_block(&e->glue, L, R, n, 1.0f);
    if (m->width != 1 || e->mst_gain != 1) {
        float w = m->width, g = e->mst_gain;
        for (i = 0; i < n; i++) { float mm = (L[i] + R[i]) * 0.5f, ss = (L[i] - R[i]) * 0.5f * w; L[i] = (mm + ss) * g; R[i] = (mm - ss) * g; }
    }
}

static void render_block(MdEngine *e, float *out, int n)
{
    int i, k, band_any, pad_any, verb_on, gate_on;
    float L[MD_BLOCK], R[MD_BLOCK], PL[MD_BLOCK], PR[MD_BLOCK], x[MD_BLOCK], xr[MD_BLOCK];
    MdGraph *gb = &e->g[MD_GRAPH_BAND], *gp = &e->g[MD_GRAPH_PADS];

    /* Chromium mixes a layer in stereo while any note in it has a StereoPanner (from when it is scheduled until it
       ends), else in mono: which one decides what the layer strip's panner does with it */
    memset(gb->lay_stereo, 0, sizeof gb->lay_stereo);
    for (k = 0; k < e->nvoices; k++) {
        const MdVoice *v = &e->voices[k];
        if (v->active && v->panned && v->graph == MD_GRAPH_BAND) gb->lay_stereo[dest_layer(v->dest)] = 1;
    }
    for (k = 0; k < e->nvoices; k++) if (e->voices[k].active) voice_render(e, &e->voices[k], e->now, n);
    if (e->fx) { e->stats.fx_live = e->fx->live; e->fx->live = 0; }   /* the effect slots that worked in the last block */
    for (k = 0; k < MD_MAX_STRIPS; k++) if (e->strips[k].used) strip_block(e, &e->strips[k], n);

    /* the band: its layers and echo into its bus, then the reverbs (shared by both paths) return there too */
    band_any = graph_block(e, gb, L, R, n);
    verb_on = verb_input(e, 0, x, xr, n);
    if (e->hh) {
        if (verb_on || !e->room.idle) { room_block(&e->room, x, verb_on == 2 ? xr : NULL, verb_on, L, R, n); band_any = 1; }
    } else if (verb_on || !e->verb.idle) { verb_block(&e->verb, x, verb_on == 2 ? xr : NULL, verb_on, L, R, n); band_any = 1; }
    gate_on = verb_input(e, 1, x, xr, n);
    if (e->hh) {
        if (gate_on || !e->gate_room.idle) { room_block(&e->gate_room, x, NULL, gate_on, L, R, n); band_any = 1; }
    } else if (gate_on || !e->gate_verb.idle) { verb_block(&e->gate_verb, x, NULL, gate_on, L, R, n); band_any = 1; }
    /* the pads: their layers and echo, at the Pads volume */
    pad_any = graph_block(e, gp, PL, PR, n);
    if (e->fx) {   /* the effects' shared reverbs return to the pads' bus */
        if (!pad_any) for (i = 0; i < n; i++) PL[i] = PR[i] = 0.0f;
        pad_any |= md_fx_rooms(e, PL, PR, n);
    }
    if (pad_any) {   /* at the Pads volume, then the master volume */
        float pg = gp->out_gain * e->master;
        for (i = 0; i < n; i++) { PL[i] *= pg; PR[i] *= pg; }
    }

    /* band bus -> warmth shelf (skipped when flat) -> compressor -> master. The pads bus goes straight to the
       master: with "Lighter sound" on, the web app leaves out the pads' own compressor (29-padbus.js). */
    if (band_any && e->warmL.gain_db != 0.0f) { filter_block(&e->warmL, L, L, n); filter_block(&e->warmR, R, R, n); }
    band_any = comp_path(e, &e->comp, &gb->quiet, band_any, L, R, n);
    if (!band_any) for (i = 0; i < n; i++) L[i] = R[i] = 0.0f;
    if (pad_any) { add_in(L, PL, n); add_in(R, PR, n); }
    /* -> the master stage (when it isn't flat) -> limiter */
    if (e->mst_on) master_block(e, L, R, n);
    comp_block(&e->lim, L, R, n, 1.0f);
    for (i = 0; i < n; i++) { out[2 * i] = L[i]; out[2 * i + 1] = R[i]; }

    /* leave every buffer that was used empty for the next block */
    for (k = 0; k < MD_NGRAPH; k++) graph_clear(&e->g[k], n);
    e->now += n;
}

void md_render(MdEngine *e, float *out, int frames)
{
#if defined(__mips__) && !defined(__mips_soft_float)
    {   /* Flush tiny numbers (denormals) to zero: on MIPS each one would otherwise trap to the kernel, which
           is very slow. The setting belongs to the thread, so it's made here, where the audio is rendered. */
        unsigned int fcsr;
        __asm__ volatile ("cfc1 %0, $31" : "=r"(fcsr));
        if (!(fcsr & (1u << 24))) { fcsr |= 1u << 24; __asm__ volatile ("ctc1 %0, $31" : : "r"(fcsr)); }
    }
#endif
    while (frames > 0) {
        int n = frames < MD_BLOCK ? frames : MD_BLOCK;
        render_block(e, out, n);
        e->meter_blk++;
        out += 2 * n; frames -= n;
    }
    {
        int k, va = 0, sa = 0;
        for (k = 0; k < e->nvoices; k++) if (e->voices[k].active) { va++; sa += e->voices[k].nsrc; }
        e->stats.voices_active = va; e->stats.sources_active = sa;
        if (va > e->stats.voices_peak) e->stats.voices_peak = va;
    }
}

void md_stats(const MdEngine *e, MdStats *out) { *out = e->stats; }

void md_set_output(MdEngine *e, int handheld, int speaker)
{
    e->hh = handheld ? 1 : 0;
    e->spk = e->hh && speaker ? 1 : 0;
}

/* A soft ceiling: untouched up to t, then bending smoothly towards full scale, never past it (a hard clip makes
   the crackle; this rounds the very tops off instead). */
static inline float soft_ceiling(float x, float t)
{
    float a = fabsf(x), u;
    if (a <= t) return x;
    u = (a - t) / (1.0f - t);
    a = t + (1.0f - t) * u / (1.0f + u);
    return x < 0.0f ? -a : a;
}

void md_output(MdEngine *e, const float *in, int16_t *out, int frames)
{
    struct MdOutStage *o = &e->outst;
    float L[MD_BLOCK], R[MD_BLOCK];
    int i;
    if (!e->hh) {   /* the web app's way: straight to 16 bits, clipped */
        for (i = 0; i < 2 * frames; i++) {
            float x = in[i] * 32767.0f;
            out[i] = (int16_t)(x > 32767.0f ? 32767 : x < -32768.0f ? -32768 : (int)x);
        }
        return;
    }
    while (frames > 0) {
        int n = frames < MD_BLOCK ? frames : MD_BLOCK;
        uint32_t r = o->rng;
        if (e->spk) {
            /* one speaker: both sides as one; the bass it can't make taken out (it would only use up the loudness
               and make the speaker buzz); then levelled, so the quiet parts come up and the whole is louder */
            for (i = 0; i < n; i++) L[i] = 0.5f * (in[2 * i] + in[2 * i + 1]);
            filter_block(&o->hp1, L, L, n);
            filter_block(&o->hp2, L, L, n);
            comp_block(&o->comp, L, L, n, 1.5f);   /* (one channel: both sides the same buffer) */
            memcpy(R, L, sizeof(float) * (size_t)n);
        } else {
            for (i = 0; i < n; i++) { L[i] = in[2 * i]; R[i] = in[2 * i + 1]; }
        }
        for (i = 0; i < n; i++) {
            /* soft ceiling, then to 16 bits with a little noise (TPDF dither, one step high), so quiet tails fade
               smoothly instead of breaking up into steps */
            float l = soft_ceiling(L[i], 0.82f) * 32766.0f, rr = soft_ceiling(R[i], 0.82f) * 32766.0f;
            uint32_t r2;
            int a, b;
            r ^= r << 13; r ^= r >> 17; r ^= r << 5; r2 = r;
            r ^= r << 13; r ^= r >> 17; r ^= r << 5;
            l += (float)(int)((r2 & 0xFFFFu) - (r2 >> 16)) * (1.0f / 65536.0f);    /* two 16-bit draws each: */
            rr += (float)(int)((r & 0xFFFFu) - (r >> 16)) * (1.0f / 65536.0f);     /* -1..1 step, triangular */
            a = (int)(l + 32768.5f) - 32768; b = (int)(rr + 32768.5f) - 32768;   /* rounded (kept positive: no floor call) */
            out[2 * i] = (int16_t)(a > 32767 ? 32767 : a < -32767 ? -32767 : a);
            out[2 * i + 1] = (int16_t)(b > 32767 ? 32767 : b < -32767 ? -32767 : b);
        }
        o->rng = r;
        in += 2 * n; out += 2 * n; frames -= n;
    }
}
