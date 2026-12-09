/* md_phase0.c: Music Director handheld, Phase 0 test program.
 *
 * Proves the tools and measures the chip: plays a tone you control with the
 * D-pad, adds "test voices" (saw oscillator + filter + envelope, the kind of
 * voice md-core will use), shows the audio load, and runs a benchmark that
 * writes its results to a log file you can copy back to the PC over USB.
 *
 * Builds for the desktop (SDL2) and for the RG280V (OpenDingux, SDL2 2.0.16).
 * See README.md in this folder. Plain C99. */

#include <SDL.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "font5x7.h"

#define SCREEN_W 320
#define SCREEN_H 240
#define MAX_VOICES 96
#define TWO_PI 6.28318530718f

/* ------------------------------------------------------------------ */
/* Log file                                                            */

static FILE *g_log;

static void logf_(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    if (g_log) {
        va_start(ap, fmt);
        vfprintf(g_log, fmt, ap);
        va_end(ap);
        fprintf(g_log, "\n");
        fflush(g_log);
    }
}

/* ------------------------------------------------------------------ */
/* Sound                                                               */

typedef struct {
    float phase, inc;      /* saw oscillator, phase 0..1 */
    float ic1, ic2;        /* state-variable filter state */
    float env;             /* envelope level */
    float env_decay;       /* per-sample multiplier */
    int retrig_left;       /* samples until the next note */
    int retrig_every;
    float base_cut;        /* filter cutoff in Hz */
    float lfo_phase, lfo_inc;
    float g, k;            /* filter coefficients, updated per block */
} TestVoice;

typedef struct {
    /* settings (changed by the main thread with the device locked) */
    int freq;              /* sample rate in use */
    int frames;            /* buffer size in frames */
    int tone_on;
    int tone_note;         /* MIDI note */
    float tone_vol;        /* 0..1 */
    int mute;
    int voices;            /* test voices sounding */

    /* state used only in the callback */
    float tone_phase;
    TestVoice v[MAX_VOICES];

    /* measurements (written by the callback, read by the main thread) */
    volatile double load_now;     /* fraction of the buffer's time used */
    volatile double load_avg;     /* smoothed */
    volatile double load_peak;    /* highest since reset */
    volatile double us_per_sample;/* smoothed time per output frame */
    volatile int gaps;            /* callbacks that came much later than expected */
    volatile int callbacks;
    Uint64 last_start;
} Audio;

static Audio g_au;
static SDL_AudioDeviceID g_dev;
static double g_perf_freq;

static float note_hz(int note) { return 440.0f * powf(2.0f, (note - 69) / 12.0f); }

static void voice_init(TestVoice *tv, int i, int rate)
{
    /* A spread Cmaj9 chord across the voices, so it sounds musical. */
    static const int notes[] = { 36, 48, 52, 55, 59, 62, 64, 67, 71, 74, 76, 79 };
    int note = notes[i % 12] + 12 * ((i / 12) % 2);
    memset(tv, 0, sizeof *tv);
    tv->inc = note_hz(note) / (float)rate;
    tv->phase = (float)(i * 0.137 - (int)(i * 0.137));
    tv->retrig_every = rate / 4 * (1 + i % 3);          /* quarter notes, staggered */
    tv->retrig_left = (i * 997) % tv->retrig_every;
    tv->env_decay = expf(-1.0f / (0.35f * rate));        /* about 0.35 s decay */
    tv->base_cut = 600.0f + 150.0f * (i % 8);
    tv->lfo_inc = (0.1f + 0.03f * (i % 7)) / (float)rate;
    tv->lfo_phase = 0.1f * i;
}

/* PolyBLEP correction for a band-limited saw. */
static inline float poly_blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

