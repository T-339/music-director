/* effects.c: Music Director Lite's Effects page (milestone FX).
 *
 * One page for a part's effects, opened from a part's row in Compose (Right) or from a pad on Pads (B). It shows the
 * chain md-core keeps on that part of that catch (md_song_catch_fx / md_song_set_catch_fx, saved as the catch's hhFx
 * field, which the phone ignores): a catch put on a pad takes its chain along, so the pad's page shows the same chain
 * and from then on it's the pad's own.
 *
 * Up/Down picks the part (the top row) or one of the 4 slots. Left/Right changes the slot's main setting (on the top
 * row, the part). A adds an effect, or swaps it: a list of them all, each with its cost, and three starting points
 * (Left/Right: Subtle, Classic, Wild). X takes it away. Y hears the part alone through its effects (Start too). R1 held:
 * Left/Right the second setting, Up/Down the third (on the top row, Left/Right the part's level). Volume +/- the part's
 * level. B goes back.
 *
 * Each slot is a tile in the part's colour with a small live picture of what its effect does, redrawn at most 20 times
 * a second, only that small area, and still while the motion is calm (the sound busy, or chosen in Help). The panel on
 * the right shows the sound's load, what this part's effects cost, how many effects the pads use against the live limit
 * (MD_FX_LIVE_LIMIT), and says plainly when that's passed: the extra effects then play dry live; a WAV has them all.
 * The pictures are drawn with whole numbers only, so the PC and RG280V builds draw them the same. Plain C99. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lite.h"

#define HD_Y (BODY_Y + 3)
#define HD_H 20
#define SL_Y (BODY_Y + 27)
#define SL_H 36
#define SL_G 3
#define SL_X 4
#define SL_W 212
#define PIC_W 46
#define PIC_H 26
#define RP_X (SL_X + SL_W + 4)
#define RP_W (W - RP_X - 4)
#define PK_X 22                /* the list of effects, over the page */
#define PK_Y (BODY_Y + 4)
#define PK_W (W - 2 * PK_X)
#define PK_H (BODY_H - 8)
#define PK_ROWS 9
#define PK_RH 15

/* The list's order: the commonest first */
static const int ORDER[] = {
    MD_FX_CHORUS, MD_FX_FLANGER, MD_FX_PHASER, MD_FX_DRIVE, MD_FX_FILTER, MD_FX_ECHO, MD_FX_PINGPONG, MD_FX_TAPE,
    MD_FX_HALL, MD_FX_ROOM, MD_FX_PLATE, MD_FX_SPRING, MD_FX_EQ, MD_FX_PITCH, MD_FX_HARMONY, MD_FX_AUTOWAH, MD_FX_CRUSH,
    MD_FX_TREMOLO, MD_FX_AUTOPAN, MD_FX_VIBRATO, MD_FX_RING, MD_FX_ROTARY, MD_FX_WIDEN, MD_FX_COMP, MD_FX_GATE,
    MD_FX_LIMIT, MD_FX_PUMP, MD_FX_STUTTER, MD_FX_TAPESTOP, MD_FX_REVERSE
};
#define NORDER ((int)(sizeof ORDER / sizeof ORDER[0]))
static const char *const START_NAME[3] = { "Subtle", "Classic", "Wild" };

static struct {
    int open, from, ci, pad;
    int lanes[NPART], nl, li;  /* the parts it can show, the one shown */
    MdFxChain ch;              /* that part's chain, as md-core keeps it */
    int sel;                   /* 0 the part (the top row), 1..4 the slots */
    int r1;
    int pick, pick_i, pick_start;   /* the list of effects open, its place in ORDER, the starting point */
    int listen;
    double now, anim_t;
    char name[48];
} FX = { .pick_start = 1 };

static int lane(void) { return FX.lanes[FX.li]; }
static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static int pct(float v) { return (int)lroundf(v * 100.0f); }

/* ------------------------------------------------------------------ the chain */

static void load_chain(void)
{
    md_fx_chain_init(&FX.ch);
    if (!lite_song()) return;
    lite_lock(); md_song_catch_fx(lite_song(), FX.ci, lane(), &FX.ch); lite_unlock();
    if (FX.sel > FX.ch.n + 1) FX.sel = FX.ch.n + 1;
    if (FX.sel > MD_FX_SLOTS) FX.sel = MD_FX_SLOTS;
}

int fx_count(int ci, int ln)
{
    MdFxChain c;
    if (!lite_song() || ci < 0) return 0;
    lite_lock(); md_song_catch_fx(lite_song(), ci, ln, &c); lite_unlock();
    return c.n;
}

/* the effects that take the sound's time (not pitch and harmony) on these parts of catch ci */
static int busy_slots(int ci, unsigned parts)
{
    int ln, k, n = 0;
    for (ln = 0; ln < NPART; ln++) if (parts >> ln & 1) {
        MdFxChain c;
        md_song_catch_fx(lite_song(), ci, ln, &c);
        for (k = 0; k < c.n; k++) n += !md_fx_on_notes(c.slot[k].type);
    }
    return n;
}

/* effects in use: every pad's (as if they all played), and the catch shown in Compose if that's where the page is */
static int in_use(void)
{
    MdSong *s = lite_song();
    int i, n = 0;
    if (!s) return 0;
    lite_lock();
    for (i = 0; i < 16; i++) if (pads_catch(i) >= 0) n += busy_slots(pads_catch(i), pads_parts(i));
    if (FX.pad < 0) {
        MdCatchInfo ci;
        if (md_song_catch(s, FX.ci, &ci)) n += busy_slots(FX.ci, ci.keep & ci.layers);
    }
    lite_unlock();
    return n;
}

static int chain_cost(void)
{
    int k, c = 0;
    for (k = 0; k < FX.ch.n; k++) c += md_fx_cost(FX.ch.slot[k].type);
    return c;
}

