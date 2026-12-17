/* md_fx.c: the effect slots (the handheld's own, milestone FX of Music Director Lite; not in the web app).
 *
 * A pad's channel strip (md_engine.c) runs a chain of up to four of these on its sound before its EQ, drive, tone and
 * pan. Each effect has three settings, 0..1, the first the main one. They work a block (64 frames) at a time, in
 * stereo, with no memory taken while the sound runs: md_fx_reserve gets every slot its delay line once, and a slot that
 * starts afresh only forgets what it wrote (reads older than what it has written since give silence), so nothing is
 * cleared in the sound thread. The reverbs are shared (three for the whole song: room, hall and plate, the handheld's
 * own diffused reverb in three sizes), so the slots only send to them; the spring is the slot's own.
 *
 * Pitch shift and harmony are here for their names and settings only: the song player moves and adds the notes.
 * Plain C99. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "md_internal.h"

#define PI_F 3.14159265358979f
#define BUFM (MD_FX_BUF - 1)

/* ------------------------------------------------------------------ the catalogue */

enum { S_NONE, S_RATE, S_TIME, S_SLICE, S_PATTERN, S_STOPLEN, S_EVERY, S_REVLEN, S_CHAR, S_FTYPE, S_SEMI, S_OCT, S_IVL,
       S_FOLLOW, S_SPEED };
static const struct {
    const char *key, *name, *kind;
    const char *pn[3];
    unsigned char sp[3];       /* each setting's choices (S_), S_NONE: a smooth setting */
    float pre[3][3];           /* Subtle, Classic, Wild */
    short cost;                /* tenths of a percent of the sound's time on the RG280V, one slot, Classic, measured under QEMU (-cpu XBurstR2), to be confirmed on the device */
    unsigned char notes, tail;
} FX[MD_FX_COUNT] = {
    { "none", "Empty", "", { 0, 0, 0 }, { 0, 0, 0 }, { { 0 } }, 0, 0, 0 },
    { "filter", "Filter", "tone", { "Cutoff", "Resonance", "Type" }, { 0, 0, S_FTYPE }, { { .6f, .3f, 0 }, { .45f, .55f, 0 }, { .3f, .85f, .5f } }, 20, 0, 0 },
    { "autowah", "Auto-wah", "tone", { "Amount", "Sensitivity", "Resonance" }, { 0 }, { { .4f, .4f, .3f }, { .75f, .55f, .55f }, { 1, .85f, .85f } }, 26, 0, 0 },
    { "drive", "Drive", "drive", { "Amount", "Gain", "Character" }, { 0, 0, S_CHAR }, { { .5f, .25f, 0 }, { .8f, .5f, .5f }, { 1, .85f, 1 } }, 24, 0, 0 },
    { "crush", "Bitcrusher", "drive", { "Amount", "Bits", "Rate" }, { 0 }, { { .6f, .55f, .35f }, { .85f, .75f, .55f }, { 1, .9f, .8f } }, 18, 0, 0 },
    { "chorus", "Chorus", "modulation", { "Amount", "Rate", "Depth" }, { 0 }, { { .4f, .3f, .45f }, { .5f, .45f, .75f }, { .6f, .65f, 1 } }, 33, 0, 0 },
    { "flanger", "Flanger", "modulation", { "Amount", "Rate", "Feedback" }, { 0 }, { { .4f, .25f, .5f }, { .5f, .3f, .8f }, { .6f, .5f, .95f } }, 33, 0, 0 },
    { "phaser", "Phaser", "modulation", { "Amount", "Rate", "Feedback" }, { 0 }, { { .7f, .25f, .35f }, { 1, .35f, .65f }, { 1, .55f, .9f } }, 41, 0, 0 },
    { "tremolo", "Tremolo", "modulation", { "Depth", "Rate", "Shape" }, { 0, S_RATE, 0 }, { { .5f, .4f, 0 }, { .85f, .5f, .3f }, { 1, .7f, 1 } }, 20, 0, 0 },
    { "autopan", "Auto-pan", "modulation", { "Depth", "Rate", "Shape" }, { 0, S_RATE, 0 }, { { .6f, .2f, 0 }, { 1, .4f, .2f }, { 1, .6f, .9f } }, 27, 0, 0 },
    { "vibrato", "Vibrato", "modulation", { "Depth", "Rate", NULL }, { 0, S_RATE, 0 }, { { .35f, .8f, 0 }, { .6f, .8f, 0 }, { 1, .9f, 0 } }, 33, 0, 0 },
    { "ring", "Ring mod", "modulation", { "Amount", "Frequency", "Wobble" }, { 0 }, { { .45f, .3f, 0 }, { .75f, .55f, .2f }, { 1, .8f, .7f } }, 27, 0, 0 },
    { "widen", "Widener", "space", { "Width", "Delay", NULL }, { 0 }, { { .45f, .3f, 0 }, { .85f, .45f, 0 }, { 1, .7f, 0 } }, 28, 0, 0 },
    { "comp", "Compressor", "dynamics", { "Squash", "Speed", "Level" }, { 0 }, { { .3f, .4f, .5f }, { .55f, .5f, .55f }, { .9f, .8f, .6f } }, 30, 0, 0 },
    { "gate", "Gate", "dynamics", { "Threshold", "Release", "Range" }, { 0 }, { { .3f, .5f, .5f }, { .5f, .35f, .8f }, { .75f, .1f, 1 } }, 22, 0, 0 },
    { "limit", "Limiter", "dynamics", { "Drive", "Release", NULL }, { 0 }, { { .2f, .5f, 0 }, { .45f, .4f, 0 }, { .9f, .2f, 0 } }, 21, 0, 0 },
    { "eq", "EQ", "tone", { "Middle", "Middle at", "Tilt" }, { 0 }, { { .65f, .5f, .58f }, { .8f, .45f, .65f }, { .95f, .6f, .85f } }, 25, 0, 0 },
    { "pitch", "Pitch shift", "notes", { "Semitones", "Octave", "Fine" }, { S_SEMI, S_OCT, 0 }, { { .5f, .75f, .5f }, { 29.f / 48, .5f, .5f }, { 12.f / 24, 0, .62f } }, 0, 1, 0 },
    { "harmony", "Harmoniser", "notes", { "Interval", "Level", "Timing" }, { S_IVL, 0, 0 }, { { 0, .45f, .1f }, { 1.f / 6, .65f, 0 }, { .5f, .8f, .3f } }, 0, 1, 0 },
    { "echo", "Echo", "time", { "Amount", "Time", "Feedback" }, { 0, S_TIME, 0 }, { { .35f, .4f, .35f }, { .55f, .4f, .5f }, { .75f, .6f, .75f } }, 19, 0, 1 },
    { "pingpong", "Ping-pong echo", "time", { "Amount", "Time", "Feedback" }, { 0, S_TIME, 0 }, { { .4f, .2f, .4f }, { .6f, .4f, .55f }, { .8f, .6f, .75f } }, 20, 0, 1 },
    { "tape", "Tape echo", "time", { "Amount", "Time", "Feedback" }, { 0, S_TIME, 0 }, { { .4f, .4f, .4f }, { .6f, .6f, .55f }, { .8f, .6f, .85f } }, 35, 0, 1 },
    { "room", "Room reverb", "space", { "Amount", "Tone", "Pre-delay" }, { 0 }, { { .45f, .6f, .1f }, { .7f, .7f, .2f }, { 1, .85f, .4f } }, 68, 0, 1 },
    { "hall", "Hall reverb", "space", { "Amount", "Tone", "Pre-delay" }, { 0 }, { { .45f, .55f, .2f }, { .7f, .65f, .3f }, { 1, .8f, .5f } }, 70, 0, 1 },
    { "plate", "Plate reverb", "space", { "Amount", "Tone", "Pre-delay" }, { 0 }, { { .45f, .75f, 0 }, { .7f, .85f, .1f }, { 1, 1, .2f } }, 73, 0, 1 },
    { "spring", "Spring reverb", "space", { "Amount", "Decay", "Tone" }, { 0 }, { { .4f, .4f, .5f }, { .6f, .6f, .5f }, { .9f, .85f, .7f } }, 34, 0, 1 },
    { "rotary", "Rotary speaker", "modulation", { "Amount", "Speed", "Drive" }, { 0, S_SPEED, 0 }, { { .5f, 0, .1f }, { .8f, 1, .3f }, { 1, 1, .7f } }, 45, 0, 0 },
    { "stutter", "Stutter", "performance", { "Amount", "Slice", "Pattern" }, { 0, S_SLICE, S_PATTERN }, { { .6f, 1.f / 3, 0 }, { .85f, 1.f / 3, 1.f / 3 }, { 1, 0, 1 } }, 19, 0, 1 },
    { "tapestop", "Tape stop", "performance", { "Amount", "Length", "Every" }, { 0, S_STOPLEN, S_EVERY }, { { .7f, 1.f / 3, 1 }, { 1, 1.f / 3, .5f }, { 1, 2.f / 3, 0 } }, 17, 0, 1 },
    { "reverse", "Reverse swell", "performance", { "Amount", "Length", "Swell" }, { 0, S_REVLEN, 0 }, { { .45f, .5f, .3f }, { .7f, .5f, .5f }, { .9f, 1, .8f } }, 27, 0, 1 },
    { "pump", "Sidechain pump", "dynamics", { "Depth", "Release", "Follow" }, { 0, 0, S_FOLLOW }, { { .55f, .4f, 0 }, { .8f, .35f, 0 }, { 1, .25f, 1 } }, 15, 0, 0 },
};

