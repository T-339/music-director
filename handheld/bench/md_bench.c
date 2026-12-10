/* md_bench.c: Music Director handheld, engine test on the RG280V.
 *
 * Phase 0 measured simple test voices. This measures md-core itself, the real engine:
 *  1. Timing (silent, about half a minute): the effects on their own, then 8 notes at once of every
 *     lead instrument, pad, bass and drum kit, then four bars of a full band. Each result is how much
 *     of the chip it takes, and how many such notes at once fit in half the chip at 44.1 kHz.
 *     With a backup in the home folder, the first 30 s of its song too, at 44.1 kHz and 32 kHz. The first of those
 *     runs a sampling profiler (where the chip's time goes), written to md-bench-profile.txt beside the log.
 *  2. Listening: the song (or, with no backup, four bars of a full band) plays live, round and round, with the load meter.
 * Everything goes to md-bench.log in the home folder (Home over the USB cable).
 *
 * Buttons: A  from the top   B  filters fixed/float   Y  song/band   X  voices   START  44.1 / 32 kHz
 *          L1/R1  buffer size   L2  real-time priority on/off   R2  reset peak   SELECT  quit
 * MD_TEST_SECONDS=n quits after n seconds (for testing under QEMU).
 * Plain C99 with SDL2 (2.0.16 on the device). See README.md in this folder. */

#define _XOPEN_SOURCE 700   /* pthread_setschedparam, and ucontext_t and SA_RESTART for the profiler */
#include <SDL.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <sys/time.h>
#include <ucontext.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "md_core.h"
#include "md_song.h"
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include "../phase0/font5x7.h"

/* Each build sent to the device says which it is, on screen and in the log, so an old copy left in Apps shows up */
#define BENCH_VERSION "6"
#define BENCH_WHAT "fewer passes, and 32 kHz"

#define SCREEN_W 320
#define SCREEN_H 240
#define POOL 64            /* voice pool for the live band */
#define FRAMES 512         /* md-core is given at most this many frames at a time */
static const int g_bufsizes[3] = { 512, 1024, 2048 };
static int g_bufi = 2;   /* 2048 frames: Terry's step-entry plan doesn't need quick response (since test 6) */

/* ------------------------------------------------------------------ log */

static FILE *g_log;
static void logf_(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); printf("\n");
    if (g_log) { va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap); fprintf(g_log, "\n"); fflush(g_log); }
}

static double g_pf;
static double now_s(void) { return (double)SDL_GetPerformanceCounter() / g_pf; }

static int read_cpu_mhz(void)
{
    FILE *f = fopen("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", "r");
    long khz = 0;
    if (!f) return 0;
    if (fscanf(f, "%ld", &khz) != 1) khz = 0;
    fclose(f);
    return (int)(khz / 1000);
}

/* ------------------------------------------------------------------ the band (four bars at 118 bpm) */
/* The same notes as the band-demo case in tools/compare.py. */

enum { EV_KICK, EV_SNARE, EV_HAT, EV_CRASH, EV_BASS, EV_PAD, EV_LEAD };
typedef struct { double t, d; int kind, m; float v; } Ev;
static Ev g_ev[256];
static int g_nev;
static double g_loop_len;

static int ev_cmp(const void *a, const void *b)
{
    double d = ((const Ev *)a)->t - ((const Ev *)b)->t;
    return d < 0 ? -1 : d > 0;
}

static void add_ev(double t, int kind, int m, double d, float v)
{
    if (g_nev < 256) { Ev *e = &g_ev[g_nev++]; e->t = t; e->kind = kind; e->m = m; e->d = d; e->v = v; }
}

static void band_build(void)
{
    static const int roots[4] = { 45, 41, 48, 43 }, mel[8] = { 69, 72, 76, 74, 72, 69, 67, 69 };
    double b = 60.0 / 118, s = b / 4;
    int bar, k, iv;
    g_nev = 0;
    add_ev(0, EV_CRASH, 0, 0, 0.8f);
    for (bar = 0; bar < 4; bar++) {
        double t0 = bar * 4 * b;
        int root = roots[bar];
        for (k = 0; k < 4; k++) add_ev(t0 + k * b, EV_KICK, 0, 0, 1);
        add_ev(t0 + b, EV_SNARE, 0, 0, 1); add_ev(t0 + 3 * b, EV_SNARE, 0, 0, 1);
        for (k = 0; k < 16; k++) add_ev(t0 + k * s, EV_HAT, k == 14, 0, k % 2 ? 0.7f : 0.4f);
        for (k = 0; k < 8; k++) add_ev(t0 + k * 2 * s, EV_BASS, root - 12 + (k % 4 == 3 ? 12 : 0), s * 1.6, 0.9f);
        for (iv = 0; iv <= 7; iv += (iv == 0 ? 4 : 3))
            add_ev(t0, EV_PAD, root + 12 + iv - (iv == 4 && (bar == 0 || bar == 3) ? 1 : 0), 4 * b, 0.7f);
        for (k = 0; k < 8; k++) add_ev(t0 + k * 2 * s, EV_LEAD, mel[k] - (bar % 2 ? 12 : 0), s * 1.5, 0.8f);
    }
    qsort(g_ev, (size_t)g_nev, sizeof g_ev[0], ev_cmp);
    g_loop_len = 16 * b;
}

static void play_ev(MdEngine *e, const Ev *v, double t)
{
    switch (v->kind) {
    case EV_KICK: md_kick(e, t, v->v); break;
    case EV_SNARE: md_snare(e, t, v->v); break;
    case EV_HAT: md_hat(e, t, v->v, v->m); break;
    case EV_CRASH: md_crash(e, t, v->v); break;
    case EV_BASS: md_bass_note(e, t, v->m, v->d, v->v); break;
    case EV_PAD: md_pad_note(e, t, v->m, v->d, v->v); break;
    default: md_inst(e, MD_INST_SYNTH, MD_LAY_LEAD, t, v->m, v->d, v->v); break;
    }
}

/* A little scheduler, like the web app's: play every note due in the next 0.1 s, looping the four bars. */
typedef struct { int next; double base; } Sched;
static void sched_run(Sched *sc, MdEngine *e, double upto)
{
    for (;;) {
        if (sc->next >= g_nev) { sc->next = 0; sc->base += g_loop_len; }
        if (sc->base + g_ev[sc->next].t >= upto) break;
        play_ev(e, &g_ev[sc->next], sc->base + g_ev[sc->next].t);
        sc->next++;
    }
}

/* ------------------------------------------------------------------ the chip itself */
/* How many clock cycles simple operations take, to decide how md-core should do its arithmetic. */

static volatile float g_sinkf, g_onef = 1e-7f, g_kf = 0.999f;
static volatile int32_t g_sinki, g_onei = 3;

/* The FPU's control register: bit 24 (FS) flushes tiny numbers (denormals) to zero, which md_render sets. Each
   tiny number would otherwise trap to the kernel. Some chips ignore the bit, so read it back. */
#if defined(__mips__) && !defined(__mips_soft_float)
#define HAVE_FCSR 1
static unsigned fcsr_get(void) { unsigned v; __asm__ volatile ("cfc1 %0, $31" : "=r"(v)); return v; }
static void fcsr_set(unsigned v) { __asm__ volatile ("ctc1 %0, $31" : : "r"(v)); }
#else
#define HAVE_FCSR 0
static unsigned fcsr_get(void) { return 0; }
static void fcsr_set(unsigned v) { (void)v; }
#endif

/* Real-time priority for the calling thread (SCHED_FIFO), so nothing else on the system can hold the sound
   up; 0 if it took, else the error number. */
