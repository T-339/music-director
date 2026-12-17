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
enum { SRC_SINE, SRC_SAW, SRC_SQUARE, SRC_TRI, SRC_NOISE, SRC_KS, SRC_SAMPLE };
enum { KS_PLUCK, KS_SOFT, KS_BRIGHT };
enum { FT_LOWPASS, FT_HIGHPASS, FT_BANDPASS, FT_PEAKING, FT_HIGHSHELF, FT_LOWSHELF };

typedef struct {
    int type;
    float q, gain_db;
    MdParam freq;
    float last_f;            /* coefficients are recalculated only when the frequency moves */
    float cq, cgain, ql, A;  /* q and gain_db as last seen, and what they work out to (saves pow) */
    float b0, b1, b2, a1, a2, z1, z2;
    /* the same filter in fixed point (see filter_block): coefficients b0 b1 b2 -a1 -a2 in Q28, the last two
       inputs and outputs in Q24, and the bits the last shift dropped (fed into the next sample) */
    int32_t qc[5], x1, x2, y1, y2;
    uint32_t err;
    unsigned char q_ok, q_state;   /* coefficients fit in Q28; which kind of state is live: 0 none, 1 float, 2 fixed */
} MdFilter;

void md_filter_init(MdFilter *f, int type, float freq, float q);
void md_filter_coefs(MdFilter *f, float freq, int sr);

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
#define MD_NBUF (DEST_COUNT)

/* The two sound paths: the band's (buildGraph) and the pads' own (buildPadGraph in js/29-padbus.js). */
enum { MD_GRAPH_BAND, MD_GRAPH_PADS, MD_NGRAPH };
#define MD_MAX_STRIPS 16     /* pad channel strips sounding at once (one per pad and destination) */

typedef struct MdVoice {
    int active;
    int64_t start, stop;     /* in samples */
    int graph, dest;
    int strip;               /* a pad's channel strip it plays through, or -1 */
    float tune;              /* its pitch times this (md_note_tune: the pitch shifter's Fine; 1 otherwise) */
    int meter;               /* the level meter it shows on (MD_METER_PAD + pad, MD_METER_LAY + layer), or -1 */
    int panned; float pan_l, pan_r;
    float dry;               /* level into the destination only (a strum's per-string gain); sends are not scaled */
    float dry_mul;           /* the same again, set by the caller for the note (md_note_dry) */
    float send_scale;        /* the sends' level: a pad's volume, when it has its own channel strip */
    int dry_lp_on; MdFilter dry_lp;   /* a low-pass on the way into the destination only (a melody played under) */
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
    /* 32-bit counts and a whole-sample read position plus a fraction: 64-bit numbers and doubles converted every sample
       are library calls on the RG280V's 32-bit chip, hundreds of cycles each */
    int ks_variant, ks_p, ks_idx, ks_len, ks_i;
    float ks_last, ks_lp, ks_damp;
    float ks_prev_out, ks_cur_out, ks_fr; int ks_k, ks_gen;
    MdParam ks_rate;
    float *ks_ring;
    uint32_t rng;
    float last_env, last_trem;
    float sub;               /* start sample minus the exact start time, in samples (0 to 1) */
    /* a recording (SRC_SAMPLE, md_gm.c): an AudioBufferSourceNode with a playback rate and a loop */
    const int16_t *smp; uint32_t smp_len, smp_ls, smp_le, smp_pos; int smp_loop, smp_done, smp_hq;
    float smp_frac, smp_inc;
    int fdet_on; float fdet_base; MdParam fdet;   /* the first filter's frequency, and its detune in cents */
    double rel_t;            /* a recording's note: when it lets go (from then on it may end once it is silent) */
    int choke; double t_on;  /* exclusive class (an open hi-hat cut off by the next closed one), and its start */
    int tag;                 /* md_note_tag's number when it started (0: none), for md_release_tag */
} MdVoice;

/* One sound path: layer channels, sidechain ducks, guitar drive and cabinet, echo, and the sends into the
 * shared reverbs. The band's follows the settings; the pads' has the factory settings (PAD_FX_DEFAULT). */