/* the choices of the stepped settings */
static const char *const RATE_TXT[] = { "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/8 triplet", "0.5 Hz", "2 Hz", "5 Hz", "8 Hz" };
static const float RATE_V[] = { 0.125f, 0.25f, 0.5f, 1, 2, 4, 3, -0.5f, -2, -5, -8 };   /* cycles a beat; minus: Hz */
static const char *const TIME_TXT[] = { "1/16", "1/8", "dotted 1/8", "1/4", "dotted 1/4", "1/2" };
static const float TIME_V[] = { 0.25f, 0.5f, 0.75f, 1, 1.5f, 2 };     /* beats */
static const char *const SLICE_TXT[] = { "1/32", "1/16", "1/8", "1/4" };
static const float SLICE_V[] = { 0.125f, 0.25f, 0.5f, 1 };
static const char *const PATTERN_TXT[] = { "bar's last beat", "every other beat", "every beat", "every half beat" };
static const char *const STOPLEN_TXT[] = { "1/2 beat", "1 beat", "2 beats", "a bar" };
static const float STOPLEN_V[] = { 0.5f, 1, 2, 4 };
static const char *const EVERY_TXT[] = { "every bar", "every 2 bars", "every 4 bars" };
static const char *const REVLEN_TXT[] = { "1/2 beat", "1 beat", "2 beats" };
static const float REVLEN_V[] = { 0.5f, 1, 2 };
static const char *const CHAR_TXT[] = { "Overdrive", "Distortion", "Fuzz" };
static const char *const FTYPE_TXT[] = { "Low-pass", "Band-pass", "High-pass" };
static const char *const IVL_TXT[] = { "3rd up", "5th up", "octave up", "3rd and 5th", "6th up", "3rd down", "octave down" };
static const char *const FOLLOW_TXT[] = { "the kick", "the beat" };
static const char *const SPEED_TXT[] = { "slow", "fast" };

static int nsteps(int sp)
{
    switch (sp) {
    case S_RATE: return 11; case S_TIME: return 6; case S_SLICE: return 4; case S_PATTERN: return 4; case S_STOPLEN: return 4;
    case S_EVERY: return 3; case S_REVLEN: return 3; case S_CHAR: return 3; case S_FTYPE: return 3; case S_SEMI: return 25;
    case S_OCT: return 5; case S_IVL: return 7; case S_FOLLOW: return 2; case S_SPEED: return 2;
    default: return 0;
    }
}
static int stepof(float v, int n) { int k = (int)(v * (n - 1) + 0.5f); return k < 0 ? 0 : k >= n ? n - 1 : k; }
static int okt(int t) { return t > 0 && t < MD_FX_COUNT; }

const char *md_fx_key(int t) { return t >= 0 && t < MD_FX_COUNT ? FX[t].key : NULL; }
int md_fx_from_key(const char *k) { int t; if (!k) return -1; for (t = 1; t < MD_FX_COUNT; t++) if (!strcmp(FX[t].key, k)) return t; return -1; }
const char *md_fx_name(int t) { return t >= 0 && t < MD_FX_COUNT ? FX[t].name : "?"; }
const char *md_fx_kind(int t) { return t >= 0 && t < MD_FX_COUNT ? FX[t].kind : ""; }
const char *md_fx_param_name(int t, int k) { return okt(t) && k >= 0 && k < 3 ? FX[t].pn[k] : NULL; }
int md_fx_param_steps(int t, int k) { return okt(t) && k >= 0 && k < 3 ? nsteps(FX[t].sp[k]) : 0; }
int md_fx_cost(int t) { return okt(t) ? FX[t].cost : 0; }
int md_fx_on_notes(int t) { return okt(t) ? FX[t].notes : 0; }
int md_fx_tail(const MdFxChain *c) { int k; for (k = 0; k < c->n && k < MD_FX_SLOTS; k++) if (okt(c->slot[k].type) && FX[c->slot[k].type].tail) return 1; return 0; }

void md_fx_preset(int t, int which, MdFxSlot *o)
{
    memset(o, 0, sizeof *o);
    if (!okt(t)) return;
    if (which < 0) which = 0;
    if (which > 2) which = 2;
    o->type = t;
    memcpy(o->p, FX[t].pre[which], sizeof o->p);
}