static int set_rt(int on)
{
    struct sched_param sp;
    memset(&sp, 0, sizeof sp);
    sp.sched_priority = on ? 50 : 0;
    return pthread_setschedparam(pthread_self(), on ? SCHED_FIFO : SCHED_OTHER, &sp);
}

static void micro_line(const char *what, double secs, double ops, int mhz)
{
    logf_("chip: %-44s %6.1f cycles", what, secs * (mhz > 0 ? mhz : 996) * 1e6 / ops);
}

static void micro(int mhz)
{
    const long N = 1000000;
    float buf[64], x = 0, y = g_onef, k = g_kf, x0 = 0, x1 = 0, x2 = 0, x3 = 0;
    int32_t ib[64], ix = 0, iy = g_onei;
    double t;
    long i;
    int j, r;

    t = now_s(); for (i = 0; i < N; i++) { x += y; x += y; x += y; x += y; } t = now_s() - t;
    g_sinkf = x; micro_line("float add, each waiting for the last", t, 4.0 * N, mhz);
    t = now_s(); for (i = 0; i < N; i++) { x0 = x0 * k + y; x1 = x1 * k + y; x2 = x2 * k + y; x3 = x3 * k + y; } t = now_s() - t;
    g_sinkf = x0 + x1 + x2 + x3; micro_line("float multiply-add, 4 side by side (each)", t, 4.0 * N, mhz);
#define KEEP(v) __asm__ volatile ("" : "+r"(v))   /* stops the compiler working the loop out in advance */
    t = now_s(); for (i = 0; i < N; i++) { ix += iy; KEEP(ix); ix ^= iy; KEEP(ix); ix += iy; KEEP(ix); ix ^= iy; KEEP(ix); } t = now_s() - t;
    g_sinki = ix; micro_line("whole-number add, each waiting for the last", t, 4.0 * N, mhz);

    /* a biquad filter, as in md-core, over a 64-sample block: float, then 32-bit fixed point */
    for (j = 0; j < 64; j++) { buf[j] = (float)((j * 37) % 64) / 32.0f - 1.0f; ib[j] = (int32_t)(buf[j] * 1073741824.0f); }
    {
        float b0 = 0.02f, b1 = 0.04f, b2 = 0.02f, a1 = -1.6f, a2 = 0.68f, z1 = 0, z2 = 0;
        t = now_s();
        for (r = 0; r < N / 64; r++) for (j = 0; j < 64; j++) {
            float in = buf[j], o = b0 * in + z1;
            z1 = b1 * in - a1 * o + z2; z2 = b2 * in - a2 * o; buf[j] = o * 0.5f + in * 0.5f;
        }
        t = now_s() - t; g_sinkf = z1 + buf[3];
        micro_line("float biquad filter, per sample", t, (double)(N / 64) * 64, mhz);
    }
    {
        int32_t c0 = 21474836, c1 = 42949672, c2 = 21474836, d1 = -1717986918, d2 = 730144440;   /* Q2.30 */
        int32_t xa = 0, xb = 0, ya = 0, yb = 0;
        t = now_s();
        for (r = 0; r < N / 64; r++) for (j = 0; j < 64; j++) {
            int32_t in = ib[j], o;
            int64_t acc = (int64_t)c0 * in + (int64_t)c1 * xa + (int64_t)c2 * xb - (int64_t)d1 * ya - (int64_t)d2 * yb;
            o = (int32_t)(acc >> 30);
            xb = xa; xa = in; yb = ya; ya = o; ib[j] = (o >> 1) + (in >> 1);
        }
        t = now_s() - t; g_sinki = ya + ib[5];
        micro_line("fixed-point biquad filter, per sample", t, (double)(N / 64) * 64, mhz);
    }
    {   /* what md-core's fixed-point filters pay to get there and back: float to Q24 and back, four at a time */
        for (j = 0; j < 64; j++) buf[j] = (float)((j * 37) % 64) / 32.0f - 1.0f;
        t = now_s();
        for (r = 0; r < N / 64; r++) {
            for (j = 0; j < 64; j += 4) {
                float a = buf[j] * 16777216.0f, b = buf[j + 1] * 16777216.0f, c = buf[j + 2] * 16777216.0f, d = buf[j + 3] * 16777216.0f;
                ib[j] = (int32_t)a; ib[j + 1] = (int32_t)b; ib[j + 2] = (int32_t)c; ib[j + 3] = (int32_t)d;
            }
            KEEP(ib[r & 63]);
            for (j = 0; j < 64; j += 4) {
                float a = (float)ib[j], b = (float)ib[j + 1], c = (float)ib[j + 2], d = (float)ib[j + 3];
                buf[j] = a * (1.0f / 16777216.0f); buf[j + 1] = b * (1.0f / 16777216.0f); buf[j + 2] = c * (1.0f / 16777216.0f); buf[j + 3] = d * (1.0f / 16777216.0f);
            }
        }
        t = now_s() - t; g_sinkf = buf[7];
        micro_line("float to fixed point and back, per sample", t, (double)(N / 64) * 64, mhz);
    }
    {   /* a pass over a block: load, multiply, add into another buffer (mixing a voice in) */
        static float mixb[64];
        for (j = 0; j < 64; j++) buf[j] = (float)j * 0.01f;
        t = now_s();
        for (r = 0; r < N / 64; r++) { float g = g_kf; for (j = 0; j < 64; j++) mixb[j] += buf[j] * g; KEEP(r); }
        t = now_s() - t; g_sinkf = mixb[9];
        micro_line("mixing a block into another (x * g + y), per sample", t, (double)(N / 64) * 64, mhz);
        t = now_s();
        for (r = 0; r < N / 64; r++) {   /* as md-core's mix_in now: four loaded, worked and stored together */
            float g = g_kf;
            float *restrict o = mixb;
            const float *restrict x = buf;
            for (j = 0; j < 64; j += 4) {
                float x0 = x[j], x1 = x[j + 1], x2 = x[j + 2], x3 = x[j + 3];
                float o0 = o[j], o1 = o[j + 1], o2 = o[j + 2], o3 = o[j + 3];
                o[j] = o0 + x0 * g; o[j + 1] = o1 + x1 * g; o[j + 2] = o2 + x2 * g; o[j + 3] = o3 + x3 * g;
            }
            KEEP(r);
        }
        t = now_s() - t; g_sinkf = mixb[9];
        micro_line("the same, four samples at a time, per sample", t, (double)(N / 64) * 64, mhz);
        t = now_s();
        for (r = 0; r < N / 64; r++) {   /* storing only: what writing memory costs on its own */
            float g = g_kf;
            float *restrict o = mixb;
            for (j = 0; j < 64; j += 4) { o[j] = g; o[j + 1] = g; o[j + 2] = g; o[j + 3] = g; }
            KEEP(r);
        }
        t = now_s() - t; g_sinkf = mixb[9];
        micro_line("storing a block (no reading), per sample", t, (double)(N / 64) * 64, mhz);
        t = now_s();
        {
            float a0 = 0, a1 = 0, a2 = 0, a3 = 0;
            for (r = 0; r < N / 64; r++) {   /* reading only */
                const float *x = buf;
                for (j = 0; j < 64; j += 4) { a0 += x[j]; a1 += x[j + 1]; a2 += x[j + 2]; a3 += x[j + 3]; }
                KEEP(r);
            }
            g_sinkf = a0 + a1 + a2 + a3;
        }
        t = now_s() - t;
        micro_line("reading a block (adding it up), per sample", t, (double)(N / 64) * 64, mhz);
    }
    {   /* reading memory the cache does not hold: 4 MB, each read on a new cache line */
        size_t sz = 4u << 20, stride = 32, pos = 0;   /* a cache line apart: each read misses */
        unsigned char *mem = (unsigned char *)malloc(sz);
        if (mem) {
            unsigned sum = 0;
            long cnt = N / 4;
            memset(mem, 1, sz);
            t = now_s();
            for (i = 0; i < cnt; i++) { sum += mem[pos]; pos += stride; if (pos >= sz) pos -= sz; }
            t = now_s() - t; g_sinki = (int32_t)sum;
            micro_line("reading memory the cache doesn't hold, each", t, (double)cnt, mhz);
            free(mem);
        }
    }
    if (HAVE_FCSR) {   /* a tiny number (denormal), multiplied: with the flush bit off, then on */
        volatile float tiny = 1e-39f;
        unsigned f0 = fcsr_get(), f1;
        float a = 0;
        fcsr_set(f0 & ~(1u << 24));
        t = now_s(); for (i = 0; i < N / 50; i++) a += tiny * k; t = now_s() - t;
        g_sinkf = a; micro_line("float multiply-add on a tiny number, flush off", t, N / 50.0, mhz);
        fcsr_set(f0 | (1u << 24));
        f1 = fcsr_get();
        t = now_s(); for (i = 0; i < N / 50; i++) a += tiny * k; t = now_s() - t;
        g_sinkf = a; micro_line("float multiply-add on a tiny number, flush on", t, N / 50.0, mhz);
        logf_("chip: the flush bit %s when set (FPU control register 0x%08x, was 0x%08x)",
              (f1 >> 24) & 1 ? "stays on" : "DOES NOT STAY ON", f1, f0);
        fcsr_set(f0);
    }
    t = now_s(); for (i = 0; i < N / 20; i++) x += powf(1.0001f, (float)(i & 255)); t = now_s() - t;
    g_sinkf = x; micro_line("powf", t, N / 20.0, mhz);
    t = now_s(); for (i = 0; i < N / 20; i++) x += sinf((float)(i & 255) * 0.01f); t = now_s() - t;
    g_sinkf = x; micro_line("sinf", t, N / 20.0, mhz);
    t = now_s(); for (i = 0; i < N / 20; i++) x += expf((float)(i & 255) * -0.01f); t = now_s() - t;
    g_sinkf = x; micro_line("expf", t, N / 20.0, mhz);
    t = now_s(); for (i = 0; i < N / 20; i++) x += 1.0f / ((float)(i & 255) + 1.5f); t = now_s() - t;
    g_sinkf = x; micro_line("float divide", t, N / 20.0, mhz);
}

