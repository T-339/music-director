/* main.c: Music Director Lite for the RG280V, milestones M1 (Band, Chords and the timing log), MS (the sound set) and
 * M2 (catches and Compose: compose.c).
 *
 * Opens the sound as the full app does (32 kHz, a 2048-frame buffer, md-core with 64 voices) with a new empty song and
 * md-core's player, whose band starts playing softly; draws 320 x 240 in software, stretched 1 x 2 to the panel, at
 * most 20 times a second and only the areas that changed; Select opens Help, whose Quit ends the app without hanging
 * (the full app's Build 2.1-2.4 lessons: a watcher thread, and on the handheld no SDL_CloseAudioDevice). Everything goes
 * to md-lite.log in the home folder, and the per-second timing figures to md-lite-timing.txt beside it.
 *
 * For checking on a PC (and under qemu-mipsel): MD_PRESS="wait:1,R2,+Right,Y,-Right" presses buttons by itself (a name
 * presses and lets go 0.6 s later, +name holds, -name lets go, wait:s waits); MD_FRAMES=dir saves each new picture as
 * frame-NNN.ppm once nothing is moving; MD_STILL=1 holds the live readings steady for those pictures; MD_TEST_SECONDS=n
 * quits after n seconds; MD_FORCE_ABGR=1 draws in the RG280V's colour order; MD_SOUND_CHECK=1 gets every sampled
 * sound ready at the start and plays a note of each, logging what it heard and the memory they take; MD_GM=path
 * opens another sound pack (none: no sampled sounds). Plain C99 with SDL2 (2.0.16 on the device). */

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
#include <math.h>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include "lite.h"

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
static MdSong *g_song;
static MdPlayer *g_player;
static char *g_song_text;
static float g_buf[2 * 512];
static int16_t *g_wav;            /* a WAV playing back, and where it is (frames) */
static long g_wav_n, g_wav_pos;
static char g_prio[96];
static int g_rate = APP_RATE, g_frames = APP_FRAMES;

void lite_lock(void) { if (g_dev) SDL_LockAudioDevice(g_dev); }
void lite_unlock(void) { if (g_dev) SDL_UnlockAudioDevice(g_dev); }
MdPlayer *lite_player(void) { return g_player; }
MdSong *lite_song(void) { return g_song; }

/* What the sound callback measures, for the timing log (written by the sound thread, read under the lock) */
typedef struct {
    double busy, worst;   /* seconds spent making sound, and the longest buffer */
    int calls, gaps;      /* buffers made, and those that came more than 1.5 buffers after the one before */
    double last_start;    /* when the last buffer began (now_s) */
    double t_at_start;    /* md_time then */
} CbStats;
static CbStats g_cb;

static void SDLCALL audio_cb(void *ud, Uint8 *stream, int len)
{
    Sint16 *out = (Sint16 *)stream;
    int frames = len / 4, done = 0;
    static int tried;
    double t0 = now_s(), took;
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
    if (g_cb.last_start > 0 && t0 - g_cb.last_start > 1.5 * frames / (double)g_rate) g_cb.gaps++;
    g_cb.last_start = t0;
    g_cb.t_at_start = md_time(g_eng);
    if (g_wav) {   /* a WAV playing back (Song's Y): its frames instead of the engine's */
        long left = g_wav_n - g_wav_pos;
        int m = left < frames ? (int)(left > 0 ? left : 0) : frames;
        memcpy(out, g_wav + 2 * g_wav_pos, (size_t)m * 4);
        if (m < frames) memset(out + 2 * m, 0, (size_t)(frames - m) * 4);
        g_wav_pos += m;
        done = frames;
    }
    while (done < frames) {
        int n = frames - done > 512 ? 512 : frames - done;
        if (g_player) md_player_run(g_player, md_time(g_eng) + (double)n / g_rate + 0.25);
        md_render(g_eng, g_buf, n);
        md_output(g_eng, g_buf, (int16_t *)out + 2 * done, n);   /* the last stage: soft ceiling, dither */
        done += n;
    }
    took = now_s() - t0;
    g_cb.busy += took;
    if (took > g_cb.worst) g_cb.worst = took;
    g_cb.calls++;
}

/* ------------------------------------------------------------------ the song file (M3: saved by itself) */

static char g_home[1024] = ".";
static char g_file[256];          /* the song's file in the home folder: music-director-lite-N.json */
static size_t g_song_len;         /* g_song_text's length: md_song_save starts from the text as loaded or last saved */
static double g_song_t;           /* when it was loaded or saved (now_s) */
static double g_save_due;         /* lite_save_soon: when to save (0: nothing waiting) */
#define LITE_PREFIX "music-director-lite-"
extern const char LITE_BLANK[];

const char *lite_song_file(void) { return g_file; }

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

/* Lite's songs in the home folder: the newest (by when it was last written) into *newest, and the next free number */
static int lite_songs(char *newest, size_t n)
{
    DIR *d = opendir(g_home);
    struct dirent *e;
    time_t best = 0;
    int next = 1;
    if (newest) newest[0] = 0;
    while (d && (e = readdir(d)) != NULL) {
        size_t L = strlen(e->d_name), P = strlen(LITE_PREFIX);
        char path[1400];
        struct stat st;
        int num;
        if (L <= P + 5 || strncmp(e->d_name, LITE_PREFIX, P) || strcmp(e->d_name + L - 5, ".json")) continue;
        num = atoi(e->d_name + P);
        if (num >= next) next = num + 1;
        snprintf(path, sizeof path, "%s/%.255s", g_home, e->d_name);
        if (newest && !stat(path, &st) && st.st_mtime >= best) { best = st.st_mtime; snprintf(newest, n, "%s", e->d_name); }
    }
    if (d) closedir(d);
    return next;
}

