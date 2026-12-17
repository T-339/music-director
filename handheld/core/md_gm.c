/* md_gm.c: the sampled instruments and drum kits (js/26-samples.js), from the sample pack tools/make_gm_pack.py
 * makes out of the web app's sounds/gm (GeneralUser GS 2.0.3 by S. Christian Collins; see CREDITS.md).
 *
 * gmNote and gmVoice ported line by line: each note plays every recording whose key and velocity range it falls in,
 * at the recording's pitch, with its loop, its volume envelope, its low-pass filter (and that filter's own envelope),
 * through a gain into the destination, and into the reverb for melodies and pads. As in md-core's other sounds, the
 * "Lighter sound" choices: no per-recording pan, and no filter for a wide-open one that doesn't move.
 *
 * Recordings are decoded when an instrument is prepared (md_gm_prepare, from the app's main thread), never in the
 * sound thread, and kept as 16-bit. */
#include "md_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t off, bytes, frames, rate, kind; int16_t *pcm; int n; double hz; } GSample;   /* hz: pcm's own rate */
typedef struct { int prog, bank, z0, nz; volatile int ready; } GPreset;
/* ready is set by the thread that gets a sound ready, once its recordings are in memory, and read by the others */
#if defined(__GNUC__)
#define IS_READY(p) __atomic_load_n(&(p)->ready, __ATOMIC_ACQUIRE)
#define SET_READY(p) __atomic_store_n(&(p)->ready, 1, __ATOMIC_RELEASE)
#else
#define IS_READY(p) ((p)->ready)
#define SET_READY(p) ((p)->ready = 1)
#endif
typedef struct {
    int k0, k1, v0, v1, s, root, tune; float sc; int lp; float a, p, e[8]; int ls, le, hasf; float f[3]; int hasm; float m[6]; int o, x;
} GZone;

static struct {
    char path[512];
    MdGmDecode decode;
    int ns, np, nz;
    GSample *smp;
    GPreset *pre;
    GZone *zone;
    int inst[128], kit[128];   /* program -> preset, -1 none */
    size_t bytes;
} G;

static const char *const GM_NAMES[128] = { "Grand Piano", "Bright Grand Piano", "Electric Grand Piano", "Honky-Tonk Piano", "Tine Electric Piano", "FM Electric Piano", "Harpsichord", "Clavinet", "Celeste", "Glockenspiel", "Music Box", "Vibraphone", "Marimba", "Xylophone", "Tubular Bells", "Dulcimer", "Tonewheel Organ", "Percussive Organ", "Rock Organ", "Pipe Organ", "Reed Organ", "Accordion", "Harmonica", "Bandoneon", "Nylon Guitar", "Steel Guitar", "Jazz Guitar", "Clean Guitar", "Muted Guitar", "Overdrive Guitar", "Distortion Guitar", "Guitar Harmonics", "Acoustic Bass", "Finger Bass", "Pick Bass", "Fretless Bass", "Slap Bass 1", "Slap Bass 2", "Synth Bass 1", "Synth Bass 2", "Violin", "Viola", "Cello", "Double Bass", "Tremolo Strings", "Pizzicato Strings", "Orchestral Harp", "Timpani", "Fast Strings", "Slow Strings", "Synth Strings 1", "Synth Strings 2", "Concert Choir", "Voice Oohs", "Synth Voice", "Orchestra Hit", "Trumpet", "Trombone", "Tuba", "Muted Trumpet", "French Horns", "Brass Section", "Synth Brass 1", "Synth Brass 2", "Soprano Sax", "Alto Sax", "Tenor Sax", "Baritone Sax", "Oboe", "English Horn", "Bassoon", "Clarinet", "Piccolo", "Flute", "Recorder", "Pan Flute", "Bottle Blow", "Shakuhachi", "Whistle", "Ocarina", "Square Lead", "Saw Lead", "Synth Calliope", "Chiffer Lead", "Charang", "Solo Vox", "5th Saw Wave", "Bass & Lead", "Fantasia", "Warm Pad", "Polysynth", "Space Voice", "Bowed Glass", "Metal Pad", "Halo Pad", "Sweep Pad", "Ice Rain", "Soundtrack", "Crystal", "Atmosphere", "Brightness", "Goblin", "Echo Drops", "Star Theme", "Sitar", "Banjo", "Shamisen", "Koto", "Kalimba", "Bagpipes", "Fiddle", "Shenai", "Tinker Bell", "Agogo", "Steel Drums", "Wood Block", "Taiko Drum", "Melodic Tom", "Synth Drum", "Reverse Cymbal", "Fret Noise", "Breath Noise", "Seashore", "Birds", "Telephone 1", "Helicopter", "Applause", "Gun Shot" };

