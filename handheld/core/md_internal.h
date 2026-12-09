/* md_internal.h: md-core's insides, shared by md_engine.c and md_inst.c. Not part of the API. */
#ifndef MD_INTERNAL_H
#define MD_INTERNAL_H

#include "md_core.h"

#define MD_BLOCK 64          /* parameters are worked out once per block of this many frames */
#define MD_MAX_SRC 7         /* oscillators (or noise, or a string) in one voice */
#define MD_MAX_FILT 3
#define MD_MAX_PEV 6         /* automation events per parameter */
#define MD_KS_MAX 2048       /* longest plucked-string period, in samples */

/* ---------------------------------------------------------------- automation (AudioParam) */
enum { EV_SET, EV_LIN, EV_EXP, EV_TARGET };
typedef struct { double time; float value, tc; int type; } MdPEv;
typedef struct {
    double base_t;           /* the value is known from this time on ... */
    float base_v;            /* ... starting from this value */
    int base_target;         /* 1: moving towards tgt with time constant tc (setTargetAtTime) */
    float tgt, tc;
    int n;
    MdPEv ev[MD_MAX_PEV];    /* future events, in time order */
} MdParam;

void md_param_init(MdParam *p, float v);
void md_param_set(MdParam *p, double t, float v);                 /* setValueAtTime */
void md_param_lin(MdParam *p, double t, float v);                 /* linearRampToValueAtTime */
void md_param_exp(MdParam *p, double t, float v);                 /* exponentialRampToValueAtTime */
void md_param_target(MdParam *p, double t, float v, float tc);    /* setTargetAtTime */
void md_param_cancel(MdParam *p, double t);                       /* cancelScheduledValues */
float md_param_get(MdParam *p, double t);                         /* value at t (t must not go backwards) */

/* ---------------------------------------------------------------- building blocks */
enum { SRC_SINE, SRC_SAW, SRC_SQUARE, SRC_TRI, SRC_NOISE, SRC_KS };
enum { KS_PLUCK, KS_SOFT, KS_BRIGHT };
enum { FT_LOWPASS, FT_HIGHPASS, FT_BANDPASS, FT_PEAKING, FT_HIGHSHELF, FT_LOWSHELF };

typedef struct {
    int type;
    float q, gain_db;
    MdParam freq;
    float last_f;            /* coefficients are recalculated only when the frequency moves */
    float cq, cgain, ql, A;  /* q and gain_db as last seen, and what they work out to (saves pow) */
    float b0, b1, b2, a1, a2, z1, z2;
} MdFilter;

void md_filter_init(MdFilter *f, int type, float freq, float q);
void md_filter_coefs(MdFilter *f, float freq, int sr);
static inline float md_filter_run(MdFilter *f, float x)
{
    float y = f->b0 * x + f->z1;
    f->z1 = f->b1 * x - f->a1 * y + f->z2;
    f->z2 = f->b2 * x - f->a2 * y;
    return y;
}

typedef struct { const float *c; int n; } MdCurve;   /* waveshaper curve */
static inline float md_shape(MdCurve cv, float x)
{
    float v = (cv.n - 1) * 0.5f * (x + 1.0f);
    int k;
    if (v <= 0.0f) return cv.c[0];
    if (v >= (float)(cv.n - 1)) return cv.c[cv.n - 1];
    k = (int)v;
    return cv.c[k] + (cv.c[k + 1] - cv.c[k]) * (v - (float)k);
}

typedef struct {
    int type;
    int route;               /* 0: through the voice's shaper and filters, 1: straight to the envelope */
    float ratio;             /* frequency = pitch * ratio * 2^(cents/1200) */
    float cents;
    float gain;
    int vib;                 /* follows the voice's vibrato */
    float phase;             /* noise: the next noise sample */
    float frac;              /* noise: how far between two samples it started (see md_voice_new) */
} MdSrc;

/* Destinations a voice can play into. */
enum { DEST_LAYER0 = 0, DEST_DUCK = MD_LAY_COUNT, DEST_DUCKPAD, DEST_GUITARIN, DEST_COUNT };

