/* md_inst.c: every instrument, ported from js/01-audio.js (the "Lighter sound" versions).
 * Each function mirrors its JavaScript original line by line: same oscillators, filters,
 * envelopes, levels and effect sends. Comments name the original. */
#include "md_internal.h"

#include <math.h>
#include <string.h>

static float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
static double maxd(double a, double b) { return a > b ? a : b; }
static double mind(double a, double b) { return a < b ? a : b; }

/* osc(type, f, t, end, det): each recipe sets how long oscillators run after the note (OSC_TAIL). */
static MdVoice *voice(MdEngine *e, double t, double end, double tail, int dest, float hz, float dry)
{
    MdVoice *v = md_voice_new(e, t, end + tail, dest);
    if (!v) return NULL;
    md_param_init(&v->pitch, hz);
    v->dry = dry;
    return v;
}

/* noiseHit(t, dest, type, f, q, peak, dec) */
static MdVoice *noise_hit(MdEngine *e, double t, int dest, int type, float f, float q, float peak, double dec, float dry)
{
    MdVoice *v = md_voice_new(e, t, t + dec + 0.05, dest);
    if (!v) return NULL;
    v->dry = dry;
    md_voice_add_src(v, SRC_NOISE, 1, 0, 1, 0, 0);
    md_voice_add_filter(v, type, f, q);
    md_param_set(&v->env, t, peak);
    md_param_exp(&v->env, t + dec, 0.0001f);
    return v;
}

/* metalHit(t, dest, v, dec, base): inharmonic squares, like struck metal */
static MdVoice *metal_hit(MdEngine *e, double t, int dest, float vel, double dec, float base, float dry)
{
    static const float r[3] = { 1.0f, 1.48f, 2.21f };
    MdVoice *v = voice(e, t, t + dec + 0.05, 0.02, dest, base, dry);
    int k;
    if (!v) return NULL;
    for (k = 0; k < 3; k++) md_voice_add_src(v, SRC_SQUARE, r[k], 0, 1, 0, 0);
    md_voice_add_filter(v, FT_HIGHPASS, 5000, 1);
    md_param_set(&v->env, t, 0.06f * vel);
    md_param_exp(&v->env, t + dec, 0.0001f);
    return v;
}

static void sends(MdVoice *v, float verb, float dly)
{
    if (!v) return;
    md_param_init(&v->send_verb, verb);
    md_param_init(&v->send_dly, dly);
}

/* vibrato: osc('sine', rate) -> gain -> each oscillator's detune */
static void vibrato(MdVoice *v, float rate, float depth)
{
    v->vib_rate = rate;
    md_param_init(&v->vib_depth, depth);
}

