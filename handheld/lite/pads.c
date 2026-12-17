/* pads.c: Music Director Lite's Pads tab and recording the song (milestone M3).
 *
 * The 4 x 4 pads. A on an empty pad puts the catch Compose shows there, with only the parts kept in Compose (and its
 * edits): the pad gets its own copy (md_song_pad_overwrite with the kept notes, then taken off the shelf with
 * md_song_delete_catch), so changing what the catch keeps afterwards doesn't change a pad already made. A on a pad
 * starts or stops it on the bar, Y straight away, X clears it (X again to be sure). Starting a pad stops the band, so
 * what is heard is what the song records. Start stops all the pads (or, with none playing, starts the picked one).
 *
 * L1 records the song: a big 4-3-2-1 count-in over the bar before (when pads are playing; with nothing playing the
 * recording waits for the first pad), then a red border pulsing on each bar. L1 again stops it, and the take becomes
 * the song's next part (a section of its own: A, B, C...), in md-core's three steps so the sound isn't held up.
 *
 * Motion: playing pads breathe on the beat, a line round each shows where its loop is, a pad waiting for the bar
 * blinks on the beat, a new pad drops in. Calm keeps the loop lines only. Plain C99. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lite.h"

#define NPAD 16
#define PX0 6
#define PY0 (BODY_Y + 4)
#define PW 56
#define PH 44
#define PG 4
#define RPX 248                /* the panel on the right */
#define RPW (W - RPX - 4)
#define DROP_S 0.28
#define CLEAR_S 2.0

typedef struct { int has, ci, loop, nparts; unsigned parts; char name[40]; } PadView;

static struct {
    PadView v[NPAD];
    int sel;
    unsigned playing, queued;
    int pad_start[NPAD];
    double drop_t[NPAD];
    int ring_px[NPAD], breath[NPAD], blink[NPAD];   /* as drawn */
    int clear_ask; double clear_t;
    /* recording the song: 0 no, 1 counting in, 2 recording (or waiting for a pad) */
    int rec, armed, target, count, pulse, recbars, recstate;
    char sec;
    double now;
} PD = { .clear_ask = -1, .count = -1 };

static int tile_x(int i) { return PX0 + (i % 4) * (PW + PG); }
static int tile_y(int i) { return PY0 + (i / 4) * (PH + PG); }
static void mark_tile(int i) { lite_mark(tile_x(i) - 2, tile_y(i) - 2, PW + 4, PH + 4); }
static void mark_panel(void) { lite_mark(RPX, BODY_Y, RPW + 4, BODY_H); }
static void mark_hints(void) { lite_mark(0, H - HINT_H, W, HINT_H); }
static void mark_border(void)
{
    lite_mark(2, BODY_Y + 1, 244, 3); lite_mark(2, PY0 + 4 * PH + 3 * PG, 244, 3);
    lite_mark(2, BODY_Y + 1, 3, 4 * PH + 3 * PG + 6); lite_mark(243, BODY_Y + 1, 3, 4 * PH + 3 * PG + 6);
}
static double ease(double p) { p = p < 0 ? 0 : p > 1 ? 1 : p; return 1 - (1 - p) * (1 - p) * (1 - p); }

/* ------------------------------------------------------------------ what's on the pads */

/* the pads as the song has them: each one's catch, its name and the parts it plays (the lanes with notes) */
void pads_refresh(void)
{
    static MdNote ev[1024];
    MdSong *s = lite_song();
    int i, k;
    for (i = 0; i < NPAD; i++) {
        MdPadInfo pi;
        MdCatchInfo ci;
        MdCatchShape sh;
        PadView *v = &PD.v[i];
        int n;
        memset(v, 0, sizeof *v);
        v->ci = -1;
        if (!s || !md_song_pad(s, i, &pi) || pi.catch_index < 0 || !md_song_catch(s, pi.catch_index, &ci)) continue;
        v->has = 1; v->ci = pi.catch_index;
        snprintf(v->name, sizeof v->name, "%s", ci.name ? ci.name : "Catch");
        n = (int)strlen(v->name);
        if (n > 9 && !strcmp(v->name + n - 9, " (edited)")) v->name[n - 9] = 0;
        lite_lock();
        n = md_song_catch_notes(s, pi.catch_index, ev, 1024, &sh);
        lite_unlock();
        v->loop = sh.loop_len >= 4 ? sh.loop_len : (ci.bars > 0 ? ci.bars : 1) * 16;
        for (k = 0; k < (n > 1024 ? 1024 : n); k++) {
            int lane = ev[k].lane;
            if (lane < 0 || lane >= NPART || (pi.lane >= 0 && lane != pi.lane) || (pi.lane < 0 && !(ci.keep >> lane & 1))) continue;
            v->parts |= 1u << lane;
        }
        for (k = 0; k < NPART; k++) v->nparts += v->parts >> k & 1;
    }
}

