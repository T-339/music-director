/* screens.c: Music Director Lite's screens. The tab strip (its highlight glides to the new tab) with the beat lights,
 * Band (the home tab; L1 catches), Chords (L1 records a take, Start keeps it), placeholders for Pads and Song, the
 * hint bar, Help, the "Caught!" flight and short messages. Compose is in compose.c.
 * Colours are the full app's case style (Build 5.3). Only the areas that change are drawn again (lite_mark). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lite.h"

LiteState Lite;

/* One colour per part, everywhere (06-look-motion-sound.md). In md-core's layer order. */
const LitePart LITE_PART[NPART] = {
    { "Drums",    "Dr", 0xFFE0783Cu },
    { "Bass",     "Bs", 0xFF5AA2DCu },
    { "Pad",      "Pd", 0xFF9C80D6u },
    { "Arp",      "Ar", 0xFF4CC2AEu },
    { "Guitar",   "Gt", 0xFFE6B43Cu },
    { "Lead",     "Ld", 0xFFE2566Cu },
    { "Rising",   "Rs", 0xFF8CC86Au },
    { "Acoustic", "Ac", 0xFFCBA57Au },
};

static const char *TAB_NAME[T_COUNT] = { "Chords", "Band", "Compose", "Pads", "Song" };
const char *lite_tab_name(int tab) { return tab >= 0 && tab < T_COUNT ? TAB_NAME[tab] : "?"; }