/* Written whole to a new file, then put in place, so a flat battery can't leave half a song (the full app's way) */
int lite_save_now(const char *why)
{
    char path[1400], tmp[1500], err[160];
    size_t len = 0;
    char *text;
    FILE *f;
    unsigned ch;
    MdBandSet bs;
    g_save_due = 0;
    if (!g_song || !g_song_text || !g_file[0]) return 1;
    if (g_player) {   /* the band's settings as Band leaves them go into the save (the phone keeps them too) */
        lite_lock(); md_band_get(md_player_band_get(g_player), &bs); lite_unlock();
        md_song_set_band(g_song, &bs);
    }
    if (!(ch = md_song_changes(g_song))) return 0;
    text = md_song_save(g_song, g_song_text, g_song_len, now_s() - g_song_t, &len, err, sizeof err);
    if (!text) { lite_log("save: failed: %s", err); return 1; }
    snprintf(path, sizeof path, "%s/%s", g_home, g_file);
    snprintf(tmp, sizeof tmp, "%s.part", path);
    f = fopen(tmp, "wb");
    if (!f || fwrite(text, 1, len, f) != len || fflush(f) || fsync(fileno(f)) || fclose(f)) {
        if (f) fclose(f);
        remove(tmp);
        free(text);
        lite_log("save: couldn't write %s: %s", tmp, strerror(errno));
        return 1;
    }
    if (rename(tmp, path)) { remove(tmp); free(text); lite_log("save: rename failed: %s", strerror(errno)); return 1; }
    free(g_song_text);
    g_song_text = text; g_song_len = len; g_song_t = now_s();
    md_song_saved(g_song);
    lite_log("save: %u change%s saved to %s (%lu bytes, %s)", ch, ch == 1 ? "" : "s", g_file, (unsigned long)len, why);
    return 0;
}

void lite_save_soon(double t) { if (!g_save_due) g_save_due = t + 1.5; }

const char *lite_song_text(size_t *len) { *len = g_song_len; return g_song_text; }
const char *lite_home(void) { return g_home; }

/* Lite's songs in the home folder, newest first */
int lite_song_list(char names[][64], int max)
{
    DIR *d = opendir(g_home);
    struct dirent *e;
    time_t when[64];
    int n = 0, i, j;
    while (d && (e = readdir(d)) != NULL && n < max && n < 64) {
        size_t L = strlen(e->d_name), P = strlen(LITE_PREFIX);
        char path[1400];
        struct stat st;
        if (L <= P + 5 || L >= 64 || strncmp(e->d_name, LITE_PREFIX, P) || strcmp(e->d_name + L - 5, ".json")) continue;
        snprintf(path, sizeof path, "%s/%s", g_home, e->d_name);
        if (stat(path, &st)) continue;
        for (i = n; i > 0 && when[i - 1] < st.st_mtime; i--) { when[i] = when[i - 1]; memcpy(names[i], names[i - 1], 64); }
        when[i] = st.st_mtime; memcpy(names[i], e->d_name, L + 1);   /* L < 64 checked above */
        n++;
    }
    if (d) closedir(d);
    (void)j;
    return n;
}

/* Help's Open and New song: this song saved, then another (or a new one) in its place, with the player made anew */
int lite_open_song(const char *file)
{
    char err[160], path[1400], name[256];
    size_t len = 0;
    char *text = NULL;
    MdSong *ns = NULL;
    MdPlayer *np = NULL;
    if (!g_eng) return 1;
    lite_save_now("opening another song");
    if (file) {
        snprintf(path, sizeof path, "%s/%s", g_home, file);
        if (!(text = read_file(path, &len))) { lite_log("song: couldn't read %s", file); return 1; }
        snprintf(name, sizeof name, "%s", file);
    } else {
        len = strlen(LITE_BLANK);
        if (!(text = (char *)malloc(len + 1))) return 1;
        memcpy(text, LITE_BLANK, len + 1);
        snprintf(name, sizeof name, "%s%d.json", LITE_PREFIX, lite_songs(NULL, 0));
    }
    if (!(ns = md_song_load(text, len, err, sizeof err))) { lite_log("song: %s didn't open: %s", name, err); free(text); return 1; }
    md_song_set_rec_loops(ns, 0);
    lite_wav_stop();
    lite_lock();
    md_player_stop(g_player);
    np = md_player_new(g_eng, ns, 1u);
    if (np) { md_player_free(g_player); g_player = np; }
    lite_unlock();
    if (!np) { md_song_free(ns); free(text); lite_log("song: no player for %s", name); return 1; }
    md_song_free(g_song);
    free(g_song_text);
    g_song = ns; g_song_text = text; g_song_len = len; g_song_t = now_s();
    snprintf(g_file, sizeof g_file, "%s", name);
    lite_log("song: %s %s", file ? "opened" : "a new song, to be saved as", name);
    lite_song_reset();
    return 0;
}

/* md-lite-settings.txt in the home folder: Motion, and how far the first-run cards got */
static void settings_load(void)
{
    char path[1400], key[32];
    FILE *f;
    int v, step = 0;
    unsigned seen = 0;
    snprintf(path, sizeof path, "%s/md-lite-settings.txt", g_home);
    if ((f = fopen(path, "r")) != NULL) {
        while (fscanf(f, "%31s %d", key, &v) == 2) {
            if (!strcmp(key, "motion")) Lite.motion = v ? MOTION_CALM : MOTION_FULL;
            else if (!strcmp(key, "tips")) step = v;
            else if (!strcmp(key, "seen")) seen = (unsigned)v;
        }
        fclose(f);
    }
    tips_load(step, seen);
}
void lite_settings_save(void)
{
    char path[1400];
    FILE *f;
    snprintf(path, sizeof path, "%s/md-lite-settings.txt", g_home);
    if (!(f = fopen(path, "w"))) return;
    fprintf(f, "motion %d\ntips %d\nseen %u\n", Lite.motion == MOTION_CALM, tips_step(), tips_seen());
    fclose(f);
}

