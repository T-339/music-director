/* song.c: Music Director Lite's Song tab and the WAV (milestone M4).
 *
 * The song's parts in order (the song line: A, B, C... as recorded on Pads), each a row with a stripe for each pad it
 * plays, in that pad's part colour, bar by bar. Start plays the whole song, A on a part plays the song from there, X
 * takes a part out of the song (X again to be sure), with a playhead. The last row, Make WAV, saves the song as a WAV:
 * the song is saved first, then played offline by an engine and player of their own on a thread below the sound
 * (md_render: the chip takes as long as it needs, and the sound you hear never waits for it), 16-bit stereo at 32 kHz,
 * into the Music folder the full app uses (Music/lite-001.wav ...), after checking there's room. It's written as
 * "<name>.part" and renamed when whole, so B (cancel) or a power cut leaves no half file. The progress and the song's
 * waveform, drawing in left to right, are redrawn about once a second. Y then plays the WAV back. Plain C99. */
#define _GNU_SOURCE
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include "lite.h"

#define RATE 32000
#define ROW0 (BODY_Y + 22)
#define RH 22
#define NVIS 7                 /* rows shown at once (the Make WAV row among them) */
#define LX 44                  /* the stripes */
#define LW (W - 8 - LX)
#define NCOL 240               /* the waveform's columns */
#define WX 40
#define WY (BODY_Y + 46)
#define WH 64

typedef struct { int nrows, bars, colour[6]; unsigned parts[6]; unsigned char grid[6 * 64]; } SecView;   /* a row for each pad that played */

static struct {
    int sel, top;
    int nb, bars[64], start[64];   /* the song line: its blocks, their bars and the bar each starts on */
    char blk[65];
    SecView sec[8]; char secname[9];
    int total, maxbars;
    float bpm;
    int ask_x; double ask_t;
    int ph_block, ph_px;           /* the playhead as drawn */
    int playing;
} SG = { .ask_x = -1, .ph_block = -1, .ph_px = -1 };

/* the WAV being made, by its own thread */
static struct {
    pthread_t th;
    pthread_mutex_t mx;
    int state;                     /* 0 none, 1 making, 2 saved, 3 cancelled or failed: only the main thread changes it */
    int result;                    /* the thread's answer when it ends (2 saved, 3 failed), under mx */
    volatile int cancel;
    long done, total;              /* frames */
    int ncol;                      /* waveform columns done */
    unsigned char peak[NCOL];      /* each column's peak, 0..WH/2 */
    char path[1200], part[1210], name[24], err[96];
    char *text; size_t len;
    double t0, secs, drawn_t;
    double pace;                   /* MD_WAV_PACE: at most this many seconds of sound a second (the tests, to see it draw in and cancel it) */
    int drawn_cols, drawn_pct;
} EX = { .mx = PTHREAD_MUTEX_INITIALIZER };

static int row_y(int r) { return ROW0 + (r - SG.top) * RH; }
static void mark_rows(void) { lite_mark(0, BODY_Y, W, ROW0 - BODY_Y + NVIS * RH); }   /* the heading (playing or not) and the rows */

/* ------------------------------------------------------------------ the song as rows */

static SecView *sec_of(char c) { char *p = strchr(SG.secname, c); return p && c ? &SG.sec[p - SG.secname] : NULL; }