/* ================================================================ names */

int md_gm_code(const char *s)
{
    int n;
    if (!s) return -1;
    if (!strncmp(s, "gmd:", 4)) { n = atoi(s + 4); return n >= 0 && n < 128 ? MD_GMD + n : -1; }
    if (!strncmp(s, "gm:", 3)) { n = atoi(s + 3); return n >= 0 && n < 128 ? MD_GM + n : -1; }
    return -1;
}

const char *md_gm_key(int code)
{
    static char keys[2][128][8];
    static int made;
    int i;
    if (!made) {
        for (i = 0; i < 128; i++) { snprintf(keys[0][i], 8, "gm:%d", i); snprintf(keys[1][i], 8, "gmd:%d", i); }
        made = 1;
    }
    if (code >= MD_GM && code < MD_GM + 128) return keys[0][code - MD_GM];
    if (code >= MD_GMD && code < MD_GMD + 128) return keys[1][code - MD_GMD];
    return NULL;
}

const char *md_gm_name(int code)
{
    static char kit[128][24];
    int n;
    if (code >= MD_GM && code < MD_GM + 128) return GM_NAMES[code - MD_GM];
    if (code < MD_GMD || code >= MD_GMD + 128) return NULL;
    n = code - MD_GMD;
    if (!kit[n][0]) {
        const char *k = n == 0 ? "Standard" : n == 8 ? "Room" : n == 16 ? "Power" : n == 24 ? "Electronic" : n == 25 ? "808/909" :
                        n == 26 ? "Dance" : n == 32 ? "Jazz" : n == 40 ? "Brush" : n == 48 ? "Orchestral" : NULL;
        if (k) snprintf(kit[n], sizeof kit[n], "%s kit", k); else snprintf(kit[n], sizeof kit[n], "Kit %d kit", n);
    }
    return kit[n];
}

/* gmStandIn: the synth sound that plays while a sampled one isn't there */
int md_gm_standin(int code, int lane)
{
    static const MdInst fam_mel[16] = { MD_INST_BELL, MD_INST_BELL, MD_INST_ORGAN, MD_INST_PLUCK, MD_INST_PLUCK, MD_INST_BRASS, MD_INST_CHOIR, MD_INST_BRASS,
                                        MD_INST_SYNTH, MD_INST_SYNTH, MD_INST_SQUARE, MD_INST_SUPERSAW, MD_INST_SYNTH, MD_INST_PLUCK, MD_INST_BELL, MD_INST_SYNTH };
    int n = code >= MD_GMD ? code - MD_GMD : code - MD_GM, f = n / 8;
    if (n < 0 || n > 127) n = 0, f = 0;
    switch (lane) {
    case 1: return f == 2 ? MD_PAD_ORGAN : f == 6 && n >= 52 ? MD_PAD_CHOIR : f == 11 ? MD_PAD_SAW : MD_PAD_STRINGS;
    case 2: return n == 38 || n == 39 || n == 87 ? MD_BASS_PULSE : n == 32 || n == 43 ? MD_BASS_UPRIGHT : MD_BASS_PICK;
    case 3: return n == 24 || n == 25 || n == 26 ? MD_KIT_TIGHT : n == 40 || n == 32 ? MD_KIT_BRUSHES : n == 16 ? MD_KIT_HEAVY : MD_KIT_GATED;
    default: return fam_mel[f];
    }
}