static void SDLCALL audio_cb(void *ud, Uint8 *stream, int len)
{
    Audio *a = (Audio *)ud;
    Uint64 t0 = SDL_GetPerformanceCounter();
    Sint16 *out = (Sint16 *)stream;
    int frames = len / 4;  /* stereo, 16-bit */
    float rate = (float)a->freq;
    int nv = a->voices;
    float tone_inc = note_hz(a->tone_note) / rate;
    float tone_amp = (a->tone_on ? a->tone_vol * 0.5f : 0.0f);
    float voice_amp = nv > 0 ? 0.6f / sqrtf((float)nv + 1.0f) : 0.0f;
    int i, n;

    /* Gap check: a callback arriving far later than one buffer's time
     * usually means the sound card ran dry (a crackle). Skip the first
     * second while things settle. */
    if (a->last_start && a->callbacks > (int)(a->freq / (a->frames ? a->frames : 1))) {
        double gap = (double)(t0 - a->last_start) / g_perf_freq;
        double expect = (double)frames / rate;
        if (gap > expect * 1.8) a->gaps++;
    }
    a->last_start = t0;

    /* Per-block filter coefficients (cheap: once per buffer per voice). */
    for (n = 0; n < nv; n++) {
        TestVoice *tv = &a->v[n];
        float lfo = sinf(TWO_PI * tv->lfo_phase);
        float cut = tv->base_cut * (1.0f + 0.6f * lfo);
        tv->lfo_phase += tv->lfo_inc * frames;
        if (tv->lfo_phase > 1.0f) tv->lfo_phase -= 1.0f;
        tv->g = tanf(3.14159265f * cut / rate);
        tv->k = 1.0f / 0.9f;  /* resonance (Q 0.9) */
    }

    for (i = 0; i < frames; i++) {
        float mix = 0.0f;

        if (tone_amp > 0.0f) {
            mix += tone_amp * sinf(TWO_PI * a->tone_phase);
        }
        a->tone_phase += tone_inc;
        if (a->tone_phase >= 1.0f) a->tone_phase -= 1.0f;

        for (n = 0; n < nv; n++) {
            TestVoice *tv = &a->v[n];
            float saw, v1, v2, v3, a1, a2, a3, lp;

            if (--tv->retrig_left <= 0) {
                tv->retrig_left = tv->retrig_every;
                tv->env = 1.0f;
            }
            saw = 2.0f * tv->phase - 1.0f - poly_blep(tv->phase, tv->inc);
            tv->phase += tv->inc;
            if (tv->phase >= 1.0f) tv->phase -= 1.0f;

            /* Trapezoidal state-variable filter, low-pass output. */
            a1 = 1.0f / (1.0f + tv->g * (tv->g + tv->k));
            a2 = tv->g * a1;
            a3 = tv->g * a2;
            v3 = saw - tv->ic2;
            v1 = a1 * tv->ic1 + a2 * v3;
            v2 = tv->ic2 + a2 * tv->ic1 + a3 * v3;
            tv->ic1 = 2.0f * v1 - tv->ic1;
            tv->ic2 = 2.0f * v2 - tv->ic2;
            lp = v2;

            mix += lp * tv->env * voice_amp;
            tv->env *= tv->env_decay;
        }

        if (a->mute) mix = 0.0f;
        /* Gentle limiter so many voices don't clip harshly. */
        mix = mix / (1.0f + fabsf(mix));
        {
            int s = (int)(mix * 32000.0f);
            out[2 * i] = (Sint16)s;
            out[2 * i + 1] = (Sint16)s;
        }
    }

    {
        Uint64 t1 = SDL_GetPerformanceCounter();
        double used = (double)(t1 - t0) / g_perf_freq;
        double avail = (double)frames / rate;
        double load = used / avail;
        double usps = used * 1e6 / frames;
        a->load_now = load;
        a->load_avg = a->load_avg * 0.9 + load * 0.1;
        a->us_per_sample = a->us_per_sample * 0.9 + usps * 0.1;
        if (load > a->load_peak) a->load_peak = load;
        a->callbacks++;
    }
}

