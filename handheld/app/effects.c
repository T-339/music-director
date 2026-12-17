/* effects.c: the Effects page (Build 6.6), brought over from Music Director Lite (lite/effects.c) into the full app.
 *
 * One page for a part's effects: the top row is the part, then its 4 slots. Each slot is a tile in the part's colour
 * with a small picture of what its effect does, moving 20 times a second (still in the pictures for checking). The
 * panel on the right shows the sound's load, what this part's effects cost, and how many effects are in use against
 * the live limit (MD_FX_LIVE_LIMIT), saying plainly when that's passed: the extra effects then play dry.
 *
 * Buttons, as on the full app's other knob pages (the D-pad picks, L2 and R2 turn):
 *   Up/Down       the part (top row) or a slot
 *   Left/Right    the part (top row); on a slot, which of its settings L2/R2 turn (the first is the main one)
 *   L2/R2         turn it (held: on turning); on the top row, the part's level
 *   A             add an effect, or swap it: the list of all 30, with Subtle, Classic or Wild (Left/Right)
 *   X             take it away
 *   Y             hear the part alone through its effects, or stop
 *   B             back
 * What it works on (a pad's own catch, or the parts being written) is screens.c's (scr_fx_ in effects.h). The pictures
 * are drawn with whole numbers only, so the PC and RG280V builds draw them the same. Plain C99. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "screens.h"
#include "effects.h"

#define C_PANEL2 0xFF34221Cu   /* a picked row */
#define HD_Y 3
#define HD_H 20
#define SL_Y 27
#define SL_H 36
#define SL_G 3
#define SL_X 4
#define SL_W 212
#define PIC_W 46
#define PIC_H 26
#define RP_X (SL_X + SL_W + 4)
#define RP_W (320 - RP_X - 4)
#define PK_X 22                /* the list of effects, over the page */
#define PK_Y 4
#define PK_W (320 - 2 * PK_X)
#define PK_ROWS 9
#define PK_RH 15

/* the parts in md-core's order (MdLayer), with the colours the full app gives them */
static const uint32_t PCOL[8] = { 0xFFEBDDB8, 0xFFA9C45C, 0xFFC79BD0, 0xFF6FC7B4, 0xFFF29A35, 0xFFEC6A55, 0xFFE8907F, 0xFFD9B27A };
static const char *const PNAME[8] = { "Drums", "Bass", "Pad", "Arp", "Guitar", "Lead", "Rising", "Acoustic" };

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
    int open;
    FxTarget tg;
    MdFxChain ch;              /* the part's chain, as it is */
    int sel;                   /* 0 the part (the top row), 1..4 the slots */
    int par;                   /* the slot's setting L2/R2 turn (0..2) */
    int pick, pick_i, pick_start;   /* the list of effects open, its place in ORDER, the starting point */
    int listen;
    double now;
} FX = { .pick_start = 1 };

static int lane(void) { return FX.tg.lanes[FX.tg.li] & 7; }
static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static int pct(float v) { return (int)lroundf(v * 100.0f); }
static int fdy(int f, int lh) { int d = lh - ui_lh(f); return d >= 0 ? d / 2 : -((1 - d) / 2); }   /* centres a line of f in lh */
static int still(void) { static int s = -1; if (s < 0) s = getenv("MD_SHOTS") != NULL; return s; }   /* the pictures for checking */

/* ------------------------------------------------------------------ the chain */

static void load_chain(void)
{
    md_fx_chain_init(&FX.ch);
    scr_fx_get(lane(), &FX.ch);
    if (FX.sel > FX.ch.n + 1) FX.sel = FX.ch.n + 1;
    if (FX.sel > MD_FX_SLOTS) FX.sel = MD_FX_SLOTS;
    FX.par = 0;
}

static int chain_cost(void)
{
    int k, c = 0;
    for (k = 0; k < FX.ch.n; k++) c += md_fx_cost(FX.ch.slot[k].type);
    return c;
}

/* the chain to screens.c (saved with what it belongs to), heard at once if hearing the part alone */
static int store(double t)
{
    if (scr_fx_set(lane(), &FX.ch, t)) { load_chain(); return -1; }   /* (not done: as it was) */
    if (FX.listen) scr_fx_hear(lane(), 0);
    return 0;
}