void pads_init(void) { pads_refresh(); }

/* the parts of the nth pad (in pad order) whose catch is called name, or of the last one so called; 0 for none.
   The Song tab's rows name catches, not pads, and two pads can hold catches of the same name. */
unsigned pads_parts_of(const char *name, int nth)
{
    MdSong *s = lite_song();
    unsigned last = 0;
    int i;
    if (!s || !name) return 0;
    for (i = 0; i < NPAD; i++) {
        MdCatchInfo ci;
        if (!PD.v[i].has || !md_song_catch(s, PD.v[i].ci, &ci) || !ci.name || strcmp(ci.name, name)) continue;
        last = PD.v[i].parts;
        if (nth-- == 0) break;
    }
    return last;
}

int pads_recording(void) { return PD.rec; }
unsigned pads_parts(int pad) { return pad >= 0 && pad < NPAD && PD.v[pad].has ? PD.v[pad].parts : 0; }
int pads_catch(int pad) { return pad >= 0 && pad < NPAD && PD.v[pad].has ? PD.v[pad].ci : -1; }
int pads_playing(void) { return PD.playing != 0; }

static void pads_stop_others(void)   /* a pad starting: the band and a catch being listened to stop */
{
    comp_stop();
    lite_band_stop();
}

/* A on an empty pad: the catch Compose shows, with its kept parts (and edits), as the pad's own copy */
static void put_catch(int pad, double t)
{
    static MdNote kept[1024];
    MdSong *s = lite_song();
    int ci = comp_current(), n, ls = 0, ll = 0, p, nc, k;
    char msg[64];
    if (!s) return;
    if (ci < 0) { lite_toast("Catch something first: R1 on Band", t); return; }
    n = comp_kept_notes(ci, kept, 1024, &ls, &ll);
    if (n <= 0) { lite_toast("Its kept parts have no notes", t); return; }
    lite_lock();
    p = md_song_put_on_pad(s, ci);
    if (p >= 0 && p != pad) { md_song_swap_pads(s, p, pad); if (lite_player()) md_player_swap_pads(lite_player(), p, pad); }
    nc = p >= 0 ? md_song_pad_overwrite(s, lite_player(), pad, ci, kept, n, ls, ll) : -1;
    if (nc >= 0) { md_song_set_turn(s, pad, 0); md_song_delete_catch(s, nc); }   /* the pad's own copy, off the shelf */
    else if (p >= 0) { md_song_empty_pad(s, pad); if (lite_player()) md_player_pad_cleared(lite_player(), pad); }
    lite_unlock();
    if (nc < 0) { lite_toast(p < 0 ? "The pads are full: X clears one" : "Couldn't put it on the pad", t); return; }
    pads_refresh();
    PD.drop_t[pad] = lite_calm() ? 0 : t;
    for (k = 0; k < NPART; k++) if (PD.v[pad].parts >> k & 1) break;
    snprintf(msg, sizeof msg, "On pad %d: %s", pad + 1, PD.v[pad].nparts == 1 ? LITE_PART[k].name : PD.v[pad].name);
    lite_toast(msg, t);
    lite_log("pads: pad %d has %s, %d part%s (%s%s)", pad + 1, PD.v[pad].name, PD.v[pad].nparts, PD.v[pad].nparts == 1 ? "" : "s",
             PD.v[pad].nparts == 1 ? "only " : "", PD.v[pad].nparts == 1 ? LITE_PART[k].name : "kept parts");
    lite_save_soon(t);
    for (k = 0, nc = 0; k < NPAD; k++) nc += PD.v[k].has;
    lite_tip_done(nc >= 2 ? TIP_PAD2 : TIP_PAD1);
    mark_tile(pad); mark_panel(); mark_hints();
}