void md_fx_param_text(int t, int k, float v, char *o, size_t n)
{
    int sp, st;
    if (!o || !n) return;
    o[0] = 0;
    if (!okt(t) || k < 0 || k > 2 || !FX[t].pn[k]) return;
    sp = FX[t].sp[k];
    if (sp) {
        st = stepof(v, nsteps(sp));
        switch (sp) {
        case S_RATE: snprintf(o, n, "%s", RATE_TXT[st]); return;
        case S_TIME: snprintf(o, n, "%s", TIME_TXT[st]); return;
        case S_SLICE: snprintf(o, n, "%s", SLICE_TXT[st]); return;
        case S_PATTERN: snprintf(o, n, "%s", PATTERN_TXT[st]); return;
        case S_STOPLEN: snprintf(o, n, "%s", STOPLEN_TXT[st]); return;
        case S_EVERY: snprintf(o, n, "%s", EVERY_TXT[st]); return;
        case S_REVLEN: snprintf(o, n, "%s", REVLEN_TXT[st]); return;
        case S_CHAR: snprintf(o, n, "%s", CHAR_TXT[st]); return;
        case S_FTYPE: snprintf(o, n, "%s", FTYPE_TXT[st]); return;
        case S_SEMI: snprintf(o, n, "%+d semitone%s", st - 12, st == 11 || st == 13 ? "" : "s"); return;
        case S_OCT: snprintf(o, n, "%+d octave%s", st - 2, st == 1 || st == 3 ? "" : "s"); return;
        case S_IVL: snprintf(o, n, "%s", IVL_TXT[st]); return;
        case S_FOLLOW: snprintf(o, n, "%s", FOLLOW_TXT[st]); return;
        case S_SPEED: snprintf(o, n, "%s", SPEED_TXT[st]); return;
        default: return;
        }
    }
    if (t == MD_FX_FILTER && k == 0) { float hz = 40.0f * exp2f(v * 9.0f); if (hz >= 1000) snprintf(o, n, "%.1f kHz", hz / 1000); else snprintf(o, n, "%.0f Hz", hz); return; }
    if (t == MD_FX_RING && k == 1) { snprintf(o, n, "%.0f Hz", 30.0f * exp2f(v * 6.1f)); return; }
    if (t == MD_FX_EQ && k == 0) { snprintf(o, n, "%+.0f dB", (v - 0.5f) * 24); return; }
    if (t == MD_FX_EQ && k == 1) { float hz = 200.0f * exp2f(v * 4.64f); if (hz >= 1000) snprintf(o, n, "%.1f kHz", hz / 1000); else snprintf(o, n, "%.0f Hz", hz); return; }
    if (t == MD_FX_EQ && k == 2) { snprintf(o, n, v < 0.48f ? "warmer %.0f dB" : v > 0.52f ? "brighter %.0f dB" : "flat", fabsf(v - 0.5f) * 12); return; }
    if (t == MD_FX_PITCH && k == 2) { snprintf(o, n, "%+.0f cents", (v - 0.5f) * 100); return; }
    if (t == MD_FX_WIDEN && k == 1) { snprintf(o, n, "%.0f ms", 1 + v * 24); return; }
    if (t == MD_FX_COMP && k == 2) { snprintf(o, n, "%+.0f dB", (v - 0.5f) * 12); return; }
    if (t == MD_FX_LIMIT && k == 0) { snprintf(o, n, "+%.0f dB", v * 18); return; }
    if ((t == MD_FX_ROOM || t == MD_FX_HALL || t == MD_FX_PLATE) && k == 2) { snprintf(o, n, "%.0f ms", v * 80); return; }
    if (t == MD_FX_PUMP && k == 1) { snprintf(o, n, "%.0f ms", 60 + v * 540); return; }
    if (t == MD_FX_HARMONY && k == 2) { snprintf(o, n, v < 0.02f ? "together" : "%.0f ms late", v * 40); return; }
    snprintf(o, n, "%d%%", (int)(v * 100 + 0.5f));
}

void md_fx_chain_init(MdFxChain *c) { memset(c, 0, sizeof *c); c->level = 1.0f; }
int md_fx_chain_on(const MdFxChain *c)
{
    int k;
    if (!c) return 0;
    if (c->level != 1.0f) return 1;
    for (k = 0; k < c->n && k < MD_FX_SLOTS; k++) if (okt(c->slot[k].type) && !FX[c->slot[k].type].notes) return 1;
    return 0;
}

/* ------------------------------------------------------------------ the engine's side */

int md_fx_ready(const MdEngine *e) { return e && e->fx != NULL; }

int md_fx_reserve(MdEngine *e)
{
    struct MdFxRig *r;
    size_t per = (size_t)MD_FX_BUF * 2, i, total;
    int s, k;
    if (!e) return -1;
    if (e->fx) return 0;
    if (!(r = (struct MdFxRig *)calloc(1, sizeof *r))) return -1;
    total = per * (MD_MAX_STRIPS + 1) * MD_FX_SLOTS;
    if (!(r->mem = (float *)malloc(total * sizeof(float)))) { free(r); return -1; }
    for (i = 0; i < total; i += 1024) r->mem[i] = 0.0f;   /* touched now, so the sound thread never waits for a page */
    for (s = 0; s <= MD_MAX_STRIPS; s++)
        for (k = 0; k < MD_FX_SLOTS; k++) {
            float *b = r->mem + ((size_t)s * MD_FX_SLOTS + (size_t)k) * per;
            r->st[s][k].buf[0] = b; r->st[s][k].buf[1] = b + MD_FX_BUF;
        }
    if (md_room_init(&r->rv[0], e->sr, 0.9f, 1) || md_room_init(&r->rv[1], e->sr, 3.4f, 0) || md_room_init(&r->rv[2], e->sr, 1.8f, 1)) {
        for (k = 0; k < 3; k++) free(r->rv[k].mem);
        free(r->mem); free(r);
        return -1;
    }
    r->rv[2].mod_depth = 2.0f;   /* the plate: a little drift, denser than the room */
    for (k = 0; k <= 1024; k++) r->sn[k] = sinf(2.0f * PI_F * (float)k / 1024.0f);
    r->bpm = 120; r->bar0 = 0; r->last_kick = -1000000000;
    for (k = 0; k < 8; k++) r->kick[k] = -1;
    e->fx = r;
    return 0;
}

void md_note_chain(MdEngine *e, const MdFxChain *c)
{
    int k;
    if (!c || !e->fx) { e->ctx_chain_on = 0; md_fx_chain_init(&e->ctx_chain); return; }
    md_fx_chain_init(&e->ctx_chain);
    e->ctx_chain.level = c->level;
    for (k = 0; k < c->n && k < MD_FX_SLOTS; k++) if (okt(c->slot[k].type) && !FX[c->slot[k].type].notes) e->ctx_chain.slot[e->ctx_chain.n++] = c->slot[k];
    e->ctx_chain_on = md_fx_chain_on(&e->ctx_chain);
}

void md_note_tune(MdEngine *e, float cents) { e->ctx_tune = cents == 0.0f ? 1.0f : exp2f(cents / 1200.0f); }

void md_fx_clock(MdEngine *e, double t_bar, float bpm)
{
    if (!e->fx) return;
    e->fx->bar0 = t_bar * e->sr;
    if (bpm > 20) e->fx->bpm = bpm;
}

void md_fx_limit(MdEngine *e, int slots) { if (e->fx) e->fx->limit = slots > 0 ? slots : 0; }

void md_fx_kick(MdEngine *e, double t)
{
    struct MdFxRig *r = e->fx;
    int k, w = 0;
    int64_t at = (int64_t)ceil(t * e->sr - 1e-6);
    for (k = 1; k < 8; k++) if (r->kick[k] < r->kick[w]) w = k;   /* the oldest (or a free one) */
    r->kick[w] = at;
}

/* ------------------------------------------------------------------ helpers */