/* Help's Sleep, as the full app's (Build 5.8): saved first, the sound paused, then suspend to memory; the power button
   wakes it where it was. MD_SLEEP_FILE: write somewhere else (to check it on a PC). */
void lite_sleep(void)
{
#ifdef MD_HANDHELD
    const char *path = getenv("MD_SLEEP_FILE") ? getenv("MD_SLEEP_FILE") : "/sys/power/state";
#else
    const char *path = getenv("MD_SLEEP_FILE");   /* a PC isn't put to sleep: only a test's file (MD_SLEEP_FILE) */
#endif
    int fd, ok;
    time_t w0 = time(NULL);
    lite_save_now("sleeping");
    if (g_dev) SDL_PauseAudioDevice(g_dev, 1);
    fd = !path ? -1 : getenv("MD_SLEEP_FILE") ? open(path, O_WRONLY | O_CREAT, 0644) : open(path, O_WRONLY);
    ok = fd >= 0 && write(fd, "mem", 3) == 3;   /* returns once awake again */
    if (fd >= 0) close(fd);
    if (g_dev) SDL_PauseAudioDevice(g_dev, 0);
    SDL_PumpEvents();
    SDL_FlushEvents(SDL_KEYDOWN, SDL_KEYUP);   /* the press that woke it isn't a new press */
    lite_log("sleep: %s (%ld s)", ok ? "back" : "couldn't", (long)(time(NULL) - w0));
    lite_toast(ok ? "Awake" : "Couldn't sleep here", now_s() - g_t0);
    lite_mark_all();
}

/* Song's Y: the WAV just made, played back (64 MB at most: about 8 minutes) */
int lite_wav_play(const char *path)
{
    size_t len = 0;
    char *b;
    unsigned char *h;
    int16_t *pcm;
    long n;
    lite_wav_stop();
    if (!(b = read_file(path, &len)) || len < 44) { free(b); return 0; }
    h = (unsigned char *)b;
    if (memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4) || h[22] != 2 || h[34] != 16 || (h[24] | h[25] << 8 | h[26] << 16) != g_rate) { free(b); return 0; }
    n = (long)((len - 44) / 4);
    if (!(pcm = (int16_t *)malloc((size_t)n * 4 + 4))) { free(b); return 0; }
    memcpy(pcm, b + 44, (size_t)n * 4);
    free(b);
    if (g_player) { lite_lock(); md_player_stop(g_player); lite_unlock(); }
    lite_lock(); g_wav_n = n; g_wav_pos = 0; g_wav = pcm; lite_unlock();
    lite_log("wav: playing %s back (%.1f s)", path, (double)n / g_rate);
    return 1;
}
void lite_wav_stop(void)
{
    int16_t *w;
    if (!g_wav) return;
    lite_lock(); w = g_wav; g_wav = NULL; lite_unlock();
    free(w);
    lite_log("wav: played back to %.1f s", (double)g_wav_pos / g_rate);
}
int lite_wav_playing(void) { if (g_wav && g_wav_pos >= g_wav_n) lite_wav_stop(); return g_wav != NULL; }
double lite_wav_pos(void) { return g_wav && g_wav_n ? (double)g_wav_pos / g_wav_n : 0; }

static void save_tick(double t)
{
    if (g_save_due && t >= g_save_due && !pads_recording()) lite_save_now("by itself");
}

/* A new song (A minor, 100 bpm, the band's usual sounds), as the full app makes when it finds no backup; pads start on
   the bar, no drum arrangement under the song */