static int audio_open(int freq, int frames)
{
    SDL_AudioSpec want, have;
    int n;

    if (g_dev) SDL_CloseAudioDevice(g_dev);
    g_dev = 0;

    SDL_zero(want);
    want.freq = freq;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = (Uint16)frames;
    want.callback = audio_cb;
    want.userdata = &g_au;

    g_au.freq = freq;
    g_au.frames = frames;
    g_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have,
                                SDL_AUDIO_ALLOW_FREQUENCY_CHANGE | SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
    if (!g_dev) {
        logf_("audio: could not open: %s", SDL_GetError());
        return -1;
    }
    g_au.freq = have.freq;
    g_au.frames = have.samples;
    g_au.load_avg = g_au.load_peak = g_au.load_now = 0;
    g_au.us_per_sample = 0;
    g_au.gaps = 0;
    g_au.callbacks = 0;
    g_au.last_start = 0;
    for (n = 0; n < MAX_VOICES; n++) voice_init(&g_au.v[n], n, have.freq);
    logf_("audio: driver %s, asked %d Hz / %d frames, got %d Hz / %d frames (%.1f ms)",
          SDL_GetCurrentAudioDriver(), freq, frames, have.freq, have.samples,
          1000.0 * have.samples / have.freq);
    SDL_PauseAudioDevice(g_dev, 0);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Screen                                                              */

static Uint32 g_fb[SCREEN_W * SCREEN_H];
static Uint8 g_font[128][7];

static void font_init(void)
{
    size_t i;
    int r, c;
    for (i = 0; i < sizeof md_font5x7 / sizeof md_font5x7[0]; i++) {
        unsigned char ch = (unsigned char)md_font5x7[i].ch;
        for (r = 0; r < 7; r++) {
            Uint8 bits = 0;
            for (c = 0; c < 5; c++)
                if (md_font5x7[i].rows[r][c] == '#') bits |= (Uint8)(0x10 >> c);
            g_font[ch][r] = bits;
        }
    }
}

static void fill(int x, int y, int w, int h, Uint32 col)
{
    int i, j;
    for (j = y; j < y + h; j++) {
        if (j < 0 || j >= SCREEN_H) continue;
        for (i = x; i < x + w; i++)
            if (i >= 0 && i < SCREEN_W) g_fb[j * SCREEN_W + i] = col;
    }
}

/* Text on a 6 x 8 grid: 53 columns, 30 rows. */
static void text(int col, int row, Uint32 c, const char *fmt, ...)
{
    char buf[128];
    va_list ap;
    int x = col * 6, y = row * 8, r, b;
    const char *p;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    for (p = buf; *p; p++, x += 6) {
        unsigned char ch = (unsigned char)*p;
        if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch - 32);
        if (ch >= 128) ch = '?';
        for (r = 0; r < 7; r++)
            for (b = 0; b < 5; b++)
                if (g_font[ch][r] & (0x10 >> b)) {
                    int px = x + b, py = y + r;
                    if (px >= 0 && px < SCREEN_W && py >= 0 && py < SCREEN_H)
                        g_fb[py * SCREEN_W + px] = c;
                }
    }
}

/* ------------------------------------------------------------------ */
/* Device facts                                                        */

static int read_cpu_mhz(void)
{
    FILE *f = fopen("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", "r");
    long khz = 0;
    if (!f) return 0;
    if (fscanf(f, "%ld", &khz) != 1) khz = 0;
    fclose(f);
    return (int)(khz / 1000);
}

static char g_card_status[64] = "NOT CHECKED";

static void check_storage_card(void)
{
    const char *dir = "/media/sdcard";
    char path[256];
    FILE *f;
    char line[512];
    int mounted = 0;

    f = fopen("/proc/mounts", "r");
    if (f) {
        while (fgets(line, sizeof line, f)) {
            if (strstr(line, " /media/")) logf_("mount: %s", strtok(line, "\n"));
            if (strstr(line, " /media/sdcard ")) mounted = 1;
        }
        fclose(f);
    }
    if (!mounted) {
        snprintf(g_card_status, sizeof g_card_status, "NOT FOUND");
        logf_("storage card: not mounted at %s", dir);
        return;
    }
    snprintf(path, sizeof path, "%s/md-phase0-test.txt", dir);
    f = fopen(path, "w");
    if (!f) {
        snprintf(g_card_status, sizeof g_card_status, "FOUND, CAN'T WRITE");
        logf_("storage card: mounted but cannot write %s", path);
        return;
    }
    fputs("Music Director phase 0 write test. Safe to delete.\n", f);
    fclose(f);
    f = fopen(path, "r");
    if (f && fgets(line, sizeof line, f) && strncmp(line, "Music Director", 14) == 0) {
        snprintf(g_card_status, sizeof g_card_status, "WRITE AND READ OK");
        logf_("storage card: write and read OK (%s)", path);
    } else {
        snprintf(g_card_status, sizeof g_card_status, "READ BACK FAILED");
        logf_("storage card: read back failed");
    }
    if (f) fclose(f);
    remove(path);
}