static inline float lfo(const struct MdFxRig *r, float ph)   /* sin(2 pi ph), ph >= 0 (no floor: a library call on MIPS) */
{
    float x = ph * 1024.0f, f;
    int i = (int)x;
    f = x - (float)i;
    i &= 1023;
    return r->sn[i] + (r->sn[i + 1] - r->sn[i]) * f;
}
static inline float tanhp(float x)   /* tanh, near enough, and cheap */
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}
/* the sample written d samples before the newest (d >= 1, with a fraction); silence before the slot started */
static inline float dread(const MdFxSlotSt *s, int c, float d)
{
    int di = (int)d, p;
    float f = d - (float)di, a, b;
    if (di + 1 > s->fill) return 0.0f;
    p = (s->wpos - di) & BUFM;
    a = s->buf[c][p]; b = s->buf[c][(p - 1) & BUFM];
    return a + (b - a) * f;
}
static inline void dwrite(MdFxSlotSt *s, int c, float x) { s->buf[c][s->wpos] = x; }
static inline void dstep(MdFxSlotSt *s) { s->wpos = (s->wpos + 1) & BUFM; if (s->fill < MD_FX_BUF) s->fill++; }

static float beat_len(const MdEngine *e) { return (float)e->sr * 60.0f / (e->fx->bpm > 20 ? e->fx->bpm : 120); }
static double beats_at(const MdEngine *e, int64_t smp)   /* beats since the clock's bar (any sign) */
{
    return ((double)smp - e->fx->bar0) / beat_len(e);
}
/* an LFO's phase step per sample and, if it follows the tempo, its phase now (else -1: free) */
static float rate_of(const MdEngine *e, float v, float *ph_now)
{
    float r = RATE_V[stepof(v, 11)];
    if (r < 0) { *ph_now = -1; return -r / (float)e->sr; }
    {
        double b = beats_at(e, e->now) * r;
        *ph_now = (float)(b - floor(b));
    }
    return r / beat_len(e);
}
static void mixin(float *x, const float *w, float a, int n)   /* Amount: dry to wet */
{
    int i;
    if (a >= 1.0f) memcpy(x, w, sizeof(float) * (size_t)n);
    else if (a > 0.0f) for (i = 0; i < n; i++) x[i] += (w[i] - x[i]) * a;
}
/* the wet sound brought back towards the dry one's loudness (a slow follower, between lo and hi times), so an
   effect that takes the level down (a band-pass) or up (drive) is heard for what it does, not as a level change;
   lift: how much louder than the dry sound it ends up */
static void level_match(MdFxSlotSt *s, const float *L, const float *R, float *wl, float *wr, int n, float lift, float lo, float hi)
{
    float ed = 0, ew = 0, t, g0 = s->g, dg;
    int i;
    for (i = 0; i < n; i++) { ed += L[i] * L[i] + R[i] * R[i]; ew += wl[i] * wl[i] + wr[i] * wr[i]; }
    s->h[0] += (ed / n - s->h[0]) * 0.05f; s->h[1] += (ew / n - s->h[1]) * 0.05f;
    t = s->h[1] > 1e-10f && s->h[0] > 1e-10f ? lift * sqrtf(s->h[0] / s->h[1]) : g0;
    t = t < lo ? lo : t > hi ? hi : t;
    s->g += (t - g0) * 0.1f;
    dg = (s->g - g0) / n;
    for (i = 0; i < n; i++) { float g = g0 + dg * (float)(i + 1); wl[i] *= g; wr[i] *= g; }
}
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static void reset_slot(MdFxSlotSt *s, int type)
{
    float *b0 = s->buf[0], *b1 = s->buf[1];
    memset(s, 0, sizeof *s);
    s->buf[0] = b0; s->buf[1] = b1;
    s->type = type; s->g = 1.0f; s->h[0] = s->h[1] = 0; s->cnt = 0; s->mode = -1; s->seg = -1; s->at = -1;
}

/* ------------------------------------------------------------------ the effects */

static void fx_filter(MdEngine *e, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    int ty = stepof(p[2], 3), c;
    float hz = 40.0f * exp2f(clamp01(p[0]) * 9.0f), q = ty == 1 ? 0.7f + p[1] * 11.0f : -3.0f + p[1] * 24.0f;
    if (s->mode != ty) {
        static const int FT[3] = { FT_LOWPASS, FT_BANDPASS, FT_HIGHPASS };
        for (c = 0; c < 2; c++) md_filter_init(&s->f[c], FT[ty], hz, q);
        s->mode = ty; s->f[0].last_f = s->f[1].last_f = -1;
    }
    for (c = 0; c < 2; c++) {
        MdFilter *f = &s->f[c];
        if (f->q != q || f->last_f != hz) { f->q = q; md_filter_coefs(f, hz, e->sr); }
        md_filter_run(f, c ? R : L, n);
    }
}

static void fx_autowah(MdEngine *e, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float wl[MD_BLOCK], wr[MD_BLOCK], atk = 1.0f - expf(-1.0f / (0.004f * e->sr)), rel = 1.0f - expf(-1.0f / (0.15f * e->sr));
    float env = s->env, sens = 2.0f + p[1] * 30.0f, hz;
    int i, c;
    if (s->mode != 1) { for (c = 0; c < 2; c++) md_filter_init(&s->f[c], FT_BANDPASS, 300, 2); s->mode = 1; }
    for (i = 0; i < n; i++) { float a = fabsf(L[i] + R[i]) * 0.5f; env += (a - env) * (a > env ? atk : rel); wl[i] = L[i]; wr[i] = R[i]; }
    s->env = env;
    hz = 280.0f * exp2f(4.0f * clamp01(env * sens));
    for (c = 0; c < 2; c++) {
        s->f[c].q = 1.5f + p[2] * 9.0f;
        md_filter_coefs(&s->f[c], hz, e->sr);
        md_filter_run(&s->f[c], c ? wr : wl, n);
    }
    level_match(s, L, R, wl, wr, n, 1.0f, 1.0f, 16.0f);   /* the band-pass takes the level down: made up */
    mixin(L, wl, p[0], n); mixin(R, wr, p[0], n);
}

static void fx_drive(MdEngine *e, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float w[2][MD_BLOCK], g = 1.0f + p[1] * p[1] * 60.0f, out = 0.75f / (1.0f + 0.12f * log2f(g));
    int ch = stepof(p[2], 3), c, i;
    if (s->mode != 1) { for (c = 0; c < 2; c++) { md_filter_init(&s->f[c], FT_LOWPASS, 5200, 0); md_filter_coefs(&s->f[c], 5200, e->sr); } s->mode = 1; }
    for (c = 0; c < 2; c++) {
        const float *x = c ? R : L;
        float *y = w[c], dc = s->z[c][0], dx = s->z[c][1];
        for (i = 0; i < n; i++) {
            float v = x[i] * g, o;
            if (ch == 0) o = tanhp(v);
            else if (ch == 1) { v = v > 1.0f ? 1.0f : v < -1.0f ? -1.0f : v; o = 1.5f * v - 0.5f * v * v * v; }
            else { o = v > 0 ? tanhp(v * 2.0f) : tanhp(v * 0.6f) * 0.7f; o = o > 0.7f ? 0.7f : o < -0.7f ? -0.7f : o; o *= 1.35f; }
            /* the fuzz's offset taken out (a gentle low cut, all three) */
            dc = o - dx + 0.995f * dc; dx = o;
            y[i] = dc * out;
        }
        s->z[c][0] = dc; s->z[c][1] = dx;
        md_filter_run(&s->f[c], y, n);
    }
    level_match(s, L, R, w[0], w[1], n, 1.25f, 0.25f, 1.4f);   /* about 2 dB louder than it came in */
    mixin(L, w[0], p[0], n); mixin(R, w[1], p[0], n);
}

