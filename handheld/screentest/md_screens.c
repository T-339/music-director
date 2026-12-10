/* md_screens.c: Music Director handheld, screen test on the RG280V.
 *
 * The main screens of the Phase 2 mock-up at their real size, so text sizes, moving between screens and slides can
 * be judged in the hand, while your song plays (a backup .json in the home folder, as for the engine test).
 *
 *  1. Speed test, about a minute, by itself: every 1.25 s it opens the screen picker and slides to the next screen,
 *     three ways in turn, each for 20 s with the song started again at its busiest part (1:20 in). All three let
 *     the graphics chip stack and slide the screens (test 2: the cheapest); they differ in how pictures are sent:
 *       as test 2                 whole pictures, 0xAARRGGBB, which SDL swaps to the chip's order pixel by pixel
 *       in the chip's order       whole pictures, already in the order the chip takes (no swapping)
 *       changed rows only         the same, but only the rows that changed since the picture was last sent
 *     For each: frames a second, how much of the chip the drawing thread used (drawing, sending pictures to the
 *     graphics chip, stacking them, presenting), rows sent a frame, and the sound's load and gaps. B skips it.
 *     Afterwards the drawing thread runs at a lower priority than the sound (test 2: it costs nothing).
 *  2. Then try it: hold L1 for the screen picker (Terry's design: hold a direction on the D-pad, let go of L1 to go
 *     there; a quick tap of L1 goes back to the last screen). The buttons work as in the mock-up. Select opens the
 *     menu: text style and size, slide length, how it's drawn, the speed test again, a tearing test, quit.
 * Everything goes to md-screens.log in the home folder.
 *
 * MD_TEST_SECONDS=n quits after n seconds, MD_SPEED_SECONDS=n makes each speed test part n seconds,
 * MD_SHOTS=dir writes a picture of every screen at every text size there and quits, and MD_FRAMES=dir saves the
 * first 600 frames shown (both for checking on a PC). MD_FORCE_ABGR=1 draws
 * in the RG280V's colour order on a PC too (SDL swaps it back), to check the colours.
 * Plain C99 with SDL2 (2.0.16 on the device). See README.md in this folder. */

#define _GNU_SOURCE
#include <SDL.h>
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include "md_core.h"
#include "md_song.h"
#include "screens.h"

#define TEST_VERSION "3"
#define W 320
#define H 240

/* ------------------------------------------------------------------ log and clocks */

static FILE *g_log;
static void logf_(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); printf("\n");
    if (g_log) { va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap); fprintf(g_log, "\n"); fflush(g_log); }
}
static double g_pf;
static double now_s(void) { return (double)SDL_GetPerformanceCounter() / g_pf; }
/* CPU time used by the calling thread only */
static double cpu_s(void) { struct timespec ts; return clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) == 0 ? ts.tv_sec + ts.tv_nsec * 1e-9 : 0; }

/* ------------------------------------------------------------------ the song (as in the engine test) */

static MdSong *g_song;
static char g_song_name[96];
static int g_busy_bars;    /* bars to 1:20 in, where Terry's song is busiest */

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
        g_busy_bars = (int)(80.0 * inf.bpm / 240.0 + 0.5);   /* bars in 1:20 */
        if (g_busy_bars > inf.song_bars - 16) g_busy_bars = inf.song_bars > 16 ? inf.song_bars - 16 : 0;
        logf_("backup: playing the song from %s/%s: %.0f bpm, song %s (%d bars); the speed test plays it from bar %d",
              dir, g_song_name, inf.bpm, inf.order, inf.song_bars, g_busy_bars + 1);
    } else logf_("backup: none in %s, so no sound (copy a Music Director backup .json there, as for the engine test)", dir);
}

/* ------------------------------------------------------------------ live sound */

typedef struct {
    MdEngine *e;
    MdPlayer *p;
    int freq, frames;
    float buf[2 * 512];
    volatile double win_busy, win_audio, win_peak, load_avg;
    volatile int gaps, callbacks;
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
    if (a->last && a->callbacks > a->freq / frames) {
        double gap = (double)(t0 - a->last) / g_pf;
        if (gap > 1.8 * frames / a->freq) a->gaps++;
    }
    a->last = t0;
    while (done < frames) {
        int n = frames - done > 512 ? 512 : frames - done;
        if (a->p) md_player_run(a->p, md_time(a->e) + (double)n / a->freq + 0.25);
        md_render(a->e, a->buf, n);
        for (i = 0; i < 2 * n; i++) {
            float x = a->buf[i] * 32767.0f;
            out[2 * done + i] = (Sint16)(x > 32767.0f ? 32767 : x < -32768.0f ? -32768 : (int)x);
        }
        done += n;
    }
    {
        double busy = (double)(SDL_GetPerformanceCounter() - t0) / g_pf, load = busy * a->freq / frames;
        a->win_busy += busy; a->win_audio += (double)frames / a->freq;
        if (load > a->win_peak) a->win_peak = load;
        a->load_avg = a->load_avg * 0.9 + load * 0.1;
        a->callbacks++;
    }
}

static void live_open(void)
{
    SDL_AudioSpec want, have;
    if (!g_song) return;
    SDL_zero(want);
    want.freq = 32000; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 2048;
    want.callback = audio_cb; want.userdata = &g_live;
    g_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE | SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
    if (!g_dev) { logf_("audio: could not open: %s", SDL_GetError()); return; }
    g_live.freq = have.freq; g_live.frames = have.samples;
    g_live.e = md_create(have.freq, 64, 12345u);
    if (!g_live.e || !(g_live.p = md_player_new(g_live.e, g_song, 1u))) { logf_("audio: could not start the engine"); SDL_CloseAudioDevice(g_dev); g_dev = 0; return; }
    md_player_song(g_live.p, 0);
    logf_("sound: your song at %d Hz, buffer %d frames, 64 voices", have.freq, have.samples);
    SDL_PauseAudioDevice(g_dev, 0);
}

static void song_from(int bars)   /* the song from the top, then on by whole bars */
{
    if (!g_dev) return;
    SDL_LockAudioDevice(g_dev);
    md_player_song(g_live.p, 0);
    md_player_skip(g_live.p, bars);
    SDL_UnlockAudioDevice(g_dev);
}