/* ================================================================ the pack */

static uint32_t rd32(const unsigned char *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }
static float rdf(const unsigned char *b) { uint32_t u = rd32(b); float f; memcpy(&f, &u, 4); return f; }

void md_gm_close(void)
{
    int i;
    if (G.smp) for (i = 0; i < G.ns; i++) free(G.smp[i].pcm);
    free(G.smp); free(G.pre); free(G.zone);
    memset(&G, 0, sizeof G);
}

int md_gm_open(const char *path, MdGmDecode decode)
{
    FILE *f;
    unsigned char h[36], *buf = NULL;
    uint32_t so, po, zo, i;
    size_t tab;
    int ok = 0;
    md_gm_close();
    if (!path || !(f = fopen(path, "rb"))) return 0;
    if (fread(h, 1, 36, f) != 36 || memcmp(h, "MDGM", 4) || rd32(h + 4) != 1) goto done;
    G.ns = (int)rd32(h + 8); G.np = (int)rd32(h + 12); G.nz = (int)rd32(h + 16);
    so = rd32(h + 20); po = rd32(h + 24); zo = rd32(h + 28);
    if (G.ns <= 0 || G.np <= 0 || G.nz <= 0 || G.ns > 100000 || G.nz > 1000000 || po != so + (uint32_t)G.ns * 20 || zo != po + (uint32_t)G.np * 16) goto done;
    tab = (size_t)G.ns * 20 + (size_t)G.np * 16 + (size_t)G.nz * 128;
    if (!(buf = malloc(tab)) || fseek(f, (long)so, SEEK_SET) || fread(buf, 1, tab, f) != tab) goto done;
    G.smp = calloc((size_t)G.ns, sizeof *G.smp); G.pre = calloc((size_t)G.np, sizeof *G.pre); G.zone = calloc((size_t)G.nz, sizeof *G.zone);
    if (!G.smp || !G.pre || !G.zone) goto done;
    for (i = 0; i < (uint32_t)G.ns; i++) {
        const unsigned char *b = buf + i * 20;
        GSample *s = &G.smp[i];
        s->off = rd32(b); s->bytes = rd32(b + 4); s->frames = rd32(b + 8); s->rate = rd32(b + 12); s->kind = rd32(b + 16);
        if (!s->rate) s->rate = 44100;
    }
    for (i = 0; i < 128; i++) G.inst[i] = G.kit[i] = -1;
    for (i = 0; i < (uint32_t)G.np; i++) {
        const unsigned char *b = buf + (size_t)G.ns * 20 + i * 16;
        GPreset *p = &G.pre[i];
        p->prog = (int)rd32(b); p->bank = (int)rd32(b + 4); p->z0 = (int)rd32(b + 8); p->nz = (int)rd32(b + 12);
        if (p->z0 < 0 || p->nz < 0 || p->z0 + p->nz > G.nz) goto done;
        if (p->prog >= 0 && p->prog < 128) { if (p->bank == 128) G.kit[p->prog] = (int)i; else if (G.inst[p->prog] < 0) G.inst[p->prog] = (int)i; }
    }
    for (i = 0; i < (uint32_t)G.nz; i++) {
        const unsigned char *b = buf + (size_t)G.ns * 20 + (size_t)G.np * 16 + (size_t)i * 128;
        GZone *z = &G.zone[i];
        int k;
        z->k0 = b[0]; z->k1 = b[1]; z->v0 = b[2]; z->v1 = b[3];
        z->s = (int)rd32(b + 4); z->root = (int)rd32(b + 8); z->tune = (int)rd32(b + 12); z->sc = rdf(b + 16);
        z->lp = (int)rd32(b + 20); z->a = rdf(b + 24); z->p = rdf(b + 28);
        for (k = 0; k < 8; k++) z->e[k] = rdf(b + 32 + 4 * k);
        z->ls = (int)rd32(b + 64); z->le = (int)rd32(b + 68);
        z->hasf = (int)rd32(b + 72); for (k = 0; k < 3; k++) z->f[k] = rdf(b + 76 + 4 * k);
        z->hasm = (int)rd32(b + 88); for (k = 0; k < 6; k++) z->m[k] = rdf(b + 92 + 4 * k);
        z->o = (int)rd32(b + 116); z->x = (int)rd32(b + 120);
        if (z->s < 0 || z->s >= G.ns) goto done;
    }
    snprintf(G.path, sizeof G.path, "%s", path);
    G.decode = decode;
    ok = 1;
done:
    fclose(f);
    free(buf);
    if (!ok) md_gm_close();
    return ok;
}

