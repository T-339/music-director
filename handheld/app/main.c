/* main.c: Music Director handheld, Build 2 (MD Build 2 on the RG280V).
 *
 * Your song from the phone (the newest backup .json in the home folder) on the handheld: Pads, Catches and Song play
 * it with md-core; moving pads, pad sound settings and stars are saved back as a backup the phone can load
 * (music-director-backup-handheld.json in the home folder, the newest from then on). Band, Compose, Drums and Media
 * are still the mock-up. Hold L1 for the screen picker; Select opens a small menu (save, quit).
 *
 * Drawing is what the screen tests settled on: each screen, the top bar and the pop-ups are layers the graphics chip
 * stacks and slides, sent in the chip's own colour order, only the rows that changed; the drawing thread runs at a
 * lower priority than the sound. Everything goes to md-app.log in the home folder, with a line every 30 s on the load.
 *
 * MD_TEST_SECONDS=n quits after n seconds; MD_SHOTS=dir writes a picture of each screen at each text size there and
 * quits; MD_FRAMES=dir saves the first 600 frames shown; MD_PRESS="pads:A,wait:2,..." presses buttons by itself
 * (for checking on a PC); MD_FORCE_ABGR=1 draws in the RG280V's colour order on a PC too; MD_SOUND_CHECK=1 gets every
 * sampled sound ready and plays it once before the app starts, logging any that is silent (and quits with 3 then).
 * Plain C99 with SDL2 (2.0.16 on the device). See README.md in this folder. */

#define _GNU_SOURCE
#include <SDL.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <dirent.h>
#include <fcntl.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/input.h>
#include <sys/ioctl.h>
#endif

#include "app.h"
#include "md_core.h"
#include "md_song.h"
#include "screens.h"
#include "media.h"
#include "media_dec.h"

#define BUILD "6.6"
#define W 320
#define H 240
#define SAVE_NAME "music-director-backup-handheld.json"
#define SONG_PREFIX "music-director-song-"   /* songs made on the handheld after the first: music-director-song-2.json ... */

App app;

/* ------------------------------------------------------------------ log and clocks */

static FILE *g_log;
/* If the app ever crashes, the log says so and what it was doing (Terry, 10 December: Build 2 crashed on exit
   on the RG280V, after saving; it didn't on the PC or in the emulator). Only write() here: it's safe in a crash. */
static const char *volatile g_step = "running";
static void on_crash(int sig)
{
    if (g_log) {
        int fd = fileno(g_log);
        const char *a = "crashed (signal ", *b = ") while: ";
        char n[4] = { (char)('0' + sig / 10 % 10), (char)('0' + sig % 10), 0, 0 };
        ssize_t r = write(fd, a, strlen(a)); r = write(fd, n, 2); r = write(fd, b, strlen(b));
        r = write(fd, (const char *)g_step, strlen((const char *)g_step)); r = write(fd, "\n", 1); (void)r;
        fsync(fd);
    }
    _exit(1);
}
/* Quitting that takes too long (Terry, 10 December: Build 2 froze on quitting, after saving). Build 2.2 used a
   timer signal, but on the RG280V it never went off: the log stopped at "closing the sound". So a separate thread
   watches instead (no signal needed): after 6 s it writes the step, and what each thread is waiting for, then ends
   the app. */
static volatile int g_watch_on;
static void watch_write(int fd, const char *s) { ssize_t r = write(fd, s, strlen(s)); (void)r; }
static void watch_file(const char *path, char *out, int n)   /* the first line of a small /proc file */
{
    int fd = open(path, O_RDONLY), k = 0;
    out[0] = 0;
    if (fd < 0) return;
    k = (int)read(fd, out, (size_t)n - 1);
    close(fd);
    if (k < 0) k = 0;
    out[k] = 0;
    for (k = 0; out[k]; k++) if (out[k] == '\n') { out[k] = 0; break; }
}
static void watch_threads(int fd)
{
    DIR *d = opendir("/proc/self/task");
    struct dirent *e;
    if (!d) return;
    while ((e = readdir(d)) != NULL) {
        char path[300], st[320], wchan[96], sys[160], line[1000], *name, *close_p, state = '?';
        if (e->d_name[0] == '.') continue;
        snprintf(path, sizeof path, "/proc/self/task/%s/stat", e->d_name); watch_file(path, st, sizeof st);
        snprintf(path, sizeof path, "/proc/self/task/%s/wchan", e->d_name); watch_file(path, wchan, sizeof wchan);
        snprintf(path, sizeof path, "/proc/self/task/%s/syscall", e->d_name); watch_file(path, sys, sizeof sys);
        { char *sp = strchr(sys, ' '); if (sp) *sp = 0; }   /* just the call's number: what it was doing */
        name = strchr(st, '('); close_p = strrchr(st, ')');
        if (name && close_p && close_p > name) { *close_p = 0; name++; if (close_p[1] == ' ') state = close_p[2]; } else name = st;
        snprintf(line, sizeof line, "  thread %s (%s): state %c, waiting in %s, system call %s\n", e->d_name, name, state,
                 wchan[0] ? wchan : "-", sys[0] ? sys : "-");
        watch_write(fd, line);
    }
    closedir(d);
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
        watch_write(fd, "stuck for 6 s while: "); watch_write(fd, (const char *)g_step); watch_write(fd, " (so the app closed itself)\n");
        watch_threads(fd);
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
void app_log(const char *fmt, ...);
static void quit_step(const char *s) { g_step = s; app_log("%s", s); }
void app_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); printf("\n");
    if (g_log) { va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap); fprintf(g_log, "\n"); fflush(g_log); }
}
static double g_pf;
static double now_s(void) { return (double)SDL_GetPerformanceCounter() / g_pf; }
static double cpu_s(void) { struct timespec ts; return clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) == 0 ? ts.tv_sec + ts.tv_nsec * 1e-9 : 0; }
static const char *g_home = ".";

/* ------------------------------------------------------------------ the song */

static char *g_text; static size_t g_text_len;   /* the backup as loaded or last saved: md_song_save starts from it */
static double g_text_t;                          /* when it was loaded or saved (now_s) */
static double g_load_t;                          /* when it was loaded (now_s): catches made here are timed from it */
double app_clock(void) { return now_s() - g_load_t; }
const char *app_home(void) { return g_home; }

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

static int g_gm;            /* the pack is open */
static pthread_t g_gm_th;   /* and its loader thread started */
static int g_gm_th_on;
static pthread_mutex_t g_gm_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_gm_cv = PTHREAD_COND_INITIALIZER;
static unsigned g_gm_kick;  /* counts the sounds asked for since (app_gm_want) */
static int g_gm_quit;

/* The backup's sampled sounds are got ready here, after the app has started (they take a few seconds on the
   RG280V): their synth stand-ins play until each is ready, as on the phone while one downloads. Then it waits for
   sounds chosen later (Compose). As nice as the drawing thread, so the screen keeps going; the sound thread is well
   above both. */
static void *gm_loader(void *arg)
{
    unsigned seen = 0;
    int n, first = 1;
    (void)arg;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 19);
    for (;;) {
        double t0 = now_s(), c0 = cpu_s();
        n = md_gm_prepare_wanted();
        if (first || n)
            app_log("sampled sounds: %d %sready, %.1f MB, in %.2f s (%.2f s of the chip)", n, first ? "" : "more ",
                    md_gm_bytes() / 1048576.0, now_s() - t0, cpu_s() - c0);
        first = 0;
        pthread_mutex_lock(&g_gm_mx);
        while (seen == g_gm_kick && !g_gm_quit) pthread_cond_wait(&g_gm_cv, &g_gm_mx);
        seen = g_gm_kick;
        n = g_gm_quit;
        pthread_mutex_unlock(&g_gm_mx);
        if (n) return NULL;
    }
}

int app_gm_want(int code)
{
    if (!g_gm) return 0;
    if (md_gm_prepare(code)) return 1;   /* (with md_gm_later on, this only notes it's wanted) */
    if (md_gm_name(code)) app_log("sampled sounds: getting %s ready", md_gm_name(code));
    pthread_mutex_lock(&g_gm_mx);
    g_gm_kick++;
    pthread_cond_signal(&g_gm_cv);
    pthread_mutex_unlock(&g_gm_mx);
    return 0;
}

#define APP_RATE 32000   /* the sound's rate: 32 kHz leaves the chip room (BRIEFING.md) */

/* the sampled instruments: where $MD_GM says; next to the program (in the OPK), md-full.pack (GeneralUser GS with
   Lite's five new recordings, every sound levelled: app/Makefile) or else md-gm.pack (the phone's own set); in
   /usr/share/music-director (the card system); or in the folder the app starts in. Without one, each sampled sound's
   synth stand-in plays, as on the phone while one is loading. A backup's sampled sounds are got ready as it loads. */
static void open_gm(void)
{
    char exe[1024], here[1100], here2[1100];
    const char *env = getenv("MD_GM"), *tries[6];
    int nt = 0, i;
    ssize_t n;
    if (env && !strcmp(env, "none")) { app_log("sampled sounds: off (MD_GM=none)"); return; }
    md_gm_rate(APP_RATE);   /* the recordings are made at the sound's own rate as they're got ready */
    if (env && *env) tries[nt++] = env;
    n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n > 0) {
        char *sl;
        exe[n] = 0;
        if ((sl = strrchr(exe, '/')) != NULL) {
            *sl = 0;
            snprintf(here, sizeof here, "%s/md-full.pack", exe); tries[nt++] = here;
            snprintf(here2, sizeof here2, "%s/md-gm.pack", exe); tries[nt++] = here2;
        }
    }
    tries[nt++] = "/usr/share/music-director/md-gm.pack";
    tries[nt++] = "md-gm.pack";
    for (i = 0; i < nt; i++) if (md_gm_open(tries[i], md_dec_gm)) { app_log("sampled sounds: %s", tries[i]); md_gm_later(1); g_gm = app.gm = 1; return; }
    app_log("sampled sounds: no md-full.pack or md-gm.pack found, so their synth stand-ins play");
}

/* MD_SOUND_CHECK: every sampled sound in the pack (128 instruments, the drum kits it has) got ready and played once
   (a note, or a kick and snare) on an engine of its own, before the app starts; each is logged with its peak, then
   the memory they all take once ready. Returns how many are silent or missing. (As Lite's check, for the whole set.) */
static int gm_check(void)
{
    MdEngine *e;
    float *buf;
    int i, j, n = 0, ok = 0, frames = APP_RATE / 2;
    double t0 = now_s();
    if (!g_gm || !getenv("MD_SOUND_CHECK")) return 0;
    if (!(e = md_create(APP_RATE, 64, 1u)) || !(buf = (float *)malloc(sizeof(float) * 2 * (size_t)frames))) { if (e) md_destroy(e); return 1; }
    md_gm_later(0);   /* got ready here and now (open_gm leaves it to the loader thread) */
    for (i = 0; i < 256; i++) {
        int code = i < 128 ? MD_GM + i : MD_GMD + (i - 128);
        float peak = 0;
        double t = md_time(e) + 0.01;
        if (!md_gm_prepare(code)) {
            if (i >= 128) continue;   /* a kit the pack hasn't got */
            n++;
            app_log("sound check: %s %d isn't in the pack", i < 128 ? "gm" : "gmd", i & 127);
            continue;
        }
        n++;
        if (code >= MD_GMD) {
            MdSettings st = *md_settings(e);
            st.kit = (MdKit)code;
            md_set_settings(e, &st);
            md_kick(e, t, 0.9f); md_snare(e, t + 0.15, 0.9f);
        } else md_inst(e, (MdInst)code, MD_LAY_LEAD, t, code >= MD_GM + 32 && code <= MD_GM + 39 ? 40 : 64, 0.3, 0.8f);
        md_render(e, buf, frames);
        for (j = 0; j < 2 * frames; j++) if (fabsf(buf[j]) > peak) peak = fabsf(buf[j]);
        if (peak > 0.003f) ok++;
        app_log("sound check: %s (%s:%d) %s, peak %.1f dBFS", md_gm_name(code) ? md_gm_name(code) : "?", i < 128 ? "gm" : "gmd",
                i & 127, peak > 0.003f ? "plays" : "is SILENT", 20.0 * log10(peak > 1e-6f ? peak : 1e-6f));
    }
    app_log("sound check: %d of %d sampled sounds play; all ready: %.1f MB of memory, in %.1f s", ok, n,
            md_gm_bytes() / 1048576.0, now_s() - t0);
    free(buf);
    md_destroy(e);
    md_gm_later(1);
    return n - ok;
}

