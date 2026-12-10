/* media.c: the Media screen's player (see media.h). One decoder thread reads the file a little at a time, turns it
 * into the sound's rate and puts it in a ring buffer; the sound callback takes from the ring (media_mix). Video
 * frames go into a small queue, and the drawing thread shows each when the sound reaches its time. */
#define _GNU_SOURCE
#include "media.h"
#include "media_dec.h"

#include <ctype.h>
#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

void app_log(const char *fmt, ...);

/* ------------------------------------------------------------------ the list of files */

#define MAX_ITEMS 1000
static MediaItem *g_items;
static int g_nitems;
static char g_where[420];

static int kind_of(const char *name)   /* 1 music, 2 video, 0 neither */
{
    const char *x = strrchr(name, '.');
    if (!x) return 0;
    if (!strcasecmp(x, ".mp3") || !strcasecmp(x, ".flac") || !strcasecmp(x, ".wav") || !strcasecmp(x, ".ogg")) return 1;
    if (!strcasecmp(x, ".mpg") || !strcasecmp(x, ".mpeg")) return 2;
    return 0;
}

static void scan_dir(const char *root, const char *dir, int depth)
{
    DIR *d;
    struct dirent *e;
    char path[512];
    if (depth > 4 || g_nitems >= MAX_ITEMS || !(d = opendir(dir))) return;
    while ((e = readdir(d)) != NULL && g_nitems < MAX_ITEMS) {
        struct stat st;
        int k;
        if (e->d_name[0] == '.') continue;
        if (snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= (int)sizeof path) continue;
        if (stat(path, &st)) continue;
        if (S_ISDIR(st.st_mode)) { scan_dir(root, path, depth + 1); continue; }
        if (!S_ISREG(st.st_mode) || !(k = kind_of(e->d_name))) continue;
        {
            MediaItem *it = &g_items[g_nitems++];
            const char *rel = dir + strlen(root);
            snprintf(it->path, sizeof it->path, "%s", path);
            it->name = strrchr(it->path, '/') + 1;
            while (*rel == '/') rel++;
            snprintf(it->folder, sizeof it->folder, "%s", *rel ? rel : "");
            it->video = k == 2;
        }
    }
    closedir(d);
}

static int cmp_items(const void *a, const void *b)
{
    const MediaItem *x = (const MediaItem *)a, *y = (const MediaItem *)b;
    int c = strcasecmp(x->folder, y->folder);
    return c ? c : strcasecmp(strrchr(x->path, '/'), strrchr(y->path, '/'));
}

/* /proc/mounts writes a space in a folder's name as \040 */
static void unescape(char *s)
{
    char *o = s;
    while (*s) {
        if (s[0] == '\\' && s[1] >= '0' && s[1] <= '7' && s[2] >= '0' && s[2] <= '7' && s[3] >= '0' && s[3] <= '7') {
            *o++ = (char)((s[1] - '0') * 64 + (s[2] - '0') * 8 + (s[3] - '0')); s += 4;
        } else *o++ = *s++;
    }
    *o = 0;
}

/* the second card: the firmware mounts it at /media/<the card's name> (Phase 0), so look for its device */
static int second_card(char *out, size_t n)
{
    FILE *f = fopen("/proc/mounts", "r");
    char l[600], dev[256], mnt[300];
    int found = 0;
    if (!f) return 0;
    while (!found && fgets(l, sizeof l, f)) {
        if (sscanf(l, "%255s %299s", dev, mnt) != 2) continue;
        if (!strncmp(dev, "/dev/mmcblk1", 12)) { unescape(mnt); snprintf(out, n, "%s", mnt); found = 1; }
    }
    fclose(f);
    return found;
}

int media_scan(const char *home)
{
    const char *env = getenv("MD_MEDIA");
    char dir[400];
    int i;
    if (!g_items && !(g_items = (MediaItem *)calloc(MAX_ITEMS, sizeof *g_items))) return 0;
    g_nitems = 0; g_where[0] = 0;
    if (env && *env) { snprintf(g_where, sizeof g_where, "%s", env); scan_dir(env, env, 0); }
    else {
        if (second_card(dir, sizeof dir)) { snprintf(g_where, sizeof g_where, "%s", dir); scan_dir(dir, dir, 0); }
        snprintf(dir, sizeof dir, "%s/Music", home); scan_dir(home, dir, 1);
        snprintf(dir, sizeof dir, "%s/Videos", home); scan_dir(home, dir, 1);
        if (!g_where[0]) snprintf(g_where, sizeof g_where, "%s (no storage card found)", home);
    }
    qsort(g_items, (size_t)g_nitems, sizeof *g_items, cmp_items);
    for (i = 0; i < g_nitems; i++) g_items[i].name = strrchr(g_items[i].path, '/') + 1;   /* sorting moved them */
    return g_nitems;
}
int media_count(void) { return g_nitems; }
const MediaItem *media_item(int i) { return i >= 0 && i < g_nitems ? &g_items[i] : NULL; }
const char *media_where(void) { return g_where; }