const char LITE_BLANK[] =
        "{\"app\":\"music-director\",\"format\":1,\"saved\":\"2026-12-11T00:00:00.000Z\",\"data\":{"
        "\"music-director\":\"{\\\"mode\\\":\\\"reactive\\\",\\\"meter\\\":30,\\\"danger\\\":0.3,\\\"nerf\\\":false,\\\"autoplay\\\":false,"
        "\\\"gameFx\\\":true,\\\"launchQ\\\":\\\"bar\\\",\\\"recLoops\\\":1,\\\"lite\\\":true,\\\"steady\\\":false,\\\"steadyV\\\":2,"
        "\\\"inten\\\":0.5,\\\"evo\\\":16,\\\"acFreq\\\":0.25,\\\"progEvo\\\":0.4,\\\"leads\\\":{\\\"synth\\\":true,\\\"guitar\\\":true,"
        "\\\"square\\\":false,\\\"brass\\\":true,\\\"pluck\\\":false,\\\"bell\\\":false},\\\"rhythmInst\\\":\\\"chug\\\",\\\"bassInst\\\":\\\"pulse\\\","
        "\\\"padInst\\\":\\\"saw\\\",\\\"drumKit\\\":\\\"gated\\\",\\\"arpInst\\\":\\\"square\\\",\\\"acInst\\\":\\\"pluck\\\",\\\"gtrTone\\\":\\\"\\\","
        "\\\"layFx\\\":{},\\\"brain\\\":true,\\\"feel\\\":{\\\"groove\\\":\\\"laid\\\",\\\"swing\\\":0.12,\\\"human\\\":0.6,\\\"fills\\\":0.5},"
        "\\\"key\\\":9,\\\"scale\\\":\\\"aeolian\\\",\\\"bpm\\\":100,\\\"gate\\\":true,\\\"mix\\\":{\\\"drums\\\":0.8,\\\"bass\\\":0.75,"
        "\\\"pad\\\":0.5,\\\"arp\\\":0.35,\\\"guitar\\\":0.55,\\\"lead\\\":0.7,\\\"rise\\\":0.7,\\\"acoustic\\\":0.7},\\\"fx\\\":{\\\"reverb\\\":0.35,"
        "\\\"delay\\\":0.25,\\\"feedback\\\":0.35,\\\"drive\\\":0.6,\\\"sidechain\\\":0.6,\\\"width\\\":0.6,\\\"warmth\\\":0.5},"
        "\\\"trackVol\\\":0.85,\\\"trackOn\\\":true}\","
        "\"music-director-clips\":\"[]\","
        "\"music-director-pads\":\"[{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false},{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false},{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false},{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false}"
        ",{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false},{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false},{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false},{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false}"
        ",{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false},{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false},{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false},{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false}"
        ",{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false},{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false},{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false},{\\\"clipId\\\":null,\\\"lane\\\":null,\\\"fx\\\":null,\\\"snd\\\":null,\\\"turn\\\":false}]\","
        "\"music-director-song2\":\"{\\\"sections\\\":{},\\\"order\\\":[],\\\"cur\\\":null,\\\"drums\\\":{\\\"on\\\":false,"
        "\\\"style\\\":\\\"rock\\\",\\\"kit\\\":null,\\\"intro\\\":true,\\\"fills\\\":true,\\\"end\\\":true,\\\"phrase\\\":false,"
        "\\\"own\\\":\\\"keep\\\",\\\"secPart\\\":{},\\\"edits\\\":{},\\\"mine\\\":{}}}\"}}";

/* The newest of Lite's songs in the home folder, or a new one (A minor, 100 bpm, the band's usual sounds, as the full
   app makes when it finds no backup), saved as the next music-director-lite-N.json */
static void song_new(void)
{
    char err[160], newest[256], path[1400];
    size_t len = sizeof LITE_BLANK - 1;
    int next = lite_songs(newest, sizeof newest);
    g_song_t = now_s();
    if (newest[0]) {
        snprintf(path, sizeof path, "%s/%s", g_home, newest);
        if ((g_song_text = read_file(path, &len)) != NULL && (g_song = md_song_load(g_song_text, len, err, sizeof err)) != NULL) {
            snprintf(g_file, sizeof g_file, "%s", newest);
            g_song_len = len;
            md_song_set_rec_loops(g_song, 0);
            lite_log("song: opened %s", newest);
            return;
        }
        lite_log("song: %s didn't open (%s), so a new song", newest, g_song_text ? err : "couldn't read it");
        free(g_song_text); g_song_text = NULL;
        len = sizeof LITE_BLANK - 1;
    }
    if (!(g_song_text = (char *)malloc(len + 1))) return;
    memcpy(g_song_text, LITE_BLANK, len + 1);
    g_song_len = len;
    if (!(g_song = md_song_load(g_song_text, len, err, sizeof err))) { lite_log("song: the new song didn't load (%s)", err); return; }
    md_song_set_rec_loops(g_song, 0);
    snprintf(g_file, sizeof g_file, "%s%d.json", LITE_PREFIX, next);
    lite_log("song: a new song, to be saved as %s", g_file);
}

static void sound_open(void)
{
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = APP_RATE; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = APP_FRAMES;
    want.callback = audio_cb;
    g_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE | SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
    if (!g_dev) { lite_log("sound: could not open: %s", SDL_GetError()); return; }
    g_rate = have.freq; g_frames = have.samples;
    song_new();
    if (!(g_eng = md_create(have.freq, 64, 12345u)) || !g_song || !(g_player = md_player_new(g_eng, g_song, 1u))) {
        lite_log("sound: could not start the engine");
        SDL_CloseAudioDevice(g_dev); g_dev = 0;
        return;
    }
    md_set_output(g_eng, 1, 0);   /* the handheld's own last stage */
    if (md_fx_reserve(g_eng)) lite_log("effects: no memory for them, so the parts play dry");
    else {   /* the live limit: past it, the extra effects play dry (a WAV has them all) */
        md_fx_limit(g_eng, MD_FX_LIVE_LIMIT);
        lite_log("effects: ready, %d live at most", MD_FX_LIVE_LIMIT);
    }
    lite_log("sound: %d Hz, buffer %d frames (%.0f ms), 64 voices, SDL sound driver %s", have.freq, have.samples,
             1000.0 * have.samples / have.freq, SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "?");
}

/* ------------------------------------------------------------------ the sound set (md-lite.pack) */

int gm_decode(const unsigned char *ogg, int bytes, int16_t **pcm);   /* ../tools/gm_decode.c (stb_vorbis) */
static int g_gm;
static pthread_t g_gm_th;
static pthread_mutex_t g_gm_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_gm_cv = PTHREAD_COND_INITIALIZER;
static unsigned g_gm_kick;

/* The pack: where $MD_GM says, next to the program (in the OPK), or sounds/md-lite.pack from where it starts (the
   tests). Without it, each sampled sound's synth stand-in plays. */