/* ---------------------------------------------------------------- INST: melodic voices */
static void inst_play(MdEngine *e, MdInst inst, int dest, double t, int m, double d, float vel, float dry)
{
    float hz = md_mtof((float)m);
    MdVoice *v;
    MdFilter *f;
    if ((int)inst >= MD_GM) {   /* INST['gm:N'] (26-samples.js): the recording, into the reverb too; or its stand-in */
        if (md_gm_note(e, (int)inst, dest, t, (float)m, d, vel, 1.6f, 1, dry, 0)) return;
        inst = (MdInst)md_gm_standin((int)inst, 0);
    }
    switch (inst) {
    case MD_INST_SYNTH:                 /* INST.synth: saw through a sweeping resonant low-pass, vibrato */
        if (!(v = voice(e, t, t + d, 0.65, dest, hz, dry))) return;
        f = md_voice_add_filter(v, FT_LOWPASS, 350, 4);
        md_param_set(&f->freq, t, 900); md_param_exp(&f->freq, t + 0.06, 4200 + vel * 2500); md_param_target(&f->freq, t + 0.08, 1800, 0.3f);
        vibrato(v, 5.5f, 0); md_param_set(&v->vib_depth, t, 0); md_param_lin(&v->vib_depth, t + mind(d, 0.6), 8);
        md_voice_add_src(v, SRC_SAW, 1, 0, 1, 0, 1);
        md_env(&v->env, t, 0.012f, 0.22f * vel, 0.25f, 0.7f, 0.12f, t + d);
        sends(v, 1, 1);
        break;
    case MD_INST_GUITAR:                /* INST.guitar: slides into the note, overdriven, cabinet */
        if (!(v = voice(e, t, t + d, 0.55, dest, hz, dry))) return;
        v->pre = 0.55f;
        vibrato(v, 5.2f, 0); md_param_set(&v->vib_depth, t, 0); md_param_lin(&v->vib_depth, t + mind(d, 0.5), 14);
        md_voice_add_src(v, SRC_SAW, 1, 0, 1, 0, 1);
        md_param_set(&v->pitch, t, hz * 0.985f); md_param_lin(&v->pitch, t + 0.05, hz);
        v->shape = MD_G(e)->lead_curve;   /* G.leadCurve: the pads' own while a pad plays */
        md_voice_add_filter(v, FT_LOWPASS, 4200, 0.8f);
        md_env(&v->env, t, 0.006f, 0.34f * vel, 0.4f, 0.8f, 0.1f, t + d);
        sends(v, 1, 1);
        break;
    case MD_INST_SQUARE:                /* INST.square */
        if (!(v = voice(e, t, t + d, 0.45, dest, hz, dry))) return;
        md_voice_add_filter(v, FT_LOWPASS, 3000, 1);
        md_voice_add_src(v, SRC_SQUARE, 1, 0, 1, 0, 0);
        md_env(&v->env, t, 0.005f, 0.13f * vel, 0.2f, 0.6f, 0.08f, t + d);
        sends(v, 0, 1);
        break;
    case MD_INST_BRASS:                 /* INST.brass */
        if (!(v = voice(e, t, t + d, 0.8, dest, hz, dry))) return;
        f = md_voice_add_filter(v, FT_LOWPASS, 350, 2);
        md_param_set(&f->freq, t, 500); md_param_lin(&f->freq, t + 0.09, 3000); md_param_target(&f->freq, t + 0.1, 1600, 0.4f);
        md_voice_add_src(v, SRC_SAW, 1, -8, 1, 0, 0);
        md_voice_add_src(v, SRC_SAW, 1, 8, 1, 0, 0);
        md_env(&v->env, t, 0.05f, 0.16f * vel, 0.3f, 0.8f, 0.15f, t + d);
        sends(v, 1, 0);
        break;
    case MD_INST_BELL: {                /* INST.bell: three sine partials an octave up */
        double tail = maxd(0.05, 1.85 - d);
        if (!(v = voice(e, t, t + d, tail, dest, md_mtof((float)(m + 12)), dry))) return;
        md_voice_add_src(v, SRC_SINE, 1, 0, 1, 0, 0);
        md_voice_add_src(v, SRC_SINE, 2.76f, 0, 0.4f, 0, 0);
        md_voice_add_src(v, SRC_SINE, 5.4f, 0, 0.15f, 0, 0);
        md_param_set(&v->env, t, 0.0001f); md_param_lin(&v->env, t + 0.005, 0.12f * vel); md_param_exp(&v->env, t + 1.8, 0.0001f);
        sends(v, 1, 1);
        break;
    }
    case MD_INST_PLUCK:                 /* INST.pluck: Karplus-Strong string */
        if (!(v = md_voice_new(e, t, t + 3.0, dest))) return;
        v->dry = dry;
        md_voice_ks(e, v, m, KS_PLUCK);
        md_param_init(&v->env, 0.55f * vel);
        md_voice_pan(e, v, md_rnd(e, -0.4f, 0.4f));
        sends(v, 1, 0);
        break;
    case MD_INST_SUPERSAW: {            /* INST.supersaw: detuned saws, high-pass then low-pass */
        static const float dets[3] = { -18, 0, 18 };
        int k;
        if (!(v = voice(e, t, t + d, 0.7, dest, hz, dry))) return;
        md_voice_add_filter(v, FT_HIGHPASS, 160, 1);
        md_voice_add_filter(v, FT_LOWPASS, 5200, 0.7f);
        for (k = 0; k < 3; k++) md_voice_add_src(v, SRC_SAW, 1, dets[k] + md_rnd(e, -2, 2), 1, 0, 0);
        md_env(&v->env, t, 0.01f, (0.5f / sqrtf(3.0f)) * 0.42f * vel, 0.3f, 0.75f, 0.13f, t + d);
        sends(v, 1, 1);
        break;
    }
    case MD_INST_ORGAN: {               /* INST.organ: drawbars, spinning-speaker wobble, key click */
        static const float bars[4][2] = { { 1, 1 }, { 2, 0.6f }, { 3, 0.35f }, { 0.5f, 0.5f } };
        int k;
        if (!(v = voice(e, t, t + d, 0.15, dest, hz, dry))) return;
        for (k = 0; k < 4; k++) md_voice_add_src(v, SRC_SINE, bars[k][0], 0, bars[k][1], 0, 0);
        v->trem_rate = 6.3f; v->trem_depth = 0.18f;
        md_env(&v->env, t, 0.006f, 0.12f * vel, 0.05f, 0.95f, 0.04f, t + d);
        sends(v, 1, 0);
        noise_hit(e, t, dest, FT_BANDPASS, 2500, 1.5f, 0.05f * vel, 0.012, dry);
        break;
    }
    case MD_INST_NYLON:                 /* INST.nylon: soft string */
        if (!(v = md_voice_new(e, t, t + maxd(d, 0.25) + 0.7, dest))) return;
        v->dry = dry;
        md_voice_ks(e, v, m, KS_SOFT);
        md_param_set(&v->env, t, 0.42f * vel); md_param_target(&v->env, t + maxd(d, 0.25), 0, 0.12f);
        md_voice_pan(e, v, md_rnd(e, -0.25f, 0.25f));
        sends(v, 1, 0);
        break;
    case MD_INST_TWANG:                 /* INST.twang: bright steel string sliding up into the note */
        if (!(v = md_voice_new(e, t, t + maxd(d, 0.2) + 0.6, dest))) return;
        v->dry = dry;
        md_voice_ks(e, v, m, KS_BRIGHT);
        md_param_set(&v->ks_rate, t, 0.94f); md_param_target(&v->ks_rate, t, 1, 0.05f);
        f = md_voice_add_filter(v, FT_PEAKING, 2600, 1.2f); f->gain_db = 7;
        md_param_set(&v->env, t, 0.42f * vel); md_param_target(&v->env, t + maxd(d, 0.2), 0, 0.1f);
        sends(v, 1, 1);
        break;
    case MD_INST_LOFI:                  /* INST.lofi: crushed, wobbly pocket synth */
        if (!(v = voice(e, t, t + d, 0.3, dest, hz, dry))) return;
        vibrato(v, 0.8f, 14);
        md_voice_add_src(v, SRC_TRI, 1, 0, 1, 0, 1);
        md_voice_add_src(v, SRC_SQUARE, 2, 0, 0.25f, 0, 1);
        v->shape = e->crush_curve;
        md_voice_add_filter(v, FT_LOWPASS, 2400, 1);
        md_env(&v->env, t, 0.004f, 0.2f * vel, 0.2f, 0.6f, 0.05f, t + d);
        sends(v, 0, 1);
        break;
    case MD_INST_CHOIR: {               /* INST.choir: saw through three vowel resonances */
        static const float fm[3][3] = { { 780, 7, 1 }, { 1150, 8, 0.6f }, { 2850, 10, 0.25f } };
        int k;
        if (!(v = voice(e, t, t + d, 0.9, dest, hz, dry))) return;
        vibrato(v, 5, 9);
        md_voice_add_src(v, SRC_SAW, 1, 0, 1, 0, 1);
        v->fpar = 1;
        for (k = 0; k < 3; k++) { md_voice_add_filter(v, FT_BANDPASS, fm[k][0], fm[k][1]); v->fgain[k] = fm[k][2]; }
        md_env(&v->env, t, 0.18f, 0.85f * vel, 0.4f, 0.85f, 0.25f, t + d);
        sends(v, 1, 0);
        break;
    }
    default:
        break;
    }
}