typedef struct MdVoice {
    int active;
    int64_t start, stop;     /* in samples */
    int dest;
    int panned; float pan_l, pan_r;
    float dry;               /* level into the destination only (a strum's per-string gain); sends are not scaled */
    MdSrc src[MD_MAX_SRC]; int nsrc;
    MdParam pitch;           /* Hz */
    float vib_rate; float vib_phase; MdParam vib_depth;   /* cents */
    float trem_rate, trem_depth; float trem_phase;         /* gain x (1 + depth * sine) */
    float pre;               /* gain before the shaper */
    MdCurve shape; int shape_after_env; float post;          /* shaper; gain after it */
    MdFilter f[MD_MAX_FILT]; int nf; int fpar; float fgain[MD_MAX_FILT];   /* series, or parallel with gains */
    float postA, postB;      /* levels of the two routes into the envelope */
    MdParam env;             /* main level */
    MdParam send_verb, send_dly, send_gate;
    /* plucked string (Karplus-Strong), run live */
    int ks_variant, ks_p, ks_idx, ks_len; int64_t ks_i;
    float ks_last, ks_lp, ks_damp;
    float ks_prev_out, ks_cur_out; double ks_pos; int64_t ks_gen;
    MdParam ks_rate;
    float *ks_ring;
    uint32_t rng;
    float last_env, last_trem;
    float sub;               /* start sample minus the exact start time, in samples (0 to 1) */
} MdVoice;

#define MD_NBUF (DEST_COUNT)

struct MdEngine {
    int sr;
    int64_t now;             /* samples rendered */
    MdSettings st;
    uint32_t rng;
    uint32_t seed0;   /* the seed md_create was given: the strings use it so one seed always gives the same strings */

    MdVoice *voices; int nvoices;
    float *ks_pool;
    MdStats stats;

    /* per-block mix buffers: each destination is stereo */
    float bufL[MD_NBUF][MD_BLOCK], bufR[MD_NBUF][MD_BLOCK];
    float verb_in[MD_BLOCK], gate_in[MD_BLOCK], dly_in[MD_BLOCK];
    /* which of those have anything in them this block (the rest are left at zero and skipped) */
    unsigned char touched[MD_NBUF]; int verb_touched, gate_touched, dly_touched;
    int dly_quiet;           /* samples since the echo last had anything audible in it */
    int guitar_hold;         /* samples the guitar's drive and cabinet keep running after the last input */

    /* the graph (buildGraph) */
    float lay_gain[MD_LAY_COUNT];
    MdParam duck, duck_pad;
    MdCurve drive_curve, lead_curve, crush_curve, grit_curve, ind_curve;
    float drive_tab[2048], lead_tab[2048], crush_tab[1024], grit_tab[2048], ind_tab[2048];
    MdFilter cab, cab2;
    MdFilter warmL, warmR;

    struct MdVerb {
        MdFilter pre;
        float *line[4]; int len[4], size[4], pos[4];   /* each loop is len + 128 samples round: see verb_run */
        MdFilter lp[4];
        float fb[4], pl[4], pr[4];
        float out;
        int idle;                                     /* silent with nothing coming in: skipped */
    } verb, gate_verb;
    float verb_in_gain;

    float *dly_line; int dly_len, dly_pos; float dly_frac;   /* echo time in samples = dly_len + dly_frac */
    float dly_fbq[128]; int dly_q;   /* the feedback arrives one 128-sample block late, as in Chromium's loop */
    float dly_in_gain, dly_fb; MdFilter dly_lp; float dly_last;

    struct MdComp {
        float lin_thr, slope, k, knee_thr, knee_thr_db, yknee_thr_db, makeup;
        float att, rel, gain;
        float *dl, *dr; int dlen, dpos;
        float gtab[1025], gx0, gstep_inv, gxmax;      /* target gain against level, lin_thr to gxmax */
    } comp, lim;
    float master;
};

/* helpers for md_inst.c */
float md_rand(MdEngine *e);                 /* 0..1 */
float md_rnd(MdEngine *e, float a, float b);
float md_mtof(float m);
MdVoice *md_voice_new(MdEngine *e, double t, double stop, int dest);
void md_voice_add_src(MdVoice *v, int type, float ratio, float cents, float gain, int route, int vib);
MdFilter *md_voice_add_filter(MdVoice *v, int type, float freq, float q);
void md_voice_pan(MdEngine *e, MdVoice *v, float p);       /* pan(dest, p): p * width */
void md_voice_ks(MdEngine *e, MdVoice *v, int m, int variant);
void md_env(MdParam *g, double t, float a, float peak, float d, float sus, float rel, double end);
void md_duck(MdEngine *e, double t);

#endif