/* ------------------------------------------------------------------ */
/* Benchmark: step through voice counts and log the load at each.      */

static const int bench_steps[] = { 0, 4, 8, 16, 24, 32, 48, 64, 80, 96 };
#define BENCH_N ((int)(sizeof bench_steps / sizeof bench_steps[0]))
#define BENCH_STEP_MS 4000
#define BENCH_SETTLE_MS 1000

typedef struct {
    int running, step;
    Uint32 step_start;
    int saved_voices;
    double avg_sum, peak, us_sum;
    int samples;
    double res_avg[BENCH_N], res_peak[BENCH_N], res_us[BENCH_N];
    int res_gaps[BENCH_N];
    int gaps_at_start;
    double cycles_per_voice;  /* result */
    int done;
} Bench;

static Bench g_bench;

static void bench_start(void)
{
    memset(&g_bench, 0, sizeof g_bench);
    g_bench.running = 1;
    g_bench.saved_voices = g_au.voices;
    g_bench.step_start = SDL_GetTicks();
    SDL_LockAudioDevice(g_dev);
    g_au.voices = bench_steps[0];
    SDL_UnlockAudioDevice(g_dev);
    g_bench.gaps_at_start = g_au.gaps;
    logf_("benchmark: start (%d Hz, %d frames, CPU %d MHz)", g_au.freq, g_au.frames, read_cpu_mhz());
}

static void bench_finish(void)
{
    /* Least-squares slope of time-per-sample against voices gives the cost
     * of one voice for one sample. */
    double sx = 0, sy = 0, sxx = 0, sxy = 0, slope;
    int i, n = 0, mhz = read_cpu_mhz();
    for (i = 0; i < BENCH_N; i++) {
        if (g_bench.res_avg[i] <= 0 && i > 0) continue;
        sx += bench_steps[i]; sy += g_bench.res_us[i];
        sxx += (double)bench_steps[i] * bench_steps[i];
        sxy += bench_steps[i] * g_bench.res_us[i];
        n++;
    }
    slope = (n > 1) ? (n * sxy - sx * sy) / (n * sxx - sx * sx) : 0;  /* microseconds */
    g_bench.cycles_per_voice = slope * (mhz > 0 ? mhz : 1000);
    logf_("benchmark: one voice costs %.3f us per sample = about %.0f cycles at %d MHz%s",
          slope, g_bench.cycles_per_voice, mhz ? mhz : 1000, mhz ? "" : " (CPU speed unknown, assumed 1000)");
    if (slope > 0) {
        double avail_us = 1e6 / g_au.freq;  /* time available per sample */
        int fit50 = (int)((0.5 * avail_us - g_bench.res_us[0]) / slope);
        logf_("benchmark: voices that fit in 50%% load at %d Hz: about %d", g_au.freq, fit50);
    }
    SDL_LockAudioDevice(g_dev);
    g_au.voices = g_bench.saved_voices;
    SDL_UnlockAudioDevice(g_dev);
    g_bench.running = 0;
    g_bench.done = 1;
}

static void bench_tick(void)
{
    Uint32 now = SDL_GetTicks();
    Uint32 el = now - g_bench.step_start;
    if (!g_bench.running) return;
    if (el > BENCH_SETTLE_MS) {
        if (g_bench.samples == 0) g_bench.gaps_at_start = g_au.gaps;
        g_bench.avg_sum += g_au.load_now;
        g_bench.us_sum += g_au.us_per_sample;
        if (g_au.load_now > g_bench.peak) g_bench.peak = g_au.load_now;
        g_bench.samples++;
    }
    if (el >= BENCH_STEP_MS) {
        int s = g_bench.step;
        g_bench.res_avg[s] = g_bench.samples ? g_bench.avg_sum / g_bench.samples : 0;
        g_bench.res_us[s] = g_bench.samples ? g_bench.us_sum / g_bench.samples : 0;
        g_bench.res_peak[s] = g_bench.peak;
        g_bench.res_gaps[s] = g_au.gaps - g_bench.gaps_at_start;
        logf_("benchmark: %2d voices: load avg %5.1f%%  peak %5.1f%%  %.2f us/sample  gaps %d",
              bench_steps[s], 100 * g_bench.res_avg[s], 100 * g_bench.res_peak[s],
              g_bench.res_us[s], g_bench.res_gaps[s]);
        g_bench.step++;
        g_bench.avg_sum = g_bench.us_sum = g_bench.peak = 0;
        g_bench.samples = 0;
        g_bench.step_start = now;
        /* Stop early once the chip is clearly overloaded. */
        if (g_bench.step >= BENCH_N || g_bench.res_avg[s] > 0.95) {
            bench_finish();
            return;
        }
        SDL_LockAudioDevice(g_dev);
        g_au.voices = bench_steps[g_bench.step];
        SDL_UnlockAudioDevice(g_dev);
    }
}