static void gm_open(void)
{
    char exe[1024], here[1100];
    const char *env = getenv("MD_GM"), *tries[3];
    int nt = 0, i;
    ssize_t n;
    if (env && !strcmp(env, "none")) { lite_log("sampled sounds: off (MD_GM=none)"); return; }
    md_gm_rate(APP_RATE);   /* recordings are made at the sound's own rate as they're got ready */
    if (env && *env) tries[nt++] = env;
    n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n > 0) {
        char *sl;
        exe[n] = 0;
        if ((sl = strrchr(exe, '/')) != NULL) { *sl = 0; snprintf(here, sizeof here, "%s/md-lite.pack", exe); tries[nt++] = here; }
    }
    tries[nt++] = "sounds/md-lite.pack";
    for (i = 0; i < nt; i++) if (md_gm_open(tries[i], gm_decode)) { lite_log("sampled sounds: %s", tries[i]); g_gm = 1; return; }
    lite_log("sampled sounds: no md-lite.pack found, so their synth stand-ins play");
}

/* MD_SOUND_CHECK: every sampled sound Lite offers, got ready and played once (a note, or a kick and snare) on an engine
   of its own, before the app starts; what each gave is logged, and the memory they all take once ready. */
static void gm_check(void)
{
    MdEngine *e;
    float *buf;
    int i, j, n = 0, ok = 0, frames = APP_RATE / 2;
    double t0 = now_s();
    if (!g_gm || !getenv("MD_SOUND_CHECK")) return;
    if (!(e = md_create(APP_RATE, 64, 1u)) || !(buf = (float *)malloc(sizeof(float) * 2 * (size_t)frames))) { if (e) md_destroy(e); return; }
    for (i = 0; i < LITE_NPACK; i++) {
        int code = md_gm_code(LITE_PACK_SOUNDS[i]);
        float peak = 0;
        double t = md_time(e) + 0.01;
        n++;
        if (!md_gm_prepare(code)) { lite_log("sound check: %s isn't in the pack", LITE_PACK_SOUNDS[i]); continue; }
        if (code >= MD_GMD) {
            MdSettings st = *md_settings(e);
            st.kit = (MdKit)code;
            md_set_settings(e, &st);
            md_kick(e, t, 0.9f); md_snare(e, t + 0.15, 0.9f);
        } else md_inst(e, (MdInst)code, MD_LAY_LEAD, t, code == MD_GM + 32 || code == MD_GM + 33 ? 40 : 64, 0.3, 0.8f);
        md_render(e, buf, frames);
        for (j = 0; j < 2 * frames; j++) if (fabsf(buf[j]) > peak) peak = fabsf(buf[j]);
        if (peak > 0.003f) ok++;
        lite_log("sound check: %s (%s) %s, peak %.1f dBFS", md_gm_name(code) ? md_gm_name(code) : "?", LITE_PACK_SOUNDS[i],
                 peak > 0.003f ? "plays" : "is SILENT", 20.0 * log10(peak > 1e-6f ? peak : 1e-6f));
    }
    lite_log("sound check: %d of %d sampled sounds play; all ready: %.1f MB of memory, in %.1f s", ok, n,
             md_gm_bytes() / 1048576.0, now_s() - t0);
    free(buf);
    md_destroy(e);
}

/* The sounds chosen later are got ready here (a few seconds on the RG280V), their synth stand-ins playing meanwhile.
   As nice as the drawing thread, so the screen keeps going; the sound thread is well above both. */
static void *gm_loader(void *arg)
{
    unsigned seen = 0;
    (void)arg;
    if (setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 19) != 0) lite_log("priority: could not lower the loader");
    for (;;) {
        double t0 = now_s();
        int n = md_gm_prepare_wanted();
        if (n) lite_log("sampled sounds: %d ready, %.1f MB in all, in %.2f s", n, md_gm_bytes() / 1048576.0, now_s() - t0);
        pthread_mutex_lock(&g_gm_mx);
        while (seen == g_gm_kick) pthread_cond_wait(&g_gm_cv, &g_gm_mx);
        seen = g_gm_kick;
        pthread_mutex_unlock(&g_gm_mx);
    }
    return NULL;
}

int lite_gm_want(int code)
{
    if (!g_gm) return 0;
    if (md_gm_prepare(code)) return 1;   /* (md_gm_later is on: this only notes it's wanted) */
    lite_log("sampled sounds: getting %s ready", md_gm_name(code) ? md_gm_name(code) : "?");
    pthread_mutex_lock(&g_gm_mx);
    g_gm_kick++;
    pthread_cond_signal(&g_gm_cv);
    pthread_mutex_unlock(&g_gm_mx);
    return 0;
}

static void gm_start(void)
{
    if (!g_gm) return;
    md_gm_later(1);
    if (pthread_create(&g_gm_th, NULL, gm_loader, NULL) != 0) { lite_log("sampled sounds: no loader thread"); md_gm_later(0); return; }
    pthread_detach(g_gm_th);
}

/* where the music is as heard: the player's clock runs 0.25 s ahead of the sound made, and that is a buffer ahead of
   what comes out of the speaker */
double lite_heard_step(void)
{
    MdPlayerState ps;
    MdSongInfo inf;
    double et, since, heard, sd;
    if (!g_player) return -1;
    lite_lock();
    md_player_state(g_player, &ps);
    et = g_cb.t_at_start;
    since = now_s() - g_cb.last_start;
    lite_unlock();
    if (!ps.running) return -1;
    md_song_info(g_song, &inf);
    sd = 60.0 / (inf.bpm > 20 ? inf.bpm : 100) / 4.0;
    if (since < 0) since = 0;
    if (since > (double)g_frames / g_rate) since = (double)g_frames / g_rate;
    heard = et + since - (double)g_frames / g_rate;
    heard = ps.step - (ps.next_time - heard) / sd;
    return heard < 0 ? 0 : heard;
}