static void clear_pad(int pad, double t)
{
    char msg[48];
    if (!PD.v[pad].has) return;
    if (PD.clear_ask != pad || t - PD.clear_t > CLEAR_S) {
        PD.clear_ask = pad; PD.clear_t = t;
        snprintf(msg, sizeof msg, "X again clears pad %d", pad + 1);
        lite_toast(msg, t);
        return;
    }
    PD.clear_ask = -1;
    lite_lock();
    md_song_empty_pad(lite_song(), pad);
    if (lite_player()) md_player_pad_cleared(lite_player(), pad);
    lite_unlock();
    pads_refresh();
    snprintf(msg, sizeof msg, "Pad %d cleared", pad + 1);
    lite_toast(msg, t);
    lite_log("pads: pad %d cleared", pad + 1);
    lite_save_soon(t);
    mark_tile(pad); mark_panel(); mark_hints();
}

static void press_pad(int pad, int now, double t)
{
    MdPlayer *p = lite_player();
    if (!p || !PD.v[pad].has) return;
    if (!(PD.playing >> pad & 1)) pads_stop_others();
    lite_lock();
    if (now) md_player_pad_now(p, pad); else md_player_pad(p, pad);
    lite_unlock();
    lite_log("pads: pad %d %s%s", pad + 1, PD.playing >> pad & 1 ? "stops" : "starts", now ? " at once" : "");
    (void)t;
    mark_tile(pad); mark_panel();
}

/* ------------------------------------------------------------------ recording the song */

static char next_section(void)
{
    MdSongInfo inf;
    size_t n;
    md_song_info(lite_song(), &inf);
    n = strlen(inf.sections);
    return n < 8 ? (char)('A' + n) : 'H';
}

static void rec_begin(void)   /* md-core records from the next bar line (or the first pad, if nothing plays) */
{
    lite_lock();
    md_song_set_rec_loops(lite_song(), 0);
    md_player_record(lite_player(), PD.sec);
    lite_unlock();
    PD.armed = 1;
}

static void rec_finish(double t)
{
    MdTake *k;
    int bars = 0;
    char msg[64];
    lite_lock(); k = md_player_record_take(lite_player()); lite_unlock();
    PD.rec = 0; PD.armed = 0; PD.count = -1;
    if (k) {
        if (!md_song_take_prepare(lite_song(), k)) {
            lite_lock();
            if (!md_song_take_commit(lite_song(), lite_player(), k)) bars = md_take_bars(k);
            lite_unlock();
        }
        md_take_free(k);
    }
    if (bars > 0) {
        snprintf(msg, sizeof msg, "Song part %c: %d bar%s", PD.sec, bars, bars == 1 ? "" : "s");
        lite_log("pads: recorded song part %c, %d bars", PD.sec, bars);
        lite_save_soon(t);
        song_refresh();
        lite_tip_done(TIP_REC);
    } else snprintf(msg, sizeof msg, "Nothing recorded: no pad played");
    if (bars <= 0) lite_log("pads: recording stopped, nothing kept");
    lite_toast(msg, t);
    lite_mark_all();
}

void pads_l1(double t)
{
    MdPlayerState ps;
    if (!lite_player() || !lite_song()) { lite_toast("No sound", t); return; }
    if (PD.rec == 1) { PD.rec = 0; PD.count = -1; if (PD.armed) rec_finish(t); else { lite_toast("Not recording", t); lite_mark_all(); } return; }
    if (PD.rec == 2) { rec_finish(t); return; }
    PD.sec = next_section();
    lite_lock(); md_player_state(lite_player(), &ps); lite_unlock();
    PD.recbars = 0; PD.recstate = 0; PD.pulse = 0;
    if (ps.running && ps.pads_playing) {   /* a bar to count in over: from the next bar line, recording the bar after */
        double hs = lite_heard_step();
        PD.target = ((int)floor((hs < 0 ? ps.step : hs) / 16.0) + 2) * 16;
        PD.rec = 1; PD.armed = 0; PD.count = -1;
        lite_log("pads: counting in to record song part %c", PD.sec);
    } else {
        rec_begin();
        PD.rec = 2;
        lite_log("pads: recording song part %c, waiting for a pad", PD.sec);
        lite_toast("Recording: start a pad", t);
    }
    lite_mark_all();
}