/* the newest backup in the home folder that loads */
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
        if (stat(path, &sb) || !S_ISREG(sb.st_mode) || (app.song && sb.st_mtime <= best)) continue;
        if (!(text = read_file(path, &len))) continue;
        sg = md_song_load(text, len, err, sizeof err);
        if (!sg) { app_log("backup: %s is not a backup that loads (%s)", path, err); free(text); continue; }
        if (app.song) md_song_free(app.song);
        free(g_text);
        app.song = sg; g_text = text; g_text_len = len; best = sb.st_mtime;
        snprintf(app.file, sizeof app.file, "%s", de->d_name);
    }
    closedir(d);
    if (app.song) {
        MdSongInfo inf;
        md_song_info(app.song, &inf);
        app.bpm = inf.bpm;
        app_log("backup: %s/%s: %.0f bpm, %d catches, %d pads, song %s (%d bars)", dir, app.file, inf.bpm, inf.clips, inf.pads,
                inf.order[0] ? inf.order : "(empty)", inf.song_bars);
    } else app_log("backup: none in %s", dir);
}

/* No backup in the home folder: a new, empty song made here (A minor, 100 bpm, the band's usual sounds), so the
   handheld works on its own from the first start. Nothing is written until there's a change to save; then it is
   music-director-backup-handheld.json, like any save. */
static void new_song(void)
{
    static const char BLANK[] =
        "{\"app\":\"music-director\",\"format\":1,\"saved\":\"2026-12-11T00:00:00.000Z\",\"data\":{"
        "\"music-director\":\"{\\\"mode\\\":\\\"reactive\\\",\\\"meter\\\":30,\\\"danger\\\":0.3,\\\"nerf\\\":false,\\\"autoplay\\\":false,"
        "\\\"gameFx\\\":true,\\\"launchQ\\\":\\\"loop\\\",\\\"recLoops\\\":1,\\\"lite\\\":true,\\\"steady\\\":false,\\\"steadyV\\\":2,"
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
        "\"music-director-song2\":\"{\\\"sections\\\":{},\\\"order\\\":[],\\\"cur\\\":null,\\\"drums\\\":{\\\"on\\\":true,"
        "\\\"style\\\":\\\"rock\\\",\\\"kit\\\":null,\\\"intro\\\":true,\\\"fills\\\":true,\\\"end\\\":true,\\\"phrase\\\":false,"
        "\\\"own\\\":\\\"keep\\\",\\\"secPart\\\":{},\\\"edits\\\":{},\\\"mine\\\":{}}}\"}}";
    char err[160];
    size_t len = sizeof BLANK - 1;
    char *text = (char *)malloc(len + 1);
    MdSong *sg;
    if (!text) return;
    memcpy(text, BLANK, len + 1);
    if (!(sg = md_song_load(text, len, err, sizeof err))) { app_log("backup: the new song didn't load (%s)", err); free(text); return; }
    app.song = sg; g_text = text; g_text_len = len; app.bpm = 100;
    snprintf(app.file, sizeof app.file, "%s", "music-director-backup-handheld.json");
    app_log("backup: none in the home folder: a new song (A minor, 100 bpm), saved as %s once there's something to save", app.file);
}

/* the Band screen's energy, feel and levels go into the next save too */
static void band_to_song(void)
{
    MdBandSet bs;
    if (!app.player || !app.song) return;
    app_lock(); md_band_get(md_player_band_get(app.player), &bs); app_unlock();
    if (md_song_set_band(app.song, &bs)) app_log("save: the band's settings changed (energy %.2f, groove %d)", bs.inten, bs.groove);
}

static void output_apply(int force);
static MdEngine *live_engine(void);
/* the handheld's own song files (saved over); anything else (a backup from the phone) is never written to */
static int own_file(const char *f) { return !strcmp(f, SAVE_NAME) || !strncmp(f, SONG_PREFIX, strlen(SONG_PREFIX)); }
static int save_song(char *msg, size_t n, int force)
{
    char path[1024], tmp[1100], err[160], name[96];
    size_t len = 0;
    char *text;
    FILE *f;
    unsigned ch;
    if (!app.song || !g_text) { snprintf(msg, n, "No song to save"); return 1; }
    scr_rec_finish(NULL, 0);   /* a recording going on is kept first */
    scr_fit_cancel();          /* and a fitting being listened to isn't (the pad gets its own catch back) */
    band_to_song();
    ch = md_song_changes(app.song);
    if (!ch && !force) { snprintf(msg, n, "Nothing new to save"); return 0; }
    text = md_song_save(app.song, g_text, g_text_len, now_s() - g_text_t, &len, err, sizeof err);
    if (!text) { snprintf(msg, n, "Couldn't save: %s", err); app_log("save: failed: %s", err); return 1; }
    snprintf(name, sizeof name, "%s", own_file(app.file) ? app.file : SAVE_NAME);
    snprintf(path, sizeof path, "%s/%s", g_home, name);
    snprintf(tmp, sizeof tmp, "%s.part", path);
    /* write it whole to a new file, then put it in place, so a flat battery can't leave half a backup */
    f = fopen(tmp, "wb");
    if (!f || fwrite(text, 1, len, f) != len || fflush(f) || fsync(fileno(f)) || fclose(f)) {
        if (f) fclose(f);
        remove(tmp);
        free(text);
        snprintf(msg, n, "Couldn't write the backup (card full?)");
        app_log("save: couldn't write %s: %s", tmp, strerror(errno));
        return 1;
    }
    if (rename(tmp, path)) { remove(tmp); free(text); snprintf(msg, n, "Couldn't save the backup"); app_log("save: rename failed: %s", strerror(errno)); return 1; }
    sync();
    free(g_text);
    g_text = text; g_text_len = len; g_text_t = now_s();
    md_song_saved(app.song);
    snprintf(app.file, sizeof app.file, "%s", name);
    snprintf(msg, n, "Saved %u change%s", ch, ch == 1 ? "" : "s");
    app_log("save: %u changes saved to %s (%lu bytes)", ch, path, (unsigned long)len);
    return 0;
}
int app_save(char *msg, size_t n) { return save_song(msg, n, 0); }

/* ---- songs (batch 4, after Build 5.9): each song is a backup file of its own in the home folder; a new one keeps the
   pads, catches and sounds, with an empty song line, and the one before stays as it was saved ---- */
void app_song_name(const char *file, char *o, size_t n)
{
    size_t pl = strlen(SONG_PREFIX);
    if (!strcmp(file, SAVE_NAME)) snprintf(o, n, "Song 1");
    else if (!strncmp(file, SONG_PREFIX, pl) && atoi(file + pl) > 0) snprintf(o, n, "Song %d", atoi(file + pl));
    else snprintf(o, n, "%s", file);
}
static int cmp_song(const void *a, const void *b)
{
    const AppSong *x = (const AppSong *)a, *y = (const AppSong *)b;
    if (x->own != y->own) return y->own - x->own;   /* the handheld's songs first, in order, then the others */
    if (x->own) return x->num - y->num;
    return strcmp(x->file, y->file);
}
int app_songs(AppSong *out, int max)
{
    DIR *d = opendir(g_home);
    struct dirent *de;
    int n = 0;
    if (!d) return 0;
    while ((de = readdir(d)) != NULL && n < max) {
        size_t nl = strlen(de->d_name);
        char path[1024];
        struct stat sb;
        if (nl < 6 || nl >= sizeof out[0].file || strcmp(de->d_name + nl - 5, ".json")) continue;
        if (snprintf(path, sizeof path, "%s/%s", g_home, de->d_name) >= (int)sizeof path || stat(path, &sb) || !S_ISREG(sb.st_mode)) continue;
        snprintf(out[n].file, sizeof out[n].file, "%s", de->d_name);
        out[n].mtime = (long)sb.st_mtime;
        out[n].own = own_file(de->d_name);
        out[n].num = !strcmp(de->d_name, SAVE_NAME) ? 1 : out[n].own ? atoi(de->d_name + strlen(SONG_PREFIX)) : 0;
        n++;
    }
    closedir(d);
    qsort(out, (size_t)n, sizeof out[0], cmp_song);
    return n;
}
static void gm_kick(void) { if (!g_gm) return; pthread_mutex_lock(&g_gm_mx); g_gm_kick++; pthread_cond_signal(&g_gm_cv); pthread_mutex_unlock(&g_gm_mx); }
int app_song_new(char *msg, size_t n)
{
    char name[96], path[1100], was[96], m2[96];
    MdSongInfo inf;
    struct stat sb;
    int k, num = 2;
    size_t i;
    if (!app.song) { snprintf(msg, n, "No song"); return 1; }
    if (save_song(msg, n, 0)) return 1;   /* the song as it is now stays in its own file */
    snprintf(name, sizeof name, "%s", SAVE_NAME);   /* Song 1 if there's none yet (this one is the phone's, untouched) */
    snprintf(path, sizeof path, "%s/%s", g_home, name);
    for (; !stat(path, &sb); num++) {
        snprintf(name, sizeof name, "%s%d.json", SONG_PREFIX, num);
        snprintf(path, sizeof path, "%s/%s", g_home, name);
    }
    snprintf(was, sizeof was, "%s", app.file);
    scr_song_leaving();
    app_lock();
    if (app.player) md_player_stop(app.player);
    md_song_line_clear(app.song);
    md_song_info(app.song, &inf);
    for (i = 0; i < strlen(inf.sections); i++) md_song_section_clear(app.song, inf.sections[i]);
    app_unlock();
    snprintf(app.file, sizeof app.file, "%s", name);
    if ((k = save_song(m2, sizeof m2, 1))) { snprintf(app.file, sizeof app.file, "%s", was); snprintf(msg, n, "%s", m2); return 1; }
    scr_song_switched();
    app_song_name(name, m2, sizeof m2);
    snprintf(msg, n, "%s: a new song line, with the same pads and catches", m2);
    app_log("songs: new song %s (the last one stays in %s)", name, was);
    return 0;
}
/* Build 6.4: a song taken off the list goes into the Deleted folder in the home folder (not removed: it can be put
   back by moving it out again). Never the song that's open; the other songs keep their numbers. */
int app_song_delete(const char *file, char *msg, size_t n)
{
    char dir[1024], from[1100], to[1300], nm[96];
    struct stat sb;
    int k;
    if (!file || !*file || strchr(file, '/')) { snprintf(msg, n, "No such song"); return 1; }
    if (!strcmp(file, app.file)) { snprintf(msg, n, "That's the song you're in: open another first"); return 1; }
    snprintf(from, sizeof from, "%s/%s", g_home, file);
    if (stat(from, &sb) || !S_ISREG(sb.st_mode)) { snprintf(msg, n, "It isn't there any more"); return 1; }
    snprintf(dir, sizeof dir, "%s/Deleted", g_home);
    if (mkdir(dir, 0755) && errno != EEXIST) { snprintf(msg, n, "Couldn't make the Deleted folder"); app_log("songs: mkdir %s: %s", dir, strerror(errno)); return 1; }
    snprintf(to, sizeof to, "%s/%s", dir, file);
    for (k = 2; !stat(to, &sb) && k < 1000; k++) {   /* one deleted before with this name: keep both */
        size_t fl = strlen(file);
        snprintf(to, sizeof to, "%s/%.*s (%d).json", dir, (int)(fl > 5 ? fl - 5 : fl), file, k);
    }
    if (rename(from, to)) { snprintf(msg, n, "Couldn't move it to Deleted"); app_log("songs: rename %s: %s", from, strerror(errno)); return 1; }
    sync();
    app_song_name(file, nm, sizeof nm);
    snprintf(msg, n, "%s moved to the Deleted folder", nm);
    app_log("songs: %s moved to %s", from, to);
    return 0;
}
int app_song_open(const char *file, char *msg, size_t n)
{
    char path[1024], err[160], nm[96];
    size_t len = 0;
    char *text;
    MdSong *sg, *old;
    MdPlayer *np = NULL;
    MdSongInfo inf;
    if (!strcmp(file, app.file)) { snprintf(msg, n, "That's the song you're in"); return 1; }
    if (app.song && save_song(msg, n, 0)) return 1;
    snprintf(path, sizeof path, "%s/%s", g_home, file);
    if (!(text = read_file(path, &len))) { snprintf(msg, n, "Couldn't read %s", file); return 1; }
    if (!(sg = md_song_load(text, len, err, sizeof err))) { snprintf(msg, n, "Couldn't open it: %s", err); free(text); return 1; }
    scr_song_leaving();
    if (live_engine() && !(np = md_player_new(live_engine(), sg, 1u))) { md_song_free(sg); free(text); snprintf(msg, n, "Couldn't open it (out of memory?)"); return 1; }
    app_lock();
    if (app.player) md_player_free(app.player);
    app.player = np;
    old = app.song; app.song = sg;
    app_unlock();
    if (old) md_song_free(old);
    free(g_text);
    g_text = text; g_text_len = len; g_text_t = g_load_t = now_s();
    snprintf(app.file, sizeof app.file, "%s", file);
    md_song_info(sg, &inf);
    app.bpm = inf.bpm;
    output_apply(1);
    gm_kick();   /* its sampled sounds */
    scr_song_switched();
    app_song_name(file, nm, sizeof nm);
    snprintf(msg, n, "%s: %.0f bpm, %d catches, song line %s", nm, inf.bpm, inf.clips, inf.order[0] ? inf.order : "empty");
    app_log("songs: opened %s (%.0f bpm, %d catches, song %s)", file, inf.bpm, inf.clips, inf.order[0] ? inf.order : "(empty)");
    return 0;
}

