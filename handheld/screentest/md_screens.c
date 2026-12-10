/* md_screens.c: Music Director handheld, screen test on the RG280V.
 *
 * The six main screens of the Phase 2 mock-up at their real size, so text sizes and slides between screens can be
 * judged in the hand, while your song plays (a backup .json in the home folder, as for the engine test).
 *
 *  1. Speed test, about a minute, by itself: the screens slide past every 1.25 s, drawn three ways in turn, each for
 *     20 s with the song started again at its busiest part (1:20 in):
 *       software, every frame      the chip draws the whole screen 60 times a second
 *       software, on change        the chip draws the whole screen only when something on it changes, and for slides
 *       graphics chip              the chip draws each screen only when it changes; the graphics chip slides
 *                                  and stacks them (and the menu and messages on top)
 *     For each: frames a second, how much of the chip the drawing thread used (drawing, and SDL with the graphics
 *     driver), and the sound's load and gaps. B skips it.
 *  2. Then try it: L1/R1 slide between the screens, the buttons work as in the mock-up, Select opens the menu:
 *     text style and size, slide length, how it's drawn, the speed test again, a tearing test, quit.
 * Everything goes to md-screens.log in the home folder.
 *
 * MD_TEST_SECONDS=n quits after n seconds, MD_SPEED_SECONDS=n makes each speed test part n seconds, and
 * MD_SHOTS=dir writes a picture of every screen at every text size there and quits, and MD_FRAMES=dir saves the first
 * 600 frames shown (both for checking on a PC).
 * Plain C99 with SDL2 (2.0.16 on the device). See README.md in this folder. */

#define _XOPEN_SOURCE 700
#include <SDL.h>
#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "md_core.h"
#include "md_song.h"
#include "screens.h"

#define TEST_VERSION "1"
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

static const char *MODE_NAME[3] = { "software, every frame", "software, on change", "graphics chip" };
static const char *MODE_MENU[3] = { "Software, every frame", "Software, on change", "Graphics chip" };
static const int SLIDE_MS[6] = { 0, 100, 150, 200, 300, 500 };
static const char *SIZE_NAME[3] = { "small", "medium", "large" };
static const char *BTN_NAME[B_COUNT] = { "Up", "Down", "Left", "Right", "A (Left Ctrl)", "B (Left Alt)", "X (Space)", "Y (Left Shift)",
                                         "L1 (Tab)", "R1 (Backspace)", "L2 (Page Up)", "R2 (Page Down)", "Start (Enter)", "Select (Escape)" };

static struct {
    int mode, slide_i, style, size;
    int cur, from, dir;            /* the screen, and the slide to it: from which, which way (1: from the right) */
    double slide_t0;               /* -1: not sliding */
    int menu, menu_sel, last_btn, tear;
    double tear_t0; int tear_frames;
    int load_shown; double load_t;
    int quit;
    /* the speed test: phase 0-2 (each drawing mode), -1 off */
    int st_phase; double st_t0, st_next; double st_len;
    int st_done; double st_res[3][6];   /* fps, chip %, drawing %, SDL %, sound load %, gaps */
    char result[200];
} A;

/* ------------------------------------------------------------------ SDL and the layers */

static SDL_Window *g_win;
static SDL_Renderer *g_ren;
static SDL_Texture *g_tex;                    /* the whole screen, for software drawing */
static SDL_Texture *g_ltop, *g_lscr[S_COUNT], *g_lpop;   /* the graphics chip's layers */
static uint32_t g_fb[W * H], g_btop[W * H], g_bscr[S_COUNT][W * H], g_bpop[W * H];
static long g_ktop = -1, g_kscr[S_COUNT], g_kpop = -1;
static int g_pop_empty = 1;

/* the measures since the last log line */
static struct { double t0, c0, draw, sdl; int frames; double busy, audio, peak; int gaps0; } M;

static void measure_start(void)
{
    M.t0 = now_s(); M.c0 = cpu_s(); M.draw = M.sdl = 0; M.frames = 0;
    if (g_dev) { SDL_LockAudioDevice(g_dev); g_live.win_busy = g_live.win_audio = g_live.win_peak = 0; SDL_UnlockAudioDevice(g_dev); }
    M.gaps0 = g_live.gaps;
}