/* ------------------------------------------------------------------ buttons and the tick */

void pads_press(int b, double t)
{
    int s = PD.sel, old = PD.sel;
    PD.now = t;
    if (b == B_UP && s >= 4) s -= 4;
    else if (b == B_DOWN && s < 12) s += 4;
    else if (b == B_LEFT && s % 4) s--;
    else if (b == B_RIGHT && s % 4 < 3) s++;
    if (s != old) { PD.sel = s; PD.clear_ask = -1; mark_tile(old); mark_tile(s); mark_panel(); mark_hints(); return; }
    if (b == B_A) { if (PD.v[s].has) press_pad(s, 0, t); else put_catch(s, t); }
    else if (b == B_Y) { if (PD.v[s].has) press_pad(s, 1, t); }
    else if (b == B_X) clear_pad(s, t);
    else if (b == B_B && PD.rec == 1) pads_l1(t);
    else if (b == B_B && PD.v[s].has) {   /* the pad's effects (effects.c): its parts, the same chains its catch brought */
        int lanes[NPART], nl = 0, k;
        for (k = 0; k < NPART; k++) if (PD.v[s].parts >> k & 1) lanes[nl++] = k;
        if (nl) fx_open(T_PADS, PD.v[s].ci, s, lanes, nl, 0, t);
        return;
    }
    mark_hints();
}

void pads_start(double t)   /* Start: the pads stop (all), or with none playing the picked one starts */
{
    MdPlayer *p = lite_player();
    if (!p) return;
    if (PD.playing || PD.queued) {
        lite_lock(); md_player_stop_pads(p); lite_unlock();
        lite_log("pads: stop all");
        lite_toast("All pads stop at the bar", t);
    } else if (PD.v[PD.sel].has) press_pad(PD.sel, 1, t);
    else lite_toast("No pad playing", t);
    mark_hints();
}

int pads_tick(double t)
{
    MdPlayerState ps;
    double hs, beat_ph = 0;
    int i, moving = 0, calm = lite_calm(), beat = 0;
    PD.now = t;
    if (!lite_player()) return 0;
    lite_lock(); md_player_state(lite_player(), &ps); lite_unlock();
    if (ps.pads_playing != PD.playing || ps.pads_queued != PD.queued) {
        for (i = 0; i < NPAD; i++) if (((ps.pads_playing ^ PD.playing) | (ps.pads_queued ^ PD.queued)) >> i & 1) mark_tile(i);
        PD.playing = ps.pads_playing; PD.queued = ps.pads_queued;
        mark_panel(); mark_hints();
    }
    memcpy(PD.pad_start, ps.pad_start, sizeof PD.pad_start);
    hs = Lite.still ? -1 : lite_heard_step();
    if (hs >= 0) { double b = hs / 4.0; beat = (int)floor(b); beat_ph = b - floor(b); }

    /* recording: the count-in, then md-core's state; a take that finished by itself is kept */
    if (PD.rec == 1) {
        double h = hs >= 0 ? hs : ps.step;
        int cnt = h >= PD.target - 16 ? 4 - (int)floor((h - (PD.target - 16)) / 4.0) : 5;
        if (!PD.armed && h >= PD.target - 16) rec_begin();
        if (cnt < 1) cnt = 1;   /* "1" stays until md-core is recording (or a bar on, if no pad plays: it then waits for one) */
        if (PD.armed && (ps.recording >= 2 || h >= PD.target + 16)) { PD.rec = 2; cnt = -1; lite_log("pads: recording song part %c", PD.sec); lite_mark_all(); }
        if (cnt != PD.count) { PD.count = cnt; lite_mark(PX0 + 70, PY0 + 55, 100, 80); mark_panel(); }
        moving = 1;
    }
    if (PD.rec == 2) {
        int st = ps.recording, bars = Lite.still ? 0 : ps.rec_bars, pulse = 0;
        if (st == 3) { rec_finish(t); return 1; }
        if (st == 2 && !Lite.still && hs >= 0) {   /* the border pulses as each bar starts */
            double bp = fmod(hs - ps.rec_from, 16.0) / 16.0;
            if (bp < 0) bp += 1;
            pulse = calm ? 0 : bp < 0.06 ? 2 : bp < 0.14 ? 1 : 0;
        }
        if (st != PD.recstate || bars != PD.recbars) { PD.recstate = st; PD.recbars = bars; mark_panel(); mark_hints(); mark_border(); }
        if (pulse != PD.pulse) { PD.pulse = pulse; mark_border(); }
    }

    if (Lite.tab != T_PADS || Lite.help) return moving;
    for (i = 0; i < NPAD; i++) {
        int ring = -1, br = 0, bl = 0;
        if (PD.drop_t[i] > 0) {
            if (t - PD.drop_t[i] < DROP_S + 0.06 && !calm) { mark_tile(i); moving = 1; } else { PD.drop_t[i] = 0; mark_tile(i); }
        }
        if (PD.v[i].has && (PD.playing >> i & 1)) {
            if (hs >= 0 && PD.v[i].loop > 0) {
                double pos = fmod(hs - PD.pad_start[i], PD.v[i].loop);
                if (pos < 0) pos += PD.v[i].loop;
                ring = (int)(pos / PD.v[i].loop * 2 * (PW + PH));
            } else ring = 0;
            if (!calm && hs >= 0) br = beat_ph < 0.15 ? 2 : beat_ph < 0.4 ? 1 : 0;
        }
        if (PD.queued >> i & 1) { bl = Lite.still || calm ? 1 : (beat % 2 == 0) + 1; moving = 1; }
        if (ring != PD.ring_px[i] || br != PD.breath[i] || bl != PD.blink[i]) {
            PD.ring_px[i] = ring; PD.breath[i] = br; PD.blink[i] = bl;
            mark_tile(i);
        }
    }
    if (PD.clear_ask >= 0 && t - PD.clear_t > CLEAR_S) PD.clear_ask = -1;
    return moving;
}