/* ------------------------------------------------------------------ live sound */

typedef struct {
    MdEngine *e;
    int freq, frames;
    float buf[2 * 512];
    volatile double win_busy, win_audio, win_peak, load_avg;
    volatile double win_cpu, win_cpu_peak;   /* the sound's own work (its thread's CPU time), apart from waiting for the chip */
    volatile int prio_tried; char prio_msg[120];
    volatile int gaps, callbacks;
    volatile double heard_t, heard_wall;   /* the engine time heard at a moment (now_s) */
    Uint64 last;
} Live;
static Live g_live;
/* the song recorded to a file (Master on Song, like a BR-80's bounce): the mix as made, before the speaker shaping and
   the Media track, goes into a ring here on the sound thread, and the screen's thread writes it to a WAV file */
#define BRING (1u << 17)                 /* frames: 4 seconds at 32 kHz */
static struct { int16_t ring[2 * BRING]; volatile unsigned w, r; volatile int on, lost; FILE *f; unsigned long frames; char path[1100]; uint32_t fx0; } BO;
static void bounce_take(const float *buf, int n)   /* on the sound thread */
{
    unsigned w = BO.w, r = BO.r;
    int i;
    if (!BO.on) return;
    if (BRING - (w - r) < (unsigned)n) { BO.lost = 1; return; }
    for (i = 0; i < 2 * n; i++) {   /* a soft ceiling from -1 dB, so the file never clips (as md_output does for the sound out) */
        float y = buf[i], ay = fabsf(y), x;
        if (ay > 0.891f) y = (y < 0 ? -1.0f : 1.0f) * (0.891f + 0.1f * tanhf((ay - 0.891f) / 0.1f));
        x = y * 32767.0f;
        BO.ring[(2 * w + (unsigned)i) % (2 * BRING)] = (int16_t)(x > 32767 ? 32767 : x < -32768 ? -32768 : x);
    }
    BO.w = w + (unsigned)n;
}
static MdEngine *live_engine(void) { return g_live.e; }
static void output_apply(int force);
static SDL_AudioDeviceID g_dev;

static void SDLCALL audio_cb(void *ud, Uint8 *stream, int len)
{
    Live *a = (Live *)ud;
    Uint64 t0 = SDL_GetPerformanceCounter();
    double c0 = cpu_s();
    Sint16 *out = (Sint16 *)stream;
    int frames = len / 4, done = 0;
    if (!a->prio_tried) {   /* the sound goes first: real-time if the system lets us, else a high ordinary priority */
        struct sched_param sp;
        int r;
        a->prio_tried = 1;
        memset(&sp, 0, sizeof sp);
        sp.sched_priority = 20;
        if ((r = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp)) == 0) snprintf(a->prio_msg, sizeof a->prio_msg, "real-time (first in line, priority 20)");
        else if (setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), -10) == 0) snprintf(a->prio_msg, sizeof a->prio_msg, "niceness -10 (real-time refused: %s)", strerror(r));
        else snprintf(a->prio_msg, sizeof a->prio_msg, "normal (real-time refused: %s; niceness -10 refused: %s)", strerror(r), strerror(errno));
    }
    if (a->last && a->callbacks > a->freq / frames) {
        double gap = (double)(t0 - a->last) / g_pf;
        if (gap > 1.8 * frames / a->freq) a->gaps++;
    }
    a->last = t0;
    /* what's heard now started being made a buffer ago: this buffer plays after the one playing now */
    a->heard_t = md_time(a->e) - (double)frames / a->freq; a->heard_wall = (double)t0 / g_pf;
    while (done < frames) {
        int n = frames - done > 512 ? 512 : frames - done;
        if (app.player) md_player_run(app.player, md_time(a->e) + (double)n / a->freq + 0.25);
        md_render(a->e, a->buf, n);
        bounce_take(a->buf, n);   /* the song being recorded to a file */
        media_mix(a->buf, n);   /* the Media screen's track: one more channel, decoded on its own thread */
        md_output(a->e, a->buf, (int16_t *)out + 2 * done, n);   /* the last stage: speaker shaping, soft ceiling, dither */
        done += n;
    }
    {
        double busy = (double)(SDL_GetPerformanceCounter() - t0) / g_pf, load = busy * a->freq / frames;
        double cpu = cpu_s() - c0, cl = cpu * a->freq / frames;
        a->win_busy += busy; a->win_audio += (double)frames / a->freq;
        if (load > a->win_peak) a->win_peak = load;
        a->win_cpu += cpu;
        if (cl > a->win_cpu_peak) a->win_cpu_peak = cl;
        a->load_avg = a->load_avg * 0.9 + load * 0.1;
        a->callbacks++;
    }
}

static void wav_header(FILE *f, unsigned long frames, int rate)
{
    unsigned long data = frames * 4;
    unsigned char h[44];
    memcpy(h, "RIFF", 4); h[4] = (unsigned char)((data + 36) & 255); h[5] = (unsigned char)((data + 36) >> 8 & 255); h[6] = (unsigned char)((data + 36) >> 16 & 255); h[7] = (unsigned char)((data + 36) >> 24 & 255);
    memcpy(h + 8, "WAVEfmt ", 8);
    h[16] = 16; h[17] = h[18] = h[19] = 0; h[20] = 1; h[21] = 0; h[22] = 2; h[23] = 0;
    h[24] = (unsigned char)(rate & 255); h[25] = (unsigned char)(rate >> 8 & 255); h[26] = (unsigned char)(rate >> 16 & 255); h[27] = 0;
    h[28] = (unsigned char)(rate * 4 & 255); h[29] = (unsigned char)(rate * 4 >> 8 & 255); h[30] = (unsigned char)(rate * 4 >> 16 & 255); h[31] = 0;
    h[32] = 4; h[33] = 0; h[34] = 16; h[35] = 0;
    memcpy(h + 36, "data", 4); h[40] = (unsigned char)(data & 255); h[41] = (unsigned char)(data >> 8 & 255); h[42] = (unsigned char)(data >> 16 & 255); h[43] = (unsigned char)(data >> 24 & 255);
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, 44, f);
    fseek(f, 0, SEEK_END);
}
int app_bounce_start(const char *name, char *msg, size_t n)
{
    char dir[1024], stamp[32];
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    if (BO.f) { snprintf(msg, n, "Already recording to a file"); return 1; }
    if (!g_dev || !g_live.e) { snprintf(msg, n, "No sound"); return 1; }
    snprintf(dir, sizeof dir, "%s/Music", g_home);
    mkdir(dir, 0755);
    if (tm) strftime(stamp, sizeof stamp, "%Y-%m-%d %H.%M.%S", tm);   /* (seconds too: no copy written over) */ else snprintf(stamp, sizeof stamp, "now");
    snprintf(BO.path, sizeof BO.path, "%s/%s %s.wav", dir, name, stamp);
    if (!(BO.f = fopen(BO.path, "wb"))) { snprintf(msg, n, "Couldn't make the file (card full?)"); app_log("bounce: couldn't open %s: %s", BO.path, strerror(errno)); return 1; }
    wav_header(BO.f, 0, g_live.freq);
    BO.frames = 0; BO.lost = 0;
    app_lock(); BO.r = BO.w = 0; BO.on = 1; { MdStats st; md_stats(g_live.e, &st); BO.fx0 = st.fx_skipped; } app_unlock();
    snprintf(msg, n, "Recording the song to a file");
    app_log("bounce: recording to %s", BO.path);
    return 0;
}
void app_bounce_poll(void)   /* the screen's thread: what's in the ring, into the file */
{
    unsigned w, r;
    if (!BO.f) return;
    w = BO.w; r = BO.r;
    while (r != w) {
        unsigned at = r % BRING, k = w - r;
        if (k > BRING - at) k = BRING - at;
        if (fwrite(&BO.ring[2 * at], 4, k, BO.f) != k) BO.lost = 2;
        r += k; BO.frames += k;
    }
    BO.r = r;
}
int app_bouncing(double *secs) { if (secs) *secs = BO.f && g_live.freq ? (double)BO.frames / g_live.freq : 0; return BO.f != NULL; }
int app_bounce_stop(char *msg, size_t n)
{
    const char *nm;
    double secs;
    uint32_t dry = 0;
    if (!BO.f) { snprintf(msg, n, "Not recording to a file"); return 1; }
    app_lock(); BO.on = 0; { MdStats st; md_stats(g_live.e, &st); dry = st.fx_skipped - BO.fx0; } app_unlock();
    app_bounce_poll();
    secs = g_live.freq ? (double)BO.frames / g_live.freq : 0;
    wav_header(BO.f, BO.frames, g_live.freq);
    if (fflush(BO.f) || fsync(fileno(BO.f)) || BO.lost == 2) BO.lost = 2;
    fclose(BO.f); BO.f = NULL;
    nm = strrchr(BO.path, '/');
    if (BO.lost == 2) snprintf(msg, n, "The file couldn't all be written (card full?)");
    else if (BO.lost) snprintf(msg, n, "%d:%02d saved as Music/%.80s (a gap: the card was slow)", (int)secs / 60, (int)secs % 60, nm ? nm + 1 : BO.path);
    else if (dry) snprintf(msg, n, "%d:%02d saved as Music/%.80s (effects past %d at once played dry)", (int)secs / 60, (int)secs % 60, nm ? nm + 1 : BO.path, MD_FX_LIVE_LIMIT);
    else snprintf(msg, n, "%d:%02d saved as Music/%.80s", (int)secs / 60, (int)secs % 60, nm ? nm + 1 : BO.path);
    app_log("bounce: %.1f s to %s%s; effects past the live limit: %lu slot-blocks", secs, BO.path,
            BO.lost == 2 ? " (write failed)" : BO.lost ? " (the ring overflowed once)" : "", (unsigned long)dry);
    sync();
    return BO.lost == 2;
}

void app_lock(void) { if (g_dev) SDL_LockAudioDevice(g_dev); }
void app_unlock(void) { if (g_dev) SDL_UnlockAudioDevice(g_dev); }

double app_heard_step(const MdPlayerState *ps)
{
    double heard, sl = 60.0 / (app.bpm > 0 ? app.bpm : 120) / 4, h;
    if (!g_dev || !ps->running) return ps->step;
    heard = g_live.heard_t + (now_s() - g_live.heard_wall);
    if (heard > md_time(g_live.e)) heard = md_time(g_live.e);
    h = ps->step - (ps->next_time - heard) / sl;
    return h < 0 ? 0 : h;
}

/* The effects on a catch's parts (Lite's, saved as hhFx): their memory taken once, here, and the live limit, past which
   the extra effects play dry so the sound never breaks. A song recorded to a file (Master) is the live mix, so it has
   the same limit; the bounce says how many effects were left out. */
static void fx_on(MdEngine *e)
{
    if (md_fx_reserve(e)) { app_log("effects: no memory for them, so the parts play dry"); return; }
    md_fx_limit(e, MD_FX_LIVE_LIMIT);
    app_log("effects: ready, %d live at most", MD_FX_LIVE_LIMIT);
}