/* returns: fps, chip %, drawing %, SDL %, sound %, sound worst %, gaps */
static void measure_get(double r[7])
{
    double wall = now_s() - M.t0, busy = 0, aud = 0, pk = 0;
    if (g_dev) { SDL_LockAudioDevice(g_dev); busy = g_live.win_busy; aud = g_live.win_audio; pk = g_live.win_peak; SDL_UnlockAudioDevice(g_dev); }
    if (wall <= 0) wall = 1e-6;
    r[0] = M.frames / wall;
    r[1] = 100 * (cpu_s() - M.c0) / wall;
    r[2] = 100 * M.draw / wall;
    r[3] = 100 * M.sdl / wall;
    r[4] = aud > 0 ? 100 * busy / aud : 0;
    r[5] = 100 * pk;
    r[6] = g_live.gaps - M.gaps0;
}

static void keys_reset(void)
{
    int i;
    g_ktop = g_kpop = -2;
    for (i = 0; i < S_COUNT; i++) g_kscr[i] = -2;
}

static double app_t(void);

/* ---- what's on top: a screen's pop-up, the toast, the menu, the speed test's banner and result ---- */

static int menu_rows(Row *r, char v[][48])
{
    int n = 0;
    if (A.cur == S_COMPOSE) { snprintf(v[n], 48, "%s " UI_LEFT UI_RIGHT, scr_part_name(scr_comp_part())); r[n].l = "Part"; r[n].v = v[n]; n++; }
    snprintf(v[n], 48, "%s, %s " UI_LEFT UI_RIGHT, A.style ? "Smooth" : "Pixel", SIZE_NAME[A.size]); r[n].l = "Text"; r[n].v = v[n]; n++;
    if (SLIDE_MS[A.slide_i]) snprintf(v[n], 48, "%.2g s " UI_LEFT UI_RIGHT, SLIDE_MS[A.slide_i] / 1000.0);
    else snprintf(v[n], 48, "Off " UI_LEFT UI_RIGHT);
    r[n].l = "Slides"; r[n].v = v[n]; n++;
    snprintf(v[n], 48, "%s " UI_LEFT UI_RIGHT, MODE_MENU[A.mode]); r[n].l = "Drawing"; r[n].v = v[n]; n++;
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

static void draw_banner(UiCanvas *c, double t)
{
    char s[120];
    int h = ui_lh(th.body) + ui_lh(th.hint) + 8, y = H - scr_hint_h() - h - 4 - (ui_lh(th.body) + 9);
    snprintf(s, sizeof s, "Speed test %d of 3: %s", A.st_phase + 1, MODE_NAME[A.st_phase]);
    ui_round(c, 6, y, W - 12, h, 3, C_BOXLN);
    ui_round(c, 7, y + 1, W - 14, h - 2, 2, 0xFF2B1F45u);
    ui_text_fit(c, 12, y + 3, W - 24, th.body, C_INK, s);
    snprintf(s, sizeof s, "%d s left in this part " UI_MID " " UI_EM "B" UI_EN " skips the test", (int)(A.st_t0 + A.st_len - t + 0.99));
    ui_text_em(c, 12, y + 4 + ui_lh(th.body), th.hint, C_DIM, C_YEL, s);
}

static void draw_result(UiCanvas *c)
{
    int w = 300, h = scr_box_title_h() + 4 * ui_lh(th.hint) + ui_lh(th.hint) + 14, x = (W - w) / 2, y = (H - h) / 2, i;
    char s[120];
    scr_box(c, x, y, w, h, "Speed test done");
    for (i = 0; i < 3; i++) {
        snprintf(s, sizeof s, "%s: %.0f%% of the chip, %.0f fps", MODE_MENU[i], A.st_res[i][1], A.st_res[i][0]);
        ui_text_fit(c, x + 6, y + scr_box_title_h() + i * ui_lh(th.hint), w - 12, th.hint, C_INK, s);
    }
    ui_text_fit(c, x + 6, y + scr_box_title_h() + 3 * ui_lh(th.hint) + 2, w - 12, th.hint, C_DIM, "Details are in md-screens.log.");
    ui_text_em(c, x + 6, y + h - ui_lh(th.hint) - 5, th.hint, C_DIM, C_YEL, "Any button: carry on");
}

static void draw_top_layer(UiCanvas *c, double t)   /* everything over the screens, on screen coordinates */
{
    int oy = c->oy;
    c->oy = oy + scr_top_h();
    scr_draw_popups(c, A.cur, t);
    c->oy = oy;
    if (A.st_phase >= 0) draw_banner(c, t);
    if (A.menu) draw_menu(c);
    if (A.st_done == 1) draw_result(c);
}

static long top_layer_key(double t)
{
    long k = scr_ver * 31L + (scr_toast_on(t) ? 7 : 0) + A.menu * 3 + A.menu_sel * 1009L + A.st_done * 13 + (A.last_btn + 1) * 101L;
    if (A.st_phase >= 0) k += (long)(A.st_t0 + A.st_len - t + 0.99) * 7919L + A.st_phase * 104729L;
    return k;
}

static int top_layer_used(double t) { return scr_popup_open() || scr_toast_on(t) || A.menu || A.st_phase >= 0 || A.st_done == 1; }

/* ---- the slide ---- */

static int slide_x(double t, int *xa)   /* the screen's x (and the old one's in *xa); returns 1 while sliding */
{
    double p, e;
    if (A.slide_t0 < 0) { *xa = 0; return 0; }
    p = (t - A.slide_t0) * 1000.0 / SLIDE_MS[A.slide_i];
    if (p >= 1 || SLIDE_MS[A.slide_i] == 0) { A.slide_t0 = -1; *xa = 0; return 0; }
    e = 1 - (1 - p) * (1 - p) * (1 - p);
    *xa = -A.dir * (int)(e * W + 0.5);
    return 1;
}

static void go(int to, int dir, double t)
{
    A.from = A.cur; A.cur = to; A.dir = dir;
    A.slide_t0 = SLIDE_MS[A.slide_i] ? t : -1;
    scr_close_popup();
}

/* ---- drawing it all in software ---- */

static void draw_soft(uint32_t *fb, double t, int load)
{
    UiCanvas c;
    int xa, sliding = slide_x(t, &xa);
    ui_canvas(&c, fb, W, H, W);
    scr_draw_top(&c, A.cur, load);
    c.oy = scr_top_h();
    c.cy0 = scr_top_h();
    if (sliding) {
        c.ox = xa; scr_draw(&c, A.from, t);
        c.ox = xa + A.dir * W; scr_draw(&c, A.cur, t);
        c.ox = 0;
    } else scr_draw(&c, A.cur, t);
    ui_noclip(&c);
    c.oy = 0;
    draw_top_layer(&c, t);
}

static void tear_draw(uint32_t *fb, double t)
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
    (void)t;
}