static void song_keep_going(void)   /* start again from the top when it ends */
{
    MdPlayerState ps;
    if (!g_dev) return;
    SDL_LockAudioDevice(g_dev);
    md_player_state(g_live.p, &ps);
    if (!ps.song_on) md_player_song(g_live.p, 0);
    SDL_UnlockAudioDevice(g_dev);
}

/* ------------------------------------------------------------------ settings and state */

/* How it's drawn: mode 0 software every frame, 1 software on change, 2 the graphics chip stacks the layers;
   fmt 1: pictures in the chip's own colour order; rows 1: send only the rows that changed */
static const struct { int mode, fmt, rows; const char *name, *menu; } DRAWS[5] = {
    { 0, 1, 0, "software, every frame", "Software, every frame" },
    { 1, 1, 0, "software, on change", "Software, on change" },
    { 2, 0, 0, "graphics chip, as test 2", "Chip, as test 2" },
    { 2, 1, 0, "graphics chip, in its colour order", "Chip, its colours" },
    { 2, 1, 1, "graphics chip, changed rows only", "Chip, changed rows" },
};
static const int SLIDE_MS[6] = { 0, 100, 150, 200, 300, 500 };
static const char *SIZE_NAME[3] = { "small", "medium", "large" };
static const char *BTN_NAME[B_COUNT] = { "Up", "Down", "Left", "Right", "A (Left Ctrl)", "B (Left Alt)", "X (Space)", "Y (Left Shift)",
                                         "L1 (Tab)", "R1 (Backspace)", "L2 (Page Up)", "R2 (Page Down)", "Start (Enter)", "Select (Escape)" };
/* the speed test's three parts (DRAWS) */
static const int ST_DRAW[3] = { 2, 3, 4 };
static const char *ST_NAME[3] = { "Chip, as test 2", "Chip, in its colour order", "Chip, changed rows only" };

/* The screen picker (Terry's sketch, 10 December): where each screen sits, as a D-pad direction */
static const int PICK_DX[S_COUNT] = { 0, -1, 0, 1, 1, -1, -1, 1 };   /* pads, band, catches, song, compose, drums, settings, media */
static const int PICK_DY[S_COUNT] = { -1, 0, 1, -1, 0, -1, 1, 1 };
static int pick_at(int dx, int dy) { int i; for (i = 0; i < S_COUNT; i++) if (PICK_DX[i] == dx && PICK_DY[i] == dy) return i; return -1; }

static struct {
    int draw, mode, rows, slide_i, style, size, nice;
    int cur, from, prev, dx, dy;   /* the screen, the slide to it (from which, from which direction), the screen before */
    double slide_t0;               /* -1: not sliding */
    int menu, menu_sel, last_btn, tear;
    double tear_t0; int tear_frames;
    int pick, pick_sel; double pick_t0;   /* the screen picker: open, the screen chosen (-1: none yet) */
    int held[4];                   /* the D-pad's directions held down */
    int load_shown; double load_t;
    int quit;
    /* the speed test: part 0-2, -1 off */
    int st_phase; double st_t0, st_next; double st_len; int st_pick;
    int st_done; double st_res[3][9], st_rows[3];
} A;

/* ------------------------------------------------------------------ SDL and the layers */

static SDL_Window *g_win;
static SDL_Renderer *g_ren;
static SDL_Texture *g_tex;                    /* the whole screen, for software drawing */
static SDL_Texture *g_ltop, *g_lscr[S_COUNT], *g_lpop;   /* the graphics chip's layers */
/* Each layer has two pictures: the one last sent, and the next, drawn whole and then compared row by row */
static uint32_t g_fb[W * H], g_btop[2][W * H], g_bscr[2][S_COUNT][W * H], g_bpop[2][W * H];
static int g_itop, g_iscr[S_COUNT], g_ipop;      /* which of the two was sent last */
static int g_vtop, g_vscr[S_COUNT], g_vpop;      /* 0: the layer's texture is new, send it whole */
static long g_ktop = -1, g_kscr[S_COUNT], g_kpop = -1;
static Uint32 g_native = SDL_PIXELFORMAT_ARGB8888; static int g_fmt = -1;
static long g_soft_key = -3;   /* software on change: what was on the screen last */
static int g_pop_empty = 1;

/* The panel is 320 x 480 with tall pixels, so the 320 x 240 picture is stretched to the whole output:
   1 x 2 on the device (each line twice), 3 x 3 in a 960 x 720 window. Test 1 kept the shape instead (a logical
   size), which on the device used only the middle half of the screen. */
static int g_ow = W, g_oh = H;
static void fit_output(void)
{
    SDL_GetRendererOutputSize(g_ren, &g_ow, &g_oh);
    SDL_RenderSetScale(g_ren, (float)g_ow / W, (float)g_oh / H);
}

/* the measures since the last log line (CPU seconds of the drawing thread) */
static struct { double t0, c0, draw, up, comp, pres; int frames; int gaps0; long rows; } M;

static void measure_start(void)
{
    M.t0 = now_s(); M.c0 = cpu_s(); M.draw = M.up = M.comp = M.pres = 0; M.frames = 0; M.rows = 0;
    if (g_dev) { SDL_LockAudioDevice(g_dev); g_live.win_busy = g_live.win_audio = g_live.win_peak = 0; SDL_UnlockAudioDevice(g_dev); }
    M.gaps0 = g_live.gaps;
}

/* r: fps, chip %, drawing %, uploading %, stacking %, presenting %, sound %, sound worst %, gaps */
static void measure_get(double r[9])
{
    double wall = now_s() - M.t0, busy = 0, aud = 0, pk = 0;
    if (g_dev) { SDL_LockAudioDevice(g_dev); busy = g_live.win_busy; aud = g_live.win_audio; pk = g_live.win_peak; SDL_UnlockAudioDevice(g_dev); }
    if (wall <= 0) wall = 1e-6;
    r[0] = M.frames / wall;
    r[1] = 100 * (cpu_s() - M.c0) / wall;
    r[2] = 100 * M.draw / wall; r[3] = 100 * M.up / wall; r[4] = 100 * M.comp / wall; r[5] = 100 * M.pres / wall;
    r[6] = aud > 0 ? 100 * busy / aud : 0;
    r[7] = 100 * pk;
    r[8] = g_live.gaps - M.gaps0;
}

static void keys_reset(void)
{
    int i;
    g_ktop = g_kpop = -2;
    for (i = 0; i < S_COUNT; i++) g_kscr[i] = -2;
}

