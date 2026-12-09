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
    inv = 1.0f / a0;
    f->b0 = b0 * inv; f->b1 = b1 * inv; f->b2 = b2 * inv; f->a1 = a1 * inv; f->a2 = a2 * inv;
    f->last_f = freq;
}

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

/* ================================================================ plucked strings (ksBuffer / ksBufferV, run live) */

static float ks_gen(MdVoice *v)
{
    float cur, nxt, d, fade;
    if (v->ks_i >= v->ks_len) return 0.0f;
    cur = v->ks_ring[v->ks_idx];
    switch (v->ks_variant) {
    case KS_SOFT: nxt = (cur * 0.45f + v->ks_last * 0.55f) * v->ks_damp; fade = 30; break;
    case KS_BRIGHT: nxt = (cur * 0.5f + v->ks_last * 0.5f) * v->ks_damp; fade = 30; break;
    default: nxt = (cur + v->ks_last) * 0.5f * v->ks_damp; fade = 40; break;
    }
    v->ks_last = cur;
    v->ks_ring[v->ks_idx] = nxt;
    d = v->ks_i < fade ? cur * ((float)v->ks_i / fade) : cur;
    if (++v->ks_idx >= v->ks_p) v->ks_idx = 0;
    v->ks_i++;
    switch (v->ks_variant) {
    case KS_SOFT: v->ks_lp += (d - v->ks_lp) * 0.18f; return v->ks_lp * 1.1f;
    case KS_BRIGHT: v->ks_lp += (d - v->ks_lp) * 0.6f; return d * 0.75f + v->ks_lp * 0.35f;
    default: v->ks_lp += (d - v->ks_lp) * 0.35f; return d * 0.6f + v->ks_lp * 0.7f;
    }
}

/* Read the string at a playback rate (twang slides up into the note), with linear interpolation. */
static inline float ks_next(MdVoice *v, float rate)
{
    int64_t k = (int64_t)v->ks_pos;
    float f;
    if (k >= v->ks_len) return 0.0f;
    while (v->ks_gen <= k + 1) { v->ks_prev_out = v->ks_cur_out; v->ks_cur_out = ks_gen(v); v->ks_gen++; }
    f = (float)(v->ks_pos - (double)k);
    v->ks_pos += rate;
    return v->ks_prev_out + (v->ks_cur_out - v->ks_prev_out) * f;
}