void song_refresh(void)
{
    MdSong *s = lite_song();
    MdSongInfo inf;
    int i, k;
    memset(SG.sec, 0, sizeof SG.sec);
    SG.nb = SG.total = 0; SG.maxbars = 1; SG.blk[0] = SG.secname[0] = 0;
    if (!s) return;
    md_song_info(s, &inf);
    SG.bpm = inf.bpm > 20 ? inf.bpm : 100;
    snprintf(SG.secname, sizeof SG.secname, "%s", inf.sections);
    for (i = 0; inf.sections[i] && i < 8; i++) {
        MdCellRow rows[6];
        SecView *v = &SG.sec[i];
        int nr = md_song_cell_rows(s, inf.sections[i], rows, 6);
        v->bars = inf.section_bars[i] > 64 ? 64 : inf.section_bars[i];
        v->nrows = nr < 0 ? 0 : nr > 6 ? 6 : nr;
        for (k = 0; k < v->nrows; k++) {   /* each row's parts: the pad's (a catch), its one part, or the drum machine */
            int j, nth = 0;
            v->colour[k] = rows[k].drums ? 0 : rows[k].colour;
            for (j = 0; j < k; j++) nth += !rows[j].drums && rows[j].lane < 0 && rows[j].name && rows[k].name && !strcmp(rows[j].name, rows[k].name);
            v->parts[k] = rows[k].drums ? 1u : rows[k].lane >= 0 ? 1u << rows[k].lane : pads_parts_of(rows[k].name, nth);
            if (!(v->parts[k] & ((1u << NPART) - 1))) v->parts[k] = 1u << (v->colour[k] >= 0 && v->colour[k] < NPART ? v->colour[k] : 0);
        }
        if (v->nrows && v->bars) md_song_cell_grid(s, inf.sections[i], 0, v->bars, v->grid, 6);
    }
    for (i = 0; inf.order[i] && i < 64; i++) {
        SecView *v = sec_of(inf.order[i]);
        SG.blk[i] = inf.order[i];
        SG.bars[i] = v ? v->bars : 0;
        SG.start[i] = SG.total;
        SG.total += SG.bars[i];
        if (SG.bars[i] > SG.maxbars) SG.maxbars = SG.bars[i];
    }
    SG.blk[i] = 0;
    SG.nb = i;
    if (SG.sel > SG.nb) SG.sel = SG.nb;
    lite_mark_all();
}

void song_init(void) { song_refresh(); }

int song_blocks(void) { return SG.nb; }

/* ------------------------------------------------------------------ playing it */

static void play_from(int block, double t)
{
    MdPlayer *p = lite_player();
    if (!p) return;
    if (!SG.nb) { lite_toast("No song yet: R1 on Pads records it", t); return; }
    comp_stop();
    lite_band_stop();
    lite_wav_stop();
    lite_lock(); md_player_song(p, block); lite_unlock();
    SG.playing = 1;
    lite_log("song: playing from part %d (%c)", block + 1, SG.blk[block]);
    mark_rows(); lite_mark(0, H - HINT_H, W, HINT_H);
}

static void stop_song(void)
{
    if (!lite_player()) return;
    lite_lock(); md_player_stop(lite_player()); lite_unlock();
    SG.playing = 0;
    lite_log("song: stopped");
    mark_rows(); lite_mark(0, H - HINT_H, W, HINT_H);
}

/* ------------------------------------------------------------------ the WAV */