static void mark_body(void) { lite_mark(0, BODY_Y, W, BODY_H); lite_mark(0, H - HINT_H, W, HINT_H); }

/* ------------------------------------------------------------------ listening: the part alone, through its effects */

static int part_notes(MdNote *out, int max, int *ls, int *ll)
{
    static MdNote all[1024];
    MdCatchShape sh;
    int n, i, m = 0;
    if (FX.pad < 0) return comp_part_notes(FX.ci, lane(), out, max, ls, ll);
    lite_lock(); n = md_song_catch_notes(lite_song(), FX.ci, all, 1024, &sh); lite_unlock();
    if (n > 1024) n = 1024;
    for (i = 0; i < n && m < max; i++) if (all[i].lane == lane()) out[m++] = all[i];
    *ls = sh.loop_start; *ll = sh.loop_len >= 4 ? sh.loop_len : (sh.bars > 0 ? sh.bars : 1) * 16;
    return m;
}

static void listen_go(int start, double t)
{
    static MdNote buf[1024];
    MdPlayer *p = lite_player();
    int n, ls = 0, ll = 16, r;
    if (!p || !lite_song() || (!FX.listen && !start)) return;
    n = part_notes(buf, 1024, &ls, &ll);
    if (n <= 0) { if (start) lite_toast("This part has no notes", t); return; }
    if (!FX.listen) comp_stop();
    lite_lock();
    r = md_song_notes_scratch(lite_song(), FX.ci, buf, n, ls, ll);
    if (!r && !FX.listen) md_player_listen(p, MD_SCRATCH);
    lite_unlock();
    if (r) { lite_log("effects: couldn't make the part to listen to"); return; }
    if (!FX.listen) {
        FX.listen = 1;
        lite_band_off();
        lite_log("effects: %s alone, with its %d effect%s", LITE_PART[lane()].name, FX.ch.n, FX.ch.n == 1 ? "" : "s");
    }
}

static void listen_stop(void)
{
    if (!FX.listen) return;
    if (lite_player()) { lite_lock(); md_player_listen(lite_player(), -1); lite_unlock(); }
    FX.listen = 0;
    lite_log("effects: stopped listening");
}

/* the chain into md-core (saved a moment later), heard at once if listening */
static void store(double t)
{
    lite_lock(); md_song_set_catch_fx(lite_song(), FX.ci, lane(), &FX.ch); lite_unlock();
    lite_save_soon(t);
    listen_go(0, t);
    mark_body();
}

/* ------------------------------------------------------------------ opening and closing */

void fx_open(int from, int ci, int pad, const int *lanes, int nl, int li, double t)
{
    MdCatchInfo inf;
    if (ci < 0 || nl <= 0 || !lite_song() || !md_song_catch(lite_song(), ci, &inf)) return;
    memset(&FX, 0, sizeof FX);
    FX.open = 1; FX.from = from; FX.ci = ci; FX.pad = pad; FX.pick_start = 1; FX.now = t;
    memcpy(FX.lanes, lanes, sizeof(int) * (size_t)(nl > NPART ? NPART : nl));
    FX.nl = nl > NPART ? NPART : nl;
    FX.li = clampi(li, 0, FX.nl - 1);
    if (pad >= 0) snprintf(FX.name, sizeof FX.name, "Pad %d", pad + 1);
    else snprintf(FX.name, sizeof FX.name, "%s", inf.name ? inf.name : "Catch");
    load_chain();
    FX.sel = FX.ch.n ? 1 : 0;
    if (!FX.ch.n) FX.sel = 1;
    lite_log("effects: %s on %s, %d effect%s", LITE_PART[lane()].name, FX.name, FX.ch.n, FX.ch.n == 1 ? "" : "s");
    lite_mark_all();
}

int fx_is_open(void) { return FX.open; }
int fx_from(void) { return FX.open ? FX.from : -1; }

void fx_close(void)
{
    if (!FX.open) return;
    listen_stop();
    FX.open = 0; FX.pick = 0; FX.r1 = 0;
    lite_log("effects: back");
    lite_mark_all();
}

/* ------------------------------------------------------------------ buttons */

static void nudge(int k, int d, double t)
{
    MdFxSlot *s = &FX.ch.slot[FX.sel - 1];
    int st = md_fx_param_steps(s->type, k);
    float old = s->p[k];
    char v[40];
    if (!md_fx_param_name(s->type, k)) return;
    if (st > 1) s->p[k] = (float)clampi((int)lroundf(s->p[k] * (float)(st - 1)) + d, 0, st - 1) / (float)(st - 1);
    else s->p[k] = (float)clampi((int)lroundf(s->p[k] * 20.0f) + d, 0, 20) / 20.0f;
    if (s->p[k] == old) return;
    md_fx_param_text(s->type, k, s->p[k], v, sizeof v);
    lite_log("effects: %s slot %d %s %s %s", LITE_PART[lane()].name, FX.sel, md_fx_name(s->type), md_fx_param_name(s->type, k), v);
    store(t);
}

static void level(int d, double t)
{
    int v = clampi((int)lroundf(FX.ch.level * 20.0f) + d, 0, 30);
    char m[40];
    if ((float)v / 20.0f == FX.ch.level) return;
    FX.ch.level = (float)v / 20.0f;
    snprintf(m, sizeof m, "%s level %d%%", LITE_PART[lane()].name, v * 5);
    lite_log("effects: %s", m);
    lite_toast(m, t);
    store(t);
}

static void pick_open(void)
{
    int k, cur = FX.sel - 1 < FX.ch.n ? FX.ch.slot[FX.sel - 1].type : -1;
    FX.pick = 1; FX.pick_i = 0;
    for (k = 0; k < NORDER; k++) if (ORDER[k] == cur) FX.pick_i = k;
    mark_body();
}