static void live_open(void)
{
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = APP_RATE; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 2048;
    want.callback = audio_cb; want.userdata = &g_live;
    g_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE | SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
    if (!g_dev) { app_log("sound: could not open: %s", SDL_GetError()); return; }
    g_live.freq = have.freq; g_live.frames = have.samples;
    g_live.e = md_create(have.freq, 64, 12345u);
    if (!g_live.e || (app.song && !(app.player = md_player_new(g_live.e, app.song, 1u)))) { app_log("sound: could not start the engine"); SDL_CloseAudioDevice(g_dev); g_dev = 0; return; }
    if (media_init(have.freq, have.samples)) app_log("media: could not start its decoder");
    md_set_pad_volume(g_live.e, app.pad_vol);
    fx_on(g_live.e);
    output_apply(1);   /* the handheld's own sound, for the headphones or the speaker */
    app.rate = have.freq; app.buffer = have.samples; app.voices = 64;
    app_log("sound: %d Hz, buffer %d frames, 64 voices, SDL sound driver %s", have.freq, have.samples,
            SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "?");
    SDL_PauseAudioDevice(g_dev, 0);
}

/* ------------------------------------------------------------------ settings (md-handheld.cfg in the home folder) */

static const int SLIDE_MS[6] = { 0, 100, 150, 200, 300, 500 };
static const char *SIZE_NAME[3] = { "small", "medium", "large" };
int app_slide_ms(int i) { return SLIDE_MS[(i % 6 + 6) % 6]; }

static void cfg_load(void)
{
    char path[1024], line[128];
    FILE *f;
    app.style = 1; app.size = 2; app.slide_i = 3; app.pad_vol = 1;   /* smooth large text: Terry, test 3 */
    app.out_mode = 0; app.jack = -1;
    snprintf(path, sizeof path, "%s/md-handheld.cfg", g_home);
    if (!(f = fopen(path, "r"))) return;
    while (fgets(line, sizeof line, f)) {
        int v; float x;
        if (sscanf(line, "text_style %d", &v) == 1) app.style = v & 1;
        else if (sscanf(line, "text_size %d", &v) == 1) app.size = v < 0 ? 0 : v > 2 ? 2 : v;
        else if (sscanf(line, "slides %d", &v) == 1) app.slide_i = v < 0 ? 0 : v > 5 ? 5 : v;
        else if (sscanf(line, "pads_volume %f", &x) == 1) app.pad_vol = x < 0 ? 0 : x > 1.5f ? 1.5f : x;
        else if (sscanf(line, "sound_out %d", &v) == 1) app.out_mode = v < 0 || v > 2 ? 0 : v;
    }
    fclose(f);
}
static void cfg_save(void)
{
    char path[1024];
    FILE *f;
    snprintf(path, sizeof path, "%s/md-handheld.cfg", g_home);
    if (!(f = fopen(path, "w"))) return;
    fprintf(f, "# Music Director handheld settings\ntext_style %d\ntext_size %d\nslides %d\npads_volume %.2f\nsound_out %d\n",
            app.style, app.size, app.slide_i, app.pad_vol, app.out_mode);
    fclose(f);
}

int app_battery(void)
{
    static const char *paths[] = { "/sys/class/power_supply/battery/capacity", "/sys/class/power_supply/jz-battery/capacity", "/sys/class/power_supply/BAT0/capacity" };
    unsigned i;
    for (i = 0; i < sizeof paths / sizeof paths[0]; i++) {
        FILE *f = fopen(paths[i], "r");
        int v;
        if (!f) continue;
        if (fscanf(f, "%d", &v) != 1) v = -1;
        fclose(f);
        if (v >= 0) return v;
    }
    return -1;
}
double app_free_gb(void)
{
    struct statvfs s;
    if (statvfs(g_home, &s)) return -1;
    return (double)s.f_bavail * (double)s.f_frsize / 1e9;
}

/* ------------------------------------------------------------------ the app's state */

/* The screen picker (Terry's sketch, 10 December): where each screen sits, as a D-pad direction */
static const int PICK_DX[S_COUNT] = { 0, -1, 0, 1, 1, -1, -1, 1, 0 };   /* pads, band, catches, song, compose, drums, settings, media; */
static const int PICK_DY[S_COUNT] = { -1, 0, 1, -1, 0, -1, 1, 1, 0 };   /* Chords has no direction (X in the picker) */
static int pick_at(int dx, int dy) { int i; for (i = 0; i < S_COUNT; i++) if (PICK_DX[i] == dx && PICK_DY[i] == dy) return i; return -1; }

static struct {
    int cur, from, prev, dx, dy;   /* the screen, the slide to it (from which, from which direction), the screen before */
    double slide_t0;               /* -1: not sliding */
    int menu, menu_sel;
    int pick, pick_sel; double pick_t0;
    int held[4];                   /* the D-pad's directions held down */
    int load_shown; double load_t;
    int quit, nice, prio_logged;
} A;

/* ------------------------------------------------------------------ SDL and the layers */

static SDL_Window *g_win;
static SDL_Renderer *g_ren;
static SDL_Texture *g_ltop, *g_lscr[S_COUNT], *g_lpop;
/* Each layer has two pictures: the one last sent, and the next, drawn whole and then compared row by row */
static uint32_t g_fb[W * H], g_btop[2][W * H], g_bscr[2][S_COUNT][W * H], g_bpop[2][W * H];
static int g_itop, g_iscr[S_COUNT], g_ipop;
static int g_vtop, g_vscr[S_COUNT], g_vpop;      /* 0: the layer's texture is new, send it whole */
static long g_ktop = -1, g_kscr[S_COUNT], g_kpop = -1;
static Uint32 g_native = SDL_PIXELFORMAT_ARGB8888;
static int g_pop_empty = 1;

/* The panel is 320 x 480 with tall pixels, so the 320 x 240 picture is stretched to the whole output */
static int g_ow = W, g_oh = H;
static void fit_output(void)
{
    SDL_GetRendererOutputSize(g_ren, &g_ow, &g_oh);
    SDL_RenderSetScale(g_ren, (float)g_ow / W, (float)g_oh / H);
}

/* the measures since the last log line (CPU seconds of the drawing thread) */
static struct { double t0, c0, draw, up; int frames; int gaps0; long rows; } M;
static void measure_start(void)
{
    M.t0 = now_s(); M.c0 = cpu_s(); M.draw = M.up = 0; M.frames = 0; M.rows = 0;
    if (g_dev) { SDL_LockAudioDevice(g_dev); g_live.win_busy = g_live.win_audio = g_live.win_peak = g_live.win_cpu = g_live.win_cpu_peak = 0; SDL_UnlockAudioDevice(g_dev); }
    M.gaps0 = g_live.gaps;
}

static void keys_reset(void)
{
    int i;
    g_ktop = g_kpop = -2;
    for (i = 0; i < S_COUNT; i++) g_kscr[i] = -2;
}

static void set_nice(int n)
{
    long tid = syscall(SYS_gettid);
    errno = 0;
    if (setpriority(PRIO_PROCESS, (id_t)tid, n) != 0) app_log("priority: could not set the drawing thread's niceness to %d (%s)", n, strerror(errno));
    A.nice = getpriority(PRIO_PROCESS, (id_t)tid);
}

/* ---- the settings the screens change ---- */

void app_set_text(int style, int size)
{
    app.style = style & 1; app.size = size < 0 ? 0 : size > 2 ? 2 : size;
    scr_theme(app.style, app.size);
    keys_reset();
    cfg_save();
    app_log("text: %s, %s", app.style ? "smooth" : "pixel", SIZE_NAME[app.size]);
}
void app_set_slides(int i) { app.slide_i = (i % 6 + 6) % 6; cfg_save(); }
void app_set_pad_volume(float v)
{
    app.pad_vol = v;
    if (g_live.e) { app_lock(); md_set_pad_volume(g_live.e, v); app_unlock(); }
    cfg_save();
}
void app_quit(void) { A.quit = 1; }

/* ---- where the sound goes: the headphones or the built-in speaker ---- */

/* The headphone socket: the sound card's jack shows up as an input device ("... Headphones") whose
   SW_HEADPHONE_INSERT switch is on while a plug is in. -1 when there's no such device (a PC). */
static int g_jack_fd = -2;
static int jack_read(void)
{
#if defined(__linux__) && defined(EVIOCGSW)
    if (g_jack_fd == -2) {
        int i;
        g_jack_fd = -1;
        for (i = 0; i < 16 && g_jack_fd < 0; i++) {
            char path[32], name[128] = "";
            unsigned long sw = 0;
            int fd;
            snprintf(path, sizeof path, "/dev/input/event%d", i);
            if ((fd = open(path, O_RDONLY | O_NONBLOCK)) < 0) continue;
            if (ioctl(fd, EVIOCGNAME(sizeof name - 1), name) >= 0 && strstr(name, "Headphone") &&
                ioctl(fd, EVIOCGSW(sizeof sw), &sw) >= 0) { g_jack_fd = fd; app_log("sound out: the headphone socket is %s (%s)", path, name); }
            else close(fd);
        }
        if (g_jack_fd < 0) app_log("sound out: no headphone socket found: headphones assumed");
    }
    if (g_jack_fd >= 0) {
        unsigned long sw = 0;
        if (ioctl(g_jack_fd, EVIOCGSW(sizeof sw), &sw) >= 0) return (sw >> SW_HEADPHONE_INSERT) & 1;
    }
#endif
    return -1;
}
/* Look again (Settings and the main loop call it about once a second) and shape the sound for what's in use */
static void output_apply(int force)
{
    int jack = jack_read(), spk = app.out_mode == 2 || (app.out_mode == 0 && jack == 0);
    if (!force && spk == app.out_spk && jack == app.jack) return;
    app.jack = jack;
    if (spk != app.out_spk || force) {
        app.out_spk = spk;
        if (g_live.e) { app_lock(); md_set_output(g_live.e, 1, spk); app_unlock(); }
        app_log("sound out: %s (%s)", spk ? "the speaker" : "headphones", app.out_mode == 0 ? (jack < 0 ? "found by itself: can't tell, headphones" : "found by itself") : "chosen in Settings");
    }
}
void app_set_output(int mode)
{
    app.out_mode = (mode % 3 + 3) % 3;
    output_apply(1);
    cfg_save();
}

/* ---- the Select menu ---- */

enum { MENU_PART, MENU_CHORDS, MENU_SAVE, MENU_SLEEP, MENU_QUIT, MENU_CLOSE };
static int menu_items(int *it)
{
    int n = 0;
    if (A.cur == S_COMPOSE && !scr_comp_editing()) it[n++] = MENU_PART;
    if (A.cur == S_CHORDS) it[n++] = MENU_CHORDS;
    it[n++] = MENU_SAVE; it[n++] = MENU_SLEEP; it[n++] = MENU_QUIT; it[n++] = MENU_CLOSE;
    return n;
}
static void draw_menu(UiCanvas *c)
{
    Row r[5];
    char v[5][48];
    int it[5], n = menu_items(it), i, w = 250 + 25 * app.size, h, x, y;
    unsigned ch = app.song ? md_song_changes(app.song) : 0;
    memset(r, 0, sizeof r);
    for (i = 0; i < n; i++) {
        r[i].lvl = -1; v[i][0] = 0;
        if (it[i] == MENU_PART) { snprintf(v[i], 48, "%s " UI_LEFT UI_RIGHT, scr_part_name(scr_comp_part())); r[i].l = "Part"; r[i].v = v[i]; }
        else if (it[i] == MENU_CHORDS) { r[i].l = "Chord settings"; r[i].v = "key, sound, play mode"; }
        else if (it[i] == MENU_SAVE) { snprintf(v[i], 48, ch ? "%u new" : "nothing new", ch); r[i].l = "Save changes"; r[i].v = v[i]; }
        else if (it[i] == MENU_SLEEP) { r[i].l = "Sleep"; r[i].v = "Power wakes it"; }
        else if (it[i] == MENU_QUIT) { r[i].l = "Quit"; r[i].v = ch ? "saves first" : NULL; }
        else r[i].l = "Close this menu";
    }
    h = scr_box_title_h() + n * scr_row_h() + 8;
    if (w > 312) w = 312;
    x = (W - w) / 2; y = (H - h) / 2;
    scr_box(c, x, y, w, h, "Menu");
    scr_rows(c, r, n, A.menu_sel, x + 5, y + scr_box_title_h() + 1, w - 12, h - scr_box_title_h() - 4);
}