static void *export_run(void *arg)
{
    char err[160];
    MdSong *s;
    MdEngine *e = NULL;
    MdPlayer *p = NULL;
    MdSongInfo inf;
    FILE *f = NULL;
    float *buf = NULL;
    int16_t *s16 = NULL;
    long done = 0, total;
    float colpk = 0;
    MdStats st;
    int fx_most = 0;
    int col = 0, ok = 0;
    struct timespec t_start;
    (void)arg;
    clock_gettime(CLOCK_MONOTONIC, &t_start);
    if (setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 19) != 0) lite_log("wav: could not lower the thread");
    if (!(s = md_song_load(EX.text, EX.len, err, sizeof err))) { snprintf(EX.err, sizeof EX.err, "the song didn't load"); lite_log("wav: %s", err); goto out; }
    md_song_set_rec_loops(s, 0);
    md_song_info(s, &inf);
    total = EX.total;
    if (!(e = md_create(RATE, 64, 4242u)) || !(p = md_player_new(e, s, 1u))
        || !(buf = (float *)malloc(sizeof(float) * 2 * 1024)) || !(s16 = (int16_t *)malloc(sizeof(int16_t) * 2 * 1024))) {
        snprintf(EX.err, sizeof EX.err, "out of memory"); goto out;
    }
    md_set_output(e, 1, 0);   /* the handheld's own last stage, as heard */
    if (md_fx_reserve(e)) lite_log("wav: no memory for the effects, so they're left out");   /* else every one, no limit */
    md_player_song(p, 0);
    if (!(f = fopen(EX.part, "wb"))) { snprintf(EX.err, sizeof EX.err, "couldn't make the file"); lite_log("wav: %s: %s", EX.part, strerror(errno)); goto out; }
    {   /* the header, with the sizes it will have */
        unsigned long data = (unsigned long)total * 4;
        unsigned char h[44];
        memcpy(h, "RIFF", 4); memcpy(h + 8, "WAVEfmt ", 8); memcpy(h + 36, "data", 4);
        h[4] = (unsigned char)(data + 36); h[5] = (unsigned char)((data + 36) >> 8); h[6] = (unsigned char)((data + 36) >> 16); h[7] = (unsigned char)((data + 36) >> 24);
        h[16] = 16; h[17] = h[18] = h[19] = 0; h[20] = 1; h[21] = 0; h[22] = 2; h[23] = 0;
        h[24] = (unsigned char)RATE; h[25] = (unsigned char)(RATE >> 8); h[26] = (unsigned char)(RATE >> 16); h[27] = 0;
        h[28] = (unsigned char)(RATE * 4); h[29] = (unsigned char)(RATE * 4 >> 8); h[30] = (unsigned char)(RATE * 4 >> 16); h[31] = 0;
        h[32] = 4; h[33] = 0; h[34] = 16; h[35] = 0;
        h[40] = (unsigned char)data; h[41] = (unsigned char)(data >> 8); h[42] = (unsigned char)(data >> 16); h[43] = (unsigned char)(data >> 24);
        if (fwrite(h, 1, 44, f) != 44) { snprintf(EX.err, sizeof EX.err, "couldn't write (card full?)"); goto out; }
    }
    while (done < total && !EX.cancel) {
        int n = total - done > 1024 ? 1024 : (int)(total - done), i;
        md_player_run(p, md_time(e) + 0.25);
        md_render(e, buf, n);
        md_stats(e, &st);
        if (st.fx_live > fx_most) fx_most = st.fx_live;
        md_output(e, buf, s16, n);
        if (fwrite(s16, 4, (size_t)n, f) != (size_t)n) { snprintf(EX.err, sizeof EX.err, "couldn't write (card full?)"); goto out; }
        for (i = 0; i < n; i++) {   /* the waveform: each column's peak */
            float a = (float)abs(s16[2 * i]), b = (float)abs(s16[2 * i + 1]);
            if (a > colpk) colpk = a;
            if (b > colpk) colpk = b;
            if ((done + i + 1) * NCOL / total > col && col < NCOL) {
                int hgt = (int)(colpk / 32768.0f * (WH / 2) + 0.5f);
                EX.peak[col] = (unsigned char)(hgt > WH / 2 ? WH / 2 : hgt < 1 ? 1 : hgt);
                col++; colpk = 0;
            }
        }
        done += n;
        pthread_mutex_lock(&EX.mx); EX.done = done; EX.ncol = col; pthread_mutex_unlock(&EX.mx);
        if (EX.pace > 0) {
            struct timespec now, ts;
            double el;
            clock_gettime(CLOCK_MONOTONIC, &now);
            el = (now.tv_sec - t_start.tv_sec) + (now.tv_nsec - t_start.tv_nsec) / 1e9;
            el = (double)done / RATE / EX.pace - el;
            if (el > 0) { ts.tv_sec = (time_t)el; ts.tv_nsec = (long)((el - (double)ts.tv_sec) * 1e9); nanosleep(&ts, NULL); }
        }
    }
    if (EX.cancel) goto out;
    md_stats(e, &st);
    lite_log("wav: effects: up to %d working at once, %lu left out", fx_most, (unsigned long)st.fx_skipped);
    if (fflush(f) || fsync(fileno(f))) { snprintf(EX.err, sizeof EX.err, "couldn't write (card full?)"); goto out; }
    fclose(f); f = NULL;
    if (rename(EX.part, EX.path)) { snprintf(EX.err, sizeof EX.err, "couldn't name the file"); goto out; }
    sync();
    ok = 1;