static void pick_done(double t)
{
    int s = FX.sel - 1, type = ORDER[FX.pick_i], swap = s < FX.ch.n, use;
    char m[64];
    if (!swap) s = FX.ch.n++;
    md_fx_preset(type, FX.pick_start, &FX.ch.slot[s]);
    FX.sel = s + 1;
    FX.pick = 0;
    lite_log("effects: %s slot %d %s (%s)", LITE_PART[lane()].name, s + 1, md_fx_name(type), START_NAME[FX.pick_start]);
    store(t);
    use = in_use();
    if (lane() == MD_LAY_DRUMS && md_fx_on_notes(type)) snprintf(m, sizeof m, "%s works on notes, not drums", md_fx_name(type));
    else if (use > MD_FX_LIVE_LIMIT && !md_fx_on_notes(type)) snprintf(m, sizeof m, "Past the live limit (%d): see the right", MD_FX_LIVE_LIMIT);
    else snprintf(m, sizeof m, "%s %s", md_fx_name(type), swap ? "swapped in" : "added");
    lite_toast(m, t);
    if (use > MD_FX_LIVE_LIMIT) lite_log("effects: %d in use, past the live limit of %d", use, MD_FX_LIVE_LIMIT);
}

static void press_pick(int b, double t)
{
    if (b == B_UP || b == B_DOWN) FX.pick_i = (FX.pick_i + (b == B_UP ? -1 : 1) + NORDER) % NORDER;
    else if (b == B_LEFT || b == B_RIGHT) FX.pick_start = clampi(FX.pick_start + (b == B_LEFT ? -1 : 1), 0, 2);
    else if (b == B_A) { pick_done(t); return; }
    else if (b == B_B) FX.pick = 0;
    else return;
    mark_body();
}

void fx_press(int b, double t)
{
    FX.now = t;
    if (!FX.open) return;
    if (b == B_VOLUP || b == B_VOLDN) { level(b == B_VOLUP ? 1 : -1, t); return; }
    if (FX.pick) { press_pick(b, t); return; }
    if (b == B_R1) { FX.r1 = 1; mark_body(); return; }
    if (b == B_Y || b == B_START) {
        if (FX.listen) listen_stop(); else listen_go(1, t);
        mark_body();
        return;
    }
    if (b == B_B) { fx_close(); return; }
    if (FX.r1) {
        if (FX.sel == 0 && (b == B_LEFT || b == B_RIGHT)) level(b == B_LEFT ? -1 : 1, t);
        else if (FX.sel > 0 && FX.sel <= FX.ch.n) {
            if (b == B_LEFT || b == B_RIGHT) nudge(1, b == B_LEFT ? -1 : 1, t);
            else if (b == B_UP || b == B_DOWN) nudge(2, b == B_DOWN ? -1 : 1, t);
        }
        return;
    }
    if (b == B_UP || b == B_DOWN) {
        int top = FX.ch.n < MD_FX_SLOTS ? FX.ch.n + 1 : MD_FX_SLOTS;
        int s = clampi(FX.sel + (b == B_UP ? -1 : 1), 0, top);
        if (s != FX.sel) { FX.sel = s; mark_body(); }
        return;
    }
    if (FX.sel == 0) {
        if ((b == B_LEFT || b == B_RIGHT) && FX.nl > 1) {
            listen_stop();
            FX.li = (FX.li + (b == B_LEFT ? -1 : 1) + FX.nl) % FX.nl;
            load_chain();
            lite_log("effects: %s on %s, %d effect%s", LITE_PART[lane()].name, FX.name, FX.ch.n, FX.ch.n == 1 ? "" : "s");
            mark_body();
        } else if (b == B_A) { FX.sel = 1; mark_body(); }
        return;
    }
    if (b == B_A) { pick_open(); return; }
    if (FX.sel > FX.ch.n) return;   /* the empty slot: only A */
    if (b == B_LEFT || b == B_RIGHT) nudge(0, b == B_LEFT ? -1 : 1, t);
    else if (b == B_X) {
        int s = FX.sel - 1, type = FX.ch.slot[s].type;
        char m[48];
        memmove(FX.ch.slot + s, FX.ch.slot + s + 1, sizeof FX.ch.slot[0] * (size_t)(FX.ch.n - s - 1));
        FX.ch.n--;
        if (FX.sel > FX.ch.n + 1) FX.sel = FX.ch.n + 1;
        snprintf(m, sizeof m, "%s taken away", md_fx_name(type));
        lite_toast(m, t);
        lite_log("effects: %s slot %d %s taken away", LITE_PART[lane()].name, s + 1, md_fx_name(type));
        store(t);
    }
}

void fx_release(int b, double t)
{
    (void)t;
    if (FX.open && b == B_R1 && FX.r1) { FX.r1 = 0; mark_body(); }
}

/* ------------------------------------------------------------------ the tick: the live pictures, listening */

static int pic_x(void) { return SL_X + 4; }
static int pic_y(int k) { return SL_Y + k * (SL_H + SL_G) + 5; }

int fx_tick(double t)
{
    int k, moving = 0;
    FX.now = t;
    if (!FX.open) return 0;
    if (FX.listen && lite_player()) {   /* something else stopped it */
        MdPlayerState ps;
        lite_lock(); md_player_state(lite_player(), &ps); lite_unlock();
        if (ps.listening != MD_SCRATCH) { FX.listen = 0; mark_body(); }
    }
    if (Lite.tab != FX.from || Lite.help || Lite.still || lite_calm() || FX.pick) return 0;
    if (t - FX.anim_t >= 0.05) {   /* each effect's small picture, 20 times a second */
        FX.anim_t = t;
        for (k = 0; k < FX.ch.n; k++) lite_mark(pic_x(), pic_y(k), PIC_W, PIC_H);
    }
    for (k = 0; k < FX.ch.n; k++) if (!md_fx_on_notes(FX.ch.slot[k].type)) moving = 1;
    return moving;
}