static void fx_crush(MdEngine *e, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float lv = exp2f(15.0f - p[1] * 14.0f), w[2][MD_BLOCK];
    int hold = 1 + (int)(p[2] * p[2] * 31.0f), i, cnt = s->cnt;
    (void)e;
    for (i = 0; i < n; i++) {
        if (cnt <= 0) { s->h[0] = floorf(L[i] * lv + 0.5f) / lv; s->h[1] = floorf(R[i] * lv + 0.5f) / lv; cnt = hold; }
        cnt--;
        w[0][i] = s->h[0]; w[1][i] = s->h[1];
    }
    s->cnt = cnt;
    mixin(L, w[0], p[0], n); mixin(R, w[1], p[0], n);
}

/* chorus (fb 0) and flanger: a short delay swept by a slow wobble, the right side a quarter turn on */
static void fx_sweep(MdEngine *e, struct MdFxRig *r, MdFxSlotSt *s, const float *p, float *L, float *R, int n, int flanger)
{
    float w[2][MD_BLOCK], sr = (float)e->sr;
    float rate = flanger ? 0.05f + p[1] * p[1] * 2.0f : 0.08f + p[1] * p[1] * 4.0f;
    float base = flanger ? 0.0003f * sr : 0.012f * sr, depth = flanger ? 0.004f * sr : (0.0005f + 0.006f * p[2]) * sr;
    float fb = flanger ? p[2] * 0.85f : 0.0f, inc = rate / sr;
    int i, c;
    for (i = 0; i < n; i++) {
        for (c = 0; c < 2; c++) {
            float x = c ? R[i] : L[i], d = base + depth * (0.5f + 0.5f * lfo(r, s->ph + (c ? 0.25f : 0.0f))) + 1.0f;
            float y = dread(s, c, d);
            dwrite(s, c, x + fb * y);
            w[c][i] = y;
        }
        dstep(s);
        s->ph += inc; if (s->ph >= 1.0f) s->ph -= 1.0f;
    }
    mixin(L, w[0], p[0], n); mixin(R, w[1], p[0], n);
}

static void fx_phaser(MdEngine *e, struct MdFxRig *r, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float w[2][MD_BLOCK], rate = 0.05f + p[1] * p[1] * 4.0f, fb = p[2] * 0.8f;
    int i, c, k;
    for (c = 0; c < 2; c++) {
        float ph0 = s->ph + (c ? 0.12f : 0.0f), ph1 = ph0 + rate * n / (float)e->sr, a0, a1, da, a, last = s->h[c];
        float f0 = 220.0f * exp2f(3.6f * (0.5f + 0.5f * lfo(r, ph0))), f1 = 220.0f * exp2f(3.6f * (0.5f + 0.5f * lfo(r, ph1)));
        float t0 = tanf(PI_F * f0 / e->sr), t1 = tanf(PI_F * f1 / e->sr);
        const float *x = c ? R : L;
        float *z = s->z[c];
        a0 = (t0 - 1.0f) / (t0 + 1.0f); a1 = (t1 - 1.0f) / (t1 + 1.0f); da = (a1 - a0) / n; a = a0;
        for (i = 0; i < n; i++) {
            float v = x[i] + fb * last;
            for (k = 0; k < 4; k++) { float y = a * v + z[k]; z[k] = v - a * y; v = y; }
            last = v;
            w[c][i] = 0.5f * (x[i] + v);
            a += da;
        }
        s->h[c] = last;
    }
    s->ph += rate * n / (float)e->sr; s->ph -= floorf(s->ph);
    mixin(L, w[0], p[0], n); mixin(R, w[1], p[0], n);
}

/* tremolo (pan 0) and auto-pan: a wobble from sine to square, at a rate that follows the tempo or a free one */
static void fx_wobble(MdEngine *e, struct MdFxRig *r, MdFxSlotSt *s, const float *p, float *L, float *R, int n, int pan)
{
    float now, inc = rate_of(e, p[1], &now), sh = 1.0f + p[2] * p[2] * 30.0f, d = p[0];
    int i;
    if (now >= 0) s->ph = now;
    for (i = 0; i < n; i++) {
        float v = lfo(r, s->ph) * sh;
        v = v > 1.0f ? 1.0f : v < -1.0f ? -1.0f : v;
        if (pan) {
            float q = (d * v + 1.0f) * 0.125f;   /* the pan's angle, in turns */
            L[i] *= lfo(r, 0.25f + q) * 1.41421356f; R[i] *= lfo(r, q) * 1.41421356f;
        } else {
            float g = 1.0f - d * (0.5f - 0.5f * v);
            L[i] *= g; R[i] *= g;
        }
        s->ph += inc; if (s->ph >= 1.0f) s->ph -= 1.0f;
    }
}

static void fx_vibrato(MdEngine *e, struct MdFxRig *r, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float now, inc = rate_of(e, p[1], &now), sr = (float)e->sr, hz = inc * sr;
    float a = (p[0] * 60.0f * 0.000577623f) / (2.0f * PI_F * (hz > 0.1f ? hz : 0.1f)) * sr, base = 0.004f * sr;
    int i, c;
    if (a > 0.0035f * sr) a = 0.0035f * sr;
    if (now >= 0) s->ph = now;
    for (i = 0; i < n; i++) {
        float d = base + a * lfo(r, s->ph) + 1.0f;
        for (c = 0; c < 2; c++) { float x = c ? R[i] : L[i]; dwrite(s, c, x); if (c) R[i] = dread(s, 1, d); else L[i] = dread(s, 0, d); }
        dstep(s);
        s->ph += inc; if (s->ph >= 1.0f) s->ph -= 1.0f;
    }
}

static void fx_ring(MdEngine *e, struct MdFxRig *r, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float hz = 30.0f * exp2f(p[1] * 6.1f), a = p[0];
    int i;
    hz *= 1.0f + p[2] * 0.5f * lfo(r, s->ph2);
    s->ph2 += 0.4f * n / (float)e->sr; s->ph2 -= floorf(s->ph2);
    for (i = 0; i < n; i++) {
        float m = lfo(r, s->ph);
        L[i] += (L[i] * m - L[i]) * a; R[i] += (R[i] * m - R[i]) * a;
        s->ph += hz / (float)e->sr; if (s->ph >= 1.0f) s->ph -= 1.0f;
    }
}

/* the widener keeps the mono sum as it was: what it adds to one side it takes from the other */
static void fx_widen(MdEngine *e, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float d = (0.001f + p[1] * 0.024f) * e->sr, k = p[0] * 0.7f, sw = 1.0f + p[0];
    int i;
    for (i = 0; i < n; i++) {
        float m = (L[i] + R[i]) * 0.5f, sd = (L[i] - R[i]) * 0.5f * sw, dm;
        dwrite(s, 0, m);
        dm = dread(s, 0, d);
        dstep(s);
        sd += (m - dm) * k;
        L[i] = m + sd; R[i] = m - sd;
    }
}

static void fx_comp(MdEngine *e, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float thr = -6.0f - p[0] * 30.0f, ratio = 2.0f + p[0] * 6.0f, sr = (float)e->sr;
    float atk = 1.0f - expf(-1.0f / ((0.03f - 0.029f * p[1]) * sr)), rel = 1.0f - expf(-1.0f / ((0.3f - 0.26f * p[1]) * sr));
    float mk = -thr * (1.0f - 1.0f / ratio) * 0.45f + (p[2] - 0.5f) * 12.0f, env = s->env, g = s->g;
    int i, j;
    for (i = 0; i < n; i += 16) {
        float tg, db, dg;
        for (j = i; j < i + 16 && j < n; j++) { float a = fmaxf(fabsf(L[j]), fabsf(R[j])); env += (a - env) * (a > env ? atk : rel); }
        db = env > 1e-6f ? 20.0f * log10f(env) : -120.0f;
        tg = db > thr ? (thr - db) * (1.0f - 1.0f / ratio) : 0.0f;
        tg = powf(10.0f, (tg + mk) / 20.0f);
        dg = (tg - g) / 16.0f;
        for (j = i; j < i + 16 && j < n; j++) { g += dg; L[j] *= g; R[j] *= g; }
    }
    s->env = env; s->g = g;
}