void md_voice_ks(MdEngine *e, MdVoice *v, int m, int variant)
{
    float fr = md_mtof((float)m);
    int p = (int)floorf(e->sr / fr + 0.5f), i;
    uint32_t r = (e->seed0 * 2654435761u) ^ (0x12345u + (uint32_t)m * 7919u + (uint32_t)variant * 104729u);   /* same note, same string */
    if (p < 2) p = 2;
    if (p > MD_KS_MAX) p = MD_KS_MAX;
    v->ks_variant = variant; v->ks_p = p; v->ks_idx = 0; v->ks_i = 0;
    v->ks_last = 0; v->ks_lp = 0; v->ks_pos = v->sub;   /* read between samples, as for noise */ v->ks_gen = 0; v->ks_prev_out = v->ks_cur_out = 0;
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

/* ================================================================ voices */

MdVoice *md_voice_new(MdEngine *e, double t, double stop, int dest)
{
    MdVoice *v = NULL;
    int i;
    for (i = 0; i < e->nvoices; i++) if (!e->voices[i].active) { v = &e->voices[i]; break; }
    if (!v) {
        /* Pool full: take the voice that will end soonest (it's usually fading out). */
        int64_t best = 0; int bi = -1;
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
    float x = p * e->st.width, xx;
    if (!v) return;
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
    ps[0] = &e->duck; ps[1] = &e->duck_pad;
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
        for (i = 0; i < m; i++) { y = ks_next(v, rate) * g; dst[i] = first ? y : dst[i] + y; }
        return;
    default:
        if (first) for (i = 0; i < m; i++) dst[i] = 0.0f;
        return;
    }
    if (ph >= 1.0f || ph < 0.0f) ph -= floorf(ph);
    s->phase = ph;
}

static void filter_block(MdFilter *f, const float *in, float *out, int m)
{
    float b0 = f->b0, b1 = f->b1, b2 = f->b2, a1 = f->a1, a2 = f->a2, z1 = f->z1, z2 = f->z2;
    int i;
    for (i = 0; i < m; i++) {
        float x = in[i], y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        out[i] = y;
    }
    f->z1 = z1; f->z2 = z2;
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
    float pitch, vibc = 0.0f, inc[MD_MAX_SRC], e0, e1, tr0 = 1, tr1 = 1, sv, sd, sg, rate = 1.0f, de, g;
    float A[MD_BLOCK], B[MD_BLOCK], P[MD_BLOCK];
    float *L, *R;
    if (v->stop <= bstart) { v->active = 0; return; }
    if (s0 < 0) s0 = 0;
    if (s1 > n) s1 = n;
    if (s0 >= s1) return;
    m = s1 - s0;
    t0 = (double)(bstart + s0) / e->sr;
    t1 = (double)(bstart + s1) / e->sr;

    pitch = md_param_get(&v->pitch, t0);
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
    for (k = 0; k < v->nf; k++) filter_update(&v->f[k], t0, e->sr);
    if (v->nsrc && v->src[0].type == SRC_KS) rate = md_param_get(&v->ks_rate, t0);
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
            for (k = 0; k < v->nf; k++) filter_block(&v->f[k], A, A, m);
        }
    }
    /* the two routes, the envelope, the shaper after it */
    {
        float pa = v->postA, pb = v->postB;
        if (hasB) for (i = 0; i < m; i++) A[i] = A[i] * pa + B[i] * pb;
        else if (pa != 1.0f) for (i = 0; i < m; i++) A[i] *= pa;
    }
    g = e0;
    for (i = 0; i < m; i++) { A[i] *= g; g += de; }
    if (v->shape_after_env && v->shape.c) shape_block(v->shape, A, m, v->post);

    /* into the destination, and the sends */
    L = e->bufL[v->dest] + s0; R = e->bufR[v->dest] + s0;
    e->touched[v->dest] = 1;
    {
        float gl = v->dry * (v->panned ? v->pan_l : 1.0f), gr = v->dry * (v->panned ? v->pan_r : 1.0f);
        for (i = 0; i < m; i++) { L[i] += A[i] * gl; R[i] += A[i] * gr; }
    }
    if (sv != 0.0f) { float *o = e->verb_in + s0; for (i = 0; i < m; i++) o[i] += A[i] * sv; e->verb_touched = 1; }
    if (sd != 0.0f) { float *o = e->dly_in + s0; for (i = 0; i < m; i++) o[i] += A[i] * sd; e->dly_touched = 1; }
    if (sg != 0.0f) { float *o = e->gate_in + s0; for (i = 0; i < m; i++) o[i] += A[i] * sg; e->gate_touched = 1; }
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
        if (!r->line[k]) return -1;
        md_filter_init(&r->lp[k], FT_LOWPASS, bright ? 6000.0f : 3800.0f, -6.0f);
        md_filter_coefs(&r->lp[k], bright ? 6000.0f : 3800.0f, sr);
        r->fb[k] = powf(10.0f, -3.0f * dl[k] / sec); if (r->fb[k] > 0.85f) r->fb[k] = 0.85f;
        r->pl[k] = cosf(xx * PI_F * 0.5f); r->pr[k] = sinf(xx * PI_F * 0.5f);
    }
    r->out = 0.55f;
    return 0;
}