/* ------------------------------------------------------------------ the pictures (whole numbers only) */

static const short QSIN[65] = { 0, 25, 49, 74, 98, 122, 147, 171, 195, 219, 243, 267, 290, 314, 337, 360, 383, 405, 428,
    450, 471, 493, 514, 535, 556, 576, 596, 615, 634, 653, 672, 690, 707, 724, 741, 757, 773, 788, 803, 818, 831, 845,
    858, 870, 882, 893, 904, 914, 924, 933, 942, 950, 957, 964, 970, 976, 981, 985, 989, 992, 995, 997, 999, 1000, 1000 };

static int isin(int a)   /* a: 256 a turn; -1000..1000 */
{
    a &= 255;
    if (a < 64) return QSIN[a];
    if (a < 128) return QSIN[128 - a];
    if (a < 192) return -QSIN[a - 128];
    return -QSIN[256 - a];
}

static int iabs(int v) { return v < 0 ? -v : v; }
static int step_of(const MdFxSlot *s, int k) { int n = md_fx_param_steps(s->type, k); return n > 1 ? (int)lroundf(s->p[k] * (float)(n - 1)) : 0; }

/* a line through the columns' values: bipolar -1000..1000 about the middle, or 0..1000 up from the bottom */
static void plot(UiCanvas *c, int x, int y, const int *v, int w, int h, int uni, uint32_t col)
{
    int i, py = 0;
    for (i = 0; i < w; i++) {
        int vv = clampi(v[i], uni ? 0 : -1000, 1000);
        int yy = uni ? y + h - 2 - vv * (h - 4) / 1000 : y + h / 2 - vv * (h / 2 - 2) / 1000;
        int a = i ? py : yy, lo = a < yy ? a : yy, hi = a < yy ? yy : a;
        if (hi - lo > 1 && i) { if (a < yy) lo++; else hi--; }   /* joined to the column before, not doubled */
        ui_fill(c, x + i, lo, 1, hi - lo + 1, col);
        py = yy;
    }
}