/* MD_FRAMES=dir: save the first 600 frames shown, as the renderer has them (for checking on a PC) */
static const char *g_frames_dir;
static int g_frames_n;
static void save_frame(void)
{
    char path[512];
    FILE *f;
    int k, ow = 0, oh = 0;
    uint32_t *px;
    SDL_Rect vp;
    if (!g_frames_dir || g_frames_n >= 600) return;
    SDL_GetRendererOutputSize(g_ren, &ow, &oh);   /* with a logical size, the pixels read are the window's */
    SDL_RenderSetLogicalSize(g_ren, 0, 0);
    SDL_RenderGetViewport(g_ren, &vp);
    px = (uint32_t *)malloc((size_t)ow * (size_t)oh * 4);
    if (px && SDL_RenderReadPixels(g_ren, NULL, SDL_PIXELFORMAT_ARGB8888, px, ow * 4) == 0) {
        snprintf(path, sizeof path, "%s/frame-%03d-mode%d.ppm", g_frames_dir, g_frames_n++, A.mode);
        if ((f = fopen(path, "wb")) != NULL) {
            fprintf(f, "P6 %d %d 255\n", ow, oh);
            for (k = 0; k < ow * oh; k++) { unsigned char c[3] = { (unsigned char)(px[k] >> 16), (unsigned char)(px[k] >> 8), (unsigned char)px[k] }; fwrite(c, 1, 3, f); }
            fclose(f);
        }
    }
    free(px);
    SDL_RenderSetLogicalSize(g_ren, W, H);
    (void)vp;
}

static void upload_present_soft(void)
{
    SDL_UpdateTexture(g_tex, NULL, g_fb, W * 4);
    SDL_RenderClear(g_ren);
    SDL_RenderCopy(g_ren, g_tex, NULL, NULL);
    save_frame();
    SDL_RenderPresent(g_ren);
}