out:
    if (f) fclose(f);
    if (!ok) remove(EX.part);   /* cancelled or failed: no half file left */
    free(buf); free(s16);
    if (p) md_player_free(p);
    if (e) md_destroy(e);
    if (s) md_song_free(s);
    pthread_mutex_lock(&EX.mx);
    EX.result = ok ? 2 : 3;
    if (EX.cancel && !ok) snprintf(EX.err, sizeof EX.err, "cancelled");
    pthread_mutex_unlock(&EX.mx);
    return NULL;
}

/* the next free Music/lite-NNN.wav */
static int next_name(const char *dir)
{
    int i;
    for (i = 1; i < 1000; i++) {
        char p[1200];
        struct stat st;
        snprintf(p, sizeof p, "%s/lite-%03d.wav", dir, i);
        if (stat(p, &st)) return i;
    }
    return 999;
}

static long wav_frames(void)
{
    MdSongInfo inf;
    md_song_info(lite_song(), &inf);
    return (long)((0.12 + inf.song_bars * 16 * 15.0 / (inf.bpm > 20 ? inf.bpm : 100) + 2.5) * RATE);
}

static void export_start(double t)
{
    char dir[1100], msg[96];
    struct statvfs fs;
    long frames;
    double need;
    size_t len;
    const char *text;
    if (EX.state == 1) return;
    if (!SG.nb || !lite_song()) { lite_toast("No song yet: R1 on Pads records it", t); return; }
    if (SG.playing) stop_song();
    lite_wav_stop();
    lite_save_now("before the WAV");
    if (!(text = lite_song_text(&len))) { lite_toast("Couldn't save the song first", t); return; }
    frames = wav_frames();
    need = frames * 4.0 + 44 + 2e6;
    snprintf(dir, sizeof dir, "%s/Music", lite_home());
    mkdir(dir, 0755);
    if (!statvfs(dir, &fs) && (double)fs.f_bavail * fs.f_frsize < need) {   /* room first */
        snprintf(msg, sizeof msg, "Not enough room on the card: %.1f MB needed", need / 1e6);
        lite_toast(msg, t);
        lite_log("wav: %s (%.1f MB free)", msg, (double)fs.f_bavail * fs.f_frsize / 1e6);
        return;
    }
    free(EX.text);
    if (!(EX.text = (char *)malloc(len + 1))) return;
    memcpy(EX.text, text, len + 1); EX.len = len;
    snprintf(EX.name, sizeof EX.name, "lite-%03d.wav", next_name(dir));
    snprintf(EX.path, sizeof EX.path, "%s/%s", dir, EX.name);
    snprintf(EX.part, sizeof EX.part, "%s.part", EX.path);
    memset(EX.peak, 0, sizeof EX.peak);
    EX.done = 0; EX.total = frames; EX.ncol = 0; EX.cancel = 0; EX.err[0] = 0;
    EX.t0 = t; EX.drawn_t = t; EX.drawn_cols = -1; EX.drawn_pct = -1;
    EX.secs = (double)frames / RATE;
    EX.pace = getenv("MD_WAV_PACE") ? atof(getenv("MD_WAV_PACE")) : 0;
    EX.state = 1; EX.result = 0;
    if (pthread_create(&EX.th, NULL, export_run, NULL) != 0) { EX.state = 0; lite_toast("Couldn't start making the WAV", t); return; }
    lite_log("wav: making Music/%s, %.1f s, %.1f MB", EX.name, EX.secs, frames * 4.0 / 1e6);
    lite_mark_all();
}

static void export_cancel(double t)
{
    if (EX.state != 1) return;
    EX.cancel = 1;
    pthread_join(EX.th, NULL);
    if (EX.result == 2) remove(EX.path);   /* it had just finished: B still means no WAV */
    EX.state = 3;
    lite_log("wav: cancelled (no file left: %s)", access(EX.part, F_OK) && access(EX.path, F_OK) ? "none there" : "ONE IS THERE");
    lite_toast("WAV cancelled", t);
    lite_mark_all();
}