static const char *const SHARP[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
/* md-core's scales (MdBandSet.scale), their notes and names */
static const int SCALE[6][7] = { { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 1, 3, 5, 7, 8, 10 },
                                 { 0, 2, 3, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 11 } };
static const char *const SCALE_NAME[6] = { "minor", "harmonic minor", "phrygian", "dorian", "mixolydian", "major" };
#define NKIT 7   /* md-core's synth kits, then the sampled ones from the sound set (md-lite.pack) */
static const char *const KIT_KEY[NKIT] = { "gated", "tight", "heavy", "brushes", "industrial", "gmd:0", "gmd:40" };
static const char *const KIT_NAME[NKIT] = { "Gated", "Tight", "Heavy", "Brushes", "Industrial", "Drum kit", "Brush kit" };

/* Each part's sounds (06-look-motion-sound.md section 1, "Used by"): the md-core synth voices it had, then the sampled
   instruments from the sound set that suit it. Keys as md-core's MdSound has them; "gm:N" is sampled. The drums'
   sounds are the Kit row's. Lead and Rising take turns (a rising melody takes over as the lead), so their two sounds
   swap as the melodies pass between them; NULL leaves the band's own mix of lead sounds. The set is a candidate:
   Terry picks what stays after listening (audition/). */
typedef struct { const char *key, *name; } Snd;
#define NSND 8
static const Snd SND[NPART][NSND] = {
    { { NULL, NULL } },
    { { "pulse", "Synth bass" }, { "gm:33", "Finger bass" }, { "gm:32", "Upright bass" }, { "sub", "Sub bass" } },
    { { "saw", "Warm pad" }, { "drawbar", "Drawbar organ" }, { "gm:0", "Grand piano" }, { "gm:4", "Electric piano" },
      { "gm:16", "Organ" }, { "gm:48", "Strings" }, { "gm:52", "Choir" } },
    { { "square", "Synth arp" }, { "pluck", "Pluck" }, { "gm:12", "Marimba" } },
    { { "", "Synth guitar" }, { "gm:27", "Clean guitar" }, { "gm:24", "Nylon guitar" } },
    { { NULL, "Band's mix" }, { "synth", "Synth lead" }, { "gm:0", "Grand piano" }, { "gm:61", "Brass" }, { "gm:12", "Marimba" } },
    { { NULL, "Band's mix" }, { "synth", "Synth lead" }, { "gm:48", "Strings" }, { "gm:61", "Brass" } },
    { { "pluck", "Pluck" }, { "gm:24", "Nylon guitar" }, { "gm:25", "Steel guitar" } },
};
static int snd_n(int k) { int n = 0; while (n < NSND && SND[k][n].name) n++; return n; }

/* every sampled sound Lite offers, for the start-up check (main.c) */
const char *const LITE_PACK_SOUNDS[LITE_NPACK] = { "gm:0", "gm:4", "gm:12", "gm:16", "gm:24", "gm:25", "gm:27", "gm:32",
                                                   "gm:33", "gm:48", "gm:52", "gm:61", "gmd:0", "gmd:40" };

static int dy(int f, int lh) { int d = lh - ui_lh(f); return d >= 0 ? d / 2 : -((1 - d) / 2); }
static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static int vis(const UiCanvas *c, int x, int y, int w, int h) { return x < c->cx1 && x + w > c->cx0 && y < c->cy1 && y + h > c->cy0; }
int lite_dy(int f, int lh) { return dy(f, lh); }
int lite_vis(const UiCanvas *c, int x, int y, int w, int h) { return vis(c, x, y, w, h); }

/* ------------------------------------------------------------------ the changed areas */

void lite_mark(int x, int y, int w, int h)
{
    int k;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    if (w <= 0 || h <= 0) return;
    for (k = 0; k < Lite.ndirty; k++) {   /* one that touches an area already marked joins it */
        LiteRect *r = &Lite.dirty[k];
        if (x <= r->x + r->w && r->x <= x + w && y <= r->y + r->h && r->y <= y + h) {
            int x1 = x + w > r->x + r->w ? x + w : r->x + r->w, y1 = y + h > r->y + r->h ? y + h : r->y + r->h;
            r->x = x < r->x ? x : r->x; r->y = y < r->y ? y : r->y;
            r->w = x1 - r->x; r->h = y1 - r->y;
            return;
        }
    }
    if (Lite.ndirty == MAX_DIRTY) { lite_mark_all(); return; }
    Lite.dirty[Lite.ndirty].x = x; Lite.dirty[Lite.ndirty].y = y; Lite.dirty[Lite.ndirty].w = w; Lite.dirty[Lite.ndirty].h = h;
    Lite.ndirty++;
}
void lite_mark_all(void) { Lite.ndirty = 1; Lite.dirty[0].x = 0; Lite.dirty[0].y = 0; Lite.dirty[0].w = W; Lite.dirty[0].h = H; }

/* ------------------------------------------------------------------ the tab strip and its gliding highlight */

#define BEAT_X (W - 44)
static int g_pill_w;   /* the screen's name on the left of the top bar, as wide as the widest name */
static int g_last_tab = T_BAND;   /* the screen before this one: a quick tap of L1 goes back to it */
static struct { int beat, lvl; } g_beat = { -1, 0 };   /* as drawn */
#define PILL_X 4

static void tab_layout(void)
{
    int i;
    g_pill_w = 0;
    for (i = 0; i < T_COUNT; i++) if (ui_text_w(F_B11B, TAB_NAME[i]) > g_pill_w) g_pill_w = ui_text_w(F_B11B, TAB_NAME[i]);
    g_pill_w += 16;
}
static double ease(double p) { p = p < 0 ? 0 : p > 1 ? 1 : p; return 1 - (1 - p) * (1 - p) * (1 - p); }
static double g_now;   /* the time of the last tick, for drawing */
static int g_land;     /* a catch is landing: the name lights, as Compose */

/* The top bar: the screen's name, how to reach the others (L1 held: the screen picker), and the beat lights */
static void tab_strip(UiCanvas *c)
{
    const int f = F_B11B, ty = 2 + dy(f, TOP_H - 5);
    const char *nm = g_land ? TAB_NAME[T_COMPOSE] : TAB_NAME[Lite.tab];
    int i, x, bw;
    if (!vis(c, 0, 0, W, TOP_H)) return;
    ui_fill(c, 0, 0, W, TOP_H - 1, C_GOLD);
    ui_fill(c, 0, TOP_H - 1, W, 1, C_MAROON);
    ui_round(c, PILL_X, 2, g_pill_w, TOP_H - 5, 3, g_land ? C_CREAM : C_MAROON);
    ui_text(c, PILL_X + (g_pill_w - ui_text_w(f, nm)) / 2, ty, f, g_land ? C_DARK : C_CREAM, nm);
    x = PILL_X + g_pill_w + 8;
    bw = ui_text_w(F_B8B, "L1") + 6;
    ui_round(c, x, 4, bw, 11, 3, C_BADGE);
    ui_text(c, x + 3, 4 + dy(F_B8B, 11), F_B8B, C_GOLD, "L1");
    ui_text(c, x + bw + 4, 2 + dy(F_B10S, TOP_H - 5), F_B10S, C_DARK, "held: screens");
    /* the beat lights: four, the one for this beat lit, brightest as the beat comes */
    for (i = 0; i < 4; i++) {
        uint32_t col = ui_mix(C_DARK, C_GOLD, 30);
        if (i == g_beat.beat) col = g_beat.lvl == 2 ? C_RED : g_beat.lvl == 1 ? ui_mix(C_RED, C_MAROON, 50) : C_MAROON;
        ui_disc(c, BEAT_X + 6 + i * 10, 9, i == 0 ? 4 : 3, col);
    }
}

static void go_tab(int tab, double t)
{
    (void)t;
    if (tab < 0 || tab >= T_COUNT || tab == Lite.tab) return;
    if (fx_is_open() && fx_from() == Lite.tab) fx_close();
    g_last_tab = Lite.tab;
    Lite.tab = tab;
    lite_mark_all();
    lite_log("tab: %s", TAB_NAME[tab]);
    if (tab == T_COMPOSE && comp_catches()) lite_tip_done(TIP_CAUGHT);
    if (tab == T_PADS && comp_catches()) lite_tip_done(TIP_SHAPE);
}

/* ------------------------------------------------------------------ the screen picker (L1 held)

   The five screens around the middle, each where its D-pad direction points (Terry's sketch, as in the full app): Up
   Band, Right Compose, Down Pads, Down and Left together Song, Left Chords. It shows once L1 has been held a moment
   (or at the first direction); letting go of L1 goes to the one picked. A quick tap of L1 goes back to the last
   screen. While L1 is held the other buttons wait. */
#define RAD_SHOW_S 0.15
#define RAD_TAP_S 0.3
#define RAD_TW 74
#define RAD_TH 30
static struct { int held, shown, pick, dirs; double t0; } RD = { .pick = -1 };
static const int RAD_DX[T_COUNT] = { -105, 0, 105, 0, -90 }, RAD_DY[T_COUNT] = { 0, -70, 0, 70, 52 };
static const char *const RAD_DIR[T_COUNT] = { UI_TRL, UI_TRU, UI_TRR, UI_TRD, UI_TRD UI_TRL };
const char *lite_tab_dir(int tab) { static const char *const W8[T_COUNT] = { "Left", "Up", "Right", "Down", "Down and Left" }; return tab >= 0 && tab < T_COUNT ? W8[tab] : ""; }

static void rad_mark(void) { lite_mark(0, BODY_Y, W, BODY_H); lite_mark(0, H - HINT_H, W, HINT_H); }

static int rad_press(int b, double t)   /* 1: taken */
{
    if (b == B_L1 && !RD.held) {
        RD.held = 1; RD.shown = 0; RD.pick = -1; RD.dirs = 0; RD.t0 = t;
        return 1;
    }
    if (!RD.held) return 0;
    if (b >= B_UP && b <= B_RIGHT) {
        RD.dirs |= 1 << b;
        if ((RD.dirs >> B_DOWN & 1) && (RD.dirs >> B_LEFT & 1)) RD.pick = T_SONG;
        else RD.pick = b == B_UP ? T_BAND : b == B_RIGHT ? T_COMPOSE : b == B_DOWN ? T_PADS : T_CHORDS;
        if (!RD.shown) lite_log("screens: open");
        RD.shown = 1;
        rad_mark();
    }
    return 1;
}

static int rad_release(int b, double t)   /* 1: taken */
{
    if (!RD.held) return 0;
    if (b >= B_UP && b <= B_RIGHT) { RD.dirs &= ~(1 << b); return 1; }
    if (b != B_L1) return 1;
    RD.held = 0;
    if (RD.pick >= 0) { lite_log("screens: %s", TAB_NAME[RD.pick]); go_tab(RD.pick, t); }
    else if (t - RD.t0 < RAD_TAP_S) { lite_log("screens: back to %s", TAB_NAME[g_last_tab]); go_tab(g_last_tab, t); }
    RD.shown = 0;
    lite_mark_all();
    return 1;
}

static void rad_draw(UiCanvas *c)
{
    int cx = W / 2, cy = BODY_Y + BODY_H / 2, i;
    if (!vis(c, 0, BODY_Y, W, BODY_H)) return;
    ui_fill(c, 0, BODY_Y, W, BODY_H, 0xC8140E0Cu);   /* the screen dimmed behind it */
    ui_disc(c, cx, cy, 23, C_PANEL);
    ui_ring(c, cx, cy, 23, C_EDGE);
    ui_text(c, cx - ui_text_w(F_B11B, "L1") / 2, cy - 12, F_B11B, C_GOLD, "L1");
    ui_text(c, cx - ui_text_w(F_B8B, "screens") / 2, cy + 2, F_B8B, C_DIM, "screens");
    for (i = 0; i < T_COUNT; i++) {
        int x = cx + RAD_DX[i] - RAD_TW / 2, y = cy + RAD_DY[i] - RAD_TH / 2, sel = i == RD.pick;
        ui_round(c, x, y, RAD_TW, RAD_TH, 4, sel ? C_MAROON : C_PANEL);
        ui_rframe(c, x, y, RAD_TW, RAD_TH, 1, sel ? C_CREAM : C_EDGE);
        ui_text(c, x + (RAD_TW - ui_text_w(F_B9B, RAD_DIR[i])) / 2, y + 2, F_B9B, sel ? C_CREAM : C_GOLD, RAD_DIR[i]);
        ui_text(c, x + (RAD_TW - ui_text_w(F_B11B, TAB_NAME[i])) / 2, y + 13, F_B11B, sel ? C_CREAM : C_DIM, TAB_NAME[i]);
        if (i == Lite.tab) ui_disc(c, x + 7, y + 7, 2, C_GOLD);   /* where you are */
    }
}

/* ------------------------------------------------------------------ short messages, and a catch flying into Compose */

#define TOAST_Y (TOP_H + 2)
#define TOAST_H 17
#define TOAST_S 1.6
static struct { char msg[64]; double t0; int on, x, w; } g_toast;

static void toast_area(int *x, int *w)   /* "Caught!" sits under the Compose tab; other messages in the middle */
{
    int tw = ui_text_w(F_B11B, g_toast.msg) + 16, cx = W / 2;
    if (!strcmp(g_toast.msg, "Caught!")) cx = PILL_X + g_pill_w / 2;
    *x = clampi(cx - tw / 2, 2, W - 2 - tw); *w = tw;
}
void lite_toast(const char *msg, double t)
{
    if (g_toast.on) lite_mark(g_toast.x, TOAST_Y, g_toast.w, TOAST_H);
    snprintf(g_toast.msg, sizeof g_toast.msg, "%s", msg);
    g_toast.t0 = t; g_toast.on = 1;
    toast_area(&g_toast.x, &g_toast.w);
    lite_mark(g_toast.x, TOAST_Y, g_toast.w, TOAST_H);
    lite_log("message: %s", msg);
}
static void toast_draw(UiCanvas *c)
{
    if (!g_toast.on || !vis(c, g_toast.x, TOAST_Y, g_toast.w, TOAST_H)) return;
    ui_round(c, g_toast.x, TOAST_Y, g_toast.w, TOAST_H, 4, C_CREAM);
    ui_rframe(c, g_toast.x, TOAST_Y, g_toast.w, TOAST_H, 1, C_MAROON);
    ui_text(c, g_toast.x + 8, TOAST_Y + dy(F_B11B, TOAST_H), F_B11B, C_DARK, g_toast.msg);
}

/* The flight (06-look-motion-sound.md, "Catch"): the area flashes for FLASH_S, then a block of the part colours
   shrinks and flies to the Compose tab in FLY_S, the tab lights for LAND_S, and "Caught!" shows. */
#define FLASH_S 0.15
#define FLY_S 0.35
#define LAND_S 0.3
#define BLK_W 28
#define BLK_H 12
static struct { int on, x, y, w, h, bx, by; unsigned parts; double t0; } g_fly;

static void fly_block(double t, int *x, int *y, int *w, int *h)   /* the block now (0 size: not flying) */
{
    double p = (t - g_fly.t0 - FLASH_S) / FLY_S, e;
    int fx = g_fly.x + g_fly.w / 2, fy = g_fly.y + g_fly.h / 2, tx = PILL_X + g_pill_w / 2, ty = 9;
    *w = *h = 0;
    if (p < 0 || p >= 1) return;
    e = ease(p);
    *w = (int)lround(BLK_W * (1 - 0.5 * e)); *h = (int)lround(BLK_H * (1 - 0.5 * e));
    *x = fx + (int)lround((tx - fx) * e) - *w / 2;
    *y = fy + (int)lround((ty - fy) * e) - (int)lround(18 * sin(p * 3.14159)) - *h / 2;   /* a small arc */
}
void lite_fly(int x, int y, int w, int h, unsigned parts, double t)
{
    if (lite_calm()) { lite_toast("Caught!", t); return; }
    if (g_fly.on) lite_mark_all();
    g_fly.on = 1; g_fly.x = x; g_fly.y = y; g_fly.w = w; g_fly.h = h; g_fly.parts = parts ? parts : 1; g_fly.t0 = t;
    g_fly.bx = -1;
    lite_mark(x, y, w, h);
}
static int fly_tick(double t)
{
    double age = t - g_fly.t0;
    int x, y, w, h, tx = PILL_X, tw = g_pill_w;
    if (!g_fly.on) return 0;
    if (age < FLASH_S + 0.06) lite_mark(g_fly.x, g_fly.y, g_fly.w, g_fly.h);
    if (g_fly.bx >= 0) lite_mark(g_fly.bx - 1, g_fly.by - 1, BLK_W + 2, BLK_H + 2);   /* where it was */
    fly_block(t, &x, &y, &w, &h);
    if (w) { g_fly.bx = x; g_fly.by = y; lite_mark(x - 1, y - 1, BLK_W + 2, BLK_H + 2); } else g_fly.bx = -1;
    g_land = age >= FLASH_S + FLY_S - 0.05;
    if (g_land) lite_mark(tx, 0, tw, TOP_H - 1);   /* the tab lights as it lands */
    if (age >= FLASH_S + FLY_S + LAND_S) {
        g_fly.on = 0; g_land = 0;
        lite_mark(tx, 0, tw, TOP_H - 1);
        lite_toast("Caught!", t);
        return 0;
    }
    return 1;
}
static void fly_draw(UiCanvas *c)
{
    double age = g_now - g_fly.t0;
    int x, y, w, h, k, n = 0, i;
    if (!g_fly.on) return;
    if (age < FLASH_S && vis(c, g_fly.x, g_fly.y, g_fly.w, g_fly.h))   /* the flash: cream, fading */
        ui_fill(c, g_fly.x, g_fly.y, g_fly.w, g_fly.h, ((uint32_t)(int)lround(150 * (1 - age / FLASH_S)) << 24) | (C_CREAM & 0xFFFFFFu));
    fly_block(g_now, &x, &y, &w, &h);
    if (w && vis(c, x, y, w, h)) {   /* the block: a stripe for each part caught */
        for (k = 0; k < NPART; k++) n += g_fly.parts >> k & 1;
        ui_fill(c, x - 1, y - 1, w + 2, h + 2, C_CREAM);
        for (k = 0, i = 0; k < NPART; k++) if (g_fly.parts >> k & 1) {
            int x0 = x + w * i / n, x1 = x + w * (i + 1) / n;
            ui_fill(c, x0, y, x1 - x0, h, LITE_PART[k].col);
            i++;
        }
    }
}

/* ------------------------------------------------------------------ the hint bar */

/* Items separated by '|'. In each, what's between UI_EM and UI_EN is a button, drawn as a small black badge with gold
   letters (round for one letter), as in the full app; the rest is its words. */
static int hint_item(UiCanvas *c, int x, int y, const char *s, int draw);
int lite_hint_item(UiCanvas *c, int x, int y, const char *s, int draw) { return hint_item(c, x, y, s, draw); }
static int hint_item(UiCanvas *c, int x, int y, const char *s, int draw)
{
    int x0 = x;
    while (*s) {
        if (*s == 0x0e) {
            char b[24];
            int n = 0, bw, round;
            s++;
            while (*s && *s != 0x0f && n < 23) b[n++] = *s++;
            b[n] = 0;
            if (*s == 0x0f) s++;
            round = n == 1 && (unsigned char)b[0] >= 'A';
            bw = ui_text_w(F_B8B, b) + 4;
            if (bw < 11) bw = 11;
            if (draw) {
                ui_round(c, x, y, bw, 11, round ? 4 : 3, C_BADGE);
                ui_text(c, x + (bw - ui_text_w(F_B8B, b) + 1) / 2, y + dy(F_B8B, 11), F_B8B, C_GOLD, b);
            }
            x += bw;
            if (*s == ' ') { s++; x += 3; }
        } else {
            char w[96];
            int n = 0;
            while (*s && *s != 0x0e && n < 95) w[n++] = *s++;
            w[n] = 0;
            if (draw) ui_text(c, x, y + dy(F_B10S, 11), F_B10S, C_CREAM, w);
            x += ui_text_w(F_B10S, w);
        }
    }
    return x - x0;
}
static void hints(UiCanvas *c, const char *h);
void lite_hints(UiCanvas *c, const char *h) { hints(c, h); }
static void hints(UiCanvas *c, const char *h)
{
    char item[8][96];
    int n = 0, w[8], total = 0, k, x, gap, y = H - HINT_H;
    if (!vis(c, 0, y, W, HINT_H)) return;
    ui_fill(c, 0, y, W, HINT_H, C_MAROON);
    while (*h && n < 8) {
        int m = 0;
        while (h[m] && h[m] != '|' && m < 95) { item[n][m] = h[m]; m++; }
        item[n][m] = 0;
        h += m; if (*h == '|') h++;
        w[n] = hint_item(c, 0, 0, item[n], 0);
        if (total + w[n] + (n ? 8 : 0) > W - 8) break;
        total += w[n] + (n ? 8 : 0);
        n++;
    }
    if (!n) return;
    gap = n > 1 ? (W - 8 - (total - 8 * (n - 1))) / (n - 1) : 0;
    if (gap > 30) gap = 30;
    x = 4;
    for (k = 0; k < n; k++) { hint_item(c, x, y + 1, item[k], 1); x += w[k] + gap; }
}

/* ------------------------------------------------------------------ Band */

/* the rows on the left: five settings, then a row per part */
enum { R_ENERGY, R_STYLE, R_TEMPO, R_KEY, R_KIT, R_PART0, R_COUNT = R_PART0 + NPART };
static const char *const ROW_NAME[R_PART0] = { "Energy", "Style", "Tempo", "Key", "Kit" };

#define LIST_X 4
#define LIST_W 128
#define ROW_H 15
#define LIST_Y (BODY_Y + 4)
static int row_y(int r) { return LIST_Y + r * ROW_H + (r >= R_PART0 ? 3 : 0); }

#define RX 136                 /* the right-hand side: the chord panel, the energy lights and the columns */
#define RW (W - RX - 4)
#define INFO_Y (BODY_Y + 4)
#define INFO_H 30
#define EN_Y (INFO_Y + INFO_H + 4)
#define EN_H 8
#define NLIGHT 20
#define COL_Y (EN_Y + EN_H + 6)
#define COL_B (H - HINT_H - 16)   /* the columns' bottom; their tags below */
#define COL_W 19
#define COL_GAP 3
static int col_x(int k) { return RX + 2 + k * (COL_W + COL_GAP); }

static struct {
    int sel;
    MdBandSet set;
    float lvl[NPART];
    int off[NPART], solo;
    int kit, snd[NPART];   /* the Kit row's choice, and each part's sound (SND; the drums' is the kit) */
    float bpm;
    int on;
    /* the columns: where they are (0..1), their peaks, and the pixels as drawn */
    float col[NPART], peak[NPART];
    double peak_t[NPART], last_t, calm_t;
    int col_px[NPART], peak_px[NPART];
    float energy; int elit;
    char chord[8], next[8], section[24];
    int following;
} BD;

static float heard(int k) { return BD.off[k] || (BD.solo >= 0 && BD.solo != k) ? 0 : BD.lvl[k]; }

static void band_levels(void)   /* the levels as heard: 0 for a part left out, or every other part while one plays alone */
{
    float m[NPART];
    int k;
    if (!lite_player()) return;
    for (k = 0; k < NPART; k++) m[k] = heard(k);
    lite_lock(); md_player_band_levels(lite_player(), m); lite_unlock();
}
static void band_set(void)
{
    if (!lite_player()) return;
    lite_lock(); md_band_set(md_player_band_get(lite_player()), &BD.set); lite_unlock();
}
static void band_play(int on)
{
    if (on) comp_stop();
    BD.on = on;
    if (lite_player()) { lite_lock(); md_player_band(lite_player(), on); lite_unlock(); }
    lite_log("band: %s", on ? "on" : "off");
    lite_mark(RX, INFO_Y, RW, INFO_H);
    if (!on) lite_mark(BEAT_X, 0, W - BEAT_X, TOP_H - 1);
}

void lite_band_off(void)   /* the band stopped by itself (listening to a catch stops it) */
{
    if (!BD.on) return;
    BD.on = 0;
    lite_log("band: off (a catch plays)");
    lite_mark(RX, INFO_Y, RW, INFO_H);
    lite_mark(BEAT_X, 0, W - BEAT_X, TOP_H - 1);
}

void lite_band_stop(void) { if (BD.on) band_play(0); }

static void band_init(void)
{
    MdPlayer *p = lite_player();
    int k;
    BD.solo = -1;
    BD.bpm = 100;
    md_band_default(&BD.set);
    for (k = 0; k < NPART; k++) BD.lvl[k] = 0.6f;
    if (p) {
        MdSongInfo inf;
        MdSound snd;
        const MdBandSet *sb = md_song_band(lite_song());
        lite_lock();
        md_band_get(md_player_band_get(p), &BD.set);
        lite_unlock();
        for (k = 0; k < NPART; k++) BD.lvl[k] = sb->mix[k];
        md_song_info(lite_song(), &inf);
        BD.bpm = inf.bpm;
        md_song_sound(lite_song(), &snd);
        for (k = 0; k < NKIT; k++) if (!strcmp(snd.kit, KIT_KEY[k])) BD.kit = k;
        for (k = 1; k < NPART; k++) {   /* each part's sound as the song has it (Lead and Rising: the band's mix) */
            const char *cur = k == 1 ? snd.bass : k == 2 ? snd.pad : k == 3 ? snd.arp : k == 4 ? snd.tone : k == 7 ? snd.ac : NULL;
            int i;
            for (i = 0; cur && i < snd_n(k); i++) if (SND[k][i].key && !strcmp(cur, SND[k][i].key)) BD.snd[k] = i;
            if (cur && md_gm_code(cur) >= 0) lite_gm_want(md_gm_code(cur));   /* an opened song's sampled sounds */
        }
        if (md_gm_code(KIT_KEY[BD.kit]) >= 0) lite_gm_want(md_gm_code(KIT_KEY[BD.kit]));
    }
    BD.set.inten = 0.35f;              /* the band starts softly */
    BD.set.follow = MD_FOLLOW_CHORDS;  /* and follows the chords played on Chords */
    BD.set.style = MD_BSTYLE_ROCK; BD.set.blend = 1;
    if (BD.set.scale < 0 || BD.set.scale > 5) BD.set.scale = 0;
    BD.energy = BD.set.inten;
    band_set();
    band_levels();
    band_play(1);
}

static void band_value(int r, char *o, size_t n)
{
    if (r == R_ENERGY) snprintf(o, n, "%d%%", (int)lroundf(BD.set.inten * 100));
    else if (r == R_STYLE) snprintf(o, n, "%s", md_band_style_names[clampi(BD.set.style, 0, MD_BSTYLE_COUNT - 1)]);
    else if (r == R_TEMPO) snprintf(o, n, "%.0f BPM", BD.bpm);
    else if (r == R_KEY) snprintf(o, n, "%s %s", SHARP[BD.set.key % 12], SCALE_NAME[BD.set.scale]);
    else if (r == R_KIT) snprintf(o, n, "%s", KIT_NAME[BD.kit]);
    else {
        int k = r - R_PART0;
        if (BD.solo == k) snprintf(o, n, "Alone");
        else if (BD.off[k]) snprintf(o, n, "Out");
        else snprintf(o, n, "%d%%", (int)lroundf(BD.lvl[k] * 100));
    }
}

static void band_change(int d)   /* Left/Right on the picked row */
{
    int r = BD.sel;
    if (r == R_ENERGY) { BD.set.inten = clampf(roundf(BD.set.inten * 20 + d) / 20, 0, 1); band_set(); lite_mark(RX, EN_Y - 2, RW, EN_H + 6); lite_tip_done(TIP_BAND); }
    else if (r == R_STYLE) { BD.set.style = (BD.set.style + d + MD_BSTYLE_COUNT) % MD_BSTYLE_COUNT; BD.set.blend = 1; band_set(); }
    else if (r == R_TEMPO) {
        BD.bpm = clampf(BD.bpm + 5 * d, 60, 180);
        if (lite_player()) { lite_lock(); md_player_set_bpm(lite_player(), lite_song(), BD.bpm); lite_unlock(); }
    } else if (r == R_KEY) {
        BD.set.key = (BD.set.key + d + 12) % 12;
        band_set();
        if (lite_player()) { lite_lock(); md_band_follow_clear(md_player_band_get(lite_player())); lite_unlock(); }
    } else if (r == R_KIT) {
        BD.kit = (BD.kit + d + NKIT) % NKIT;
        if (lite_player()) {
            MdSound snd;
            lite_lock();
            md_song_sound(lite_song(), &snd);
            snprintf(snd.kit, sizeof snd.kit, "%s", KIT_KEY[BD.kit]);
            md_song_set_sound(lite_song(), &snd);
            md_player_sound(lite_player(), lite_song());
            lite_unlock();
            band_levels();
            if (md_gm_code(KIT_KEY[BD.kit]) >= 0) lite_gm_want(md_gm_code(KIT_KEY[BD.kit]));
        }
    } else {
        int k = r - R_PART0;
        BD.lvl[k] = clampf(roundf(BD.lvl[k] * 20 + d) / 20, 0, 1);
        band_levels();
        lite_mark(col_x(k), COL_Y, COL_W, COL_B - COL_Y);
    }
    lite_mark(LIST_X, row_y(r), LIST_W, ROW_H);
    lite_save_soon(g_now);
    {
        char v[32];
        band_value(r, v, sizeof v);
        lite_log("band: %s %s", r < R_PART0 ? ROW_NAME[r] : LITE_PART[r - R_PART0].name, v);
    }
}

static const char *part_sound_name(int k) { return k == 0 ? KIT_NAME[BD.kit] : SND[k][BD.snd[k]].name; }

/* A / B on a part's row: its next / previous sound (the drums': the kit) */
static void part_sound(int k, int d)
{
    MdSound snd;
    const char *key;
    if (k == 0) {
        int r = BD.sel;
        BD.sel = R_KIT; band_change(d); BD.sel = r;
        lite_mark(0, H - HINT_H, W, HINT_H);
        return;
    }
    BD.snd[k] = (BD.snd[k] + d + snd_n(k)) % snd_n(k);
    key = SND[k][BD.snd[k]].key;
    if (lite_player()) {
        lite_lock();
        md_song_sound(lite_song(), &snd);
        if (k == 1) snprintf(snd.bass, sizeof snd.bass, "%s", key);
        else if (k == 2) snprintf(snd.pad, sizeof snd.pad, "%s", key);
        else if (k == 3) snprintf(snd.arp, sizeof snd.arp, "%s", key);
        else if (k == 4) snprintf(snd.tone, sizeof snd.tone, "%s", key);
        else if (k == 7) snprintf(snd.ac, sizeof snd.ac, "%s", key);
        else {   /* Lead and Rising: the two take turns */
            const char *lead = SND[5][BD.snd[5]].key, *rise = SND[6][BD.snd[6]].key;
            if (!lead && !rise) { snd.nleads = 3; strcpy(snd.leads[0], "synth"); strcpy(snd.leads[1], "guitar"); strcpy(snd.leads[2], "brass"); }
            else { snd.nleads = 2; snprintf(snd.leads[0], 16, "%s", lead ? lead : "synth"); snprintf(snd.leads[1], 16, "%s", rise ? rise : "synth"); }
        }
        md_song_set_sound(lite_song(), &snd);
        md_player_sound(lite_player(), lite_song());
        lite_unlock();
        band_levels();
        if (key && md_gm_code(key) >= 0) lite_gm_want(md_gm_code(key));
    }
    lite_log("band: %s sound %s", LITE_PART[k].name, SND[k][BD.snd[k]].name);
    lite_save_soon(g_now);
    lite_mark(0, H - HINT_H, W, HINT_H);
}

static void band_catch(double t)   /* L1: the last 4 bars, flashing and flying into Compose */
{
    unsigned parts = 0;
    int k;
    if (comp_catch_band(t) < 0) return;
    lite_tip_done(TIP_CATCH);
    for (k = 0; k < NPART; k++) if (heard(k) > 0) parts |= 1u << k;
    if (Lite.tab == T_BAND) lite_fly(RX, COL_Y, RW, COL_B - COL_Y, parts, t);
    else lite_fly(4, BODY_Y + 2, W - 8, 22, parts, t);
}

static void press_band(int b, double t)
{
    (void)t;
    if (b == B_UP || b == B_DOWN) {
        int old = BD.sel;
        BD.sel = clampi(BD.sel + (b == B_UP ? -1 : 1), 0, R_COUNT - 1);
        if (BD.sel == old) return;
        lite_mark(LIST_X, row_y(old), LIST_W, ROW_H);
        lite_mark(LIST_X, row_y(BD.sel), LIST_W, ROW_H);
        lite_mark(RX, COL_Y - 1, RW, H - HINT_H - COL_Y + 1);   /* the picked part's column outline and tag */
        if (old >= R_PART0 || BD.sel >= R_PART0) lite_mark(0, H - HINT_H, W, HINT_H);   /* a part's row names its sound */
    } else if (b == B_LEFT || b == B_RIGHT) band_change(b == B_LEFT ? -1 : 1);
    else if ((b == B_A || b == B_B) && BD.sel >= R_PART0) part_sound(BD.sel - R_PART0, b == B_A ? 1 : -1);
    else if ((b == B_Y || b == B_X) && BD.sel >= R_PART0) {
        int k = BD.sel - R_PART0;
        if (b == B_Y) { BD.solo = BD.solo == k ? -1 : k; if (BD.solo >= 0) BD.off[k] = 0; }
        else { BD.off[k] = !BD.off[k]; if (BD.off[k] && BD.solo == k) BD.solo = -1; }
        band_levels();
        lite_log("band: %s %s", LITE_PART[k].name, BD.solo == k ? "alone" : BD.off[k] ? "left out" : BD.solo >= 0 ? "(another alone)" : "back in");
        lite_mark(LIST_X, row_y(R_PART0), LIST_W, row_y(R_COUNT) - row_y(R_PART0));
        lite_mark(RX, COL_Y - 1, RW, H - HINT_H - COL_Y + 1);
    }
}

/* the live readings, 20 times a second: the meters, the energy and the band's chord */
static int band_tick(double t)
{
    float m[MD_METERS], tgt[NPART];
    MdBandInfo bi;
    int k, moving = 0, calm = lite_calm(), changed = 0, elit;
    double dt = BD.last_t > 0 ? t - BD.last_t : 0.05;
    char section[24];
    BD.last_t = t;
    if (dt > 0.2) dt = 0.2;
    memset(&bi, 0, sizeof bi);
    if (!Lite.still && lite_player()) {
        lite_lock();
        md_player_meters(lite_player(), m);
        md_band_info(md_player_band_get(lite_player()), &bi);
        lite_unlock();
        for (k = 0; k < NPART; k++) {   /* the level heard, on a scale of about 27 dB */
            float x = m[MD_METER_LAY + k];
            tgt[k] = x > 0.0001f ? clampf((20.0f * log10f(x) + 30.0f) / 27.0f, 0, 1) : 0;
        }
        if (!BD.on) memset(tgt, 0, sizeof tgt);
    } else {   /* held steady for the test pictures: each column at its level as heard */
        for (k = 0; k < NPART; k++) tgt[k] = heard(k);
        bi.energy = BD.set.inten;
        snprintf(bi.chord, sizeof bi.chord, "%s%s", SHARP[BD.set.key % 12], SCALE[BD.set.scale][2] == 3 ? "m" : "");
        bi.section = BD.set.inten < 0.3f ? "Calm" : BD.set.inten < 0.6f ? "Build" : BD.set.inten < 0.85f ? "Battle" : "Full assault";
    }
    if (Lite.help || Lite.tab != T_BAND) return 0;

    /* the columns rise quickly and fall smoothly; the peak waits a moment, then drifts down. Calm: twice a second, still */
    if (calm && !Lite.still && t - BD.calm_t < 0.5) goto info;
    BD.calm_t = t;
    for (k = 0; k < NPART; k++) {
        int cp, pp, hgt = COL_B - COL_Y - 2;
        if (calm) BD.col[k] = BD.peak[k] = tgt[k];
        else {
            if (tgt[k] > BD.col[k]) BD.col[k] += (tgt[k] - BD.col[k]) * 0.6f;
            else BD.col[k] -= (float)(1.2 * dt) > BD.col[k] - tgt[k] ? BD.col[k] - tgt[k] : (float)(1.2 * dt);
            if (fabsf(BD.col[k] - tgt[k]) < 0.01f) BD.col[k] = tgt[k];
            if (BD.col[k] >= BD.peak[k]) { BD.peak[k] = BD.col[k]; BD.peak_t[k] = t; }
            else if (t - BD.peak_t[k] > 0.4) { BD.peak[k] -= (float)(0.5 * dt); if (BD.peak[k] < BD.col[k]) BD.peak[k] = BD.col[k]; }
            if (BD.col[k] != tgt[k] || BD.peak[k] > BD.col[k]) moving = 1;
        }
        cp = (int)lroundf(BD.col[k] * hgt); pp = (int)lroundf(BD.peak[k] * hgt);
        if (cp != BD.col_px[k] || pp != BD.peak_px[k]) { BD.col_px[k] = cp; BD.peak_px[k] = pp; lite_mark(col_x(k), COL_Y, COL_W, COL_B - COL_Y); }
    }
info:
    /* the energy lights fill like a level as the band's energy moves towards its setting */
    BD.energy = bi.energy;
    elit = (int)lroundf(clampf(BD.energy, 0, 1) * NLIGHT);
    if (elit != BD.elit) { BD.elit = elit; lite_mark(RX, EN_Y - 2, RW, EN_H + 6); }
    snprintf(section, sizeof section, "%s", BD.on ? (bi.section ? bi.section : "") : "Stopped");
    if (strcmp(bi.chord, BD.chord) || strcmp(bi.next, BD.next) || strcmp(section, BD.section) || bi.following != BD.following) changed = 1;
    if (changed) {
        snprintf(BD.chord, sizeof BD.chord, "%s", bi.chord); snprintf(BD.next, sizeof BD.next, "%s", bi.next);
        snprintf(BD.section, sizeof BD.section, "%s", section); BD.following = bi.following;
        lite_mark(RX, INFO_Y, RW, INFO_H);
    }
    return moving;
}

static void draw_band(UiCanvas *c)
{
    int r, k;
    char v[40];
    /* the rows */
    for (r = 0; r < R_COUNT; r++) {
        int y = row_y(r), sel = r == BD.sel, x = LIST_X + 6, part = r - R_PART0;
        uint32_t tc = C_CREAM;
        if (!vis(c, LIST_X, y, LIST_W, ROW_H)) continue;
        ui_round(c, LIST_X, y, LIST_W, ROW_H - 1, 3, sel ? C_PANEL2 : C_PANEL);
        if (sel) ui_rframe(c, LIST_X, y, LIST_W, ROW_H - 1, 1, C_CREAM);
        if (part >= 0) {
            ui_round(c, x - 1, y + 3, 6, ROW_H - 7, 1, heard(part) > 0 ? LITE_PART[part].col : ui_mix(LITE_PART[part].col, C_PANEL, 35));
            x += 9;
            if (heard(part) <= 0) tc = C_FAINT;
        }
        ui_text(c, x, y + dy(F_B10S, ROW_H - 1), F_B10S, tc, r < R_PART0 ? ROW_NAME[r] : LITE_PART[part].name);
        band_value(r, v, sizeof v);
        if (sel) {
            int vw = ui_text_w(F_B10S, v), xr = LIST_X + LIST_W - 6;
            ui_text(c, xr - ui_text_w(F_B10S, UI_RIGHT), y + dy(F_B10S, ROW_H - 1), F_B10S, C_GOLD, UI_RIGHT);
            xr -= ui_text_w(F_B10S, UI_RIGHT) + 3;
            ui_text_right(c, xr, y + dy(F_B10S, ROW_H - 1), F_B10S, C_CREAM, v);
            ui_text(c, xr - vw - 3 - ui_text_w(F_B10S, UI_LEFT), y + dy(F_B10S, ROW_H - 1), F_B10S, C_GOLD, UI_LEFT);
        } else ui_text_right(c, LIST_X + LIST_W - 6, y + dy(F_B10S, ROW_H - 1), F_B10S, part >= 0 && (BD.solo == part) ? C_GOLD : C_DIM, v);
    }
    /* the band's chord now and next, and what it's doing */
    if (vis(c, RX, INFO_Y, RW, INFO_H)) {
        int x = RX + 8;
        ui_round(c, RX, INFO_Y, RW, INFO_H, 3, C_PANEL);
        ui_rframe(c, RX, INFO_Y, RW, INFO_H, 1, C_EDGE);
        if (BD.on && BD.chord[0]) {
            x += ui_text(c, x, INFO_Y + dy(F_B15B, INFO_H), F_B15B, C_CREAM, BD.chord);
            if (BD.next[0]) {
                snprintf(v, sizeof v, " " UI_ARR " %s", BD.next);
                ui_text(c, x + 2, INFO_Y + dy(F_B11S, INFO_H), F_B11S, C_DIM, v);
            }
        } else ui_text(c, x, INFO_Y + dy(F_B13B, INFO_H), F_B13B, C_DIM, "Band");
        ui_text_right(c, RX + RW - 8, INFO_Y + 3, F_B10S, BD.on ? C_GOLD : C_DIM, BD.section);
        ui_text_right(c, RX + RW - 8, INFO_Y + 15, F_B9M, C_DIM, !BD.on ? "Start plays" : BD.following == 1 ? "on your chords" : "its own chords");
    }
    /* the energy lights */
    if (vis(c, RX, EN_Y - 2, RW, EN_H + 6)) {
        int lw = (RW - 4) / NLIGHT, mark = (int)lroundf(BD.set.inten * NLIGHT);
        for (k = 0; k < NLIGHT; k++) {
            uint32_t on = k < NLIGHT / 2 ? C_GOLD : k < NLIGHT * 4 / 5 ? 0xFFE0903Cu : C_RED;
            ui_round(c, RX + 2 + k * lw, EN_Y, lw - 2, EN_H, 1, k < BD.elit ? on : ui_mix(on, C_BG, 14));
        }
        if (mark > 0) ui_fill(c, RX + 2 + (mark - 1) * lw, EN_Y + EN_H + 1, lw - 2, 2, C_CREAM);   /* the setting */
    }
    /* the columns */
    for (k = 0; k < NPART; k++) {
        int x = col_x(k), hgt = COL_B - COL_Y - 2, picked = BD.sel - R_PART0 == k, lvl;
        uint32_t col = LITE_PART[k].col;
        if (!vis(c, x - 1, COL_Y - 1, COL_W + 2, H - HINT_H - COL_Y + 1)) continue;
        if (heard(k) <= 0) col = ui_mix(col, C_BG, 30);
        ui_round(c, x, COL_Y, COL_W, COL_B - COL_Y, 2, C_PANEL);
        lvl = (int)lroundf(BD.lvl[k] * hgt);   /* its level: a faint line */
        ui_fill(c, x + 2, COL_B - 1 - lvl, COL_W - 4, 1, ui_mix(col, C_PANEL, 40));
        if (BD.col_px[k] > 0) {
            ui_fill(c, x + 2, COL_B - 1 - BD.col_px[k], COL_W - 4, BD.col_px[k], ui_mix(col, C_PANEL, 75));
            ui_fill(c, x + 2, COL_B - 1 - BD.col_px[k], COL_W - 4, 2, col);
        }
        if (BD.peak_px[k] > 0) ui_fill(c, x + 2, COL_B - 2 - BD.peak_px[k], COL_W - 4, 2, C_CREAM);
        if (picked) ui_rframe(c, x - 1, COL_Y - 1, COL_W + 2, COL_B - COL_Y + 2, 1, C_CREAM);
        ui_text(c, x + (COL_W - ui_text_w(F_B9B, LITE_PART[k].tag)) / 2, COL_B + 2, F_B9B, picked ? C_CREAM : LITE_PART[k].col, LITE_PART[k].tag);
    }
}

/* ------------------------------------------------------------------ Chords: the pocket chord instrument */

/* the D-pad's changes, each where its direction points: up, up-right, right, down-right, down, down-left, left, up-left */
enum { CX_SWAP, CX_DOM7, CX_7TH, CX_9TH, CX_SUS4, CX_6TH, CX_DIM, CX_AUG, CX_COUNT };
static const char *const CX_LABEL[CX_COUNT] = { "maj/min", "dom 7", "7th", "9th", "sus4", "6th", "dim", "aug" };
static const int CX_DX[CX_COUNT] = { 0, 1, 1, 1, 0, -1, -1, -1 }, CX_DY[CX_COUNT] = { -1, -1, 0, 1, 1, 1, 0, -1 };
static const int FACE_BTN[4] = { B_Y, B_X, B_A, B_B };     /* I ii iii IV (R1 held: V vi vii I) */
static const char *const FACE_LAB[4] = { "Y", "X", "A", "B" };
static const int FACE_DX[4] = { -1, 0, 1, 0 }, FACE_DY[4] = { 0, -1, 0, 1 };   /* where each sits in the diamond */

typedef struct { int root, deg, hi, n, iv[5]; char name[12], roman[12]; } Chord;

static struct {
    int held[B_COUNT];
    int face;            /* the face button sounding (0-3), -1 none */
    int idx, change;     /* its chord (0-7) and the change it was played with */
    int tag, tagn;
    Chord cur; int have;
    int notes[5], n, prev[5], nprev;
    double bloom_t, ripple_t; int ripple_face, anim;
    double js_t; int js_pend;
    int dir_drawn, r1_drawn;
} CH = { .face = -1, .ripple_face = -1, .dir_drawn = -1 };

/* A Chords take (L1 starts and stops it; Start keeps it as a catch): each chord played, when it began and ended */
#define TK_MAX 64
typedef struct { double on, off; int notes[5], n, root, minor; } TkChord;
static struct { int rec, n; double t_end; TkChord ev[TK_MAX]; int kept; } TK;

/* the chord name's box, and each face button's place */
#define NAME_X 130
#define NAME_W 88
#define NAME_Y (BODY_Y + 30)
#define NAME_H 52
#define RING_X 8
#define RING_Y (BODY_Y + 34)
#define TILE_W 37
#define TILE_H 24
#define FACE_CX 270
#define FACE_CY (BODY_Y + 76)
#define FACE_R 14
#define FACE_STEP 27
#define BLOOM_S 0.25
#define RIPPLE_S 0.3

static int ch_dir(void)   /* the D-pad direction held (CX_), -1 none */
{
    int dx = CH.held[B_RIGHT] - CH.held[B_LEFT], d2 = CH.held[B_DOWN] - CH.held[B_UP], k;
    for (k = 0; k < CX_COUNT; k++) if ((dx || d2) && CX_DX[k] == dx && CX_DY[k] == d2) return k;
    return -1;
}

static void ch_make(int idx, int change, Chord *o)
{
    static const char *const RN[7] = { "I", "II", "III", "IV", "V", "VI", "VII" };
    static const char *const rn[7] = { "i", "ii", "iii", "iv", "v", "vi", "vii" };
    const int *sc = SCALE[BD.set.scale];
    int d = idx % 7, third = (sc[(d + 2) % 7] - sc[d] + 12) % 12, fifth = (sc[(d + 4) % 7] - sc[d] + 12) % 12, k, maj = 0, mnr = 0;
    const char *suf = "";
    memset(o, 0, sizeof *o);
    o->root = (BD.set.key + sc[d]) % 12; o->deg = d; o->hi = idx == 7;
    if (change == CX_SWAP) { third = third == 4 ? 3 : 4; fifth = 7; }
    o->n = 3; o->iv[0] = 0; o->iv[1] = third; o->iv[2] = fifth;
    switch (change) {
    case CX_DOM7: o->n = 4; o->iv[1] = 4; o->iv[2] = 7; o->iv[3] = 10; suf = "7"; break;
    case CX_7TH: case CX_9TH:
        o->n = 4;
        if (third == 4) { o->iv[2] = 7; o->iv[3] = 11; suf = change == CX_7TH ? "maj7" : "maj9"; }
        else if (fifth == 6) { o->iv[3] = 10; suf = change == CX_7TH ? "m7b5" : "m9b5"; }
        else { o->iv[2] = 7; o->iv[3] = 10; suf = change == CX_7TH ? "m7" : "m9"; }
        if (change == CX_9TH) o->iv[o->n++] = 14;
        break;
    case CX_SUS4: o->iv[1] = 5; o->iv[2] = 7; suf = "sus4"; break;
    case CX_6TH: if (third == 4) { o->n = 4; o->iv[2] = 7; o->iv[3] = 9; suf = "6"; } else { o->iv[1] = 2; o->iv[2] = 7; suf = "sus2"; } break;
    case CX_DIM: o->iv[1] = 3; o->iv[2] = 6; suf = "dim"; break;
    case CX_AUG: o->iv[1] = 4; o->iv[2] = 8; suf = "aug"; break;
    default: suf = third == 4 && fifth == 8 ? "aug" : third == 3 && fifth == 6 ? "dim" : third == 3 ? "m" : ""; break;
    }
    for (k = 0; k < o->n; k++) { maj |= o->iv[k] == 4; mnr |= o->iv[k] == 3; }
    snprintf(o->name, sizeof o->name, "%s%s", SHARP[o->root], suf);
    snprintf(o->roman, sizeof o->roman, "%s%s%s", maj || (!mnr && third == 4) ? RN[d] : rn[d],
             mnr && !strncmp(suf, "dim", 3) ? UI_DEG : !strcmp(suf, "aug") ? "+" : "", o->hi ? UI_UP : "");
}

/* the notes: the key's root between F3 and E4, in the inversion nearest the last chord, so the hands barely move */
static void ch_voice(const Chord *c)
{
    int base = 53 + (BD.set.key - 5 + 12) % 12 + SCALE[BD.set.scale][c->deg] + (c->hi ? 12 : 0), i, k, sh, best = -1;
    double bc = 1e9;
    for (i = 0; i < c->n; i++) for (sh = -12; sh <= 12; sh += 12) {
        int a[5], j, l;
        double cost = 0;
        for (k = 0; k < c->n; k++) a[k] = base + c->iv[k] + (k < i ? 12 : 0) + sh;
        for (j = 1; j < c->n; j++) { int v = a[j], m = j - 1; while (m >= 0 && a[m] > v) { a[m + 1] = a[m]; m--; } a[m + 1] = v; }
        if (a[0] < 40 || a[c->n - 1] > 84) continue;
        for (j = 0; j < c->n; j++) {
            int near = 99;
            for (l = 0; l < CH.nprev; l++) { int dd = abs(a[j] - CH.prev[l]); if (dd < near) near = dd; }
            cost += CH.nprev ? near : abs(a[j] - (base + 6));
        }
        cost += abs(a[0] - base) * 0.3 + (sh ? 0.5 : 0);   /* stay near home */
        if (cost < bc) { bc = cost; best = i * 100 + sh; memcpy(CH.notes, a, sizeof a); }
    }
    if (best < 0) for (k = 0; k < c->n; k++) CH.notes[k] = base + c->iv[k];
    CH.n = c->n;
    memcpy(CH.prev, CH.notes, sizeof CH.notes); CH.nprev = CH.n;
}

static void ch_play(int face, double t)
{
    MdPlayer *p = lite_player();
    int k;
    CH.idx = face + (CH.held[B_R1] ? 4 : 0);
    CH.change = ch_dir();
    ch_make(CH.idx, CH.change, &CH.cur);
    ch_voice(&CH.cur);
    CH.have = 1; CH.face = face;
    if (p) {
        MdEngine *E;
        double now;
        lite_lock();
        E = md_player_engine(p);
        if (CH.tag) md_release_tag(E, CH.tag, 0.03f);   /* the last chord gives way */
        if (++CH.tagn <= 0) CH.tagn = 1;
        CH.tag = CH.tagn;
        now = md_time(E) + 0.005;
        md_note_tag(E, CH.tag);
        for (k = 0; k < CH.n; k++) {
            char ev[160];
            snprintf(ev, sizeof ev, "{\"lane\":\"pad\",\"kind\":\"pad\",\"m\":%d,\"d\":960,\"v\":0.8,\"inst\":\"organ\"}", CH.notes[k]);
            md_player_play_at(p, ev, strlen(ev), now);
        }
        md_note_tag(E, 0);
        if (BD.on) md_band_follow_chord(md_player_band_get(p), CH.cur.root, CH.cur.iv, CH.cur.n);   /* the band takes it from its next beat */
        lite_unlock();
    }
    if (TK.rec && TK.n < TK_MAX) {   /* into the take: the chord before ends here */
        TkChord *e = &TK.ev[TK.n++];
        int i, minor = 0;
        if (TK.n > 1 && TK.ev[TK.n - 2].off < 0) TK.ev[TK.n - 2].off = t;
        for (i = 0; i < CH.cur.n; i++) minor |= CH.cur.iv[i] == 3;
        for (i = 0; i < CH.cur.n; i++) if (CH.cur.iv[i] == 4) minor = 0;
        e->on = t; e->off = -1; e->n = CH.n; memcpy(e->notes, CH.notes, sizeof e->notes);
        e->root = CH.cur.root; e->minor = minor;
        lite_mark(0, BODY_Y, W, 26);
    }
    CH.bloom_t = t; CH.ripple_t = t; CH.ripple_face = face; CH.anim = !lite_calm();
    lite_log("chords: %s (%s)", CH.cur.name, CH.cur.roman);
    lite_tip_done(TIP_CHORDS);
    lite_mark(0, BODY_Y, W, BODY_H);
}
static void ch_stop_at(double t)
{
    if (TK.rec && TK.n && TK.ev[TK.n - 1].off < 0) TK.ev[TK.n - 1].off = t;
}
static void ch_stop(void)
{
    MdPlayer *p = lite_player();
    if (CH.tag && p) { lite_lock(); md_release_tag(md_player_engine(p), CH.tag, 0.22f); lite_unlock(); }
    CH.tag = 0; CH.face = -1;
    lite_mark(0, BODY_Y, W, BODY_H);
}

static void press_chords(int b, double t)
{
    int k;
    if (b >= 0 && b < B_COUNT) CH.held[b] = 1;
    if (b <= B_RIGHT) {   /* the D-pad held: the change; a chord sounding is played again with it once it settles */
        if (CH.face >= 0) { CH.js_pend = 1; CH.js_t = t; }
        return;
    }
    if (b == B_R1) { lite_mark(0, BODY_Y, W, BODY_H); return; }
    for (k = 0; k < 4; k++) if (FACE_BTN[k] == b) { ch_play(k, t); return; }
}
static void release_chords(int b, double t)
{
    if (b < 0 || b >= B_COUNT) return;
    CH.held[b] = 0;
    if (b <= B_RIGHT) { if (CH.face >= 0) { CH.js_pend = 1; CH.js_t = t; } return; }
    if (b == B_R1) { lite_mark(0, BODY_Y, W, BODY_H); return; }
    if (CH.face >= 0 && b == FACE_BTN[CH.face]) { ch_stop_at(t); ch_stop(); }
}

/* L1 on Chords: a take starts (the clock from the first chord played) or stops */
static void take_l1(double t)
{
    if (!TK.rec) {
        TK.rec = 1; TK.n = 0; TK.kept = 0;
        lite_log("chords: take recording");
        lite_toast("Recording: play some chords", t);
    } else {
        ch_stop_at(t);
        TK.rec = 0; TK.t_end = t;
        lite_log("chords: take stopped, %d chords", TK.n);
        lite_toast(TK.n ? "Start keeps the take" : "Nothing played", t);
    }
    lite_mark(0, BODY_Y, W, 26);
    lite_mark(0, H - HINT_H, W, HINT_H);
}

/* Start after a take: it becomes a catch (the Pad part playing the chords, at the band's tempo), as the full app's
   Chords take does, in steps from the first chord; Lite's song keeps its key, so the notes are written as heard */
static void take_keep(double t)
{
    static const int BB[4] = { 1, 2, 4, 8 };
    MdSongInfo inf;
    double ss = 15.0 / (BD.bpm > 20 ? BD.bpm : 100);   /* a step, in seconds */
    int q = Lite.still ? 4 : 2, i, k, bars = 1, end = 0, rel[TK_MAX], d[TK_MAX], ci;
    size_t cap = 2048 + (size_t)TK.n * 5 * 120, o = 0;
    char *j, name[24];
    if (!TK.n || !lite_song()) return;
    md_song_info(lite_song(), &inf);
    for (i = 0; i < TK.n; i++) {   /* onto the grid: an 8th (a beat in the test pictures, so the PC and QEMU agree) */
        double off = TK.ev[i].off >= 0 ? TK.ev[i].off : TK.t_end;
        rel[i] = (int)lround((TK.ev[i].on - TK.ev[0].on) / ss / q) * q;
        d[i] = (int)lround((off - TK.ev[i].on) / ss / q) * q;
        if (d[i] < q) d[i] = q;
        if (rel[i] + d[i] > end) end = rel[i] + d[i];
    }
    for (k = 0; k < 4; k++) { bars = BB[k]; if (bars * 16 >= end) break; }
    if (!(j = (char *)malloc(cap))) return;
    snprintf(name, sizeof name, "Chords %d", comp_catches() + 1);
    o += (size_t)snprintf(j + o, cap - o, "{\"id\":\"\",\"name\":\"%s\",\"bars\":%d,\"key\":%d,\"scale\":\"%s\",\"bpm\":%g,\"chords\":[",
                          name, bars, inf.key, inf.scale[0] ? inf.scale : "aeolian", (double)BD.bpm);
    for (k = 0; k < bars; k++) {   /* each bar's chord: the one sounding as it starts */
        int c = 0;
        for (i = 0; i < TK.n; i++) if (rel[i] <= k * 16 + 2) c = i;
        o += (size_t)snprintf(j + o, cap - o, "%s\"%s%s\"", k ? "," : "", SHARP[TK.ev[c].root % 12], TK.ev[c].minor ? "m" : "");
    }
    o += (size_t)snprintf(j + o, cap - o, "],\"layers\":{\"pad\":[");
    for (i = 0, k = 0; i < TK.n; i++) {
        int n2, dd = rel[i] + d[i] > bars * 16 ? bars * 16 - rel[i] : d[i];
        if (rel[i] >= bars * 16 || dd <= 0) continue;
        for (n2 = 0; n2 < TK.ev[i].n; n2++, k++)
            o += (size_t)snprintf(j + o, cap - o, "%s{\"lane\":\"pad\",\"kind\":\"pad\",\"m\":%d,\"d\":%d,\"v\":0.8,\"inst\":\"organ\",\"rel\":%d}",
                                  k ? "," : "", TK.ev[i].notes[n2], dd, rel[i]);
    }
    o += (size_t)snprintf(j + o, cap - o, "]},\"keep\":{\"pad\":true},\"stars\":0,\"saved\":true,\"made\":0}");
    ci = comp_add_take(j, o, name);
    free(j);
    if (ci < 0) { lite_toast("Couldn't keep the take", t); return; }
    lite_log("chords: kept the take as %s (%d chords, %d bars)", name, TK.n, bars);
    TK.n = 0; TK.kept = 1;
    lite_fly(NAME_X, NAME_Y, NAME_W, NAME_H, 1u << 2, t);
    lite_mark(0, BODY_Y, W, 26);
    lite_mark(0, H - HINT_H, W, HINT_H);
}


static int chords_tick(double t)
{
    int moving = 0, dir = ch_dir();
    if (CH.js_pend && t - CH.js_t >= 0.06) {   /* the D-pad has settled (a diagonal is two presses) */
        CH.js_pend = 0;
        if (CH.face >= 0 && dir != CH.change) ch_play(CH.face, t);
    }
    if (dir != CH.dir_drawn) { CH.dir_drawn = dir; lite_mark(RING_X, RING_Y, 3 * TILE_W + 6, 3 * TILE_H + 6); }
    if (CH.anim && !lite_calm()) {
        if (t - CH.bloom_t < BLOOM_S + 0.06) { lite_mark(NAME_X - 10, NAME_Y - 10, NAME_W + 20, NAME_H + 20); moving = 1; }
        if (CH.ripple_face >= 0 && t - CH.ripple_t < RIPPLE_S + 0.06) {
            int f = CH.ripple_face;
            lite_mark(FACE_CX + FACE_DX[f] * FACE_STEP - 30, FACE_CY + FACE_DY[f] * FACE_STEP - 30, 60, 60);
            moving = 1;
        }
        if (!moving) {   /* over: its last look drawn once more, even if a slow tick skipped past the end */
            CH.anim = 0;
            lite_mark(NAME_X - 10, NAME_Y - 10, NAME_W + 20, NAME_H + 20);
            if (CH.ripple_face >= 0) lite_mark(FACE_CX + FACE_DX[CH.ripple_face] * FACE_STEP - 30, FACE_CY + FACE_DY[CH.ripple_face] * FACE_STEP - 30, 60, 60);
        }
    }
    return moving;
}

static void draw_chords(UiCanvas *c)
{
    char s[64];
    int k, dir = ch_dir(), up = CH.held[B_R1];
    double bp = CH.anim && !lite_calm() ? (g_now - CH.bloom_t) / BLOOM_S : 1, rp = CH.anim && !lite_calm() ? (g_now - CH.ripple_t) / RIPPLE_S : 1;
    if (bp > 1) bp = 1;
    if (rp > 1) rp = 1;
    if (vis(c, 0, BODY_Y, W, 26)) {
        snprintf(s, sizeof s, "Chords in %s %s", SHARP[BD.set.key % 12], SCALE_NAME[BD.set.scale]);
        ui_text(c, 10, BODY_Y + 6, F_B13B, C_GOLD, s);
        if (TK.rec) {   /* recording a take */
            int rw = ui_text_w(F_B10B, "REC") + 10;
            snprintf(s, sizeof s, "%d chord%s " UI_MID " Start stops", TK.n, TK.n == 1 ? "" : "s");
            ui_text_right(c, W - 14 - rw, BODY_Y + 9, F_B10S, C_CREAM, s);
            ui_round(c, W - 10 - rw, BODY_Y + 7, rw, 14, 3, C_RED);
            ui_text(c, W - 10 - rw + 5, BODY_Y + 7 + dy(F_B10B, 14), F_B10B, C_CREAM, "REC");
        } else if (TK.n) {
            snprintf(s, sizeof s, "take: %d chord%s " UI_MID " Start keeps it", TK.n, TK.n == 1 ? "" : "s");
            ui_text_right(c, W - 10, BODY_Y + 9, F_B10S, C_GOLD, s);
        } else ui_text_right(c, W - 10, BODY_Y + 9, F_B10S, C_DIM, BD.on ? "the band follows them" : "Start records a take");
    }
    /* the D-pad ring: eight changes around the plain chord, the one held lit */
    for (k = -1; k < CX_COUNT; k++) {
        int gx = k < 0 ? 1 : 1 + CX_DX[k], gy = k < 0 ? 1 : 1 + CX_DY[k], x = RING_X + gx * (TILE_W + 3), y = RING_Y + gy * (TILE_H + 3), lit = k == dir || (k < 0 && dir < 0);
        const char *lab = k < 0 ? "plain" : CX_LABEL[k];
        if (!vis(c, x, y, TILE_W, TILE_H)) continue;
        ui_round(c, x, y, TILE_W, TILE_H, 3, lit ? (k < 0 ? C_PANEL2 : C_GOLD) : C_PANEL);
        ui_rframe(c, x, y, TILE_W, TILE_H, 1, lit ? C_CREAM : C_EDGE);
        ui_text(c, x + (TILE_W - ui_text_w(F_B9S, lab)) / 2, y + dy(F_B9S, TILE_H), F_B9S, lit && k >= 0 ? C_DARK : lit ? C_CREAM : C_DIM, lab);
    }
    if (vis(c, RING_X, RING_Y + 3 * (TILE_H + 3), 3 * TILE_W + 6, 14))
        ui_text(c, RING_X + (3 * TILE_W + 6 - ui_text_w(F_B9M, "D-pad held: change")) / 2, RING_Y + 3 * (TILE_H + 3) + 1, F_B9M, C_FAINT, "D-pad held: change");
    /* the chord: big, blooming as it sounds */
    if (vis(c, NAME_X - 10, NAME_Y - 10, NAME_W + 20, NAME_H + 20)) {
        int sounding = CH.face >= 0, inf = (int)lround(bp * 8);
        if (bp < 1) ui_round(c, NAME_X - inf, NAME_Y - inf, NAME_W + 2 * inf, NAME_H + 2 * inf, 4, ui_mix(C_GOLD, C_BG, (int)lround(60 * (1 - bp))));
        ui_round(c, NAME_X, NAME_Y, NAME_W, NAME_H, 4, sounding ? C_PANEL2 : C_PANEL);
        ui_rframe(c, NAME_X, NAME_Y, NAME_W, NAME_H, 1, sounding ? C_CREAM : C_EDGE);
        if (CH.have) {
            uint32_t nc = !sounding ? C_DIM : bp < 1 ? ui_mix(C_GOLD, C_CREAM, (int)lround(100 * (1 - bp))) : C_CREAM;
            ui_text_fit(c, NAME_X + (NAME_W - ui_text_w(F_B26B, CH.cur.name)) / 2 > NAME_X + 2 ? NAME_X + (NAME_W - ui_text_w(F_B26B, CH.cur.name)) / 2 : NAME_X + 2,
                        NAME_Y + 4, NAME_W - 4, F_B26B, nc, CH.cur.name);
            ui_text(c, NAME_X + (NAME_W - ui_text_w(F_B11S, CH.cur.roman)) / 2, NAME_Y + NAME_H - 17, F_B11S, sounding ? C_GOLD : C_FAINT, CH.cur.roman);
        } else ui_text(c, NAME_X + (NAME_W - ui_text_w(F_B11S, "Press Y X A B")) / 2, NAME_Y + dy(F_B11S, NAME_H), F_B11S, C_DIM, "Press Y X A B");
    }
    if (vis(c, NAME_X, NAME_Y + NAME_H + 2, NAME_W, 14) && CH.have) {
        int o = 0;
        s[0] = 0;
        for (k = 0; k < CH.n && o < (int)sizeof s - 8; k++) o += snprintf(s + o, sizeof s - (size_t)o, "%s%s%d", k ? " " : "", SHARP[CH.notes[k] % 12], CH.notes[k] / 12 - 1);
        ui_text(c, NAME_X + (NAME_W - ui_text_w(F_B9M, s)) / 2, NAME_Y + NAME_H + 3, F_B9M, C_FAINT, s);
    }
    /* the face buttons, in their diamond, with the chords they play now; a ripple from the one pressed */
    for (k = 0; k < 4; k++) {
        int cx = FACE_CX + FACE_DX[k] * FACE_STEP, cy = FACE_CY + FACE_DY[k] * FACE_STEP, lit = CH.face == k;
        Chord ch;
        if (!vis(c, cx - 30, cy - 30, 60, 60)) continue;
        if (CH.ripple_face == k && rp < 1) {
            int r = FACE_R + 2 + (int)lround(rp * 14);
            uint32_t rc = ui_mix(C_GOLD, C_BG, (int)lround(90 * (1 - rp)));
            ui_ring(c, cx, cy, r, rc); ui_ring(c, cx, cy, r + 1, rc);
        }
        ch_make(k + (up ? 4 : 0), -1, &ch);
        ui_disc(c, cx, cy, FACE_R, lit ? C_GOLD : C_EDGE);
        ui_disc(c, cx, cy, FACE_R - 1, lit ? C_GOLD : C_PANEL);
        ui_text(c, cx - ui_text_w(F_B9B, ch.name) / 2, cy - 9, F_B9B, lit ? C_DARK : C_CREAM, ch.name);
        ui_text(c, cx - ui_text_w(F_B8B, FACE_LAB[k]) / 2, cy + 1, F_B8B, lit ? C_DARK : C_GOLD, FACE_LAB[k]);
    }
    /* both layers of chords: the face buttons alone, and with R1 held */
    for (k = 0; k < 2; k++) {
        int y = BODY_Y + 162 + k * 19, act = k == up, j, x = 70;
        if (!vis(c, 4, y, W - 8, 17)) continue;
        ui_round(c, 4, y, W - 8, 16, 3, act ? C_PANEL2 : C_PANEL);
        if (act) ui_rframe(c, 4, y, W - 8, 16, 1, C_EDGE);
        snprintf(s, sizeof s, k ? UI_EM "R1" UI_EN " held" : UI_EM "Y" UI_EN UI_EM "X" UI_EN UI_EM "A" UI_EN UI_EM "B" UI_EN);
        hint_item(c, 9, y + 2, s, 1);
        for (j = 0; j < 4; j++) {
            Chord ch;
            int sel = CH.face == j && act;
            ch_make(j + 4 * k, -1, &ch);
            snprintf(s, sizeof s, "%s %s", ch.roman, ch.name);
            if (sel) ui_round(c, x - 3, y + 2, 58, 12, 2, C_GOLD);
            ui_text(c, x, y + dy(F_B10S, 16), F_B10S, sel ? C_DARK : act ? C_CREAM : C_FAINT, s);
            x += 62;
        }
    }
}

/* ------------------------------------------------------------------ Help */

enum { HI_CARRY, HI_LEN, HI_KEY, HI_SCALE, HI_CSND, HI_SAVE, HI_NEW, HI_OPEN, HI_MOTION, HI_TIPS, HI_SLEEP, HI_QUIT, HI_COUNT };
static int help_rows(int *out)   /* the rows Help has on this tab: this screen's settings, then the song and the app */
{
    int n = 0;
    out[n++] = HI_CARRY;
    if (Lite.tab == T_COMPOSE) out[n++] = HI_LEN;
    if (Lite.tab == T_CHORDS) { out[n++] = HI_KEY; out[n++] = HI_SCALE; out[n++] = HI_CSND; }
    out[n++] = HI_SAVE; out[n++] = HI_NEW; out[n++] = HI_OPEN; out[n++] = HI_MOTION; out[n++] = HI_TIPS;
    out[n++] = HI_SLEEP; out[n++] = HI_QUIT;
    return n;
}

/* Help's Open: Lite's songs in the home folder, newest first, the one picked with Left/Right */
static struct { char names[32][64]; int n, pick; } HO;
static void song_label(const char *file, char *o, size_t n)   /* "music-director-lite-3.json" is "Song 3" */
{
    const char *p = strstr(file, "lite-");
    snprintf(o, n, "Song %d", p ? atoi(p + 5) : 0);
}

/* each screen's buttons, as Help shows them (the button between \x0e and \x0f) */
static const char *const HELP_BTN[T_COUNT][9] = {
    { UI_EM "Y" UI_EN UI_EM "X" UI_EN UI_EM "A" UI_EN UI_EM "B" UI_EN " play chords", UI_EM "R1" UI_EN " held: four more",
      UI_EM UI_PAD UI_EN " held: change them", UI_EM "Start" UI_EN " record, stop, keep a take", UI_EM "R1" UI_EN "+" UI_EM "Start" UI_EN " a new take", NULL },
    { UI_EM UI_TRU UI_TRD UI_EN " pick a row", UI_EM UI_TRL UI_TRR UI_EN " change it", UI_EM "A" UI_EN UI_EM "B" UI_EN " a part's sound",
      UI_EM "Y" UI_EN " a part alone", UI_EM "X" UI_EN " leave it out", UI_EM "R1" UI_EN " catch 4 bars", UI_EM "Start" UI_EN " band on / off", NULL },
    { UI_EM UI_TRL UI_TRR UI_EN " the catch (on top)", UI_EM "Y" UI_EN " a part alone", UI_EM "X" UI_EN " leave it out",
      UI_EM "A" UI_EN " edit its notes", UI_EM "Start" UI_EN " play the catch", UI_EM "B" UI_EN UI_EM "Y" UI_EN UI_EM "X" UI_EN UI_EM "A" UI_EN " notes, inside",
      UI_EM "R1" UI_EN " held: undo, copy...", UI_EM UI_TRR UI_EN " a part's effects", NULL },
    { UI_EM "A" UI_EN " put a catch / start", UI_EM "Y" UI_EN " start at once", UI_EM "X" UI_EN " clear (twice)",
      UI_EM "R1" UI_EN " record the song", UI_EM "B" UI_EN " a pad's effects", UI_EM "Start" UI_EN " stop all", NULL },
    { UI_EM "Start" UI_EN " play the song", UI_EM "A" UI_EN " play from a part", UI_EM "X" UI_EN " take a part out",
      UI_EM "A" UI_EN " on Make WAV: save it", UI_EM "B" UI_EN " cancel the WAV", UI_EM "Y" UI_EN " play the WAV", NULL },
};

static void help_overlay(UiCanvas *c)
{
    static const char *const CREDIT[3] = {   /* the sound set's credits (CREDITS.md; Salamander's is CC BY 3.0's) */
        "Piano: Salamander Grand Piano, Alexander Holm, CC BY 3.0.",
        "Strings, brass, marimba: VSCO 2 CE, Versilian Studios.",
        "Bass: Karoryfer Samples. Others: GeneralUser GS, S. Christian Collins.",
    };
    int rows[HI_COUNT], nr = help_rows(rows);
    int x0 = 6, y0 = TOP_H + 2, w = W - 12, h = H - TOP_H - HINT_H - 4, i, y, rx = x0 + 156, rw = w - 162, rh = 13;
    char s[64];
    ui_fill(c, 0, TOP_H, W, H - TOP_H - HINT_H, 0xB0140E0Cu);   /* the screen dimmed behind it */
    ui_round(c, x0, y0, w, h, 3, C_PANEL);
    ui_rframe(c, x0, y0, w, h, 1, C_EDGE);
    ui_text(c, x0 + 8, y0 + 2, F_B13B, C_GOLD, "Help");
    snprintf(s, sizeof s, "%s " UI_MID " %s", TAB_NAME[Lite.tab], lite_song_file()[0] ? "" : "");
    song_label(lite_song_file(), s, sizeof s);
    ui_text_right(c, x0 + w - 8, y0 + 5, F_B10S, C_DIM, s);
    /* this screen's buttons, then everywhere's */
    y = y0 + 20;
    snprintf(s, sizeof s, "On %s", TAB_NAME[Lite.tab]);
    ui_text(c, x0 + 8, y, F_B9B, C_GOLD, s);
    y += 12;
    for (i = 0; i < 9 && HELP_BTN[Lite.tab][i]; i++, y += 13) hint_item(c, x0 + 8, y, HELP_BTN[Lite.tab][i], 1);
    y += 3;
    ui_text(c, x0 + 8, y, F_B9B, C_GOLD, "Everywhere");
    y += 12;
    hint_item(c, x0 + 8, y, UI_EM "L1" UI_EN " held: screens, tap: back", 1);
    hint_item(c, x0 + 8, y + 13, UI_EM "Select" UI_EN " help  " UI_EM "Start" UI_EN " play / stop", 1);
    /* the rows: this screen's settings, the song, the app */
    y = y0 + 20;
    for (i = 0; i < nr; i++, y += rh) {
        int sel = i == Lite.help_sel, r = rows[i];
        const char *lab = "", *val = "";
        char v[48];
        v[0] = 0;
        switch (r) {
        case HI_CARRY: lab = "Carry on"; break;
        case HI_LEN: lab = "Note length"; val = comp_len_name(); break;
        case HI_KEY: lab = "Key"; val = SHARP[BD.set.key % 12]; break;
        case HI_SCALE: lab = "Scale"; val = SCALE_NAME[BD.set.scale]; break;
        case HI_CSND: lab = "Chords' sound"; val = SND[2][BD.snd[2]].name; break;
        case HI_SAVE: lab = "Save"; song_label(lite_song_file(), v, sizeof v); val = v; break;
        case HI_NEW: lab = "New song"; break;
        case HI_OPEN: lab = "Open"; if (HO.n) { song_label(HO.names[HO.pick], v, sizeof v); val = v; } else val = "no others yet"; break;
        case HI_MOTION: lab = "Motion"; val = Lite.motion == MOTION_CALM ? "calm" : Lite.calm_auto && !Lite.still ? "full (calm now)" : "full"; break;
        case HI_TIPS: lab = "First-run tips"; val = tips_active() ? "skip them" : "show again"; break;
        case HI_SLEEP: lab = "Sleep"; val = "Power wakes it"; break;
        case HI_QUIT: lab = "Quit"; break;
        }
        if (sel) ui_round(c, rx, y, rw, rh - 1, 2, C_MAROON);
        ui_text(c, rx + 5, y + dy(F_B10B, rh - 1), F_B10B, sel ? C_CREAM : C_DIM, lab);
        if (val[0]) {
            int lr = r == HI_LEN || r == HI_KEY || r == HI_SCALE || r == HI_CSND || (r == HI_OPEN && HO.n > 1);
            char vv[64];
            snprintf(vv, sizeof vv, "%s%s", val, lr && sel ? " " UI_TRL UI_TRR : "");
            ui_text_right(c, rx + rw - 4, y + dy(F_B9M, rh - 1), F_B9M, sel ? C_GOLD : C_FAINT, vv);
        }
    }
    for (i = 0; i < 3; i++) ui_text(c, x0 + 8, y0 + h - 33 + i * 10, F_B9M, C_FAINT, CREDIT[i]);
}

static void help_open_list(void)
{
    int i;
    HO.n = lite_song_list(HO.names, 32);
    HO.pick = 0;
    for (i = 0; i < HO.n; i++) if (strcmp(HO.names[i], lite_song_file())) { HO.pick = i; break; }   /* the newest other one */
    if (HO.n == 1 && !strcmp(HO.names[0], lite_song_file())) HO.n = 0;
}

/* ------------------------------------------------------------------ buttons, ticks and the picture */

void lite_init(double t)
{
    g_now = t;
    tab_layout();
    band_init();
    comp_init();
    pads_init();
    song_init();
    lite_mark_all();
}

void lite_press(int b, double t)
{
    g_now = t;
    if (Lite.help) {   /* the overlay takes the buttons while it's open */
        int rows[HI_COUNT], nr = help_rows(rows), r, lr = b == B_LEFT || b == B_RIGHT, d = b == B_LEFT ? -1 : 1;
        if (Lite.help_sel >= nr) Lite.help_sel = nr - 1;
        r = rows[Lite.help_sel];
        if (b == B_UP && Lite.help_sel > 0) Lite.help_sel--;
        else if (b == B_DOWN && Lite.help_sel < nr - 1) Lite.help_sel++;
        else if (b == B_B || b == B_SELECT) Lite.help = 0;
        else if (r == HI_LEN && (lr || b == B_A)) { comp_len_change(b == B_LEFT ? -1 : 1); lite_log("help: note length %s", comp_len_name()); }
        else if (r == HI_KEY && lr) { int o = BD.sel; BD.sel = R_KEY; band_change(d); BD.sel = o; }
        else if (r == HI_SCALE && lr) { BD.set.scale = (BD.set.scale + d + 6) % 6; band_set(); lite_save_soon(t); lite_log("help: scale %s", SCALE_NAME[BD.set.scale]); }
        else if (r == HI_CSND && (lr || b == B_A)) part_sound(2, b == B_LEFT ? -1 : 1);
        else if (r == HI_OPEN && lr && HO.n > 1) HO.pick = (HO.pick + d + HO.n) % HO.n;
        else if (b == B_A) {
            int busy = pads_recording() || song_exporting();
            if (r == HI_QUIT) { Lite.quit = 1; lite_log("help: Quit"); return; }
            if (r == HI_MOTION) { Lite.motion = !Lite.motion; lite_log("help: motion %s", Lite.motion ? "calm" : "full"); lite_settings_save(); }
            else if (r == HI_TIPS) { tips_skip(!tips_active()); Lite.help = 0; }
            else if (r == HI_SAVE) { lite_log("help: Save"); lite_toast(lite_save_now("Help") ? "Couldn't save (see md-lite.log)" : "Saved", t); Lite.help = 0; }
            else if ((r == HI_NEW || r == HI_OPEN) && busy) lite_toast(pads_recording() ? "Stop recording first (R1 on Pads)" : "Wait for the WAV", t);
            else if (r == HI_NEW) { lite_log("help: New song"); Lite.help = 0; if (lite_open_song(NULL)) lite_toast("Couldn't start a new song", t); else { char m[48]; song_label(lite_song_file(), m, sizeof m); strcat(m, ": new"); lite_toast(m, t); } }
            else if (r == HI_OPEN && HO.n) {
                char m[48];
                lite_log("help: Open %s", HO.names[HO.pick]);
                Lite.help = 0;
                song_label(HO.names[HO.pick], m, sizeof m);
                if (!strcmp(HO.names[HO.pick], lite_song_file())) lite_toast("That's the song open now", t);
                else if (lite_open_song(HO.names[HO.pick])) lite_toast("Couldn't open it (see md-lite.log)", t);
                else { strcat(m, " opened"); lite_toast(m, t); }
            }
            else if (r == HI_SLEEP) { Lite.help = 0; lite_log("help: Sleep"); lite_sleep(); }
            else Lite.help = 0;
        } else return;
        lite_mark_all();
        return;
    }
    if (rad_press(b, t)) return;   /* L1 held: the screen picker */
    if (fx_is_open() && Lite.tab == fx_from()) {   /* the Effects page takes the buttons but the screens and Help */
        if (b == B_L2 || b == B_R2) fx_close();
        else if (b != B_SELECT) { fx_press(b, t); lite_mark(0, H - HINT_H, W, HINT_H); return; }
    }
    if (b == B_VOLUP || b == B_VOLDN) return;   /* only the Effects page uses them */
    switch (b) {
    case B_L2: go_tab(Lite.tab - 1, t); return;
    case B_R2: go_tab(Lite.tab + 1, t); return;
    case B_SELECT:
        if (CH.face >= 0) ch_stop();
        Lite.help = 1; Lite.help_sel = 0; help_open_list(); lite_mark_all(); return;
    case B_START:
        if (Lite.tab == T_COMPOSE) { comp_press(b, t); return; }
        if (Lite.tab == T_PADS) { pads_start(t); return; }
        if (Lite.tab == T_SONG) { song_start(t); return; }
        if (Lite.tab == T_CHORDS) {   /* a take: Start records, Start stops, Start keeps it (R1 + Start: a new one instead) */
            if (TK.n && !TK.rec && !CH.held[B_R1]) take_keep(t); else take_l1(t);
            return;
        }
        band_play(!BD.on);
        return;
    case B_R1:   /* catch (Band, Compose's rows), record the song (Pads, or to stop it from Band, Compose or Song) */
        if (Lite.tab == T_PADS || (pads_recording() && Lite.tab != T_CHORDS && !comp_in_notes())) { pads_l1(t); return; }
        if (Lite.tab == T_BAND || (Lite.tab == T_COMPOSE && !comp_in_notes())) { band_catch(t); return; }
        break;
    default: break;
    }
    if (Lite.tab == T_BAND) press_band(b, t);
    else if (Lite.tab == T_CHORDS) press_chords(b, t);
    else if (Lite.tab == T_COMPOSE) comp_press(b, t);
    else if (Lite.tab == T_PADS) pads_press(b, t);
    else if (Lite.tab == T_SONG) { song_press(b, t); lite_mark(0, H - HINT_H, W, HINT_H); }
}

void lite_release(int b, double t)
{
    g_now = t;
    if (rad_release(b, t)) return;
    if (fx_is_open() && Lite.tab == fx_from() && !Lite.help) { fx_release(b, t); lite_mark(0, H - HINT_H, W, HINT_H); return; }
    if (b >= 0 && b < B_COUNT && !Lite.help && Lite.tab == T_CHORDS) { release_chords(b, t); return; }
    if (b >= 0 && b < B_COUNT && Lite.tab == T_COMPOSE) comp_release(b, t);
    if (b >= 0 && b < B_COUNT) CH.held[b] = 0;
}

int lite_tick(double t)
{
    double hs;
    int moving = 0, beat = -1, lvl = 0;
    g_now = t;
    if (RD.held && !RD.shown && t - RD.t0 >= RAD_SHOW_S) { RD.shown = 1; lite_log("screens: open"); rad_mark(); }
    /* the beat lights: the beat as heard, brightest for its first 15% */
    hs = Lite.still || !BD.on ? -1 : lite_heard_step();
    if (hs >= 0) {
        double bt = hs / 4.0, ph = bt - floor(bt);
        beat = (int)floor(bt) % 4;
        lvl = lite_calm() ? 2 * (ph < 0.25) : ph < 0.12 ? 2 : ph < 0.3 ? 1 : 0;
    }
    if (beat != g_beat.beat || lvl != g_beat.lvl) { g_beat.beat = beat; g_beat.lvl = lvl; lite_mark(BEAT_X, 0, W - BEAT_X, TOP_H - 1); }
    moving |= band_tick(t);
    if (Lite.tab == T_CHORDS && !Lite.help) moving |= chords_tick(t);
    moving |= comp_tick(t);   /* (the catch's playhead runs on whichever tab) */
    moving |= pads_tick(t);   /* (recording the song carries on on any tab) */
    moving |= song_tick(t);   /* (and a WAV being made) */
    moving |= fx_tick(t);
    moving |= tips_tick(t);
    moving |= fly_tick(t);
    if (g_toast.on && t - g_toast.t0 >= TOAST_S) { g_toast.on = 0; lite_mark(g_toast.x, TOAST_Y, g_toast.w, TOAST_H); }
    return moving;
}

const char *lite_screen_name(void)
{
    if (Lite.help) return "Help";
    if (fx_is_open() && Lite.tab == fx_from()) return "Effects";
    if (Lite.tab == T_COMPOSE && comp_in_notes()) return "Compose notes";
    if (Lite.tab == T_CHORDS && TK.rec) return "Chords take";
    if (Lite.tab == T_PADS && pads_recording()) return pads_recording() == 1 ? "Pads count-in" : "Pads recording";
    if (Lite.tab == T_SONG) return song_screen_name();
    return TAB_NAME[Lite.tab];
}

void lite_free(void) { comp_free(); song_free(); lite_wav_stop(); }

/* another song was opened (Help's Open or New song): everything read from it again */
void lite_song_reset(void)
{
    memset(BD.off, 0, sizeof BD.off);
    memset(BD.snd, 0, sizeof BD.snd);
    BD.kit = 0; BD.sel = 0;
    TK.n = 0; TK.rec = 0;
    fx_reset();
    band_init();
    comp_reload();
    pads_refresh();
    song_refresh();
    lite_mark_all();
}

void lite_draw(UiCanvas *c)
{
    ui_fill(c, 0, 0, W, H, C_BG);
    tab_strip(c);
    if (Lite.tab == T_BAND) draw_band(c);
    else if (Lite.tab == T_CHORDS) draw_chords(c);
    else if (fx_is_open() && Lite.tab == fx_from()) fx_draw(c);
    else if (Lite.tab == T_COMPOSE) comp_draw(c);
    else if (Lite.tab == T_PADS) pads_draw(c);
    else if (Lite.tab == T_SONG) song_draw(c);
    fly_draw(c);
    if (!Lite.help) tips_draw(c);
    toast_draw(c);
    if (RD.held && RD.shown) {
        rad_draw(c);
        hints(c, UI_EM UI_PAD UI_EN " pick a screen|" UI_EM "L1" UI_EN " let go: go there");
    } else if (Lite.help) {
        help_overlay(c);
        hints(c, UI_EM UI_TRU UI_TRD UI_EN " pick|" UI_EM "A" UI_EN " do it|" UI_EM "B" UI_EN " back");
    } else if (fx_is_open() && Lite.tab == fx_from()) {
        char h[200];
        hints(c, fx_hints(h, sizeof h));
    } else if (Lite.tab == T_BAND) {
        if (BD.sel >= R_PART0) {
            char h[160];
            snprintf(h, sizeof h, UI_EM "A" UI_EN UI_EM "B" UI_EN " %s|" UI_EM UI_TRL UI_TRR UI_EN " level|" UI_EM "Y" UI_EN " alone|"
                     UI_EM "X" UI_EN " leave out", part_sound_name(BD.sel - R_PART0));
            hints(c, h);
        }
        else hints(c, UI_EM UI_TRU UI_TRD UI_EN " pick|" UI_EM UI_TRL UI_TRR UI_EN " change|" UI_EM "Start" UI_EN " play / stop|" UI_EM "Select" UI_EN " help");
    } else if (Lite.tab == T_CHORDS) {
        if (TK.rec) hints(c, UI_EM "Y" UI_EN UI_EM "X" UI_EN UI_EM "A" UI_EN UI_EM "B" UI_EN " chords|" UI_EM "R1" UI_EN " more|" UI_EM "Start" UI_EN " stop the take");
        else if (TK.n) hints(c, UI_EM "Start" UI_EN " keep the take|" UI_EM "R1" UI_EN "+" UI_EM "Start" UI_EN " a new take|" UI_EM "Y" UI_EN UI_EM "X" UI_EN UI_EM "A" UI_EN UI_EM "B" UI_EN " chords");
        else hints(c, UI_EM "Y" UI_EN UI_EM "X" UI_EN UI_EM "A" UI_EN UI_EM "B" UI_EN " chords|" UI_EM UI_PAD UI_EN " held: change|" UI_EM "R1" UI_EN " more|" UI_EM "Start" UI_EN " take");
    } else if (Lite.tab == T_COMPOSE) {
        char h[200];
        hints(c, comp_hints(h, sizeof h));
    } else if (Lite.tab == T_PADS) {
        char h[200];
        hints(c, pads_hints(h, sizeof h));
    } else if (Lite.tab == T_SONG) {
        char h[200];
        hints(c, song_hints(h, sizeof h));
    }
    else hints(c, UI_EM "L1" UI_EN " held: screens|" UI_EM "Select" UI_EN " help and quit");
}