/* the drawing thread's priority: a higher niceness lets the sound thread go first when both want the chip.
   An app may raise its niceness but not lower it again, so the speed test does this part last. */
static void set_nice(int n)
{
    long tid = syscall(SYS_gettid);
    errno = 0;
    if (setpriority(PRIO_PROCESS, (id_t)tid, n) != 0) logf_("priority: could not set the drawing thread's niceness to %d (%s)", n, strerror(errno));
    errno = 0;
    A.nice = getpriority(PRIO_PROCESS, (id_t)tid);
    logf_("priority: the drawing thread's niceness is now %d (0 normal, higher is lower priority)", A.nice);
}

/* ---- what's on top: a screen's pop-up, the toast, the picker, the menu, the speed test's banner and result ---- */

static int menu_rows(Row *r, char v[][48])
{
    int n = 0;
    if (A.cur == S_COMPOSE) { snprintf(v[n], 48, "%s " UI_LEFT UI_RIGHT, scr_part_name(scr_comp_part())); r[n].l = "Part"; r[n].v = v[n]; n++; }
    snprintf(v[n], 48, "%s, %s " UI_LEFT UI_RIGHT, A.style ? "Smooth" : "Pixel", SIZE_NAME[A.size]); r[n].l = "Text"; r[n].v = v[n]; n++;
    if (SLIDE_MS[A.slide_i]) snprintf(v[n], 48, "%.2g s " UI_LEFT UI_RIGHT, SLIDE_MS[A.slide_i] / 1000.0);
    else snprintf(v[n], 48, "Off " UI_LEFT UI_RIGHT);
    r[n].l = "Slides"; r[n].v = v[n]; n++;
    snprintf(v[n], 48, "%s " UI_LEFT UI_RIGHT, DRAWS[A.draw].menu); r[n].l = "Drawing"; r[n].v = v[n]; n++;
    r[n].l = "Speed test again"; r[n].v = NULL; n++;
    r[n].l = "Tearing test"; r[n].v = NULL; n++;
    r[n].l = "Quit"; r[n].v = NULL; n++;
    return n;
}

static void draw_menu(UiCanvas *c)
{
    Row r[8];
    char v[8][48], last[64];
    int n, i, w = 250 + 25 * A.size, h, x, y;
    memset(r, 0, sizeof r);
    n = menu_rows(r, v);
    for (i = 0; i < n; i++) r[i].lvl = -1;
    h = scr_box_title_h() + n * scr_row_h() + ui_lh(th.hint) + 10;
    if (h > H - 8) h = H - 8;
    if (w > 312) w = 312;
    x = (W - w) / 2; y = (H - h) / 2;
    scr_box(c, x, y, w, h, "Menu");
    scr_rows(c, r, n, A.menu_sel, x + 5, y + scr_box_title_h(), w - 12, h - scr_box_title_h() - ui_lh(th.hint) - 8);
    snprintf(last, sizeof last, "Last button: %s", A.last_btn >= 0 ? BTN_NAME[A.last_btn] : "none yet");
    ui_text_fit(c, x + 6, y + h - ui_lh(th.hint) - 4, w - 12, th.hint, C_DIM, last);
}

/* The screen picker: the eight screens around the middle, each where its D-pad direction points */
static void draw_picker(UiCanvas *c)
{
    int i, f = th.title, cw = 0, ch, gx = 8, gy, cx = W / 2, cy = H / 2;
    for (i = 0; i < S_COUNT; i++) { int w = ui_text_w(f, scr_title(i)); if (w > cw) cw = w; }
    cw += 16;
    if (3 * cw + 2 * gx > W - 8) { f = th.body; cw = 0; for (i = 0; i < S_COUNT; i++) { int w = ui_text_w(f, scr_title(i)); if (w > cw) cw = w; } cw += 12; }
    if (3 * cw + 2 * gx > W - 8) cw = (W - 8 - 2 * gx) / 3;
    ch = ui_lh(f) + 14;
    gy = (H - 3 * ch - 8) / 2 - ch / 2 > 18 ? 18 : 12;
    ui_fill(c, 0, 0, W, H, 0xC0080A10u);
    for (i = 0; i < S_COUNT; i++) {
        int x = cx - cw / 2 + PICK_DX[i] * (cw + gx), y = cy - ch / 2 + PICK_DY[i] * (ch + gy), sel = i == A.pick_sel;
        ui_round(c, x, y, cw, ch, 4, sel ? C_YEL : C_BOXLN);
        if (!sel) ui_round(c, x + 1, y + 1, cw - 2, ch - 2, 3, C_BOX);
        ui_text_fit(c, x + (cw - (ui_text_w(f, scr_title(i)) < cw - 8 ? ui_text_w(f, scr_title(i)) : cw - 8)) / 2, y + 7, cw - 8, f, sel ? C_BLACK : C_INK, scr_title(i));
        if (i == A.cur && !sel) ui_fill(c, x + cw / 2 - 8, y + ch - 4, 16, 2, C_YEL);   /* where you are */
    }
    {
        const char *l1 = A.pick_sel >= 0 ? "Let go of L1" : "Hold a direction", *l2 = A.pick_sel >= 0 ? "B: stay here" : "then let go of L1";
        ui_text(c, cx - ui_text_w(th.hint, l1) / 2, cy - ui_lh(th.hint), th.hint, C_INK, l1);
        ui_text(c, cx - ui_text_w(th.hint, l2) / 2, cy, th.hint, C_DIM, l2);
    }
}

static void draw_banner(UiCanvas *c, double t)
{
    char s[120];
    int h = ui_lh(th.body) + ui_lh(th.hint) + 8, y = H - scr_hint_h() - h - 4;
    snprintf(s, sizeof s, "Speed test %d of 3: %s", A.st_phase + 1, ST_NAME[A.st_phase]);
    ui_round(c, 6, y, W - 12, h, 3, C_BOXLN);
    ui_round(c, 7, y + 1, W - 14, h - 2, 2, 0xFF2B1F45u);
    ui_text_fit(c, 12, y + 3, W - 24, th.body, C_INK, s);
    snprintf(s, sizeof s, "%d s left in this part " UI_MID " " UI_EM "B" UI_EN " skips the test", (int)(A.st_t0 + A.st_len - t + 0.99));
    ui_text_em(c, 12, y + 4 + ui_lh(th.body), th.hint, C_DIM, C_YEL, s);
}