/* The screen picker: the eight screens around the middle, each where its D-pad direction points */
static void draw_picker(UiCanvas *c)
{
    int i, f = F_B13B, cw = 0, ch = 26, gx = 8, gy = 18, cx = W / 2, cy = H / 2;
    for (i = 0; i < S_COUNT; i++) { int w = ui_text_w(f, scr_title(i)); if (w > cw) cw = w; }
    cw += 20;
    if (3 * cw + 2 * gx > W - 8) cw = (W - 8 - 2 * gx) / 3;
    ui_fill(c, 0, 0, W, H, 0xD0140E0Cu);
    for (i = 0; i < S_COUNT; i++) {
        if (i == S_CHORDS) continue;   /* (X, below) */
        {
        int x = cx - cw / 2 + PICK_DX[i] * (cw + gx), y = cy - ch / 2 + PICK_DY[i] * (ch + gy), sel = i == A.pick_sel;
        int tw = ui_text_w(f, scr_title(i)), mock = scr_is_mockup(i);
        ui_round(c, x, y, cw, ch, 3, C_EDGE);
        ui_round(c, x + 1, y + 1, cw - 2, ch - 2, 2, sel ? C_MAROON : i == A.cur ? C_ACTIVE : C_PANEL);
        ui_text_fit(c, x + (cw - (tw < cw - 8 ? tw : cw - 8)) / 2, y + (ch - ui_lh(f)) / 2, cw - 8, f, sel ? C_CREAM : mock ? C_FAINT : C_CREAM, scr_title(i));
        if (i == A.cur) ui_fill(c, x + cw / 2 - 8, y + ch - 5, 16, 2, C_AMBER);   /* where you are */
        if (sel) ui_rframe(c, x, y, cw, ch, 2, C_CREAM);
        }
    }
    {   /* the hint line under the tiles: X jumps to Chords (Build 5.9) */
        const char *w = "Chords";
        int tw = 6 + 11 + 5 + ui_text_w(F_B10B, w) + 8, x = cx - tw / 2, y = cy + ch / 2 + ch + gy + 10, bh = 17;
        ui_round(c, x, y, tw, bh, 3, C_EDGE);
        ui_round(c, x + 1, y + 1, tw - 2, bh - 2, 2, A.cur == S_CHORDS ? C_ACTIVE : C_PANEL);
        ui_round(c, x + 6, y + 3, 11, 11, 4, 0xFF0D0A09u);
        ui_text(c, x + 6 + (11 - ui_text_w(F_B8B, "X") + 1) / 2, y + 3 + (11 - ui_lh(F_B8B)) / 2, F_B8B, C_GOLD, "X");
        ui_text(c, x + 22, y + (bh - ui_lh(F_B10B)) / 2, F_B10B, C_CREAM, w);
        if (A.cur == S_CHORDS) ui_fill(c, x + tw / 2 - 8, y + bh - 3, 16, 2, C_AMBER);   /* where you are */
    }
    {
        const char *l1 = A.pick_sel >= 0 ? "Let go of L1" : "Hold a direction", *l2 = A.pick_sel >= 0 ? "B: stay here" : "then let go of L1";
        ui_text(c, cx - ui_text_w(F_B10B, l1) / 2, cy - ui_lh(F_B10B), F_B10B, C_CREAM, l1);
        ui_text(c, cx - ui_text_w(F_B10S, l2) / 2, cy + 1, F_B10S, C_DIM, l2);
    }
}

static void draw_top_layer(UiCanvas *c, double t)   /* everything over the screens, on screen coordinates */
{
    int oy = c->oy;
    c->oy = oy + scr_top_h();
    scr_draw_popups(c, A.cur, t);
    c->oy = oy;
    if (A.pick) draw_picker(c);
    if (A.menu) draw_menu(c);
}
static long top_layer_key(double t)
{
    return scr_ver * 31L + (scr_toast_on(t) ? 7 : 0) + A.menu * 3 + A.menu_sel * 1009L + A.pick * 5003L + (A.pick_sel + 2) * 65537L + A.cur * 257L
           + (app.song ? (long)md_song_changes(app.song) * 7919L : 0);
}
static int top_layer_used(double t) { return scr_popup_open() || scr_toast_on(t) || A.pick || A.menu; }

/* ---- the slide: the new screen comes in from the direction it sits in the picker ---- */

static int slide_off(double t, int *ox, int *oy)
{
    double p, e;
    int sh = H - scr_top_h();
    *ox = *oy = 0;
    if (A.slide_t0 < 0) return 0;
    p = (t - A.slide_t0) * 1000.0 / SLIDE_MS[app.slide_i];
    if (p >= 1 || SLIDE_MS[app.slide_i] == 0) { A.slide_t0 = -1; return 0; }
    e = 1 - (1 - p) * (1 - p) * (1 - p);
    *ox = -A.dx * (int)(e * W + 0.5);
    *oy = -A.dy * (int)(e * sh + 0.5);
    return 1;
}

static void go(int to, double t)
{
    if (to == A.cur) return;
    if (A.cur == S_MEDIA) scr_media_leaving();
    A.prev = A.cur;
    A.from = A.cur; A.cur = to;
    A.dx = PICK_DX[to]; A.dy = PICK_DY[to];
    if (!A.dx && !A.dy) A.dy = -1;   /* Chords comes down from above, as X sits on top of the face buttons */
    A.slide_t0 = SLIDE_MS[app.slide_i] ? t : -1;
    scr_close_popup();
    scr_arrived(A.from, to);
}

/* ---- drawing in software (pictures for checking on a PC) ---- */

static void draw_soft(uint32_t *fb, double t, int load)
{
    UiCanvas c;
    int top = scr_top_h();
    ui_canvas(&c, fb, W, H, W);
    scr_draw_top(&c, A.cur, load);
    c.cy0 = top;
    c.oy = top; scr_draw(&c, A.cur, t);
    ui_noclip(&c);
    c.ox = c.oy = 0;
    draw_top_layer(&c, t);
}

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
        snprintf(path, sizeof path, "%s/frame-%03d.ppm", g_frames_dir, g_frames_n++);
        if ((f = fopen(path, "wb")) != NULL) {
            fprintf(f, "P6 %d %d 255\n", g_ow, g_oh);
            for (k = 0; k < g_ow * g_oh; k++) { unsigned char c[3] = { (unsigned char)(px[k] >> 16), (unsigned char)(px[k] >> 8), (unsigned char)px[k] }; fwrite(c, 1, 3, f); }
            fclose(f);
        }
    }
    free(px);
}

/* Send a layer's new picture nb to its texture; ob is the one sent last time. Only runs of rows that changed (runs
   closer than 8 rows are joined, as each send has a cost of its own). */