static void fx_gate(MdEngine *e, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float thr = powf(10.0f, (-66.0f + p[0] * 50.0f) / 20.0f), floor_g = powf(10.0f, -60.0f * p[2] / 20.0f), sr = (float)e->sr;
    float ea = 1.0f - expf(-1.0f / (0.002f * sr)), er = 1.0f - expf(-1.0f / (0.05f * sr));
    float ga = 1.0f - expf(-1.0f / (0.001f * sr)), gr = 1.0f - expf(-1.0f / ((0.01f + p[1] * 0.39f) * sr));
    float env = s->env, g = s->g;
    int i;
    for (i = 0; i < n; i++) {
        float a = fmaxf(fabsf(L[i]), fabsf(R[i])), t;
        env += (a - env) * (a > env ? ea : er);
        t = env > thr ? 1.0f : floor_g;
        g += (t - g) * (t > g ? ga : gr);
        L[i] *= g; R[i] *= g;
    }
    s->env = env; s->g = g;
}

static void fx_limit(MdEngine *e, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float in = powf(10.0f, p[0] * 18.0f / 20.0f), ceil_ = 0.89f, rel = 1.0f - expf(-1.0f / ((0.02f + p[1] * 0.38f) * e->sr)), g = s->g;
    int i;
    for (i = 0; i < n; i++) {
        float l = L[i] * in, r = R[i] * in, a = fmaxf(fabsf(l), fabsf(r));
        if (a * g > ceil_) g = ceil_ / a; else g += (1.0f - g) * rel;
        L[i] = l * g; R[i] = r * g;
    }
    s->g = g;
}

static void fx_eq(MdEngine *e, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float mid = (p[0] - 0.5f) * 24.0f, hz = 200.0f * exp2f(clamp01(p[1]) * 4.64f), tilt = (p[2] - 0.5f) * 12.0f;
    int c;
    if (s->mode != 1) {
        for (c = 0; c < 2; c++) {
            md_filter_init(&s->f[c], FT_PEAKING, hz, 1.0f); md_filter_init(&s->f2[c], FT_LOWSHELF, 250, 1.0f); md_filter_init(&s->f3[c], FT_HIGHSHELF, 3000, 1.0f);
            md_filter_coefs(&s->f2[c], 250, e->sr); md_filter_coefs(&s->f3[c], 3000, e->sr);
        }
        s->mode = 1;
    }
    for (c = 0; c < 2; c++) {
        float *x = c ? R : L;
        if (s->f[c].gain_db != mid || s->f[c].last_f != hz) { s->f[c].gain_db = mid; md_filter_coefs(&s->f[c], hz, e->sr); }
        if (s->f2[c].gain_db != -tilt * 0.5f) { s->f2[c].gain_db = -tilt * 0.5f; md_filter_coefs(&s->f2[c], 250, e->sr); }
        if (s->f3[c].gain_db != tilt * 0.5f) { s->f3[c].gain_db = tilt * 0.5f; md_filter_coefs(&s->f3[c], 3000, e->sr); }
        if (fabsf(mid) > 0.05f) md_filter_run(&s->f[c], x, n);
        if (fabsf(tilt) > 0.05f) { md_filter_run(&s->f2[c], x, n); md_filter_run(&s->f3[c], x, n); }
    }
}

/* echoes: straight (each side its own), ping-pong (from one side to the other) and tape (wavering, darker each time
   round, a little saturated). The dry sound stays; Amount is how much echo joins it. */
static void fx_echo(MdEngine *e, struct MdFxRig *r, MdFxSlotSt *s, const float *p, float *L, float *R, int n, int kind)
{
    float d = TIME_V[stepof(p[1], 6)] * beat_len(e), fb = p[2] * 0.9f, a = p[0];
    float lpc = 1.0f - expf(-2.0f * PI_F * 2600.0f / e->sr);
    int i;
    if (d > MD_FX_BUF - 8) d = MD_FX_BUF - 8;
    if (d < 2) d = 2;
    for (i = 0; i < n; i++) {
        float xl = L[i], xr = R[i], yl, yr;
        if (kind == 0) {
            yl = dread(s, 0, d); yr = dread(s, 1, d);
            dwrite(s, 0, xl + fb * yl); dwrite(s, 1, xr + fb * yr);
        } else if (kind == 1) {
            yl = dread(s, 0, d); yr = dread(s, 1, d);
            dwrite(s, 0, (xl + xr) * 0.5f + fb * yr); dwrite(s, 1, fb * yl);
        } else {
            float wv = 1.0f + 0.003f * lfo(r, s->ph) + 0.0008f * lfo(r, s->ph2), m;
            yl = dread(s, 0, d * wv);
            m = s->h[0] += (yl - s->h[0]) * lpc;   /* darker each time round */
            dwrite(s, 0, tanhp((xl + xr) * 0.5f + fb * m * 1.05f));
            yr = dread(s, 0, d * wv + 0.0007f * e->sr);
            s->ph += 0.55f / e->sr; if (s->ph >= 1.0f) s->ph -= 1.0f;
            s->ph2 += 6.3f / e->sr; if (s->ph2 >= 1.0f) s->ph2 -= 1.0f;
        }
        dstep(s);
        L[i] = xl + yl * a; R[i] = xr + yr * a;
    }
}

/* the shared reverbs: the slot sends its sound (through a tone control and a pre-delay) and passes it on as it was */
static void fx_send(MdEngine *e, struct MdFxRig *r, MdFxSlotSt *s, const float *p, const float *L, const float *R, int n, int k)
{
    float lpc = 1.0f - expf(-2.0f * PI_F * (1500.0f * exp2f(p[1] * 3.4f)) / e->sr), pre = p[2] * 0.08f * e->sr, a = p[0];
    float *vl = r->vin[k][0], *vr = r->vin[k][1];
    int i;
    if (!r->vtouched[k]) { memset(vl, 0, sizeof(float) * MD_BLOCK); memset(vr, 0, sizeof(float) * MD_BLOCK); r->vtouched[k] = 1; }
    for (i = 0; i < n; i++) {
        float l, rr;
        s->h[0] += (L[i] - s->h[0]) * lpc; s->h[1] += (R[i] - s->h[1]) * lpc;
        if (pre >= 1.0f) { dwrite(s, 0, s->h[0]); dwrite(s, 1, s->h[1]); l = dread(s, 0, pre); rr = dread(s, 1, pre); dstep(s); }
        else { l = s->h[0]; rr = s->h[1]; }
        vl[i] += l * a; vr[i] += rr * a;
    }
}

int md_fx_rooms(MdEngine *e, float *L, float *R, int n)
{
    struct MdFxRig *r = e->fx;
    int k, any = 0;
    for (k = 0; k < 3; k++) {
        if (!r->vtouched[k] && r->rv[k].idle) continue;
        md_room_block(&r->rv[k], r->vin[k][0], r->vin[k][1], r->vtouched[k], L, R, n);
        r->vtouched[k] = 0;
        any = 1;
    }
    return any;
}