/* ---- one frame; returns 1 if it presented one ---- */

static long g_soft_key = -3;
static int frame(double t)
{
    int load = A.load_shown, xa, sliding = slide_x(t, &xa), changed = 0, i;
    double c0, c1, c2;
    if (A.tear) {
        c0 = cpu_s(); tear_draw(g_fb, t); c1 = cpu_s();
        upload_present_soft(); c2 = cpu_s();
        M.draw += c1 - c0; M.sdl += c2 - c1; M.frames++; A.tear_frames++;
        return 1;
    }
    if (A.mode == 0 || A.mode == 1) {
        if (A.mode == 1) {   /* only when something changed */
            long k = scr_ver * 1000003L + scr_anim(A.cur, t) * 31L + load * 7L + top_layer_key(t) * 13L + A.cur;
            if (!sliding && k == g_soft_key) return 0;
            g_soft_key = sliding ? -3 : k;
        }
        c0 = cpu_s(); draw_soft(g_fb, t, load); c1 = cpu_s();
        upload_present_soft(); c2 = cpu_s();
        M.draw += c1 - c0; M.sdl += c2 - c1; M.frames++;
        return 1;
    }
    /* the graphics chip: redraw only the layers that changed, then let it stack and slide them */
    c0 = cpu_s();
    {
        long k = load * 7L + A.cur * 1009L;
        UiCanvas c;
        if (k != g_ktop) {
            ui_canvas(&c, g_btop, W, H, W);
            scr_draw_top(&c, A.cur, load);
            g_ktop = k; changed |= 1;
            c1 = cpu_s(); M.draw += c1 - c0; c0 = c1;
            { SDL_Rect r = { 0, 0, W, scr_top_h() }; SDL_UpdateTexture(g_ltop, &r, g_btop, W * 4); }
            c1 = cpu_s(); M.sdl += c1 - c0; c0 = c1;
        }
        for (i = 0; i < S_COUNT; i++) {
            if (i != A.cur && !(sliding && i == A.from)) continue;
            k = scr_ver * 1000003L + scr_anim(i, t) * 31L;
            if (k == g_kscr[i]) continue;
            ui_canvas(&c, g_bscr[i], W, H, W);
            scr_draw(&c, i, t);
            g_kscr[i] = k; changed |= 2;
            c1 = cpu_s(); M.draw += c1 - c0; c0 = c1;
            { SDL_Rect r = { 0, 0, W, H - scr_top_h() }; SDL_UpdateTexture(g_lscr[i], &r, g_bscr[i], W * 4); }
            c1 = cpu_s(); M.sdl += c1 - c0; c0 = c1;
        }
        k = top_layer_used(t) ? top_layer_key(t) : -1;
        if (k != g_kpop) {
            g_pop_empty = k == -1;
            if (!g_pop_empty) {
                memset(g_bpop, 0, sizeof g_bpop);
                ui_canvas(&c, g_bpop, W, H, W);
                draw_top_layer(&c, t);
                c1 = cpu_s(); M.draw += c1 - c0; c0 = c1;
                SDL_UpdateTexture(g_lpop, NULL, g_bpop, W * 4);
                c1 = cpu_s(); M.sdl += c1 - c0; c0 = c1;
            }
            g_kpop = k; changed |= 4;
        }
    }
    if (!changed && !sliding) return 0;
    {
        int th_ = scr_top_h();
        SDL_Rect st = { 0, 0, W, th_ }, ss = { 0, 0, W, H - th_ }, d;
        SDL_RenderClear(g_ren);
        SDL_RenderCopy(g_ren, g_ltop, &st, &st);
        d.y = th_; d.w = W; d.h = H - th_;
        if (sliding) {
            d.x = xa; SDL_RenderCopy(g_ren, g_lscr[A.from], &ss, &d);
            d.x = xa + A.dir * W; SDL_RenderCopy(g_ren, g_lscr[A.cur], &ss, &d);
        } else { d.x = 0; SDL_RenderCopy(g_ren, g_lscr[A.cur], &ss, &d); }
        if (!g_pop_empty) SDL_RenderCopy(g_ren, g_lpop, NULL, NULL);
        save_frame();
        SDL_RenderPresent(g_ren);
    }
    c1 = cpu_s(); M.sdl += c1 - c0;
    M.frames++;
    return 1;
}