int song_exporting(void) { return EX.state == 1; }
const char *song_wav_name(void) { return EX.state == 2 ? EX.name : NULL; }

/* ------------------------------------------------------------------ buttons and the tick */

void song_press(int b, double t)
{
    int old = SG.sel;
    if (EX.state == 1) { if (b == B_B) export_cancel(t); return; }
    if (b == B_B && EX.state >= 2) { EX.state = 0; lite_wav_stop(); lite_mark_all(); return; }
    if (b == B_UP && SG.sel > 0) SG.sel--;
    else if (b == B_DOWN && SG.sel < SG.nb) SG.sel++;
    if (SG.sel != old) {
        if (SG.sel < SG.top) SG.top = SG.sel;
        if (SG.sel >= SG.top + NVIS) SG.top = SG.sel - NVIS + 1;
        SG.ask_x = -1;
        mark_rows(); lite_mark(0, H - HINT_H, W, HINT_H);
        return;
    }
    if (SG.sel == SG.nb) {   /* Make WAV */
        if (b == B_A) export_start(t);
        else if (b == B_Y && EX.state == 2) {
            if (SG.playing) stop_song();
            if (lite_wav_playing()) lite_wav_stop();
            else if (!lite_wav_play(EX.path)) lite_toast("Couldn't play the WAV", t);
            else lite_tip_done(TIP_WAV);
            lite_mark_all();
        }
        return;
    }
    if (b == B_A) play_from(SG.sel, t);
    else if (b == B_X) {
        char msg[48];
        if (SG.ask_x != SG.sel || t - SG.ask_t > 2) {
            SG.ask_x = SG.sel; SG.ask_t = t;
            snprintf(msg, sizeof msg, "X again takes part %c out", SG.blk[SG.sel]);
            lite_toast(msg, t);
            return;
        }
        SG.ask_x = -1;
        if (SG.playing) stop_song();
        lite_lock(); md_song_line_remove(lite_song(), SG.sel); lite_unlock();
        lite_log("song: part %d (%c) taken out", SG.sel + 1, SG.blk[SG.sel]);
        snprintf(msg, sizeof msg, "Part %c taken out", SG.blk[SG.sel]);
        lite_toast(msg, t);
        lite_save_soon(t);
        song_refresh();
    }
}

void song_start(double t)   /* Start: play the song from the start, or stop it */
{
    if (EX.state == 1) return;
    if (lite_wav_playing()) { lite_wav_stop(); lite_mark_all(); return; }
    if (SG.playing) stop_song(); else play_from(0, t);
}

