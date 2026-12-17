/* main.c: Music Director Lite for the RG280V, milestone M0 (the skeleton).
 *
 * Opens the sound as the full app does (32 kHz, a 2048-frame buffer, md-core with 64 voices) and plays a soft chord;
 * draws 320 x 240 in software, stretched 1 x 2 to the panel, and only when something changed; the five tabs with
 * L2/R2; Select opens Help, whose Quit ends the app without hanging (the full app's Build 2.1-2.4 lessons: a watcher
 * thread, and on the handheld no SDL_CloseAudioDevice). Everything goes to md-lite.log in the home folder.
 *
 * For checking on a PC (and under qemu-mipsel): MD_PRESS="wait:1,R2,L2,Select,Down,A" presses buttons by itself
 * (wait:s waits); MD_FRAMES=dir saves each new picture shown as frame-NNN.ppm; MD_TEST_SECONDS=n quits after n
 * seconds; MD_FORCE_ABGR=1 draws in the RG280V's colour order. Plain C99 with SDL2 (2.0.16 on the device). */

#define _GNU_SOURCE
#include <SDL.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <dirent.h>
#include <fcntl.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include "lite.h"
#include "md_core.h"

#define APP_RATE 32000    /* the full app's rate: 32 kHz leaves the chip room (BRIEFING.md) */
#define APP_FRAMES 2048   /* and its buffer: 64 ms (M1's timing log decides between 32 and 64 ms) */

/* ------------------------------------------------------------------ the log */

static FILE *g_log;
static double g_t0;
static double now_s(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec / 1e9; }

void lite_log(const char *fmt, ...)
{
    va_list ap;
    if (!g_log) return;
    fprintf(g_log, "%7.2f ", now_s() - g_t0);
    va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}

/* ------------------------------------------------------------------ quitting that can't hang (Build 2.1 to 2.4) */

/* If the app crashes, the log says what it was doing. Only write() here: it's safe in a crash. */
static const char *volatile g_step = "running";
static void wr(int fd, const char *s) { ssize_t r = write(fd, s, strlen(s)); (void)r; }
static void on_crash(int sig)
{
    if (g_log) {
        int fd = fileno(g_log);
        char n[3] = { (char)('0' + sig / 10 % 10), (char)('0' + sig % 10), 0 };
        wr(fd, "crashed (signal "); wr(fd, n); wr(fd, ") while: "); wr(fd, (const char *)g_step); wr(fd, "\n");
        fsync(fd);
    }
    _exit(1);
}

/* The full app froze on quitting (Build 2.2, inside SDL's sound driver), and a timer signal never arrived. So a
   thread watches instead: after 6 s it writes the step and each thread's state, then ends the app. */
static volatile int g_watch_on;
static void proc_line(const char *path, char *out, int n)
{
    int fd = open(path, O_RDONLY), k;
    out[0] = 0;
    if (fd < 0) return;
    k = (int)read(fd, out, (size_t)n - 1);
    close(fd);
    if (k < 0) k = 0;
    out[k] = 0;
    for (k = 0; out[k]; k++) if (out[k] == '\n') { out[k] = 0; break; }
}
static void *watch_quit(void *arg)
{
    int i;
    (void)arg;
    for (i = 0; i < 60; i++) {
        struct timespec ts = { 0, 100000000 };
        nanosleep(&ts, NULL);
        if (!g_watch_on) return NULL;
    }
    if (g_log) {
        int fd = fileno(g_log);
        DIR *d = opendir("/proc/self/task");
        struct dirent *e;
        wr(fd, "stuck for 6 s while: "); wr(fd, (const char *)g_step); wr(fd, " (so the app closed itself)\n");
        while (d && (e = readdir(d)) != NULL) {
            char path[300], st[320], wchan[96], line[800];
            if (e->d_name[0] == '.') continue;
            snprintf(path, sizeof path, "/proc/self/task/%s/stat", e->d_name); proc_line(path, st, sizeof st);
            snprintf(path, sizeof path, "/proc/self/task/%s/wchan", e->d_name); proc_line(path, wchan, sizeof wchan);
            snprintf(line, sizeof line, "  thread %s: %s, waiting in %s\n", e->d_name, st, wchan[0] ? wchan : "-");
            wr(fd, line);
        }
        if (d) closedir(d);
        fsync(fd);
    }
    _exit(0);
    return NULL;
}
static void watch_start(void)
{
    pthread_t th;
    pthread_attr_t at;
    g_watch_on = 1;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &at, watch_quit, NULL) != 0) g_watch_on = 0;
    pthread_attr_destroy(&at);
}
static void quit_step(const char *s) { g_step = s; lite_log("%s", s); }