static void picture(UiCanvas *c, int x, int y, const MdFxSlot *s, int ph, uint32_t col, int drums)
{
    int v[PIC_W], v2[PIC_W], i, w = PIC_W, h = PIC_H, uni = 0, two = 0;
    int a = pct(s->p[0]), b = pct(s->p[1]), cc = pct(s->p[2]);
    uint32_t dim = ui_mix(col, C_BG, 40);
    char t[16];
    ui_fill(c, x, y, w, h, ui_mix(C_BG, C_PANEL, 50));
    switch (s->type) {
    case MD_FX_FILTER: case MD_FX_AUTOWAH: {
        int ft = s->type == MD_FX_FILTER ? step_of(s, 2) : 1, cut, res = s->type == MD_FX_FILTER ? b : cc;
        cut = s->type == MD_FX_FILTER ? 4 + a * (w - 8) / 100 : w / 2 + (w / 2 - 6) * isin(ph) / 1000 * (20 + a) / 120;
        for (i = 0; i < w; i++) {
            int d = i - cut, bump = res * 6 * (d > -5 && d < 5 ? 5 - iabs(d) : 0) / 5;
            int lp = d <= 0 ? 600 : 600 - d * 70, hp = d >= 0 ? 600 : 600 + d * 70, bp = 600 - iabs(d) * 70;
            v[i] = (ft == 0 ? lp : ft == 2 ? hp : bp) + bump;
            if (v[i] < 0) v[i] = 0;
        }
        uni = 1; break;
    }
    case MD_FX_EQ:
        for (i = 0; i < w; i++) {
            int d = i - (4 + b * (w - 8) / 100);
            v[i] = 500 + (a - 50) * 8 * (d > -9 && d < 9 ? 9 - iabs(d) : 0) / 9 + (cc - 50) * (2 * i - w) * 8 / w;
        }
        uni = 1; break;
    case MD_FX_DRIVE: {
        int g = 100 + b * 5, ch = step_of(s, 2);
        for (i = 0; i < w; i++) {
            int x0 = isin(i * 512 / w + ph), xx = x0 * g / 100, y0;
            int lim = ch == 0 ? 750 : ch == 1 ? 600 : 400;
            if (ch == 0 && iabs(xx) > lim) y0 = (xx > 0 ? 1 : -1) * (lim + (iabs(xx) - lim) / 4);
            else y0 = clampi(xx, -lim, lim);
            if (ch == 2) y0 = y0 * 2;
            v[i] = (x0 * (100 - a) + y0 * a) / 100;
        }
        break;
    }
    case MD_FX_CRUSH: {
        int lv = 2 + (100 - b) * 10 / 100, hold = 1 + cc * 5 / 100, q = 2000 / lv;
        for (i = 0; i < w; i++) {
            int x0 = isin(i * 512 / w + ph), xs = isin((i / hold * hold) * 512 / w + ph);
            int yq = (xs + 1000) / q * q - 1000 + q / 2;
            v[i] = (x0 * (100 - a) + yq * a) / 100;
        }
        break;
    }
    case MD_FX_CHORUS: case MD_FX_FLANGER: case MD_FX_VIBRATO: {
        int dep = s->type == MD_FX_VIBRATO ? a : cc, off = dep * isin(ph) / 2500;
        for (i = 0; i < w; i++) {
            v[i] = isin(i * 512 / w);
            v2[i] = s->type == MD_FX_VIBRATO ? isin(i * 512 / w + dep * isin(ph + i * 8) / 2000)
                                             : isin(i * 512 / w + off + 24) * (s->type == MD_FX_FLANGER ? 40 + a : 30 + a) / 130;
        }
        if (s->type == MD_FX_VIBRATO) memcpy(v, v2, sizeof v); else two = 1;
        break;
    }
    case MD_FX_PHASER: {
        int n1 = w / 4 + (w / 6) * isin(ph) / 1000, n2 = n1 + w / 2;
        for (i = 0; i < w; i++) {
            int d = iabs(i - n1) < iabs(i - n2) ? iabs(i - n1) : iabs(i - n2);
            v[i] = 850 - (a * 8 + b * 2) * (d < 6 ? 6 - d : 0) / 6;
        }
        uni = 1; break;
    }
    case MD_FX_TREMOLO:
        for (i = 0; i < w; i++) {
            int env = 1000 - a * (500 + isin(ph + i * 512 / w) / 2) / 100;
            v[i] = isin(i * 256 * 7 / w) * env / 1000;
        }
        break;
    case MD_FX_AUTOPAN: {
        int l = 500 + a * isin(ph) / 200, r = 1000 - l, bw = w / 2 - 6;
        ui_fill(c, x + 4, y + h - 2 - l * (h - 4) / 1000, bw, l * (h - 4) / 1000, col);
        ui_fill(c, x + w - 4 - bw, y + h - 2 - r * (h - 4) / 1000, bw, r * (h - 4) / 1000, col);
        ui_text(c, x + 6, y + 1, F_B8B, C_CREAM, "L");
        ui_text_right(c, x + w - 6, y + 1, F_B8B, C_CREAM, "R");
        return;
    }
    case MD_FX_RING:
        for (i = 0; i < w; i++) {
            int x0 = isin(i * 512 / w), m = x0 * isin(i * 256 * (3 + b / 10) / w + ph) / 1000;
            v[i] = (x0 * (100 - a) + m * a) / 100;
        }
        break;
    case MD_FX_WIDEN:
        for (i = 0; i < w; i++) { v[i] = i * a * 10 / w; v2[i] = -v[i]; }
        two = 1; break;
    case MD_FX_COMP: case MD_FX_LIMIT: case MD_FX_GATE:
        for (i = 0; i < w; i++) {
            int xx = i * 1000 / (w - 1), thr;
            if (s->type == MD_FX_COMP) { thr = 1000 - a * 6; v[i] = xx < thr ? xx : thr + (xx - thr) * (100 - a) / 120; }
            else if (s->type == MD_FX_LIMIT) { v[i] = xx * (100 + a) / 100; if (v[i] > 890) v[i] = 890; }
            else { thr = a * 6; v[i] = xx < thr ? xx * (100 - cc) / 100 : xx; }
        }
        uni = 1; break;
    case MD_FX_PUMP:
        for (i = 0; i < w; i++) {
            int pos = (i * 512 / w + ph) & 255, rise = pos * (60 + (100 - b)) / 100;
            v[i] = 1000 - a * 9 * (rise < 255 ? 255 - rise : 0) / 255 / 10 * 1;
        }
        uni = 1; break;
    case MD_FX_PITCH: case MD_FX_HARMONY:
        if (s->type == MD_FX_PITCH) {
            int st = step_of(s, 0) - 12 + 12 * (step_of(s, 1) - 2);
            snprintf(t, sizeof t, "%s%+d", st > 0 ? UI_UP : st < 0 ? UI_DOWN : "", st);
            ui_text(c, x + (w - ui_text_w(F_B13B, t)) / 2, y + lite_dy(F_B13B, h), F_B13B, col, t);
        } else {   /* the note and its harmony: two bars, the second as loud as its level */
            static const int UPS[7] = { 4, 6, 9, 6, 11, -4, -9 };
            int u = UPS[clampi(step_of(s, 0), 0, 6)];
            ui_fill(c, x + 6, y + h / 2 + 3, w - 12, 3, col);
            ui_fill(c, x + 6 + cc / 10, y + h / 2 + 3 - u * 1, w - 12 - cc / 10, 3, ui_mix(col, C_BG, 40 + b * 60 / 100));
            if (step_of(s, 0) == 3) ui_fill(c, x + 6, y + h / 2 + 3 - 9, w - 12, 3, ui_mix(col, C_BG, 40 + b * 60 / 100));
        }
        if (drums) { ui_fill(c, x, y, w, h, 0xA0140E0Cu); ui_text(c, x + 3, y + lite_dy(F_B8B, h), F_B8B, C_DIM, "no drums"); }
        return;
    case MD_FX_ECHO: case MD_FX_PINGPONG: case MD_FX_TAPE: {
        int sp = 6 + step_of(s, 1) * 3, amp = 1000, k = 0, x0;
        memset(v, 0, sizeof v);
        for (x0 = 2 - ((ph * sp) >> 8) % sp + sp; x0 < w; x0 += sp, k++) {
            int val = k == 0 ? 1000 : amp;
            if (x0 >= 0) { v[x0] = s->type == MD_FX_PINGPONG && (k & 1) ? -val : val; if (s->type == MD_FX_TAPE && x0 + 1 < w) v[x0 + 1] = v[x0] / 2; }
            amp = (k == 0 ? amp * a / 60 : amp * (20 + cc * 8 / 10) / 100);
            if (amp > 1000) amp = 1000;
        }
        for (i = 0; i < w; i++) if (v[i]) {
            int hh = iabs(v[i]) * (h / 2 - 2) / 1000;
            ui_fill(c, x + i, v[i] > 0 ? y + h / 2 - hh : y + h / 2, 1, hh + 1, col);
        }
        ui_fill(c, x, y + h / 2, w, 1, dim);
        return;
    }
    case MD_FX_ROOM: case MD_FX_HALL: case MD_FX_PLATE: case MD_FX_SPRING: {
        int len = s->type == MD_FX_ROOM ? w * 2 / 5 : s->type == MD_FX_HALL ? w * 19 / 20 : s->type == MD_FX_PLATE ? w * 3 / 5 : w / 2 + b * w / 250;
        unsigned r = 12345u + (unsigned)(ph >> 4) * 7919u;
        for (i = 0; i < w; i++) {
            int env = i < len ? 1000 * (len - i) / len : 0, n;
            r = r * 1103515245u + 12345u;
            n = (int)((r >> 16) % 2001u) - 1000;
            v[i] = n * env / 1000 * (30 + a) / 130;
            if (s->type == MD_FX_SPRING) v[i] += isin(i * 40) * env / 2500;
            if (i < 2) v[i] = 1000 - i * 400;
        }
        break;
    }
    case MD_FX_ROTARY: {
        int k, cx = x + w / 2, cy = y + h / 2, rx = w / 2 - 5, ry = h / 2 - 5;
        for (k = 0; k < 32; k++) ui_fill(c, cx + rx * isin(k * 8 + 64) / 1000, cy + ry * isin(k * 8) / 1000, 1, 1, dim);
        ui_disc(c, cx + rx * isin(ph + 64) / 1000, cy + ry * isin(ph) / 1000, 3, col);
        return;
    }
    case MD_FX_STUTTER: {
        int sl = w / (2 + 2 * step_of(s, 1));
        if (sl < 3) sl = 3;
        for (i = 0; i < w; i++) v[i] = isin((i % sl) * 256 * 2 / sl) * (i < w / 3 ? 1000 : 1000 * a / 100 + (100 - a) * 4) / 1000;
        break;
    }
    case MD_FX_TAPESTOP: {
        int acc = 0;
        for (i = 0; i < w; i++) {
            int f = 40 * (w - i * a / 100) / w;
            acc += f;
            v[i] = isin(acc) * (w - i * a / 120) / w;
        }
        break;
    }
    case MD_FX_REVERSE:
        for (i = 0; i < w; i++) {
            int env = i * i * 1000 / (w * w);
            env = (env * (60 + b * 4 / 10) + i * 1000 / w * (40 - b * 4 / 10)) / 100;
            v[i] = isin(i * 256 * 6 / w) * env / 1000 * (40 + a * 6 / 10) / 100;
            if (i == w - 1) v[i] = 0;
        }
        break;
    default:
        return;
    }
    if (!uni) ui_fill(c, x, y + h / 2, w, 1, ui_mix(C_EDGE, C_BG, 50));
    if (two) plot(c, x, y, v2, w, h, uni, dim);
    plot(c, x, y, v, w, h, uni, col);
}