void md_inst(MdEngine *e, MdInst inst, MdLayer dest, double t, int m, double d, float v)
{
    inst_play(e, inst, (int)dest, t, m, d, v, 1.0f);
}

/* strum(t, m, ivs, d, v, inst, dest): a chord shape across the strings */
void md_strum(MdEngine *e, double t, int m, const int *iv, int n, double d, float v, MdInst inst, MdLayer dest)
{
    double gap = inst == MD_INST_TWANG ? 0.012 : 0.022;
    float g = inst == MD_INST_NYLON ? 1.4f : 0.9f;
    int k;
    for (k = 0; k < n; k++) inst_play(e, inst, (int)dest, t + k * gap, m + iv[k], d, v * (k == 0 ? 1.0f : 0.8f), g);
}

/* ---------------------------------------------------------------- padNote */
static void pad_common(MdEngine *e, MdVoice *v, double t, double d, float vel, MdPadInst kind, float pan_l, float pan_r, MdFilter *lp)
{
    float open = 700 + 3200 * clampf(e->st.filter, 0, 1);
    md_param_target(&lp->freq, t, open, 0.4f);
    md_env(&v->env, t, (kind == MD_PAD_ORGAN || kind == MD_PAD_DRAWBAR) ? 0.06f : 0.6f,
           (kind == MD_PAD_SUPERSAW ? 0.045f : 0.06f) * vel, 0.6f, 0.85f, 0.5f, t + d);
    v->panned = 1; v->pan_l = pan_l; v->pan_r = pan_r;
    sends(v, 1, 0);
}

