/* md_bench.c: Music Director handheld, engine test on the RG280V.
 *
 * Phase 0 measured simple test voices. This measures md-core itself, the real engine:
 *  1. Timing (silent, about half a minute): the effects on their own, then 8 notes at once of every
 *     lead instrument, pad, bass and drum kit, then four bars of a full band. Each result is how much
 *     of the chip it takes, and how many such notes at once fit in half the chip at 44.1 kHz.
 *  2. Listening: the same four bars of a full band play live, round and round, with the load meter.
 * Everything goes to md-bench.log in the home folder (Home over the USB cable).
 *
 * Buttons: A  start the band again   START  switch 44.1 / 32 kHz   R2  reset peak   SELECT  quit
 * MD_TEST_SECONDS=n quits after n seconds (for testing under QEMU).
 * Plain C99 with SDL2 (2.0.16 on the device). See README.md in this folder. */

#include <SDL.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "md_core.h"
#include "../phase0/font5x7.h"

#define SCREEN_W 320
#define SCREEN_H 240
#define POOL 64            /* voice pool for the live band */
#define FRAMES 512         /* audio buffer, as in Phase 0 */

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
    if (!e || g_nres >= 48) return;
    md_set_settings(e, st);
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
    text(1, 0, HI, "MUSIC DIRECTOR - ENGINE TEST");
    text(1, 2, FG, "%s", what);
}

static void progress(const char *step, int i, int n)
{
    header("TIMING THE ENGINE (SILENT, ABOUT 30 SECONDS)");
    text(1, 4, DIM, "%s", step);
    fill(10, 48, 300, 8, 0xFF2A333C);
    fill(10, 48, n ? 300 * i / n : 0, 8, 0xFF4CC36A);
    present();
    SDL_PumpEvents();
}

/* ------------------------------------------------------------------ live playing */

typedef struct {
    MdEngine *e;
    Sched sc;
    int freq;
    float buf[2 * FRAMES];
    volatile double load_avg, load_peak;
    volatile int gaps, callbacks, voices;
    Uint64 last;
} Live;
static Live g_live;
static SDL_AudioDeviceID g_dev;

static void SDLCALL audio_cb(void *ud, Uint8 *stream, int len)
{
    Live *a = (Live *)ud;
    Uint64 t0 = SDL_GetPerformanceCounter();
    Sint16 *out = (Sint16 *)stream;
    int frames = len / 4, done = 0, i;
    if (a->last && a->callbacks > a->freq / FRAMES) {
        double gap = (double)(t0 - a->last) / g_pf;
        if (gap > 1.8 * frames / a->freq) a->gaps++;
    }
    a->last = t0;
    while (done < frames) {
        int n = frames - done > FRAMES ? FRAMES : frames - done;
        sched_run(&a->sc, a->e, md_time(a->e) + (double)n / a->freq + 0.1);
        md_render(a->e, a->buf, n);
        for (i = 0; i < 2 * n; i++) {
            float x = a->buf[i] * 32767.0f;
            out[2 * done + i] = (Sint16)(x > 32767.0f ? 32767 : x < -32768.0f ? -32768 : (int)x);
        }
        done += n;
    }
    {
        double load = (double)(SDL_GetPerformanceCounter() - t0) / g_pf * a->freq / frames;
        MdStats ms;
        md_stats(a->e, &ms);
        a->voices = ms.voices_active;
        a->load_avg = a->load_avg * 0.9 + load * 0.1;
        if (load > a->load_peak && a->callbacks > a->freq / FRAMES) a->load_peak = load;
        a->callbacks++;
    }
}