static GPreset *preset_of(int code)
{
    int i = -1;
    if (!G.pre) return NULL;
    if (code >= MD_GM && code < MD_GM + 128) i = G.inst[code - MD_GM];
    else if (code >= MD_GMD && code < MD_GMD + 128) i = G.kit[code - MD_GMD];
    return i >= 0 ? &G.pre[i] : NULL;
}

/* decodeAudioData hands back the recording at the decoding context's rate (48 kHz on a phone), converted with a
   band-limited (sinc) resampler, so a recording kept at 22 kHz has nothing above 11 kHz. Reading it straight at
   22 kHz with straight lines between samples would add mirror images up there: convert it the same way first.
   A program whose sound runs below 48 kHz (the handheld app: 32 kHz) says so with md_gm_rate: the recordings are
   then made at that rate, with the cut under its Nyquist frequency, so nothing above it folds back down. */
#define RS_HALF 8          /* taps each side (more when going down in rate: the cut moves down with it) */
#define RS_PH 256          /* fractions of a sample */
static int g_rs_rate = 48000;

void md_gm_rate(int hz) { g_rs_rate = hz >= 8000 && hz <= 48000 ? hz : 48000; }

static int16_t *resample(const int16_t *x, int n, int rin, int rout, int *nout)
{
    static float K[2 * RS_HALF * RS_PH + 1];   /* the kernel, a windowed sinc (Blackman) cut at 0.47 of a sample */
    static int made;
    double step = (double)rin / rout, scale = step > 1.0 ? step : 1.0, inv = 1.0 / scale;
    int m = (int)((double)n / step), j, k;
    int16_t *y;
    if (!made) {
        const double fc = 0.47, pi = 3.14159265358979;
        for (k = 0; k <= 2 * RS_HALF * RS_PH; k++) {
            double t = (double)k / RS_PH - RS_HALF, a = 2 * fc * t;
            double sn = fabs(t) < 1e-9 ? 2 * fc : sin(pi * a) / (pi * t);
            double u = (t + RS_HALF) / (2.0 * RS_HALF);
            double w = u <= 0 || u >= 1 ? 0 : 0.42 - 0.5 * cos(2 * pi * u) + 0.08 * cos(4 * pi * u);
            K[k] = (float)(sn * w);
        }
        made = 1;
    }
    if (m < 1 || !(y = malloc((size_t)m * sizeof *y))) return NULL;
    for (j = 0; j < m; j++) {
        double pos = j * step, reach = RS_HALF * scale;
        int i0 = (int)ceil(pos - reach), i1 = (int)floor(pos + reach), i;
        float acc = 0, wsum = 0, dq = (float)(inv * RS_PH), qf = (float)(((i0 - pos) * inv + RS_HALF) * RS_PH) + 0.5f;
        for (i = i0; i <= i1; i++, qf += dq) {   /* the kernel's index steps evenly from tap to tap */
            int q = (int)qf;
            float w;
            if (q < 0 || q > 2 * RS_HALF * RS_PH) continue;
            w = K[q];
            wsum += w;                                /* the whole kernel adds up to 1 (no ripple in level), */
            if (i >= 0 && i < n) acc += w * x[i];     /* and past the ends there is silence */
        }
        if (wsum != 0.0f) acc /= wsum;
        y[j] = (int16_t)(acc > 32767 ? 32767 : acc < -32768 ? -32768 : acc);
    }
    *nout = m;
    return y;
}