void md_pad_note(MdEngine *e, double t, int m, double d, float vel)
{
    MdPadInst kind = e->st.pad_inst;
    float hz = md_mtof((float)m);
    MdVoice *v, *v2;
    MdFilter *lp;
    int k;
    float pl, pr;
    if ((int)kind >= MD_GM) {   /* a sampled pad sound: into the pads' duck and the reverb (GM_TRIM.pad) */
        if (md_gm_note(e, (int)kind, DEST_DUCKPAD, t, (float)m, d, vel, 0.47f, 1, 1, 0)) return;
        kind = (MdPadInst)md_gm_standin((int)kind, 1);
    }
    {   /* pan(G.duckPad, rnd(-0.7, 0.7)) */
        MdVoice tmp; memset(&tmp, 0, sizeof tmp);
        md_voice_pan(e, &tmp, md_rnd(e, -0.7f, 0.7f));
        pl = tmp.pan_l; pr = tmp.pan_r;
    }
    if (!(v = voice(e, t, t + d, 2.6, DEST_DUCKPAD, hz, 1))) return;
    lp = md_voice_add_filter(v, FT_LOWPASS, 350, 1);
    switch (kind) {
    case MD_PAD_SAW:
        md_voice_add_src(v, SRC_SAW, 1, -10, 1, 0, 0);
        md_voice_add_src(v, SRC_SAW, 1, 10, 1, 0, 0);
        break;
    case MD_PAD_CHOIR:
        /* two triangles through the low-pass, plus a saw through a band-pass and then the low-pass.
         * Filters are linear, so the band-passed saw is its own voice with a copy of the low-pass. */
        lp->q = 8; md_param_init(&lp->freq, 900);
        md_voice_add_src(v, SRC_TRI, 1, -8, 1, 0, 0);
        md_voice_add_src(v, SRC_TRI, 1, 8, 1, 0, 0);
        if ((v2 = voice(e, t, t + d, 2.6, DEST_DUCKPAD, hz, 1)) != NULL) {
            MdFilter *bp = md_voice_add_filter(v2, FT_BANDPASS, 2400, 5), *lp2;
            (void)bp;
            lp2 = md_voice_add_filter(v2, FT_LOWPASS, 900, 8);
            md_voice_add_src(v2, SRC_SAW, 1, 3, 1, 0, 0);
            pad_common(e, v2, t, d, vel, kind, pl, pr, lp2);
            md_param_init(&v2->send_verb, 1);
        }
        break;
    case MD_PAD_SUPERSAW:
        md_voice_add_src(v, SRC_SAW, 1, -15, 1, 0, 0);
        md_voice_add_src(v, SRC_SAW, 1, 0, 1, 0, 0);
        md_voice_add_src(v, SRC_SAW, 1, 15, 1, 0, 0);
        break;
    case MD_PAD_DRAWBAR: {
        static const float bars[4][2] = { { 0.5f, 0.5f }, { 1, 1 }, { 2, 0.6f }, { 3, 0.3f } };
        for (k = 0; k < 4; k++) md_voice_add_src(v, SRC_SINE, bars[k][0], 0, bars[k][1] * 0.8f, 0, 0);
        v->trem_rate = 6.3f; v->trem_depth = 0.2f;
        md_param_init(&lp->freq, 6000);
        break;
    }
    case MD_PAD_ORGAN:
        for (k = 1; k <= 3; k++) md_voice_add_src(v, SRC_SINE, (float)k, 0, 1.0f / k, 0, 0);
        break;
    default:   /* strings: slow vibrato, three detuned saws (two on Lighter sound) */
        vibrato(v, 4.8f + md_rand(e), 6);
        md_voice_add_src(v, SRC_SAW, 1, -8, 1, 0, 1);
        md_voice_add_src(v, SRC_SAW, 1, 8, 1, 0, 1);
        lp->q = 1;
        break;
    }
    pad_common(e, v, t, d, vel, kind, pl, pr, lp);
}