typedef struct MdGraph {
    MdSettings st;           /* what its notes play with: st.fx and st.gate (inPadCtx swaps these) */
    float lay_gain[MD_LAY_COUNT];
    float out_gain;          /* the pads: the Pads volume (the bus, and the sends into the reverbs) */
    /* per-block mix buffers: each destination is stereo */
    float bufL[MD_NBUF][MD_BLOCK], bufR[MD_NBUF][MD_BLOCK];
    float verb_in[MD_BLOCK], gate_in[MD_BLOCK], dly_in[MD_BLOCK];
    int lay_strips;          /* the band: each layer ends in its channel strip's StereoPanner (buildLayerStrips) */
    unsigned char lay_stereo[MD_LAY_COUNT];   /* this block, the layer has a panned (stereo) note in it */
    MdFilter lay_hp[8][2];   /* the band: the mixer's low cut after each layer strip, 10 Hz with auto mix off (22-mix.js) */
    float verb_in_r[MD_BLOCK]; int verb_stereo;   /* a channel strip's reverb send is stereo: verb_in is then the left */
    /* which of those have anything in them this block (the rest are left at zero and skipped) */
    unsigned char touched[MD_NBUF]; int verb_touched, gate_touched, dly_touched;
    int guitar_hold;         /* samples the guitar's drive and cabinet keep running after the last input */
    MdParam duck, duck_pad;
    MdCurve drive_curve, lead_curve;
    float drive_tab[2048], lead_tab[2048];
    MdFilter cab, cab2;
    float verb_in_gain, gate_in_gain;
    float *dly_line; int dly_len, dly_pos; float dly_frac;   /* echo time in samples = dly_len + dly_frac */
    float dly_fbq[128]; int dly_q;   /* the feedback arrives one 128-sample block late, as in Chromium's loop */
    float dly_in_gain, dly_fb; MdFilter dly_lp;
    int dly_quiet;           /* samples since the echo last had anything audible in it */
    int quiet;               /* samples since anything reached this path's compressor (skipped after a second) */
} MdGraph;

/* A pad's own channel strip (padRig in js/09-pads.js): EQ, drive, tone, volume, pan, and sends. */
typedef struct MdStrip {
    int used, owner, graph, dest;
    MdPadFx fx;
    int stereo;              /* a panned (stereo) voice reached it this block: Chromium's panner then works in stereo */
    int touched, hold;
    MdFilter low[2], mid[2], high[2], tone[2];
    int drv_on; float drv_amt; float drv_tab[2048];
    float L[MD_BLOCK], R[MD_BLOCK];
    MdFxChain fxc; int fxc_on;   /* its effect slots (md_note_chain; md_fx.c runs them when md_fx_reserve was called) */
    int fx_reset;                /* the slots' state is to start afresh (a new strip, or types changed) */
} MdStrip;

struct MdEngine {
    int sr;
    int64_t now;             /* samples rendered */
    MdSettings st;           /* the settings the next notes play with (their sound path's) */
    uint32_t rng;
    uint32_t seed0;   /* the seed md_create was given: the strings use it so one seed always gives the same strings */

    MdVoice *voices; int nvoices;
    float *ks_pool;
    MdStats stats;

    MdGraph g[MD_NGRAPH];
    int cur;                 /* the sound path new notes go into */
    int ctx_strip_owner; MdPadFx ctx_fx;   /* the channel strip new notes go through (owner -1: none) */
    int ctx_meter;                         /* the pad new notes are for (md_route_pads), or -1 */
    float meter[MD_METERS];                /* the loudest each meter has been since md_meters read it */
    unsigned meter_blk;                    /* blocks rendered: the meters look at every fourth */
    double lay_pow[8]; int lay_n[8];       /* each band layer's loudness after its level and strip, before Auto mix (md_lay_loudness) */
    float lay_wx[8], lay_wy[8], lay_wl[8]; /* the loudness's weighting: a low cut (so the bass isn't over-counted) and a lift
                                              above 1.5 kHz, as the phone's K-weighting */
    float lay_trim[8], lay_wc;             /* Auto mix's ride on each band layer, after its strip (md_set_lay_trim) */
    float ctx_dry; float ctx_dry_lp;       /* md_note_dry */
    int ctx_pan_on; float ctx_pan;          /* md_note_pan */
    float ctx_send;                        /* md_note_sends */
    int ctx_tag;                           /* md_note_tag */
    MdFxChain ctx_chain; int ctx_chain_on; /* md_note_chain */
    float ctx_tune;                        /* md_note_tune, as a ratio */
    struct MdFxRig *fx;                    /* the effects' memory and state (md_fx_reserve), NULL without */
    MdStrip strips[MD_MAX_STRIPS];
    MdStrip lay_strip[8]; int lay_fx_on[8];   /* the band's layer strips' settings (st.layFx; buildLayerStrips) */

    MdCurve crush_curve, grit_curve, ind_curve;
    float crush_tab[1024], grit_tab[2048], ind_tab[2048];
    MdFilter warmL, warmR;