static void send_layer(SDL_Texture *tx, const uint32_t *nb, const uint32_t *ob, int h, int *valid)
{
    int y = 0;
    if (!*valid) {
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

static int make_textures(void)
{
    int i;
    g_ltop = SDL_CreateTexture(g_ren, g_native, SDL_TEXTUREACCESS_STREAMING, W, H);
    g_lpop = SDL_CreateTexture(g_ren, g_native, SDL_TEXTUREACCESS_STREAMING, W, H);
    for (i = 0; i < S_COUNT; i++) g_lscr[i] = SDL_CreateTexture(g_ren, g_native, SDL_TEXTUREACCESS_STREAMING, W, H);
    if (!g_ltop || !g_lpop) { app_log("textures failed: %s", SDL_GetError()); return 1; }
    SDL_SetTextureBlendMode(g_lpop, SDL_BLENDMODE_BLEND);
    ui_bgr = g_native == SDL_PIXELFORMAT_ABGR8888;
    keys_reset();
    return 0;
}

/* ---- one frame; returns 1 if it presented one ---- */

static int frame(double t)
{
    int load = A.load_shown, ox, oy, sliding = slide_off(t, &ox, &oy), changed = 0, i;
    double c0, c1;
    long k;
    UiCanvas c;
    static double out_t;
    if (t - out_t > 1.0) { out_t = t; output_apply(0); }   /* headphones plugged in or out */
    scr_poll(t);
    k = load * 7L + A.cur * 1009L + scr_top_key() * 100003L;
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
    if (!changed && !sliding) return 0;
    {
        int top = scr_top_h(), sh = H - top;
        SDL_Rect st = { 0, 0, W, top }, ss = { 0, 0, W, sh }, d, full = { 0, 0, W, H };
        SDL_RenderClear(g_ren);
        d.w = W; d.h = sh;
        if (sliding) {
            d.x = ox; d.y = top + oy; SDL_RenderCopy(g_ren, g_lscr[A.from], &ss, &d);
            d.x = ox + A.dx * W; d.y = top + oy + A.dy * sh; SDL_RenderCopy(g_ren, g_lscr[A.cur], &ss, &d);
        } else { d.x = 0; d.y = top; SDL_RenderCopy(g_ren, g_lscr[A.cur], &ss, &d); }
        SDL_RenderCopy(g_ren, g_ltop, &st, &st);   /* the top bar last: screens sliding up pass under it */
        if (!g_pop_empty) SDL_RenderCopy(g_ren, g_lpop, NULL, &full);
        save_frame();
        SDL_RenderPresent(g_ren);
        M.frames++;
    }
    return 1;
}

/* ---- a video: the whole screen, from the decoder's frames (Phase 4) ---- */

static SDL_Texture *g_vid;
static int g_vid_w, g_vid_h, g_vid_new, g_vid_was;
static long g_kosd = -2;

static MediaState g_vst;   /* the video's last state, for the log when it ends */
static int video_frame(double t)
{
    const MediaFrame *f = media_frame_due();
    long k = scr_video_osd_key(t);
    media_state(&g_vst);
    if (f) {
        if (!g_vid || f->w != g_vid_w || f->h != g_vid_h) {
            if (g_vid) SDL_DestroyTexture(g_vid);
            g_vid = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING, f->w, f->h);
            g_vid_w = f->w; g_vid_h = f->h;
            if (!g_vid) app_log("video: no texture: %s", SDL_GetError());
            else app_log("video: %d x %d", f->w, f->h);
        }
        if (g_vid) { SDL_Rect r = { 0, 0, f->w, f->h }; SDL_UpdateYUVTexture(g_vid, &r, f->y, f->ypitch, f->cb, f->cpitch, f->cr, f->cpitch); }
        media_frame_done();
        g_vid_new = 1;
    }
    if (k != g_kosd) {   /* its bar, and any message, on the layer over the screens */
        UiCanvas c;
        g_pop_empty = k == -1 && !top_layer_used(t);
        memset(g_bpop[g_ipop ^ 1], 0, sizeof g_bpop[0]);
        if (!g_pop_empty) {
            ui_canvas(&c, g_bpop[g_ipop ^ 1], W, H, W);
            if (k != -1) scr_draw_video_osd(&c, t);
            draw_top_layer(&c, t);
        }
        send_layer(g_lpop, g_bpop[g_ipop ^ 1], g_bpop[g_ipop], H, &g_vpop);
        g_ipop ^= 1;
        g_kosd = k; g_kpop = -3;   /* the screens' own layer is drawn again afterwards */
        g_vid_new = 1;
    }
    if (!g_vid_new) return 0;
    g_vid_new = 0;
    SDL_RenderClear(g_ren);
    if (g_vid && g_vid_w > 0 && g_vid_h > 0) {   /* as big as fits, keeping its shape */
        SDL_Rect d;
        double sc = (double)W / g_vid_w < (double)H / g_vid_h ? (double)W / g_vid_w : (double)H / g_vid_h;
        d.w = (int)(g_vid_w * sc + 0.5); d.h = (int)(g_vid_h * sc + 0.5); d.x = (W - d.w) / 2; d.y = (H - d.h) / 2;
        SDL_RenderCopy(g_ren, g_vid, NULL, &d);
    }
    if (!g_pop_empty) { SDL_Rect full = { 0, 0, W, H }; SDL_RenderCopy(g_ren, g_lpop, NULL, &full); }
    save_frame();
    SDL_RenderPresent(g_ren);
    M.frames++;
    return 1;
}

/* the screens come back after a video: draw them all again */
static void video_over(void)
{
    int i;
    app_log("video: stopped at %.0f s; %d pictures shown, %d skipped (the drawing fell behind); decoder %.0f%% of the chip; sound ran dry %d times",
            g_vst.pos, g_vst.shown, g_vst.skipped, 100 * g_vst.cpu, g_vst.underruns);
    g_ktop = -5; g_kpop = -5; g_kosd = -2;
    for (i = 0; i < S_COUNT; i++) g_kscr[i] = -5;
    g_vtop = g_vpop = 0;
    for (i = 0; i < S_COUNT; i++) g_vscr[i] = 0;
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

static void power_sleep(double t);
static void menu_press(int b, double t)
{
    int it[5], n = menu_items(it), d = b == B_RIGHT ? 1 : -1;
    char m[160];
    if (b == B_B || b == B_SELECT) { A.menu = 0; return; }
    if (b == B_UP) { A.menu_sel = (A.menu_sel + n - 1) % n; return; }
    if (b == B_DOWN) { A.menu_sel = (A.menu_sel + 1) % n; return; }
    if (it[A.menu_sel] == MENU_PART && (b == B_LEFT || b == B_RIGHT)) { scr_comp_set_part(scr_comp_part() + d); return; }
    if (b != B_A) return;
    if (it[A.menu_sel] == MENU_CHORDS) { A.menu = 0; scr_chords_settings(); }
    else if (it[A.menu_sel] == MENU_SAVE) { app_save(m, sizeof m); A.menu = 0; scr_toast(m, t); }
    else if (it[A.menu_sel] == MENU_SLEEP) { A.menu = 0; power_sleep(t); }
    else if (it[A.menu_sel] == MENU_QUIT) A.quit = 1;
    else if (it[A.menu_sel] == MENU_CLOSE) A.menu = 0;
}

/* the picker: only presses choose (letting go of one half of a diagonal a moment before the other doesn't change it) */
static void pick_dir(void)
{
    int dx = A.held[3] - A.held[2], dy = A.held[1] - A.held[0], s;
    if (!dx && !dy) return;
    s = pick_at(dx, dy);
    if (s >= 0) A.pick_sel = s;
}

/* L2/R2 held on a knob turn it on and on (the app's own repeat: the system only repeats the D-pad here) */
static struct { int down; double t0, next; } RP[2];
static void repeat_tick(double t)
{
    int k;
    for (k = 0; k < 2; k++) {
        int b = k ? B_R2 : B_L2;
        if (!RP[k].down || t < RP[k].next) continue;
        if (A.menu || A.pick || scr_video_on() || scr_buttons_test() || !scr_repeat_ok(A.cur, b)) { RP[k].down = 0; continue; }
        scr_press(A.cur, b, t);
        RP[k].next = t + (t - RP[k].t0 < 1.2 ? 0.09 : 0.04);   /* quicker the longer it's held */
    }
}
static void press(int b, double t)
{
    if (b == B_L2 || b == B_R2) { int k = b == B_R2; RP[k].down = 1; RP[k].t0 = t; RP[k].next = t + 0.35; }
    if (scr_buttons_test()) { scr_press(A.cur, b, t); return; }   /* the button test gets every button */
    if (A.pick) {
        if (b <= B_RIGHT) pick_dir();
        else if (b == B_X) { A.pick = 0; go(S_CHORDS, t); }   /* X: straight to Chords */
        else if (b == B_B) A.pick = 0;
        return;
    }
    if (scr_video_on()) { scr_press(S_MEDIA, b, t); return; }   /* a video has the screen and every button */
    if (A.menu) { menu_press(b, t); return; }
    if (b == B_SELECT) { A.menu = 1; A.menu_sel = 0; return; }
    if (b == B_L1) { A.pick = 1; A.pick_sel = -1; A.pick_t0 = t; scr_close_popup(); return; }
    if (b == B_R1 && A.cur != S_COMPOSE && A.cur != S_BAND && A.cur != S_CHORDS) return;   /* Compose's options; Band's parts or its energy and strip; Chords' other four */
    scr_press(A.cur, b, t);
    if (scr_goto >= 0) { int to = scr_goto; scr_goto = -1; go(to, t); }   /* Pad sound's "Edit notes", and back */
}

static void release(int b, double t)
{
    if (b == B_L2 || b == B_R2) RP[b == B_R2].down = 0;
    if (scr_buttons_test()) { scr_release(A.cur, b, t); return; }
    if (A.cur == S_CHORDS && b != B_L1 && !scr_video_on()) scr_release(S_CHORDS, b, t);   /* a chord held stops when let go */
    if (A.cur == S_COMPOSE && b != B_L1 && (b == B_R2 || (!A.menu && !A.pick))) scr_release(S_COMPOSE, b, t);   /* a note held: its length; R2 always (delete) */
    if (b != B_L1 || !A.pick) return;
    A.pick = 0;
    if (A.pick_sel >= 0) go(A.pick_sel, t);
    else if (t - A.pick_t0 < 0.3) go(A.prev, t);   /* a quick tap: back to the last screen */
}

/* ------------------------------------------------------------------ the power button: sleep (Build 5.8) */

/* A tap of the power button on its own puts the handheld to sleep (suspend to memory: screen off, sound stopped, very
   little power) and the next press wakes it where it was. It saves first, in case the battery runs flat while asleep,
   and pauses the sound, so the music carries on from the same place.
   OpenDingux's power daemon (pwswd) grabs the buttons while Power is held (so Power + Up is the volume, not Up too):
   the app sees Power go down but never come up (Build 5.8 on the RG280V). So once it's down the app asks the buttons
   themselves (EVIOCGKEY answers even while pwswd has them): Power up again within 1.5 s, with no other button pressed
   meanwhile, is a tap. Power with another button is pwswd's shortcut, and a long hold its switching off.
   The app can write to /sys/power/state (the "pm" group); the Select menu's Sleep does the same, to check it. */
static double app_t(void);
static struct { int down, combo, fd; double t, wake_t; } PW = { 0, 0, -2, 0, -10 };
#define PW_LONGS ((KEY_MAX + 8 * (int)sizeof(long)) / (8 * (int)sizeof(long)))
static void power_dev(void)   /* the buttons' own device (gpio-keys), to ask which are down */
{
#if defined(__linux__) && defined(EVIOCGKEY)
    int i, fd;
    char name[96] = "";
    if (PW.fd != -2) return;
    PW.fd = -1;
    fd = open("/dev/input/by-path/platform-gpio-keys-event", O_RDONLY | O_NONBLOCK);
    for (i = 0; fd < 0 && i < 16; i++) {
        char path[32];
        unsigned long bits[PW_LONGS];
        snprintf(path, sizeof path, "/dev/input/event%d", i);
        if ((fd = open(path, O_RDONLY | O_NONBLOCK)) < 0) continue;
        memset(bits, 0, sizeof bits);
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof bits), bits) < 0 || !(bits[KEY_POWER / (8 * sizeof(long))] >> (KEY_POWER % (8 * sizeof(long))) & 1)) { close(fd); fd = -1; }
    }
    if (fd >= 0) { ioctl(fd, EVIOCGNAME(sizeof name - 1), name); PW.fd = fd; app_log("power button: asked on %s", name); }
    else app_log("power button: no buttons device to ask (a tap needs the button let go to be seen)");
#endif
}
/* Power: 1 down, 0 up, -1 can't tell. *other: another button down too */
static int power_held(int *other)
{
#if defined(__linux__) && defined(EVIOCGKEY)
    unsigned long bits[PW_LONGS];
    char junk[512];
    int k;
    *other = 0;
    if (PW.fd < 0) return -1;
    while (read(PW.fd, junk, sizeof junk) > 0) {}   /* nothing is read from it: keep it empty */
    memset(bits, 0, sizeof bits);
    if (ioctl(PW.fd, EVIOCGKEY(sizeof bits), bits) < 0) return -1;
    for (k = 0; k < PW_LONGS; k++) {
        unsigned long b = bits[k];
        if (k == KEY_POWER / (int)(8 * sizeof(long))) b &= ~(1ul << (KEY_POWER % (8 * sizeof(long))));
        if (b) *other = 1;
    }
    return bits[KEY_POWER / (8 * sizeof(long))] >> (KEY_POWER % (8 * sizeof(long))) & 1;
#else
    *other = 0;
    return -1;
#endif
}
static void sys_line(const char *path, char *out, size_t n)   /* the first line of a small system file, or "?" */
{
    FILE *f = fopen(path, "r");
    snprintf(out, n, "?");
    if (f) { if (fgets(out, (int)n, f)) out[strcspn(out, "\n")] = 0; fclose(f); }
}
static void sleep_report(const char *when)   /* what the kernel says about sleeping, for the log */
{
    char st[64], fl[32], dev[64], er[32], step[32];
    sys_line("/sys/power/state", st, sizeof st);
    sys_line("/sys/power/suspend_stats/fail", fl, sizeof fl);
    sys_line("/sys/power/suspend_stats/last_failed_dev", dev, sizeof dev);
    sys_line("/sys/power/suspend_stats/last_failed_errno", er, sizeof er);
    sys_line("/sys/power/suspend_stats/last_failed_step", step, sizeof step);
    app_log("sleep %s: the system offers \"%s\", may write %s; failed sleeps %s (last: device %s, error %s, step %s)", when, st,
            access("/sys/power/state", W_OK) ? "no" : "yes", fl, dev[0] ? dev : "-", er, step[0] ? step : "-");
}
static void power_sleep(double t)
{
    const char *path = getenv("MD_SLEEP_FILE") ? getenv("MD_SLEEP_FILE") : "/sys/power/state";
    char m[160] = "", e[96] = "";
    time_t w0 = time(NULL);
    double c0 = now_s();
    int fd, ok;
    if (app.song) app_save(m, sizeof m);   /* the band's settings are only gathered there */
    app_log("sleep: %s", m[0] ? m : "no song");
    if (g_dev) SDL_PauseAudioDevice(g_dev, 1);
    fd = open(path, O_WRONLY);
    ok = fd >= 0 && write(fd, "mem", 3) == 3;   /* returns once awake again */
    if (!ok) snprintf(e, sizeof e, "%s", strerror(errno));
    if (fd >= 0) close(fd);
    if (g_dev) SDL_PauseAudioDevice(g_dev, 0);
    SDL_PumpEvents();
    SDL_FlushEvents(SDL_KEYDOWN, SDL_KEYUP);   /* the press that woke it isn't a new tap */
    memset(A.held, 0, sizeof A.held);
    keys_reset();
    t = app_t();
    PW.down = 0; PW.wake_t = t;
    if (ok) {
        app_log("sleep: back after %ld s (%.1f s of it awake)", (long)(time(NULL) - w0), now_s() - c0);
        if (time(NULL) - w0 < 2) sleep_report("ended at once");
        scr_toast(m[0] && strncmp(m, "Saved", 5) && strncmp(m, "Nothing", 7) ? m : "Awake", t);
    } else {
        app_log("sleep: couldn't (%s: %s)", path, e);
        sleep_report("refused");
        snprintf(m, sizeof m, "Couldn't sleep: %s", e); scr_toast(m, t);
    }
}
static void power_decide(double t, const char *how)
{
    PW.down = 0;
    if (PW.combo) { app_log("power button: with another button (%s): left to the system", how); return; }
    if (t - PW.t > 1.5) { app_log("power button: held %.1f s (%s): left to the system", t - PW.t, how); return; }
    app_log("power button: a tap, %.2f s (%s): sleeping", t - PW.t, how);
    power_sleep(t);
}
static void power_key(int down, double t)   /* SDL's power key events (a repeat too: after pwswd, SDL thinks it's still down) */
{
    if (down) {
        if (PW.down) return;
        power_dev();
        if (t - PW.wake_t < 2.0) { app_log("power button: down just after waking: not a tap"); return; }
        PW.down = 1; PW.combo = 0; PW.t = t;
        app_log("power button: down");
        return;
    }
    if (PW.down) power_decide(t, "let go");
}
static void power_watch(double t)   /* each time round while it's down: asks the buttons */
{
    int other, h;
    if (!PW.down) return;
    h = power_held(&other);
    if (other) PW.combo = 1;
    if (h == 0) power_decide(t, "asked");
    else if (t - PW.t > 6) { PW.down = 0; app_log("power button: no let go seen in 6 s"); }
}

/* MD_PRESS: buttons pressed by the app itself, for checking on a PC: "song:Start,wait:3,pads:A,..." where a screen
   name goes to that screen, wait:s waits, and a button name presses it (and lets go); +Up holds it down, -Up lets go */
static const char *g_auto; static double g_auto_next;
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
    if (!strcmp(tok, "Power")) { app_log("auto: Power"); power_key(1, t); power_key(0, t + 0.1); return; }
    for (i = 0; i < S_COUNT; i++) if (!strcasecmp(tok, scr_title(i))) { go(i, t); A.slide_t0 = -1; app_log("auto: %s", tok); return; }
    for (i = 0; i < B_COUNT; i++) if (!strcmp(tok, names[i])) { press(i, t); release(i, t); app_log("auto: %s", tok); return; }
    for (i = 0; i < B_COUNT; i++) if ((tok[0] == '+' || tok[0] == '-') && !strcmp(tok + 1, names[i])) {   /* +Up held down, -Up let go of */
        if (tok[0] == '+') press(i, t); else release(i, t);
        if (i <= B_RIGHT) A.held[i] = tok[0] == '+';
        app_log("auto: %s", tok);
        return;
    }
    app_log("auto: don't know %s", tok);
}