/* ------------------------------------------------------------------ the timing log (md-lite-timing.txt) */

static FILE *g_tlog;
static double g_last_load;
static double g_tl_start, g_tl_next;
static int g_tl_lines;
typedef struct { int frames; double draw, draw_worst; long px; } FrameStats;
static FrameStats g_fs;
static struct { double secs, busy, worst, draw, draw_worst; long frames, gaps, calm_secs, buffers; } g_sum;

static void timing_open(const char *home)
{
    char path[1024], old[1024];
    snprintf(path, sizeof path, "%s/md-lite-timing.txt", home);
    snprintf(old, sizeof old, "%s/md-lite-timing-before.txt", home);
    rename(path, old);   /* the run before stays, once */
    if (!(g_tlog = fopen(path, "w"))) { lite_log("timing: could not write %s", path); return; }
    fprintf(g_tlog, "Music Director Lite %s timing log: one line a second.\n"
                    "sound %% = time spent making sound / time passed; worst = the slowest buffer / one buffer's time "
                    "(above 100%% it can't keep up); gaps = buffers that came over 1.5 buffers late (heard as a "
                    "click or a drop-out); fps = pictures drawn; draw = time to draw and show one; area = share of the "
                    "screen drawn; motion = full or calm (calm: the sound was busy, or chosen in Help).\n"
                    "sound %d Hz, buffer %d frames (%.0f ms)\n", LITE_BUILD, g_rate, g_frames, 1000.0 * g_frames / g_rate);
    fflush(g_tlog);
    lite_log("timing: writing %s", path);
}

/* once a second: the figures, the calm-motion switch (on above 75% load, off after 3 s below 60%) */
static void timing_tick(double t)
{
    static int quiet;
    CbStats c;
    double secs, load, worst, buf = (double)g_frames / g_rate;
    if (t < g_tl_next) return;
    if (g_tl_next == 0) { g_tl_start = g_tl_next = t; lite_lock(); g_cb.busy = g_cb.worst = 0; g_cb.calls = g_cb.gaps = 0; lite_unlock(); g_tl_next += 1; return; }
    secs = t - (g_tl_next - 1);
    g_tl_next += 1;
    if (g_tl_next < t) g_tl_next = t + 1;
    lite_lock(); c = g_cb; g_cb.busy = g_cb.worst = 0; g_cb.calls = g_cb.gaps = 0; lite_unlock();
    load = 100.0 * c.busy / (secs > 0 ? secs : 1);
    worst = 100.0 * c.worst / buf;
    g_last_load = load;
    if (g_dev) {
        if (load > 75 && !Lite.calm_auto) { Lite.calm_auto = 1; quiet = 0; lite_log("motion: calm (sound load %.0f%%)", load); lite_mark_all(); }
        else if (Lite.calm_auto && load < 60 && ++quiet >= 3) { Lite.calm_auto = 0; lite_log("motion: full again"); lite_mark_all(); }
        else if (load >= 60) quiet = 0;
    }
    g_sum.secs += secs; g_sum.busy += c.busy; g_sum.buffers += c.calls; g_sum.gaps += c.gaps;
    if (c.worst > g_sum.worst) g_sum.worst = c.worst;
    g_sum.frames += g_fs.frames; g_sum.draw += g_fs.draw;
    if (g_fs.draw_worst > g_sum.draw_worst) g_sum.draw_worst = g_fs.draw_worst;
    if (lite_calm()) g_sum.calm_secs++;
    if (g_tlog && g_tl_lines < 7200) {   /* two hours of lines at most; the summary always */
        fprintf(g_tlog, "%5.0f s  sound %5.1f%%  worst %5.1f%%  buffers %2d  gaps %d  |  fps %2d  draw %5.1f ms (worst %5.1f)  area %3.0f%%  |  motion %s  %s\n",
                t - g_tl_start, load, worst, c.calls, c.gaps, g_fs.frames, g_fs.frames ? 1000.0 * g_fs.draw / g_fs.frames : 0.0,
                1000.0 * g_fs.draw_worst, g_fs.frames ? 100.0 * g_fs.px / ((double)g_fs.frames * W * H) : 0.0,
                lite_calm() ? "calm" : "full", lite_screen_name());
        fflush(g_tlog);
        g_tl_lines++;
    }
    memset(&g_fs, 0, sizeof g_fs);
}

/* a line of its own in the timing log (the Volume keys: whether they reach the app at all) */
static void timing_note(double t, const char *what)
{
    lite_log("key: %s", what);
    if (g_tlog && g_tl_lines < 7200) { fprintf(g_tlog, "%5.0f s  %s (%s)\n", t - g_tl_start, what, lite_screen_name()); fflush(g_tlog); g_tl_lines++; }
}

double lite_sound_load(void) { return g_last_load; }