/* ------------------------------------------------------------------ timing (silent) */

typedef struct { char name[32]; int notes, voices; double usps; double per_note; double fit; } Result;
static Result g_res[48];
static int g_nres;
static double g_fx_usps;   /* effects on their own, microseconds per sample */

/* Render `secs` seconds in FRAMES-sized blocks; returns microseconds per sample, and the worst block's
   load (time taken over the block's own length) in *worst. */
static double time_render(MdEngine *e, double secs, double *worst, Sched *sc)
{
    static float buf[2 * FRAMES];
    int sr = md_sample_rate(e), total = (int)(secs * sr), done = 0;
    double t0 = now_s(), w = 0;
    while (done < total) {
        int n = total - done > FRAMES ? FRAMES : total - done;
        double b0 = now_s(), used;
        if (sc) sched_run(sc, e, md_time(e) + (double)n / sr + 0.1);
        md_render(e, buf, n);
        used = now_s() - b0;
        if (used * sr / n > w) w = used * sr / n;
        done += n;
    }
    if (worst) *worst = w;
    return (now_s() - t0) * 1e6 / total;
}

typedef void (*NoteFn)(MdEngine *e, int which, int k);
static void fn_inst(MdEngine *e, int w, int k) { md_inst(e, (MdInst)w, MD_LAY_LEAD, 0, 48 + k * 3, 3.0, 0.8f); }
static void fn_pad(MdEngine *e, int w, int k) { (void)w; md_pad_note(e, 0, 48 + k * 3, 3.0, 0.8f); }
static void fn_bass(MdEngine *e, int w, int k) { (void)w; md_bass_note(e, 0, 28 + k * 2, 3.0, 0.9f); }
static void fn_drums(MdEngine *e, int w, int k)
{
    (void)w;
    switch (k % 4) {
    case 0: md_kick(e, 0, 1); break;
    case 1: md_snare(e, 0, 1); break;
    case 2: md_hat(e, 0, 1, 1); break;
    default: md_crash(e, 0, 1); break;
    }
}

static void bench_one(const char *name, NoteFn fn, int which, const MdSettings *st, int nnotes, double secs, int sr)
{
    MdEngine *e = md_create(sr, POOL, 12345u);
    MdStats ms;
    Result *r = &g_res[g_nres];
    double us;
    int k;
    MdSettings dry = *st;
    if (!e || g_nres >= 48) return;
    dry.reverb = 0; dry.delay = 0;   /* the notes alone; the effects are timed with the band */
    md_set_settings(e, &dry);
    for (k = 0; k < nnotes; k++) fn(e, which, k);
    us = time_render(e, secs, NULL, NULL);
    md_stats(e, &ms);
    snprintf(r->name, sizeof r->name, "%s", name);
    r->notes = nnotes;
    r->voices = ms.voices_peak;   /* some sounds use two voices a note (organ, choir pad, upright bass) */
    r->usps = us;
    r->per_note = (us - g_fx_usps) / nnotes;
    r->fit = r->per_note > 0 ? (0.5e6 / sr - g_fx_usps) / r->per_note : 0;
    logf_("timing: %-17s %d notes (%2d voices)  %6.2f us/sample  load %5.1f%%  one note %5.2f us (%4.0f cycles)  notes in 50%%: %3.0f",
          r->name, nnotes, r->voices, us, us * sr / 1e4, r->per_note, r->per_note * read_cpu_mhz(), r->fit);
    g_nres++;
    md_destroy(e);
}

static double band_time(int sr, const MdSettings *st, double *worst, int *peak)
{
    MdEngine *e = md_create(sr, POOL, 12345u);
    Sched sc = { 0, 0 };
    MdStats ms;
    double us;
    if (!e) return 0;
    md_set_settings(e, st);
    us = time_render(e, g_loop_len * 2, worst, &sc);
    md_stats(e, &ms);
    if (peak) *peak = ms.voices_peak;
    md_destroy(e);
    return us;
}

/* ------------------------------------------------------------------ screen */

static Uint32 g_fb[SCREEN_W * SCREEN_H];
static Uint8 g_font[128][7];
static SDL_Renderer *g_ren;
static SDL_Texture *g_tex;

static void font_init(void)
{
    size_t i; int r, c;
    for (i = 0; i < sizeof md_font5x7 / sizeof md_font5x7[0]; i++) {
        unsigned char ch = (unsigned char)md_font5x7[i].ch;
        for (r = 0; r < 7; r++) {
            Uint8 bits = 0;
            for (c = 0; c < 5; c++) if (md_font5x7[i].rows[r][c] == '#') bits |= (Uint8)(0x10 >> c);
            g_font[ch][r] = bits;
        }
    }
}

static void fill(int x, int y, int w, int h, Uint32 col)
{
    int i, j;
    for (j = y; j < y + h; j++) if (j >= 0 && j < SCREEN_H)
        for (i = x; i < x + w; i++) if (i >= 0 && i < SCREEN_W) g_fb[j * SCREEN_W + i] = col;
}