static void fx_spring(MdEngine *e, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float fb = 0.5f + p[1] * 0.42f, lpc = 1.0f - expf(-2.0f * PI_F * (1800.0f + p[2] * 5000.0f) / e->sr), a = p[0];
    float dl = 0.037f * e->sr, dr = 0.0413f * e->sr;
    int i, c, k;
    for (i = 0; i < n; i++) {
        float y[2];
        y[0] = dread(s, 0, dl); y[1] = dread(s, 1, dr);
        for (c = 0; c < 2; c++) {
            float *z = s->z[c], v;
            s->h[c] += (y[c] - s->h[c]) * lpc;
            v = (c ? R[i] : L[i]) * 0.6f + fb * s->h[c];
            for (k = 0; k < 6; k++) { float o = -0.62f * v + z[k]; z[k] = v + 0.62f * o; v = o; }   /* the spring's chirp */
            dwrite(s, c, v);
        }
        dstep(s);
        L[i] += y[0] * a; R[i] += y[1] * a;
    }
}

static void fx_rotary(MdEngine *e, struct MdFxRig *r, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float w[2][MD_BLOCK], target = stepof(p[1], 2) ? 6.6f : 0.8f, sr = (float)e->sr, lpc = 1.0f - expf(-2.0f * PI_F * 800.0f / sr);
    float pre = 1.0f + p[2] * 6.0f, post = 1.0f / (1.0f + p[2] * 1.5f);
    int i;
    if (s->sp <= 0.0f) s->sp = target;
    s->sp += (target - s->sp) * (1.0f - expf(-(float)n / (0.9f * sr)));   /* the motors take a moment to change speed */
    for (i = 0; i < n; i++) {
        float x = tanhp((L[i] + R[i]) * 0.5f * pre) * post, lo, hi, hd, sh = lfo(r, s->ph), ch = lfo(r, s->ph + 0.25f), sd = lfo(r, s->ph2);
        s->h[0] += (x - s->h[0]) * lpc; lo = s->h[0]; hi = x - lo;
        dwrite(s, 0, hi);
        hd = dread(s, 0, (0.0012f + 0.0005f * ch) * sr + 1.0f) * (1.0f - 0.3f * (0.5f - 0.5f * ch));
        dstep(s);
        w[0][i] = hd * (1.0f + 0.6f * sh) * 0.7f + lo * (1.0f + 0.25f * sd) * 0.7f;
        w[1][i] = hd * (1.0f - 0.6f * sh) * 0.7f + lo * (1.0f - 0.25f * sd) * 0.7f;
        s->ph += s->sp / sr; if (s->ph >= 1.0f) s->ph -= 1.0f;
        s->ph2 += s->sp * 0.86f / sr; if (s->ph2 >= 1.0f) s->ph2 -= 1.0f;
    }
    mixin(L, w[0], p[0], n); mixin(R, w[1], p[0], n);
}

/* stutter: on the chosen beats, the beat's first slice over and over (it starts as the live sound, so nothing jumps) */
static void fx_stutter(MdEngine *e, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float bl = beat_len(e), sl = SLICE_V[stepof(p[1], 4)] * bl, w[2][MD_BLOCK];
    int pat = stepof(p[2], 4), i, S, c, beat;
    double unit = pat == 3 ? 0.5 : 1.0, b0 = beats_at(e, e->now), db = 1.0 / bl, u0 = b0 / unit, fr;
    long idx = (long)floor(u0);
    if (sl > MD_FX_BUF / 2) sl = MD_FX_BUF / 2;
    S = (int)sl; if (S < 32) S = 32;
    fr = u0 - (double)idx;   /* where in the unit (a beat, or half of one) this block starts; counted on, not worked out */
    for (i = 0; i < n; i++) {
        if (idx != s->seg) {
            long bi = pat == 3 ? idx >> 1 : idx;
            beat = (int)(((bi % 4) + 4) % 4);
            s->seg = (int)idx; s->cnt = 0;
            s->mode = pat == 0 ? beat == 3 : pat == 1 ? (beat & 1) : 1;
        }
        for (c = 0; c < 2; c++) dwrite(s, c, c ? R[i] : L[i]);
        dstep(s);
        if (s->mode && s->cnt >= S) {
            int k = s->cnt % S, back = s->cnt - k;   /* the slice's sample k, written back samples before now's */
            float g = k < 64 ? k / 64.0f : S - k < 64 ? (S - k) / 64.0f : 1.0f;
            for (c = 0; c < 2; c++) w[c][i] = dread(s, c, (float)back + 1.0f) * g;
        } else { w[0][i] = L[i]; w[1][i] = R[i]; }
        s->cnt++;
        fr += db / unit;
        if (fr >= 1.0) { fr -= 1.0; idx++; }
    }
    mixin(L, w[0], p[0], n); mixin(R, w[1], p[0], n);
}

/* tape stop: over the last beats of every 1, 2 or 4 bars the tape slows to a stop, then it's back on the bar */
static void fx_tapestop(MdEngine *e, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    static const int EV[3] = { 1, 2, 4 };
    float bl = beat_len(e), len = STOPLEN_V[stepof(p[1], 4)], w[2][MD_BLOCK];
    int every = EV[stepof(p[2], 3)], i, c;
    double b0 = beats_at(e, e->now), db = 1.0 / bl, group = 4.0 * every, gp;
    if (len * bl > 1.4f * e->sr) len = 1.4f * e->sr / bl;   /* so it never falls more than the delay line behind */
    gp = b0 - floor(b0 / group) * group;
    for (i = 0; i < n; i++) {
        double u = (gp - (group - len)) / len;
        for (c = 0; c < 2; c++) dwrite(s, c, c ? R[i] : L[i]);
        dstep(s);
        if (u >= 0 && u < 1) {
            float sp = (float)((1 - u) * (1 - u)), g = u > 0.85 ? (float)((1 - u) / 0.15) : 1.0f;
            if (!s->mode) { s->mode = 1; s->rd = 1.0f; }
            s->rd += 1.0f - sp;   /* how far behind the tape is now */
            for (c = 0; c < 2; c++) w[c][i] = dread(s, c, s->rd) * g;
        } else { s->mode = 0; w[0][i] = L[i]; w[1][i] = R[i]; }
        gp += db; if (gp >= group) gp -= group;
    }
    mixin(L, w[0], p[0], n); mixin(R, w[1], p[0], n);
}