static void verb_block(struct MdVerb *r, const float *in, float gain, int has_in, float *L, float *R, int n)
{
    float x[MD_BLOCK], peak = 0.0f;
    int i, k;
    if (!has_in) {
        if (r->idle) return;                  /* silent and nothing coming in: nothing to do */
        for (i = 0; i < n; i++) x[i] = 0.0f;
    } else {
        r->idle = 0;
        for (i = 0; i < n; i++) x[i] = in[i] * gain;
    }
    filter_block(&r->pre, x, x, n);
    /* Chromium runs a feedback loop one 128-sample block late: the input comes out after len samples,
       each trip round the loop takes len + 128. The line is len + 128 long; the input is written len
       ahead of the read point, the feedback at it. */
    for (k = 0; k < 4; k++) {
        MdFilter *f = &r->lp[k];
        float *line = r->line[k], fb = r->fb[k], gl = r->pl[k] * r->out, gr = r->pr[k] * r->out;
        float b0 = f->b0, b1 = f->b1, b2 = f->b2, a1 = f->a1, a2 = f->a2, z1 = f->z1, z2 = f->z2;
        int p = r->pos[k], len = r->len[k], size = r->size[k];
        for (i = 0; i < n; i++) {
            int ah = p + len;
            float d = line[p], y = b0 * d + z1;
            z1 = b1 * d - a1 * y + z2;
            z2 = b2 * d - a2 * y;
            if (ah >= size) ah -= size;
            line[p] = y * fb;
            line[ah] += x[i];
            L[i] += y * gl; R[i] += y * gr;
            if (fabsf(y) > peak) peak = fabsf(y);
            if (++p >= size) p = 0;
        }
        f->z1 = z1; f->z2 = z2; r->pos[k] = p;
    }
    if (!has_in && peak < 1e-5f) r->idle = 1;   /* below -100 dB: stop until something comes in */
}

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
}

void md_set_settings(MdEngine *e, const MdSettings *s)
{
    int k;
    e->st = *s;
    for (k = 0; k < MD_LAY_COUNT; k++) e->lay_gain[k] = s->mix[k];
    e->verb_in_gain = s->reverb * 0.9f;
    e->dly_in_gain = s->delay * 0.7f;
    e->dly_fb = s->feedback * 0.8f;
    {
        double exact = 60.0 / (s->bpm > 20 ? s->bpm : 20) * 0.75 * e->sr;
        int len = (int)exact;
        if (len < 1) len = 1;
        if (len > e->sr * 2 - 1) len = e->sr * 2 - 1;
        e->dly_len = len;
        e->dly_frac = (float)(exact - len);
        if (e->dly_frac < 0 || len == e->sr * 2 - 1) e->dly_frac = 0;
        if (e->dly_pos >= len) e->dly_pos = 0;
    }
    make_drive(e->drive_tab, 2048, s->drive);
    make_drive(e->lead_tab, 2048, s->drive * 0.8f);
    e->warmL.gain_db = e->warmR.gain_db = (0.5f - s->warmth) * 14.0f;
    md_filter_coefs(&e->warmL, 6000, e->sr);
    md_filter_coefs(&e->warmR, 6000, e->sr);
}