/* ------------------------------------------------------------------ the sound */

static SDL_AudioDeviceID g_dev;
static MdEngine *g_eng;
static float g_buf[2 * 512];
static char g_prio[96];

static void SDLCALL audio_cb(void *ud, Uint8 *stream, int len)
{
    Sint16 *out = (Sint16 *)stream;
    int frames = len / 4, done = 0;
    static int tried;
    (void)ud;
    if (!tried) {   /* the sound goes first: real-time if the system lets us, else a high ordinary priority */
        struct sched_param sp;
        int r;
        tried = 1;
        memset(&sp, 0, sizeof sp);
        sp.sched_priority = 20;
        if ((r = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp)) == 0) snprintf(g_prio, sizeof g_prio, "real-time");
        else if (setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), -10) == 0) snprintf(g_prio, sizeof g_prio, "niceness -10 (real-time refused)");
        else snprintf(g_prio, sizeof g_prio, "normal (real-time and niceness -10 refused)");
    }
    while (done < frames) {
        int n = frames - done > 512 ? 512 : frames - done;
        md_render(g_eng, g_buf, n);
        md_output(g_eng, g_buf, (int16_t *)out + 2 * done, n);   /* the last stage: soft ceiling, dither */
        done += n;
    }
}

static void sound_open(void)
{
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = APP_RATE; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = APP_FRAMES;
    want.callback = audio_cb;
    g_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE | SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
    if (!g_dev) { lite_log("sound: could not open: %s", SDL_GetError()); return; }
    if (!(g_eng = md_create(have.freq, 64, 12345u))) { lite_log("sound: could not start the engine"); SDL_CloseAudioDevice(g_dev); g_dev = 0; return; }
    md_set_output(g_eng, 1, 0);   /* the handheld's own last stage */
    lite_log("sound: %d Hz, buffer %d frames, 64 voices, SDL sound driver %s", have.freq, have.samples,
             SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "?");
    SDL_PauseAudioDevice(g_dev, 0);
}

/* A soft chord as the app opens: C major on the pad sound, quietly, fading over a few seconds */
static void hello_chord(void)
{
    static const int notes[4] = { 48, 55, 60, 64 };
    double t;
    int i;
    if (!g_dev) return;
    SDL_LockAudioDevice(g_dev);   /* md-core is one-thread: notes go in between renders */
    t = md_time(g_eng) + 0.05;
    for (i = 0; i < 4; i++) md_pad_note(g_eng, t, notes[i], 2.5, 0.45f);
    SDL_UnlockAudioDevice(g_dev);
    lite_log("sound: the opening chord (C major on the pad sound)");
}

/* ------------------------------------------------------------------ the screen */

static SDL_Window *g_win;
static SDL_Renderer *g_ren;
static SDL_Texture *g_tex;
static uint32_t g_fb[W * H], g_last[W * H];
static int g_ow = W, g_oh = H, g_nframes;
static const char *g_frames_dir;

/* The panel is 320 x 480 with tall pixels, so the 320 x 240 picture is stretched to the whole output */
static void fit_output(void)
{
    SDL_GetRendererOutputSize(g_ren, &g_ow, &g_oh);
    SDL_RenderSetScale(g_ren, (float)g_ow / W, (float)g_oh / H);
}

static void save_frame(void)
{
    char path[512];
    FILE *f;
    int k;
    if (g_nframes && !memcmp(g_fb, g_last, sizeof g_fb)) return;   /* only new pictures */
    memcpy(g_last, g_fb, sizeof g_fb);
    snprintf(path, sizeof path, "%s/frame-%03d.ppm", g_frames_dir, g_nframes++);
    if (!(f = fopen(path, "wb"))) return;
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (k = 0; k < W * H; k++) {
        uint32_t p = g_fb[k];
        unsigned char px[3] = { (unsigned char)(p >> 16), (unsigned char)(p >> 8), (unsigned char)p };
        if (ui_bgr) { px[0] = (unsigned char)p; px[2] = (unsigned char)(p >> 16); }
        fwrite(px, 1, 3, f);
    }
    fclose(f);
}