/* ---------------------------------------------------------------- bassNote */
void md_bass_note(MdEngine *e, double t, int m, double d, float vel)
{
    MdBassInst k = e->st.bass_inst;
    float hz = md_mtof((float)m);
    MdVoice *v;
    MdFilter *lp;
    if ((int)k >= MD_GM) {   /* a sampled bass: into the duck, no reverb (GM_TRIM.bass) */
        if (md_gm_note(e, (int)k, DEST_DUCK, t, (float)m, d, vel, 1.7f, 0, 1, 0)) return;
        k = (MdBassInst)md_gm_standin((int)k, 2);
    }
    if (k == MD_BASS_UPRIGHT) {
        MdVoice *s = md_voice_new(e, t, t + maxd(d, 0.15) + 0.5, DEST_DUCK);
        if (s) {
            md_voice_ks(e, s, m, KS_SOFT);
            md_param_set(&s->env, t, 0.7f * vel); md_param_target(&s->env, t + maxd(d, 0.15), 0, 0.07f);
        }
        if ((v = voice(e, t, t + d, 0.25, DEST_DUCK, hz, 1)) != NULL) {
            md_voice_add_src(v, SRC_SINE, 1, 0, 1, 0, 0);
            md_param_set(&v->env, t, 0.0001f); md_param_lin(&v->env, t + 0.01, 0.22f * vel);
            md_param_target(&v->env, t + maxd(d, 0.15), 0, 0.06f);
        }
        return;
    }
    if (!(v = voice(e, t, t + d, 0.25, DEST_DUCK, hz, 1))) return;
    if (k == MD_BASS_GRIT) {
        v->shape = e->grit_curve;
        md_voice_add_src(v, SRC_SAW, 1, -6, 1, 0, 0);
        md_voice_add_src(v, SRC_SQUARE, 1, 5, 1, 0, 0);
        md_voice_add_filter(v, FT_LOWPASS, 1400, 3);
        v->postA = 0.35f;
        md_voice_add_src(v, SRC_SINE, 1, 0, 0.7f, 1, 0);
        md_env(&v->env, t, 0.003f, 0.48f * vel, 0.12f, 0.7f, 0.03f, t + d);
        return;
    }
    lp = md_voice_add_filter(v, FT_LOWPASS, 350, 5);
    md_param_set(&lp->freq, t, k == MD_BASS_SUB ? 300.0f : 260.0f);
    md_param_exp(&lp->freq, t + 0.015, k == MD_BASS_SUB ? 400.0f : 1100 + e->st.filter * 900);
    md_param_target(&lp->freq, t + 0.02, k == MD_BASS_SUB ? 300.0f : 380.0f, 0.09f);
    if (k != MD_BASS_SUB) md_voice_add_src(v, k == MD_BASS_PICK ? SRC_SQUARE : SRC_SAW, 1, -4, 1, 0, 0);
    md_voice_add_src(v, SRC_SINE, 1, 0, k == MD_BASS_SUB ? 1.4f : 0.8f, 1, 0);
    md_env(&v->env, t, 0.004f, 0.32f * vel, 0.15f, k == MD_BASS_PICK ? 0.5f : 0.8f, 0.04f, t + d);
}