static void timing_close(void)
{
    double buf = (double)g_frames / g_rate;
    if (!g_tlog) return;
    fprintf(g_tlog, "SUMMARY  %.0f s  sound %.1f%% on average, worst buffer %.1f%%  buffers %ld  gaps %ld  |  fps %.1f on average, "
                    "draw %.1f ms on average (worst %.1f)  |  calm motion for %ld s\n",
            g_sum.secs, g_sum.secs > 0 ? 100.0 * g_sum.busy / g_sum.secs : 0.0, 100.0 * g_sum.worst / buf, g_sum.buffers, g_sum.gaps,
            g_sum.secs > 0 ? g_sum.frames / g_sum.secs : 0.0, g_sum.frames ? 1000.0 * g_sum.draw / g_sum.frames : 0.0,
            1000.0 * g_sum.draw_worst, g_sum.calm_secs);
    fflush(g_tlog);
    fsync(fileno(g_tlog));
    fclose(g_tlog);
    g_tlog = NULL;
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
    {   /* the check on drawing only the changed areas: the picture must be the same as one drawn whole */
        static uint32_t whole[W * H];
        UiCanvas c;
        ui_canvas(&c, whole, W, H, W);
        lite_draw(&c);
        if (memcmp(whole, g_fb, sizeof whole)) {
            int x0 = W, y0 = H, x1 = -1, y1 = -1;
            for (k = 0; k < W * H; k++) if (whole[k] != g_fb[k]) {
                if (k % W < x0) x0 = k % W;
                if (k % W > x1) x1 = k % W;
                if (k / W < y0) y0 = k / W;
                y1 = k / W;
            }
            lite_log("dirty areas: mismatch in picture %d, at x %d-%d, y %d-%d", g_nframes, x0, x1, y0, y1);
        }
    }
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
    lite_log("picture %d (%s)", g_nframes - 1, lite_tab_name(Lite.tab));
}

/* Only the changed areas are drawn and sent to the graphics chip; the panel then shows the whole picture */
static void draw_frame(void)
{
    UiCanvas c;
    double t0 = now_s(), took;
    int k, n = Lite.ndirty;
    LiteRect r[MAX_DIRTY];
    memcpy(r, Lite.dirty, sizeof r);
    Lite.ndirty = 0;
    for (k = 0; k < n; k++) {
        SDL_Rect sr = { r[k].x, r[k].y, r[k].w, r[k].h };
        ui_canvas(&c, g_fb, W, H, W);
        ui_clip(&c, r[k].x, r[k].y, r[k].w, r[k].h);
        lite_draw(&c);
        SDL_UpdateTexture(g_tex, &sr, g_fb + r[k].y * W + r[k].x, W * 4);
        g_fs.px += (long)r[k].w * r[k].h;
    }
    SDL_RenderClear(g_ren);
    SDL_RenderCopy(g_ren, g_tex, NULL, NULL);
    SDL_RenderPresent(g_ren);
    took = now_s() - t0;
    g_fs.frames++; g_fs.draw += took;
    if (took > g_fs.draw_worst) g_fs.draw_worst = took;
}

/* ------------------------------------------------------------------ buttons */

static int key_button(SDL_Keycode k)   /* the RG280V's buttons arrive as these keys */
{
    switch (k) {
    case SDLK_UP: return B_UP; case SDLK_DOWN: return B_DOWN; case SDLK_LEFT: return B_LEFT; case SDLK_RIGHT: return B_RIGHT;
    case SDLK_LCTRL: return B_A; case SDLK_LALT: return B_B; case SDLK_SPACE: return B_X; case SDLK_LSHIFT: return B_Y;
    case SDLK_TAB: return B_L1; case SDLK_BACKSPACE: return B_R1; case SDLK_PAGEUP: return B_L2; case SDLK_PAGEDOWN: return B_R2;
    case SDLK_RETURN: return B_START; case SDLK_ESCAPE: return B_SELECT;
    case SDLK_VOLUMEUP: case SDLK_KP_PLUS: case SDLK_EQUALS: return B_VOLUP;   /* (on a PC: + and -) */
    case SDLK_VOLUMEDOWN: case SDLK_KP_MINUS: case SDLK_MINUS: return B_VOLDN;
    default: return -1;
    }
}

/* a button pressed or let go of: the readings and animations are brought up to date before the next picture */
static int g_input;
static void on_press(int b, double t) { lite_press(b, t); g_input = 1; }
static void on_release(int b, double t) { lite_release(b, t); g_input = 1; }

/* MD_PRESS: buttons pressed by the app itself, "wait:1,R2,+Right,Y,-Right": a name presses the button and lets it
   go 0.6 s later, +name presses and holds it, -name lets it go, wait:s waits s seconds, bars:x waits until the music
   is x bars on from the start of the bar playing (bars:1.5: the middle of the next bar), wav waits until the WAV is made, shot takes a picture */
static const char *g_auto;
static double g_auto_next, g_auto_rel_t, g_auto_step = -1;
static int g_auto_wav, g_shot;
static int g_auto_rel = -1;
static void auto_press(double t)
{
    static const char *names[B_COUNT] = { "Up", "Down", "Left", "Right", "A", "B", "X", "Y", "L1", "R1", "L2", "R2", "Start", "Select", "VolUp", "VolDown" };
    char tok[32];
    const char *nm;
    int n = 0, i;
    if (g_auto_rel >= 0 && t >= g_auto_rel_t) { on_release(g_auto_rel, t); g_auto_rel = -1; }
    if (g_auto_step >= 0) {   /* bars:x waits on the music's own clock, which runs slower than the wall's under QEMU */
        double hs = lite_heard_step();
        if (hs < g_auto_step && t < g_auto_next) return;
        if (hs < g_auto_step) lite_log("auto: the music didn't reach step %.0f", g_auto_step);
        g_auto_step = -1;
        g_auto_next = t;
    }
    if (g_auto_wav) {
        if (song_exporting() && t < g_auto_next) return;
        g_auto_wav = 0; g_auto_next = t;
    }
    if (!g_auto || !*g_auto || t < g_auto_next) return;
    while (g_auto[n] && g_auto[n] != ',' && n < 31) { tok[n] = g_auto[n]; n++; }
    tok[n] = 0;
    g_auto += n; if (*g_auto == ',') g_auto++;
    if (!strncmp(tok, "wait:", 5)) { g_auto_next = t + atof(tok + 5); return; }
    if (!strcmp(tok, "shot")) { g_shot = 1; return; }   /* a picture now, moving or not (the first run's WAV drawing in) */
    if (!strcmp(tok, "wav")) { g_auto_wav = 1; g_auto_next = t + 300; return; }   /* until the WAV is made (5 minutes at most) */
    if (!strncmp(tok, "bars:", 5)) {   /* until x bars after the start of the bar playing (or 20 s at most) */
        double hs = lite_heard_step();
        g_auto_step = hs < 0 ? -1 : (floor(hs / 16) + atof(tok + 5)) * 16;
        g_auto_next = t + 20;
        if (g_auto_step < 0) { lite_log("auto: %s with no music playing", tok); g_auto_next = t; }
        return;
    }
    nm = tok[0] == '+' || tok[0] == '-' ? tok + 1 : tok;
    for (i = 0; i < B_COUNT; i++) if (!strcmp(nm, names[i])) {
        lite_log("auto: %s", tok);
        if (tok[0] == '-') { on_release(i, t); return; }
        if (i == B_VOLUP || i == B_VOLDN) timing_note(t, i == B_VOLUP ? "Volume + pressed" : "Volume - pressed");
        if (g_auto_rel >= 0) { on_release(g_auto_rel, t); g_auto_rel = -1; }
        on_press(i, t);
        if (tok[0] != '+') { g_auto_rel = i; g_auto_rel_t = t + 0.6; }
        return;
    }
    lite_log("auto: don't know %s", tok);
}