const MdSettings *md_settings(const MdEngine *e) { return &e->st; }
double md_time(const MdEngine *e) { return (double)e->now / e->sr; }
int md_sample_rate(const MdEngine *e) { return e->sr; }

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
    e->dly_line = (float *)calloc((size_t)sample_rate * 2 + 1, sizeof(float));
    if (!e->voices || !e->ks_pool || !e->dly_line) { md_destroy(e); return NULL; }
    for (i = 0; i < e->nvoices; i++) e->voices[i].ks_ring = e->ks_pool + (size_t)i * MD_KS_MAX;

    md_param_init(&e->duck, 1.0f);
    md_param_init(&e->duck_pad, 1.0f);
    e->drive_curve.c = e->drive_tab; e->drive_curve.n = 2048;
    e->lead_curve.c = e->lead_tab; e->lead_curve.n = 2048;
    make_drive(e->grit_tab, 2048, 0.85f); e->grit_curve.c = e->grit_tab; e->grit_curve.n = 2048;
    make_drive(e->ind_tab, 2048, 0.9f); e->ind_curve.c = e->ind_tab; e->ind_curve.n = 2048;
    for (i = 0; i < 1024; i++) { float x = (float)i / 1023 * 2 - 1; e->crush_tab[i] = roundf(x * 6) / 6; }
    e->crush_curve.c = e->crush_tab; e->crush_curve.n = 1024;

    /* guitar: drive -> cabinet low-pass -> presence peak */
    md_filter_init(&e->cab, FT_LOWPASS, 3800, 0.9f); md_filter_coefs(&e->cab, 3800, sample_rate);
    md_filter_init(&e->cab2, FT_PEAKING, 1500, 1.0f); e->cab2.gain_db = 4; md_filter_coefs(&e->cab2, 1500, sample_rate);
    md_filter_init(&e->warmL, FT_HIGHSHELF, 6000, 1.0f);
    md_filter_init(&e->warmR, FT_HIGHSHELF, 6000, 1.0f);
    md_filter_init(&e->dly_lp, FT_LOWPASS, 3200, 1.0f); md_filter_coefs(&e->dly_lp, 3200, sample_rate);

    if (verb_init(&e->verb, sample_rate, 2.2f, 0) || verb_init(&e->gate_verb, sample_rate, 0.4f, 1) ||
        comp_init(&e->comp, sample_rate, -16, 30, 4, 0.004f, 0.2f) ||
        comp_init(&e->lim, sample_rate, -4, 0, 20, 0.001f, 0.08f)) { md_destroy(e); return NULL; }
    e->master = 0.6f;

    md_default_settings(&s);
    md_set_settings(e, &s);
    return e;
}

void md_destroy(MdEngine *e)
{
    int k;
    if (!e) return;
    for (k = 0; k < 4; k++) { free(e->verb.line[k]); free(e->gate_verb.line[k]); }
    free(e->comp.dl); free(e->comp.dr); free(e->lim.dl); free(e->lim.dr);
    free(e->dly_line); free(e->ks_pool); free(e->voices);
    free(e);
}