/* ------------------------------------------------------------------ drawing */

static void ring_draw(UiCanvas *c, int x, int y, int n, uint32_t col)   /* n pixels of the edge, clockwise from top-left */
{
    int seg[4] = { PW, PH, PW, PH }, k;
    for (k = 0; k < 4 && n > 0; k++) {
        int m = n < seg[k] ? n : seg[k];
        if (k == 0) ui_fill(c, x, y, m, 2, col);
        else if (k == 1) ui_fill(c, x + PW - 2, y, 2, m, col);
        else if (k == 2) ui_fill(c, x + PW - m, y + PH - 2, m, 2, col);
        else ui_fill(c, x, y + PH - m, 2, m, col);
        n -= m;
    }
}

static void draw_tile(UiCanvas *c, int i)
{
    const PadView *v = &PD.v[i];
    int x = tile_x(i), y = tile_y(i), w = PW, h = PH, sel = i == PD.sel, play = v->has && (PD.playing >> i & 1),
        wait = PD.queued >> i & 1, k, n, j;
    uint32_t first = C_EDGE;
    char s[24];
    if (!lite_vis(c, x - 2, y - 2, PW + 4, PH + 4)) return;
    if (PD.drop_t[i] > 0) {   /* dropping in: it grows into place from a little smaller and higher */
        double p = ease((PD.now - PD.drop_t[i]) / DROP_S);
        int dw = (int)lround((1 - p) * 10);
        x += dw; w -= 2 * dw; h -= 2 * dw; y += dw - (int)lround((1 - p) * 6);
    }
    for (k = 0; k < NPART; k++) if (v->parts >> k & 1) { first = LITE_PART[k].col; break; }
    if (!v->has) {
        ui_round(c, x, y, w, h, 3, C_BG);
        ui_dashed(c, x, y, w, h, sel ? C_DIM : C_EDGE);
        snprintf(s, sizeof s, "%d", i + 1);
        ui_text(c, x + (w - ui_text_w(F_B10S, s)) / 2, y + lite_dy(F_B10S, h), F_B10S, C_FAINT, s);
    } else {
        int pct = play ? (PD.breath[i] == 2 ? 46 : PD.breath[i] == 1 ? 36 : 28) : 14;
        ui_round(c, x, y, w, h, 3, ui_mix(first, C_PANEL, pct));
        for (k = 0, n = 0; k < NPART; k++) n += v->parts >> k & 1;   /* a stripe of each part's colour along the top */
        for (k = 0, j = 0; k < NPART && n; k++) if (v->parts >> k & 1) {
            int x0 = x + 4 + (w - 8) * j / n, x1 = x + 4 + (w - 8) * (j + 1) / n;
            ui_fill(c, x0, y + 4, x1 - x0, 5, LITE_PART[k].col);
            j++;
        }
        if (w > 40) {
            ui_text_fit(c, x + 4, y + 12, w - 8, F_B10B, C_CREAM, v->name);
            if (v->nparts == 1) { for (k = 0; k < NPART && !(v->parts >> k & 1); k++) {} snprintf(s, sizeof s, "%s", LITE_PART[k].name); }
            else snprintf(s, sizeof s, "%d parts", v->nparts);
            ui_text(c, x + 4, y + 26, F_B9M, play ? C_CREAM : C_DIM, s);
            if (wait) ui_text_right(c, x + w - 4, y + 26, F_B9B, PD.blink[i] == 2 ? C_GOLD : C_DIM, "waits");
        }
        if (play && PD.ring_px[i] >= 0) {   /* the loop line: round the edge as the loop plays */
            ui_rframe(c, x, y, w, h, 1, ui_mix(first, C_PANEL, 60));
            ring_draw(c, x, y, PD.ring_px[i] > 0 ? PD.ring_px[i] : 2, C_CREAM);
        } else if (wait) ui_rframe(c, x, y, w, h, 1, PD.blink[i] == 2 ? C_GOLD : C_EDGE);
    }
    if (sel) ui_rframe(c, tile_x(i) - 2, tile_y(i) - 2, PW + 4, PH + 4, 1, C_CREAM);
}