/* ------------------------------------------------------------------ start, run, quit */

int main(int argc, char **argv)
{
    const char *home = getenv("HOME"), *test_secs = getenv("MD_TEST_SECONDS");
    char logpath[1100];
    SDL_RendererInfo ri;
    Uint32 native = SDL_PIXELFORMAT_ARGB8888;
    int i;
    (void)argc; (void)argv;

    g_t0 = now_s();
    snprintf(g_home, sizeof g_home, "%s", home && *home ? home : ".");
    snprintf(logpath, sizeof logpath, "%s/md-lite.log", g_home);
    g_log = fopen(logpath, "w");
    {
        static const int sigs[5] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
        for (i = 0; i < 5; i++) signal(sigs[i], on_crash);
    }
    lite_log("Music Director Lite, build %s", LITE_BUILD);
    gm_open();
    gm_check();          /* (only with MD_SOUND_CHECK) */
    gm_start();
    g_t0 = now_s();      /* the app's own clock (and MD_PRESS's) starts after the check */
    memset(&Lite, 0, sizeof Lite);
    Lite.tab = T_BAND;
    settings_load();     /* Motion, and the first-run cards (md-lite-settings.txt) */
    lite_mark_all();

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
    timing_open(home && *home ? home : ".");
    sound_open();
    g_frames_dir = getenv("MD_FRAMES");
    g_auto = getenv("MD_PRESS");
    Lite.still = getenv("MD_STILL") != NULL;
    lite_init(now_s() - g_t0);
    if (g_dev) SDL_PauseAudioDevice(g_dev, 0);
    if (setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 19) != 0) lite_log("priority: could not lower the drawing thread");

    {
        double last_tick = -1, last_draw = -1;
        int moving = 1;
        while (!Lite.quit) {
            SDL_Event ev;
            double t = now_s() - g_t0;
            while (SDL_PollEvent(&ev)) {
                int b;
                if (ev.type == SDL_QUIT) Lite.quit = 1;
                if (ev.type == SDL_WINDOWEVENT && (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || ev.window.event == SDL_WINDOWEVENT_EXPOSED)) { fit_output(); lite_mark_all(); }
                if (ev.type != SDL_KEYDOWN && ev.type != SDL_KEYUP) continue;
                if (ev.type == SDL_KEYDOWN && !ev.key.repeat && (ev.key.keysym.sym == SDLK_VOLUMEUP || ev.key.keysym.sym == SDLK_VOLUMEDOWN))
                    timing_note(t, ev.key.keysym.sym == SDLK_VOLUMEUP ? "Volume + pressed" : "Volume - pressed");   /* do they reach the app? */
                if ((b = key_button(ev.key.keysym.sym)) < 0) continue;
                if (ev.type == SDL_KEYUP) { on_release(b, t); continue; }
                if (ev.key.repeat && (b > B_RIGHT || Lite.tab == T_CHORDS)) continue;   /* only the D-pad repeats, and not on Chords (held there: a chord change) */
                on_press(b, t);
            }
            auto_press(t);
            if (test_secs && t > atof(test_secs)) Lite.quit = 1;
            if (Lite.quit) break;
            if (g_input || t - last_tick >= 0.05) { last_tick = t; moving = lite_tick(t); g_input = 0; }   /* readings and animation, 20 a second */
            /* at most 20 pictures a second, and only when something changed */
            if (Lite.ndirty && t - last_draw >= 0.05) {
                last_draw = t;
                draw_frame();
                if (g_frames_dir && !moving) save_frame();
            } else if (g_frames_dir && !moving && !Lite.ndirty && t - last_draw < 0.2 && last_draw >= 0) save_frame();
            if (g_shot && !Lite.ndirty && last_draw >= 0) { g_shot = 0; if (g_frames_dir) save_frame(); }
            timing_tick(t);
            save_tick(t);
            SDL_Delay(Lite.ndirty ? 2 : 8);   /* nothing to draw: the chip is left to the sound */
        }
    }

    if (g_prio[0]) lite_log("sound thread: %s", g_prio);
    lite_save_now("quitting");
    timing_close();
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
    lite_free();
    if (g_player) md_player_free(g_player);
    if (g_song) md_song_free(g_song);
    free(g_song_text);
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