static void draw_frame(void)
{
    UiCanvas c;
    ui_canvas(&c, g_fb, W, H, W);
    lite_draw(&c);
    SDL_UpdateTexture(g_tex, NULL, g_fb, W * 4);
    SDL_RenderClear(g_ren);
    SDL_RenderCopy(g_ren, g_tex, NULL, NULL);
    SDL_RenderPresent(g_ren);
    if (g_frames_dir) save_frame();
    Lite.dirty = 0;
}

/* ------------------------------------------------------------------ buttons */

static int key_button(SDL_Keycode k)   /* the RG280V's buttons arrive as these keys */
{
    switch (k) {
    case SDLK_UP: return B_UP; case SDLK_DOWN: return B_DOWN; case SDLK_LEFT: return B_LEFT; case SDLK_RIGHT: return B_RIGHT;
    case SDLK_LCTRL: return B_A; case SDLK_LALT: return B_B; case SDLK_SPACE: return B_X; case SDLK_LSHIFT: return B_Y;
    case SDLK_TAB: return B_L1; case SDLK_BACKSPACE: return B_R1; case SDLK_PAGEUP: return B_L2; case SDLK_PAGEDOWN: return B_R2;
    case SDLK_RETURN: return B_START; case SDLK_ESCAPE: return B_SELECT;
    default: return -1;
    }
}

/* MD_PRESS: buttons pressed by the app itself, "wait:1,R2,R2,L2,Select,Down,A" */
static const char *g_auto;
static double g_auto_next;
static void auto_press(double t)
{
    static const char *names[B_COUNT] = { "Up", "Down", "Left", "Right", "A", "B", "X", "Y", "L1", "R1", "L2", "R2", "Start", "Select" };
    char tok[32];
    int n = 0, i;
    if (!g_auto || !*g_auto || t < g_auto_next) return;
    while (g_auto[n] && g_auto[n] != ',' && n < 31) { tok[n] = g_auto[n]; n++; }
    tok[n] = 0;
    g_auto += n; if (*g_auto == ',') g_auto++;
    if (!strncmp(tok, "wait:", 5)) { g_auto_next = t + atof(tok + 5); return; }
    for (i = 0; i < B_COUNT; i++) if (!strcmp(tok, names[i])) { lite_log("auto: %s", tok); lite_press(i); return; }
    lite_log("auto: don't know %s", tok);
}

/* ------------------------------------------------------------------ start, run, quit */

int main(int argc, char **argv)
{
    const char *home = getenv("HOME"), *test_secs = getenv("MD_TEST_SECONDS");
    char logpath[1024];
    SDL_RendererInfo ri;
    Uint32 native = SDL_PIXELFORMAT_ARGB8888;
    int i;
    (void)argc; (void)argv;

    g_t0 = now_s();
    snprintf(logpath, sizeof logpath, "%s/md-lite.log", home && *home ? home : ".");
    g_log = fopen(logpath, "w");
    {
        static const int sigs[5] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
        for (i = 0; i < 5; i++) signal(sigs[i], on_crash);
    }
    lite_log("Music Director Lite, build %s", LITE_BUILD);
    memset(&Lite, 0, sizeof Lite);
    Lite.tab = T_BAND;
    Lite.dirty = 1;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) { lite_log("SDL_Init failed: %s", SDL_GetError()); return 1; }
#ifdef MD_HANDHELD
    g_win = SDL_CreateWindow("Music Director Lite", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H, SDL_WINDOW_FULLSCREEN);