/* ------------------------------------------------------------------ */
/* Buttons                                                             */

static const char *button_name(SDL_Keycode k)
{
    switch (k) {
    case SDLK_UP: return "D-PAD UP";
    case SDLK_DOWN: return "D-PAD DOWN";
    case SDLK_LEFT: return "D-PAD LEFT";
    case SDLK_RIGHT: return "D-PAD RIGHT";
    case SDLK_LCTRL: return "A (LEFT CTRL)";
    case SDLK_LALT: return "B (LEFT ALT)";
    case SDLK_SPACE: return "X (SPACE)";
    case SDLK_LSHIFT: return "Y (LEFT SHIFT)";
    case SDLK_TAB: return "L1 (TAB)";
    case SDLK_BACKSPACE: return "R1 (BACKSPACE)";
    case SDLK_PAGEUP: return "L2 (PAGE UP)";
    case SDLK_PAGEDOWN: return "R2 (PAGE DOWN)";
    case SDLK_RETURN: return "START (ENTER)";
    case SDLK_ESCAPE: return "SELECT (ESCAPE)";
    case SDLK_VOLUMEUP: return "VOLUME +";
    case SDLK_VOLUMEDOWN: return "VOLUME -";
    case SDLK_POWER: return "POWER";
    default: return NULL;
    }
}

static const int buffer_sizes[] = { 256, 512, 1024, 2048 };

static void note_name(int note, char *out, size_t n)
{
    static const char *names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    snprintf(out, n, "%s%d", names[note % 12], note / 12 - 1);
}