static void draw_result(UiCanvas *c)
{
    int w = 308, lh = ui_lh(th.hint), h = scr_box_title_h() + 5 * lh + 14, x = (W - w) / 2, y = (H - h) / 2, i;
    char s[120];
    scr_box(c, x, y, w, h, "Speed test done");
    for (i = 0; i < 3; i++) {
        snprintf(s, sizeof s, "%s: %.0f%% of the chip, gaps %.0f", ST_NAME[i], A.st_res[i][1], A.st_res[i][8]);
        ui_text_fit(c, x + 6, y + scr_box_title_h() + i * lh, w - 12, th.hint, C_INK, s);
    }
    ui_text_fit(c, x + 6, y + scr_box_title_h() + 3 * lh + 2, w - 12, th.hint, C_DIM, "Details are in md-screens.log.");
    ui_text_em(c, x + 6, y + h - lh - 5, th.hint, C_DIM, C_YEL, "Any button: carry on");
}

static void draw_top_layer(UiCanvas *c, double t)   /* everything over the screens, on screen coordinates */
{
    int oy = c->oy;
    c->oy = oy + scr_top_h();
    scr_draw_popups(c, A.cur, t);
    c->oy = oy;
    if (A.st_phase >= 0) draw_banner(c, t);
    if (A.pick) draw_picker(c);
    if (A.menu) draw_menu(c);
    if (A.st_done == 1) draw_result(c);
}

static long top_layer_key(double t)
{
    long k = scr_ver * 31L + (scr_toast_on(t) ? 7 : 0) + A.menu * 3 + A.menu_sel * 1009L + A.st_done * 13 + (A.last_btn + 1) * 101L
             + A.pick * 5003L + (A.pick_sel + 2) * 65537L + A.cur * 257L;
    if (A.st_phase >= 0) k += (long)(A.st_t0 + A.st_len - t + 0.99) * 7919L + A.st_phase * 104729L;
    return k;
}

static int top_layer_used(double t) { return scr_popup_open() || scr_toast_on(t) || A.pick || A.menu || A.st_phase >= 0 || A.st_done == 1; }

/* ---- the slide: the new screen comes in from the direction it sits in the picker ---- */

static int slide_off(double t, int *ox, int *oy)   /* the old screen's offset; the new one is a screen further on */
{
    double p, e;
    int sh = H - scr_top_h();
    *ox = *oy = 0;
    if (A.slide_t0 < 0) return 0;
    p = (t - A.slide_t0) * 1000.0 / SLIDE_MS[A.slide_i];
    if (p >= 1 || SLIDE_MS[A.slide_i] == 0) { A.slide_t0 = -1; return 0; }
    e = 1 - (1 - p) * (1 - p) * (1 - p);
    *ox = -A.dx * (int)(e * W + 0.5);
    *oy = -A.dy * (int)(e * sh + 0.5);
    return 1;
}

static void go(int to, double t)
{
    if (to == A.cur) return;
    A.prev = A.cur;
    A.from = A.cur; A.cur = to;
    A.dx = PICK_DX[to]; A.dy = PICK_DY[to];
    A.slide_t0 = SLIDE_MS[A.slide_i] ? t : -1;
    scr_close_popup();
}

/* ---- drawing it all in software ---- */

static void draw_soft(uint32_t *fb, double t, int load)
{
    UiCanvas c;
    int ox, oy, sliding = slide_off(t, &ox, &oy), top = scr_top_h();
    ui_canvas(&c, fb, W, H, W);
    scr_draw_top(&c, A.cur, load);
    c.cy0 = top;
    if (sliding) {
        c.ox = ox; c.oy = top + oy; scr_draw(&c, A.from, t);
        c.ox = ox + A.dx * W; c.oy = top + oy + A.dy * (H - top); scr_draw(&c, A.cur, t);
    } else { c.oy = top; scr_draw(&c, A.cur, t); }
    ui_noclip(&c);
    c.ox = c.oy = 0;
    draw_top_layer(&c, t);
}

static void tear_draw(uint32_t *fb)
{
    UiCanvas c;
    int i, x = (A.tear_frames * 6) % 80;
    ui_canvas(&c, fb, W, H, W);
    ui_fill(&c, 0, 0, W, H, C_BG);
    for (i = -1; i < 5; i++) ui_fill(&c, x + i * 80, 0, 10, H, 0xFFFFFFFFu);
    ui_fill(&c, 0, 80, W, 80, 0xCC11131Au);
    ui_text(&c, 8, 86, th.title, C_INK, "Tearing test");
    ui_wrap(&c, 8, 86 + ui_lh(th.title) + 2, 304, 3, th.body, C_INK,
            "Look at the white bars. If one looks broken or bent part way down, the screen tears.");
    ui_text_em(&c, 8, 160 - ui_lh(th.hint) - 3, th.hint, C_DIM, C_YEL, "Any button: back");
}

/* MD_FRAMES=dir: save the first 600 frames shown, as the renderer has them (for checking on a PC) */
static const char *g_frames_dir;
static int g_frames_n;
static void save_frame(void)
{
    char path[512];
    FILE *f;
    int k;
    uint32_t *px;
    if (!g_frames_dir || g_frames_n >= 600) return;
    px = (uint32_t *)malloc((size_t)g_ow * (size_t)g_oh * 4);
    if (px && SDL_RenderReadPixels(g_ren, NULL, SDL_PIXELFORMAT_ARGB8888, px, g_ow * 4) == 0) {
        snprintf(path, sizeof path, "%s/frame-%03d-mode%d.ppm", g_frames_dir, g_frames_n++, A.mode);
        if ((f = fopen(path, "wb")) != NULL) {
            fprintf(f, "P6 %d %d 255\n", g_ow, g_oh);
            for (k = 0; k < g_ow * g_oh; k++) { unsigned char c[3] = { (unsigned char)(px[k] >> 16), (unsigned char)(px[k] >> 8), (unsigned char)px[k] }; fwrite(c, 1, 3, f); }
            fclose(f);
        }
    }
    free(px);
}

/* Send a layer's new picture nb to its texture; ob is the picture sent last time. With A.rows, only runs of rows
   that changed (runs closer than 8 rows are joined, as each send has a cost of its own). */