/* reverse swell: each length of music played backwards during the next, rising from nothing */
static void fx_reverse(MdEngine *e, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float bl = beat_len(e), len = REVLEN_V[stepof(p[1], 3)], w[2][MD_BLOCK], sw = 1.0f + p[2] * 3.0f, S, k, g = 0, dg = 0;
    int i, c;
    double b0 = beats_at(e, e->now);
    if (len * bl > (MD_FX_BUF - 64) / 2) len = (MD_FX_BUF - 64) / 2 / bl;
    S = len * bl;
    k = (float)((b0 / len - floor(b0 / len)) * S);   /* where in the length this block starts; counted on from here */
    for (i = 0, c = 0; i < n; i++) {
        if (--c < 0) {   /* the swell's curve, worked out every 16 samples (and at each new length), drawn straight between */
            float u0 = k / S, u1 = (k + 16) / S, g1;
            if (u1 > 1) u1 = 1;
            g = powf(u0, sw) * (u0 > 0.97f ? (1.0f - u0) / 0.03f : 1.0f);
            g1 = powf(u1, sw) * (u1 > 0.97f ? (1.0f - u1) / 0.03f : 1.0f);
            dg = k + 16 < S ? (g1 - g) / 16.0f : 0.0f;
            c = 15;
        }
        dwrite(s, 0, L[i]); dwrite(s, 1, R[i]);
        dstep(s);
        w[0][i] = dread(s, 0, 2.0f * k + 1.0f) * g; w[1][i] = dread(s, 1, 2.0f * k + 1.0f) * g;
        g += dg;
        k += 1.0f;
        if (k >= S) { k -= S; c = 0; }
    }
    mixin(L, w[0], p[0], n); mixin(R, w[1], p[0], n);
}

/* the pump: the part ducks on each kick (or each beat), and swells back */
static void fx_pump(MdEngine *e, struct MdFxRig *r, MdFxSlotSt *s, const float *p, float *L, float *R, int n)
{
    float bl = beat_len(e), rel = expf(-1.0f / ((0.06f + p[1] * 0.54f) * e->sr)), atk = 0.004f * e->sr, d = p[0];
    int beat = stepof(p[2], 2), i, k;
    double b0 = beats_at(e, e->now), db = 1.0 / bl, fr;
    long bi = (long)floor(b0);
    fr = b0 - (double)bi;
    if (!beat && e->now - r->last_kick > (int64_t)(bl * 2)) {   /* no kick lately: the beat */
        int64_t soon = -1;
        for (k = 0; k < 8; k++) if (r->kick[k] >= e->now && r->kick[k] < e->now + n) soon = r->kick[k];
        if (soon < 0) beat = 1;
    }
    for (i = 0; i < n; i++) {
        int64_t t = e->now + i;
        int hit = 0;
        if (beat) { if (bi != s->seg) { hit = 1; s->seg = (int)bi; } }
        else for (k = 0; k < 8; k++) if (r->kick[k] == t) hit = 1;
        if (hit) { s->cnt = (int)atk; s->at = t; }
        if (s->cnt > 0) { s->env += (1.0f - s->env) / (float)s->cnt; s->cnt--; }
        else s->env *= rel;
        {
            float g = 1.0f - d * s->env;
            L[i] *= g; R[i] *= g;
        }
        fr += db; if (fr >= 1.0) { fr -= 1.0; bi++; }
    }
    for (k = 0; k < 8; k++) if (r->kick[k] >= e->now && r->kick[k] < e->now + n) { if (r->kick[k] > r->last_kick) r->last_kick = r->kick[k]; }
}

static void run_slot(MdEngine *e, struct MdFxRig *r, MdFxSlotSt *s, const MdFxSlot *sl, float *L, float *R, int n)
{
    const float *p = sl->p;
    switch (sl->type) {
    case MD_FX_FILTER: fx_filter(e, s, p, L, R, n); break;
    case MD_FX_AUTOWAH: fx_autowah(e, s, p, L, R, n); break;
    case MD_FX_DRIVE: fx_drive(e, s, p, L, R, n); break;
    case MD_FX_CRUSH: fx_crush(e, s, p, L, R, n); break;
    case MD_FX_CHORUS: fx_sweep(e, r, s, p, L, R, n, 0); break;
    case MD_FX_FLANGER: fx_sweep(e, r, s, p, L, R, n, 1); break;
    case MD_FX_PHASER: fx_phaser(e, r, s, p, L, R, n); break;
    case MD_FX_TREMOLO: fx_wobble(e, r, s, p, L, R, n, 0); break;
    case MD_FX_AUTOPAN: fx_wobble(e, r, s, p, L, R, n, 1); break;
    case MD_FX_VIBRATO: fx_vibrato(e, r, s, p, L, R, n); break;
    case MD_FX_RING: fx_ring(e, r, s, p, L, R, n); break;
    case MD_FX_WIDEN: fx_widen(e, s, p, L, R, n); break;
    case MD_FX_COMP: fx_comp(e, s, p, L, R, n); break;
    case MD_FX_GATE: fx_gate(e, s, p, L, R, n); break;
    case MD_FX_LIMIT: fx_limit(e, s, p, L, R, n); break;
    case MD_FX_EQ: fx_eq(e, s, p, L, R, n); break;
    case MD_FX_ECHO: fx_echo(e, r, s, p, L, R, n, 0); break;
    case MD_FX_PINGPONG: fx_echo(e, r, s, p, L, R, n, 1); break;
    case MD_FX_TAPE: fx_echo(e, r, s, p, L, R, n, 2); break;
    case MD_FX_ROOM: fx_send(e, r, s, p, L, R, n, 0); break;
    case MD_FX_HALL: fx_send(e, r, s, p, L, R, n, 1); break;
    case MD_FX_PLATE: fx_send(e, r, s, p, L, R, n, 2); break;
    case MD_FX_SPRING: fx_spring(e, s, p, L, R, n); break;
    case MD_FX_ROTARY: fx_rotary(e, r, s, p, L, R, n); break;
    case MD_FX_STUTTER: fx_stutter(e, s, p, L, R, n); break;
    case MD_FX_TAPESTOP: fx_tapestop(e, s, p, L, R, n); break;
    case MD_FX_REVERSE: fx_reverse(e, s, p, L, R, n); break;
    case MD_FX_PUMP: fx_pump(e, r, s, p, L, R, n); break;
    default: break;
    }
}

static void run_chain(MdEngine *e, MdFxSlotSt *st, const MdFxChain *c, int reset, float *L, float *R, int n, int counted)
{
    struct MdFxRig *r = e->fx;
    int k;
    for (k = 0; k < c->n && k < MD_FX_SLOTS; k++) {
        const MdFxSlot *sl = &c->slot[k];
        if (!okt(sl->type) || FX[sl->type].notes) continue;
        if (reset || st[k].type != sl->type) reset_slot(&st[k], sl->type);
        if (counted) {
            if (r->limit && r->live >= r->limit) { e->stats.fx_skipped++; continue; }   /* past the limit: passed through */
            r->live++;
        }
        run_slot(e, r, &st[k], sl, L, R, n);
    }
}

void md_fx_strip(MdEngine *e, int strip, MdStrip *s, int n)
{
    run_chain(e, e->fx->st[strip], &s->fxc, s->fx_reset, s->L, s->R, n, 1);
    s->fx_reset = 0;
}

void md_fx_test(MdEngine *e, const MdFxChain *c, float *L, float *R, int frames)
{
    struct MdFxRig *r = e->fx;
    int reset = 0;
    if (!r) return;
    if (!c) { int k; for (k = 0; k < MD_FX_SLOTS; k++) r->st[MD_MAX_STRIPS][k].type = -1; return; }
    while (frames > 0) {
        int m = frames < MD_BLOCK ? frames : MD_BLOCK;
        run_chain(e, r->st[MD_MAX_STRIPS], c, reset, L, R, m, 0);
        if (r->vtouched[0] || r->vtouched[1] || r->vtouched[2] || !r->rv[0].idle || !r->rv[1].idle || !r->rv[2].idle) md_fx_rooms(e, L, R, m);
        reset = 0;
        L += m; R += m; frames -= m;
        e->now += m;   /* (the engine isn't rendering: its clock moves for the effects that follow the tempo) */
    }
}
