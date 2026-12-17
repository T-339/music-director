/* screens.c: Music Director Lite's screens. M0: the tab strip, a placeholder for each tab, the hint bar and the
 * Help overlay. Colours are the full app's (Terry's restyle, December 2026). */
#include <stdio.h>
#include <string.h>
#include "lite.h"

#define C_BG     0xFF140E0Cu   /* background */
#define C_PANEL  0xFF241714u   /* panels */
#define C_EDGE   0xFF6B5636u   /* their 1 px edge */
#define C_MAROON 0xFF6E2A21u   /* the lit tab, the bottom bar */
#define C_GOLD   0xFFD8C390u   /* the tab strip */
#define C_CREAM  0xFFF6ECD2u   /* text */
#define C_DARK   0xFF22140Cu   /* text on gold */
#define C_DIM    0xFFB7A483u
#define C_BADGE  0xFF0D0A09u   /* the button badges */

#define TOP_H  19   /* the tab strip */
#define HINT_H 14   /* the hint bar */

LiteState Lite;

static const char *TAB_NAME[T_COUNT] = { "Chords", "Band", "Compose", "Pads", "Song" };
const char *lite_tab_name(int tab) { return tab >= 0 && tab < T_COUNT ? TAB_NAME[tab] : "?"; }

/* what each tab will hold (the brief, 04-brief.md); M0 only says so */
static const char *TAB_ABOUT[T_COUNT] = {
    "The four chords on the face buttons, and the D-pad's chord changes. L1 records a take.",
    "Your band: a column per part, plus Energy, Style, Tempo, Key and Drums. L1 catches the last 4 bars.",
    "A catch's parts as rows. Y hears a part alone, X leaves it out, A edits its notes.",
    "The 4 x 4 pads. A puts your catch on an empty pad. L1 records the pads into the song.",
    "The song's parts in order. Start plays it; Make WAV saves it to the SD card.",
};

static const char *HELP_ITEM[] = { "Carry on", "Quit" };
#define HELP_N 2

static int dy(int f, int lh) { int d = lh - ui_lh(f); return d >= 0 ? d / 2 : -((1 - d) / 2); }

/* ------------------------------------------------------------------ buttons */

void lite_press(int b)
{
    if (Lite.help) {   /* the overlay takes the buttons while it's open */
        if (b == B_UP && Lite.help_sel > 0) Lite.help_sel--;
        else if (b == B_DOWN && Lite.help_sel < HELP_N - 1) Lite.help_sel++;
        else if (b == B_B || b == B_SELECT) Lite.help = 0;
        else if (b == B_A) {
            if (Lite.help_sel == 1) { Lite.quit = 1; lite_log("help: Quit"); return; }
            Lite.help = 0;
        } else return;
        Lite.dirty = 1;
        return;
    }
    switch (b) {
    case B_L2: if (Lite.tab > 0) { Lite.tab--; Lite.dirty = 1; } break;
    case B_R2: if (Lite.tab < T_COUNT - 1) { Lite.tab++; Lite.dirty = 1; } break;
    case B_SELECT: Lite.help = 1; Lite.help_sel = 0; Lite.dirty = 1; break;
    default: break;
    }
}

/* ------------------------------------------------------------------ drawing */

/* The tab strip: "Chords · Band · Compose · Pads · Song", spread across the gold bar, the tab you're on lit */
static void tab_strip(UiCanvas *c)
{
    const int f = F_B11B;
    int w[T_COUNT], dotw = ui_text_w(f, UI_MID), total = 0, gap, x, i;
    ui_fill(c, 0, 0, W, TOP_H - 1, C_GOLD);
    ui_fill(c, 0, TOP_H - 1, W, 1, C_MAROON);
    for (i = 0; i < T_COUNT; i++) { w[i] = ui_text_w(f, TAB_NAME[i]); total += w[i]; }
    gap = (W - 8 - total - (T_COUNT - 1) * dotw) / (2 * (T_COUNT - 1));   /* the space either side of each dot */
    if (gap > 14) gap = 14;
    x = (W - (total + (T_COUNT - 1) * (dotw + 2 * gap))) / 2;
    for (i = 0; i < T_COUNT; i++) {
        if (i == Lite.tab) {
            ui_round(c, x - 4, 2, w[i] + 8, TOP_H - 5, 3, C_MAROON);
            ui_text(c, x, 2 + dy(f, TOP_H - 5), f, C_CREAM, TAB_NAME[i]);
        } else ui_text(c, x, 2 + dy(f, TOP_H - 5), f, C_DARK, TAB_NAME[i]);
        x += w[i];
        if (i < T_COUNT - 1) { x += gap; ui_text(c, x, 2 + dy(f, TOP_H - 5), f, C_DARK, UI_MID); x += dotw + gap; }
    }
}