static void send_layer(SDL_Texture *tx, const uint32_t *nb, const uint32_t *ob, int h, int *valid)
{
    int y = 0;
    if (!A.rows || !*valid) {
        SDL_Rect r = { 0, 0, W, h };
        SDL_UpdateTexture(tx, &r, nb, W * 4);
        M.rows += h; *valid = 1;
        return;
    }
    while (y < h) {
        int y0, last;
        if (!memcmp(nb + y * W, ob + y * W, W * 4)) { y++; continue; }
        y0 = last = y++;
        while (y < h && y - last <= 8) { if (memcmp(nb + y * W, ob + y * W, W * 4)) last = y; y++; }
        {
            SDL_Rect r = { 0, y0, W, last - y0 + 1 };
            SDL_UpdateTexture(tx, &r, nb + y0 * W, W * 4);
            M.rows += last - y0 + 1;
        }
    }
}

/* (Re)make the textures: fmt 0 sends 0xAARRGGBB as tests 1 and 2 did, fmt 1 the order the graphics chip takes */
static int make_textures(int fmt)
{
    Uint32 pf = fmt ? g_native : SDL_PIXELFORMAT_ARGB8888;
    int i;
    if (fmt == g_fmt) return 0;
    if (g_tex) SDL_DestroyTexture(g_tex);
    if (g_ltop) SDL_DestroyTexture(g_ltop);
    if (g_lpop) SDL_DestroyTexture(g_lpop);
    for (i = 0; i < S_COUNT; i++) if (g_lscr[i]) SDL_DestroyTexture(g_lscr[i]);
    g_tex = SDL_CreateTexture(g_ren, pf, SDL_TEXTUREACCESS_STREAMING, W, H);
    g_ltop = SDL_CreateTexture(g_ren, pf, SDL_TEXTUREACCESS_STREAMING, W, H);
    g_lpop = SDL_CreateTexture(g_ren, pf, SDL_TEXTUREACCESS_STREAMING, W, H);
    for (i = 0; i < S_COUNT; i++) { g_lscr[i] = SDL_CreateTexture(g_ren, pf, SDL_TEXTUREACCESS_STREAMING, W, H); g_vscr[i] = 0; }
    if (!g_tex || !g_ltop || !g_lpop) { logf_("textures failed: %s", SDL_GetError()); return 1; }
    SDL_SetTextureBlendMode(g_lpop, SDL_BLENDMODE_BLEND);
    g_vtop = g_vpop = 0;
    ui_bgr = pf == SDL_PIXELFORMAT_ABGR8888;
    g_fmt = fmt;
    keys_reset();
    g_soft_key = -3;
    return 0;
}

static void set_draw(int d)
{
    A.draw = d; A.mode = DRAWS[d].mode; A.rows = DRAWS[d].rows;
    make_textures(DRAWS[d].fmt);
    keys_reset();
    g_soft_key = -3;
}

static void present(void)
{
    double c0 = cpu_s();
    save_frame();
    SDL_RenderPresent(g_ren);
    M.pres += cpu_s() - c0;
    M.frames++;
}

static void upload_present_soft(void)
{
    double c0 = cpu_s(), c1;
    SDL_Rect d = { 0, 0, W, H };
    SDL_UpdateTexture(g_tex, NULL, g_fb, W * 4);
    c1 = cpu_s(); M.up += c1 - c0; c0 = c1;
    SDL_RenderClear(g_ren);
    SDL_RenderCopy(g_ren, g_tex, NULL, &d);
    M.comp += cpu_s() - c0;
    present();
}

/* ---- one frame; returns 1 if it presented one ---- */

static int frame(double t)
{
    int load = A.load_shown, ox, oy, sliding = slide_off(t, &ox, &oy), changed = 0, i;
    double c0, c1;
    if (A.tear) {
        c0 = cpu_s(); tear_draw(g_fb); M.draw += cpu_s() - c0;
        upload_present_soft();
        A.tear_frames++;
        return 1;
    }
    if (A.mode == 0 || A.mode == 1) {
        if (A.mode == 1) {   /* only when something changed */
            long k = scr_ver * 1000003L + scr_anim(A.cur, t) * 31L + load * 7L + top_layer_key(t) * 13L + A.cur;
            if (!sliding && k == g_soft_key) return 0;
            g_soft_key = sliding ? -3 : k;
        }
        c0 = cpu_s(); draw_soft(g_fb, t, load); M.draw += cpu_s() - c0;
        upload_present_soft();
        return 1;
    }
    /* the graphics chip: redraw only the layers that changed, then let it stack and slide them */
    {
        long k = load * 7L + A.cur * 1009L;
        UiCanvas c;
        if (k != g_ktop) {
            c0 = cpu_s();
            ui_canvas(&c, g_btop[g_itop ^ 1], W, H, W);
            scr_draw_top(&c, A.cur, load);
            c1 = cpu_s(); M.draw += c1 - c0;
            send_layer(g_ltop, g_btop[g_itop ^ 1], g_btop[g_itop], scr_top_h(), &g_vtop);
            g_itop ^= 1;
            M.up += cpu_s() - c1;
            g_ktop = k; changed |= 1;
        }
        for (i = 0; i < S_COUNT; i++) {
            if (i != A.cur && !(sliding && i == A.from)) continue;
            k = scr_ver * 1000003L + scr_anim(i, t) * 31L;
            if (k == g_kscr[i]) continue;
            c0 = cpu_s();
            ui_canvas(&c, g_bscr[g_iscr[i] ^ 1][i], W, H, W);
            scr_draw(&c, i, t);
            c1 = cpu_s(); M.draw += c1 - c0;
            send_layer(g_lscr[i], g_bscr[g_iscr[i] ^ 1][i], g_bscr[g_iscr[i]][i], H - scr_top_h(), &g_vscr[i]);
            g_iscr[i] ^= 1;
            M.up += cpu_s() - c1;
            g_kscr[i] = k; changed |= 2;
        }
        k = top_layer_used(t) ? top_layer_key(t) : -1;
        if (k != g_kpop) {
            g_pop_empty = k == -1;
            if (!g_pop_empty) {
                c0 = cpu_s();
                memset(g_bpop[g_ipop ^ 1], 0, sizeof g_bpop[0]);
                ui_canvas(&c, g_bpop[g_ipop ^ 1], W, H, W);
                draw_top_layer(&c, t);
                c1 = cpu_s(); M.draw += c1 - c0;
                send_layer(g_lpop, g_bpop[g_ipop ^ 1], g_bpop[g_ipop], H, &g_vpop);
                g_ipop ^= 1;
                M.up += cpu_s() - c1;
            }
            g_kpop = k; changed |= 4;
        }
    }
    if (!changed && !sliding) return 0;
    {
        int top = scr_top_h(), sh = H - top;
        SDL_Rect st = { 0, 0, W, top }, ss = { 0, 0, W, sh }, d, full = { 0, 0, W, H };
        c0 = cpu_s();
        SDL_RenderClear(g_ren);
        d.w = W; d.h = sh;
        if (sliding) {
            d.x = ox; d.y = top + oy; SDL_RenderCopy(g_ren, g_lscr[A.from], &ss, &d);
            d.x = ox + A.dx * W; d.y = top + oy + A.dy * sh; SDL_RenderCopy(g_ren, g_lscr[A.cur], &ss, &d);
        } else { d.x = 0; d.y = top; SDL_RenderCopy(g_ren, g_lscr[A.cur], &ss, &d); }
        SDL_RenderCopy(g_ren, g_ltop, &st, &st);   /* the top bar last: screens sliding up pass under it */
        if (!g_pop_empty) SDL_RenderCopy(g_ren, g_lpop, NULL, &full);
        M.comp += cpu_s() - c0;
        present();
    }
    return 1;
}