static void listen_stop(void)
{
    if (!FX.listen) return;
    scr_fx_hear_stop();
    FX.listen = 0;
    scr_fx_log("effects: stopped hearing it");
}

/* ------------------------------------------------------------------ opening and closing */

void fxp_open(const FxTarget *tg, double t)
{
    memset(&FX, 0, sizeof FX);
    FX.open = 1; FX.tg = *tg; FX.pick_start = 1; FX.now = t;
    if (FX.tg.nl < 1) { FX.tg.nl = 1; FX.tg.lanes[0] = MD_LAY_BASS; }
    if (FX.tg.nl > 8) FX.tg.nl = 8;
    FX.tg.li = clampi(FX.tg.li, 0, FX.tg.nl - 1);
    load_chain();
    FX.sel = 1;
    scr_fx_log("effects: %s on %s, %d effect%s", PNAME[lane()], FX.tg.name, FX.ch.n, FX.ch.n == 1 ? "" : "s");
}

int fxp_is_open(void) { return FX.open; }

void fxp_close(void)
{
    if (!FX.open) return;
    listen_stop();
    FX.open = 0; FX.pick = 0;
    scr_fx_log("effects: back");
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
    scr_fx_log("effects: %s slot %d %s %s %s", PNAME[lane()], FX.sel, md_fx_name(s->type), md_fx_param_name(s->type, k), v);
    store(t);
}

static void level(int d, double t)
{
    int v = clampi((int)lroundf(FX.ch.level * 20.0f) + d, 0, 30);
    char m[40];
    if ((float)v / 20.0f == FX.ch.level) return;
    FX.ch.level = (float)v / 20.0f;
    snprintf(m, sizeof m, "%s level %d%%", PNAME[lane()], v * 5);
    scr_fx_log("effects: %s", m);
    if (!store(t)) scr_fx_toast(m, t);
}

static void pick_open(void)
{
    int k, cur = FX.sel - 1 < FX.ch.n ? FX.ch.slot[FX.sel - 1].type : -1;
    FX.pick = 1; FX.pick_i = 0;
    for (k = 0; k < NORDER; k++) if (ORDER[k] == cur) FX.pick_i = k;
}

static void pick_done(double t)
{
    int s = FX.sel - 1, type = ORDER[FX.pick_i], swap = s < FX.ch.n, use;
    char m[64];
    if (!swap) s = FX.ch.n++;
    md_fx_preset(type, FX.pick_start, &FX.ch.slot[s]);
    FX.sel = s + 1; FX.par = 0;
    FX.pick = 0;
    scr_fx_log("effects: %s slot %d %s (%s)", PNAME[lane()], s + 1, md_fx_name(type), START_NAME[FX.pick_start]);
    if (store(t)) return;
    use = scr_fx_in_use();
    if (lane() == MD_LAY_DRUMS && md_fx_on_notes(type)) snprintf(m, sizeof m, "%s works on notes, not drums", md_fx_name(type));
    else if (use > MD_FX_LIVE_LIMIT && !md_fx_on_notes(type)) snprintf(m, sizeof m, "Past the live limit (%d): see the right", MD_FX_LIVE_LIMIT);
    else snprintf(m, sizeof m, "%s %s", md_fx_name(type), swap ? "swapped in" : "added");
    scr_fx_toast(m, t);
    if (use > MD_FX_LIVE_LIMIT) scr_fx_log("effects: %d in use, past the live limit of %d", use, MD_FX_LIVE_LIMIT);
}

static void press_pick(int b, double t)
{
    if (b == B_UP || b == B_DOWN) FX.pick_i = (FX.pick_i + (b == B_UP ? -1 : 1) + NORDER) % NORDER;
    else if (b == B_LEFT || b == B_RIGHT) FX.pick_start = clampi(FX.pick_start + (b == B_LEFT ? -1 : 1), 0, 2);
    else if (b == B_A) pick_done(t);
    else if (b == B_B) FX.pick = 0;
}

static int nparams(const MdFxSlot *s) { int k = 0; while (k < 3 && md_fx_param_name(s->type, k)) k++; return k; }