/* ------------------------------------------------------------------ drawing */

static int anim_phase(const MdFxSlot *s)   /* the picture's place in its movement, 256 a cycle */
{
    double rate;
    if (Lite.still || lite_calm()) return 0;
    switch (s->type) {
    case MD_FX_CHORUS: case MD_FX_FLANGER: case MD_FX_PHASER: case MD_FX_VIBRATO: case MD_FX_TREMOLO: case MD_FX_AUTOPAN:
        rate = 0.3 + 1.5 * s->p[1]; break;
    case MD_FX_ROTARY: rate = s->p[1] > 0.5f ? 2.5 : 0.6; break;
    case MD_FX_RING: rate = 0.5 + s->p[2]; break;
    case MD_FX_AUTOWAH: rate = 0.8; break;
    default: rate = 0.5; break;
    }
    return (int)fmod(FX.now * rate * 256.0, 256.0);
}

static void draw_head(UiCanvas *c)
{
    char s[64];
    int sel = FX.sel == 0, x = 10, k = lane();
    if (!lite_vis(c, 4, HD_Y, W - 8, HD_H)) return;
    ui_round(c, 4, HD_Y, W - 8, HD_H, 3, sel ? C_PANEL2 : C_PANEL);
    ui_rframe(c, 4, HD_Y, W - 8, HD_H, 1, sel ? C_CREAM : C_EDGE);
    ui_round(c, x, HD_Y + 5, 8, HD_H - 10, 1, LITE_PART[k].col);
    x += 13;
    if (sel && FX.nl > 1) x += ui_text(c, x, HD_Y + lite_dy(F_B13B, HD_H), F_B13B, C_GOLD, UI_LEFT) + 3;
    x += ui_text(c, x, HD_Y + lite_dy(F_B13B, HD_H), F_B13B, C_CREAM, LITE_PART[k].name);
    if (sel && FX.nl > 1) x += ui_text(c, x + 3, HD_Y + lite_dy(F_B13B, HD_H), F_B13B, C_GOLD, UI_RIGHT) + 3;
    snprintf(s, sizeof s, "  effects " UI_MID " %s", FX.name);
    ui_text_fit(c, x, HD_Y + lite_dy(F_B10S, HD_H), 200 - x > 30 ? 200 - x : 30, F_B10S, C_DIM, s);
    snprintf(s, sizeof s, "%slevel %d%%", FX.listen ? "playing " UI_MID " " : "", (int)lroundf(FX.ch.level * 100.0f));
    ui_text_right(c, W - 10, HD_Y + lite_dy(F_B10S, HD_H), F_B10S, FX.listen ? C_GOLD : C_DIM, s);
}