static void text(int col, int row, Uint32 c, const char *fmt, ...)
{
    char buf[128]; va_list ap; int x = col * 6, y = row * 8, r, b; const char *p;
    va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    for (p = buf; *p; p++, x += 6) {
        unsigned char ch = (unsigned char)*p;
        if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch - 32);
        if (ch >= 128) ch = '?';
        for (r = 0; r < 7; r++) for (b = 0; b < 5; b++)
            if (g_font[ch][r] & (0x10 >> b)) {
                int px = x + b, py = y + r;
                if (px >= 0 && px < SCREEN_W && py >= 0 && py < SCREEN_H) g_fb[py * SCREEN_W + px] = c;
            }
    }
}

static void present(void)
{
    SDL_UpdateTexture(g_tex, NULL, g_fb, SCREEN_W * 4);
    SDL_RenderClear(g_ren);
    SDL_RenderCopy(g_ren, g_tex, NULL, NULL);
    SDL_RenderPresent(g_ren);
}

static const Uint32 BG = 0xFF101418, FG = 0xFFE8E8E8, DIM = 0xFF8A949E, HI = 0xFF7FD4FF;

static void header(const char *what)
{
    fill(0, 0, SCREEN_W, SCREEN_H, BG);
    fill(0, 0, SCREEN_W, 11, 0xFF26303A);
    text(1, 0, HI, "MUSIC DIRECTOR - ENGINE TEST %s", BENCH_VERSION);
    text(1, 2, FG, "%s", what);
}

static void progress(const char *step, int i, int n)
{
    header("TIMING THE ENGINE (SILENT, ABOUT A MINUTE)");
    text(1, 4, DIM, "%s", step);
    fill(10, 48, 300, 8, 0xFF2A333C);
    fill(10, 48, n ? 300 * i / n : 0, 8, 0xFF4CC36A);
    present();
    SDL_PumpEvents();
}

/* ------------------------------------------------------------------ a song from a backup */
/* If Terry copies a Music Director backup (the app's Backup button) into the handheld's home folder, the test
   also plays its song: offline for timing, then live with the load meter. The newest backup that loads is used. */

static MdSong *g_song;
static char g_song_name[96];
static double g_song_len;    /* seconds, with the drum arrangement's intro and ending */
static int g_song_voices = 64;
static const int g_voice_opts[3] = { 64, 48, 32 };

static char *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    char *buf = NULL;
    long n;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && n < 32L * 1024 * 1024 && fseek(f, 0, SEEK_SET) == 0
        && (buf = (char *)malloc((size_t)n + 1)) != NULL) {
        if (fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); buf = NULL; }
        else { buf[n] = 0; *len = (size_t)n; }
    }
    fclose(f);
    return buf;
}

static void find_song(const char *dir)
{
    DIR *d = opendir(dir);
    struct dirent *de;
    time_t best = 0;
    if (!d) return;
    while ((de = readdir(d)) != NULL) {
        size_t nl = strlen(de->d_name), len = 0;
        char path[1024], err[160];
        struct stat sb;
        char *text;
        MdSong *sg;
        if (nl < 6 || strcmp(de->d_name + nl - 5, ".json")) continue;
        if (snprintf(path, sizeof path, "%s/%s", dir, de->d_name) >= (int)sizeof path) continue;
        if (stat(path, &sb) || !S_ISREG(sb.st_mode) || (g_song && sb.st_mtime <= best)) continue;
        if (!(text = read_file(path, &len))) continue;
        sg = md_song_load(text, len, err, sizeof err);
        free(text);
        if (!sg) { logf_("backup: %s is not a backup that loads (%s)", path, err); continue; }
        if (g_song) md_song_free(g_song);
        g_song = sg; best = sb.st_mtime;
        snprintf(g_song_name, sizeof g_song_name, "%s", de->d_name);
    }
    closedir(d);
    if (g_song) {
        MdSongInfo inf;
        md_song_info(g_song, &inf);
        g_song_len = inf.bpm > 0 ? inf.song_bars * 240.0 / inf.bpm : 0;
        logf_("backup: playing the song from %s/%s: %.0f bpm, %d catches, %d pads, song %s (%d bars, %.0f s)",
              dir, g_song_name, inf.bpm, inf.clips, inf.pads, inf.order, inf.song_bars, g_song_len);
    } else logf_("backup: none in %s (copy a Music Director backup .json there to time a song)", dir);
}

/* ------------------------------------------------------------------ profiler */
/* A sampling profiler: while the song is timed, the kernel interrupts the program every millisecond or so of CPU
   time (SIGPROF) and the handler notes where it was (the program counter) and who called it (the return address).
   The counts go to md-bench-profile.txt; the addresses are matched to the engine's functions on the PC, against the
   same build with its symbols kept (bench/md-bench.full). On the PC the filters were half the time; on the device,
   making them faster saved only 3%, so this is to find out where the chip's time really goes. */
#define PROF_MAX 65536
static volatile unsigned g_prof_pc[PROF_MAX], g_prof_ra[PROF_MAX];
static volatile int g_prof_n;
static timer_t g_prof_timer;
static int g_prof_posix;      /* 1: a POSIX timer (fine-grained); 0: setitimer (the kernel's tick, coarser) */
static double g_prof_t0;
extern char __executable_start[], etext[];

static void prof_handler(int sig, siginfo_t *si, void *ctx)
{
    (void)sig; (void)si;
#if defined(__mips__)
    {
        ucontext_t *uc = (ucontext_t *)ctx;
        if (g_prof_n < PROF_MAX) {
            g_prof_pc[g_prof_n] = (unsigned)uc->uc_mcontext.pc;
            g_prof_ra[g_prof_n] = (unsigned)uc->uc_mcontext.gregs[31];
            g_prof_n++;
        }
    }
#else
    (void)ctx;
#endif
}

static void prof_start(void)
{
    struct sigaction sa;
    struct itimerval it;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = prof_handler;
    sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGPROF, &sa, NULL);
    g_prof_n = 0;
    g_prof_t0 = now_s();
    {   /* test 4 got one sample every 40 ms from setitimer (the kernel's tick); a POSIX timer can do 1 ms */
        struct sigevent sev;
        struct itimerspec ts;
        memset(&sev, 0, sizeof sev);
        sev.sigev_notify = SIGEV_SIGNAL; sev.sigev_signo = SIGPROF;
        memset(&ts, 0, sizeof ts);
        ts.it_interval.tv_nsec = 997000; ts.it_value.tv_nsec = 997000;   /* not quite 1 ms, so it doesn't lock to the buffers */
        g_prof_posix = timer_create(CLOCK_MONOTONIC, &sev, &g_prof_timer) == 0 && timer_settime(g_prof_timer, 0, &ts, NULL) == 0;
    }
    if (!g_prof_posix) {
        memset(&it, 0, sizeof it);
        it.it_interval.tv_usec = 1000; it.it_value.tv_usec = 1000;
        setitimer(ITIMER_PROF, &it, NULL);
    }
}

static int cmp_uint_desc(const void *a, const void *b)
{
    const unsigned *x = (const unsigned *)a, *y = (const unsigned *)b;
    return x[1] < y[1] ? 1 : x[1] > y[1] ? -1 : (x[0] > y[0]) - (x[0] < y[0]);
}

/* addresses with their counts, most first: n pairs in tab (address, count) */
static int prof_count(const volatile unsigned *addr, int only_outside, unsigned (*tab)[2], int max)
{
    int i, j, n = 0;
    unsigned lo = (unsigned)(size_t)__executable_start, hi = (unsigned)(size_t)etext;
    for (i = 0; i < g_prof_n; i++) {
        unsigned a = addr[i];
        if (only_outside && g_prof_pc[i] >= lo && g_prof_pc[i] < hi) continue;
        for (j = 0; j < n && tab[j][0] != a; j++) {}
        if (j < n) tab[j][1]++;
        else if (n < max) { tab[n][0] = a; tab[n][1] = 1; n++; }
    }
    qsort(tab, (size_t)n, sizeof tab[0], cmp_uint_desc);
    return n;
}