/* ------------------------------------------------------------------ the speed test */

static void speed_start(double t, int phase)
{
    A.st_phase = phase;
    A.st_t0 = t; A.st_next = t + 1.25;
    A.mode = phase;
    A.menu = 0;
    keys_reset();
    song_from(g_busy_bars);
    measure_start();
}

static void speed_end_phase(double t)
{
    double r[7];
    int p = A.st_phase;
    measure_get(r);
    A.st_res[p][0] = r[0]; A.st_res[p][1] = r[1]; A.st_res[p][2] = r[2]; A.st_res[p][3] = r[3]; A.st_res[p][4] = r[4]; A.st_res[p][5] = r[6];
    logf_("speed test %d, %s, %.0f s with slides every 1.25 s (%s): %.1f frames a second; the drawing thread used %.1f%% of the chip "
          "(drawing %.1f%%, SDL and the graphics driver %.1f%%); the sound %.1f%% (worst buffer %.0f%%), gaps %.0f",
          p + 1, MODE_NAME[p], t - A.st_t0, SLIDE_MS[A.slide_i] ? "slides on" : "slides off", r[0], r[1], r[2], r[3], r[4], r[5], r[6]);
    if (p < 2) speed_start(t, p + 1);
    else {
        A.st_phase = -1; A.st_done = 1;
        A.mode = 1;
        logf_("speed test done. Now software, on change; text %s %s", A.style ? "smooth" : "pixel", SIZE_NAME[A.size]);
        keys_reset();
        song_from(0);
        measure_start();
    }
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
        else if (row == 2) { A.mode = (A.mode + d + 3) % 3; keys_reset(); g_soft_key = -3; logf_("drawing: %s", MODE_NAME[A.mode]); measure_start(); }
        return;
    }
    if (b != B_A) return;
    if (row == 3) speed_start(t, 0);
    else if (row == 4) { A.tear = 1; A.menu = 0; A.tear_frames = 0; A.tear_t0 = t; measure_start(); logf_("tearing test: started"); }
    else if (row == 5) A.quit = 1;
}

static void press(int b, double t)
{
    A.last_btn = b;
    if (A.tear) {
        double r[7];
        measure_get(r);
        logf_("tearing test: %.1f frames a second (60 if each frame waits for the screen)", r[0]);
        A.tear = 0; keys_reset(); g_soft_key = -3; measure_start();
        return;
    }
    if (A.st_done == 1) { A.st_done = 2; return; }
    if (A.st_phase >= 0) {
        if (b == B_B) { logf_("speed test skipped"); A.st_phase = -1; A.mode = 1; keys_reset(); measure_start(); }
        return;
    }
    if (A.menu) { menu_press(b, t); return; }
    if (b == B_SELECT) { A.menu = 1; A.menu_sel = 0; return; }
    if (b == B_L1 || b == B_R1) { go(b == B_R1 ? (A.cur + 1) % S_COUNT : (A.cur + S_COUNT - 1) % S_COUNT, b == B_R1 ? 1 : -1, t); return; }
    scr_press(A.cur, b, t);
}

/* ------------------------------------------------------------------ pictures for checking on a PC */

static void shots(const char *dir)
{
    int st, sz, s, k;
    char path[512];
    for (st = 0; st < 2; st++) for (sz = 0; sz < 3; sz++) {
        A.style = st; A.size = sz; scr_theme(st, sz);
        for (s = 0; s <= S_COUNT + 2; s++) {
            FILE *f;
            double t = 7.3;
            A.menu = 0; A.cur = s < S_COUNT ? s : s == S_COUNT ? S_PADS : S_CATCHES;
            if (s == S_COUNT) A.menu = 1;
            if (s == S_COUNT + 1) { scr_press(S_CATCHES, B_A, t); }
            if (s == S_COUNT + 2) { scr_close_popup(); A.cur = S_PADS; scr_press(S_PADS, B_X, t); }
            draw_soft(g_fb, t, 37);
            if (s == S_COUNT + 2) scr_close_popup();
            snprintf(path, sizeof path, "%s/%s-%s-%d.ppm", dir, st ? "smooth" : "pixel", SIZE_NAME[sz], s);
            if (!(f = fopen(path, "wb"))) continue;
            fprintf(f, "P6 %d %d 255\n", W, H);
            for (k = 0; k < W * H; k++) { unsigned char px[3] = { (unsigned char)(g_fb[k] >> 16), (unsigned char)(g_fb[k] >> 8), (unsigned char)g_fb[k] }; fwrite(px, 1, 3, f); }
            fclose(f);
        }
        if (scr_popup_open()) scr_close_popup();
    }
}