int fxp_repeat_ok(int b)
{
    if (!FX.open || FX.pick || (b != B_L2 && b != B_R2)) return 0;
    return FX.sel == 0 || FX.sel <= FX.ch.n;
}

int fxp_press(int b, double t)
{
    FX.now = t;
    if (!FX.open) return 1;
    if (FX.pick) { press_pick(b, t); return 0; }
    if (b == B_B) { fxp_close(); return 1; }
    if (b == B_Y) {
        if (FX.listen) listen_stop();
        else if (scr_fx_hear(lane(), 1)) {
            FX.listen = 1;
            scr_fx_log("effects: hearing %s alone, with its %d effect%s", PNAME[lane()], FX.ch.n, FX.ch.n == 1 ? "" : "s");
        }
        return 0;
    }
    if (b == B_UP || b == B_DOWN) {
        int top = FX.ch.n < MD_FX_SLOTS ? FX.ch.n + 1 : MD_FX_SLOTS;
        int s = clampi(FX.sel + (b == B_UP ? -1 : 1), 0, top);
        if (s != FX.sel) { FX.sel = s; FX.par = 0; }
        return 0;
    }
    if (FX.sel == 0) {   /* the part */
        if ((b == B_LEFT || b == B_RIGHT) && FX.tg.nl > 1) {
            int was = FX.listen;
            listen_stop();
            FX.tg.li = (FX.tg.li + (b == B_LEFT ? -1 : 1) + FX.tg.nl) % FX.tg.nl;
            load_chain();
            scr_fx_log("effects: %s on %s, %d effect%s", PNAME[lane()], FX.tg.name, FX.ch.n, FX.ch.n == 1 ? "" : "s");
            if (was && scr_fx_hear(lane(), 1)) FX.listen = 1;   /* hearing the next part instead */
        } else if (b == B_L2 || b == B_R2) level(b == B_L2 ? -1 : 1, t);
        else if (b == B_A) FX.sel = 1;
        return 0;
    }
    if (b == B_A) { pick_open(); return 0; }
    if (FX.sel > FX.ch.n) return 0;   /* the empty slot: only A */
    if (b == B_LEFT || b == B_RIGHT) {
        int n = nparams(&FX.ch.slot[FX.sel - 1]);
        if (n > 1) FX.par = (FX.par + (b == B_LEFT ? -1 : 1) + n) % n;
    } else if (b == B_L2 || b == B_R2) nudge(FX.par, b == B_L2 ? -1 : 1, t);
    else if (b == B_X) {
        int s = FX.sel - 1, type = FX.ch.slot[s].type;
        char m[48];
        memmove(FX.ch.slot + s, FX.ch.slot + s + 1, sizeof FX.ch.slot[0] * (size_t)(FX.ch.n - s - 1));
        FX.ch.n--;
        if (FX.sel > FX.ch.n + 1) FX.sel = FX.ch.n + 1;
        FX.par = 0;
        scr_fx_log("effects: %s slot %d %s taken away", PNAME[lane()], s + 1, md_fx_name(type));
        if (!store(t)) { snprintf(m, sizeof m, "%s taken away", md_fx_name(type)); scr_fx_toast(m, t); }
    }
    return 0;
}

/* ------------------------------------------------------------------ moving */