/* ---------------------------------------------------------------- powerChord: into the shared drive and cabinet */
void md_power_chord(MdEngine *e, double t, int m, double d, float vel, int mute)
{
    MdVoice *v;
    int g = e->st.gtr_tone;
    if (g >= MD_GM && g < MD_GM + 128 && md_gm_ready(g)) {
        /* st.gtrTone: root and fifth ("Lighter sound"; the octave too otherwise) on a real guitar, straight into the
           guitar layer (not the drive and cabinet), a little apart */
        double dd = mute ? mind(d, 0.11) : d;
        float vv = (mute ? 0.75f : 1.0f) * vel;
        md_gm_note(e, g, MD_LAY_GUITAR, t, (float)m, dd, vv, 3.2f, 0, 1, 0);
        md_gm_note(e, g, MD_LAY_GUITAR, t + 7 * 0.0006, (float)(m + 7), dd, vv * 0.8f, 3.2f, 0, 1, 0);
        return;
    }
    v = voice(e, t, t + d, 0.2, DEST_GUITARIN, md_mtof((float)m), 1);
    if (!v) return;
    md_voice_add_src(v, SRC_SAW, 1, -4, 1, 0, 0);
    md_voice_add_src(v, SRC_SAW, powf(2.0f, 7.0f / 12.0f), 3, 1, 0, 0);
    md_voice_add_filter(v, FT_LOWPASS, mute ? 900.0f : 5000.0f, 1);
    md_env(&v->env, t, 0.003f, (mute ? 0.12f : 0.15f) * vel, mute ? 0.04f : 0.6f, mute ? 0.25f : 0.8f, 0.03f, t + d);
}

/* ---------------------------------------------------------------- drums */
/* a sampled kit (st.drumKit 'gmd:N'): General MIDI drum notes into the drums layer (GM_TRIM.drums). 0 if it isn't
   ready: the kit's stand-in plays */
static int gm_drum(MdEngine *e, int n, double t, float vel, int gate)
{
    int k = e->st.kit;
    return k >= MD_GMD && md_gm_note(e, k, MD_LAY_DRUMS, t, (float)n, 0.1, vel, 1.1f, gate ? 2 : 0, 1, k);
}
static MdKit kit_now(MdEngine *e) { int k = e->st.kit; return (MdKit)(k >= MD_GMD ? md_gm_standin(k, 3) : k); }

void md_kick(MdEngine *e, double t, float vel)
{
    MdKit kit;
    if (e->fx) md_fx_kick(e, t);   /* the effects' pump follows the kick */
    if (gm_drum(e, 36, t, vel, 0)) { md_duck(e, t); return; }   /* and the same sidechain duck */
    kit = kit_now(e);
    int brush = kit == MD_KIT_BRUSHES, ind = kit == MD_KIT_INDUSTRIAL;
    MdVoice *v = voice(e, t, t + 0.5, 0.02, MD_LAY_DRUMS, 150, 1);
    if (v) {
        md_voice_add_src(v, SRC_SINE, 1, 0, 1, 0, 0);
        md_param_set(&v->pitch, t, kit == MD_KIT_HEAVY ? 120.0f : ind ? 190.0f : brush ? 110.0f : 160.0f);
        md_param_exp(&v->pitch, t + (ind ? 0.09 : 0.12), ind ? 36.0f : 42.0f);
        md_param_set(&v->env, t, (brush ? 0.4f : 0.9f) * vel);
        md_param_exp(&v->env, t + ((kit == MD_KIT_TIGHT || brush) ? 0.25 : 0.42), 0.0001f);
        if (ind) { v->shape = e->ind_curve; v->shape_after_env = 1; v->post = 0.38f; }
    }
    if (!brush) noise_hit(e, t, MD_LAY_DRUMS, FT_HIGHPASS, 3000, 0.7f, (ind ? 0.3f : 0.18f) * vel, ind ? 0.03 : 0.02, 1);
    md_duck(e, t);   /* the bass and pad duck under every kick */
}

