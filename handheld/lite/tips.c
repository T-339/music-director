/* tips.c: Music Director Lite's first-run cards (milestone M4).
 *
 * The brief's first run, a card at a time: each slides up above the hint bar, stays until its step is done, then
 * slides away and the next comes up. Chords and a part's notes get a card of their own the first time you go there.
 * They're shown once (md-lite-settings.txt in the home folder remembers where you got to); Help skips them, or shows
 * them again. Calm motion: no slide. MD_TIPS=0 turns them off for a run (the scripted test), MD_TIPS=1 starts them
 * afresh. Plain C99. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lite.h"

#define CARD_X 6
#define CARD_W (W - 12)
#define CARD_H 30
#define CARD_Y (H - HINT_H - CARD_H - 3)
#define SLIDE_S 0.25

static const char *const TIP[TIP_COUNT] = {
    "This is your band. " UI_EM UI_TRU UI_TRD UI_EN " picks a row, " UI_EM UI_TRL UI_TRR UI_EN " changes it. Try Energy.",
    "Like what you hear? " UI_EM "R1" UI_EN " catches the band's last 4 bars.",
    "Caught! Hold " UI_EM "L1" UI_EN " and press Right: Compose, to shape it.",
    "Down to a part: " UI_EM "Y" UI_EN " hears it alone, " UI_EM "X" UI_EN " leaves it out. Then " UI_EM "L1" UI_EN " + Down: Pads.",
    UI_EM "A" UI_EN " on an empty pad puts your catch there, with the parts you kept.",
    UI_EM "L1" UI_EN " + Right: Compose, " UI_EM "X" UI_EN " on each part but the drums. " UI_EM "L1" UI_EN " + Down, Right to an empty pad, " UI_EM "A" UI_EN ".",
    UI_EM "R1" UI_EN " records your song. Start and stop pads with " UI_EM "A" UI_EN ". " UI_EM "R1" UI_EN " again stops.",
    UI_EM "L1" UI_EN " + Down and Left: Song. " UI_EM "Start" UI_EN " plays it. Down to Make WAV, then " UI_EM "A" UI_EN ".",
    "Saved! " UI_EM "Y" UI_EN " plays your WAV. That's the whole loop: catch, shape, pads, song.",
};
static const char *const SIDE[2] = {
    UI_EM "Y" UI_EN UI_EM "X" UI_EN UI_EM "A" UI_EN UI_EM "B" UI_EN " play chords; hold the D-pad to change them. " UI_EM "Start" UI_EN " records a take.",
    UI_EM "B" UI_EN UI_EM "Y" UI_EN UI_EM "X" UI_EN UI_EM "A" UI_EN " put notes in at the line (hold: longer). " UI_EM "R1" UI_EN " held: more, " UI_EM "R1" UI_EN "+" UI_EM "B" UI_EN " back.",
};

/* the tabs each step's card belongs on; elsewhere a card says which tab is next and which way it is */
#define TB(t) (1u << (t))
static const unsigned HOME[TIP_COUNT] = {
    TB(T_BAND), TB(T_BAND), TB(T_BAND), TB(T_COMPOSE), TB(T_PADS), TB(T_COMPOSE) | TB(T_PADS), TB(T_PADS),
    TB(T_PADS) | TB(T_SONG), TB(T_SONG),
};
#define AWAY 200   /* a step's card shown away from its tabs */

static struct {
    int step;            /* the brief's step now (TIP_), TIP_COUNT when done */
    unsigned seen;       /* the side cards seen: 1 Chords, 2 notes */
    int off;             /* MD_TIPS=0 */
    int shown;           /* the card on screen: 0..TIP_COUNT-1, 100 + side, -1 none */
    double t0;           /* when it began sliding in (or out) */
    int out;             /* sliding out */
    int y_drawn;
} TP = { .shown = -1, .y_drawn = -1 };

static void tips_write(void) { if (!TP.off) lite_settings_save(); }