/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_Texture *tex;
    SDL_DisplayMode dm;
    SDL_RendererInfo ri;
    SDL_version linked;
    char logpath[512], lastbtn[64] = "-", dm_text[64] = "?";
    const char *home = getenv("HOME");
    const char *test_secs = getenv("MD_TEST_SECONDS");
    const char *shot = getenv("MD_SCREENSHOT");
    int running = 1, buf_idx = 1, rate_hi = 1, cpu_mhz;
    Uint32 started, last_log = 0, last_cpu = 0;
    (void)argc; (void)argv;

    snprintf(logpath, sizeof logpath, "%s/md-phase0.log", home ? home : ".");
    g_log = fopen(logpath, "w");

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) {
        logf_("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }
    g_perf_freq = (double)SDL_GetPerformanceFrequency();
    SDL_GetVersion(&linked);
    logf_("Music Director phase 0 test. Log: %s", logpath);
    logf_("SDL %d.%d.%d, video driver %s, %d CPU(s)", linked.major, linked.minor, linked.patch,
          SDL_GetCurrentVideoDriver(), SDL_GetCPUCount());

    if (SDL_GetDesktopDisplayMode(0, &dm) == 0) {
        snprintf(dm_text, sizeof dm_text, "%dX%d @%d", dm.w, dm.h, dm.refresh_rate);
        logf_("screen: desktop mode %d x %d at %d Hz", dm.w, dm.h, dm.refresh_rate);
    }

#ifdef MD_HANDHELD
    win = SDL_CreateWindow("Music Director phase 0", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                           SCREEN_W, SCREEN_H, SDL_WINDOW_FULLSCREEN);
#else
    win = SDL_CreateWindow("Music Director phase 0 (desktop)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           SCREEN_W * 3, SCREEN_H * 3, SDL_WINDOW_RESIZABLE);
#endif
    if (!win) { logf_("window failed: %s", SDL_GetError()); return 1; }
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) { logf_("renderer failed: %s", SDL_GetError()); return 1; }
    SDL_GetRendererInfo(ren, &ri);
    {
        int ww, wh;
        SDL_GetWindowSize(win, &ww, &wh);
        logf_("screen: window %d x %d, renderer %s", ww, wh, ri.name);
    }
    SDL_RenderSetLogicalSize(ren, SCREEN_W, SCREEN_H);
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
    SDL_ShowCursor(SDL_DISABLE);

    font_init();
    check_storage_card();
    cpu_mhz = read_cpu_mhz();
    logf_("CPU: %d MHz (0 = unknown)", cpu_mhz);

    g_au.tone_on = 1;
    g_au.tone_note = 69;
    g_au.tone_vol = 0.5f;
    g_au.voices = 0;
    if (audio_open(44100, buffer_sizes[buf_idx]) != 0) {
        /* Keep going without sound so the screen still shows what failed. */
    }
    if (getenv("MD_BENCH")) bench_start();

    started = SDL_GetTicks();
    while (running) {
        SDL_Event e;
        Uint32 now = SDL_GetTicks();
        char nn[16];

        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = 0;
            if (e.type == SDL_KEYDOWN) {
                SDL_Keycode k = e.key.keysym.sym;
                const char *bn = button_name(k);
                snprintf(lastbtn, sizeof lastbtn, "%s", bn ? bn : SDL_GetKeyName(k));
                if (e.key.repeat && k != SDLK_UP && k != SDLK_DOWN && k != SDLK_LEFT && k != SDLK_RIGHT)
                    continue;
                SDL_LockAudioDevice(g_dev);
                switch (k) {
                case SDLK_UP: if (g_au.tone_note < 108) g_au.tone_note++; break;
                case SDLK_DOWN: if (g_au.tone_note > 24) g_au.tone_note--; break;
                case SDLK_RIGHT: g_au.tone_vol = g_au.tone_vol + 0.1f > 1.0f ? 1.0f : g_au.tone_vol + 0.1f; break;
                case SDLK_LEFT: g_au.tone_vol = g_au.tone_vol - 0.1f < 0.0f ? 0.0f : g_au.tone_vol - 0.1f; break;
                case SDLK_LCTRL: g_au.tone_on = !g_au.tone_on; break;
                case SDLK_LALT: g_au.mute = !g_au.mute; break;
                case SDLK_SPACE: if (!g_bench.running && g_au.voices < MAX_VOICES) g_au.voices += 4; break;
                case SDLK_LSHIFT: if (!g_bench.running && g_au.voices > 0) g_au.voices -= 4; break;
                case SDLK_PAGEDOWN: g_au.load_peak = 0; g_au.gaps = 0; break;
                default: break;
                }
                SDL_UnlockAudioDevice(g_dev);
                switch (k) {
                case SDLK_ESCAPE: running = 0; break;
                case SDLK_TAB: if (buf_idx > 0 && !g_bench.running) audio_open(rate_hi ? 44100 : 32000, buffer_sizes[--buf_idx]); break;
                case SDLK_BACKSPACE: if (buf_idx < 3 && !g_bench.running) audio_open(rate_hi ? 44100 : 32000, buffer_sizes[++buf_idx]); break;
                case SDLK_RETURN:
                    if (!g_bench.running) { rate_hi = !rate_hi; audio_open(rate_hi ? 44100 : 32000, buffer_sizes[buf_idx]); }
                    break;
                case SDLK_PAGEUP: if (!g_bench.running) bench_start(); break;
                default: break;
                }
            }
        }

        bench_tick();
        if (g_bench.done && getenv("MD_BENCH")) running = 0;
        if (test_secs && now - started > (Uint32)(atoi(test_secs) * 1000)) running = 0;
        if (now - last_cpu > 1000) { cpu_mhz = read_cpu_mhz(); last_cpu = now; }
        if (now - last_log > 10000) {
            logf_("status: %d voices, load avg %.1f%% peak %.1f%%, gaps %d, CPU %d MHz",
                  g_au.voices, 100 * g_au.load_avg, 100 * g_au.load_peak, g_au.gaps, cpu_mhz);
            last_log = now;
        }

        /* ---- draw ---- */
        {
            const Uint32 bg = 0xFF101418, fg = 0xFFE8E8E8, dim = 0xFF8A949E, hi = 0xFF7FD4FF;
            double ld = g_au.load_avg, pk = g_au.load_peak;
            Uint32 barcol = ld < 0.5 ? 0xFF4CC36A : (ld < 0.8 ? 0xFFF0B030 : 0xFFE04848);
            int barw = (int)(ld * 300); if (barw > 300) barw = 300;
            fill(0, 0, SCREEN_W, SCREEN_H, bg);
            fill(0, 0, SCREEN_W, 11, 0xFF26303A);
            text(1, 0, hi, "MUSIC DIRECTOR - PHASE 0 TEST");
            text(1, 2, dim, "SOUND"); text(9, 2, fg, "%s %d HZ, BUFFER %d (%.1f MS)",
                 SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "NONE",
                 g_au.freq, g_au.frames, g_au.freq ? 1000.0 * g_au.frames / g_au.freq : 0.0);
            text(1, 3, dim, "SCREEN"); text(9, 3, fg, "%s %s", SDL_GetCurrentVideoDriver(), dm_text);
            text(1, 4, dim, "CPU"); text(9, 4, fg, cpu_mhz ? "%d MHZ" : "SPEED UNKNOWN", cpu_mhz);
            text(1, 5, dim, "CARD 2"); text(9, 5, fg, "%s", g_card_status);

            text(1, 7, dim, "LOAD"); text(9, 7, fg, "NOW %3.0f%%  PEAK %3.0f%%  GAPS %d",
                 100 * ld, 100 * pk, g_au.gaps);
            fill(10, 66, 300, 8, 0xFF2A333C);
            fill(10, 66, barw, 8, barcol);
            fill(10 + 150, 64, 1, 12, dim);   /* the 50% target line */
            {
                int px = (int)(pk * 300); if (px > 299) px = 299;
                fill(10 + px, 64, 2, 12, 0xFFFFFFFF);
            }

            note_name(g_au.tone_note, nn, sizeof nn);
            text(1, 11, dim, "TONE"); text(9, 11, fg, "%s %.0f HZ  VOL %d%%  %s%s", nn, note_hz(g_au.tone_note),
                 (int)(g_au.tone_vol * 100 + 0.5f), g_au.tone_on ? "ON" : "OFF", g_au.mute ? "  (MUTED)" : "");
            text(1, 12, dim, "VOICES"); text(9, 12, fg, "%d TEST VOICES (SAW + FILTER)", g_au.voices);
            if (g_bench.running)
                text(1, 14, hi, "BENCHMARK: STEP %d OF %d, %d VOICES...", g_bench.step + 1, BENCH_N, g_au.voices);
            else if (g_bench.done)
                text(1, 14, hi, "ONE VOICE = ABOUT %.0f CPU CYCLES PER SAMPLE", g_bench.cycles_per_voice);
            text(1, 16, dim, "BUTTON"); text(9, 16, fg, "%s", lastbtn);

            text(1, 20, dim, "UP/DOWN  PITCH       LEFT/RIGHT  VOLUME");
            text(1, 21, dim, "A  TONE ON/OFF       B  MUTE ALL");
            text(1, 22, dim, "X  +4 VOICES         Y  -4 VOICES");
            text(1, 23, dim, "L1/R1  BUFFER SIZE   START  32/44 KHZ");
            text(1, 24, dim, "L2  BENCHMARK        R2  RESET PEAK");
            text(1, 25, dim, "SELECT  QUIT");
            text(1, 28, dim, "LOG: %s", logpath);
        }
        SDL_UpdateTexture(tex, NULL, g_fb, SCREEN_W * 4);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        if (!(ri.flags & SDL_RENDERER_PRESENTVSYNC)) SDL_Delay(30);
    }

    if (shot) {
        SDL_Surface *s = SDL_CreateRGBSurfaceFrom(g_fb, SCREEN_W, SCREEN_H, 32, SCREEN_W * 4,
                                                  0x00FF0000, 0x0000FF00, 0x000000FF, 0);
        if (s) { SDL_SaveBMP(s, shot); SDL_FreeSurface(s); }
    }
    logf_("quit: %d voices, load avg %.1f%% peak %.1f%%, gaps %d",
          g_au.voices, 100 * g_au.load_avg, 100 * g_au.load_peak, g_au.gaps);
    if (g_dev) SDL_CloseAudioDevice(g_dev);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    if (g_log) fclose(g_log);
    return 0;
}