void md_snare(MdEngine *e, double t, float vel)
{
    MdKit kit;
    if (gm_drum(e, 38, t, vel, e->st.gate)) return;   /* with the gated reverb, if on */
    kit = kit_now(e);
    MdVoice *o, *n;
    if (kit == MD_KIT_BRUSHES) {
        MdVoice *b = md_voice_new(e, t, t + 0.3, MD_LAY_DRUMS);
        if (!b) return;
        md_voice_add_src(b, SRC_NOISE, 1, 0, 1, 0, 0);
        md_voice_add_filter(b, FT_BANDPASS, 3200, 0.6f);
        md_param_set(&b->env, t, 0.0001f); md_param_lin(&b->env, t + 0.025, 0.2f * vel); md_param_exp(&b->env, t + 0.24, 0.0001f);
        md_voice_pan(e, b, -0.15f);
        sends(b, 1, 0);
        return;
    }
    if (kit == MD_KIT_INDUSTRIAL) {
        MdVoice *n2;
        metal_hit(e, t, MD_LAY_DRUMS, vel * 1.5f, 0.22, 380, 1);
        n2 = noise_hit(e, t, MD_LAY_DRUMS, FT_BANDPASS, 1800, 1.8f, 0.55f * vel, 0.16, 1);
        sends(n2, 1, 0);
    }
    o = voice(e, t, t + 0.2, 0.02, MD_LAY_DRUMS, 190, 1);
    if (o) {
        md_voice_add_src(o, SRC_TRI, 1, 0, 1, 0, 0);
        md_param_set(&o->pitch, t, 190); md_param_exp(&o->pitch, t + 0.08, 150);
        md_param_set(&o->env, t, 0.35f * vel); md_param_exp(&o->env, t + 0.12, 0.0001f);
    }
    n = noise_hit(e, t, MD_LAY_DRUMS, FT_BANDPASS, kit == MD_KIT_TIGHT ? 3500.0f : 2200.0f, 0.8f, 0.5f * vel,
                  kit == MD_KIT_HEAVY ? 0.28 : 0.2, 1);
    if (e->st.gate && kit != MD_KIT_TIGHT) {
        MdVoice *g[2];
        int k;
        g[0] = n; g[1] = o;
        for (k = 0; k < 2; k++) {
            if (!g[k]) continue;
            md_param_set(&g[k]->send_gate, t, 0.9f * vel); md_param_set(&g[k]->send_gate, t + 0.22, 0.9f * vel);
            md_param_lin(&g[k]->send_gate, t + 0.26, 0);
        }
    } else if (n) {
        md_param_init(&n->send_verb, 1);
    }
}

