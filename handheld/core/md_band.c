/* md_band.c: see md_band.h. The web app's composer (js/02-composer.js: chordAt, newMotif, mutate, the voices,
 * playVoice, playStep, barTick), band brain (js/03-brain.js: humanT, humanV, layersAt, conductBar, playFill, stopTime)
 * and recording (rec and catchBars in js/05-capture.js), line by line. Math.random is this file's own random numbers. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "md_band.h"
#include "md_internal.h"

#define NLANE 8          /* drums, bass, pad, arp, guitar, lead, rise, acoustic: MdLayer's first eight */
#define CAP_N 16384      /* notes kept (the web app keeps 18000 to 24000) */
#define MAXM 12          /* notes in a motif */
#define PAD_TAG 0x4D420000   /* the pad chord's notes, for md_release_tag (far from the Chords screen's own tags) */

enum { K_KICK, K_SNARE, K_HAT, K_CRASH, K_TOM, K_BASS, K_PAD, K_ARP, K_STRUM, K_PC, K_PLUCK, K_MEL, K_N };
static const char *const KIND_NAME[K_N] = { "kick", "snare", "hat", "crash", "tom", "bass", "pad", "arp", "strum", "pc", "pluck", "mel" };
static const char *const LANE_NAME[NLANE] = { "drums", "bass", "pad", "arp", "guitar", "lead", "rise", "acoustic" };
enum { FILL_NONE, FILL_ROLL, FILL_TOMS, FILL_KICKSNARE, FILL_PICKUP, FILL_STOP, FILL_DROP };

static const int MODES[6][7] = {
    { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 1, 3, 5, 7, 8, 10 },
    { 0, 2, 3, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 11 } };