static void prof_stop(const char *home, const char *what)
{
    static unsigned tab[8192][2];
    struct itimerval it;
    char path[1024], line[512];
    FILE *f, *m;
    int i, n, inside = 0;
    unsigned lo = (unsigned)(size_t)__executable_start, hi = (unsigned)(size_t)etext;
    double secs = now_s() - g_prof_t0;
    if (g_prof_posix) timer_delete(g_prof_timer);
    memset(&it, 0, sizeof it);
    setitimer(ITIMER_PROF, &it, NULL);
    signal(SIGPROF, SIG_IGN);
    for (i = 0; i < g_prof_n; i++) if (g_prof_pc[i] >= lo && g_prof_pc[i] < hi) inside++;
    if (snprintf(path, sizeof path, "%s/md-bench-profile.txt", home) >= (int)sizeof path) return;
    if (!(f = fopen(path, "w"))) { logf_("profile: could not write %s", path); return; }
    fprintf(f, "# md-bench %s profile: %s\n# samples %d, in the program %d (text %08x-%08x)\n", BENCH_VERSION, what, g_prof_n, inside, lo, hi);
    if ((m = fopen("/proc/self/maps", "r")) != NULL) {
        while (fgets(line, sizeof line, m)) if (strstr(line, "r-xp")) fprintf(f, "map %s", line);
        fclose(m);
    }
    n = prof_count(g_prof_pc, 0, tab, 8192);
    for (i = 0; i < n; i++) fprintf(f, "pc %08x %u\n", tab[i][0], tab[i][1]);
    n = prof_count(g_prof_ra, 1, tab, 8192);   /* outside the program (libm, libc, the kernel's own page): who called */
    for (i = 0; i < n; i++) fprintf(f, "ra %08x %u\n", tab[i][0], tab[i][1]);
    fclose(f);
    logf_("profile: %d samples in %.1f s (%s timer, one every %.1f ms; %d in the program itself), written to %s", g_prof_n, secs,
          g_prof_posix ? "POSIX" : "setitimer", g_prof_n ? 1000.0 * secs / g_prof_n : 0.0, inside, path);
}

/* Time the song offline: `secs` of it from the top, in buffers of 1024 frames, as the live sound would ask.
   fixed: the filters in fixed point (the default) or float; rt: at real-time priority. The worst buffer is split
   into planning the notes (md_player_run: voices set up) and making the sound (md_render). */
typedef struct { double usps, worst, worst_plan, worst_render; int peak, stolen; double top[6], top_at[6], top_cpu[6]; int top_v[6]; } SongTime;
/* the CPU time this thread has used (only while it ran: time taken by other programs or the system isn't in it) */
static double cpu_s(void) { struct timespec ts; return clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) == 0 ? ts.tv_sec + ts.tv_nsec * 1e-9 : 0; }
static void song_time(int sr, int voices, double secs, int fixed, SongTime *r)
{
    int j;
    MdEngine *e = md_create(sr, voices, 1u);
    MdPlayer *p;
    static float buf[2 * 1024];
    double total = 0;
    long frames = (long)(secs * sr), done = 0;
    MdStats ms;
    memset(r, 0, sizeof *r);
    if (!e) return;
    if (!(p = md_player_new(e, g_song, 1u))) { md_destroy(e); return; }
    md_fixed_filters(fixed);
    md_player_song(p, 0);
    while (done < frames) {
        int n = frames - done > 1024 ? 1024 : (int)(frames - done);
        double c0 = cpu_s(), t0 = now_s(), t1, t2, c2, per = (double)sr / n;
        md_player_run(p, md_time(e) + 0.25);
        t1 = now_s();
        md_render(e, buf, n);
        t2 = now_s();
        c2 = cpu_s();
        total += t2 - t0;
        if ((t2 - t0) * per > r->worst) r->worst = (t2 - t0) * per;
        if ((t1 - t0) * per > r->worst_plan) r->worst_plan = (t1 - t0) * per;
        if ((t2 - t1) * per > r->worst_render) r->worst_render = (t2 - t1) * per;
        {   /* the six worst buffers, with where in the song they were and how many voices sounded */
            double ld = (t2 - t0) * per;
            if (ld > r->top[5]) {
                MdStats st;
                md_stats(e, &st);
                for (j = 5; j > 0 && r->top[j - 1] < ld; j--) { r->top[j] = r->top[j - 1]; r->top_at[j] = r->top_at[j - 1]; r->top_v[j] = r->top_v[j - 1]; r->top_cpu[j] = r->top_cpu[j - 1]; }
                r->top[j] = ld; r->top_at[j] = (double)done / sr; r->top_v[j] = st.voices_active; r->top_cpu[j] = (c2 - c0) * per;
            }
        }
        done += n;
    }
    md_fixed_filters(1);
    md_stats(e, &ms);
    r->peak = ms.voices_peak;
    r->stolen = (int)ms.voices_stolen;
    md_player_free(p);
    md_destroy(e);
    r->usps = total / frames * 1e6;
}

/* ------------------------------------------------------------------ live playing */

typedef struct {
    MdEngine *e;
    MdPlayer *p;             /* playing the song from the backup, or NULL: the band */
    Sched sc;
    int freq, frames;
    volatile double win_busy, win_audio, win_peak, win_peak_cpu;   /* since the last log line: seconds busy, audio seconds, worst buffer
                                                                     (and the sound thread's own CPU time in it) */
    float buf[2 * FRAMES];
    volatile double load_avg, load_peak;
    volatile int gaps, callbacks, voices;
    Uint64 last;
    int rt_have, rt_err, pol0, prio0;   /* the sound thread: real-time priority as asked (g_rt_want), as it started */
    unsigned fcsr;                      /* its FPU control register after rendering */
} Live;
static volatile int g_rt_want;
static Live g_live;
static SDL_AudioDeviceID g_dev;

static void SDLCALL audio_cb(void *ud, Uint8 *stream, int len)
{
    Live *a = (Live *)ud;
    Uint64 t0 = SDL_GetPerformanceCounter();
    double c0 = cpu_s();
    Sint16 *out = (Sint16 *)stream;
    int frames = len / 4, done = 0, i;
    if (a->last && a->callbacks > a->freq / frames) {
        double gap = (double)(t0 - a->last) / g_pf;
        if (gap > 1.8 * frames / a->freq) a->gaps++;
    }
    a->last = t0;
    if (a->callbacks == 0) {
        struct sched_param sp;
        a->pol0 = sched_getscheduler(0);
        a->prio0 = pthread_getschedparam(pthread_self(), &i, &sp) == 0 ? sp.sched_priority : -1;
    }
    if (g_rt_want != a->rt_have) { a->rt_err = set_rt(g_rt_want); a->rt_have = g_rt_want; }
    while (done < frames) {
        int n = frames - done > FRAMES ? FRAMES : frames - done;
        if (a->p) md_player_run(a->p, md_time(a->e) + (double)n / a->freq + 0.25);   /* the app plans 0.25 s ahead on phones */
        else sched_run(&a->sc, a->e, md_time(a->e) + (double)n / a->freq + 0.1);
        md_render(a->e, a->buf, n);
        for (i = 0; i < 2 * n; i++) {
            float x = a->buf[i] * 32767.0f;
            out[2 * done + i] = (Sint16)(x > 32767.0f ? 32767 : x < -32768.0f ? -32768 : (int)x);
        }
        done += n;
    }
    a->fcsr = fcsr_get();
    {
        double busy = (double)(SDL_GetPerformanceCounter() - t0) / g_pf, load = busy * a->freq / frames;
        MdStats ms;
        a->win_busy += busy; a->win_audio += (double)frames / a->freq;
        if (load > a->win_peak) { a->win_peak = load; a->win_peak_cpu = (cpu_s() - c0) * a->freq / frames; }
        md_stats(a->e, &ms);
        a->voices = ms.voices_active;
        a->load_avg = a->load_avg * 0.9 + load * 0.1;
        if (load > a->load_peak && a->callbacks > a->freq / frames) a->load_peak = load;
        a->callbacks++;
    }
}