void md_hat(MdEngine *e, double t, float vel, int open)
{
    MdKit kit;
    if (gm_drum(e, open ? 46 : 42, t, vel, 0)) return;
    kit = kit_now(e);
    MdVoice *v;
    if (kit == MD_KIT_INDUSTRIAL) {
        v = metal_hit(e, t, MD_LAY_DRUMS, vel, open ? 0.3 : 0.05, 330, 1);
        md_voice_pan(e, v, 0.35f);
        return;
    }
    if (kit == MD_KIT_BRUSHES) {
        if (!(v = md_voice_new(e, t, t + 0.2, MD_LAY_DRUMS))) return;
        md_voice_add_src(v, SRC_NOISE, 1, 0, 1, 0, 0);
        md_voice_add_filter(v, FT_HIGHPASS, 6500, 1);
        md_param_set(&v->env, t, 0.0001f); md_param_lin(&v->env, t + 0.015, 0.06f * vel);
        md_param_exp(&v->env, t + (open ? 0.16 : 0.07), 0.0001f);
        md_voice_pan(e, v, 0.4f);
        return;
    }
    v = noise_hit(e, t, MD_LAY_DRUMS, FT_HIGHPASS, 8000, 0.7f, (open ? 0.12f : 0.08f) * vel, open ? 0.22 : 0.035, 1);
    md_voice_pan(e, v, 0.35f);
}

void md_crash(MdEngine *e, double t, float vel)
{
    MdVoice *v;
    if (gm_drum(e, 49, t, vel, 0)) return;
    v = noise_hit(e, t, MD_LAY_DRUMS, FT_HIGHPASS, 4500, 0.5f, 0.3f * vel, 1.8, 1);
    md_voice_pan(e, v, -0.3f);
    sends(v, 1, 0);
}

void md_tom(MdEngine *e, double t, int m, float vel)
{
    float hz = md_mtof((float)m);
    MdVoice *v;
    if (gm_drum(e, m >= 53 ? 50 : m >= 49 ? 48 : m >= 46 ? 47 : m >= 43 ? 45 : m >= 41 ? 43 : 41, t, vel, 0)) return;
    v = voice(e, t, t + 0.5, 0.02, MD_LAY_DRUMS, hz, 1);
    if (!v) return;
    md_voice_add_src(v, SRC_SINE, 1, 0, 1, 0, 0);
    md_param_set(&v->pitch, t, hz); md_param_exp(&v->pitch, t + 0.25, hz * 0.6f);
    md_param_set(&v->env, t, 0.55f * vel); md_param_exp(&v->env, t + 0.35, 0.0001f);
    md_voice_pan(e, v, (m - 48) / 20.0f);
    sends(v, 1, 0);
}

/* ---------------------------------------------------------------- names */
static const char *inst_names[MD_INST_COUNT] = { "synth", "guitar", "square", "brass", "bell", "pluck", "supersaw", "organ", "nylon", "twang", "lofi", "choir" };
static const char *lay_names[MD_LAY_COUNT] = { "drums", "bass", "pad", "arp", "guitar", "lead", "rise", "acoustic", "fxhit", "track" };
static const char *pad_names[MD_PAD_COUNT] = { "saw", "choir", "supersaw", "drawbar", "organ", "strings" };
static const char *bass_names[MD_BASS_COUNT] = { "pulse", "sub", "pick", "upright", "grit" };
static const char *kit_names[MD_KIT_COUNT] = { "gated", "tight", "heavy", "brushes", "industrial" };

static int find(const char *const *names, int n, const char *s)
{
    int i;
    if (!s) return -1;
    for (i = 0; i < n; i++) if (strcmp(names[i], s) == 0) return i;
    return -1;
}
const char *md_inst_name(MdInst i) { return (i >= 0 && i < MD_INST_COUNT) ? inst_names[i] : (int)i >= MD_GM && (int)i < MD_GM + 128 ? md_gm_key((int)i) : "?"; }
int md_inst_from_name(const char *s) { int g = md_gm_code(s); return g >= MD_GM && g < MD_GM + 128 ? g : find(inst_names, MD_INST_COUNT, s); }
const char *md_layer_name(MdLayer l) { return (l >= 0 && l < MD_LAY_COUNT) ? lay_names[l] : "?"; }
int md_layer_from_name(const char *s) { return find(lay_names, MD_LAY_COUNT, s); }
int md_pad_from_name(const char *s) { return find(pad_names, MD_PAD_COUNT, s); }
int md_bass_from_name(const char *s) { return find(bass_names, MD_BASS_COUNT, s); }
int md_kit_from_name(const char *s) { return find(kit_names, MD_KIT_COUNT, s); }