static int load_sample(FILE *f, GSample *s)
{
    unsigned char *b;
    if (s->pcm) return 1;
    if (!s->bytes || fseek(f, (long)s->off, SEEK_SET)) return 0;
    if (!(b = malloc(s->bytes))) return 0;
    if (fread(b, 1, s->bytes, f) != s->bytes) { free(b); return 0; }
    if (s->kind == 0) {   /* plain 16-bit, little-endian */
        uint32_t i, n = s->bytes / 2;
        int16_t *p = malloc(n * sizeof *p);
        if (!p) { free(b); return 0; }
        for (i = 0; i < n; i++) p[i] = (int16_t)(b[2 * i] | b[2 * i + 1] << 8);
        s->n = (int)n; s->pcm = p; s->hz = s->rate;   /* createBuffer(1, len, s.r): kept at its own rate, */
        if (s->rate > (uint32_t)g_rs_rate) {         /* unless that is above the sound's own */
            int m;
            int16_t *q = resample(p, (int)n, (int)s->rate, g_rs_rate, &m);
            if (q) { free(p); s->pcm = q; s->n = m; s->hz = g_rs_rate; }
        }
    } else {
        int16_t *p = NULL;
        int n = G.decode ? G.decode(b, (int)s->bytes, &p) : -1;
        if (n <= 0 || !p) { free(p); free(b); return 0; }
        s->n = n; s->pcm = p; s->hz = s->rate;
        if (s->rate != (uint32_t)g_rs_rate) {
            int m;
            int16_t *q = resample(p, n, (int)s->rate, g_rs_rate, &m);
            if (q) { free(p); s->pcm = q; s->n = m; s->hz = g_rs_rate; }
        }
    }
    G.bytes += (size_t)s->n * 2;
    free(b);
    return 1;
}

/* md_gm_later(1): md_gm_prepare only notes what is wanted, and md_gm_prepare_wanted gets it ready, from a thread
   of the program's own, so a backup loads at once and its sampled sounds follow (stand-ins play until then) */
static int g_later;
static unsigned char g_want[256];   /* 0..127 instruments, 128..255 kits */
/* (a program's own thread can ask for more while another one gets them ready: Compose in the app) */
#if defined(__GNUC__)
#define WANT_SET(i) __atomic_store_n(&g_want[i], 1, __ATOMIC_RELEASE)
#define WANT_TAKE(i) __atomic_exchange_n(&g_want[i], 0, __ATOMIC_ACQ_REL)
#else
#define WANT_SET(i) (g_want[i] = 1)
static int want_take(int i) { int w = g_want[i]; g_want[i] = 0; return w; }
#define WANT_TAKE(i) want_take(i)
#endif

void md_gm_later(int on) { g_later = on; }

static int prepare_now(GPreset *p);

int md_gm_prepare(int code)
{
    GPreset *p = preset_of(code);
    if (!p) return 0;
    if (IS_READY(p)) return 1;
    if (g_later) { WANT_SET(code >= MD_GMD ? 128 + code - MD_GMD : code - MD_GM); return 0; }
    return prepare_now(p);
}

int md_gm_prepare_wanted(void)
{
    int i, n = 0;
    for (i = 0; i < 256; i++) if (WANT_TAKE(i)) {
        GPreset *p = preset_of(i < 128 ? MD_GM + i : MD_GMD + i - 128);
        if (p && !IS_READY(p) && prepare_now(p)) n++;
    }
    return n;
}

static int prepare_now(GPreset *p)
{
    FILE *f;
    int i, ok = 1;
    if (!(f = fopen(G.path, "rb"))) return 0;
    for (i = 0; i < p->nz && ok; i++) ok = load_sample(f, &G.smp[G.zone[p->z0 + i].s]);
    fclose(f);
    if (!ok) return 0;
    SET_READY(p);   /* every recording is in memory before another thread can see it's ready */
    return 1;
}