int fxp_anim(double t)
{
    int k;
    FX.now = t;
    if (!FX.open) return -1;
    if (FX.listen && !scr_fx_hearing()) FX.listen = 0;   /* something else stopped it */
    if (FX.pick || still()) return -1;
    for (k = 0; k < FX.ch.n; k++) if (!md_fx_on_notes(FX.ch.slot[k].type)) return (int)(t * 20);
    return -1;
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
            ui_text(c, x + (w - ui_text_w(F_B13B, t)) / 2, y + fdy(F_B13B, h), F_B13B, col, t);
        } else {   /* the note and its harmony: two bars, the second as loud as its level */
            static const int UPS[7] = { 4, 6, 9, 6, 11, -4, -9 };
            int u = UPS[clampi(step_of(s, 0), 0, 6)];
            ui_fill(c, x + 6, y + h / 2 + 3, w - 12, 3, col);
            ui_fill(c, x + 6 + cc / 10, y + h / 2 + 3 - u * 1, w - 12 - cc / 10, 3, ui_mix(col, C_BG, 40 + b * 60 / 100));
            if (step_of(s, 0) == 3) ui_fill(c, x + 6, y + h / 2 + 3 - 9, w - 12, 3, ui_mix(col, C_BG, 40 + b * 60 / 100));
        }
        if (drums) { ui_fill(c, x, y, w, h, 0xA0140E0Cu); ui_text(c, x + 3, y + fdy(F_B8B, h), F_B8B, C_DIM, "no drums"); }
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
    if (still()) return 0;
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
    ui_round(c, 4, HD_Y, 320 - 8, HD_H, 3, sel ? C_PANEL2 : C_PANEL);
    ui_rframe(c, 4, HD_Y, 320 - 8, HD_H, 1, sel ? C_CREAM : C_EDGE);
    ui_round(c, x, HD_Y + 5, 8, HD_H - 10, 1, PCOL[k]);
    x += 13;
    if (sel && FX.tg.nl > 1) x += ui_text(c, x, HD_Y + fdy(F_B13B, HD_H), F_B13B, C_GOLD, UI_LEFT) + 3;
    x += ui_text(c, x, HD_Y + fdy(F_B13B, HD_H), F_B13B, C_CREAM, PNAME[k]);
    if (sel && FX.tg.nl > 1) x += ui_text(c, x + 3, HD_Y + fdy(F_B13B, HD_H), F_B13B, C_GOLD, UI_RIGHT) + 3;
    snprintf(s, sizeof s, "  effects " UI_MID " %s", FX.tg.name);
    ui_text_fit(c, x, HD_Y + fdy(F_B10S, HD_H), 200 - x > 30 ? 200 - x : 30, F_B10S, C_DIM, s);
    snprintf(s, sizeof s, "%slevel %d%%", FX.listen ? "hearing it " UI_MID " " : "", (int)lroundf(FX.ch.level * 100.0f));
    ui_text_right(c, 320 - 10, HD_Y + fdy(F_B10S, HD_H), F_B10S, FX.listen ? C_GOLD : C_DIM, s);
}

static int pic_x(void) { return SL_X + 4; }
static int pic_y(int k) { return SL_Y + k * (SL_H + SL_G) + 5; }

static void draw_slot(UiCanvas *c, int k)
{
    int x = SL_X, y = SL_Y + k * (SL_H + SL_G), w = SL_W, h = SL_H, sel = FX.sel == k + 1, tx = x + PIC_W + 10;
    uint32_t col = PCOL[lane()];
    char s[64], v[40];
    if (k >= FX.ch.n) {   /* empty */
        ui_fill(c, x, y, w, h, C_BG);
        ui_dashed(c, x, y, w, h, sel ? C_CREAM : C_EDGE);
        snprintf(s, sizeof s, "%d", k + 1);
        ui_text(c, x + 8, y + fdy(F_B10S, h), F_B10S, C_FAINT, s);
        if (k == FX.ch.n) ui_text(c, tx, y + fdy(F_B10S, h), F_B10S, sel ? C_CREAM : C_FAINT, sel ? "Empty: A adds an effect" : "Empty");
        return;
    }
    {
        const MdFxSlot *sl = &FX.ch.slot[k];
        int drums = lane() == MD_LAY_DRUMS && md_fx_on_notes(sl->type), q = sel ? FX.par : 0, bw = w - (tx - x) - 8, n = nparams(sl);
        ui_round(c, x, y, w, h, 3, ui_mix(col, C_PANEL, sel ? 30 : 18));
        ui_rframe(c, x, y, w, h, 1, sel ? C_CREAM : ui_mix(col, C_PANEL, 45));
        picture(c, pic_x(), pic_y(k), sl, anim_phase(sl), col, drums);
        ui_text(c, tx, y + 2, F_B11B, C_CREAM, md_fx_name(sl->type));
        if (sel && n > 1) {   /* which setting L2/R2 turn: 1 2 3, the chosen one lit */
            int d, xx = x + w - 6;
            for (d = n - 1; d >= 0; d--) {
                snprintf(s, sizeof s, "%d", d + 1);
                xx -= ui_text_w(F_B9B, s) + 6;
                if (d == q) ui_round(c, xx - 3, y + 2, ui_text_w(F_B9B, s) + 6, 13, 2, C_GOLD);
                ui_text(c, xx, y + 2 + fdy(F_B9B, 13), F_B9B, d == q ? C_DARK : C_DIM, s);
            }
        } else {
            snprintf(s, sizeof s, "%d", k + 1);
            ui_text_right(c, x + w - 6, y + 3, F_B9B, C_DIM, s);
        }
        if (md_fx_param_name(sl->type, q)) {
            md_fx_param_text(sl->type, q, sl->p[q], v, sizeof v);
            snprintf(s, sizeof s, "%s%s %s%s", sel && n > 1 ? UI_TRL " " : "", md_fx_param_name(sl->type, q), v, sel && n > 1 ? " " UI_TRR : "");
            ui_text_fit(c, tx, y + 17, w - (tx - x) - 6, F_B9M, sel ? C_GOLD : C_DIM, s);
        }
        if (!sel && md_fx_param_name(sl->type, 1)) {
            md_fx_param_text(sl->type, 1, sl->p[1], v, sizeof v);
            snprintf(s, sizeof s, "%s %s", md_fx_param_name(sl->type, 1), v);
            ui_text_right(c, x + w - 6, y + 17, F_B9M, C_DIM, s);
        }
        ui_fill(c, tx, y + h - 6, bw, 3, ui_mix(C_BG, C_PANEL, 50));   /* the setting, as a bar */
        ui_fill(c, tx, y + h - 6, bw * pct(sl->p[q]) / 100, 3, sel ? C_CREAM : col);
    }
}