/* ------------------------------------------------------------------ pictures for checking on a PC */

static void shots(const char *dir)
{
    int st, sz, s, k;
    char path[512];
    for (st = 0; st < 2; st++) for (sz = 0; sz < 3; sz++) {
        app.style = st; app.size = sz; scr_theme(st, sz);
        for (s = 0; s <= S_COUNT + 5; s++) {
            FILE *f;
            double t = 7.3;
            A.menu = 0; A.pick = 0;
            A.cur = s < S_COUNT ? s : s == S_COUNT ? S_PADS : s == S_COUNT + 1 ? S_CATCHES : S_PADS;
            if (s == S_COUNT) A.menu = 1;
            if (s == S_COUNT + 1) scr_press(S_CATCHES, B_A, t);
            if (s == S_COUNT + 2) { scr_close_popup(); scr_press(S_PADS, B_X, t); }
            if (s == S_COUNT + 3) { scr_close_popup(); A.pick = 1; A.pick_sel = S_SONG; }
            if (s >= S_COUNT + 4) {   /* Edit notes on pad 1 (Pad sound's button), and its options */
                static const int K[7] = { B_X, B_DOWN, B_DOWN, B_RIGHT, B_RIGHT, B_A, B_R1 };
                A.pick = 0; A.cur = S_PADS;
                scr_close_popup();
                for (k = 0; k < (s == S_COUNT + 5 ? 7 : 6); k++) { scr_press(A.cur, K[k], t); if (scr_goto >= 0) { A.cur = scr_goto; scr_goto = -1; } }
            }
            scr_poll(t);
            draw_soft(g_fb, t, 21);
            scr_close_popup();
            if (scr_comp_editing()) scr_edit_end();
            snprintf(path, sizeof path, "%s/%s-%s-%d.ppm", dir, st ? "smooth" : "pixel", SIZE_NAME[sz], s);
            if (!(f = fopen(path, "wb"))) continue;
            fprintf(f, "P6 %d %d 255\n", W, H);
            for (k = 0; k < W * H; k++) { unsigned char px[3] = { (unsigned char)(g_fb[k] >> 16), (unsigned char)(g_fb[k] >> 8), (unsigned char)g_fb[k] }; fwrite(px, 1, 3, f); }
            fclose(f);
        }
        A.pick = 0;
    }
    /* and the pads, the band and a pad's sound while they play: a few seconds of sound made without a sound device,
       so the meters and the pad's picture fill in */
    if (!app.song || !(g_live.e = md_create(APP_RATE, 64, 12345u)) || !(app.player = md_player_new(g_live.e, app.song, 1u))) return;
    md_set_output(g_live.e, 1, 0);
    fx_on(g_live.e);
    {
        static float buf[2 * 1024];
        static const int SHOT_PADS[5] = { 0, 5, 7, 8, 12 };
        double t = 0;
        for (k = 0; k < 5; k++) md_player_pad_now(app.player, SHOT_PADS[k]);
        md_player_band(app.player, 1);
        app.style = 1; app.size = 1; scr_theme(1, 1);
        for (s = 0; s < 4; s++) {
            FILE *f;
            int n;
            if (s == 3) md_player_dm_start(app.player, MD_DM_A);   /* the drum machine, a few bars in */
            for (n = 0; n < (s == 3 ? 220 : s ? 40 : 300); n++) {   /* 10 s, then a little more for each */
                md_player_run(app.player, md_time(g_live.e) + 1024.0 / APP_RATE + 0.25);
                md_render(g_live.e, buf, 1024);
                t += 1024.0 / APP_RATE;
                scr_poll(t);
            }
            A.menu = 0; A.pick = 0; A.cur = s == 1 ? S_BAND : s == 3 ? S_DRUMS : S_PADS;
            scr_close_popup();
            if (s == 2) scr_press(S_PADS, B_X, t);
            draw_soft(g_fb, t, 34);
            scr_close_popup();
            snprintf(path, sizeof path, "%s/playing-%s.ppm", dir, s == 0 ? "pads" : s == 1 ? "band" : s == 2 ? "padsound" : "drums");
            if (!(f = fopen(path, "wb"))) continue;
            fprintf(f, "P6 %d %d 255\n", W, H);
            for (k = 0; k < W * H; k++) { unsigned char px[3] = { (unsigned char)(g_fb[k] >> 16), (unsigned char)(g_fb[k] >> 8), (unsigned char)g_fb[k] }; fwrite(px, 1, 3, f); }
            fclose(f);
        }
        /* the popups, opened with the buttons (d u l r: the D-pad, 1: R1, L R: L2 R2) */
        {
            static const struct { int scr; const char *keys, *name; } POPS[] = {
                { S_PADS, "L", "record" }, { S_PADS, "XddrA", "fit" }, { S_SONG, "X", "song-add" }, { S_SONG, "dX", "section" },
                { S_SONG, "dXdA", "cells" }, { S_SONG, "dXdAAX", "cells-menu" }, { S_COMPOSE, "1", "compose-options" },
                { S_SETTINGS, "ddddddddddddA", "buttons" }, { S_BAND, "1", "band-strip" },
                { S_BAND, "X", "band-part-lead" }, { S_BAND, "XA", "band-lead-list" }, { S_BAND, "rrX", "band-part-guitar" },
                { S_BAND, "rrrXdl", "band-part-pad" }, { S_BAND, "llXA", "band-arp-list" }, { S_BAND, "1X", "band-effects" }, { S_BAND, "1Xddrr", "band-automix" },
                { S_BAND, "llX", "band-part-rising" },
                { S_PADS, "XddrrA", "edit-notes" }, { S_PADS, "XddrrA1ddd", "edit-options" },
                { S_COMPOSE, "1ddddddddd", "compose-copy" }, { S_COMPOSE, "1ddddddddddddddrA", "compose-from" },
                { S_COMPOSE, "1dddddddddddA", "compose-quantise" }, { S_PADS, "XddrrA1dddddddddA", "edit-quantise" },
                { S_COMPOSE, "1rrr1", "compose-pad" }, { S_COMPOSE, "1l1BuBYd", "compose-drums" }, { S_CATCHES, "dA", "catch-layer" },
                { S_SONG, "L", "master" }, { S_SONG, "R", "songs" }, { S_CATCHES, "AuA", "catch-delete" }, { S_BAND, "B", "band-style" },
                /* the Effects page (Build 6.6): last, as adding effects changes the song and Compose */
                { S_PADS, "XddrrrA", "pad-effects" }, { S_PADS, "XddrrA1dA", "edit-effects" }, { S_COMPOSE, "1ddddddddA", "compose-effects" },
                { S_COMPOSE, "1ddddddddAA", "compose-effects-list" }, { S_COMPOSE, "1ddddddddAAAdAdddddAr", "compose-effects-two" },
                { S_COMPOSE, "1dddddddd", "compose-options-effects" }, { S_PADS, "XddrrrAAA", "pad-effects-chorus" },
                { S_SETTINGS, "uA", "sound-credits" } };   /* (from the button test's row) */
            for (s = 0; s < (int)(sizeof POPS / sizeof POPS[0]); s++) {
                FILE *f;
                const char *q;
                A.cur = POPS[s].scr;
                scr_close_popup();
                for (q = POPS[s].keys; *q; q++) {
                    int b = *q == 'd' ? B_DOWN : *q == 'u' ? B_UP : *q == 'l' ? B_LEFT : *q == 'r' ? B_RIGHT : *q == 'A' ? B_A : *q == 'B' ? B_B
                          : *q == 'X' ? B_X : *q == 'Y' ? B_Y : *q == '1' ? B_R1 : *q == 'L' ? B_L2 : B_R2;
                    scr_press(A.cur, b, t);
                    if (scr_goto >= 0) { A.cur = scr_goto; scr_goto = -1; scr_close_popup(); }
                    scr_poll(t);
                }
                draw_soft(g_fb, t, 34);
                snprintf(path, sizeof path, "%s/pop-%s.ppm", dir, POPS[s].name);
                if ((f = fopen(path, "wb"))) {
                    fprintf(f, "P6 %d %d 255\n", W, H);
                    for (k = 0; k < W * H; k++) { unsigned char px[3] = { (unsigned char)(g_fb[k] >> 16), (unsigned char)(g_fb[k] >> 8), (unsigned char)g_fb[k] }; fwrite(px, 1, 3, f); }
                    fclose(f);
                }
                if (POPS[s].scr == S_BAND) { scr_close_popup(); if (strchr(POPS[s].keys, '1')) scr_press(S_BAND, B_R1, t); }
                if (POPS[s].scr == S_SETTINGS) scr_release(S_SETTINGS, B_A, t);
                if (scr_comp_editing()) scr_edit_end();
            }
            scr_close_popup();
        }
        /* Chords (Build 5.9): a chord held with 7th locked on and recording; the radial open; its settings; the picker's
           X. Buttons as pressed and let go of: "+b" down, "-b" up, "." a little sound made */
        {
            static const struct { const char *keys, *name; int pick; } CHS[] = {
                { "+Y-Y+u+X", "chords", 0 }, { "+u+r+A", "chords-joystick", 0 }, { "+2-2", "chords-settings", 0 },
                { "", "picker-chords", 1 }, { "+X", "chords-large", 0 }, { "+S-S+A-A+Y-Y+S-S", "chords-take", 0 },
                { "+2-2+r-r+r-r+d-d+d-d+d-d+d-d+r-r+r-r+d-d+r-r+d-d+r-r+r-r+r-r+r-r+r-r+r-r+B-B+d+r+Y", "chords-busy", 0 },
                { "+1+A", "chords-shift", 0 }, { "+L+r-r+r-r", "chords-sound", 0 }, { "+L-L+X+A+r+B", "chords-notes", 0 } };   /* (Notes last: it stays on) */
            for (s = 0; s < (int)(sizeof CHS / sizeof CHS[0]); s++) {
                FILE *f;
                const char *q;
                int n;
                if (s == 4) { app.style = 1; app.size = 2; scr_theme(1, 2); }
                if (s == 5) { app.style = 1; app.size = 1; scr_theme(1, 1); }
                A.menu = 0; A.pick = 0; A.cur = S_CHORDS;
                scr_close_popup();
                scr_arrived(S_PADS, S_CHORDS);
                for (q = CHS[s].keys; *q && q[1]; q += 2) {
                    int b = q[1] == 'd' ? B_DOWN : q[1] == 'u' ? B_UP : q[1] == 'l' ? B_LEFT : q[1] == 'r' ? B_RIGHT : q[1] == 'A' ? B_A : q[1] == 'B' ? B_B
                          : q[1] == 'X' ? B_X : q[1] == 'Y' ? B_Y : q[1] == '1' ? B_R1 : q[1] == '2' ? B_R2 : q[1] == 'L' ? B_L2 : B_START;
                    if (q[0] == '+') scr_press(S_CHORDS, b, t); else scr_release(S_CHORDS, b, t + 0.1);
                    for (n = 0; n < 8; n++) { md_player_run(app.player, md_time(g_live.e) + 1024.0 / APP_RATE + 0.25); md_render(g_live.e, buf, 1024); t += 1024.0 / APP_RATE; scr_poll(t); }
                }
                if (CHS[s].pick) { A.pick = 1; A.pick_sel = -1; }
                draw_soft(g_fb, t + 5, 34);   /* (after the toasts) */
                snprintf(path, sizeof path, "%s/%s.ppm", dir, CHS[s].name);
                if ((f = fopen(path, "wb"))) {
                    fprintf(f, "P6 %d %d 255\n", W, H);
                    for (k = 0; k < W * H; k++) { unsigned char px[3] = { (unsigned char)(g_fb[k] >> 16), (unsigned char)(g_fb[k] >> 8), (unsigned char)g_fb[k] }; fwrite(px, 1, 3, f); }
                    fclose(f);
                }
                for (k = 0; k < B_COUNT; k++) scr_release(S_CHORDS, k, t + 0.2);
                scr_close_popup();
                scr_arrived(S_CHORDS, S_PADS);
            }
            A.pick = 0;
        }
    }
}

/* ------------------------------------------------------------------ main */

static double g_t0;
static double app_t(void) { return now_s() - g_t0; }