static int live_open(int freq)
{
    SDL_AudioSpec want, have;
    MdSettings st;
    if (g_dev) SDL_CloseAudioDevice(g_dev);
    g_dev = 0;
    if (g_live.e) md_destroy(g_live.e);
    memset(&g_live, 0, sizeof g_live);
    SDL_zero(want);
    want.freq = freq; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = FRAMES;
    want.callback = audio_cb; want.userdata = &g_live;
    g_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (!g_dev) { logf_("audio: could not open: %s", SDL_GetError()); return -1; }
    g_live.freq = have.freq;
    g_live.e = md_create(have.freq, POOL, 12345u);
    if (!g_live.e) { logf_("md_create failed"); SDL_CloseAudioDevice(g_dev); g_dev = 0; return -1; }
    md_default_settings(&st);
    md_set_settings(g_live.e, &st);
    logf_("live: playing the band at %d Hz, buffer %d frames (%.1f ms)", have.freq, have.samples,
          1000.0 * have.samples / have.freq);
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
    int running = 1, i, steps, step = 0, mhz, rate_hi = 1;
    double fx_worst, band_us, band_worst, band32_us, band32_worst, lo = 1e9, hi = 0;
    MdStats ms;
    Uint32 started, last_log = 0;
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
    logf_("Music Director engine test. Log: %s", logpath);
    logf_("SDL video %s, CPU %d MHz (0 = unknown). Times are microseconds of CPU per sample of sound;", SDL_GetCurrentVideoDriver(), mhz);
    logf_("at 44100 Hz a sample lasts 22.7 us, so half the chip is 11.3 us per sample.");
    check_card();

    /* ---- 1. timing, silent ---- */
    md_default_settings(&st);
    steps = 1 + MD_INST_COUNT + MD_PAD_COUNT + MD_BASS_COUNT + MD_KIT_COUNT + 2;
    progress("EFFECTS ON THEIR OWN", step++, steps);
    {
        MdEngine *e = md_create(44100, POOL, 1u);
        if (!e) { logf_("md_create failed"); return 1; }
        md_set_settings(e, &st);
        g_fx_usps = time_render(e, 2.0, &fx_worst, NULL);
        md_destroy(e);
        logf_("timing: effects on their own (reverb, echo, gated reverb, compressor, limiter): %.2f us/sample, load %.1f%%",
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
        MdEngine *e = md_create(44100, POOL, 12345u);
        Sched sc = { 0, 0 };
        md_set_settings(e, &st);
        band_us = time_render(e, g_loop_len * 2, &band_worst, &sc);
        md_stats(e, &ms);
        md_destroy(e);
        logf_("timing: the band (4 bars, played twice) at 44100 Hz: %.2f us/sample, load %.1f%%, worst block %.1f%%, peak voices %d",
              band_us, band_us * 4.41, band_worst * 100, ms.voices_peak);
    }
    progress("THE BAND, 32 KHZ", step++, steps);
    {
        MdEngine *e = md_create(32000, POOL, 12345u);
        Sched sc = { 0, 0 };
        md_set_settings(e, &st);
        band32_us = time_render(e, g_loop_len * 2, &band32_worst, &sc);
        md_destroy(e);
        logf_("timing: the band at 32000 Hz: %.2f us/sample, load %.1f%%, worst block %.1f%%",
              band32_us, band32_us * 3.2, band32_worst * 100);
    }
    logf_("summary: effects %.1f%% of the chip; one note %.2f to %.2f us/sample; at 44.1 kHz between %.0f and %.0f notes at once fit in half the chip",
          g_fx_usps * 4.41, lo, hi, (0.5e6 / 44100 - g_fx_usps) / hi, (0.5e6 / 44100 - g_fx_usps) / lo);

    /* ---- 2. listening ---- */
    live_open(44100);
    started = SDL_GetTicks();
    while (running) {
        SDL_Event ev;
        Uint32 now = SDL_GetTicks();
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = 0;
            if (ev.type == SDL_KEYDOWN && !ev.key.repeat) switch (ev.key.keysym.sym) {
                case SDLK_ESCAPE: running = 0; break;
                case SDLK_LCTRL: SDL_LockAudioDevice(g_dev); g_live.sc.next = 0; g_live.sc.base = md_time(g_live.e) + 0.1; SDL_UnlockAudioDevice(g_dev); break;
                case SDLK_RETURN: rate_hi = !rate_hi; live_open(rate_hi ? 44100 : 32000); break;
                case SDLK_PAGEDOWN: g_live.load_peak = 0; g_live.gaps = 0; break;
                default: break;
            }
        }
        if (test_secs && now - started > (Uint32)(atoi(test_secs) * 1000)) running = 0;
        if (now - last_log > 10000) {
            logf_("live: %d Hz, load avg %.1f%% peak %.1f%%, gaps %d, voices now %d, CPU %d MHz",
                  g_live.freq, 100 * g_live.load_avg, 100 * g_live.load_peak, g_live.gaps, g_live.voices, read_cpu_mhz());
            last_log = now;
        }
        {
            double ld = g_live.load_avg, pk = g_live.load_peak;
            int barw = (int)(ld * 300), px = (int)(pk * 300), r = 12;
            header("PLAYING THE BAND (4 BARS, ROUND AND ROUND)");
            text(1, 4, DIM, "SOUND"); text(9, 4, FG, "%d HZ, BUFFER %d", g_live.freq, FRAMES);
            text(1, 5, DIM, "LOAD"); text(9, 5, FG, "NOW %3.0f%%  PEAK %3.0f%%  GAPS %d", 100 * ld, 100 * pk, g_live.gaps);
            fill(10, 50, 300, 8, 0xFF2A333C);
            fill(10, 50, barw > 300 ? 300 : barw, 8, ld < 0.5 ? 0xFF4CC36A : ld < 0.8 ? 0xFFF0B030 : 0xFFE04848);
            fill(160, 48, 1, 12, DIM);
            fill(10 + (px > 299 ? 299 : px), 48, 2, 12, 0xFFFFFFFF);
            text(1, 8, DIM, "VOICES"); text(9, 8, FG, "%d SOUNDING", g_live.voices);
            text(1, 9, DIM, "CARD 2"); text(9, 9, FG, "%s", g_card);
            text(1, 11, HI, "TIMING RESULTS (44.1 KHZ)");
            text(1, r++, FG, "EFFECTS ALONE   %4.1f%% OF THE CHIP", g_fx_usps * 4.41);
            text(1, r++, FG, "THE BAND        %4.1f%% (WORST MOMENT %3.0f%%)", band_us * 4.41, band_worst * 100);
            text(1, r++, FG, "THE BAND 32KHZ  %4.1f%%", band32_us * 3.2);
            text(1, r++, FG, "NOTES AT ONCE IN HALF THE CHIP: %.0f TO %.0f", (0.5e6 / 44100 - g_fx_usps) / hi, (0.5e6 / 44100 - g_fx_usps) / lo);
            text(1, r++, DIM, "(DEPENDS ON THE SOUND; DETAILS IN THE LOG)");
            text(1, 22, DIM, "A  START THE BAND AGAIN   START  44/32 KHZ");
            text(1, 23, DIM, "R2  RESET PEAK            SELECT  QUIT");
            text(1, 26, DIM, "LOG: %s", logpath);
            present();
            if (!(ri.flags & SDL_RENDERER_PRESENTVSYNC)) SDL_Delay(30);
        }
    }
    logf_("quit: %d Hz, load avg %.1f%% peak %.1f%%, gaps %d", g_live.freq, 100 * g_live.load_avg, 100 * g_live.load_peak, g_live.gaps);
    if (g_dev) SDL_CloseAudioDevice(g_dev);
    if (g_live.e) md_destroy(g_live.e);
    SDL_DestroyTexture(g_tex);
    SDL_DestroyRenderer(g_ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    if (g_log) fclose(g_log);
    return 0;
}