/* ------------------------------------------------------------------ the speed test */

static void speed_start(double t, int phase)
{
    A.st_phase = phase;
    A.st_t0 = t; A.st_next = t + 1.25;
    set_draw(ST_DRAW[phase]);
    A.menu = 0; A.pick = 0;
    song_from(g_busy_bars);
    measure_start();
}

static void speed_end_phase(double t)
{
    double r[9];
    int p = A.st_phase, i;
    measure_get(r);
    for (i = 0; i < 8; i++) A.st_res[p][i] = r[i];
    A.st_res[p][8] = r[8];
    A.st_rows[p] = M.frames ? (double)M.rows / M.frames : 0;
    logf_("speed test %d, %s (niceness %d), %.0f s, picker and slide every 1.25 s (slides %d ms): %.1f frames a second; the drawing thread used %.1f%% of the chip "
          "(drawing %.1f%%, sending to the graphics chip %.1f%%, stacking %.1f%%, presenting %.1f%%), %.0f rows sent a frame; the sound %.1f%% (worst buffer %.0f%%), gaps %.0f",
          p + 1, DRAWS[ST_DRAW[p]].name, A.nice, t - A.st_t0, SLIDE_MS[A.slide_i], r[0], r[1], r[2], r[3], r[4], r[5], A.st_rows[p], r[6], r[7], r[8]);
    if (p < 2) speed_start(t, p + 1);
    else {
        A.st_phase = -1; A.st_done = 1; A.pick = 0;
        if (A.nice < 10) set_nice(10);
        logf_("speed test done. Now %s, niceness %d; text %s %s", DRAWS[A.draw].name, A.nice, A.style ? "smooth" : "pixel", SIZE_NAME[A.size]);
        keys_reset();
        song_from(0);
        measure_start();
    }
}

static void speed_tick(double t)   /* every 1.25 s: open the picker, pick the next screen, let go */
{
    if (A.st_phase < 0) return;
    if (!A.pick && t >= A.st_next - 0.55) { A.pick = 1; A.pick_sel = -1; A.pick_t0 = t; A.st_pick = (A.cur + 1) % S_COUNT; }
    if (A.pick && A.pick_sel < 0 && t >= A.st_next - 0.3) A.pick_sel = A.st_pick;
    if (t >= A.st_next) { A.pick = 0; go(A.st_pick, t); A.st_next += 1.25; }
    if (t - A.st_t0 >= A.st_len) speed_end_phase(t);
}

/* ------------------------------------------------------------------ buttons */

static int key_button(SDL_Keycode k)
{
    switch (k) {
    case SDLK_UP: return B_UP; case SDLK_DOWN: return B_DOWN; case SDLK_LEFT: return B_LEFT; case SDLK_RIGHT: return B_RIGHT;
    case SDLK_LCTRL: return B_A; case SDLK_LALT: return B_B; case SDLK_SPACE: return B_X; case SDLK_LSHIFT: return B_Y;
    case SDLK_TAB: return B_L1; case SDLK_BACKSPACE: return B_R1; case SDLK_PAGEUP: return B_L2; case SDLK_PAGEDOWN: return B_R2;
    case SDLK_RETURN: return B_START; case SDLK_ESCAPE: return B_SELECT;
    default: return -1;
    }
}

static void set_theme(void)
{
    scr_theme(A.style, A.size);
    keys_reset();
    g_soft_key = -3;
    logf_("text: %s, %s", A.style ? "smooth" : "pixel", SIZE_NAME[A.size]);
}

static void menu_press(int b, double t)
{
    Row r[8];
    char v[8][48];
    int n = menu_rows(r, v), row = A.menu_sel - (A.cur == S_COMPOSE ? 1 : 0), d = b == B_RIGHT ? 1 : -1;
    if (b == B_B || b == B_SELECT) { A.menu = 0; return; }
    if (b == B_UP) { A.menu_sel = (A.menu_sel + n - 1) % n; return; }
    if (b == B_DOWN) { A.menu_sel = (A.menu_sel + 1) % n; return; }
    if (row < 0) { if (b == B_LEFT || b == B_RIGHT) scr_comp_set_part(scr_comp_part() + d); return; }
    if (b == B_LEFT || b == B_RIGHT) {
        if (row == 0) { int k = (A.style * 3 + A.size + d + 6) % 6; A.style = k / 3; A.size = k % 3; set_theme(); }
        else if (row == 1) { A.slide_i = (A.slide_i + d + 6) % 6; logf_("slides: %d ms", SLIDE_MS[A.slide_i]); }
        else if (row == 2) { set_draw((A.draw + d + 5) % 5); logf_("drawing: %s", DRAWS[A.draw].name); measure_start(); }
        return;
    }
    if (b != B_A) return;
    if (row == 3) speed_start(t, 0);
    else if (row == 4) { A.tear = 1; A.menu = 0; A.tear_frames = 0; A.tear_t0 = t; measure_start(); logf_("tearing test: started"); }
    else if (row == 5) A.quit = 1;
}