void tips_load(int step, unsigned seen)
{
    const char *e = getenv("MD_TIPS");
    TP.step = step < 0 ? 0 : step > TIP_COUNT ? TIP_COUNT : step;
    TP.seen = seen;
    if (e && !strcmp(e, "0")) { TP.off = 1; TP.step = TIP_COUNT; TP.seen = 3; }
    if (e && !strcmp(e, "1")) { TP.step = 0; TP.seen = 0; }
}
int tips_step(void) { return TP.step; }
unsigned tips_seen(void) { return TP.seen; }
int tips_active(void) { return TP.step < TIP_COUNT || TP.shown >= 0; }

/* the card that should show here and now: a side card first, else the step's */
static int wanted(void)
{
    if (TP.off) return -1;
    if (Lite.tab == T_CHORDS && !(TP.seen & 1)) return 100;
    if (Lite.tab == T_COMPOSE && comp_in_notes() && !(TP.seen & 2)) return 101;
    if (TP.step >= TIP_COUNT) return -1;
    return HOME[TP.step] & TB(Lite.tab) ? TP.step : AWAY + TP.step;
}

void lite_tip_done(int step)
{
    if (TP.off || step < 0) return;
    if (step >= 100) {
        unsigned bit = step == 100 ? 1u : 2u;
        if (TP.seen & bit) return;
        TP.seen |= bit;
        lite_log("tips: %s card done", step == 100 ? "Chords" : "notes");
        tips_write();
        return;
    }
    if (step < TP.step) return;
    TP.step = step + 1;
    lite_log("tips: step %d done, %s", step + 1, TP.step < TIP_COUNT ? "the next card" : "all done");
    tips_write();
}

void tips_skip(int on)   /* Help: skip them all, or show them again from the start */
{
    TP.off = 0;
    if (on) { TP.step = 0; TP.seen = 0; lite_log("tips: shown again"); }
    else { TP.step = TIP_COUNT; TP.seen = 3; lite_log("tips: skipped"); }
    tips_write();
    lite_mark_all();
}

static int card_y(double t)   /* where the card is now (sliding up from below the hint bar) */
{
    double p = lite_calm() ? 1 : (t - TP.t0) / SLIDE_S;
    if (p > 1) p = 1;
    if (p < 0) p = 0;
    p = 1 - (1 - p) * (1 - p);
    if (TP.out) p = 1 - p;
    return CARD_Y + (int)((1 - p) * (CARD_H + HINT_H + 6));
}

int tips_tick(double t)
{
    int want = wanted(), y;
    if (Lite.help) return 0;
    if (TP.shown != want && TP.shown >= 0 && !TP.out) { TP.out = 1; TP.t0 = t; }   /* done here: it slides away */
    if (TP.out && (lite_calm() || t - TP.t0 >= SLIDE_S)) { TP.out = 0; TP.shown = -1; lite_mark(0, CARD_Y - 2, W, H - CARD_Y + 2); }
    if (TP.shown < 0 && want >= 0) {
        TP.shown = want; TP.t0 = t; TP.out = 0;
        if (want >= AWAY) lite_log("tips: card %d, away from its tab", want - AWAY + 1);
        else if (want >= 100) lite_log("tips: card %s", want == 100 ? "Chords" : "notes");
        else lite_log("tips: card %d", want + 1);
    }
    if (TP.shown < 0) { TP.y_drawn = -1; return 0; }
    y = card_y(t);
    if (y != TP.y_drawn) { lite_mark(0, (y < TP.y_drawn || TP.y_drawn < 0 ? y : TP.y_drawn) - 2, W, H); TP.y_drawn = y; }
    return TP.out || (!lite_calm() && t - TP.t0 < SLIDE_S);
}