static void draw_panel(UiCanvas *c)
{
    const PadView *v = &PD.v[PD.sel];
    char s[64];
    int y = BODY_Y + 4, k;
    if (!lite_vis(c, RPX, BODY_Y, RPW + 4, BODY_H)) return;
    ui_round(c, RPX, y, RPW, 92, 3, C_PANEL);
    ui_rframe(c, RPX, y, RPW, 92, 1, C_EDGE);
    snprintf(s, sizeof s, "Pad %d", PD.sel + 1);
    ui_text(c, RPX + 6, y + 4, F_B11B, C_GOLD, s);
    if (v->has) {
        int yy = y + 21, shown = 0;
        ui_text_right(c, RPX + RPW - 5, y + 7, F_B9B, PD.playing >> PD.sel & 1 ? C_GOLD : C_DIM,
                      PD.queued >> PD.sel & 1 ? "waits" : PD.playing >> PD.sel & 1 ? "plays" : "stopped");
        ui_text_fit(c, RPX + 6, yy, RPW - 10, F_B10S, C_CREAM, v->name);
        yy += 15;
        for (k = 0; k < NPART; k++) if (v->parts >> k & 1) {   /* its parts, a line each (four, or three and "n more") */
            if (shown == 3 && v->nparts > 4) {
                snprintf(s, sizeof s, "and %d more", v->nparts - 3);
                ui_text(c, RPX + 14, yy, F_B9M, C_FAINT, s);
                break;
            }
            ui_round(c, RPX + 6, yy + 3, 5, 7, 1, LITE_PART[k].col);
            ui_text(c, RPX + 14, yy, F_B9M, C_DIM, LITE_PART[k].name);
            {
                int nf = fx_count(v->ci, k);
                if (nf) { snprintf(s, sizeof s, "FX %d", nf); ui_text_right(c, RPX + RPW - 5, yy, F_B9B, C_GOLD, s); }
            }
            yy += 11; shown++;
        }
    } else {
        ui_wrap(c, RPX + 6, y + 22, RPW - 10, 4, F_B9M, C_DIM, comp_current() >= 0 ? "Empty. A puts your catch here, with the parts you kept." : "Empty. Catch something on Band first (R1).");
    }
    y += 98;
    ui_round(c, RPX, y, RPW, 86, 3, C_PANEL);
    ui_rframe(c, RPX, y, RPW, 86, 1, PD.rec == 2 && PD.recstate == 2 ? C_RED : C_EDGE);
    if (PD.rec) {
        ui_round(c, RPX + 6, y + 6, 34, 15, 3, C_RED);
        ui_text(c, RPX + 11, y + 6 + lite_dy(F_B10B, 15), F_B10B, C_CREAM, "REC");
        snprintf(s, sizeof s, "Part %c", PD.sec);
        ui_text(c, RPX + 6, y + 26, F_B11B, C_CREAM, s);
        if (PD.rec == 1) snprintf(s, sizeof s, "counting in");
        else if (PD.recstate == 1) snprintf(s, sizeof s, "waits for a pad");
        else if (Lite.still) snprintf(s, sizeof s, "recording");
        else snprintf(s, sizeof s, "bar %d", PD.recbars + 1);
        ui_text(c, RPX + 6, y + 42, F_B10S, C_GOLD, s);
        ui_wrap(c, RPX + 6, y + 58, RPW - 10, 2, F_B9M, C_DIM, "R1 again stops");
    } else {
        MdSongInfo inf;
        int nb = 0;
        md_song_info(lite_song(), &inf);
        for (k = 0; inf.order[k]; k++) { int j; for (j = 0; inf.sections[j]; j++) if (inf.sections[j] == inf.order[k]) nb += inf.section_bars[j]; }
        ui_text(c, RPX + 6, y + 5, F_B11B, C_GOLD, "Song");
        snprintf(s, sizeof s, "%d part%s, %d bar%s", (int)strlen(inf.order), strlen(inf.order) == 1 ? "" : "s", nb, nb == 1 ? "" : "s");
        ui_text_fit(c, RPX + 6, y + 22, RPW - 10, F_B9M, C_CREAM, s);
        ui_wrap(c, RPX + 6, y + 38, RPW - 10, 4, F_B9M, C_DIM, "R1 records the pads into the song's next part.");
    }
}