/* ------------------------------------------------------------------ the ring of sound, and the video frames */

#define RING (1u << 17)                 /* frames: 4 seconds at 32 kHz */
#define NQ 4                            /* video frames decoded ahead */
#define CHUNK 1152
#define RAMP 256                        /* frames: 8 ms fades, so starting, skipping and pausing don't click */

typedef struct { unsigned char *y, *cb, *cr; int w, h, yp, cp, ph; double t; } Slot;

static struct {
    pthread_t th;
    pthread_mutex_t mu;
    pthread_cond_t cv;
    int started, quit;
    int out_rate, out_buf;
    /* commands from the screen (under mu) */
    int cmd_open, cmd_stop;
    double cmd_seek;
    int seek_pending;
    /* the ring: w is written only by the decoder, r only by the sound callback */
    float *ring;
    volatile unsigned w, r;
    volatile unsigned flush_gen, flush_seen, flush_w;
    volatile double next_base;          /* the file's time at flush_w */
    volatile double base_pos; volatile unsigned base_r;
    volatile int on, paused, eof, ended, video, seeking, error, index, underruns, wall;
    volatile double len, cpu;
    volatile int rate, channels;
    volatile float vol;
    volatile int want_pause;           /* the screen asks; the callback fades out, then pauses */
    int ramp;                          /* frames since the sound started again: it fades in over RAMP */
    volatile double mix_t; volatile int mix_n;   /* when the callback last took sound, and how much */
    int flowing;                       /* sound has come since the last start or skip (so a gap now is a real one) */
    char msg[96];
    /* video */
    Slot q[NQ];
    volatile unsigned qw, qr;          /* qw: the decoder's; qr: the drawing thread's */
    volatile unsigned q_gen, q_from;   /* the decoder drops the queue (a seek): the drawing thread skips to q_from */
    unsigned q_seen;
    MediaFrame shown;
    int holding;
    volatile int vshown, vskipped;
    double wall_t0, wall_pos;          /* a video without sound runs on the clock */
} G;

static double now_wall(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec * 1e-9; }
static double thread_cpu(void) { struct timespec ts; return clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) == 0 ? ts.tv_sec + ts.tv_nsec * 1e-9 : 0; }

void media_mix(float *buf, int n)
{
    unsigned r = G.r, avail, take, i;
    float v = G.vol;
    if (G.flush_gen != G.flush_seen) {   /* a new file or a seek: drop what's left of the old */
        __sync_synchronize();
        r = G.flush_w; G.base_r = r; G.base_pos = G.next_base; G.flush_seen = G.flush_gen;
        G.ramp = 0; G.flowing = 0;
    }
    if (!G.on || G.paused || G.wall) { G.r = r; G.ramp = 0; return; }
    __sync_synchronize();
    avail = G.w - r;
    take = avail < (unsigned)n ? avail : (unsigned)n;
    if (G.want_pause && take > RAMP) take = RAMP;
    for (i = 0; i < take; i++) {
        const float *s = G.ring + 2 * ((r + i) & (RING - 1));
        float g = v;
        if (G.want_pause) g *= (float)(take - i) / take;
        else if (G.ramp < RAMP) g *= (float)G.ramp++ / RAMP;
        buf[2 * i] += s[0] * g; buf[2 * i + 1] += s[1] * g;
    }
    if (take) G.flowing = 1;
    G.mix_t = now_wall(); G.mix_n = (int)take;
    if (G.want_pause) { G.paused = 1; G.r = r + take; return; }
    __sync_synchronize();
    G.r = r + take;
    if (take < (unsigned)n) {
        G.ramp = 0;
        if (G.eof && !G.seeking) G.ended = 1;
        else if (!G.seeking && G.flowing) { G.underruns++; G.flowing = 0; }
    }
}