static void draw_panel(UiCanvas *c)
{
    char s[80];
    int x = RP_X, y = SL_Y, w = RP_W, load, use, cost = chain_cost(), bw = w - 12, k, ph = 4 * (SL_H + SL_G) - SL_G;
    ui_round(c, x, y, w, ph, 3, C_PANEL);
    ui_rframe(c, x, y, w, ph, 1, C_EDGE);
    load = scr_fx_load();
    ui_text(c, x + 6, y + 4, F_B10B, C_GOLD, "Sound load");
    snprintf(s, sizeof s, "%d%%", load);
    ui_text_right(c, x + w - 6, y + 4, F_B10B, load > 75 ? C_RED : C_CREAM, s);
    ui_fill(c, x + 6, y + 19, bw, 6, ui_mix(C_BG, C_PANEL, 50));
    ui_fill(c, x + 6, y + 19, bw * clampi(load, 0, 100) / 100, 6, load > 75 ? C_RED : C_GOLD);
    ui_fill(c, x + 6 + bw * 75 / 100, y + 17, 1, 10, C_CREAM);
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
    use = scr_fx_in_use();
    ui_text(c, x + 6, y, F_B9M, C_DIM, FX.tg.written ? "In use (pads + this)" : "In use on the pads");
    snprintf(s, sizeof s, "%d of %d live", use, MD_FX_LIVE_LIMIT);
    ui_text(c, x + 6, y + 11, F_B11B, use > MD_FX_LIVE_LIMIT ? C_RED : C_CREAM, s);
    y += 27;
    if (use > MD_FX_LIVE_LIMIT) ui_wrap(c, x + 6, y, w - 10, 5, F_B9M, C_CREAM,
                                        "Past the live limit: the last ones play dry, in a mastered copy too.");
    else ui_wrap(c, x + 6, y, w - 10, 5, F_B9M, C_FAINT, "Costs and limit from a test copy of the chip: to check on the RG280V.");
}