/* words with the buttons as small black badges (as on the hint bar), the words dark on the cream card; returns the width */
static int card_text(UiCanvas *c, int x, int y, const char *s, int draw)
{
    int x0 = x;
    while (*s) {
        if (*s == 0x0e) {
            char b[24];
            int n = 0, bw;
            s++;
            while (*s && *s != 0x0f && n < 23) b[n++] = *s++;
            b[n] = 0;
            if (*s == 0x0f) s++;
            bw = ui_text_w(F_B8B, b) + 4;
            if (bw < 11) bw = 11;
            if (draw) {
                ui_round(c, x, y, bw, 11, n == 1 && (unsigned char)b[0] >= 'A' ? 4 : 3, C_BADGE);
                ui_text(c, x + (bw - ui_text_w(F_B8B, b) + 1) / 2, y + lite_dy(F_B8B, 11), F_B8B, C_GOLD, b);
            }
            x += bw + 1;
        } else {
            char w[160];
            int n = 0;
            while (*s && *s != 0x0e && n < 159) w[n++] = *s++;
            w[n] = 0;
            if (draw) ui_text(c, x, y + lite_dy(F_B10S, 11), F_B10S, C_DARK, w);
            x += ui_text_w(F_B10S, w);
        }
    }
    return x - x0;
}

void tips_draw(UiCanvas *c)
{
    const char *txt;
    char num[16], line[200], away[120];
    int y = TP.y_drawn, x = CARD_X + 36, w0 = CARD_W - 42;
    if (TP.shown < 0 || y < 0 || y >= H - HINT_H || !lite_vis(c, CARD_X, y, CARD_W, CARD_H)) return;
    if (TP.shown >= AWAY) {   /* "Your next step is on Pads. Hold L1 and press Down." */
        int st = TP.shown - AWAY, k, best = -1;
        for (k = 0; k < T_COUNT; k++) if (HOME[st] >> k & 1 && (best < 0 || abs(k - Lite.tab) < abs(best - Lite.tab))) best = k;
        if (best < 0) best = T_BAND;
        snprintf(away, sizeof away, "Your next step is on %s. Hold " UI_EM "L1" UI_EN " and press %s.", lite_tab_name(best), lite_tab_dir(best));
        txt = away;
    } else txt = TP.shown >= 100 ? SIDE[TP.shown - 100] : TIP[TP.shown];
    ui_round(c, CARD_X, y, CARD_W, CARD_H, 4, C_CREAM);
    ui_rframe(c, CARD_X, y, CARD_W, CARD_H, 1, C_GOLD);
    /* which step of the six (the brief's steps; a step can have two cards) */
    if (TP.shown < 100 || TP.shown >= AWAY) {
        static const int STEP[TIP_COUNT] = { 1, 2, 2, 3, 4, 4, 5, 6, 6 };
        snprintf(num, sizeof num, "%d/6", STEP[TP.shown % AWAY]);
    } else snprintf(num, sizeof num, "%s", "tip");
    ui_round(c, CARD_X + 5, y + 5, 25, CARD_H - 10, 3, C_RED);
    ui_text(c, CARD_X + 5 + (25 - ui_text_w(F_B9B, num)) / 2, y + 5 + lite_dy(F_B9B, CARD_H - 10), F_B9B, C_CREAM, num);
    if (card_text(c, 0, 0, txt, 0) <= w0) { card_text(c, x, y + (CARD_H - 11) / 2, txt, 1); return; }
    {   /* two lines: split at the space nearest the middle that still fits the first line */
        int n = (int)strlen(txt), best = -1, i;
        for (i = 1; i < n && i < (int)sizeof line; i++) if (txt[i] == ' ') {
            memcpy(line, txt, (size_t)i); line[i] = 0;
            if (card_text(c, 0, 0, line, 0) <= w0) best = i; else break;
        }
        if (best < 0) best = n / 2;
        memcpy(line, txt, (size_t)best); line[best] = 0;
        card_text(c, x, y + 3, line, 1);
        card_text(c, x, y + 16, txt + best + 1, 1);
    }
}