/* where the listener is, in the file: what the callback took, less the buffer still to be heard */
static double heard_pos(void)
{
    double p;
    if (G.wall) return G.paused ? G.wall_pos : G.wall_pos + (now_wall() - G.wall_t0);
    {   /* the callback takes a buffer at a time: between times, the clock runs on by itself */
        double since = G.paused || G.want_pause ? 0 : now_wall() - G.mix_t, most = (double)G.mix_n / G.out_rate;
        if (since > most) since = most;
        if (since < 0) since = 0;
        p = G.base_pos + (double)(G.r - G.base_r - (unsigned)G.mix_n) / G.out_rate - (double)G.out_buf / G.out_rate + since;
    }
    return p < G.base_pos ? G.base_pos : p;
}

/* ------------------------------------------------------------------ the decoder thread */

typedef struct {
    float in[2 * (CHUNK + 1)];
    double pos;          /* in source frames, from in[0]; -1 = the last frame of the chunk before */
    float prev[2];
} Resamp;

static unsigned ring_space(void) { return RING - (G.w - G.r); }

static void ring_put(const float *f, unsigned n)
{
    unsigned i, w = G.w;
    for (i = 0; i < n; i++) { float *d = G.ring + 2 * ((w + i) & (RING - 1)); d[0] = f[2 * i]; d[1] = f[2 * i + 1]; }
    __sync_synchronize();
    G.w = w + n;
}

/* stereo source frames in, the sound's rate out, straight into the ring */
static void resample_put(Resamp *rs, const float *in, int n, int src_rate)
{
    float out[2 * 1024];
    int k = 0;
    double step = (double)src_rate / G.out_rate;
    if (src_rate == G.out_rate) { ring_put(in, (unsigned)n); return; }
    while (rs->pos < n - 1) {
        int i = (int)(rs->pos < 0 ? -1 : rs->pos);
        double f = rs->pos - i;
        const float *a = i < 0 ? rs->prev : in + 2 * i, *b = in + 2 * (i + 1);
        out[2 * k] = (float)(a[0] + (b[0] - a[0]) * f);
        out[2 * k + 1] = (float)(a[1] + (b[1] - a[1]) * f);
        if (++k == 1024) { ring_put(out, 1024); k = 0; }
        rs->pos += step;
    }
    if (k) ring_put(out, (unsigned)k);
    rs->pos -= n;
    rs->prev[0] = in[2 * (n - 1)]; rs->prev[1] = in[2 * (n - 1) + 1];
}

static void flush_to(double t)
{
    G.next_base = t; G.flush_w = G.w;
    __sync_synchronize();
    G.flush_gen++;
}

static void q_clear(void) { G.q_from = G.qw; __sync_synchronize(); G.q_gen++; }

static int q_put(const MdDecFrame *fr)
{
    Slot *s = &G.q[G.qw % NQ];
    size_t ys = (size_t)fr->yp * fr->ph, cs = (size_t)fr->cp * (fr->ph / 2);
    if (!s->y || s->yp != fr->yp || s->cp != fr->cp || s->ph != fr->ph) {
        free(s->y); free(s->cb); free(s->cr);
        s->y = (unsigned char *)malloc(ys); s->cb = (unsigned char *)malloc(cs); s->cr = (unsigned char *)malloc(cs);
        if (!s->y || !s->cb || !s->cr) { free(s->y); free(s->cb); free(s->cr); s->y = s->cb = s->cr = NULL; return -1; }
        s->yp = fr->yp; s->cp = fr->cp; s->ph = fr->ph;
    }
    memcpy(s->y, fr->y, ys); memcpy(s->cb, fr->cb, cs); memcpy(s->cr, fr->cr, cs);
    s->w = fr->w; s->h = fr->h; s->t = fr->t;
    __sync_synchronize();
    G.qw++;
    return 0;
}