int main(int argc, char **argv)
{
    char logpath[1024];
    const char *home = getenv("HOME"), *test_secs = getenv("MD_TEST_SECONDS"), *shot_dir = getenv("MD_SHOTS");
    SDL_RendererInfo ri;
    double last_log, t;
    int i;
    (void)argc; (void)argv;
    g_home = home ? home : ".";

    snprintf(logpath, sizeof logpath, "%s/md-app.log", g_home);
    if (!shot_dir) g_log = fopen(logpath, "w");
    {
        static const int sigs[5] = { SIGSEGV, SIGBUS, SIGABRT, SIGILL, SIGFPE };
        int k;
        for (k = 0; k < 5; k++) signal(sigs[k], on_crash);
    }
    memset(&A, 0, sizeof A);
    A.slide_t0 = -1; A.prev = S_PADS;
    cfg_load();
    if (SDL_Init(SDL_INIT_TIMER) == 0) g_pf = (double)SDL_GetPerformanceFrequency(); else g_pf = 1e9;
    app_log("Music Director handheld, Build %s. Log: %s", BUILD, logpath);
    open_gm();
    if (gm_check()) { app_log("sound check: failed"); return 3; }
    find_song(g_home);
    if (!app.song) new_song();
    g_text_t = g_load_t = now_s();
    scr_theme(app.style, app.size);
    scr_init();
    if (shot_dir) { shots(shot_dir); return 0; }
    if (g_gm) g_gm_th_on = pthread_create(&g_gm_th, NULL, gm_loader, NULL) == 0;

    if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) { app_log("SDL_Init failed: %s", SDL_GetError()); return 1; }
#ifdef MD_HANDHELD
    g_win = SDL_CreateWindow("Music Director", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H, SDL_WINDOW_FULLSCREEN);
#else
    g_win = SDL_CreateWindow("Music Director (desktop)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W * 3, H * 3, SDL_WINDOW_RESIZABLE);
#endif
    if (!g_win) { app_log("window failed: %s", SDL_GetError()); return 1; }
    g_ren = SDL_CreateRenderer(g_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!g_ren) g_ren = SDL_CreateRenderer(g_win, -1, 0);
    if (!g_ren) { app_log("renderer failed: %s", SDL_GetError()); return 1; }
    SDL_GetRendererInfo(g_ren, &ri);
    fit_output();
    SDL_SetRenderDrawColor(g_ren, 0, 0, 0, 255);
    {   /* the colour order the graphics chip takes, so SDL needn't swap every pixel (screen test 3) */
        int has_argb = 0, has_abgr = 0;
        for (i = 0; i < (int)ri.num_texture_formats; i++) {
            if (ri.texture_formats[i] == SDL_PIXELFORMAT_ARGB8888) has_argb = 1;
            if (ri.texture_formats[i] == SDL_PIXELFORMAT_ABGR8888) has_abgr = 1;
        }
        g_native = has_argb || !has_abgr ? SDL_PIXELFORMAT_ARGB8888 : SDL_PIXELFORMAT_ABGR8888;
        if (getenv("MD_FORCE_ABGR")) g_native = SDL_PIXELFORMAT_ABGR8888;
    }
    if (make_textures()) return 1;
    SDL_ShowCursor(SDL_DISABLE);
    app_log("SDL %s video, renderer %s, pictures as %s, output %d x %d", SDL_GetCurrentVideoDriver(), ri.name, SDL_GetPixelFormatName(g_native), g_ow, g_oh);
    live_open();
    g_frames_dir = getenv("MD_FRAMES");
    g_auto = getenv("MD_PRESS");
    set_nice(19);   /* the sound goes first. Screen tests 2 and 3 used 10 (it cost the drawing nothing); Build 2 on the RG280V
                       showed the sound still waiting while the screen drew, and the system won't raise the sound itself, so 19 */
    app_log("text %s %s, slides %d ms, pads volume %.0f%%, drawing thread niceness %d", app.style ? "smooth" : "pixel", SIZE_NAME[app.size],
            SLIDE_MS[app.slide_i], app.pad_vol * 100, A.nice);
    {   /* Build 2.2's quit timer never went off on the RG280V: was the timer signal blocked when the app started? */
        sigset_t m;
        FILE *f = fopen("/proc/self/status", "r");
        char l[160], blk[40] = "?", ign[40] = "?";
        pthread_sigmask(SIG_BLOCK, NULL, &m);
        while (f && fgets(l, sizeof l, f)) {
            if (!strncmp(l, "SigBlk:", 7)) sscanf(l + 7, "%39s", blk);
            if (!strncmp(l, "SigIgn:", 7)) sscanf(l + 7, "%39s", ign);
        }
        if (f) fclose(f);
        app_log("signals: timer signal blocked %s, quit signal blocked %s (blocked %s, ignored %s)",
                sigismember(&m, SIGALRM) ? "yes" : "no", sigismember(&m, SIGTERM) ? "yes" : "no", blk, ign);
    }

    {   /* for the power button's sleep: is OpenDingux's power daemon there, and what does the system offer */
        DIR *d = opendir("/proc");
        struct dirent *de;
        int pw = 0;
        while (d && (de = readdir(d)) && !pw) {
            char p[64], c[32];
            if (de->d_name[0] < '0' || de->d_name[0] > '9') continue;
            snprintf(p, sizeof p, "/proc/%.20s/comm", de->d_name);
            sys_line(p, c, sizeof c);
            if (!strcmp(c, "pwswd")) pw = 1;
        }
        if (d) closedir(d);
        app_log("power daemon (pwswd): %s", pw ? "running" : "not running");
        sleep_report("at start");
    }
    g_t0 = now_s();
    measure_start();
    last_log = app_t();
    while (!A.quit) {
        SDL_Event ev;
        t = app_t();
        while (SDL_PollEvent(&ev)) {
            int b;
            if (ev.type == SDL_QUIT) A.quit = 1;
            if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) { fit_output(); keys_reset(); }
            if (ev.type != SDL_KEYDOWN && ev.type != SDL_KEYUP) continue;
            if (ev.key.keysym.sym == SDLK_POWER || ev.key.keysym.scancode == SDL_SCANCODE_POWER) { power_key(ev.type == SDL_KEYDOWN, t); continue; }
            if (ev.type == SDL_KEYDOWN && PW.down) PW.combo = 1;   /* Power + a button: the system's shortcut, not a tap */
            if ((b = key_button(ev.key.keysym.sym)) < 0) continue;
            if (b <= B_RIGHT) A.held[b] = ev.type == SDL_KEYDOWN;
            if (ev.type == SDL_KEYUP) { release(b, t); continue; }
            if (ev.key.repeat && (b > B_RIGHT || A.pick || scr_buttons_test() || (scr_no_repeat(A.cur) && !A.menu))) continue;   /* only the D-pad repeats, not in the picker nor on Chords */
            press(b, t);
        }
        power_watch(t);
        app_bounce_poll();
        auto_press(t);
        repeat_tick(t);
        if (test_secs && t > atof(test_secs)) A.quit = 1;
        if (t - A.load_t > 0.25) { A.load_shown = (int)(100 * g_live.load_avg + 0.5); A.load_t = t; }
        if (t - last_log >= 30) {
            double wall = now_s() - M.t0, busy = 0, aud = 0, pk = 0, cpu = 0, cpk = 0;
            MdStats vs;
            memset(&vs, 0, sizeof vs);
            if (g_dev) {
                SDL_LockAudioDevice(g_dev);
                busy = g_live.win_busy; aud = g_live.win_audio; pk = g_live.win_peak; cpu = g_live.win_cpu; cpk = g_live.win_cpu_peak;
                if (g_live.e) md_stats(g_live.e, &vs);
                SDL_UnlockAudioDevice(g_dev);
            }
            if (g_live.prio_msg[0] && !A.prio_logged) { app_log("sound thread: %s", g_live.prio_msg); A.prio_logged = 1; }
            app_log("%.0f s: %.1f frames a second, drawing thread %.1f%% of the chip (drawing %.1f%%, sending %.1f%%), %.0f rows a frame; "
                    "sound %.1f%% (worst %.0f%%; its own work %.1f%%, worst %.0f%%; voices at most %d, %u notes cut short so far), gaps %d; "
                    "effects %d working, %lu left out so far; screen %s",
                    t, M.frames / wall, 100 * (cpu_s() - M.c0) / wall, 100 * M.draw / wall, 100 * M.up / wall, M.frames ? (double)M.rows / M.frames : 0,
                    aud > 0 ? 100 * busy / aud : 0, 100 * pk, aud > 0 ? 100 * cpu / aud : 0, 100 * cpk, vs.voices_peak, vs.voices_stolen,
                    g_live.gaps - M.gaps0, vs.fx_live, (unsigned long)vs.fx_skipped, scr_title(A.cur));
            {
                MediaState ms;
                media_state(&ms);
                if (ms.on) app_log("%.0f s: media: %s, decoder %.1f%% of the chip, buffer ran dry %d times", t, ms.video ? "video" : "music", 100 * ms.cpu, ms.underruns);
            }
            measure_start();
            last_log = t;
        }
        {
            int vid = scr_video_on(), shown;
            if (vid) { scr_poll(t); g_vid_was = 1; shown = video_frame(t); }
            else { if (g_vid_was) { g_vid_was = 0; video_over(); } shown = frame(t); }
            if (!shown) SDL_Delay(4);
            else if (!(ri.flags & SDL_RENDERER_PRESENTVSYNC)) SDL_Delay(vid ? 4 : 12);
        }
    }
    band_to_song();
    if (app_bouncing(NULL)) { char m[160]; app_bounce_stop(m, sizeof m); }   /* a song being recorded to a file is finished */
    if (app.song && md_song_changes(app.song)) { char m[160]; app_save(m, sizeof m); app_log("quit: %s", m); }
    app_log("quit: sound gaps %d in all", g_live.gaps);
    watch_start();   /* the rest should take well under a second */
    if (!g_watch_on) app_log("quit: (couldn't start the watcher)");
    if (g_dev) {
        quit_step("quit: pausing the sound");   /* waits only for the sound to finish the buffer it's making */
        SDL_PauseAudioDevice(g_dev, 1);
    }
#ifdef MD_HANDHELD
    /* Build 2.3 on the RG280V (Terry, 10 December): after 3.5 minutes of pads, closing the sound never came back.
       The watcher found the app's main thread had ended inside SDL_CloseAudioDevice (state Z) while SDL's other
       threads lived on, so the app couldn't end by itself. Everything is saved by now, so on the handheld the app
       closes the screen properly (the launcher needs it back) and then ends at once: the system closes the sound
       device, as it does for any app that ends. A PC check still goes the long way, under the memory checker. */
    if (!test_secs && !getenv("MD_FREE_AT_EXIT")) {
        quit_step("quit: closing the screen");
        SDL_DestroyRenderer(g_ren);
        SDL_DestroyWindow(g_win);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        g_watch_on = 0;
        app_log("quit: closed (the system closes the sound)");
        if (g_log) { fflush(g_log); fsync(fileno(g_log)); }
        _exit(0);
    }
#endif
    if (g_dev) {
        quit_step("quit: closing the sound");   /* waits for the sound thread to end, then closes the device */
        SDL_CloseAudioDevice(g_dev);
    }
    /* The song, the player and the engine are only given back one by one on a PC check (MD_TEST_SECONDS, or
       MD_FREE_AT_EXIT=1), where the memory checker can look at it. On the handheld the system takes all of it
       back at once when the app ends, which is quicker and can't go wrong. */
    if (test_secs || getenv("MD_FREE_AT_EXIT")) {
        quit_step("quit: stopping the media player");
        media_shutdown();
        if (g_vid) SDL_DestroyTexture(g_vid);
        quit_step("quit: freeing the player");
        if (app.player) md_player_free(app.player);
        quit_step("quit: freeing the engine");
        if (g_live.e) md_destroy(g_live.e);
        quit_step("quit: freeing the song");
        if (app.song) md_song_free(app.song);
        free(g_text);
        if (g_gm_th_on) {   /* a load still going on finishes first */
            pthread_mutex_lock(&g_gm_mx); g_gm_quit = 1; pthread_cond_signal(&g_gm_cv); pthread_mutex_unlock(&g_gm_mx);
            pthread_join(g_gm_th, NULL);
        }
        md_gm_close();
    }
    quit_step("quit: closing the screen");
    SDL_DestroyRenderer(g_ren);
    SDL_DestroyWindow(g_win);
    quit_step("quit: closing SDL");
    SDL_Quit();
    g_watch_on = 0;
    app_log("quit: closed");
    if (g_log) fclose(g_log);
    g_log = NULL;
    return 0;
}