#else
    g_win = SDL_CreateWindow("Music Director Lite (desktop)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W * 2, H * 4, SDL_WINDOW_RESIZABLE);
#endif
    if (!g_win) { lite_log("window failed: %s", SDL_GetError()); return 1; }
    g_ren = SDL_CreateRenderer(g_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!g_ren) g_ren = SDL_CreateRenderer(g_win, -1, 0);
    if (!g_ren) { lite_log("renderer failed: %s", SDL_GetError()); return 1; }
    SDL_GetRendererInfo(g_ren, &ri);
    {   /* the colour order the graphics chip takes, so SDL needn't swap every pixel (the full app's screen test 3) */
        int has_argb = 0, has_abgr = 0;
        for (i = 0; i < (int)ri.num_texture_formats; i++) {
            if (ri.texture_formats[i] == SDL_PIXELFORMAT_ARGB8888) has_argb = 1;
            if (ri.texture_formats[i] == SDL_PIXELFORMAT_ABGR8888) has_abgr = 1;
        }
        native = has_argb || !has_abgr ? SDL_PIXELFORMAT_ARGB8888 : SDL_PIXELFORMAT_ABGR8888;
        if (getenv("MD_FORCE_ABGR")) native = SDL_PIXELFORMAT_ABGR8888;
        ui_bgr = native == SDL_PIXELFORMAT_ABGR8888;
    }
    if (!(g_tex = SDL_CreateTexture(g_ren, native, SDL_TEXTUREACCESS_STREAMING, W, H))) { lite_log("texture failed: %s", SDL_GetError()); return 1; }
    fit_output();
    SDL_SetRenderDrawColor(g_ren, 0, 0, 0, 255);
    SDL_ShowCursor(SDL_DISABLE);
    lite_log("SDL %s video, renderer %s, pictures as %s, output %d x %d", SDL_GetCurrentVideoDriver(), ri.name,
             SDL_GetPixelFormatName(native), g_ow, g_oh);
    sound_open();
    hello_chord();
    g_frames_dir = getenv("MD_FRAMES");
    g_auto = getenv("MD_PRESS");
    if (setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 19) != 0) lite_log("priority: could not lower the drawing thread");

    while (!Lite.quit) {
        SDL_Event ev;
        double t = now_s() - g_t0;
        while (SDL_PollEvent(&ev)) {
            int b;
            if (ev.type == SDL_QUIT) Lite.quit = 1;
            if (ev.type == SDL_WINDOWEVENT && (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || ev.window.event == SDL_WINDOWEVENT_EXPOSED)) { fit_output(); Lite.dirty = 1; }
            if (ev.type != SDL_KEYDOWN) continue;
            if ((b = key_button(ev.key.keysym.sym)) < 0) continue;
            if (ev.key.repeat && b > B_RIGHT) continue;   /* only the D-pad repeats */
            lite_press(b);
        }
        auto_press(t);
        if (test_secs && t > atof(test_secs)) Lite.quit = 1;
        if (Lite.quit) break;
        if (Lite.dirty) draw_frame();
        SDL_Delay(Lite.dirty ? 1 : 10);   /* nothing to draw: the chip is left to the sound */
    }

    if (g_prio[0]) lite_log("sound thread: %s", g_prio);
    watch_start();   /* the rest should take well under a second */
    if (!g_watch_on) lite_log("quit: (couldn't start the watcher)");
    if (g_dev) {
        quit_step("quit: pausing the sound");   /* waits only for the sound to finish the buffer it's making */
        SDL_PauseAudioDevice(g_dev, 1);
    }
#ifdef MD_HANDHELD
    /* The full app's Build 2.3 on the RG280V ended inside SDL_CloseAudioDevice and never came back. So on the
       handheld Lite closes the screen properly (the launcher needs it back) and ends at once; the system closes the
       sound device, as it does for any app that ends. A PC check still goes the long way, under ASan. */
    if (!getenv("MD_FREE_AT_EXIT")) {
        quit_step("quit: closing the screen");
        SDL_DestroyTexture(g_tex);
        SDL_DestroyRenderer(g_ren);
        SDL_DestroyWindow(g_win);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        g_watch_on = 0;
        lite_log("quit: closed (the system closes the sound)");
        if (g_log) { fflush(g_log); fsync(fileno(g_log)); }
        _exit(0);
    }
#endif
    if (g_dev) {
        quit_step("quit: closing the sound");
        SDL_CloseAudioDevice(g_dev);
    }
    quit_step("quit: freeing the engine");
    if (g_eng) md_destroy(g_eng);
    quit_step("quit: closing the screen");
    SDL_DestroyTexture(g_tex);
    SDL_DestroyRenderer(g_ren);
    SDL_DestroyWindow(g_win);
    quit_step("quit: closing SDL");
    SDL_Quit();
    g_watch_on = 0;
    lite_log("quit: closed");
    if (g_log) fclose(g_log);
    g_log = NULL;
    return 0;
}