static void *decoder(void *arg)
{
    MdDec *d = NULL;
    Resamp rs;
    float buf[2 * CHUNK];
    double c0 = thread_cpu(), w0 = now_wall(), written = 0;
    (void)arg;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 5);   /* after the sound, before the drawing (niceness 19) */
    memset(&rs, 0, sizeof rs);
    pthread_mutex_lock(&G.mu);
    while (!G.quit) {
        int open = G.cmd_open, stop = G.cmd_stop, seekp = G.seek_pending;
        double seek = G.cmd_seek;
        G.cmd_open = -1; G.cmd_stop = 0; G.seek_pending = 0;
        pthread_mutex_unlock(&G.mu);

        if (stop || open >= 0) {
            if (d) { md_dec_close(d); d = NULL; }
            G.on = 0; G.index = -1; G.video = 0; G.wall = 0; q_clear();
            flush_to(0);
        }
        if (open >= 0 && open < g_nitems) {
            char err[96] = "";
            G.error = 0; G.ended = 0; G.eof = 0; G.len = 0; G.underruns = 0; G.msg[0] = 0; G.vshown = G.vskipped = 0;
            if (!(d = md_dec_open(g_items[open].path, err, sizeof err))) {
                G.error = 1; snprintf(G.msg, sizeof G.msg, "%s", err);
                app_log("media: can't play %s: %s", g_items[open].path, err);
            } else {
                G.rate = d->rate; G.channels = d->channels; G.len = d->len; G.video = d->video;
                G.wall = d->video && !d->has_audio;
                G.wall_pos = 0; G.wall_t0 = now_wall();
                memset(&rs, 0, sizeof rs);
                G.index = open; G.on = 1;
                written = 0;
                app_log("media: playing %s (%s, %d Hz, %d channel%s, %.0f s%s)", g_items[open].name, d->kind, d->rate, d->channels,
                        d->channels == 1 ? "" : "s", d->len, d->video ? ", video" : "");
            }
        }
        if (seekp && d) {
            double to = heard_pos() + seek;
            if (to < 0) to = 0;
            if (G.len > 0 && to > G.len - 1) to = G.len > 1 ? G.len - 1 : 0;
            G.seeking = 1;
            if (md_dec_seek(d, to) == 0) {
                memset(&rs, 0, sizeof rs);
                q_clear();
                flush_to(to);
                G.eof = 0; G.ended = 0;
                G.wall_pos = to; G.wall_t0 = now_wall();
                written = to;
            }
            G.seeking = 0;
        }

        /* fill: music keeps 4 s ahead; video keeps its sound just ahead of its pictures */
        if (d && !G.eof) {
            int did = 0;
            double ahead = (double)(G.w - G.r) / G.out_rate;
            if (d->has_audio && ring_space() > 2 * 1024 + (unsigned)(CHUNK * 2) && (!d->video || ahead < 0.6)) {
                double t;
                int n = md_dec_audio(d, buf, CHUNK, &t);
                if (n > 0) { resample_put(&rs, buf, n, d->rate); written += (double)n / d->rate; did = 1; }
                else if (n < 0 || !d->video) { G.eof = 1; }
            }
            if (d->video && G.qw - G.qr < NQ) {
                double clock = heard_pos();
                if (d->next_vt <= clock + 0.5 || !d->has_audio) {
                    MdDecFrame fr;
                    if (md_dec_video(d, &fr) == 0) { q_put(&fr); did = 1; }
                    else if (!d->has_audio || d->audio_done) G.eof = 1;
                }
            }
            if (G.wall && G.eof && G.qw == G.qr) G.ended = 1;
            if (!did) usleep(5000);
        } else {
            if (G.wall && G.eof && G.qw == G.qr) G.ended = 1;
            usleep(10000);
        }

        {
            double w = now_wall();
            if (w - w0 >= 1.0) { G.cpu = (thread_cpu() - c0) / (w - w0); c0 = thread_cpu(); w0 = w; }
        }
        pthread_mutex_lock(&G.mu);
        if (!d && G.cmd_open < 0 && !G.cmd_stop && !G.quit) {   /* nothing to do: wait for the screen */
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_nsec += 200000000L; if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
            pthread_cond_timedwait(&G.cv, &G.mu, &ts);
        }
    }
    pthread_mutex_unlock(&G.mu);
    if (d) md_dec_close(d);
    return NULL;
}

/* ------------------------------------------------------------------ the screen's calls */

int media_init(int out_rate, int out_buffer)
{
    if (G.started) return 0;
    G.out_rate = out_rate > 0 ? out_rate : 32000; G.out_buf = out_buffer > 0 ? out_buffer : 2048;
    G.vol = 0.8f; G.index = -1; G.cmd_open = -1;
    if (!(G.ring = (float *)calloc(2 * RING, sizeof(float)))) return -1;
    pthread_mutex_init(&G.mu, NULL);
    pthread_cond_init(&G.cv, NULL);
    if (pthread_create(&G.th, NULL, decoder, NULL)) { free(G.ring); G.ring = NULL; return -1; }
    G.started = 1;
    return 0;
}