static void render_block(MdEngine *e, float *out, int n)
{
    int i, k, d, nl = 0, lays[MD_LAY_COUNT];
    double t0 = (double)e->now / e->sr, t1 = (double)(e->now + n) / e->sr;
    float L[MD_BLOCK], R[MD_BLOCK];

    for (k = 0; k < e->nvoices; k++) if (e->voices[k].active) voice_render(e, &e->voices[k], e->now, n);

    /* sidechain ducks into the bass and pad layers */
    for (d = 0; d < 2; d++) {
        int src = d ? DEST_DUCKPAD : DEST_DUCK, dst = d ? MD_LAY_PAD : MD_LAY_BASS;
        MdParam *p = d ? &e->duck_pad : &e->duck;
        float g0 = md_param_get(p, t0), g1 = md_param_get(p, t1), dg = (g1 - g0) / n, g = g0;
        const float *sl = e->bufL[src], *sr = e->bufR[src];
        float *ol = e->bufL[dst], *or_ = e->bufR[dst];
        if (!e->touched[src]) continue;
        for (i = 0; i < n; i++) { ol[i] += sl[i] * g; or_[i] += sr[i] * g; g += dg; }
        e->touched[dst] = 1;
    }
    /* guitar: drive, cabinet, presence (mono); keeps running a little after the last note for the tail */
    if (e->touched[DEST_GUITARIN]) e->guitar_hold = 4096;
    if (e->guitar_hold > 0) {
        float g[MD_BLOCK];
        const float *sl = e->bufL[DEST_GUITARIN], *sr = e->bufR[DEST_GUITARIN];
        float *ol = e->bufL[MD_LAY_GUITAR], *or_ = e->bufR[MD_LAY_GUITAR];
        for (i = 0; i < n; i++) g[i] = md_shape(e->drive_curve, (sl[i] + sr[i]) * 0.5f);
        filter_block(&e->cab, g, g, n);
        filter_block(&e->cab2, g, g, n);
        for (i = 0; i < n; i++) { ol[i] += g[i]; or_[i] += g[i]; }
        e->touched[MD_LAY_GUITAR] = 1;
        e->guitar_hold -= n;
    }

    /* the layers, at their levels, into the bus */
    for (k = 0; k < MD_LAY_COUNT; k++) if (e->touched[k] && e->lay_gain[k] != 0.0f) lays[nl++] = k;
    if (nl == 0) for (i = 0; i < n; i++) L[i] = R[i] = 0.0f;
    for (k = 0; k < nl; k++) {
        const float *sl = e->bufL[lays[k]], *sr = e->bufR[lays[k]];
        float g = e->lay_gain[lays[k]];
        if (k == 0) for (i = 0; i < n; i++) { L[i] = sl[i] * g; R[i] = sr[i] * g; }
        else for (i = 0; i < n; i++) { L[i] += sl[i] * g; R[i] += sr[i] * g; }
    }

    /* reverb, gated reverb and echo all return to the bus */
    verb_block(&e->verb, e->verb_in, e->verb_in_gain, e->verb_touched && e->verb_in_gain != 0.0f, L, R, n);
    verb_block(&e->gate_verb, e->gate_in, 1.0f, e->gate_touched, L, R, n);
    if (e->dly_touched || e->dly_quiet < e->dly_len + 256) {
        float *line = e->dly_line, gin = e->dly_touched ? e->dly_in_gain : 0.0f, fr = e->dly_frac, fbk = e->dly_fb;
        int size = e->sr * 2 + 1, pos = e->dly_pos, len = e->dly_len, q = e->dly_q, quiet = e->dly_quiet;
        MdFilter *f = &e->dly_lp;
        float b0 = f->b0, b1 = f->b1, b2 = f->b2, a1 = f->a1, a2 = f->a2, z1 = f->z1, z2 = f->z2;
        for (i = 0; i < n; i++) {
            int rp = pos - len, rp2;
            float din = e->dly_in[i] * gin, dout, y;
            if (rp < 0) rp += size;
            rp2 = rp - 1; if (rp2 < 0) rp2 += size;   /* the fraction of a sample, like the web's DelayNode */
            dout = line[rp] + (line[rp2] - line[rp]) * fr;
            y = b0 * dout + z1;
            z1 = b1 * dout - a1 * y + z2;
            z2 = b2 * dout - a2 * y;
            /* the feedback arrives one 128-sample block late, as in Chromium's loop */
            line[pos] = din + e->dly_fbq[q];
            e->dly_fbq[q] = y * fbk;
            if (++q >= 128) q = 0;
            if (++pos >= size) pos = 0;
            L[i] += y; R[i] += y;
            if (din != 0.0f || fabsf(y) > 1e-5f) quiet = 0; else quiet++;
        }
        f->z1 = z1; f->z2 = z2;
        e->dly_pos = pos; e->dly_q = q; e->dly_quiet = quiet;
    }

    /* bus -> warmth shelf (skipped when flat) -> compressor -> master -> limiter */
    if (e->warmL.gain_db != 0.0f) { filter_block(&e->warmL, L, L, n); filter_block(&e->warmR, R, R, n); }
    comp_block(&e->comp, L, R, n, e->master);
    comp_block(&e->lim, L, R, n, 1.0f);
    for (i = 0; i < n; i++) { out[2 * i] = L[i]; out[2 * i + 1] = R[i]; }

    /* leave every buffer that was used empty for the next block */
    for (d = 0; d < MD_NBUF; d++) if (e->touched[d]) {
        memset(e->bufL[d], 0, sizeof(float) * n); memset(e->bufR[d], 0, sizeof(float) * n); e->touched[d] = 0;
    }
    if (e->verb_touched) { memset(e->verb_in, 0, sizeof(float) * n); e->verb_touched = 0; }
    if (e->gate_touched) { memset(e->gate_in, 0, sizeof(float) * n); e->gate_touched = 0; }
    if (e->dly_touched) { memset(e->dly_in, 0, sizeof(float) * n); e->dly_touched = 0; }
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