/* The bottom bar: items separated by '|'. In each, what's between UI_EM and UI_EN is a button, drawn as a small
   black badge with gold letters (round for one letter), as in the full app; the rest is its words. */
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
static void hints(UiCanvas *c, const char *h)
{
    char item[8][96];
    int n = 0, w[8], total = 0, k, x, gap, y = H - HINT_H;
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
    if (gap > 40) gap = 40;
    x = 4;
    for (k = 0; k < n; k++) { hint_item(c, x, y + 1, item[k], 1); x += w[k] + gap; }
}

static void placeholder(UiCanvas *c)
{
    const char *name = TAB_NAME[Lite.tab];
    int y = TOP_H + 26;
    ui_text(c, (W - ui_text_w(F_B26B, name)) / 2, y, F_B26B, C_CREAM, name);
    y += ui_lh(F_B26B) + 10;
    ui_round(c, 16, y, W - 32, 74, 3, C_PANEL);
    ui_rframe(c, 16, y, W - 32, 74, 1, C_EDGE);
    ui_wrap(c, 26, y + 8, W - 52, 4, F_B11M, C_CREAM, TAB_ABOUT[Lite.tab]);
    y += 74 + 10;
    ui_text(c, (W - ui_text_w(F_B10S, "Coming in the next builds")) / 2, y, F_B10S, C_DIM, "Coming in the next builds");
}

static void help_overlay(UiCanvas *c)
{
    static const char *MAP[][2] = {
        { "L2 R2", "previous / next tab" }, { "Start", "play / stop" }, { "Select", "this help" },
        { "L1", "catch or record" }, { "A", "do it" }, { "B", "back" }, { "X", "take away" }, { "Y", "listen" },
    };
    int x0 = 30, y0 = TOP_H + 18, w = W - 60, h = 26 + 4 * 15 + 8 + HELP_N * 19 + 6, i, y;
    ui_fill(c, 0, TOP_H, W, H - TOP_H - HINT_H, 0xB0140E0Cu);   /* the screen dimmed behind it */
    ui_round(c, x0, y0, w, h, 3, C_PANEL);
    ui_rframe(c, x0, y0, w, h, 1, C_EDGE);
    ui_text(c, x0 + 10, y0 + 5, F_B13B, C_GOLD, "Help");
    ui_text_right(c, x0 + w - 10, y0 + 8, F_B10S, C_DIM, TAB_NAME[Lite.tab]);
    y = y0 + 26;
    for (i = 0; i < 8; i++) {   /* the button map, in two columns */
        int cx = x0 + 10 + (i % 2) * (w / 2 - 4), cy = y + (i / 2) * 15;
        char item[64];
        snprintf(item, sizeof item, UI_EM "%s" UI_EN " %s", MAP[i][0], MAP[i][1]);
        hint_item(c, cx, cy, item, 1);
    }
    y += 4 * 15 + 8;
    for (i = 0; i < HELP_N; i++) {
        int sel = i == Lite.help_sel;
        if (sel) ui_round(c, x0 + 8, y - 1, w - 16, 17, 3, C_MAROON);
        ui_text(c, x0 + 16, y - 1 + dy(F_B11B, 17), F_B11B, sel ? C_CREAM : C_DIM, HELP_ITEM[i]);
        y += 19;
    }
}

void lite_draw(UiCanvas *c)
{
    ui_fill(c, 0, 0, W, H, C_BG);
    tab_strip(c);
    placeholder(c);
    if (Lite.help) {
        help_overlay(c);
        hints(c, UI_EM UI_TRU UI_TRD UI_EN " pick|" UI_EM "A" UI_EN " do it|" UI_EM "B" UI_EN " back");
    } else hints(c, UI_EM "L2" UI_EN " " UI_EM "R2" UI_EN " tabs|" UI_EM "Select" UI_EN " help and quit");
}