/* the picker: a direction chosen while L1 is held. Only presses choose (letting go of one half of a diagonal
   a moment before the other doesn't change it). */
static void pick_dir(void)
{
    int dx = A.held[3] - A.held[2], dy = A.held[1] - A.held[0], s;
    if (!dx && !dy) return;
    s = pick_at(dx, dy);
    if (s >= 0) A.pick_sel = s;
}

static void press(int b, double t)
{
    A.last_btn = b;
    if (A.tear) {
        double r[9];
        measure_get(r);
        logf_("tearing test: %.1f frames a second (60 if each frame waits for the screen)", r[0]);
        A.tear = 0; keys_reset(); g_soft_key = -3; measure_start();
        return;
    }
    if (A.st_done == 1) { A.st_done = 2; return; }
    if (A.st_phase >= 0) {
        if (b == B_B) { logf_("speed test skipped"); A.st_phase = -1; A.pick = 0; set_draw(4); if (A.nice < 10) set_nice(10); measure_start(); }
        return;
    }
    if (A.pick) {
        if (b <= B_RIGHT) pick_dir();
        else if (b == B_B) { A.pick = 0; }
        return;
    }
    if (A.menu) { menu_press(b, t); return; }
    if (b == B_SELECT) { A.menu = 1; A.menu_sel = 0; return; }
    if (b == B_L1) { A.pick = 1; A.pick_sel = -1; A.pick_t0 = t; scr_close_popup(); return; }
    if (b == B_R1) return;   /* free for now */
    scr_press(A.cur, b, t);
}

static void release(int b, double t)
{
    if (b != B_L1 || !A.pick || A.st_phase >= 0) return;
    A.pick = 0;
    if (A.pick_sel >= 0) { go(A.pick_sel, t); logf_("picker: %s, held %.2f s", scr_title(A.cur), t - A.pick_t0); }
    else if (t - A.pick_t0 < 0.3) go(A.prev, t);   /* a quick tap: back to the last screen */
}

/* ------------------------------------------------------------------ pictures for checking on a PC */

static void shots(const char *dir)
{
    int st, sz, s, k;
    char path[512];
    for (st = 0; st < 2; st++) for (sz = 0; sz < 3; sz++) {
        A.style = st; A.size = sz; scr_theme(st, sz);
        for (s = 0; s <= S_COUNT + 4; s++) {
            FILE *f;
            double t = 7.3;
            A.menu = 0; A.pick = 0; A.cur = s < S_COUNT ? s : s == S_COUNT ? S_PADS : s == S_COUNT + 1 ? S_CATCHES : S_PADS;
            if (s == S_COUNT) A.menu = 1;
            if (s == S_COUNT + 1) scr_press(S_CATCHES, B_A, t);
            if (s == S_COUNT + 2) { scr_close_popup(); scr_press(S_PADS, B_X, t); }
            if (s == S_COUNT + 3) { scr_close_popup(); A.pick = 1; A.pick_sel = S_COMPOSE; }
            if (s == S_COUNT + 4) {   /* pad 8 picked up and held over pad 1 */
                static const int go[] = { B_RIGHT, B_RIGHT, B_RIGHT, B_DOWN, B_R2, B_UP, B_LEFT, B_LEFT, B_LEFT };
                unsigned j;
                A.pick = 0; A.cur = S_PADS;
                for (j = 0; j < sizeof go / sizeof go[0]; j++) scr_press(S_PADS, go[j], t);
            }
            draw_soft(g_fb, t, 37);
            if (s == S_COUNT + 2) scr_close_popup();
            if (s == S_COUNT + 4) { scr_close_popup(); scr_press(S_PADS, B_UP, t); scr_press(S_PADS, B_LEFT, t); scr_press(S_PADS, B_LEFT, t); scr_press(S_PADS, B_LEFT, t); }
            snprintf(path, sizeof path, "%s/%s-%s-%d.ppm", dir, st ? "smooth" : "pixel", SIZE_NAME[sz], s);
            if (!(f = fopen(path, "wb"))) continue;
            fprintf(f, "P6 %d %d 255\n", W, H);
            for (k = 0; k < W * H; k++) { unsigned char px[3] = { (unsigned char)(g_fb[k] >> 16), (unsigned char)(g_fb[k] >> 8), (unsigned char)g_fb[k] }; fwrite(px, 1, 3, f); }
            fclose(f);
        }
        A.pick = 0;
        if (scr_popup_open()) scr_close_popup();
    }
}

/* ------------------------------------------------------------------ main */

static double g_t0;
static double app_t(void) { return now_s() - g_t0; }

static SDL_Renderer *make_renderer(void)
{
    SDL_Renderer *r;
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");   /* test 1 got OpenGL ES 1 (SDL's choice); try 2, which SDL prefers elsewhere */
    r = SDL_CreateRenderer(g_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (r) return r;
    logf_("renderer: OpenGL ES 2 not available (%s); SDL's own choice instead", SDL_GetError());
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "");
    r = SDL_CreateRenderer(g_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!r) r = SDL_CreateRenderer(g_win, -1, 0);
    return r;
}

int main(int argc, char **argv)
{
    char logpath[512];
    const char *home = getenv("HOME"), *test_secs = getenv("MD_TEST_SECONDS"), *speed_secs = getenv("MD_SPEED_SECONDS"), *shot_dir = getenv("MD_SHOTS");
    SDL_RendererInfo ri;
    double last_log, t;
    int i;
    (void)argc; (void)argv;

    snprintf(logpath, sizeof logpath, "%s/md-screens.log", home ? home : ".");
    if (!shot_dir) g_log = fopen(logpath, "w");
    memset(&A, 0, sizeof A);
    A.draw = 4; A.mode = 2; A.rows = 1; A.slide_i = 3; A.style = 1; A.size = 2;   /* smooth, large: what tests 1 and 2 ended on */
    A.slide_t0 = -1; A.last_btn = -1; A.st_phase = -1; A.prev = S_PADS;
    A.st_len = speed_secs ? atof(speed_secs) : 20;
    if (A.st_len < 2) A.st_len = 2;
    scr_init();
    scr_theme(A.style, A.size);
    if (shot_dir) { shots(shot_dir); return 0; }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) { logf_("SDL_Init failed: %s", SDL_GetError()); return 1; }
    g_pf = (double)SDL_GetPerformanceFrequency();
