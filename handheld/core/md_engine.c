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

/* ================================================================ filters (Web Audio's BiquadFilterNode) */

void md_filter_init(MdFilter *f, int type, float freq, float q)
{
    memset(f, 0, sizeof *f);
    f->type = type; f->q = q; f->gain_db = 0;
    md_param_init(&f->freq, freq);
    f->last_f = -1;
}

void md_filter_coefs(MdFilter *f, float freq, int sr)
{
    double nyq = sr * 0.5, fr = freq, w0, c, s, alpha, A, b0, b1, b2, a0, a1, a2, ql;
    if (fr < 1) fr = 1;
    if (fr > nyq * 0.999) fr = nyq * 0.999;
    w0 = 2 * M_PI * fr / sr; c = cos(w0); s = sin(w0);
    A = pow(10.0, f->gain_db / 40.0);
    switch (f->type) {
    case FT_LOWPASS:
    case FT_HIGHPASS:
        ql = pow(10.0, f->q / 20.0);           /* Web Audio: Q in dB for these two */
        alpha = s / (2 * ql);
        if (f->type == FT_LOWPASS) { b0 = (1 - c) / 2; b1 = 1 - c; b2 = (1 - c) / 2; }
        else { b0 = (1 + c) / 2; b1 = -(1 + c); b2 = (1 + c) / 2; }
        a0 = 1 + alpha; a1 = -2 * c; a2 = 1 - alpha;
        break;
    case FT_BANDPASS:
        alpha = s / (2 * (f->q > 1e-4 ? f->q : 1e-4));
        b0 = alpha; b1 = 0; b2 = -alpha; a0 = 1 + alpha; a1 = -2 * c; a2 = 1 - alpha;
        break;
    case FT_PEAKING:
        alpha = s / (2 * (f->q > 1e-4 ? f->q : 1e-4));
        b0 = 1 + alpha * A; b1 = -2 * c; b2 = 1 - alpha * A;
        a0 = 1 + alpha / A; a1 = -2 * c; a2 = 1 - alpha / A;
        break;
    case FT_HIGHSHELF:
    case FT_LOWSHELF: {
        double sa;
        alpha = s / 2 * sqrt(2.0);              /* shelf slope S = 1 */
        sa = 2 * sqrt(A) * alpha;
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
    f->b0 = (float)(b0 / a0); f->b1 = (float)(b1 / a0); f->b2 = (float)(b2 / a0);
    f->a1 = (float)(a1 / a0); f->a2 = (float)(a2 / a0);
    f->last_f = freq;
}

static void filter_update(MdFilter *f, double t, int sr)
{
    float fr = md_param_get(&f->freq, t);
    if (fr != f->last_f) md_filter_coefs(f, fr, sr);
}

/* ================================================================ oscillators */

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

static inline float poly_blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

static inline float osc_next(MdSrc *s, float inc, uint32_t *rng)
{
    float ph = s->phase, y;
    switch (s->type) {
    case SRC_SINE: y = sin_tab(ph); break;
    case SRC_SAW: y = 2.0f * ph - 1.0f - poly_blep(ph, inc); break;
    case SRC_SQUARE: {
        float p2 = ph + 0.5f; if (p2 >= 1.0f) p2 -= 1.0f;
        y = (ph < 0.5f ? 1.0f : -1.0f) + poly_blep(ph, inc) - poly_blep(p2, inc);
        break;
    }
    case SRC_TRI: y = ph < 0.25f ? 4.0f * ph : (ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f); break;
    case SRC_NOISE: {
        /* Web Audio plays a buffer that starts between two samples by reading between them, which
           softens noise a little: frac is that position, phase holds the next sample */
        float nx = (xs32(rng) >> 8) * (2.0f / 16777216.0f) - 1.0f;
        y = ph + (nx - ph) * s->frac;
        s->phase = nx;
        return y;
    }
    default: return 0.0f;
    }
    ph += inc;
    if (ph >= 1.0f) ph -= (float)(int)ph;
    s->phase = ph;
    return y;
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

static void voice_render(MdEngine *e, MdVoice *v, int64_t bstart, int n)
{
    int s0 = (int)(v->start - bstart), s1 = (int)(v->stop - bstart), i, k;
    double t0, t1;
    float pitch, vibc = 0.0f, inc[MD_MAX_SRC], e0, e1, tr0 = 1, tr1 = 1, sv, sd, sg, rate = 1.0f, de, dt;
    float *L = e->bufL[v->dest], *R = e->bufR[v->dest];
    if (v->stop <= bstart) { v->active = 0; return; }
    if (s0 < 0) s0 = 0;
    if (s1 > n) s1 = n;
    if (s0 >= s1) return;
    t0 = (double)(bstart + s0) / e->sr;
    t1 = (double)(bstart + s1) / e->sr;

    pitch = md_param_get(&v->pitch, t0);
    if (v->vib_rate > 0) {
        vibc = md_param_get(&v->vib_depth, t0) * sin_tab(v->vib_phase);
        v->vib_phase += v->vib_rate * (s1 - s0) / e->sr;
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
        v->trem_phase += v->trem_rate * (s1 - s0) / e->sr;
        v->trem_phase -= (float)(int)v->trem_phase;
        tr1 = 1.0f + v->trem_depth * sin_tab(v->trem_phase);
    }
    sv = md_param_get(&v->send_verb, t0);
    sd = md_param_get(&v->send_dly, t0);
    sg = md_param_get(&v->send_gate, t0);
    e0 *= tr0; e1 *= tr1;
    de = (e1 - e0) / (float)(s1 - s0);
    dt = 0;

    for (i = s0; i < s1; i++) {
        float a = 0.0f, b = 0.0f, x, y, g = e0 + de * dt;
        dt += 1.0f;
        for (k = 0; k < v->nsrc; k++) {
            MdSrc *s = &v->src[k];
            float o = s->type == SRC_KS ? ks_next(v, rate) : osc_next(s, inc[k], &v->rng);
            if (s->route) b += o * s->gain; else a += o * s->gain;
        }
        a *= v->pre;
        if (v->shape.c && !v->shape_after_env) a = md_shape(v->shape, a);
        if (v->fpar) {
            float acc = 0.0f;
            for (k = 0; k < v->nf; k++) acc += v->fgain[k] * md_filter_run(&v->f[k], a);
            a = acc;
        } else {
            for (k = 0; k < v->nf; k++) a = md_filter_run(&v->f[k], a);
        }
        x = a * v->postA + b * v->postB;
        y = x * g;
        if (v->shape_after_env && v->shape.c) y = md_shape(v->shape, y) * v->post;
        if (v->panned) { L[i] += y * v->dry * v->pan_l; R[i] += y * v->dry * v->pan_r; }
        else { L[i] += y * v->dry; R[i] += y * v->dry; }
        if (sv != 0.0f) e->verb_in[i] += y * sv;
        if (sd != 0.0f) e->dly_in[i] += y * sd;
        if (sg != 0.0f) e->gate_in[i] += y * sg;
    }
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

static inline void verb_run(struct MdVerb *r, float in, float *l, float *rr)
{
    float x = md_filter_run(&r->pre, in), ol = 0, or_ = 0;
    int k;
    for (k = 0; k < 4; k++) {
        /* Chromium runs a feedback loop one 128-sample block late: the input comes out after len samples,
           each trip round the loop takes len + 128. The line is len + 128 long; the input is written len
           ahead of the read point, the feedback at it. */
        int p = r->pos[k], ahead = p + r->len[k];
        float d = r->line[k][p];
        float y = md_filter_run(&r->lp[k], d);
        r->line[k][p] = y * r->fb[k];
        if (ahead >= r->size[k]) ahead -= r->size[k];
        r->line[k][ahead] += x;
        if (++r->pos[k] >= r->size[k]) r->pos[k] = 0;
        ol += y * r->pl[k]; or_ += y * r->pr[k];
    }
    *l += ol * r->out; *rr += or_ * r->out;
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
    c->dlen = (int)(0.006f * sr);              /* Chromium looks 6 ms ahead */
    c->dpos = 0;
    c->dl = (float *)calloc((size_t)c->dlen, sizeof(float));
    c->dr = (float *)calloc((size_t)c->dlen, sizeof(float));
    return (c->dl && c->dr) ? 0 : -1;
}
static inline void comp_run(struct MdComp *c, float *l, float *r)
{
    float in = fabsf(*l) > fabsf(*r) ? fabsf(*l) : fabsf(*r);
    float tg = in > 1e-6f ? comp_sat(c, in) / in : 1.0f, dl, dr;
    if (tg > 1.0f) tg = 1.0f;
    c->gain += (tg - c->gain) * (tg < c->gain ? c->att : c->rel);
    dl = c->dl[c->dpos]; dr = c->dr[c->dpos];
    c->dl[c->dpos] = *l; c->dr[c->dpos] = *r;
    if (++c->dpos >= c->dlen) c->dpos = 0;
    *l = dl * c->gain * c->makeup; *r = dr * c->gain * c->makeup;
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
    int i, k, d;
    double t0 = (double)e->now / e->sr, t1 = (double)(e->now + n) / e->sr;
    float du0, du1, dp0, dp1;

    for (d = 0; d < MD_NBUF; d++) { memset(e->bufL[d], 0, sizeof(float) * n); memset(e->bufR[d], 0, sizeof(float) * n); }
    memset(e->verb_in, 0, sizeof(float) * n);
    memset(e->gate_in, 0, sizeof(float) * n);
    memset(e->dly_in, 0, sizeof(float) * n);

    for (k = 0; k < e->nvoices; k++) if (e->voices[k].active) voice_render(e, &e->voices[k], e->now, n);

    /* sidechain ducks into the bass and pad layers */
    du0 = md_param_get(&e->duck, t0); du1 = md_param_get(&e->duck, t1);
    dp0 = md_param_get(&e->duck_pad, t0); dp1 = md_param_get(&e->duck_pad, t1);
    for (i = 0; i < n; i++) {
        float f = (float)i / n, gd = du0 + (du1 - du0) * f, gp = dp0 + (dp1 - dp0) * f;
        e->bufL[MD_LAY_BASS][i] += e->bufL[DEST_DUCK][i] * gd; e->bufR[MD_LAY_BASS][i] += e->bufR[DEST_DUCK][i] * gd;
        e->bufL[MD_LAY_PAD][i] += e->bufL[DEST_DUCKPAD][i] * gp; e->bufR[MD_LAY_PAD][i] += e->bufR[DEST_DUCKPAD][i] * gp;
        /* guitar: drive, cabinet, presence (mono) */
        {
            float g = (e->bufL[DEST_GUITARIN][i] + e->bufR[DEST_GUITARIN][i]) * 0.5f;
            if (g != 0.0f || e->cab.z1 != 0.0f || e->cab2.z1 != 0.0f) {
                g = md_shape(e->drive_curve, g);
                g = md_filter_run(&e->cab2, md_filter_run(&e->cab, g));
                e->bufL[MD_LAY_GUITAR][i] += g; e->bufR[MD_LAY_GUITAR][i] += g;
            }
        }
    }

    for (i = 0; i < n; i++) {
        float l = 0.0f, r = 0.0f;
        for (k = 0; k < MD_LAY_COUNT; k++) { l += e->bufL[k][i] * e->lay_gain[k]; r += e->bufR[k][i] * e->lay_gain[k]; }
        /* reverb, gated reverb and echo all return to the bus */
        verb_run(&e->verb, e->verb_in[i] * e->verb_in_gain, &l, &r);
        verb_run(&e->gate_verb, e->gate_in[i], &l, &r);
        {
            float din = e->dly_in[i] * e->dly_in_gain;
            int size = e->sr * 2 + 1, rp = e->dly_pos - e->dly_len, rp2; float dout, y;
            if (rp < 0) rp += size;
            rp2 = rp - 1; if (rp2 < 0) rp2 += size;   /* the fraction of a sample, like the web's DelayNode */
            dout = e->dly_line[rp] + (e->dly_line[rp2] - e->dly_line[rp]) * e->dly_frac;
            y = md_filter_run(&e->dly_lp, dout);
            e->dly_line[e->dly_pos] = din + e->dly_fbq[e->dly_q];
            e->dly_fbq[e->dly_q] = y * e->dly_fb;
            if (++e->dly_q >= 128) e->dly_q = 0;
            if (++e->dly_pos >= e->sr * 2 + 1) e->dly_pos = 0;
            l += y; r += y;
        }
        /* bus -> warmth shelf -> compressor -> master -> limiter */
        l = md_filter_run(&e->warmL, l); r = md_filter_run(&e->warmR, r);
        comp_run(&e->comp, &l, &r);
        l *= e->master; r *= e->master;
        comp_run(&e->lim, &l, &r);
        out[2 * i] = l; out[2 * i + 1] = r;
    }
    e->now += n;
}

void md_render(MdEngine *e, float *out, int frames)
{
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