void pads_draw(UiCanvas *c)
{
    int i;
    for (i = 0; i < NPAD; i++) draw_tile(c, i);
    draw_panel(c);
    if (PD.rec == 2 && PD.recstate == 2) {   /* the red border, brightest as each bar starts */
        uint32_t col = PD.pulse == 2 ? 0xFFFF6A4Au : PD.pulse == 1 ? C_RED : ui_mix(C_RED, C_MAROON, 55);
        int bw = 244, bh = 4 * PH + 3 * PG + 6;
        ui_fill(c, 2, BODY_Y + 1, bw, 2, col); ui_fill(c, 2, BODY_Y + 1 + bh - 2, bw, 2, col);
        ui_fill(c, 2, BODY_Y + 1, 2, bh, col); ui_fill(c, 2 + bw - 2, BODY_Y + 1, 2, bh, col);
    }
    if (PD.rec == 1 && PD.count >= 1 && lite_vis(c, PX0 + 70, PY0 + 55, 100, 80)) {   /* the count-in: big */
        char s[16];
        int bx = PX0 + 72, by = PY0 + 58;
        ui_round(c, bx, by, 96, 74, 4, 0xE0140E0Cu);
        ui_rframe(c, bx, by, 96, 74, 1, C_RED);
        if (PD.count <= 4) {
            snprintf(s, sizeof s, "%d", PD.count);
            ui_text(c, bx + (96 - ui_text_w(F_B26B, s)) / 2, by + 8, F_B26B, C_CREAM, s);
            ui_text(c, bx + (96 - ui_text_w(F_B9M, "recording from 1")) / 2, by + 52, F_B9M, C_DIM, "recording from 1");
        } else ui_text(c, bx + (96 - ui_text_w(F_B11B, "Get ready")) / 2, by + lite_dy(F_B11B, 74), F_B11B, C_CREAM, "Get ready");
    }
}

const char *pads_hints(char *h, size_t n)
{
    const PadView *v = &PD.v[PD.sel];
    if (PD.rec) snprintf(h, n, UI_EM "A" UI_EN " start / stop|" UI_EM "Y" UI_EN " at once|" UI_EM "R1" UI_EN " stop recording|" UI_EM "Start" UI_EN " stop all");
    else if (!v->has) snprintf(h, n, UI_EM "A" UI_EN " put your catch here|" UI_EM UI_PAD UI_EN " pick|" UI_EM "R1" UI_EN " record the song");
    else snprintf(h, n, UI_EM "A" UI_EN " %s on the bar|" UI_EM "Y" UI_EN " at once|" UI_EM "X" UI_EN " clear|" UI_EM "B" UI_EN " effects|" UI_EM "R1" UI_EN " record",
                  PD.playing >> PD.sel & 1 ? "stop" : "start");
    return h;
}