#ifdef MD_HANDHELD
    g_win = SDL_CreateWindow("MD screen test", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H, SDL_WINDOW_FULLSCREEN);
#else
    g_win = SDL_CreateWindow("MD screen test (desktop)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W * 3, H * 3, SDL_WINDOW_RESIZABLE);
#endif
    if (!g_win) { logf_("window failed: %s", SDL_GetError()); return 1; }
    g_ren = make_renderer();
    if (!g_ren) { logf_("renderer failed: %s", SDL_GetError()); return 1; }
    SDL_GetRendererInfo(g_ren, &ri);
    fit_output();
    SDL_SetRenderDrawColor(g_ren, 0, 0, 0, 255);
    {   /* the colour order the graphics chip takes: SDL converts anything else, pixel by pixel, on every send */
        int has_argb = 0, has_abgr = 0;
        for (i = 0; i < (int)ri.num_texture_formats; i++) {
            if (ri.texture_formats[i] == SDL_PIXELFORMAT_ARGB8888) has_argb = 1;
            if (ri.texture_formats[i] == SDL_PIXELFORMAT_ABGR8888) has_abgr = 1;
        }
        g_native = has_argb || !has_abgr ? SDL_PIXELFORMAT_ARGB8888 : SDL_PIXELFORMAT_ABGR8888;
        if (getenv("MD_FORCE_ABGR")) g_native = SDL_PIXELFORMAT_ABGR8888;   /* to check the swapped colours on a PC */
    }
    if (make_textures(DRAWS[A.draw].fmt)) return 1;
    SDL_ShowCursor(SDL_DISABLE);
    keys_reset();

    logf_("Music Director screen test %s. Log: %s", TEST_VERSION, logpath);
    logf_("SDL %s video, renderer %s, flags 0x%x (accelerated %s, waits for the screen %s), largest texture %dx%d",
          SDL_GetCurrentVideoDriver(), ri.name, ri.flags, ri.flags & SDL_RENDERER_ACCELERATED ? "yes" : "no",
          ri.flags & SDL_RENDERER_PRESENTVSYNC ? "yes" : "no", ri.max_texture_width, ri.max_texture_height);
    logf_("graphics chip: takes pictures as %s (%s)", SDL_GetPixelFormatName(g_native),
          g_native == SDL_PIXELFORMAT_ARGB8888 ? "as we draw them, so the colour order changes nothing" : "the other way round to how we draw them, so tests 1 and 2 had SDL swap every pixel");
    logf_("screen: output %d x %d, so the 320 x 240 picture is drawn %g x %g", g_ow, g_oh, (double)g_ow / W, (double)g_oh / H);
    {   /* does presenting wait for the screen? 30 frames as fast as it goes */
        double t0;
        draw_soft(g_fb, 0, 0);
        upload_present_soft();
        t0 = now_s();
        for (i = 0; i < 30; i++) upload_present_soft();
        t0 = (now_s() - t0) / 30;
        logf_("screen: 30 frames presented as fast as possible took %.1f ms each, so %s", 1000 * t0,
              t0 > 0.013 ? "each frame waits for the screen's refresh (no tearing expected)" : "frames don't wait for the screen (slides may tear)");
    }
    find_song(home ? home : ".");
    live_open();
    g_frames_dir = getenv("MD_FRAMES");
    A.nice = getpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid));

    g_t0 = now_s();
    speed_start(app_t(), 0);
    last_log = app_t();
    while (!A.quit) {
        SDL_Event ev;
        t = app_t();
        while (SDL_PollEvent(&ev)) {
            int b;
            if (ev.type == SDL_QUIT) A.quit = 1;
            if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) { fit_output(); keys_reset(); g_soft_key = -3; }
            if (ev.type != SDL_KEYDOWN && ev.type != SDL_KEYUP) continue;
            if ((b = key_button(ev.key.keysym.sym)) < 0) continue;
            if (b <= B_RIGHT) A.held[b] = ev.type == SDL_KEYDOWN;
            if (ev.type == SDL_KEYUP) { release(b, t); continue; }
            if (ev.key.repeat && (b > B_RIGHT || A.pick)) continue;   /* only the D-pad repeats, and not in the picker */
            press(b, t);
        }
        if (test_secs && t > atof(test_secs)) A.quit = 1;
        if (t - A.load_t > 0.25) { A.load_shown = (int)(100 * g_live.load_avg + 0.5); A.load_t = t; }
        if (A.st_phase >= 0) speed_tick(t);
        else song_keep_going();
        if (A.st_phase < 0 && !A.tear && t - last_log >= 5 && now_s() - M.t0 >= 4.5) {
            double r[9];
            measure_get(r);
            logf_("%s: %.1f frames a second, drawing thread %.1f%% of the chip (drawing %.1f%%, sending %.1f%%, stacking %.1f%%, presenting %.1f%%), %.0f rows sent a frame; sound %.1f%% (worst %.0f%%), gaps %.0f; text %s %s, slides %d ms, screen %s",
                  DRAWS[A.draw].name, r[0], r[1], r[2], r[3], r[4], r[5], M.frames ? (double)M.rows / M.frames : 0, r[6], r[7], r[8], A.style ? "smooth" : "pixel", SIZE_NAME[A.size], SLIDE_MS[A.slide_i], scr_title(A.cur));
            measure_start();
            last_log = t;
        }
        if (!frame(t)) SDL_Delay(4);
        else if (!(ri.flags & SDL_RENDERER_PRESENTVSYNC)) SDL_Delay(12);
    }
    logf_("quit: text %s %s, slides %d ms, drawing %s; sound gaps %d in all", A.style ? "smooth" : "pixel", SIZE_NAME[A.size], SLIDE_MS[A.slide_i], DRAWS[A.draw].name, g_live.gaps);
    if (g_dev) SDL_CloseAudioDevice(g_dev);
    if (g_live.p) md_player_free(g_live.p);
    if (g_live.e) md_destroy(g_live.e);
    if (g_song) md_song_free(g_song);
    SDL_DestroyRenderer(g_ren);
    SDL_DestroyWindow(g_win);
    SDL_Quit();
    if (g_log) fclose(g_log);
    return 0;
}