void media_shutdown(void)
{
    int i;
    if (!G.started) return;
    pthread_mutex_lock(&G.mu); G.quit = 1; pthread_cond_signal(&G.cv); pthread_mutex_unlock(&G.mu);
    pthread_join(G.th, NULL);
    G.started = 0; G.on = 0;
    free(G.ring); G.ring = NULL;
    for (i = 0; i < NQ; i++) { free(G.q[i].y); free(G.q[i].cb); free(G.q[i].cr); memset(&G.q[i], 0, sizeof G.q[i]); }
    free(g_items); g_items = NULL; g_nitems = 0;
}

static void send(int open, int stop, double seek, int seekp)
{
    if (!G.started) return;
    pthread_mutex_lock(&G.mu);
    if (open >= 0) { G.cmd_open = open; G.seek_pending = 0; }
    if (stop) { G.cmd_stop = 1; G.cmd_open = -1; G.seek_pending = 0; }
    if (seekp) { G.cmd_seek = G.seek_pending ? G.cmd_seek + seek : seek; G.seek_pending = 1; }
    pthread_cond_signal(&G.cv);
    pthread_mutex_unlock(&G.mu);
}

int media_play(int index)
{
    if (index < 0 || index >= g_nitems || !G.started) return -1;
    G.want_pause = 0; G.paused = 0; G.ended = 0;
    send(index, 0, 0, 0);
    return 0;
}
void media_stop(void) { G.want_pause = 0; G.paused = 0; send(-1, 1, 0, 0); }
void media_seek(double by) { if (G.on) send(-1, 0, by, 1); }
void media_pause(int p)
{
    if (G.wall && p != G.paused) {
        if (p) G.wall_pos += now_wall() - G.wall_t0; else G.wall_t0 = now_wall();
    }
    if (G.wall || !G.on) G.paused = p;   /* no sound to fade */
    else if (!p) G.paused = 0;          /* it fades in again (the callback set ramp to 0 while paused) */
    G.want_pause = p;
}
void media_set_volume(float v) { G.vol = v < 0 ? 0 : v > 1.5f ? 1.5f : v; }
float media_volume(void) { return G.vol; }

void media_state(MediaState *o)
{
    memset(o, 0, sizeof *o);
    o->on = G.on; o->index = G.index; o->paused = G.paused || G.want_pause; o->video = G.video; o->ended = G.ended; o->error = G.error;
    o->seeking = G.seeking || G.seek_pending;
    o->pos = G.on ? heard_pos() : 0; o->len = G.len;
    if (o->len > 0 && o->pos > o->len) o->pos = o->len;
    o->rate = G.rate; o->channels = G.channels; o->cpu = G.cpu; o->underruns = G.underruns; o->shown = G.vshown; o->skipped = G.vskipped;
    snprintf(o->msg, sizeof o->msg, "%s", G.msg);
}

const MediaFrame *media_frame_due(void)
{
    double clock;
    unsigned pick;
    if (G.q_gen != G.q_seen) { __sync_synchronize(); G.q_seen = G.q_gen; G.qr = G.q_from; G.holding = 0; }
    if (!G.on || !G.video || G.qw == G.qr) return NULL;
    clock = heard_pos();
    __sync_synchronize();
    if (G.q[G.qr % NQ].t > clock + 0.01) return NULL;   /* not time for the next one yet */
    pick = G.qr;
    while (pick + 1 != G.qw && G.q[(pick + 1) % NQ].t <= clock) { pick++; G.vskipped++; }   /* behind: skip to the latest that's due */
    G.qr = pick;   /* the ones before are free again */
    {
        const Slot *s = &G.q[pick % NQ];
        G.shown.w = s->w; G.shown.y = s->y; G.shown.cb = s->cb; G.shown.cr = s->cr;
        G.shown.h = s->h; G.shown.ypitch = s->yp; G.shown.cpitch = s->cp; G.shown.t = s->t;
    }
    G.holding = 1; G.vshown++;
    return &G.shown;
}
void media_frame_done(void)
{
    if (!G.holding) return;
    G.holding = 0;
    if (G.q_gen != G.q_seen) return;   /* dropped meanwhile */
    __sync_synchronize();
    G.qr++;
}