int song_tick(double t)
{
    MdPlayerState ps;
    int moving = 0, blk = -1, px = -1;
    if (EX.state == 1) {   /* the progress and waveform, about once a second */
        int st, cols;
        long done;
        pthread_mutex_lock(&EX.mx); st = EX.result ? EX.result : 1; cols = EX.ncol; done = EX.done; pthread_mutex_unlock(&EX.mx);
        if (st != 1) {
            pthread_join(EX.th, NULL);
            EX.state = st;
            if (st == 2) {
                char msg[96];
                lite_log("wav: saved Music/%s (%.1f s of sound in %.1f s)", EX.name, EX.secs, t - EX.t0);
                snprintf(msg, sizeof msg, "Saved to SD card: Music/%s", EX.name);
                lite_toast(msg, t);
                lite_tip_done(TIP_SONG);
            } else { lite_log("wav: failed: %s", EX.err); lite_toast(EX.err[0] ? EX.err : "The WAV failed", t); }
            lite_mark_all();
            return 0;
        }
        if (t - EX.drawn_t >= 1.0 && (cols != EX.drawn_cols || (int)(100 * done / EX.total) != EX.drawn_pct)) {
            EX.drawn_t = t; EX.drawn_cols = cols; EX.drawn_pct = (int)(100 * done / EX.total);
            if (Lite.tab == T_SONG && !Lite.help) lite_mark(0, BODY_Y + 20, W, BODY_H - 20);
        }
        return 1;
    }
    if (!lite_player()) return 0;
    lite_lock(); md_player_state(lite_player(), &ps); lite_unlock();
    if (SG.playing && !ps.song_on) { SG.playing = 0; mark_rows(); lite_mark(0, H - HINT_H, W, HINT_H); }
    if (lite_wav_playing() != (EX.drawn_pct == -2)) { EX.drawn_pct = lite_wav_playing() ? -2 : -3; lite_mark_all(); }
    if (lite_wav_playing() && Lite.tab == T_SONG && EX.state == 2) {   /* the WAV's playhead over its waveform */
        int x = WX + (Lite.still ? 0 : (int)(lite_wav_pos() * NCOL));
        if (x != EX.drawn_cols) { EX.drawn_cols = x; lite_mark(WX - 1, WY - 2, NCOL + 3, WH + 4); }
    }
    if (Lite.tab != T_SONG || Lite.help) return moving;
    if (SG.playing && ps.song_on && ps.block >= 0 && ps.block < SG.nb) {
        double hs = Lite.still ? -1 : lite_heard_step(), frac = hs >= 0 ? fmod(hs, 16.0) / 16.0 : 0;
        int bar = Lite.still ? 0 : ps.item - SG.start[ps.block], pxb = LW / (SG.maxbars ? SG.maxbars : 1);
        if (pxb > 60) pxb = 60;
        if (bar < 0) bar = 0;
        blk = ps.block;
        px = LX + (int)((bar + frac) * pxb);
        if (Lite.still) blk = 0;
    }
    if (blk != SG.ph_block || px != SG.ph_px) {
        if (SG.ph_block >= 0) lite_mark(SG.ph_px - 1, row_y(SG.ph_block), 3, RH);
        if (blk >= 0) lite_mark(px - 1, row_y(blk), 3, RH);
        SG.ph_block = blk; SG.ph_px = px;
    }
    if (SG.ask_x >= 0 && t - SG.ask_t > 2) SG.ask_x = -1;
    return moving;
}

/* ------------------------------------------------------------------ drawing */

static void draw_wav(UiCanvas *c)
{
    char s[128];
    int i, cols, pct, st;
    long done;
    pthread_mutex_lock(&EX.mx); cols = EX.ncol; done = EX.done; pthread_mutex_unlock(&EX.mx);
    st = EX.state;
    if (st == 1) cols = EX.drawn_cols < 0 ? 0 : EX.drawn_cols;   /* as of the last redraw (once a second) */
    pct = st == 1 ? (EX.drawn_pct < 0 ? 0 : EX.drawn_pct) : 100;
    (void)done;
    if (!lite_vis(c, 0, BODY_Y + 20, W, BODY_H - 20)) return;
    ui_round(c, 8, BODY_Y + 22, W - 16, BODY_H - 26, 3, C_PANEL);
    ui_rframe(c, 8, BODY_Y + 22, W - 16, BODY_H - 26, 1, st == 2 ? C_GOLD : C_EDGE);
    if (st == 1) snprintf(s, sizeof s, "Making the WAV: %d%%", pct);
    else if (st == 2) snprintf(s, sizeof s, "Saved to SD card");
    else snprintf(s, sizeof s, "No WAV made");
    ui_text(c, 16, BODY_Y + 26, F_B13B, st == 2 ? C_GOLD : C_CREAM, s);
    if (st == 2) {   /* a tick */
        int x = W - 34, y = BODY_Y + 30;
        for (i = 0; i < 5; i++) ui_fill(c, x + i, y + 5 + i, 2, 2, C_GOLD);
        for (i = 0; i < 9; i++) ui_fill(c, x + 4 + i, y + 9 - i, 2, 2, C_GOLD);
    }
    /* the waveform, drawing in as it's made: each column in the colour of the song's part playing there */
    ui_fill(c, WX - 1, WY - 1, NCOL + 2, WH + 2, ui_mix(C_BG, C_PANEL, 50));
    ui_fill(c, WX, WY + WH / 2, NCOL, 1, C_EDGE);
    for (i = 0; i < (st == 2 ? NCOL : cols) && i < NCOL; i++) {
        int h = EX.peak[i];
        double bar = ((double)i / NCOL * EX.secs - 0.12) / (240.0 / SG.bpm);
        uint32_t col = bar < SG.total ? C_CREAM : C_DIM;   /* the song, then the sound dying away */
        ui_fill(c, WX + i, WY + WH / 2 - h, 1, 2 * h, col);
    }
    if (lite_wav_playing() && st == 2) ui_fill(c, WX + (Lite.still ? 0 : (int)(lite_wav_pos() * NCOL)), WY - 1, 1, WH + 2, C_GOLD);
    if (st == 1) {   /* the progress bar */
        ui_round(c, WX, WY + WH + 8, NCOL, 8, 2, ui_mix(C_BG, C_PANEL, 50));
        ui_round(c, WX, WY + WH + 8, NCOL * pct / 100, 8, 2, C_GOLD);
        snprintf(s, sizeof s, "Music/%s " UI_MID " %d:%02d of sound", EX.name, (int)EX.secs / 60, (int)EX.secs % 60);
        ui_text(c, WX, WY + WH + 22, F_B10S, C_DIM, s);
    } else if (st == 2) {
        snprintf(s, sizeof s, "Music/%s", EX.name);
        ui_text(c, WX, WY + WH + 8, F_B15B, C_CREAM, s);
        snprintf(s, sizeof s, "%d:%02d, 16-bit stereo, 32 kHz", (int)EX.secs / 60, (int)EX.secs % 60);
        ui_text(c, WX, WY + WH + 28, F_B10S, C_DIM, s);
    } else ui_text(c, WX, WY + WH + 8, F_B11S, C_DIM, EX.err[0] ? EX.err : "");
}