static void draw_slot(UiCanvas *c, int k)
{
    int x = SL_X, y = SL_Y + k * (SL_H + SL_G), w = SL_W, h = SL_H, sel = FX.sel == k + 1, tx = x + PIC_W + 10;
    uint32_t col = LITE_PART[lane()].col;
    char s[64], v[40];
    if (!lite_vis(c, x - 1, y - 1, w + 2, h + 2)) return;
    if (k >= FX.ch.n) {   /* empty */
        ui_fill(c, x, y, w, h, C_BG);
        ui_dashed(c, x, y, w, h, sel ? C_CREAM : C_EDGE);
        snprintf(s, sizeof s, "%d", k + 1);
        ui_text(c, x + 8, y + lite_dy(F_B10S, h), F_B10S, C_FAINT, s);
        if (k == FX.ch.n) ui_text(c, tx, y + lite_dy(F_B10S, h), F_B10S, sel ? C_CREAM : C_FAINT, sel ? "Empty: A adds an effect" : "Empty");
        return;
    }
    {
        const MdFxSlot *sl = &FX.ch.slot[k];
        int drums = lane() == MD_LAY_DRUMS && md_fx_on_notes(sl->type), q, bw = w - (tx - x) - 8;
        ui_round(c, x, y, w, h, 3, ui_mix(col, C_PANEL, sel ? 30 : 18));
        ui_rframe(c, x, y, w, h, 1, sel ? C_CREAM : ui_mix(col, C_PANEL, 45));
        picture(c, pic_x(), pic_y(k), sl, anim_phase(sl), col, drums);
        ui_text(c, tx, y + 2, F_B11B, C_CREAM, md_fx_name(sl->type));
        snprintf(s, sizeof s, "%d", k + 1);
        ui_text_right(c, x + w - 6, y + 3, F_B9B, C_DIM, s);
        if (sel && FX.r1) {   /* the second and third settings */
            int xx = tx;
            for (q = 1; q < 3; q++) if (md_fx_param_name(sl->type, q)) {
                md_fx_param_text(sl->type, q, sl->p[q], v, sizeof v);
                snprintf(s, sizeof s, "%s %s %s", q == 1 ? UI_TRL UI_TRR : UI_TRU UI_TRD, md_fx_param_name(sl->type, q), v);
                xx += ui_text_fit(c, xx, y + 18, x + w - 6 - xx, F_B9M, C_GOLD, s) + 8;
            }
            if (xx == tx) ui_text(c, tx, y + 18, F_B9M, C_FAINT, "no more settings");
        } else {
            md_fx_param_text(sl->type, 0, sl->p[0], v, sizeof v);
            snprintf(s, sizeof s, "%s %s", md_fx_param_name(sl->type, 0), v);
            ui_text(c, tx, y + 17, F_B9M, sel ? C_CREAM : C_DIM, s);
            if (md_fx_param_name(sl->type, 1)) {
                md_fx_param_text(sl->type, 1, sl->p[1], v, sizeof v);
                snprintf(s, sizeof s, "%s %s", md_fx_param_name(sl->type, 1), v);
                ui_text_right(c, x + w - 6, y + 17, F_B9M, C_DIM, s);
            }
        }
        ui_fill(c, tx, y + h - 6, bw, 3, ui_mix(C_BG, C_PANEL, 50));   /* the main setting, as a bar */
        ui_fill(c, tx, y + h - 6, bw * pct(sl->p[0]) / 100, 3, sel ? C_CREAM : col);
    }
}

static void draw_panel(UiCanvas *c)
{
    char s[80];
    int x = RP_X, y = SL_Y, w = RP_W, load, use, cost = chain_cost(), bw = w - 12, k;
    if (!lite_vis(c, x, y, w, 4 * (SL_H + SL_G))) return;
    ui_round(c, x, y, w, 4 * (SL_H + SL_G) - SL_G, 3, C_PANEL);
    ui_rframe(c, x, y, w, 4 * (SL_H + SL_G) - SL_G, 1, C_EDGE);
    load = Lite.still ? 30 : (int)lround(lite_sound_load());
    ui_text(c, x + 6, y + 4, F_B10B, C_GOLD, "Sound load");
    snprintf(s, sizeof s, "%d%%", load);
    ui_text_right(c, x + w - 6, y + 4, F_B10B, load > 75 ? C_RED : C_CREAM, s);
    ui_fill(c, x + 6, y + 19, bw, 6, ui_mix(C_BG, C_PANEL, 50));
    ui_fill(c, x + 6, y + 19, bw * clampi(load, 0, 100) / 100, 6, load > 75 ? C_RED : C_GOLD);
    ui_fill(c, x + 6 + bw * 75 / 100, y + 17, 1, 10, C_CREAM);   /* where the motion calms */
    y += 32;
    ui_text(c, x + 6, y, F_B9M, C_DIM, "This part's effects");
    snprintf(s, sizeof s, "+%d.%d%%", cost / 10, cost % 10);
    ui_text(c, x + 6, y + 11, F_B11B, C_CREAM, s);
    if (FX.sel > 0 && FX.sel <= FX.ch.n) {
        k = md_fx_cost(FX.ch.slot[FX.sel - 1].type);
        if (md_fx_on_notes(FX.ch.slot[FX.sel - 1].type)) snprintf(s, sizeof s, "slot %d: on the notes, free", FX.sel);
        else snprintf(s, sizeof s, "slot %d: +%d.%d%%", FX.sel, k / 10, k % 10);
        ui_text_fit(c, x + 6, y + 26, w - 10, F_B9M, C_DIM, s);
    }
    y += 42;
    use = in_use();
    ui_text(c, x + 6, y, F_B9M, C_DIM, FX.pad < 0 ? "In use (pads + this)" : "In use on the pads");
    snprintf(s, sizeof s, "%d of %d live", use, MD_FX_LIVE_LIMIT);
    ui_text(c, x + 6, y + 11, F_B11B, use > MD_FX_LIVE_LIMIT ? C_RED : C_CREAM, s);
    y += 27;
    if (use > MD_FX_LIVE_LIMIT) ui_wrap(c, x + 6, y, w - 10, 5, F_B9M, C_CREAM,
                                        "Past the live limit: the last ones play dry while pads play. A WAV has them all.");
    else ui_wrap(c, x + 6, y, w - 10, 5, F_B9M, C_FAINT, "Costs and limit from a test copy of the chip: to check on the RG280V.");
}