static int g_song_mode;   /* live: 1 plays the backup's song, 0 the band */
static int live_open(int freq)
{
    SDL_AudioSpec want, have;
    MdSettings st;
    if (g_dev) SDL_CloseAudioDevice(g_dev);
    g_dev = 0;
    if (g_live.p) md_player_free(g_live.p);
    if (g_live.e) md_destroy(g_live.e);
    memset(&g_live, 0, sizeof g_live);
    g_rt_want = 0;   /* a new sound thread starts at normal priority */
    SDL_zero(want);
    want.freq = freq; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = (Uint16)g_bufsizes[g_bufi];
    want.callback = audio_cb; want.userdata = &g_live;
    g_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE | SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
    if (!g_dev) { logf_("audio: could not open: %s", SDL_GetError()); return -1; }
    g_live.freq = have.freq;
    g_live.frames = have.samples;
    g_live.e = md_create(have.freq, g_song_mode ? g_song_voices : POOL, 12345u);
    if (!g_live.e) { logf_("md_create failed"); SDL_CloseAudioDevice(g_dev); g_dev = 0; return -1; }
    if (g_song_mode && (g_live.p = md_player_new(g_live.e, g_song, 1u)) != NULL) {
        md_player_song(g_live.p, 0);
        logf_("live: playing the song at %d Hz, buffer %d frames (%.1f ms), %d voices", have.freq, have.samples,
              1000.0 * have.samples / have.freq, g_song_voices);
    } else {
        md_default_settings(&st);
        md_set_settings(g_live.e, &st);
        logf_("live: playing the band at %d Hz, buffer %d frames (%.1f ms)", have.freq, have.samples,
              1000.0 * have.samples / have.freq);
    }
    SDL_PauseAudioDevice(g_dev, 0);
    return 0;
}

/* ------------------------------------------------------------------ storage card */
/* Phase 0 looked for /media/sdcard; the firmware mounts the second card under its own name instead
   (/media/<card name>), so look for the second card's device, mmcblk1. */

static char g_card[64] = "NOT FOUND";
static void check_card(void)
{
    FILE *f = fopen("/proc/mounts", "r");
    char line[512], dev[256], mnt[256], path[300], *s, *d;
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "%255s %255s", dev, mnt) != 2 || strncmp(dev, "/dev/mmcblk1", 12)) continue;
        for (s = d = mnt; *s; s++, d++) {   /* /proc/mounts writes a space as \040 */
            if (s[0] == '\\' && s[1] == '0' && s[2] == '4' && s[3] == '0') { *d = ' '; s += 3; } else *d = *s;
        }
        *d = 0;
        snprintf(path, sizeof path, "%s/md-bench-test.txt", mnt);
        f = freopen(path, "w", f);
        if (f && fputs("Music Director test file: safe to delete.\n", f) >= 0 && fclose(f) == 0) {
            f = NULL;
            remove(path);
            snprintf(g_card, sizeof g_card, "WRITE OK");
            logf_("storage card: %s mounted at %s; wrote and deleted a test file", dev, mnt);
        } else {
            snprintf(g_card, sizeof g_card, "FOUND, CAN'T WRITE");
            logf_("storage card: %s mounted at %s but cannot write %s", dev, mnt, path);
        }
        if (f) fclose(f);
        return;
    }
    fclose(f);
    logf_("storage card: no second card (mmcblk1) mounted");
}

/* ------------------------------------------------------------------ main */

int main(int argc, char **argv)
{
    static const char *pads[MD_PAD_COUNT] = { "pad saw", "pad choir", "pad supersaw", "pad drawbar", "pad organ", "pad strings" };
    static const char *basses[MD_BASS_COUNT] = { "bass pulse", "bass sub", "bass pick", "bass upright", "bass grit" };
    static const char *kits[MD_KIT_COUNT] = { "drums gated", "drums tight", "drums heavy", "drums brushes", "drums industrial" };
    SDL_Window *win;
    SDL_RendererInfo ri;
    MdSettings st;
    char logpath[512], name[40];
    const char *home = getenv("HOME"), *test_secs = getenv("MD_TEST_SECONDS");
    int running = 1, i, steps, step = 0, mhz, rate_hi = 0;   /* live at 32 kHz: Terry's choice */
    double fx_worst, band_us, band_dry_us, band_worst, band32_us, band32_worst, lo = 1e9, hi = 0;
    SongTime sgt[2];
    double song_secs = 0, song_t0 = 0, song_end = -1;
    int vi = 0, logged_thread = 0;
    Uint32 started, last_log = 0, last_draw = 0;
    (void)argc; (void)argv;

    snprintf(logpath, sizeof logpath, "%s/md-bench.log", home ? home : ".");
    g_log = fopen(logpath, "w");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) { logf_("SDL_Init failed: %s", SDL_GetError()); return 1; }
    g_pf = (double)SDL_GetPerformanceFrequency();
#ifdef MD_HANDHELD
    win = SDL_CreateWindow("MD engine test", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, SCREEN_W, SCREEN_H, SDL_WINDOW_FULLSCREEN);