    struct MdVerb {
        MdFilter pre, pre_r;
        float *line[4], *line_r[4]; int len[4], size[4], pos[4];   /* each loop is len + 128 samples round: see verb_block */
        MdFilter lp[4], lp_r[4];
        float fb[4], pl[4], pr[4];
        float sm[4][4];                               /* stereo in: each tap's StereoPanner as L->L, L->R, R->L, R->R */
        int stereo;                                   /* running in stereo (a pad's channel strip is sending to it) */
        int upmix;                                    /* its input is always stereo: a mono send comes in on both sides */
        float ul[4], ur[4];                           /* each tap's gains for that (the same signal on both sides) */
        float out;
        int idle;                                     /* silent with nothing coming in: skipped */
    } verb, gate_verb;

    struct MdComp {
        float lin_thr, slope, k, knee_thr, knee_thr_db, yknee_thr_db, makeup;
        float att, rel, gain;
        float *dl, *dr; int dlen, dpos;
        float gtab[1025], gx0, gstep_inv, gxmax;      /* target gain against level, lin_thr to gxmax */
    } comp, lim, glue;
    float master;
    /* the song's master stage (md_set_master): EQ, glue, loudness into the limiter, width; skipped while flat */
    MdMaster mst; int mst_on, mst_inited; float mst_gain; MdFilter mlo[2], mmid[2], mhi[2];

    /* The handheld's own sound (md_set_output): a diffused reverb in place of the web app's four-loop one, samples
       read on a curve rather than straight lines, and the last stage before the speaker or headphones (md_output). */
    int hh, spk;
    struct MdRoom {
        float *mem; int total;                        /* every line below, in one allocation */
        float in_lp, in_a;                            /* the input's lowpass */
        float *pre; int pre_len, pre_pos;             /* pre-delay */
        float *ap[4]; int ap_len[4], ap_pos[4];       /* the diffusers */
        float *ln[8]; int ln_len[8], ln_size[8], ln_pos[8];   /* the eight loops */
        float g[8], lp[8], damp;                      /* each loop's decay, its damping filter's state, the damping */
        float mod_ph, mod_inc, mod_depth;             /* two loops' lengths drift a little, so the tail doesn't ring */
        float out;
        int idle;
    } room, gate_room;
    struct MdOutStage {
        MdFilter hp1, hp2;                            /* the speaker's low cut: two filters, 24 dB an octave */
        struct MdComp comp;                           /* the speaker's levelling */
        uint32_t rng;                                 /* dither */
    } outst;
};

#define MD_G(e) (&(e)->g[(e)->cur])   /* the sound path new notes go into */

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

/* ---------------------------------------------------------------- the effect slots (md_fx.c) */
#define MD_FX_BUF 32768      /* each slot's delay line, per side: about 1 s at 32 kHz */
typedef struct {
    int type, fill, wpos;    /* what it was set up for; samples written since then (older reads give 0); where the next goes */
    float *buf[2];
    float ph, ph2, rd, sp, env, g, h[2], z[2][8];
    int cnt, mode, seg;
    int64_t at;
    MdFilter f[2], f2[2], f3[2];
} MdFxSlotSt;
struct MdFxRig {
    MdFxSlotSt st[MD_MAX_STRIPS + 1][MD_FX_SLOTS];   /* one set per strip, and one for md_fx_test */
    float *mem;
    struct MdRoom rv[3];                             /* the shared reverbs: room, hall, plate */
    float vin[3][2][MD_BLOCK]; int vtouched[3];      /* what the slots send to them this block */
    double bar0; float bpm;                          /* md_fx_clock: a bar's first sample, and the tempo */
    int64_t kick[8];                                 /* planned kicks (samples), for the pump */
    int64_t last_kick;
    int limit, live;
    float sn[1025];                                  /* a sine table for the wobbles */
};
void md_fx_strip(MdEngine *e, int strip, MdStrip *s, int n);   /* the strip's chain on its L and R */
void md_fx_kick(MdEngine *e, double t);
int md_fx_rooms(MdEngine *e, float *L, float *R, int n);        /* the shared reverbs added into the pads' bus; 1 if any sounded */
int md_fx_tail(const MdFxChain *c);                              /* the chain rings on after the notes (echo...) */
void md_filter_run(MdFilter *f, float *buf, int n);             /* filter_block, fixed point where it can */
int md_room_init(struct MdRoom *r, int sr, float sec, int bright);
void md_room_block(struct MdRoom *r, const float *in, const float *in_r, int has_in, float *L, float *R, int n);

/* sampled sounds (md_gm.c). gmNote: 1 if it played, 0 if the sound isn't ready (play the stand-in). */
int md_gm_note(MdEngine *e, int code, int dest, double t, float m, double d, float v, float gain, int verb, float dry, int kit);
int md_gm_standin(int code, int lane);   /* gmStandIn: lane 0 melody (MdInst), 1 pad, 2 bass, 3 drums */

#endif