static const int HARM[7] = { 0, 2, 3, 5, 7, 8, 11 };
static const char *const NOTE[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
/* PROGS: chord loops in scale degrees; 100 + d is '<d>H', the major chord borrowed from harmonic minor */
#define NPROG 7
static const int PROGS[NPROG][8] = {
    { 0, 0, 6, 6, 5, 0, 3, 104 }, { 0, 0, 5, 5, 2, 2, 6, 6 }, { 0, 6, 5, 6, 0, 6, 5, 104 }, { 5, 5, 6, 6, 0, 0, 0, 0 },
    { 0, 0, 3, 3, 5, 5, 104, 104 }, { 0, 5, 3, 6, 0, 5, 3, 6 }, { 3, 3, 0, 0, 5, 5, 6, 6 } };
static const int RHY[6][MAXM][2] = {
    { { 0, 4 }, { 4, 2 }, { 6, 2 }, { 8, 6 }, { 14, 2 }, { 16, 4 }, { 20, 4 }, { 24, 8 }, { -1 } },
    { { 0, 6 }, { 6, 2 }, { 8, 4 }, { 12, 4 }, { 16, 6 }, { 22, 2 }, { 24, 8 }, { -1 } },
    { { 0, 2 }, { 2, 2 }, { 4, 4 }, { 8, 2 }, { 10, 2 }, { 12, 4 }, { 16, 8 }, { 24, 4 }, { 28, 4 }, { -1 } },
    { { 0, 8 }, { 8, 4 }, { 12, 4 }, { 16, 12 }, { 28, 4 }, { -1 } },
    { { 0, 3 }, { 3, 3 }, { 6, 2 }, { 8, 8 }, { 16, 3 }, { 19, 3 }, { 22, 2 }, { 24, 8 }, { -1 } },
    { { 2, 2 }, { 4, 4 }, { 8, 4 }, { 12, 2 }, { 14, 2 }, { 16, 8 }, { 26, 6 }, { -1 } } };
static const float MIX_DEFAULT[NLANE] = { 0.8f, 0.75f, 0.5f, 0.35f, 0.55f, 0.7f, 0.7f, 0.7f };

typedef struct { int s, len, anchor, move; float w; } MNote;   /* w: the note's weight in the phrase (an accent above 1, a lighter note below) */
typedef struct { MNote n[MAXM]; int nn; } Motif;
typedef struct {
    Motif motif, var_b, var_c; int has_b, has_c;
    int inst; float level; int age, deg, oct; float fade;
    int seq, cad_done, has_cad;
    Motif cb; int cb_on, recalled;   /* memory: an earlier melody, changed, in this phrase's third quarter; a voice made from one */
} Voice;
typedef struct { int abs; unsigned char lane, kind, flags, nivs; short m; float d, v, lvl; signed char ivs[5]; unsigned char inst; } Cap;
enum { CF_OPEN = 1, CF_MUTE = 2, CF_UNDER = 4, CF_INST = 8, CF_HASOPEN = 16, CF_PLUCK = 32 };
typedef struct { int deg, harm; int tones[3]; int sc[7]; } Chord;   /* sc: the scale the melodies use over it */
typedef struct { int root, third, fifth, sev; } FChord;   /* a chord to follow: root 0-11 (C = 0), intervals; sev -1 none */

struct MdBand {
    MdBandSet set;
    uint32_t rng;
    MdEngine *e; double cur_t; int step, bar;      /* the step being played (state.step, state.bar) */
    /* state */
    int prog_idx;
    float intensity, filter, arr_i, dyn;
    int has_arr;
    int acoustic, acoustic_next, last_was_acoustic;
    int crash_next, kick_now;
    int fill, fill_from;
    int hold[5];                                   /* drums, bass, mel, guitar, arp: held back until this bar */
    struct { int k, bar; } fades[5]; int nfades;
    double lay_fade_t[NLANE], lay_fade_d[NLANE];   /* a part fading in (fadeLayer) */
    int lead_last_abs, has_lead_last, lead_notes_bar, lead_breath;
    int inst_turn;
    int dm_on;                                     /* the drum machine is playing: it takes over the drums */
    int orn_bar, orn_n, hat_trip;                  /* the lead's ornaments this bar; the hats' triplet (the bar it falls in, +1) */
    Voice lead, rise, out; int has_out;
    char chord_name[8];
    const char *msg; unsigned msgs;
    Cap *cap; int ncap, cap_head;                  /* a ring of the notes played (CAP.ev) */
    /* Build 6.3 */
    MdBandSet pl;                                  /* what the band plays with: set, with the style blended in */
    int bl_pick, bl_groove; float bl_w;            /* the blend: the patterns taking the style's (1 guitar, 2 bass), its groove, how much */
    FChord jr[8]; int jam_on, jam_start, jam_last; /* your chords, a bar each, from jam_start to jam_last */
    unsigned pad_sig; int pad_tag;                 /* the chord the pad chord was struck for; its notes' tag (two, in turn) */
    FChord pads_ch; int pads_bar, pads_ok;         /* the pads' chord for pads_bar */
    int sub_bar, sub_e;                            /* surprise: another chord for one bar */
    Motif bank[4]; int nbank, bank_head;           /* memory: the melodies that have led */
};

/* ---------------------------------------------------------------- helpers */
static float rnd01(MdBand *b)
{
    uint32_t x = b->rng ? b->rng : 0x2545F491u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    b->rng = x;
    return (x >> 8) * (1.0f / 16777216.0f);
}
static float rndr(MdBand *b, float a, float c) { return a + rnd01(b) * (c - a); }
static int pick_n(MdBand *b, int n) { int i = (int)(rnd01(b) * n); return i < n ? i : n - 1; }
static float clampf(float v, float a, float c) { return v < a ? a : v > c ? c : v; }
static int clampi(int v, int a, int c) { return v < a ? a : v > c ? c : v; }
static int fdiv(int a, int n) { return a >= 0 ? a / n : -((-a + n - 1) / n); }   /* Math.floor(a / n) */
static int fmod7(int i) { return ((i % 7) + 7) % 7; }
static int in_list(const int *l, int n, int x) { int i; for (i = 0; i < n; i++) if (l[i] == x) return 1; return 0; }
static void flash(MdBand *b, const char *m) { b->msg = m; b->msgs++; }
static int abs_step(const MdBand *b) { return b->bar * 16 + (b->step % 16); }
static int key_down(const MdBand *b) { return b->pl.key > 6 ? -12 : 0; }
/* surprise as a factor on how much the motifs change: 1 at 0.35 (as before Build 6.3), 0.2 at none, 2.5 at the most */
static float sfac(const MdBand *b) { return 0.2f + 2.3f * clampf(b->pl.surprise, 0, 1); }

const char *const md_automix_keys[MD_AUTOMIX_COUNT] = { "balanced", "lead", "heavy", "club", "wide", "warm", "game", "faders" };
const char *const md_band_style_keys[MD_BSTYLE_COUNT] = { "rock", "metal", "funk", "bossa", "country", "blues", "ambient", "electro" };
const char *const md_band_style_names[MD_BSTYLE_COUNT] = { "Rock", "Metal", "Funk", "Bossa nova", "Country", "Blues", "Ambient", "Electro" };
const char *const md_band_follow_keys[MD_FOLLOW_COUNT] = { "off", "chords", "pads" };
/* the styles: their groove, swing, feel, fills, rhythm guitar and bass patterns */
typedef struct { int groove; float swing, human, fills; int rhythm, bass; } StyleDef;
static const StyleDef STY[MD_BSTYLE_COUNT] = {
    { MD_GROOVE_STRAIGHT, 0.04f, 0.5f, 0.6f, MD_RHY_CHUG, MD_BSTY_PULSE },
    { MD_GROOVE_PUSH, 0.0f, 0.3f, 0.85f, MD_RHY_GALLOP, MD_BSTY_GRIT },
    { MD_GROOVE_PUSH, 0.18f, 0.75f, 0.45f, MD_RHY_TWANG, MD_BSTY_OCTAVE },
    { MD_GROOVE_LAID, 0.1f, 0.7f, 0.2f, MD_RHY_BOSSA, MD_BSTY_UPRIGHT },
    { MD_GROOVE_SHUFFLE, 0.3f, 0.6f, 0.4f, MD_RHY_TWANG, MD_BSTY_PICK },
    { MD_GROOVE_SWUNG, 0.45f, 0.7f, 0.5f, MD_RHY_CHUG, MD_BSTY_UPRIGHT },
    { MD_GROOVE_LAID, 0.0f, 0.85f, 0.05f, MD_RHY_SUSTAIN, MD_BSTY_SUB },
    { MD_GROOVE_STRAIGHT, 0.0f, 0.15f, 0.3f, MD_RHY_OFF, MD_BSTY_OCTAVE } };
void md_band_default(MdBandSet *s)
{
    static const float mix[NLANE] = { 0.8f, 0.75f, 0.5f, 0.35f, 0.55f, 0.7f, 0.7f, 0.7f };
    memset(s, 0, sizeof *s);
    s->key = 8; s->scale = 0; s->bpm = 118; s->inten = 0.5f;
    s->brain = 1; s->groove = MD_GROOVE_LAID; s->swing = 0.12f; s->human = 0.6f; s->fills = 0.5f;
    s->evo = 16; s->ac_freq = 0.25f; s->prog_evo = 0.4f;
    s->am_on = 1; s->am_preset = MD_AUTOMIX_BALANCED; s->am_room = 1; s->am_strength = 0.8f;   /* st.automix's defaults */
    s->nleads = 3; strcpy(s->leads[0], "synth"); strcpy(s->leads[1], "guitar"); strcpy(s->leads[2], "brass");
    s->rhythm = MD_RHY_CHUG; s->bass = MD_BSTY_PULSE; s->arp_inst = MD_INST_SQUARE; s->ac_inst = MD_INST_PLUCK;
    memcpy(s->mix, mix, sizeof mix);
    strcpy(s->kit, "gated"); strcpy(s->pad, "saw"); strcpy(s->arp, "square"); strcpy(s->ac, "pluck"); strcpy(s->bass_name, "pulse");
    s->style = MD_BSTYLE_ROCK; s->blend = 0; s->follow = MD_FOLLOW_CHORDS; s->surprise = 0.35f; s->memory = 0.5f;
}

/* ---------------------------------------------------------------- the style blend */
/* pl: the settings with the style blended in: the feel moves smoothly, the guitar's and bass's patterns are the style's
   in the stretches bl_pick says (drawn every 2 bars, each with the blend's chance) */
static void blend_apply(MdBand *b)
{
    const MdBandSet *s = &b->set;
    float w = clampf(s->blend, 0, 1);
    const StyleDef *d = &STY[s->style >= 0 && s->style < MD_BSTYLE_COUNT ? s->style : 0];
    b->pl = *s;
    b->bl_w = w; b->bl_groove = d->groove;
    if (w <= 0) { b->bl_pick = 0; return; }
    b->pl.swing = s->swing + (d->swing - s->swing) * w;
    b->pl.human = s->human + (d->human - s->human) * w;
    b->pl.fills = s->fills + (d->fills - s->fills) * w;
    if (b->bl_pick & 1) b->pl.rhythm = d->rhythm;
    if (b->bl_pick & 2) b->pl.bass = d->bass;
}
static void blend_draw(MdBand *b)
{
    float w = clampf(b->set.blend, 0, 1);
    b->bl_pick = w <= 0 ? 0 : w >= 1 ? 3 : (rnd01(b) < w ? 1 : 0) | (rnd01(b) < w ? 2 : 0);
    blend_apply(b);
}

/* a chord to follow, made into one the band plays over: the scale bends to fit it (its root, third, fifth and seventh
   take the places of the scale's degrees) */
static Chord chord_from(const MdBand *b, const FChord *f)
{
    Chord c;
    const int *M = MODES[b->pl.scale >= 0 && b->pl.scale < 6 ? b->pl.scale : 0];
    int rk = ((f->root - b->pl.key) % 12 + 12) % 12, d, i;
    memcpy(c.sc, M, sizeof c.sc); c.harm = 0;
    for (d = 0; d < 7 && M[d] != rk; d++) {}
    if (d == 7) { for (d = 0, i = 0; i < 7; i++) if (M[i] < rk) d = i; c.sc[d] = rk; }   /* not in the scale: the nearest degree below */
    c.deg = d;
    c.sc[(d + 2) % 7] = (rk + f->third) % 12;
    c.sc[(d + 4) % 7] = (rk + f->fifth) % 12;
    if (f->sev > 0) c.sc[(d + 6) % 7] = (rk + f->sev) % 12;
    for (i = 0; i < 3; i++) { int x = c.deg + 2 * i; c.tones[i] = c.sc[fmod7(x)] + 12 * fdiv(x, 7); }
    if (c.tones[1] <= c.tones[0]) c.tones[1] += 12;
    while (c.tones[2] <= c.tones[1]) c.tones[2] += 12;
    return c;
}
static int jam_len(const MdBand *b)   /* the loop of your chords: the bars played, up to a power of two */
{
    int n = b->jam_last - b->jam_start + 1, L = 1;
    while (L < n && L < 8) L *= 2;
    return L;
}
static FChord jam_at(const MdBand *b, int bar)
{
    int i = (bar - b->jam_start) % jam_len(b), last = b->jam_last - b->jam_start;
    return b->jr[i > last ? last : i];
}
/* 1: your chords, 2: the pads', 0: the band's own */
static int follow_src(const MdBand *b, int bar)
{
    if (b->pl.follow && b->jam_on && bar >= b->jam_start) return 1;
    if (b->pl.follow == MD_FOLLOW_PADS && b->pads_ok && bar == b->pads_bar) return 2;
    return 0;
}
/* chordAt */
static Chord chord_at(const MdBand *b, int bar)
{
    Chord c;
    int e = PROGS[b->prog_idx][((bar % 8) + 8) % 8], i, src = follow_src(b, bar);
    if (src == 1) { FChord f = jam_at(b, bar); return chord_from(b, &f); }
    if (src == 2) return chord_from(b, &b->pads_ch);
    if (bar == b->sub_bar) e = b->sub_e;
    c.harm = e >= 100; c.deg = c.harm ? e - 100 : e;
    memcpy(c.sc, c.harm ? HARM : MODES[b->pl.scale >= 0 && b->pl.scale < 6 ? b->pl.scale : 0], sizeof c.sc);
    for (i = 0; i < 3; i++) { int x = c.deg + 2 * i; c.tones[i] = c.sc[fmod7(x)] + 12 * fdiv(x, 7); }
    return c;
}
static unsigned chord_sig(const Chord *c) { return (unsigned)(c->tones[0] + 32) | (unsigned)(c->tones[1] + 32) << 7 | (unsigned)(c->tones[2] + 32) << 14; }
static void chord_label(const MdBand *b, const Chord *c, char *out, size_t n)
{
    int root = (b->pl.key + c->tones[0]) % 12, third = c->tones[1] - c->tones[0];
    snprintf(out, n, "%s%s", NOTE[root], third == 3 ? "m" : "");
}
static int pc_of(const Chord *c, int i) { return c->sc[fmod7(i)] + 12 * fdiv(i, 7); }
/* jazzTones(chord).slice(0, 4) */
static void jazz_tones(const Chord *c, int *iv)
{
    int r = pc_of(c, c->deg);
    iv[0] = 0; iv[1] = pc_of(c, c->deg + 2) - r; iv[2] = pc_of(c, c->deg + 4) - r; iv[3] = pc_of(c, c->deg + 6) - r;
}

/* ---------------------------------------------------------------- the band brain's feel */
enum { FL_KICK, FL_SNARE, FL_HAT, FL_TOM, FL_CRASH, FL_BASS, FL_ARP, FL_GUITAR, FL_ACOUSTIC, FL_LEAD, FL_RISE, FL_PAD, FL_N };
/* humanT */
static double human_t(MdBand *b, double t, int fl, int s)
{
    static const float bias[MD_GROOVE_COUNT][FL_N] = {
        /* kick snare hat tom crash bass arp guitar acoustic lead rise pad */
        { 0 },
        { 0, 9, 5, 0, 0, 3, 4, 6, 8, 14, 18, 0 },
        { -2, 0, -6, 0, 0, 0, -5, -3, 0, -9, -6, 0 },
        { 0, 5, 0, 0, 0, 0, 0, 0, 0, 8, 0, 0 },
        { 0, 4, 0, 0, 0, 0, 0, 0, 0, 6, 0, 0 } };
    static const float jitter[FL_N] = { 3, 5, 6, 6, 4, 4, 5, 7, 9, 12, 14, 15 };
    double off = 0, now = md_time(b->e) + 0.002, sx = 60.0 / b->pl.bpm / 4;
    int g = b->pl.groove >= 0 && b->pl.groove < MD_GROOVE_COUNT ? b->pl.groove : MD_GROOVE_STRAIGHT;
    if (!b->pl.brain) return t;
    if (s % 2 == 1) off += sx * b->pl.swing / 3;
    off += (bias[g][fl] * (1 - b->bl_w) + bias[b->bl_groove][fl] * b->bl_w) / 1000.0;   /* (a style blended in: its groove too) */
    off += (rnd01(b) * 2 - 1) * jitter[fl] / 1000.0 * b->pl.human * 1.5;
    return t + off > now ? t + off : now;
}
/* humanV */
static float human_v(MdBand *b, int fl, float v, int s)
{
    static const float acc[FL_N][4] = {
        [FL_HAT] = { 1, 0.58f, 0.82f, 0.62f }, [FL_KICK] = { 1, 0.9f, 0.9f, 0.9f }, [FL_SNARE] = { 0.9f, 0.85f, 0.9f, 0.85f },
        [FL_BASS] = { 1, 0.8f, 0.88f, 0.8f }, [FL_ARP] = { 1, 0.78f, 0.88f, 0.8f }, [FL_GUITAR] = { 1, 0.85f, 0.9f, 0.85f } };
    float m;
    if (!b->pl.brain) return v;
    m = acc[fl][0] != 0 ? acc[fl][s % 4] : 1;
    if (fl == FL_SNARE && (s == 4 || s == 12)) m = 1;
    if (s == 0) m *= 1.05f;
    m *= b->dyn;
    m *= 1 + (rnd01(b) * 2 - 1) * 0.12f * b->pl.human;
    return clampf(v * m, 0.08f, 1.3f);
}
/* layersAt: drums, bass, mel, arp, guitar */
enum { P_DRUMS, P_BASS, P_MEL, P_GUITAR, P_ARP };
static void layers_at(const MdBand *b, float I, int *on)
{
    int r = b->pl.rhythm;
    on[P_DRUMS] = I > 0.18f; on[P_BASS] = I > 0.12f; on[P_MEL] = I > 0.28f; on[P_ARP] = I > 0.45f;
    on[P_GUITAR] = r == MD_RHY_OFF ? 0 : (r == MD_RHY_BOSSA || r == MD_RHY_TWANG) ? I > 0.3f : I > 0.58f;
}
static int held(const MdBand *b, int k) { return b->pl.brain && b->hold[k] > b->bar; }
/* fadeLayer: the layer comes up from 30% over a bar (on the handheld, the notes starting meanwhile) */
static void fade_layer(MdBand *b, int k, double t, double dur)
{
    static const int lanes[5][2] = { { MD_LAY_DRUMS, -1 }, { MD_LAY_BASS, -1 }, { MD_LAY_LEAD, MD_LAY_RISE }, { MD_LAY_GUITAR, -1 }, { MD_LAY_ARP, -1 } };
    int i;
    for (i = 0; i < 2; i++) if (lanes[k][i] >= 0) { b->lay_fade_t[lanes[k][i]] = t; b->lay_fade_d[lanes[k][i]] = dur; }
}

/* ---------------------------------------------------------------- notes: rec and the sound */
static void rec_at(MdBand *b, int off, int lane, int kind, int m, float d, float v, int flags, float lvl, const int *ivs, int nivs, int inst)
{
    Cap *c = &b->cap[b->cap_head];
    int i;
    b->cap_head = (b->cap_head + 1) % CAP_N;
    if (b->ncap < CAP_N) b->ncap++;
    memset(c, 0, sizeof *c);
    c->abs = abs_step(b) + off; c->lane = (unsigned char)lane; c->kind = (unsigned char)kind; c->m = (short)m; c->d = d; c->v = v;
    c->flags = (unsigned char)flags; c->lvl = lvl; c->inst = (unsigned char)(inst >= 0 ? inst : 0);
    if (inst >= 0) c->flags |= CF_INST;
    for (i = 0; i < nivs && i < 5; i++) c->ivs[i] = (signed char)ivs[i];
    c->nivs = (unsigned char)(nivs < 5 ? nivs : 5);
}
/* a note on this step; rec_at puts one off steps later (an ornament, kept on the nearest sixteenth) */
static void rec(MdBand *b, int lane, int kind, int m, float d, float v, int flags, float lvl, const int *ivs, int nivs, int inst)
{
    rec_at(b, 0, lane, kind, m, d, v, flags, lvl, ivs, nivs, inst);
}
/* every note goes through its layer's send (28-sends.js) and the layer's fade-in */
static void note_ctx(MdBand *b, int lane, double t, float dry, float lp)
{
    MdEngine *E = b->e;
    float g = E->st.mix[lane] / MIX_DEFAULT[lane], f = 1;
    if (b->lay_fade_d[lane] > 0 && t < b->lay_fade_t[lane] + b->lay_fade_d[lane])
        f = t <= b->lay_fade_t[lane] ? 0.3f : 0.3f + 0.7f * (float)((t - b->lay_fade_t[lane]) / b->lay_fade_d[lane]);
    md_note_sends(E, g < 1.5f ? g : 1.5f);
    md_note_dry(E, dry * f, lp);
}
static void note_done(MdBand *b) { md_note_dry(b->e, 1, 0); md_note_sends(b->e, 1); }

static void kick(MdBand *b, double t, float v) { note_ctx(b, MD_LAY_DRUMS, t, 1, 0); md_kick(b->e, t, v); note_done(b); }
static void snare(MdBand *b, double t, float v) { note_ctx(b, MD_LAY_DRUMS, t, 1, 0); md_snare(b->e, t, v); note_done(b); }
static void hat(MdBand *b, double t, float v, int open) { note_ctx(b, MD_LAY_DRUMS, t, 1, 0); md_hat(b->e, t, v, open); note_done(b); }
static void crash(MdBand *b, double t, float v) { note_ctx(b, MD_LAY_DRUMS, t, 1, 0); md_crash(b->e, t, v); note_done(b); }
static void tom(MdBand *b, double t, int m, float v) { note_ctx(b, MD_LAY_DRUMS, t, 1, 0); md_tom(b->e, t, m, v); note_done(b); }
static void rec_drum(MdBand *b, int kind, int m, float v, int flags) { rec(b, MD_LAY_DRUMS, kind, m, 1, v, flags, 0, NULL, 0, -1); }

/* ---------------------------------------------------------------- melodies */
/* newMotif: busy 0 any, 1 sparse, 2 busy */
static void new_motif(MdBand *b, int busy, Motif *out)
{
    static const int sparse[3] = { 1, 3, 5 }, busyp[3] = { 0, 2, 4 };
    int r = busy == 1 ? sparse[pick_n(b, 3)] : busy == 2 ? busyp[pick_n(b, 3)] : pick_n(b, 6), up = rnd01(b) < 0.5f ? 1 : -1, i;
    out->nn = 0;
    for (i = 0; i < MAXM && RHY[r][i][0] >= 0; i++) {
        MNote *n = &out->n[out->nn++];
        n->s = RHY[r][i][0]; n->len = RHY[r][i][1]; n->anchor = n->s % 4 == 0;
        n->move = i == 0 ? 0 : (int)floorf(rndr(b, -2, 2.4f) + 0.5f) * (i % 3 == 0 ? up : 1);
        n->w = n->s % 8 == 0 ? rndr(b, 1.04f, 1.2f) : n->len <= 2 ? rndr(b, 0.66f, 0.88f) : rndr(b, 0.86f, 1.06f);
    }
}
static void mutate(MdBand *b, const Motif *m, float amount, Motif *out)
{
    static const int steps[4] = { -2, -1, 1, 2 };
    int i;
    *out = *m;
    for (i = 0; i < out->nn; i++) {
        MNote *c = &out->n[i];
        if (rnd01(b) < amount) c->move = clampi(c->move + steps[pick_n(b, 4)], -4, 4);
        if (rnd01(b) < amount * 0.4f && c->len >= 4) c->len = c->len / 2;
        if (rnd01(b) < amount) c->w = clampf(c->w + rndr(b, -0.12f, 0.12f), 0.6f, 1.22f);
    }
}
static int busyness(const Motif *m) { return m->nn > 7 ? 2 : 1; }
/* leadRotation and nextInst: an index into set.leads (-1: the synth, when none is on). not_inst -2 for none */
static int next_inst(MdBand *b, int not_inst)
{
    int n = b->pl.nleads, i;
    if (n <= 0) return -1;
    for (i = 0; i < n; i++) { int k = (b->inst_turn++) % n; if (k != not_inst || n == 1) return k; }
    return 0;
}
static const char *lead_name(const MdBand *b, int i) { return i >= 0 && i < b->pl.nleads ? b->pl.leads[i] : "synth"; }
/* INST[ins] ? INST[ins](...) : INST.synth(...): one with no sound here (a General MIDI one) plays as the synth */
static MdInst lead_sound(const char *name) { int k = md_inst_from_name(name); return k >= 0 ? (MdInst)k : MD_INST_SYNTH; }
static void voice_new(Voice *v) { memset(v, 0, sizeof *v); }
static void start_voices(MdBand *b)
{
    voice_new(&b->lead);
    new_motif(b, 0, &b->lead.motif); b->lead.inst = next_inst(b, -2); b->lead.level = 1; b->lead.deg = 9; b->lead.oct = 0;
    voice_new(&b->rise);
    new_motif(b, busyness(&b->lead.motif) == 2 ? 1 : 2, &b->rise.motif); b->rise.inst = next_inst(b, b->lead.inst);
    b->rise.level = 0.12f; b->rise.age = 0; b->rise.deg = 7; b->rise.oct = -12;
    b->has_out = 0;
}
static void swap_voices(MdBand *b)
{
    b->bank[b->bank_head] = b->lead.motif; b->bank_head = (b->bank_head + 1) % 4; if (b->nbank < 4) b->nbank++;   /* memory */
    b->out = b->lead; b->out.fade = 1; b->has_out = 1;
    b->lead = b->rise; b->lead.level = 1; b->lead.oct = 0;
    voice_new(&b->rise);
    /* memory: the next melody to rise is sometimes one that led before, changed */
    if (b->nbank > 1 && b->pl.memory > 0 && rnd01(b) < b->pl.memory * 0.6f) {
        mutate(b, &b->bank[(b->bank_head + 4 - 2 - pick_n(b, b->nbank - 1)) % 4], clampf(0.35f * sfac(b), 0, 0.95f), &b->rise.motif);
        b->rise.recalled = 1;
    } else new_motif(b, busyness(&b->lead.motif) == 2 ? 1 : 2, &b->rise.motif);
    b->rise.inst = next_inst(b, b->lead.inst);
    b->rise.level = 0.1f; b->rise.age = 0; b->rise.deg = 7; b->rise.oct = -12;
    flash(b, b->lead.recalled ? "An earlier melody comes back, changed" : "A new melody has risen to the top");
}
/* how much the players dress up their parts: none without the band brain, more with more Feel */
static float flourish(const MdBand *b) { return b->pl.brain ? clampf(b->pl.human * 1.25f, 0, 1) : 0; }
/* a melody degree as a note (playVoice's sc and octave) */
static int deg_note(const MdBand *b, const Voice *vc, const Chord *c, int deg)
{
    return 48 + b->pl.key + c->sc[fmod7(deg)] + 12 * fdiv(deg, 7) + vc->oct + key_down(b);
}
static void voice_note(MdBand *b, int lane, int inst, double t, int m, double d, float v, float lp)
{
    note_ctx(b, lane, t, v, lp);
    md_inst(b->e, inst == -2 ? MD_INST_PLUCK : lead_sound(lead_name(b, inst)), (MdLayer)lane, t, m, d, 0.9f);
    note_done(b);
}
/* playVoice. lane: MD_LAY_LEAD or MD_LAY_RISE */
static void play_voice(MdBand *b, Voice *vc, double t, int step_in_phrase, const Chord *chord, float gain_mul, int lane)
{
    static const float half_shape[4] = { 0.94f, 0.98f, 1.06f, 0.96f };
    static const int seqs[5] = { 0, 0, 2, -2, 1 };
    double sixteenth = 60.0 / b->pl.bpm / 4;
    int s32 = step_in_phrase % 32, half = (step_in_phrase / 32) % 4, B = b->pl.brain, phrase_no, i, is_out = vc == &b->out;
    float fl = flourish(b);
    const Motif *motif;
    if (B && step_in_phrase == 0) {
        vc->seq = seqs[pick_n(b, 5)];
        /* memory: now and then the lead's third quarter is an earlier melody, changed a little (it starts from where
           the lead is, so it fits) */
        vc->cb_on = 0;
        if (vc == &b->lead && b->nbank && b->pl.memory > 0 && rnd01(b) < b->pl.memory * 0.45f) {
            mutate(b, &b->bank[pick_n(b, b->nbank)], clampf(0.2f * sfac(b), 0, 0.9f), &vc->cb); vc->cb_on = 1;
        }
    }
    if (half == 2) {
        if (!vc->has_b) { mutate(b, &vc->motif, clampf(0.5f * sfac(b), 0, 0.95f), &vc->var_b); vc->has_b = 1; }
        motif = vc->cb_on ? &vc->cb : &vc->var_b;
    }
    else if (half == 3) { if (!vc->has_c) { mutate(b, &vc->motif, clampf(0.3f * sfac(b), 0, 0.95f), &vc->var_c); vc->has_c = 1; } motif = &vc->var_c; }
    else motif = &vc->motif;
    if (B && lane == MD_LAY_RISE && !is_out) {
        int since = abs_step(b) - (b->has_lead_last && b->lead_last_abs ? b->lead_last_abs : -99);
        gain_mul *= since <= 2 ? 0.55f : b->lead_breath ? 1.3f : 1;
    }
    phrase_no = fdiv(abs_step(b), 128);
    for (i = 0; i < motif->nn; i++) {
        const MNote *n = &motif->n[i];
        int len, cadence = 0, anchor, target, o, semi, m, inst, flags, ri, orn;
        float shape, v, lp;
        double d;
        if (n->s != s32) continue;
        len = n->len; anchor = n->anchor;
        if (B && half == 3 && n->s >= 24) {
            if (vc->has_cad && vc->cad_done == phrase_no) continue;
            cadence = 1; anchor = 1; vc->cad_done = phrase_no; vc->has_cad = 1; len = 32 - n->s; len = len < 4 ? 4 : len > 8 ? 8 : len;
        }
        if (B && !anchor && !cadence && b->pl.surprise > 0.5f && rnd01(b) < (b->pl.surprise - 0.5f) * 0.4f) continue;   /* a rest */
        target = vc->deg + n->move + (B && half == 1 ? vc->seq : 0);
        if (anchor) {
            int best = target, bd = 99, oo, k;
            for (oo = -2; oo <= 3; oo++) for (k = 0; k < 3; k++) {
                int cand = chord->deg + 2 * k + oo * 7, dd = abs(cand - target);
                if (dd < bd) { bd = dd; best = cand; }
            }
            target = best;
        }
        target = clampi(target, 4, 16); vc->deg = target;
        o = fdiv(target, 7); semi = chord->sc[fmod7(target)] + 12 * o;
        m = 48 + b->pl.key + semi + vc->oct + key_down(b);
        shape = B ? (0.86f + 0.22f * sinf(3.14159265f * s32 / 32)) * (anchor ? 1.06f : len <= 2 ? 0.86f : 0.95f) * half_shape[half]
                    * (1 + (rnd01(b) * 2 - 1) * 0.08f * b->pl.human) * (1 + (n->w - 1) * fl) : 1;
        d = len * sixteenth * (B ? (cadence ? 1 : len <= 2 ? 0.62 : anchor ? 1 : 0.88) : 0.95);
        v = clampf(gain_mul * shape, 0, 1.2f);
        if (v < 0.02f) return;
        if (lane == MD_LAY_LEAD && vc == &b->lead) { b->lead_last_abs = abs_step(b); b->has_lead_last = 1; b->lead_notes_bar++; b->lead_breath = cadence; }
        if (B) t = human_t(b, t, lane == MD_LAY_LEAD ? FL_LEAD : FL_RISE, step_in_phrase % 16);
        inst = b->acoustic > 0 && lane == MD_LAY_LEAD ? -2 : vc->inst;   /* -2: the pluck */
        lp = vc->oct < 0 ? 900.0f + 3000.0f * vc->level : 0;
        flags = (vc->oct < 0 ? CF_UNDER : 0) | (inst == -2 ? CF_PLUCK : 0);
        ri = inst < 0 ? 0 : inst;
        /* the lead's ornaments: a grace note, a turn, a triplet, or a passing note into the next one.
           A capture keeps them on the nearest sixteenth (a grace note is too quick to keep). */
        orn = 0;
        if (fl > 0 && lane == MD_LAY_LEAD && vc == &b->lead) {
            float r = rnd01(b);
            if (b->orn_bar != b->bar) { b->orn_bar = b->bar; b->orn_n = 0; }
            if (b->orn_n < 1) {   /* now and then: at most one a bar, about one every two bars at full Feel (and Surprise as before) */
                float of = fl * clampf(sfac(b), 0.15f, 2.2f);
                if (anchor && len >= 2 && r < 0.05f * of) orn = 1;
                else if (len >= 4 && r < 0.09f * of) orn = 2;
                else if (len >= 4 && !cadence && r < 0.13f * of) orn = 3;
                else if (r < 0.19f * of) orn = 4;
            }
        }
        if (orn == 1) {   /* a grace note just before, from a step above (or below) */
            double gd = sixteenth * 0.4 < 0.07 ? sixteenth * 0.4 : 0.07;
            voice_note(b, lane, inst, t, deg_note(b, vc, chord, target + (rnd01(b) < 0.7f ? 1 : -1)), gd * 1.2, v * 0.7f, lp);
            voice_note(b, lane, inst, t + gd, m, d - gd, v * 1.04f, lp);
            rec(b, lane, K_MEL, m, (float)(d / sixteenth), v, flags, vc->level, NULL, 0, ri);
            b->orn_n++;
        } else if (orn == 2) {   /* a turn: the note above, the note, the note below as a quick triplet, then the note */
            double tri = sixteenth * 2 / 3;
            int up = deg_note(b, vc, chord, target + 1), dn = deg_note(b, vc, chord, target - 1);
            voice_note(b, lane, inst, t, up, tri * 0.9, v * 0.88f, lp);
            voice_note(b, lane, inst, t + tri, m, tri * 0.9, v * 0.74f, lp);
            voice_note(b, lane, inst, t + 2 * tri, dn, tri * 0.9, v * 0.78f, lp);
            voice_note(b, lane, inst, t + 2 * sixteenth, m, d - 2 * sixteenth, v, lp);
            rec(b, lane, K_MEL, up, 1, v * 0.88f, flags, vc->level, NULL, 0, ri);
            rec_at(b, 1, lane, K_MEL, m, 1, v * 0.74f, flags, vc->level, NULL, 0, ri);
            rec_at(b, 2, lane, K_MEL, m, (float)(d / sixteenth) - 2, v, flags, vc->level, NULL, 0, ri);
            b->orn_n++;
        } else if (orn == 3) {   /* three notes in the time of two eighths */
            double tri = sixteenth * 4 / 3;
            int dir = n->move < 0 ? -1 : 1, mid = deg_note(b, vc, chord, target + dir);
            voice_note(b, lane, inst, t, m, tri * 0.85, v * 1.06f, lp);
            voice_note(b, lane, inst, t + tri, mid, tri * 0.85, v * 0.8f, lp);
            voice_note(b, lane, inst, t + 2 * tri, m, d - 2 * tri, v * 0.92f, lp);
            rec(b, lane, K_MEL, m, 1, v * 1.06f, flags, vc->level, NULL, 0, ri);
            rec_at(b, 1, lane, K_MEL, mid, 1, v * 0.8f, flags, vc->level, NULL, 0, ri);
            rec_at(b, 3, lane, K_MEL, m, (float)(d / sixteenth) - 3, v * 0.92f, flags, vc->level, NULL, 0, ri);
            b->orn_n++;
        } else if (orn == 4) {   /* a light passing note on the step before the next note, if there's room */
            const MNote *nx = i + 1 < motif->nn ? &motif->n[i + 1] : NULL;
            int gap = nx ? nx->s - n->s : 32 - n->s;
            if (gap >= 4 && !cadence) {
                int pm = deg_note(b, vc, chord, target + ((nx ? nx->move : -n->move) < 0 ? -1 : 1));
                double pd = d < (gap - 1) * sixteenth ? d : (gap - 1) * sixteenth * 0.9;
                voice_note(b, lane, inst, t, m, pd, v, lp);
                voice_note(b, lane, inst, t + (gap - 1) * sixteenth, pm, sixteenth * 0.7, v * 0.68f, lp);
                rec(b, lane, K_MEL, m, (float)(pd / sixteenth), v, flags, vc->level, NULL, 0, ri);
                rec_at(b, gap - 1, lane, K_MEL, pm, 0.7f, v * 0.68f, flags, vc->level, NULL, 0, ri);
                b->orn_n++;
            } else orn = 0;
        }
        if (!orn) {
            voice_note(b, lane, inst, t, m, d, v, lp);
            rec(b, lane, K_MEL, m, (float)(d / sixteenth), v, flags, vc->level, NULL, 0, ri);
        }
    }
}

/* ---------------------------------------------------------------- the conductor */
/* playFill: a fill for this step, if one's planned; 1 when it replaces the normal beat */
static int play_fill(MdBand *b, int step, double t)
{
    int k, n;
    float rise;
    if (!b->pl.brain || !b->fill || step < b->fill_from) return 0;
    k = step - b->fill_from; n = 16 - b->fill_from; rise = (float)(k + 1) / n;
    switch (b->fill) {
    case FILL_ROLL: snare(b, human_t(b, t, FL_SNARE, step), 0.3f + 0.7f * rise); if (step % 4 == 0) kick(b, t, 0.8f); rec_drum(b, K_SNARE, 0, 0.3f + 0.7f * rise, 0); return 1;
    case FILL_TOMS:
        if (step % 2 == 0 || k > n - 3) { int m = 56 - k * (24 / n); tom(b, human_t(b, t, FL_TOM, step), m, 0.75f + 0.25f * rise); rec_drum(b, K_TOM, m, 0.8f, 0); }
        if (step == 15) snare(b, t, 1);
        return 1;
    case FILL_KICKSNARE:
        if (step % 2 == 0) { kick(b, t, 0.9f); rec_drum(b, K_KICK, 0, 0.9f, 0); }
        else { snare(b, human_t(b, t, FL_SNARE, step), 0.5f + 0.5f * rise); rec_drum(b, K_SNARE, 0, 0.7f, 0); }
        return 1;
    case FILL_PICKUP:
        if (step == 14 || step == 15) { snare(b, human_t(b, t, FL_SNARE, step), step == 15 ? 0.9f : 0.55f); rec_drum(b, K_SNARE, 0, 0.7f, 0); }
        return step >= 14;
    case FILL_STOP: if (step == b->fill_from) { kick(b, t, 1); snare(b, t, 1); rec_drum(b, K_SNARE, 0, 1, 0); } return 1;
    case FILL_DROP: if (step == b->fill_from) kick(b, t, 0.8f); return 1;
    }
    return 0;
}
static int stop_time(const MdBand *b, int step) { return b->pl.brain && b->fill == FILL_STOP && step > b->fill_from; }

static int due(int bb, float d) {   /* (state.melt, the game's meltdown, is never on here) */
    return (bb % 4 == 0 && fabsf(d) > 0.06f) || (bb % 2 == 0 && fabsf(d) > 0.2f); }
/* conductBar */
static void conduct_bar(MdBand *b)
{
    static const float dyn[4] = { 0.94f, 0.97f, 1.0f, 1.04f };
    int bb = b->bar;
    float target = b->intensity, nd;
    if (!b->has_arr || !b->pl.brain) { b->arr_i = target; b->has_arr = 1; b->fill = FILL_NONE; return; }
    b->dyn = dyn[bb % 4];
    if (due(bb, target - b->arr_i)) {
        static const int order[5] = { P_DRUMS, P_BASS, P_MEL, P_GUITAR, P_ARP };
        int A[5], Bn[5], i, n = 0;
        float old = b->arr_i;
        b->arr_i = target;
        layers_at(b, old, A); layers_at(b, target, Bn);
        memset(b->hold, 0, sizeof b->hold); b->nfades = 0;
        for (i = 0; i < 5; i++) {
            int k = order[i], at;
            if (!(Bn[k] && !A[k])) continue;
            at = bb + (n < 2 ? 0 : n - 1);
            if (at > bb) b->hold[k] = at;
            b->fades[b->nfades].k = k; b->fades[b->nfades].bar = at; b->nfades++;
            n++;
        }
        if (target > old + 0.06f) b->crash_next = 1;
    }
    b->fill = FILL_NONE;
    nd = target - b->arr_i;
    if (b->acoustic_next) { b->fill = FILL_DROP; b->fill_from = 12; }
    else if (b->acoustic == 1) { b->fill = FILL_ROLL; b->fill_from = 8; }
    else if (due(bb + 1, nd)) {
        if (nd > 0) { static const int f[3] = { FILL_ROLL, FILL_TOMS, FILL_KICKSNARE }; b->fill = f[pick_n(b, 3)]; b->fill_from = 8; }
        else { b->fill = FILL_DROP; b->fill_from = 12; }
    } else if (bb % 8 == 7 && b->arr_i > 0.4f && rnd01(b) < 0.3f + 0.6f * b->pl.fills) {
        static const int f[4] = { FILL_TOMS, FILL_ROLL, FILL_STOP, FILL_KICKSNARE };
        b->fill = f[pick_n(b, 4)]; b->fill_from = pick_n(b, 2) ? 12 : 8;
    } else if (bb % 4 == 3 && b->arr_i > 0.45f && rnd01(b) < 0.35f * b->pl.fills) { b->fill = FILL_PICKUP; b->fill_from = 12; }
    if (b->fill == FILL_ROLL || b->fill == FILL_TOMS || b->fill == FILL_KICKSNARE) b->crash_next = 1;
    b->lead_notes_bar = 0;
}

/* ---------------------------------------------------------------- one 16th step of everything (playStep) */
static void play_step(MdBand *b, double t)
{
    MdEngine *E = b->e;
    const MdBandSet *S = &b->pl;
    int step = b->step % 16, bar = b->bar, B = S->brain, ac0 = b->acoustic > 0, ht = 0, phrase_step, stop_now, i;
    float fl = flourish(b);
    Chord chord = chord_at(b, bar);
    double sx = 60.0 / S->bpm / 4;
    float I = B && b->has_arr ? b->arr_i : b->intensity;
    int root = 36 + S->key + chord.tones[0] + key_down(b);
    stop_now = stop_time(b, step);
#define TT(fl) human_t(b, t, fl, step)
#define VV(fl, v) human_v(b, fl, v, step)
    if (step == 0) {
        for (i = 0; i < b->nfades; i++) if (b->fades[i].bar == bar) fade_layer(b, b->fades[i].k, t, sx * 16);
        if (B && b->crash_next && !ht && b->acoustic == 0) { crash(b, t, 0.85f); rec_drum(b, K_CRASH, 0, 0.85f, 0); }
        b->crash_next = 0; b->kick_now = 0;
    }
    phrase_step = (bar % 8) * 16 + step;
    if (step == 0 || (step % 4 == 0 && S->follow && chord_sig(&chord) != b->pad_sig)) {
        /* (following: a chord played mid-bar is taken from the next beat, the pad chord struck again for the rest of it) */
        chord_label(b, &chord, b->chord_name, sizeof b->chord_name);
        b->pad_sig = chord_sig(&chord);
        if (step) md_release_tag(E, PAD_TAG + b->pad_tag, 0.04f);   /* the chord it was gives way */
        b->pad_tag = !b->pad_tag;
        md_note_tag(E, PAD_TAG + b->pad_tag);
        if (S->mix[MD_LAY_PAD] > 0) for (i = 0; i < 3; i++) {
            int pm = 60 + S->key + chord.tones[i] + key_down(b);
            note_ctx(b, MD_LAY_PAD, t, 1, 0); md_pad_note(E, t, pm, sx * (16 - step), ac0 ? 0.8f : 1); note_done(b);
            rec(b, MD_LAY_PAD, K_PAD, pm, (float)(16 - step), ac0 ? 0.8f : 1, 0, 0, NULL, 0, -1);
        }
        md_note_tag(E, 0);
    }
    if (step == 0) {
        if (bar % 8 == 0 && I > 0.6f && !ac0 && !ht && !B) { crash(b, t, 0.9f); rec_drum(b, K_CRASH, 0, 0.9f, 0); }
    }
    /* drums */
    b->kick_now = 0;
    if (!ac0 && I > 0.18f && !b->dm_on && !held(b, P_DRUMS) && !play_fill(b, step, t)) {
        int heavy = I > 0.82f, kit = E->st.kit;
        int kicks[8], nk = 0, snares[4], ns = 0;
#define SETL(a, n, ...) do { static const int l_[] = { __VA_ARGS__ }; n = (int)(sizeof l_ / sizeof l_[0]); memcpy(a, l_, sizeof l_); } while (0)
        if (I < 0.35f) SETL(kicks, nk, 0); else if (I < 0.6f) SETL(kicks, nk, 0, 8);
        else if (heavy) { if (kit == MD_KIT_HEAVY) SETL(kicks, nk, 0, 2, 3, 8, 10, 11); else SETL(kicks, nk, 0, 4, 8, 12, 14); }
        else SETL(kicks, nk, 0, 6, 8);
        if (I >= 0.35f) SETL(snares, ns, 4, 12);
        if (kit == MD_KIT_INDUSTRIAL) { if (I < 0.35f) SETL(kicks, nk, 0, 8); else if (heavy) SETL(kicks, nk, 0, 2, 3, 6, 8, 10, 11, 14); else SETL(kicks, nk, 0, 3, 8, 11); }
        if (kit == MD_KIT_BRUSHES) { if (I < 0.35f) SETL(kicks, nk, 0); else SETL(kicks, nk, 0, 6, 8, 14); if (I < 0.35f) ns = 0; else SETL(snares, ns, 3, 6, 10, 13); }
        if (in_list(kicks, nk, step)) { float v = VV(FL_KICK, 0.9f); kick(b, TT(FL_KICK), v); rec_drum(b, K_KICK, 0, v, 0); b->kick_now = 1; }
        if (in_list(snares, ns, step)) {
            float v = VV(FL_SNARE, 0.85f); double st = TT(FL_SNARE);
            if (fl > 0 && step == 12 && kit != MD_KIT_BRUSHES && rnd01(b) < 0.12f * fl) { snare(b, st, v * 0.35f); st += 0.024; }   /* a flam */
            snare(b, st, v); rec_drum(b, K_SNARE, 0, v, 0);
        }
        if (B && ns && I > 0.45f && !ht && (step == 7 || step == 10 || step == 15) && !in_list(snares, ns, step) && rnd01(b) < S->human * 0.3f) {
            snare(b, TT(FL_SNARE), 0.16f + rnd01(b) * 0.08f); rec_drum(b, K_SNARE, 0, 0.2f, 0);
        }
        if (fl > 0 && I > 0.4f && !ht && step == 14 && bar % 4 == 3 && rnd01(b) < 0.4f * fl) b->hat_trip = bar + 1;
        if (b->hat_trip == bar + 1 && step >= 14) {   /* three hats in the time of two, into the next bar */
            if (step == 14) {
                double tri = sx * 2 / 3, h0 = TT(FL_HAT);
                hat(b, h0, 0.72f * b->dyn, 0); hat(b, h0 + tri, 0.5f * b->dyn, 0); hat(b, h0 + 2 * tri, 0.62f * b->dyn, 0);
                rec_drum(b, K_HAT, 0, 0.72f, CF_HASOPEN); rec_at(b, 1, MD_LAY_DRUMS, K_HAT, 0, 1, 0.6f, CF_HASOPEN, 0, NULL, 0, -1);
            }
        } else if (I > 0.4f && !ht) {
            if (I > 0.85f) { float v = VV(FL_HAT, step % 2 ? 0.6f : 1); hat(b, TT(FL_HAT), v, 0); rec_drum(b, K_HAT, 0, v, 0); }
            else if (step % 2 == 0) { int op = step == 14 && bar % 2; float v = VV(FL_HAT, step % 4 == 2 ? 1 : 0.6f); hat(b, TT(FL_HAT), v, op); rec_drum(b, K_HAT, 0, v, CF_HASOPEN | (op ? CF_OPEN : 0)); }
        }
        if (!B && bar % 8 == 7 && I > 0.5f && step >= 12) { tom(b, t, 52 - (step - 12) * 4, 0.8f); rec_drum(b, K_TOM, 52 - (step - 12) * 4, 0.8f, 0); }
        if (b->last_was_acoustic && step == 0) { crash(b, t, 1); rec_drum(b, K_CRASH, 0, 1, 0); b->last_was_acoustic = 0; }
    }
    /* bass */
    if (I > 0.12f && S->mix[MD_LAY_BASS] > 0 && !held(b, P_BASS) && !stop_now) {
        int k = S->bass, pat[8], np = 0;
        if (ht) SETL(pat, np, 0); else if (ac0) SETL(pat, np, 0, 8);
        else if (k == MD_BSTY_UPRIGHT) SETL(pat, np, 0, 6, 8, 14);
        else if (k == MD_BSTY_GRIT) { if (I > 0.6f) SETL(pat, np, 0, 2, 3, 6, 8, 10, 11, 14); else SETL(pat, np, 0, 3, 8, 11); }
        else if (k == MD_BSTY_OCTAVE) SETL(pat, np, 0, 2, 4, 6, 8, 10, 12, 14);
        else if (k == MD_BSTY_SUB) SETL(pat, np, 0, 8);
        else if (k == MD_BSTY_PICK) SETL(pat, np, 0, 3, 6, 8, 11, 14);
        else if (I > 0.45f) SETL(pat, np, 0, 2, 4, 6, 8, 10, 12, 14); else SETL(pat, np, 0, 4, 8, 12);
        if (in_list(pat, np, step)) {
            int m = root + (k == MD_BSTY_OCTAVE && step % 4 == 2 ? 12 : 0);
            float bv = B ? VV(FL_BASS, 1) * (b->kick_now ? 1.08f : 0.9f) : 1;
            static const MdBassInst snd[MD_BSTY_COUNT] = { MD_BASS_PULSE, MD_BASS_PULSE, MD_BASS_SUB, MD_BASS_PICK, MD_BASS_UPRIGHT, MD_BASS_GRIT };
            MdBassInst keep = E->st.bass_inst;
            double bt = TT(FL_BASS);
            if ((int)keep < MD_GM) E->st.bass_inst = snd[k];   /* a sampled bass (st.bassInst 'gm:N') plays itself */
            note_ctx(b, MD_LAY_BASS, bt, 1, 0);
            md_bass_note(E, bt, m, sx * (k == MD_BSTY_SUB ? 7.5 : 1.8) * (B && k != MD_BSTY_SUB && !b->kick_now ? 0.85 : 1), bv);
            note_done(b);
            E->st.bass_inst = keep;
            rec(b, MD_LAY_BASS, K_BASS, m, k == MD_BSTY_SUB ? 7.5f : 1.8f, 1, 0, 0, NULL, 0, -1);
        }
    }
    /* a step into the next chord, when it changes */
    if (fl > 0 && step == 15 && I > 0.3f && !ac0 && !ht && S->mix[MD_LAY_BASS] > 0 && S->bass != MD_BSTY_SUB && !held(b, P_BASS) && !stop_now) {
        Chord nc = chord_at(b, bar + 1);
        if (nc.tones[0] != chord.tones[0] && rnd01(b) < 0.45f * fl) {
            int nr = 36 + S->key + nc.tones[0] + key_down(b), am = nr + (nr > root ? -1 : 2);
            static const MdBassInst snd[MD_BSTY_COUNT] = { MD_BASS_PULSE, MD_BASS_PULSE, MD_BASS_SUB, MD_BASS_PICK, MD_BASS_UPRIGHT, MD_BASS_GRIT };
            MdBassInst keep = E->st.bass_inst;
            double bt = TT(FL_BASS); float bv = 0.72f * b->dyn;
            if ((int)keep < MD_GM) E->st.bass_inst = snd[S->bass];
            note_ctx(b, MD_LAY_BASS, bt, 1, 0); md_bass_note(E, bt, am, sx * 0.9, bv); note_done(b);
            E->st.bass_inst = keep;
            rec(b, MD_LAY_BASS, K_BASS, am, 0.9f, bv, 0, 0, NULL, 0, -1);
        }
    }
    /* arp */
    if (I > 0.45f && !ht && S->mix[MD_LAY_ARP] > 0 && !ac0 && !held(b, P_ARP) && !stop_now) {
        int tones[6] = { chord.tones[0], chord.tones[1], chord.tones[2], chord.tones[0] + 12, chord.tones[2] + 12, chord.tones[1] + 12 };
        int busy_lead = B && b->lead_notes_bar >= 4, dens = I > 0.75f && !busy_lead ? 1 : 2;
        if (step % dens == 0) {
            int m = 60 + S->key + tones[(step / dens) % 6] + key_down(b);
            float g = (0.6f + b->filter * 0.6f) * (busy_lead ? 0.7f : 1) * VV(FL_ARP, 1);
            double at = TT(FL_ARP);
            note_ctx(b, MD_LAY_ARP, at, g, 0);
            md_note_pan(E, 1, step % 4 < 2 ? -0.5f : 0.5f);
            md_inst(E, (MdInst)S->arp_inst, MD_LAY_ARP, at, m, sx * 0.8, 0.8f);
            md_note_pan(E, 0, 0);
            note_done(b);
            rec(b, MD_LAY_ARP, K_ARP, m, 0.8f, 0.6f + b->filter * 0.6f, 0, 0, NULL, 0, -1);
        }
    }
    /* rhythm guitar: bossa and twang */
    if ((S->rhythm == MD_RHY_BOSSA || S->rhythm == MD_RHY_TWANG) && I > 0.3f && !ac0 && !ht && !held(b, P_GUITAR) && !stop_now) {
        int base = 48 + S->key + chord.tones[0] + key_down(b);
        if (S->rhythm == MD_RHY_BOSSA && (step == 0 || step == 3 || step == 6 || step == 10 || step == 12)) {
            int ivs[4]; float v = step == 0 ? 0.9f : 0.7f; double gt = TT(FL_GUITAR);
            jazz_tones(&chord, ivs);
            note_ctx(b, MD_LAY_GUITAR, gt, 1, 0); md_strum(E, gt, base, ivs, 4, sx * 2.4, v, MD_INST_NYLON, MD_LAY_GUITAR); note_done(b);
            rec(b, MD_LAY_GUITAR, K_STRUM, base, 2.4f, v, 0, 0, ivs, 4, MD_INST_NYLON);
        }
        if (S->rhythm == MD_RHY_TWANG) {
            if (step == 0 || step == 8) {
                int bm = base - 12 + (step == 8 ? chord.tones[2] - chord.tones[0] : 0), iv0 = 0; double gt = TT(FL_GUITAR);
                note_ctx(b, MD_LAY_GUITAR, gt, 1, 0); md_strum(E, gt, bm, &iv0, 1, sx * 3, 0.9f, MD_INST_TWANG, MD_LAY_GUITAR); note_done(b);
                rec(b, MD_LAY_GUITAR, K_STRUM, bm, 3, 0.9f, 0, 0, &iv0, 1, MD_INST_TWANG);
            }
            if (step == 4 || step == 6 || step == 12 || step == 14) {
                int ivs[4] = { 0, chord.tones[1] - chord.tones[0], chord.tones[2] - chord.tones[0], 12 };
                float v = step % 8 == 4 ? 0.8f : 0.55f; double gt = TT(FL_GUITAR);
                note_ctx(b, MD_LAY_GUITAR, gt, 1, 0); md_strum(E, gt, base, ivs, 4, sx * 1.4, v, MD_INST_TWANG, MD_LAY_GUITAR); note_done(b);
                rec(b, MD_LAY_GUITAR, K_STRUM, base, 1.4f, v, 0, 0, ivs, 4, MD_INST_TWANG);
            }
        }
    }
    /* rhythm guitar: power chords */
    if (I > 0.58f && S->rhythm != MD_RHY_OFF && S->rhythm != MD_RHY_BOSSA && S->rhythm != MD_RHY_TWANG && !ac0 && !ht && !held(b, P_GUITAR) && !stop_now) {
        static const int gal[12] = { 0, 2, 3, 4, 6, 7, 8, 10, 11, 12, 14, 15 }, chug[10] = { 0, 1, 2, 3, 6, 8, 9, 10, 11, 14 };
        if (S->rhythm == MD_RHY_SUSTAIN) {
            if (step == 0 || (step == 8 && bar % 2)) {
                float v = VV(FL_GUITAR, 1); double gt = TT(FL_GUITAR);
                note_ctx(b, MD_LAY_GUITAR, gt, 1, 0); md_power_chord(E, gt, root + 12, sx * 8, v, 0); note_done(b);
                rec(b, MD_LAY_GUITAR, K_PC, root + 12, 8, 1, 0, 0, NULL, 0, -1);
            }
        } else if (S->rhythm == MD_RHY_GALLOP ? in_list(gal, 12, step) : in_list(chug, 10, step)) {
            int accent = step == 0 || step == 8;
            double gt = TT(FL_GUITAR); float v = VV(FL_GUITAR, accent ? 1 : 0.8f);
            note_ctx(b, MD_LAY_GUITAR, gt, 1, 0); md_power_chord(E, gt, root + 12, sx * (accent ? 1.8 : 0.9), v, !accent); note_done(b);
            rec(b, MD_LAY_GUITAR, K_PC, root + 12, accent ? 1.8f : 0.9f, accent ? 1 : 0.8f, accent ? 0 : CF_MUTE, 0, NULL, 0, -1);
        }
    }
    /* acoustic fingerpicking during acoustic moments */
    if (ac0 && step % 2 == 0) {
        static const int pat[8] = { 0, 2, 1, 2, 3, 2, 1, 2 };
        int tones[4] = { chord.tones[0], chord.tones[2], chord.tones[1] + 12, chord.tones[0] + 12 };
        int m = 52 + S->key + tones[pat[(step / 2) % 8]] + key_down(b);
        float v = step % 8 == 0 ? 1 : 0.75f;
        double at = TT(FL_ACOUSTIC);
        note_ctx(b, MD_LAY_ACOUSTIC, at, 1, 0); md_inst(E, (MdInst)S->ac_inst, MD_LAY_ACOUSTIC, at, m, sx * 4, v); note_done(b);
        rec(b, MD_LAY_ACOUSTIC, K_PLUCK, m, 4, v, 0, 0, NULL, 0, -1);
        if (step == 0 && bar % 2 == 0) {
            int lm = 40 + S->key + chord.tones[0] + key_down(b);
            note_ctx(b, MD_LAY_ACOUSTIC, t, 1, 0); md_note_sends(E, 1); md_inst(E, MD_INST_PLUCK, MD_LAY_ACOUSTIC, t, lm, sx * 8, 1); note_done(b);
            rec(b, MD_LAY_ACOUSTIC, K_PLUCK, lm, 8, 1, 0, 0, NULL, 0, -1);
        }
    }
    /* melodies: the lead on top, the next one rising underneath, the old one fading out */
    if ((I > 0.28f && !held(b, P_MEL)) || ac0) {
        float lt = ac0 ? 0.8f : 1;
        play_voice(b, &b->lead, t, phrase_step, &chord, lt, MD_LAY_LEAD);
        if (!ac0) play_voice(b, &b->rise, t, phrase_step, &chord, b->rise.level, MD_LAY_RISE);
        if (b->has_out && b->out.fade > 0.03f) play_voice(b, &b->out, t, phrase_step, &chord, b->out.fade * 0.6f, MD_LAY_RISE);
    }
#undef TT
#undef VV
#undef SETL
}

/* ---------------------------------------------------------------- the API */
MdBand *md_band_new(uint32_t seed)
{
    MdBand *b = (MdBand *)calloc(1, sizeof *b);
    int i;
    if (!b) return NULL;
    if (!(b->cap = (Cap *)calloc(CAP_N, sizeof(Cap)))) { free(b); return NULL; }
    b->rng = seed ? seed : 1;
    for (i = 0; i < 8; i++) rnd01(b);
    md_band_default(&b->set);
    blend_apply(b);
    b->intensity = 0.5f; b->filter = 0.5f; b->dyn = 1;
    md_band_reset(b);
    b->inst_turn = 0;   /* the voices are chosen when the clock starts (startMusic), with the turn starting at the first lead */
    return b;
}
void md_band_free(MdBand *b) { if (b) { free(b->cap); free(b); } }
void md_band_set(MdBand *b, const MdBandSet *set)
{
    int redraw = set->blend != b->set.blend || set->style != b->set.style;
    if (!set->follow) md_band_follow_clear(b);
    b->set = *set;
    if (redraw) blend_draw(b); else blend_apply(b);
}
void md_band_drum_machine(MdBand *b, int on) { b->dm_on = on; }

/* ---------------------------------------------------------------- follow */
static void fchord_make(FChord *f, int root, const int *ivs, int n)
{
    static const int T[4] = { 3, 4, 2, 5 }, F[3] = { 7, 6, 8 }, V[3] = { 10, 11, 9 };
    int i, k;
    f->root = ((root % 12) + 12) % 12; f->third = 4; f->fifth = 7; f->sev = -1;
    for (k = 0; k < 4; k++) { for (i = 0; i < n && ivs[i] % 12 != T[k]; i++) {} if (i < n) { f->third = T[k]; break; } }
    for (k = 0; k < 3; k++) { for (i = 0; i < n && ivs[i] % 12 != F[k]; i++) {} if (i < n) { f->fifth = F[k]; break; } }
    for (k = 0; k < 3; k++) { for (i = 0; i < n && ivs[i] % 12 != V[k]; i++) {} if (i < n) { f->sev = V[k]; break; } }
}
static void fchord_name(const FChord *f, char *o, size_t n)
{
    snprintf(o, n, "%s%s%s", NOTE[f->root], f->third == 3 ? (f->fifth == 6 ? "dim" : "m") : f->third == 2 || f->third == 5 ? "sus" : f->fifth == 8 ? "+" : "",
             f->sev == 10 ? "7" : f->sev == 11 ? "maj7" : f->sev == 9 ? "6" : "");
}
void md_band_follow_chord(MdBand *b, int root, const int *ivs, int n)
{
    FChord f, all[16];
    int eb, i, last;
    if (!b->set.follow) return;
    fchord_make(&f, root, ivs, n);
    eb = b->bar + (b->step % 16 >= 13 ? 1 : 0);
    if (!b->jam_on || eb - b->jam_last > 4 || eb < b->jam_start) {   /* a new progression */
        if (!b->jam_on) flash(b, "The band follows your chords");
        b->jam_on = 1; b->jam_start = b->jam_last = eb; b->jr[0] = f;
        return;
    }
    last = b->jam_last - b->jam_start;
    for (i = 0; i <= last; i++) all[i] = b->jr[i];
    for (i = b->jam_last + 1; i < eb; i++) all[i - b->jam_start] = jam_at(b, i);   /* the bars between: as the band played them */
    all[eb - b->jam_start] = f;
    if (eb > b->jam_last) b->jam_last = eb;
    last = b->jam_last - b->jam_start;
    if (last >= 8) { int k = last - 7; for (i = 0; i < 8; i++) all[i] = all[i + k]; b->jam_start += k; last = 7; }   /* the last 8 bars */
    for (i = 0; i <= last; i++) b->jr[i] = all[i];
}
void md_band_follow_clear(MdBand *b) { b->jam_on = 0; }
int md_band_wants_pads(const MdBand *b) { return b->pl.follow == MD_FOLLOW_PADS; }
void md_band_follow_pads(MdBand *b, const float *w)
{
    const int *M = MODES[b->pl.scale >= 0 && b->pl.scale < 6 ? b->pl.scale : 0];
    float tot = 0, best = -1e9f;
    int r, q, i, br = 0, bq = 0;
    for (i = 0; i < 12; i++) tot += w[i];
    b->pads_bar = b->bar + 1;
    if (tot < 1) { b->pads_ok = 0; return; }   /* (a sixteenth's note at full level weighs 1) */
    for (r = 0; r < 12; r++) for (q = 0; q < 2; q++) {   /* every major and minor chord: how well it fits the pads' notes */
        int t3 = (r + (q ? 3 : 4)) % 12, t5 = (r + 7) % 12, ins = 0;
        float sc = w[r] + 0.9f * w[t3] + 0.7f * w[t5] - 0.35f * (tot - w[r] - w[t3] - w[t5]);
        for (i = 0; i < 7; i++) { int p = (M[i] + b->pl.key) % 12; ins += p == r || p == t3 || p == t5; }
        if (ins == 3) sc += 0.08f * tot;   /* in the key */
        if (b->pads_ok && b->pads_ch.root == r && (b->pads_ch.third == 3) == q) sc += 0.06f * tot;   /* as it was */
        if (sc > best) { best = sc; br = r; bq = q; }
    }
    if (best < 0.2f * tot) { b->pads_ok = 0; return; }
    b->pads_ch.root = br; b->pads_ch.third = bq ? 3 : 4; b->pads_ch.fifth = 7; b->pads_ch.sev = -1;
    b->pads_ok = 1;
}
void md_band_get(const MdBand *b, MdBandSet *out) { *out = b->set; }

/* startMusic: the bar count restarts, so the old notes go (they would be caught by mistake) */
void md_band_reset(MdBand *b)
{
    b->step = 0; b->bar = 0;
    b->arr_i = b->intensity; b->has_arr = 1;
    b->fill = FILL_NONE; memset(b->hold, 0, sizeof b->hold); b->nfades = 0; b->acoustic_next = 0;
    memset(b->lay_fade_d, 0, sizeof b->lay_fade_d);
    b->ncap = 0; b->cap_head = 0;
    b->orn_bar = -1; b->orn_n = 0; b->hat_trip = 0;
    b->sub_bar = -1; b->pads_ok = 0; b->pad_sig = 0;
    if (b->jam_on) { b->jam_last -= b->jam_start; b->jam_start = 0; }   /* your chords go on, from the top */
    start_voices(b);
}

/* updateState in steady mode (js/04-game.js), a step at a time, then playStep */
void md_band_step(MdBand *b, MdEngine *e, double t, int step, int bar, int on)
{
    float dt = 60.0f / b->pl.bpm / 4, I = b->pl.inten, filt = 0.3f + 0.7f * b->pl.inten;
    b->e = e; b->cur_t = t; b->step = step; b->bar = bar;
    b->intensity += (I - b->intensity) * (dt * 1.5f < 1 ? dt * 1.5f : 1);
    b->filter += (filt - b->filter) * (dt * 2 < 1 ? dt * 2 : 1);
    e->st.filter = b->filter;
    if (on) play_step(b, t);
}

/* barTick: evolution, acoustic moments, chord journeys */
void md_band_bar(MdBand *b, int bar)
{
    Voice *r = &b->rise;
    int at_phrase;
    b->bar = bar; b->step = 0;
    r->age++;
    r->level = clampf(0.1f + 0.9f * powf((float)r->age / (b->pl.evo > 0 ? b->pl.evo : 1), 1.6f), 0.1f, 1);
    if (r->age % 2 == 0) { Motif m; mutate(b, &r->motif, clampf(0.25f * sfac(b), 0, 0.95f), &m); r->motif = m; r->has_b = r->has_c = 0; }
    if (b->has_out) { b->out.fade *= 0.55f; if (b->out.fade < 0.03f) b->has_out = 0; }
    at_phrase = bar % 8 == 0;
    if (bar % 2 == 0 && b->set.blend > 0 && b->set.blend < 1) blend_draw(b);   /* the style's patterns, for the next 2 bars */
    if (at_phrase && r->age >= b->pl.evo) swap_voices(b);
    if (b->pl.brain && b->pl.surprise > 0.4f && rnd01(b) < (b->pl.surprise - 0.4f) * 0.35f)   /* surprise: the lead leaps */
        b->lead.deg += (rnd01(b) < 0.5f ? -1 : 1) * (3 + pick_n(b, 3));
    if (b->pl.surprise > 0.5f && !follow_src(b, bar) && rnd01(b) < (b->pl.surprise - 0.5f) * 0.5f) {   /* and another chord, for a bar */
        int e = PROGS[b->prog_idx][((bar % 8) + 8) % 8], d = e >= 100 ? e - 100 : e;
        b->sub_e = fmod7(d + (rnd01(b) < 0.5f ? 2 : 5)); b->sub_bar = bar;
    }
    if (b->acoustic > 0) { b->acoustic--; if (b->acoustic == 0) { b->last_was_acoustic = 1; flash(b, "Slamming back in"); } }
    else if (b->pl.brain ? b->acoustic_next && at_phrase
                          : at_phrase && bar > 0 && b->pl.ac_freq > 0 && rnd01(b) < b->pl.ac_freq * 0.35f && b->intensity < 0.9f) {
        b->acoustic_next = 0; b->acoustic = 8; flash(b, "Acoustic moment");
    } else if (b->pl.brain && bar % 8 == 7 && b->pl.ac_freq > 0 && rnd01(b) < b->pl.ac_freq * 0.35f && b->intensity < 0.9f) b->acoustic_next = 1;
    conduct_bar(b);
    if (at_phrase && bar > 0 && rnd01(b) < b->pl.prog_evo) b->prog_idx = (b->prog_idx + 1 + (int)(rnd01(b) * (NPROG - 1))) % NPROG;
}

void md_band_info(const MdBand *b, MdBandInfo *o)
{
    int on[5];
    float I = b->pl.brain && b->has_arr ? b->arr_i : b->intensity;
    memset(o, 0, sizeof *o);
    snprintf(o->chord, sizeof o->chord, "%s", b->chord_name);
    { Chord nx = chord_at(b, b->bar + 1); chord_label(b, &nx, o->next, sizeof o->next); }
    o->section = b->acoustic > 0 ? "Acoustic moment" : b->intensity < 0.3f ? "Calm" : b->intensity < 0.55f ? "Build" : b->intensity < 0.8f ? "Battle" : "Full assault";
    o->energy = b->intensity; o->arranged = I;
    o->lead = lead_name(b, b->lead.inst); o->rise = lead_name(b, b->rise.inst); o->rise_level = b->rise.level;
    o->acoustic = b->acoustic; o->fill = b->fill;
    layers_at(b, I, on);
    if (b->acoustic > 0) o->layers = (1u << MD_LAY_ACOUSTIC) | (1u << MD_LAY_LEAD) | (1u << MD_LAY_PAD) | (1u << MD_LAY_BASS);
    else {
        o->layers = 1u << MD_LAY_PAD;
        if (on[P_DRUMS]) o->layers |= 1u << MD_LAY_DRUMS;
        if (on[P_BASS]) o->layers |= 1u << MD_LAY_BASS;
        if (on[P_MEL]) o->layers |= (1u << MD_LAY_LEAD) | (1u << MD_LAY_RISE);
        if (on[P_ARP]) o->layers |= 1u << MD_LAY_ARP;
        if (on[P_GUITAR]) o->layers |= 1u << MD_LAY_GUITAR;
    }
    o->following = follow_src(b, b->bar);
    if (o->following == 2) o->next[0] = 0;   /* (the pads' next chord isn't known until their next bar) */
    if (b->pl.follow && b->jam_on) {   /* your chords as the band loops them, a change at a time */
        int L = jam_len(b), i, n = 0;
        char nm[12], prev[12] = "";
        for (i = 0; i < L; i++) {
            FChord f = jam_at(b, b->jam_start + i);
            fchord_name(&f, nm, sizeof nm);
            if (!strcmp(nm, prev)) continue;
            n += snprintf(o->prog + n, sizeof o->prog - (size_t)n, "%s%s", n ? " " : "", nm);
            if (n >= (int)sizeof o->prog) break;
            strcpy(prev, nm);
        }
    }
    o->msgs = b->msgs; o->msg = b->msg ? b->msg : "";
}

int md_band_notes(const MdBand *b, int from, MdBandNote *out, int max)
{
    int n = 0, i, start = (b->cap_head - b->ncap + CAP_N) % CAP_N, first = b->ncap;
    /* the newest notes that fit in max, oldest of them first */
    for (i = b->ncap - 1; i >= 0; i--) {
        const Cap *c = &b->cap[(start + i) % CAP_N];
        if (c->abs < from || b->ncap - i > max) break;
        first = i;
    }
    for (i = first; i < b->ncap && n < max; i++) {
        const Cap *c = &b->cap[(start + i) % CAP_N];
        if (c->abs < from) continue;
        out[n].abs = c->abs; out[n].lane = c->lane; out[n].kind = c->kind; out[n].m = c->m; out[n].d = c->d; out[n].v = c->v;
        n++;
    }
    return n;
}

const char *md_band_kind_name(int kind) { return kind >= 0 && kind < K_N ? KIND_NAME[kind] : "?"; }

/* ---------------------------------------------------------------- catchBars */
typedef struct { char *p; size_t n, cap; int bad; } Buf;
static void put(Buf *b, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;
static void put(Buf *b, const char *fmt, ...)
{
    va_list ap;
    int k;
    if (b->bad) return;
    for (;;) {
        size_t room = b->cap - b->n;
        va_start(ap, fmt);
        k = vsnprintf(b->p ? b->p + b->n : NULL, b->p ? room : 0, fmt, ap);
        va_end(ap);
        if (k < 0) { b->bad = 1; return; }
        if (b->p && (size_t)k < room) { b->n += (size_t)k; return; }
        {
            size_t nc = (b->cap ? b->cap * 2 : 4096) + (size_t)k;
            char *q = (char *)realloc(b->p, nc);
            if (!q) { b->bad = 1; return; }
            b->p = q; b->cap = nc;
        }
    }
}
/* a number as JavaScript writes it (shortest form that reads back the same, as a float) */
static void put_num(Buf *b, double x)
{
    char t[32];
    int prec;
    if (x == floor(x) && fabs(x) < 1e15) { put(b, "%.0f", x); return; }
    for (prec = 1; prec <= 17; prec++) { snprintf(t, sizeof t, "%.*g", prec, x); if ((float)strtod(t, NULL) == (float)x) break; }
    put(b, "%s", t);
}
static void put_str(Buf *b, const char *s)
{
    put(b, "\"");
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') put(b, "\\%c", c);
        else if (c < 0x20) put(b, "\\u%04x", c);
        else put(b, "%c", c);
    }
    put(b, "\"");
}

char *md_band_catch(const MdBand *b, int bars, int bar, const char *name, size_t *len, char *err, size_t errlen)
{
    static const char *const SCALES[6] = { "aeolian", "harmonic", "phrygian", "dorian", "mixolydian", "ionian" };
    const MdBandSet *S = &b->pl;
    int end = bar, start = bar - bars < 0 ? 0 : bar - bars, a0, a1, lane, i, any = 0, first;
    int start_i = (b->cap_head - b->ncap + CAP_N) % CAP_N;
    unsigned has = 0;
    Buf o = { 0 };
    if (len) *len = 0;
    if (end - start < 1) { snprintf(err, errlen, "Let it play a bar first"); return NULL; }
    a0 = start * 16; a1 = end * 16;
    for (i = 0; i < b->ncap; i++) { const Cap *c = &b->cap[(start_i + i) % CAP_N]; if (c->abs >= a0 && c->abs < a1) has |= 1u << c->lane; }
    if (!has) { snprintf(err, errlen, "Nothing played in those bars"); return NULL; }
    put(&o, "{\"name\":"); put_str(&o, name ? name : "Catch");
    put(&o, ",\"bars\":%d,\"key\":%d,\"scale\":\"%s\",\"bpm\":", end - start, S->key, SCALES[S->scale >= 0 && S->scale < 6 ? S->scale : 0]);
    put_num(&o, S->bpm);
    put(&o, ",\"chords\":[");
    {   /* chordLabel(chordAt(b)) for each bar: as the chord loop is now */
        int k;
        for (k = start; k < end; k++) { char lab[8]; Chord c = chord_at(b, k); chord_label(b, &c, lab, sizeof lab); put(&o, "%s\"%s\"", k > start ? "," : "", lab); }
    }
    put(&o, "],\"layers\":{");
    /* layers in the order they were first played (Object.keys order), each in time order */
    {
        int order[NLANE], no = 0, k;
        for (i = 0; i < b->ncap; i++) {
            const Cap *c = &b->cap[(start_i + i) % CAP_N];
            if (c->abs < a0 || c->abs >= a1) continue;
            for (k = 0; k < no && order[k] != c->lane; k++) {}
            if (k == no) order[no++] = c->lane;
        }
        for (k = 0; k < no; k++) {
            lane = order[k]; first = 1;
            put(&o, "%s\"%s\":[", k ? "," : "", LANE_NAME[lane]);
            for (i = 0; i < b->ncap; i++) {
                const Cap *c = &b->cap[(start_i + i) % CAP_N];
                if (c->abs < a0 || c->abs >= a1 || c->lane != lane) continue;
                put(&o, "%s{\"lane\":\"%s\",\"kind\":\"%s\",\"m\":%d,\"d\":", first ? "" : ",", LANE_NAME[lane], KIND_NAME[c->kind], c->m);
                put_num(&o, c->d); put(&o, ",\"v\":"); put_num(&o, c->v);
                /* the sound (rec's snd), then the extras */
                if (lane == MD_LAY_DRUMS) { put(&o, ",\"kit\":"); put_str(&o, S->kit); }
                else if (c->kind == K_PAD) { put(&o, ",\"inst\":"); put_str(&o, S->pad); }
                else if (c->kind == K_ARP) { put(&o, ",\"inst\":"); put_str(&o, S->arp[0] ? S->arp : "square"); }
                else if (c->kind == K_PLUCK) { put(&o, ",\"inst\":"); put_str(&o, S->ac[0] ? S->ac : "pluck"); }
                else if (c->kind == K_PC && S->tone[0]) { put(&o, ",\"tone\":"); put_str(&o, S->tone); }
                if (c->kind == K_HAT && (c->flags & CF_HASOPEN)) put(&o, ",\"open\":%s", (c->flags & CF_OPEN) ? "true" : "false");
                if (c->kind == K_BASS) { put(&o, ",\"style\":"); put_str(&o, S->bass_name); }
                if (c->kind == K_PC) put(&o, ",\"mute\":%s", (c->flags & CF_MUTE) ? "true" : "false");
                if (c->kind == K_STRUM) {
                    int j;
                    put(&o, ",\"inst\":\"%s\",\"ivs\":[", md_inst_name((MdInst)c->inst));
                    for (j = 0; j < c->nivs; j++) put(&o, "%s%d", j ? "," : "", c->ivs[j]);
                    put(&o, "]");
                }
                if (c->kind == K_MEL) {
                    put(&o, ",\"inst\":"); put_str(&o, (c->flags & CF_PLUCK) ? "pluck" : lead_name(b, c->inst));
                    put(&o, ",\"under\":%s,\"lvl\":", (c->flags & CF_UNDER) ? "true" : "false");
                    put_num(&o, c->lvl);
                }
                put(&o, ",\"rel\":%d}", c->abs - a0);
                first = 0; any = 1;
            }
            put(&o, "]");
        }
    }
    put(&o, "},\"keep\":{");
    {
        int k;
        {   /* the same order as layers */
            int order[NLANE], no = 0;
            for (i = 0; i < b->ncap; i++) {
                const Cap *c = &b->cap[(start_i + i) % CAP_N];
                if (c->abs < a0 || c->abs >= a1) continue;
                for (k = 0; k < no && order[k] != c->lane; k++) {}
                if (k == no) order[no++] = c->lane;
            }
            for (k = 0; k < no; k++) put(&o, "%s\"%s\":true", k ? "," : "", LANE_NAME[order[k]]);
        }
    }
    put(&o, "},\"stars\":0}");
    if (o.bad || !any) { free(o.p); snprintf(err, errlen, o.bad ? "Out of memory" : "Nothing played in those bars"); return NULL; }
    if (len) *len = o.n;
    return o.p;
}