int md_gm_ready(int code) { GPreset *p = preset_of(code); return p && IS_READY(p); }
size_t md_gm_bytes(void) { return G.bytes; }

/* ================================================================ playing a note (gmNote, gmVoice) */

static double tcs(double x) { return pow(2.0, x / 1200.0); }   /* SoundFont timecents to seconds */

static void gm_voice(MdEngine *e, const GZone *z, const GSample *s, int dest, double t, float m, double d, int vel, int drum,
                     float gain, int verb, float dry, int kit)
{
    double rate = s->rate, hz = s->hz, k = hz / rate, pr = pow(2.0, ((m - z->root) * z->sc + z->tune) / 1200.0);   /* k: index frames to pcm's */
    int looped = z->lp && z->le > z->ls + 8, kd = 60 - (int)floorf(m + 0.5f);
    double dly = tcs(z->e[0]), att = tcs(z->e[1]), hold = tcs(z->e[2] + kd * z->e[6]), dec = tcs(z->e[3] + kd * z->e[7]);
    double sus = pow(10.0, -z->e[4] / 200.0), rel = tcs(z->e[5]);
    double peak = pow(10.0, -z->a / 200.0) * pow(vel / 127.0, 2) * gain;
    double len = ((double)s->n / hz - z->o / rate) / pr;   /* (b.duration - offset) / playbackRate */
    double end, stop, t0, tA, tH;
    MdVoice *v;
    MdParam *gp;
    if (rel > (drum ? 2.5 : 4.0)) rel = drum ? 2.5 : 4.0;
    if (len < 0) len = 0;
    end = drum ? t + (looped ? 1.2 : (len < 4 ? len : 4)) : t + (d > 0.04 ? d : 0.04);
    stop = (looped || !drum ? end + rel : t + len) + 0.03;
    if (!(v = md_voice_new(e, t, stop, dest))) return;
    v->dry = dry;
    md_voice_add_src(v, SRC_SAMPLE, 1, 0, 1, 0, 0);
    v->smp = s->pcm; v->smp_len = (uint32_t)s->n;
    v->smp_inc = (float)(pr * hz / e->sr);
    if (v->tune != 1.0f) v->smp_inc *= v->tune;   /* md_note_tune */
    {   /* start at the offset; the sample's fraction as the oscillators do (md_voice_new) */
        double pos = z->o * k + v->sub * v->smp_inc;
        v->smp_pos = (uint32_t)pos; v->smp_frac = (float)(pos - (double)v->smp_pos);
    }
    if (looped) {
        uint32_t le = (uint32_t)(z->le * k + 0.5), ls = (uint32_t)((z->ls > 0 ? z->ls : 0) * k + 0.5);
        if (le > v->smp_len) le = v->smp_len;
        if (le > ls + 1) { v->smp_loop = 1; v->smp_ls = ls; v->smp_le = le; }
    }
    /* the volume envelope */
    gp = &v->env;
    t0 = t + dly; tA = t0 + (att > 0.002 ? att : 0.002); tH = tA + hold;
    md_param_set(gp, t, 0);
    if (t0 > t) md_param_set(gp, t0 < end ? t0 : end, 0);
    if (end > t0) {
        if (end <= tA) md_param_lin(gp, end, (float)(peak * (end - t0) / (tA - t0)));
        else {
            md_param_lin(gp, tA, (float)peak);
            if (end > tH) { md_param_set(gp, tH, (float)peak); md_param_target(gp, tH, (float)(peak * sus), (float)(dec / 11 > 0.003 ? dec / 11 : 0.003)); }
        }
    }
    md_param_target(gp, end, 0, (float)(rel / 11 > 0.008 ? rel / 11 : 0.008));
    v->rel_t = end;
    /* the recording's own filter ("Lighter sound": not for a wide-open one that doesn't move), and softer is darker */
    if (z->hasf && !(!z->f[2] && z->f[0] > 11500)) {
        double fc = 8.176 * tcs(z->f[0]);
        float q = z->f[1] / 10.0f, vc = vel >= 64 ? -2400.0f * (1.0f - vel / 127.0f) : 0.0f;
        MdParam *dp = &v->fdet;
        md_voice_add_filter(v, FT_LOWPASS, (float)(fc < 20000 ? fc : 20000), q > 0 ? q : 0);
        v->fdet_on = 1; v->fdet_base = (float)(fc < 20000 ? fc : 20000);
        md_param_init(dp, 0);
        md_param_set(dp, t, vc);
        if (z->f[2] && z->hasm) {
            const float *me = z->m, mfc = z->f[2];
            double m0 = t + tcs(me[0]), mA = m0 + (tcs(me[1]) > 0.002 ? tcs(me[1]) : 0.002), mH = mA + tcs(me[2]), ms = 1 - me[4] / 1000.0;
            double mr = tcs(me[5]);
            if (end > m0) {
                if (m0 > t) md_param_set(dp, m0, vc);
                if (end <= mA) md_param_lin(dp, end, (float)(vc + mfc * (end - m0) / (mA - m0)));
                else {
                    md_param_lin(dp, mA, vc + mfc);
                    if (end > mH) { md_param_set(dp, mH, vc + mfc); md_param_target(dp, mH, (float)(vc + mfc * ms), (float)(tcs(me[3]) / 4 > 0.003 ? tcs(me[3]) / 4 : 0.003)); }
                }
            }
            md_param_target(dp, end, vc, (float)((mr < 4 ? mr : 4) / 4 > 0.005 ? (mr < 4 ? mr : 4) / 4 : 0.005));
        }
    }
    if (verb == 1) md_param_init(&v->send_verb, 1);
    else if (verb == 2) {   /* a sampled snare with the gated reverb on: 0.9 into it for 0.22 s, gone by 0.26 s */
        md_param_init(&v->send_gate, 0);
        md_param_set(&v->send_gate, t, 0.9f); md_param_set(&v->send_gate, t + 0.22, 0.9f); md_param_lin(&v->send_gate, t + 0.26, 0);
    }
    /* choke groups: an open hi-hat is cut off by the next closed one, and so on */
    if (z->x) {
        int key = (kit > 0 ? kit : 0) * 256 + z->x, i;
        for (i = 0; i < e->nvoices; i++) {
            MdVoice *u = &e->voices[i];
            if (u == v || !u->active || u->choke != key || u->t_on >= t) continue;
            md_param_cancel(&u->env, t);
            md_param_target(&u->env, t, 0, 0.01f);
            u->stop = (int64_t)ceil((t + 0.08) * e->sr - 1e-6);
            if (u->stop <= u->start) u->stop = u->start + 1;
        }
        v->choke = key; v->t_on = t;
    }
}

/* verb: 1 into the reverb, 2 into the gated reverb (a snare) */
int md_gm_note(MdEngine *e, int code, int dest, double t, float m, double d, float v, float gain, int verb, float dry, int kit)
{
    GPreset *p = preset_of(code);
    int i, n = (int)floorf(m + 0.5f), vel, drum;
    float vv = v < 0 ? 0 : v > 1.2f ? 1.2f : v;
    if (!p || !IS_READY(p)) return 0;
    drum = p->bank == 128;
    vel = (int)floorf(vv * 106 + 0.5f);
    if (vel < 1) vel = 1;
    if (vel > 127) vel = 127;
    for (i = 0; i < p->nz; i++) {
        const GZone *z = &G.zone[p->z0 + i];
        const GSample *s;
        if (n < z->k0 || n > z->k1 || vel < z->v0 || vel > z->v1) continue;
        s = &G.smp[z->s];
        if (s->pcm) gm_voice(e, z, s, dest, t, m, d, vel, drum, gain, verb, dry, kit);
    }
    return 1;
}