static void draw_pick(UiCanvas *c, int bh)
{
    char s[64];
    int k, top = clampi(FX.pick_i - PK_ROWS / 2, 0, NORDER - PK_ROWS), y = PK_Y + 40, ph = bh - 2 * PK_Y;
    uint32_t col = PCOL[lane()];
    int swap = FX.sel - 1 < FX.ch.n;
    ui_round(c, PK_X, PK_Y, PK_W, ph, 4, C_PANEL);
    ui_rframe(c, PK_X, PK_Y, PK_W, ph, 1, C_CREAM);
    if (swap) snprintf(s, sizeof s, "Swap %s for", md_fx_name(FX.ch.slot[FX.sel - 1].type));
    else snprintf(s, sizeof s, "Add an effect to slot %d", FX.sel);
    ui_text(c, PK_X + 8, PK_Y + 5, F_B11B, C_GOLD, s);
    {   /* the starting points */
        int x = PK_X + 8;
        x += ui_text(c, x, PK_Y + 22, F_B9M, C_DIM, "Start " UI_TRL UI_TRR "  ");
        for (k = 0; k < 3; k++) {
            int tw = ui_text_w(F_B9B, START_NAME[k]) + 8;
            if (k == FX.pick_start) ui_round(c, x, PK_Y + 21, tw, 12, 3, col);
            ui_text(c, x + 4, PK_Y + 21 + fdy(F_B9B, 12), F_B9B, k == FX.pick_start ? C_DARK : C_DIM, START_NAME[k]);
            x += tw + 4;
        }
    }
    for (k = top; k < top + PK_ROWS && k < NORDER; k++, y += PK_RH) {
        int type = ORDER[k], on = k == FX.pick_i, cost = md_fx_cost(type);
        if (on) ui_round(c, PK_X + 4, y, PK_W - 8, PK_RH - 1, 3, C_PANEL2);
        if (on) ui_fill(c, PK_X + 6, y + 3, 3, PK_RH - 7, col);
        ui_text(c, PK_X + 14, y + fdy(F_B10S, PK_RH - 1), F_B10S, on ? C_CREAM : C_DIM, md_fx_name(type));
        ui_text(c, PK_X + 120, y + fdy(F_B9M, PK_RH - 1), F_B9M, C_FAINT, md_fx_kind(type));
        if (md_fx_on_notes(type)) snprintf(s, sizeof s, lane() == MD_LAY_DRUMS ? "not on drums" : "free");
        else snprintf(s, sizeof s, "+%d.%d%%", cost / 10, cost % 10);
        ui_text_right(c, PK_X + PK_W - 10, y + fdy(F_B9M, PK_RH - 1), F_B9M, on ? C_CREAM : C_DIM, s);
    }
    snprintf(s, sizeof s, "%d of %d", FX.pick_i + 1, NORDER);
    ui_text_right(c, PK_X + PK_W - 10, PK_Y + 6, F_B9M, C_FAINT, s);
}

static void hints_text(char *h, size_t n)
{
    const char *hear = FX.listen ? "stop" : "hear it";
    if (FX.pick) snprintf(h, n, UI_EM UI_TRU " " UI_TRD UI_EN " effect|" UI_EM UI_TRL " " UI_TRR UI_EN " start|" UI_EM "A" UI_EN " choose|" UI_EM "B" UI_EN " back");
    else if (FX.sel == 0) snprintf(h, n, UI_EM UI_TRL " " UI_TRR UI_EN " part|" UI_EM "L2 R2" UI_EN " level|" UI_EM "Y" UI_EN " %s|" UI_EM "B" UI_EN " back", hear);
    else if (FX.sel > FX.ch.n) snprintf(h, n, UI_EM "A" UI_EN " add an effect|" UI_EM "Y" UI_EN " %s|" UI_EM "B" UI_EN " back", hear);
    else snprintf(h, n, UI_EM UI_TRL " " UI_TRR UI_EN " setting|" UI_EM "L2 R2" UI_EN " turn|" UI_EM "A" UI_EN " swap|" UI_EM "X" UI_EN " remove|" UI_EM "Y" UI_EN " %s|" UI_EM "B" UI_EN " back", hear);
}

void fxp_draw(UiCanvas *c, double t, int bh, char *hint, size_t n)
{
    int k;
    FX.now = t;
    if (!FX.open) { if (n) hint[0] = 0; return; }
    draw_head(c);
    for (k = 0; k < MD_FX_SLOTS; k++) draw_slot(c, k);
    draw_panel(c);
    ui_text(c, SL_X + 4, SL_Y + 4 * (SL_H + SL_G) + 1, F_B9M, C_FAINT, FX.tg.pad >= 0 ? "then the pad's own EQ, tone and pan" : "then the part's own sound");
    if (FX.pick) draw_pick(c, bh);
    hints_text(hint, n);
}