static void draw_row(UiCanvas *c, int r)
{
    char s[48];
    int y = row_y(r), sel = r == SG.sel, k, b, pxb = LW / (SG.maxbars ? SG.maxbars : 1);
    if (r < SG.top || r >= SG.top + NVIS || !lite_vis(c, 4, y, W - 8, RH)) return;
    if (pxb > 60) pxb = 60;
    ui_round(c, 4, y, W - 8, RH - 2, 3, sel ? C_PANEL2 : C_PANEL);
    if (sel) ui_rframe(c, 4, y, W - 8, RH - 2, 1, C_CREAM);
    if (r == SG.nb) {   /* the last row: Make WAV */
        long fr = SG.nb ? wav_frames() : 0;
        ui_text(c, 12, y + lite_dy(F_B11B, RH - 2), F_B11B, SG.nb ? C_GOLD : C_FAINT, "Make WAV");
        if (EX.state == 2) snprintf(s, sizeof s, "saved: Music/%.15s", EX.name);
        else if (SG.nb) snprintf(s, sizeof s, "about %d:%02d, %.1f MB", (int)(fr / RATE) / 60, (int)(fr / RATE) % 60, fr * 4.0 / 1e6);
        else snprintf(s, sizeof s, "record a song on Pads first");
        ui_text_right(c, W - 12, y + lite_dy(F_B10S, RH - 2), F_B10S, C_DIM, s);
        return;
    }
    {
        SecView *v = sec_of(SG.blk[r]);
        ui_round(c, 9, y + 3, 15, RH - 8, 2, C_CREAM);
        snprintf(s, sizeof s, "%c", SG.blk[r]);
        ui_text(c, 9 + (15 - ui_text_w(F_B11B, s)) / 2, y + 3 + lite_dy(F_B11B, RH - 8), F_B11B, C_DARK, s);
        snprintf(s, sizeof s, "%d", SG.bars[r]);
        ui_text_right(c, LX - 4, y + lite_dy(F_B9M, RH - 2), F_B9M, C_DIM, s);
        ui_fill(c, LX, y + 3, SG.bars[r] * pxb, RH - 8, ui_mix(C_BG, C_PANEL, 50));
        for (b = 1; b < SG.bars[r]; b++) ui_fill(c, LX + b * pxb, y + 3, 1, RH - 8, C_EDGE);
        if (v) for (k = 0; k < v->nrows; k++) {   /* a stripe for each pad, bar by bar, split into its parts' colours */
            int sy = y + 4 + k * (RH - 10) / v->nrows, sh = (k + 1) * (RH - 10) / v->nrows - k * (RH - 10) / v->nrows, np = 0, j, q;
            for (j = 0; j < NPART; j++) np += v->parts[k] >> j & 1;
            if (sh < 1) sh = 1;
            if (np < 1) np = 1;
            for (b = 0; b < v->bars; b++) if (v->grid[k * v->bars + b] == 1 || v->grid[k * v->bars + b] == 2)
                for (j = 0, q = 0; j < NPART; j++) if (v->parts[k] >> j & 1) {
                    int x0 = LX + b * pxb + 1 + q * (pxb - 1) / np, x1 = LX + b * pxb + 1 + (q + 1) * (pxb - 1) / np;
                    ui_fill(c, x0, sy, x1 - x0, sh > 1 ? sh - 1 : 1, LITE_PART[j].col);
                    q++;
                }
        }
        if (SG.ph_block == r && SG.ph_px >= 0) ui_fill(c, SG.ph_px, y + 1, 1, RH - 4, C_CREAM);
    }
}