#else
    win = SDL_CreateWindow("MD engine test (desktop)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, SCREEN_W * 3, SCREEN_H * 3, SDL_WINDOW_RESIZABLE);
#endif
    if (!win) { logf_("window failed: %s", SDL_GetError()); return 1; }
    g_ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC);
    if (!g_ren) g_ren = SDL_CreateRenderer(win, -1, 0);
    if (!g_ren) g_ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!g_ren) { logf_("renderer failed: %s", SDL_GetError()); return 1; }
    SDL_GetRendererInfo(g_ren, &ri);
    SDL_RenderSetLogicalSize(g_ren, SCREEN_W, SCREEN_H);
    g_tex = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
    SDL_ShowCursor(SDL_DISABLE);
    font_init();
    band_build();

    mhz = read_cpu_mhz();
    logf_("Music Director engine test %s (%s). Log: %s", BENCH_VERSION, BENCH_WHAT, logpath);
    logf_("SDL video %s, CPU %d MHz (0 = unknown). Times are microseconds of CPU per sample of sound;", SDL_GetCurrentVideoDriver(), mhz);
    logf_("at 44100 Hz a sample lasts 22.7 us, so half the chip is 11.3 us per sample.");
    check_card();
    find_song(home ? home : ".");

    /* ---- 1. timing, silent ---- */
    md_default_settings(&st);
    steps = 1 + MD_INST_COUNT + MD_PAD_COUNT + MD_BASS_COUNT + MD_KIT_COUNT + 2 + (g_song ? 2 : 0);
    progress("THE CHIP ITSELF", step, steps);
    micro(mhz);
    progress("SILENCE", step++, steps);
    {
        MdEngine *e = md_create(44100, POOL, 1u);
        if (!e) { logf_("md_create failed"); return 1; }
        md_set_settings(e, &st);
        g_fx_usps = time_render(e, 2.0, &fx_worst, NULL);
        md_destroy(e);
        logf_("timing: silence (effects with nothing to do): %.2f us/sample, load %.1f%%",
              g_fx_usps, g_fx_usps * 4.41);
    }
    for (i = 0; i < MD_INST_COUNT; i++) {
        snprintf(name, sizeof name, "lead %s", md_inst_name((MdInst)i));
        progress(name, step++, steps);
        bench_one(name, fn_inst, i, &st, 8, 1.0, 44100);
    }
    for (i = 0; i < MD_PAD_COUNT; i++) {
        MdSettings s2 = st; s2.pad_inst = (MdPadInst)i;
        progress(pads[i], step++, steps);
        bench_one(pads[i], fn_pad, 0, &s2, 8, 1.0, 44100);
    }
    for (i = 0; i < MD_BASS_COUNT; i++) {
        MdSettings s2 = st; s2.bass_inst = (MdBassInst)i;
        progress(basses[i], step++, steps);
        bench_one(basses[i], fn_bass, 0, &s2, 8, 1.0, 44100);
    }
    for (i = 0; i < MD_KIT_COUNT; i++) {
        MdSettings s2 = st; s2.kit = (MdKit)i;
        progress(kits[i], step++, steps);
        bench_one(kits[i], fn_drums, 0, &s2, 8, 0.15, 44100);   /* 2 each of kick, snare, open hat, crash: their loud start */
    }
    for (i = 0; i < g_nres; i++) {
        if (g_res[i].per_note > 0 && g_res[i].per_note < lo) lo = g_res[i].per_note;
        if (g_res[i].per_note > hi) hi = g_res[i].per_note;
    }
    progress("THE BAND, 44.1 KHZ", step++, steps);
    {
        MdSettings dryst = st;
        double w2;
        int pk;
        band_us = band_time(44100, &st, &band_worst, &pk);
        logf_("timing: the band (4 bars, played twice) at 44100 Hz: %.2f us/sample, load %.1f%%, worst block %.1f%%, peak voices %d",
              band_us, band_us * 4.41, band_worst * 100, pk);
        dryst.reverb = 0; dryst.delay = 0; dryst.gate = 0;
        band_dry_us = band_time(44100, &dryst, &w2, NULL);
        logf_("timing: the band with no reverb, echo or gated reverb: %.2f us/sample, load %.1f%%, so the effects cost %.1f%%",
              band_dry_us, band_dry_us * 4.41, (band_us - band_dry_us) * 4.41);
    }
    progress("THE BAND, 32 KHZ", step++, steps);
    band32_us = band_time(32000, &st, &band32_worst, NULL);
    logf_("timing: the band at 32000 Hz: %.2f us/sample, load %.1f%%, worst block %.1f%%",
          band32_us, band32_us * 3.2, band32_worst * 100);
    memset(sgt, 0, sizeof sgt);
    if (g_song) {   /* the first 30 s of the song (or all of it), 64 voices: 44.1 kHz with the profiler on, then 32 kHz.
                       (Test 3 settled the rest: float filters only 3% slower, real-time priority refused to apps.) */
        static const int srs[2] = { 44100, 32000 };
        int k;
        song_secs = g_song_len > 0 && g_song_len < 30 ? g_song_len : 30;
        for (k = 0; k < 2; k++) {
            progress(k == 0 ? "YOUR SONG, 44.1 KHZ (AND WHERE THE TIME GOES)" : "YOUR SONG, 32 KHZ", step++, steps);
            if (k == 0) prof_start();
            song_time(srs[k], 64, song_secs, 1, &sgt[k]);
            if (k == 0) {
                char tb[400];
                int q, o = 0;
                prof_stop(home ? home : ".", "the song's first 30 s, 44.1 kHz");
                for (q = 0; q < 6 && sgt[0].top[q] > 0; q++)   /* "of which this program" is its own CPU time: the rest went to others */
                    o += snprintf(tb + o, sizeof tb - o, "%s%.0f%% at %.1f s (%d voices; this program %.0f%%)", q ? ", " : "",
                                  sgt[0].top[q] * 100, sgt[0].top_at[q], sgt[0].top_v[q], sgt[0].top_cpu[q] * 100);
                logf_("timing: its six worst buffers: %s", tb);
            }
            logf_("timing: the song's first %.0f s at %d Hz: %.2f us/sample, load %.1f%%, worst buffer (1024) %.1f%% "
                  "(planning notes %.1f%%, sound %.1f%%), peak voices %d, notes stolen %d",
                  song_secs, srs[k], sgt[k].usps, sgt[k].usps * srs[k] / 1e4, sgt[k].worst * 100, sgt[k].worst_plan * 100,
                  sgt[k].worst_render * 100, sgt[k].peak, sgt[k].stolen);
        }
    }
    logf_("summary: effects while the band plays %.1f%% of the chip; one note %.2f to %.2f us/sample; at 44.1 kHz between %.0f and %.0f notes at once fit in half the chip beside them",
          (band_us - band_dry_us) * 4.41, lo, hi, (0.5e6 / 44100 - (band_us - band_dry_us)) / hi, (0.5e6 / 44100 - (band_us - band_dry_us)) / lo);

    /* ---- 2. listening ---- */
    g_song_mode = g_song != NULL;
    live_open(32000);
    song_t0 = g_live.e ? md_time(g_live.e) : 0;
    started = SDL_GetTicks();
    while (running) {
        SDL_Event ev;
        Uint32 now = SDL_GetTicks();
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = 0;
            if (ev.type == SDL_KEYDOWN && !ev.key.repeat) switch (ev.key.keysym.sym) {
                case SDLK_ESCAPE: running = 0; break;
                case SDLK_LCTRL:   /* A: from the top */
                    SDL_LockAudioDevice(g_dev);
                    if (g_live.p) { md_player_song(g_live.p, 0); song_t0 = md_time(g_live.e); song_end = -1; }
                    else { g_live.sc.next = 0; g_live.sc.base = md_time(g_live.e) + 0.1; }
                    SDL_UnlockAudioDevice(g_dev);
                    break;
                case SDLK_LALT:   /* B: filters in fixed point or float */
                    SDL_LockAudioDevice(g_dev);
                    md_fixed_filters(!md_fixed_filters_on());
                    SDL_UnlockAudioDevice(g_dev);
                    logf_("live: filters now %s", md_fixed_filters_on() ? "fixed point" : "float");
                    break;
                case SDLK_PAGEUP:   /* L2: real-time priority for the sound */
                    g_rt_want = !g_rt_want;
                    logf_("live: asking for %s priority for the sound", g_rt_want ? "real-time" : "normal");
                    break;
                case SDLK_SPACE:   /* Y: the song or the band */
                    if (g_song) { g_song_mode = !g_song_mode; live_open(rate_hi ? 44100 : 32000); song_t0 = md_time(g_live.e); song_end = -1; }
                    break;
                case SDLK_LSHIFT:   /* X: the song's voices, 64, 48 or 32 */
                    if (g_song_mode) { vi = (vi + 1) % 3; g_song_voices = g_voice_opts[vi]; live_open(rate_hi ? 44100 : 32000); song_t0 = md_time(g_live.e); song_end = -1; }
                    break;
                case SDLK_RETURN: rate_hi = !rate_hi; live_open(rate_hi ? 44100 : 32000); song_t0 = md_time(g_live.e); song_end = -1; break;
                case SDLK_PAGEDOWN: g_live.load_peak = 0; g_live.gaps = 0; break;
                case SDLK_TAB: if (g_bufi > 0) { g_bufi--; live_open(rate_hi ? 44100 : 32000); song_t0 = md_time(g_live.e); song_end = -1; } break;
                case SDLK_BACKSPACE: if (g_bufi < 2) { g_bufi++; live_open(rate_hi ? 44100 : 32000); song_t0 = md_time(g_live.e); song_end = -1; } break;
                default: break;
            }
        }
        if (test_secs && now - started > (Uint32)(atoi(test_secs) * 1000)) running = 0;
        if (g_live.p) {   /* the song: start it again 3 s after it ends */
            MdPlayerState ps;
            double t = md_time(g_live.e);
            SDL_LockAudioDevice(g_dev);
            md_player_state(g_live.p, &ps);
            if (ps.song_on) song_end = -1;
            else if (song_end < 0) song_end = t;
            else if (t - song_end > 3) { md_player_song(g_live.p, 0); song_t0 = md_time(g_live.e); song_end = -1; logf_("live: the song again from the top"); }
            SDL_UnlockAudioDevice(g_dev);
        }
        if (now - last_log > (g_live.p ? 5000u : 10000u)) {
            double busy, aud, wpk, wcpu;
            SDL_LockAudioDevice(g_dev);
            busy = g_live.win_busy; aud = g_live.win_audio; wpk = g_live.win_peak; wcpu = g_live.win_peak_cpu;
            g_live.win_busy = g_live.win_audio = g_live.win_peak = g_live.win_peak_cpu = 0;
            SDL_UnlockAudioDevice(g_dev);
            if (!logged_thread && g_live.callbacks > 0) {
                logf_("live: the sound thread started with scheduling policy %d (0 normal, 1 real-time FIFO, 2 round robin), priority %d; "
                      "its flush bit is %s (FPU control register 0x%08x)", g_live.pol0, g_live.prio0,
                      HAVE_FCSR ? ((g_live.fcsr >> 24) & 1 ? "on" : "OFF") : "not on this chip", g_live.fcsr);
                logged_thread = 1;
            }
            if (g_live.rt_have && aud > 0 && busy / aud > 1.0) {   /* real time and over the chip: give the rest a chance */
                g_rt_want = 0;
                logf_("live: the sound needed more than the whole chip at real-time priority, so back to normal priority");
            }
            if (g_live.p) {
                double at = md_time(g_live.e) - song_t0;
                logf_("song at %d:%04.1f: %d Hz, buffer %d, %d voices, filters %s, priority %s: load %.1f%% (last 5 s), worst buffer %.1f%% (the sound itself %.1f%%), gaps %d so far, voices now %d",
                      (int)(at / 60), at - 60 * (int)(at / 60), g_live.freq, g_live.frames, g_song_voices,
                      md_fixed_filters_on() ? "fixed" : "float", g_live.rt_have ? (g_live.rt_err ? "real-time REFUSED" : "real-time") : "normal",
                      aud > 0 ? 100 * busy / aud : 0, 100 * wpk, 100 * wcpu, g_live.gaps, g_live.voices);
            } else
                logf_("live: %d Hz, buffer %d, filters %s, priority %s, load avg %.1f%% peak %.1f%%, gaps %d, voices now %d, CPU %d MHz",
                      g_live.freq, g_live.frames, md_fixed_filters_on() ? "fixed" : "float",
                      g_live.rt_have ? (g_live.rt_err ? "real-time REFUSED" : "real-time") : "normal",
                      100 * g_live.load_avg, 100 * g_live.load_peak, g_live.gaps, g_live.voices, read_cpu_mhz());
            last_log = now;
        }
        if (now - last_draw < 100) { SDL_Delay(10); continue; }   /* the screen 10 times a second: more of the chip for the sound */
        last_draw = now;
        {
            double ld = g_live.load_avg, pk = g_live.load_peak;
            int barw = (int)(ld * 300), px = (int)(pk * 300), r = 12;
            if (g_live.p) {
                double at = md_time(g_live.e) - song_t0;
                header("PLAYING YOUR SONG");
                text(1, 3, DIM, "SONG"); text(9, 3, FG, "%d:%02d OF %d:%02d, %d VOICES", (int)(at / 60), (int)at % 60,
                                                (int)(g_song_len / 60), (int)g_song_len % 60, g_song_voices);
            } else header("PLAYING THE BAND (4 BARS, ROUND AND ROUND)");
            text(1, 4, DIM, "SOUND"); text(9, 4, FG, "%d HZ, BUFFER %d (%.0f MS)", g_live.freq, g_live.frames, 1000.0 * g_live.frames / g_live.freq);
            text(1, 5, DIM, "LOAD"); text(9, 5, FG, "NOW %3.0f%%  PEAK %3.0f%%  GAPS %d", 100 * ld, 100 * pk, g_live.gaps);
            fill(10, 50, 300, 8, 0xFF2A333C);
            fill(10, 50, barw > 300 ? 300 : barw, 8, ld < 0.5 ? 0xFF4CC36A : ld < 0.8 ? 0xFFF0B030 : 0xFFE04848);
            fill(160, 48, 1, 12, DIM);
            fill(10 + (px > 299 ? 299 : px), 48, 2, 12, 0xFFFFFFFF);
            text(1, 10, DIM, "FILTERS"); text(9, 10, FG, "%s, PRIORITY %s", md_fixed_filters_on() ? "FIXED POINT" : "FLOAT",
                                              g_live.rt_have ? (g_live.rt_err ? "REAL-TIME REFUSED" : "REAL-TIME") : "NORMAL");
            text(1, 8, DIM, "VOICES"); text(9, 8, FG, "%d SOUNDING", g_live.voices);
            text(1, 9, DIM, "CARD 2"); text(9, 9, FG, "%s", g_card);
            text(1, 11, HI, "TIMING RESULTS (44.1 KHZ)");
            text(1, r++, FG, "EFFECTS (BUSY)  %4.1f%% OF THE CHIP", (band_us - band_dry_us) * 4.41);
            text(1, r++, FG, "THE BAND        %4.1f%% (WORST MOMENT %3.0f%%)", band_us * 4.41, band_worst * 100);
            text(1, r++, FG, "THE BAND 32KHZ  %4.1f%%", band32_us * 3.2);
            text(1, r++, FG, "NOTES AT ONCE IN HALF THE CHIP: %.0f TO %.0f", (0.5e6 / 44100 - (band_us - band_dry_us)) / hi, (0.5e6 / 44100 - (band_us - band_dry_us)) / lo);
            if (g_song) {
                text(1, r++, FG, "YOUR SONG       %4.1f%% (WORST %3.0f%%)", sgt[0].usps * 4.41, sgt[0].worst * 100);
                text(1, r++, FG, "YOUR SONG 32KHZ %4.1f%%  (FIRST %.0f S, PEAK %d VOICES)", sgt[1].usps * 3.2, song_secs, sgt[0].peak);
            } else text(1, r++, DIM, "(DEPENDS ON THE SOUND; DETAILS IN THE LOG)");
            text(1, 20, DIM, "A  FROM THE TOP           START  44/32 KHZ");
            text(1, 21, DIM, "B  FILTERS FIXED/FLOAT    L2  REAL-TIME");
            text(1, 22, DIM, "L1/R1  BUFFER SIZE        R2  RESET PEAK");
            text(1, 23, DIM, g_song ? "Y  SONG/BAND   X  VOICES  SELECT  QUIT" : "SELECT  QUIT");
            text(1, 26, DIM, "LOG: %s", logpath);
            present();
        }
    }
    logf_("quit: %d Hz, load avg %.1f%% peak %.1f%%, gaps %d", g_live.freq, 100 * g_live.load_avg, 100 * g_live.load_peak, g_live.gaps);
    if (g_dev) SDL_CloseAudioDevice(g_dev);
    if (g_live.p) md_player_free(g_live.p);
    if (g_live.e) md_destroy(g_live.e);
    if (g_song) md_song_free(g_song);
    SDL_DestroyTexture(g_tex);
    SDL_DestroyRenderer(g_ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    if (g_log) fclose(g_log);
    return 0;
}