/* ------------------------------------------------------------------ main */

static double g_t0;
static double app_t(void) { return now_s() - g_t0; }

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
    A.mode = 0; A.slide_i = 3; A.style = 0; A.size = 1; A.slide_t0 = -1; A.last_btn = -1; A.st_phase = -1;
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
    g_ren = SDL_CreateRenderer(g_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!g_ren) g_ren = SDL_CreateRenderer(g_win, -1, 0);
    if (!g_ren) { logf_("renderer failed: %s", SDL_GetError()); return 1; }
    SDL_GetRendererInfo(g_ren, &ri);
    SDL_RenderSetLogicalSize(g_ren, W, H);
    SDL_SetRenderDrawColor(g_ren, 0, 0, 0, 255);
    g_tex = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, W, H);
    g_ltop = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, W, H);
    g_lpop = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, W, H);
    for (i = 0; i < S_COUNT; i++) g_lscr[i] = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, W, H);
    if (!g_tex || !g_ltop || !g_lpop) { logf_("textures failed: %s", SDL_GetError()); return 1; }
    SDL_SetTextureBlendMode(g_lpop, SDL_BLENDMODE_BLEND);
    SDL_ShowCursor(SDL_DISABLE);
    keys_reset();

    logf_("Music Director screen test %s. Log: %s", TEST_VERSION, logpath);
    logf_("SDL %s video, renderer %s, flags 0x%x (accelerated %s, waits for the screen %s), largest texture %dx%d",
          SDL_GetCurrentVideoDriver(), ri.name, ri.flags, ri.flags & SDL_RENDERER_ACCELERATED ? "yes" : "no",
          ri.flags & SDL_RENDERER_PRESENTVSYNC ? "yes" : "no", ri.max_texture_width, ri.max_texture_height);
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

    g_t0 = now_s();
    speed_start(app_t(), 0);
    last_log = app_t();
    while (!A.quit) {
        SDL_Event ev;
        t = app_t();
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) A.quit = 1;
            if (ev.type == SDL_KEYDOWN) {
                int b = key_button(ev.key.keysym.sym);
                if (b < 0) continue;
                if (ev.key.repeat && b > B_RIGHT) continue;   /* only the D-pad repeats */
                press(b, t);
            }
        }
        if (test_secs && t > atof(test_secs)) A.quit = 1;
        if (t - A.load_t > 0.25) { A.load_shown = (int)(100 * g_live.load_avg + 0.5); A.load_t = t; }
        if (A.st_phase >= 0) {
            if (t >= A.st_next) { go((A.cur + 1) % S_COUNT, 1, t); A.st_next += 1.25; }
            if (t - A.st_t0 >= A.st_len) speed_end_phase(t);
        } else song_keep_going();
        if (A.st_phase < 0 && !A.tear && t - last_log >= 5 && now_s() - M.t0 >= 4.5) {
            double r[7];
            measure_get(r);
            logf_("%s: %.1f frames a second, drawing thread %.1f%% of the chip (drawing %.1f%%, SDL %.1f%%); sound %.1f%% (worst %.0f%%), gaps %.0f; text %s %s, slides %d ms, screen %d",
                  MODE_NAME[A.mode], r[0], r[1], r[2], r[3], r[4], r[5], r[6], A.style ? "smooth" : "pixel", SIZE_NAME[A.size], SLIDE_MS[A.slide_i], A.cur + 1);
            measure_start();
            last_log = t;
        }
        if (!frame(t)) SDL_Delay(4);
        else if (!(ri.flags & SDL_RENDERER_PRESENTVSYNC)) SDL_Delay(12);
    }
    logf_("quit: text %s %s, slides %d ms, drawing %s; sound gaps %d in all", A.style ? "smooth" : "pixel", SIZE_NAME[A.size], SLIDE_MS[A.slide_i], MODE_NAME[A.mode], g_live.gaps);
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