void song_draw(UiCanvas *c)
{
    char s[64];
    int r;
    if (lite_vis(c, 0, BODY_Y, W, 20)) {
        int secs = (int)(SG.total * 4 * 60.0 / SG.bpm);
        ui_text(c, 10, BODY_Y + 3, F_B13B, C_GOLD, "Your song");
        if (SG.nb) snprintf(s, sizeof s, "%s%d part%s " UI_MID " %d bars " UI_MID " %d:%02d", SG.playing ? "playing " UI_MID " " : "",
                            SG.nb, SG.nb == 1 ? "" : "s", SG.total, secs / 60, secs % 60);
        else snprintf(s, sizeof s, "empty");
        ui_text_right(c, W - 10, BODY_Y + 6, F_B10S, SG.playing ? C_GOLD : C_DIM, s);
    }
    if (EX.state && SG.sel == SG.nb) { draw_wav(c); return; }
    if (!SG.nb && lite_vis(c, 0, ROW0, W, RH * 3)) {
        ui_wrap(c, 14, ROW0 + RH + 6, W - 28, 3, F_B11M, C_DIM, "Nothing recorded yet. On Pads, R1 records: start and stop pads, then R1 again. Each take is a part of the song.");
    }
    for (r = SG.top; r <= SG.nb && r < SG.top + NVIS; r++) draw_row(c, r);
}

const char *song_hints(char *h, size_t n)
{
    if (EX.state == 1) snprintf(h, n, UI_EM "B" UI_EN " cancel");
    else if (SG.sel == SG.nb && EX.state == 2) snprintf(h, n, UI_EM "Y" UI_EN " %s|" UI_EM "A" UI_EN " make another|" UI_EM "B" UI_EN " back to the song", lite_wav_playing() ? "stop it" : "play the WAV");
    else if (SG.sel == SG.nb) snprintf(h, n, UI_EM "A" UI_EN " make the WAV|" UI_EM UI_TRU UI_EN " the parts|" UI_EM "Start" UI_EN " %s", SG.playing ? "stop" : "play the song");
    else snprintf(h, n, UI_EM "Start" UI_EN " %s|" UI_EM "A" UI_EN " play from here|" UI_EM "X" UI_EN " take out|" UI_EM UI_TRD UI_EN " Make WAV", SG.playing ? "stop" : "play the song");
    return h;
}

const char *song_screen_name(void) { return EX.state == 1 ? "Song WAV" : "Song"; }

void song_free(void)
{
    if (EX.state == 1) { EX.cancel = 1; pthread_join(EX.th, NULL); EX.state = 3; remove(EX.part); }
    free(EX.text); EX.text = NULL;
}