static void draw_pick(UiCanvas *c)
{
    char s[64];
    int k, top = clampi(FX.pick_i - PK_ROWS / 2, 0, NORDER - PK_ROWS), y = PK_Y + 40;
    uint32_t col = LITE_PART[lane()].col;
    int swap = FX.sel - 1 < FX.ch.n;
    if (!lite_vis(c, PK_X, PK_Y, PK_W, PK_H)) return;
    ui_round(c, PK_X, PK_Y, PK_W, PK_H, 4, C_PANEL);
    ui_rframe(c, PK_X, PK_Y, PK_W, PK_H, 1, C_CREAM);
    if (swap) snprintf(s, sizeof s, "Swap %s for", md_fx_name(FX.ch.slot[FX.sel - 1].type));
    else snprintf(s, sizeof s, "Add an effect to slot %d", FX.sel);
    ui_text(c, PK_X + 8, PK_Y + 5, F_B11B, C_GOLD, s);
    {   /* the starting points */
        int x = PK_X + 8;
        x += ui_text(c, x, PK_Y + 22, F_B9M, C_DIM, "Start " UI_TRL UI_TRR "  ") ;
        for (k = 0; k < 3; k++) {
            int tw = ui_text_w(F_B9B, START_NAME[k]) + 8;
            if (k == FX.pick_start) ui_round(c, x, PK_Y + 21, tw, 12, 3, col);
            ui_text(c, x + 4, PK_Y + 21 + lite_dy(F_B9B, 12), F_B9B, k == FX.pick_start ? C_DARK : C_DIM, START_NAME[k]);
            x += tw + 4;
        }
    }
    for (k = top; k < top + PK_ROWS && k < NORDER; k++, y += PK_RH) {
        int type = ORDER[k], on = k == FX.pick_i, cost = md_fx_cost(type);
        if (on) ui_round(c, PK_X + 4, y, PK_W - 8, PK_RH - 1, 3, C_PANEL2);
        if (on) ui_fill(c, PK_X + 6, y + 3, 3, PK_RH - 7, col);
        ui_text(c, PK_X + 14, y + lite_dy(F_B10S, PK_RH - 1), F_B10S, on ? C_CREAM : C_DIM, md_fx_name(type));
        ui_text(c, PK_X + 120, y + lite_dy(F_B9M, PK_RH - 1), F_B9M, C_FAINT, md_fx_kind(type));
        if (md_fx_on_notes(type)) snprintf(s, sizeof s, lane() == MD_LAY_DRUMS ? "not on drums" : "free");
        else snprintf(s, sizeof s, "+%d.%d%%", cost / 10, cost % 10);
        ui_text_right(c, PK_X + PK_W - 10, y + lite_dy(F_B9M, PK_RH - 1), F_B9M, on ? C_CREAM : C_DIM, s);
    }
    snprintf(s, sizeof s, "%d of %d", FX.pick_i + 1, NORDER);
    ui_text_right(c, PK_X + PK_W - 10, PK_Y + 6, F_B9M, C_FAINT, s);
}

void fx_draw(UiCanvas *c)
{
    int k;
    draw_head(c);
    for (k = 0; k < MD_FX_SLOTS; k++) draw_slot(c, k);
    draw_panel(c);
    if (lite_vis(c, SL_X, SL_Y + 4 * (SL_H + SL_G), SL_W, 12))
        ui_text(c, SL_X + 4, SL_Y + 4 * (SL_H + SL_G) + 1, F_B9M, C_FAINT, "then the part's own EQ and pan");
    if (FX.pick) draw_pick(c);
}

const char *fx_hints(char *h, size_t n)
{
    if (FX.pick) snprintf(h, n, UI_EM UI_TRU UI_TRD UI_EN " effect|" UI_EM UI_TRL UI_TRR UI_EN " start|" UI_EM "A" UI_EN " choose|" UI_EM "B" UI_EN " back");
    else if (FX.r1 && FX.sel == 0) snprintf(h, n, UI_EM UI_TRL UI_TRR UI_EN " level|" UI_EM "Vol" UI_EN " level");
    else if (FX.r1) snprintf(h, n, UI_EM UI_TRL UI_TRR UI_EN " 2nd setting|" UI_EM UI_TRU UI_TRD UI_EN " 3rd setting");
    else if (FX.sel == 0) snprintf(h, n, UI_EM UI_TRL UI_TRR UI_EN " part|" UI_EM "R1" UI_EN UI_EM UI_TRL UI_TRR UI_EN " level|" UI_EM "Y" UI_EN " %s|" UI_EM "B" UI_EN " back",
                                   FX.listen ? "stop" : "hear it alone");
    else if (FX.sel > FX.ch.n) snprintf(h, n, UI_EM "A" UI_EN " add|" UI_EM "Y" UI_EN " %s|" UI_EM "B" UI_EN " back", FX.listen ? "stop" : "hear it alone");
    else snprintf(h, n, UI_EM UI_TRL UI_TRR UI_EN " %s|" UI_EM "R1" UI_EN " more|" UI_EM "A" UI_EN " swap|" UI_EM "X" UI_EN " remove|" UI_EM "Y" UI_EN " %s|" UI_EM "B" UI_EN " back",
                  md_fx_param_name(FX.ch.slot[FX.sel - 1].type, 0), FX.listen ? "stop" : "hear");
    return h;
}

/* another song opened, or the page's catch went: closed */
void fx_reset(void) { FX.listen = 0; FX.open = 0; FX.pick = 0; }
