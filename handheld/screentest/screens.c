/* screens.c: see screens.h. A port of the mock-up's screens (handheld/mockup/index.html): the same made-up pads,
 * catches and song, so the sizes can be judged on the device. Layouts follow the text size, so larger text
 * shows fewer rows (the lists scroll) and shorter labels. */
#include "screens.h"
#include <stdio.h>
#include <string.h>

UiTheme th;
static int g_size;
int scr_ver;

void scr_theme(int style, int size)
{
    static const UiTheme T[2][3] = {
        { { F_PIX10, F_PIX10, F_PIX13, F_PIX16 }, { F_PIX10, F_PIX13, F_PIX16, F_PIX20 }, { F_PIX13, F_PIX16, F_PIX20, F_PIX24 } },
        { { F_SM9, F_SM10, F_SM12, F_SM15 }, { F_SM10, F_SM12, F_SM15, F_SM18 }, { F_SM12, F_SM15, F_SM18, F_SM22 } },
    };
    th = T[style & 1][size % 3];
    g_size = size % 3;
    scr_ver++;
}

int scr_top_h(void) { return ui_lh(th.hint) + 4; }
int scr_hint_h(void) { return ui_lh(th.hint) + 3; }
int scr_row_h(void) { return ui_lh(th.body) + 3; }
int scr_box_title_h(void) { return ui_lh(th.title) + 6; }
static int body_h(void) { return 240 - scr_top_h() - scr_hint_h(); }

/* ------------------------------------------------------------------ the made-up music */

enum { L_LEAD, L_RISE, L_GUITAR, L_ARP, L_ACOUSTIC, L_PAD, L_BASS, L_DRUMS, L_COUNT };
static const uint32_t LC[L_COUNT] = { 0xFFFF4FA3, 0xFFC58CFF, 0xFFFF8A1F, 0xFF35E6FF, 0xFFE9D29A, 0xFF6F86C9, 0xFF7DD9A8, 0xFFB7BFD9 };
static const char *LN[L_COUNT] = { "Lead", "Rising", "Guitar", "Arp", "Acoustic", "Pad", "Bass", "Drums" };
static const char *TNAME[S_COUNT] = { "PADS", "BAND", "CATCHES", "SONG", "COMPOSE", "DRUMS", "SETTINGS", "MEDIA" };
static const char *TTITLE[S_COUNT] = { "Pads", "Band", "Catches", "Song", "Compose", "Drums", "Settings", "Media" };
const char *scr_title(int s) { return TTITLE[(s + S_COUNT) % S_COUNT]; }
#define BPM 142
#define STEP (60.0 / BPM / 4)
static int stepnow(double t) { return (int)(t / STEP); }

typedef struct { const char *n; int l, bars, s; int vol, low, mid, high, rev, echo, pan, turn, start; } Pad;   /* s: 0 off, 1 waiting to start, 2 on, 3 stopping */
static Pad PADS[16] = {
    { "Night drive bass", L_BASS, 4, 2, 7, 0, 0, 1, 3, 2, 0, 0, 0 }, { "Four on the floor", L_DRUMS, 2, 2, 7, 0, 0, 1, 3, 2, 0, 0, 0 },
    { "Glass arp", L_ARP, 4, 0, 7, 0, 0, 1, 3, 2, 0, 0, 0 }, { "Warm chords", L_PAD, 4, 2, 7, 0, 0, 1, 3, 2, 0, 0, 0 },
    { "Lead hook", L_LEAD, 8, 0, 7, 0, 0, 1, 3, 2, 0, 0, 0 }, { "Power chords", L_GUITAR, 2, 0, 7, 0, 0, 1, 3, 2, 0, 0, 0 },
    { "Rising line", L_RISE, 8, 0, 7, 0, 0, 1, 3, 2, 0, 0, 0 }, { "Nylon picking", L_ACOUSTIC, 4, 0, 7, 0, 0, 1, 3, 2, 0, 0, 0 },
    { "Broken beat", L_DRUMS, 2, 0, 7, 0, 0, 1, 3, 2, 0, 0, 0 }, { "Sub pulse", L_BASS, 2, 0, 7, 0, 0, 1, 3, 2, 0, 0, 0 },
    { "Choir swell", L_PAD, 8, 0, 7, 0, 0, 1, 3, 2, 0, 0, 0 }, { "Bell answer", L_LEAD, 4, 0, 7, 0, 0, 1, 3, 2, 0, 0, 0 },
    { NULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, { NULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "Twang riff", L_GUITAR, 4, 0, 7, 0, 0, 1, 3, 2, 0, 0, 0 }, { NULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
};
typedef struct { char n[24]; int bars, nl, ls[3], keep[3], stars, made; } Catch;   /* made: higher is newer */
static Catch CATCHES[12] = {
    { "Catch 12", 4, 3, { L_DRUMS, L_BASS, L_LEAD }, { 1, 1, 1 }, 2, 12 }, { "Catch 11", 8, 2, { L_PAD, L_ARP }, { 1, 1 }, 0, 11 },
    { "Catch 10", 2, 1, { L_DRUMS }, { 1 }, 1, 10 }, { "Catch 9", 4, 2, { L_BASS, L_GUITAR }, { 1, 1 }, 3, 9 },
    { "Catch 8", 16, 3, { L_LEAD, L_RISE, L_PAD }, { 1, 1, 1 }, 0, 8 }, { "Catch 7", 4, 2, { L_ACOUSTIC, L_BASS }, { 1, 1 }, 1, 7 },
};
static int g_ncatch = 6, g_made = 12;

static const struct { char k; int bars; const char *what; } SECT[3] = {
    { 'A', 8, "Night drive bass, Four on the floor, Warm chords" }, { 'B', 8, "Glass arp, Lead hook, Sub pulse" }, { 'C', 4, "Choir swell, Rising line" } };
static const char *DPART(char k) { return k == 'A' ? "Verse A" : k == 'B' ? "Verse B" : "Fill"; }
static const struct { const char *n; int root, minor; } CHORDS[4] = { { "Dm", 50, 1 }, { "Bb", 46, 0 }, { "F", 53, 0 }, { "C", 48, 0 } };
static const char *NAMES[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
static const char *DR[4] = { "Kick", "Snare", "Hat", "Open hat" };
static const char *BTN4[4] = { "B", "Y", "X", "A" };   /* the face buttons, lowest note first */
static const char *DSTYLES[10] = { "Rock", "Hard rock", "Metal", "Synthwave", "Pop", "Four on the floor", "Industrial", "Hip hop", "Funk", "Bossa nova" };
static const char *KITS[5] = { "Gated", "Tight", "Heavy", "Brushes", "Industrial" };
static const char *BSTYLES[8] = { "Synthwave", "Industrial", "Trance", "Bossa nova", "Country", "Cinematic", "Lo-fi", "Heavy rock" };
static const char *FEELS[4] = { "Calm", "Steady", "Tense", "Danger" };
static const char *PARTS[3] = { "Bass", "Lead", "Drums" };
static const struct { const char *n, *len; } TRACKS[5] = { { "Sunday tape", "3:41" }, { "Harbour lights", "4:12" }, { "Ghost signal", "2:58" }, { "Low tide", "5:05" }, { "Video: Rooftop jam", "1:47" } };

static struct {
    int sel, rec, pop, popsel;   /* pop: 0 none, 1 pad settings, 2 a catch */
    int move, move_from;         /* moving a pad (Terry, 10 December): picked up from move_from, now over sel */
    char toast[96]; double toast_t;
    struct { int on, row, style, key, tempo, feel, catch_len, lay_on[L_COUNT], lvl[L_COUNT]; } band;
    struct { int sel, pad; } cat;
    struct { char order[10]; int n, area, sel, ssel, play, from, p0; } song;
    struct { int part, cur, oct, len, play, p0, flash; double ft; int nn, nd, nh; struct { int s, p, len; } notes[64]; struct { int s, d; } drums[64]; struct { int kind, s, d; } hist[128]; } comp;
    struct { int on, row, style, kit, intro; const char *part, *next, *verse; } dm;
    struct { int sel, play, under; } media;
    int setup_row;
    int last_bar;
} S;

/* Starred catches first, most stars first, then newest first (Terry, 10 December). The one picked stays picked. */
static void sort_catches(void)
{
    int i, j, made = S.cat.sel < g_ncatch ? CATCHES[S.cat.sel].made : -1;
    for (i = 1; i < g_ncatch; i++) {
        Catch k = CATCHES[i];
        for (j = i - 1; j >= 0 && (CATCHES[j].stars < k.stars || (CATCHES[j].stars == k.stars && CATCHES[j].made < k.made)); j--) CATCHES[j + 1] = CATCHES[j];
        CATCHES[j + 1] = k;
    }
    for (i = 0; i < g_ncatch; i++) if (CATCHES[i].made == made) S.cat.sel = i;
}

void scr_toast(const char *msg, double t) { snprintf(S.toast, sizeof S.toast, "%s", msg); S.toast_t = t; scr_ver++; }
int scr_toast_on(double t) { return S.toast[0] && t - S.toast_t < 1.6; }
int scr_popup_open(void) { return S.pop != 0; }
void scr_close_popup(void)   /* also puts back a pad being moved */
{
    if (S.pop) { S.pop = 0; scr_ver++; }
    if (S.move) { S.move = 0; S.sel = S.move_from; scr_ver++; }
}

void scr_init(void)
{
    int i;
    memset(&S, 0, sizeof S);
    S.band.style = 0; S.band.key = 0; S.band.tempo = BPM; S.band.feel = 1; S.band.catch_len = 4;
    for (i = 0; i < L_COUNT; i++) { S.band.lay_on[i] = i != L_ACOUSTIC; S.band.lvl[i] = 7; }
    S.cat.pad = 12;
    sort_catches();
    memcpy(S.song.order, "AABACB", 6); S.song.n = 6;
    S.comp.cur = 10; S.comp.len = 1; S.comp.flash = -1;
    {
        static const int nt[5][3] = { { 0, 50, 2 }, { 2, 50, 1 }, { 4, 57, 2 }, { 6, 53, 2 }, { 8, 62, 1 } };
        static const int dt[8][2] = { { 0, 0 }, { 4, 1 }, { 8, 0 }, { 12, 1 }, { 2, 2 }, { 6, 2 }, { 10, 2 }, { 14, 2 } };
        for (i = 0; i < 5; i++) { S.comp.notes[i].s = nt[i][0]; S.comp.notes[i].p = nt[i][1]; S.comp.notes[i].len = nt[i][2]; }
        for (i = 0; i < 8; i++) { S.comp.drums[i].s = dt[i][0]; S.comp.drums[i].d = dt[i][1]; }
        S.comp.nn = 5; S.comp.nd = 8;
    }
    S.dm.style = 3; S.dm.intro = 1; S.dm.part = "Stopped"; S.dm.next = ""; S.dm.verse = "Verse A";
    S.media.sel = 1; S.media.play = 1; S.media.under = 1;
    S.last_bar = -1;
    scr_ver++;
}

/* things that happen on the beat: pads start and stop at the end of a 4-bar loop, the drums change part each bar */
static void on_bar(int bar)
{
    int i;
    if (bar % 4 == 0) for (i = 0; i < 16; i++) { if (PADS[i].s == 1) PADS[i].s = 2; else if (PADS[i].s == 3) PADS[i].s = 0; }
    if (S.dm.on) {
        if (!strcmp(S.dm.part, "Ending")) { S.dm.on = 0; S.dm.part = "Stopped"; S.dm.next = ""; }
        else if (S.dm.next[0]) {
            S.dm.part = S.dm.next;
            S.dm.next = !strcmp(S.dm.part, "Fill") || !strcmp(S.dm.part, "Intro") ? S.dm.verse : "";
            if (!strcmp(S.dm.part, "Ending")) S.dm.next = "";
        }
    }
    scr_ver++;
}
static void tick(double t)
{
    int bar = stepnow(t) / 16;
    if (bar != S.last_bar) { S.last_bar = bar; on_bar(bar); }
    if (S.comp.flash >= 0 && t - S.comp.ft > 0.25) { S.comp.flash = -1; scr_ver++; }
}

/* ------------------------------------------------------------------ pieces */

static uint32_t lc(int l) { return LC[l]; }

void scr_box(UiCanvas *c, int x, int y, int w, int h, const char *title)
{
    ui_fill(c, x + 2, y + h, w - 2, 3, 0x66000000u);
    ui_round(c, x, y, w, h, 3, C_BOXLN);
    ui_round(c, x + 1, y + 1, w - 2, h - 2, 2, C_BOX);
    if (title) ui_text_fit(c, x + 5, y + 4, w - 10, th.title, C_INK, title);
}

void scr_rows(UiCanvas *c, const Row *r, int n, int sel, int x, int y, int w, int h)
{
    int rh = scr_row_h(), vis = h / rh, first = 0, i, ty = (rh - ui_lh(th.body) + 1) / 2;
    if (vis < 1) vis = 1;
    if (sel >= vis) first = sel - vis + 1;
    for (i = first; i < n && i < first + vis; i++) {
        const Row *o = &r[i];
        int yy = y + (i - first) * rh, s = i == sel, xl = x + 4, xr = x + w - 4, vw = 0;
        uint32_t ink = s ? C_BLACK : C_INK, dim = s ? 0xFF3A3000u : C_DIM;
        if (s) ui_round(c, x, yy, w, rh, 2, C_YEL);
        if (o->dot) {
            int rr = ui_lh(th.body) >= 18 ? 4 : 3;
            if (o->dot == 1) ui_disc(c, xl + rr, yy + rh / 2, rr, o->col);
            else ui_ring(c, xl + rr, yy + rh / 2, rr, o->col);
            xl += 2 * rr + 5;
        }
        if (o->lvl >= 0) {   /* a level bar */
            int bw = 30 + 8 * g_size, bh = 4 + g_size;
            ui_fill(c, xr - bw, yy + (rh - bh) / 2, bw, bh, s ? 0x55000000u : C_TRACK);
            ui_fill(c, xr - bw, yy + (rh - bh) / 2, bw * o->lvl / 10, bh, o->col ? o->col : ink);
            vw = bw;
        } else if (o->ndots) {
            int k, rr = ui_lh(th.body) >= 18 ? 4 : 3;
            for (k = 0; k < o->ndots; k++) ui_disc(c, xr - rr - k * (2 * rr + 4), yy + rh / 2, rr, o->dots[o->ndots - 1 - k]);
            vw = o->ndots * (2 * rr + 4);
        } else if (o->v) vw = ui_text_right(c, xr, yy + ty, th.body, ink, o->v);
        {
            int room = xr - xl - (vw ? vw + 6 : 0), lw = ui_text_fit(c, xl, yy + ty, room, th.body, ink, o->l);
            if (o->sub && room - lw - 6 > 12) ui_text_fit(c, xl + lw + 6, yy + ty, room - lw - 6, th.body, dim, o->sub);
        }
    }
    if (n > vis) {   /* a thin scroll bar */
        int bh = h * vis / n, by = y + (h - bh) * first / (n - vis);
        ui_fill(c, x + w + 1, y, 2, h, C_TILE);
        ui_fill(c, x + w + 1, by, 2, bh, C_DIM);
    }
}

static Row row(const char *l, const char *v) { Row r; memset(&r, 0, sizeof r); r.l = l; r.v = v; r.lvl = -1; return r; }
static Row row_lvl(const char *l, int lvl, uint32_t col) { Row r = row(l, NULL); r.lvl = lvl; r.col = col; return r; }

/* hints: items separated by '|', each drawn whole or not at all */
static void hints(UiCanvas *c, int y, const char *h)
{
    int x = 4, hh = scr_hint_h();
    char item[96];
    ui_fill(c, 0, y, 320, hh, C_BAR);
    while (*h) {
        int n = 0, w;
        while (h[n] && h[n] != '|' && n < (int)sizeof item - 1) { item[n] = h[n]; n++; }
        item[n] = 0;
        h += n; if (*h == '|') h++;
        w = ui_text_w(th.hint, item);
        if (x + w > 316) break;
        ui_text_em(c, x, y + 2, th.hint, C_HINT, C_YEL, item);
        x += w + 7;
    }
}

/* the four face buttons as a diamond: X on top, Y left, A right, B below. Returns its height. */
static int diamond(UiCanvas *c, int x, int y, const char *lab[4], int hot[4], int *wout)
{
    int pw = 0, ph = ui_lh(th.hint) + 4, i;
    static const int order[4] = { 0, 1, 2, 3 };   /* B, Y, X, A */
    char s[4][32];
    for (i = 0; i < 4; i++) {
        int w;
        snprintf(s[i], sizeof s[i], UI_EM "%s" UI_EN " %s", BTN4[i], lab[i]);
        w = ui_text_w(th.hint, s[i]) + 10;
        if (w > pw) pw = w;
    }
    for (i = 0; i < 4; i++) {
        int k = order[i], px, py;
        if (k == 0) { px = x + pw / 2 + 2; py = y + 2 * ph + 4; }        /* B below */
        else if (k == 1) { px = x; py = y + ph + 2; }                      /* Y left */
        else if (k == 2) { px = x + pw / 2 + 2; py = y; }                  /* X on top */
        else { px = x + pw + 4; py = y + ph + 2; }                         /* A right */
        ui_round(c, px, py, pw, ph, 4, hot[k] ? C_YEL : C_BOX);
        ui_text_em(c, px + (pw - ui_text_w(th.hint, s[k])) / 2, py + 2, th.hint, hot[k] ? C_BLACK : C_INK, hot[k] ? C_BLACK : C_YEL, s[k]);
    }
    if (wout) *wout = 2 * pw + 4;
    return 3 * ph + 4;
}

/* ------------------------------------------------------------------ the top bar */

void scr_draw_top(UiCanvas *c, int cur, int load)
{
    int h = scr_top_h(), mw = 30 + 3 * g_size, w = ui_text_w(th.hint, TNAME[cur]) + 6, xr;
    char pct[8];
    uint32_t mc = load < 50 ? C_GREEN : load < 75 ? C_YEL : C_RED;
    ui_fill(c, 0, 0, 320, h, C_BAR);
    snprintf(pct, sizeof pct, "%d%%", load);
    ui_fill(c, 316 - mw, (h - 5) / 2, mw, 5, C_TRACK);
    ui_fill(c, 316 - mw, (h - 5) / 2, mw * (load > 100 ? 100 : load) / 100, 5, mc);
    xr = 316 - mw - 3 - ui_text_right(c, 316 - mw - 3, 2, th.hint, C_INK, pct) - 8;
    ui_round(c, 4, 1, w, h - 2, 2, C_YEL);
    ui_text(c, 7, 2, th.hint, C_BLACK, TNAME[cur]);
    if (4 + w + 8 + ui_text_w(th.hint, "Hold L1: screens") <= xr) ui_text_em(c, 4 + w + 8, 2, th.hint, C_DIM, C_YEL, "Hold " UI_EM "L1" UI_EN ": screens");
}

/* ------------------------------------------------------------------ the screens */

static void draw_pads(UiCanvas *c, double t)
{
    int bh = body_h(), W = 76, H = (bh - 6 - 6) / 4, st = stepnow(t), bar = st / 16, beat = (st / 4) % 4;
    char hb[160];
    for (int k = 0; k < 16; k++) {
        /* while a pad is being moved it's drawn last, lifted, over the place it would go; the pad there is shown
           where it would end up (they swap) */
        int i = S.move ? (k < 15 ? k + (k >= S.sel) : S.sel) : k;
        int lifted = S.move && i == S.sel;
        const Pad *p = &PADS[!S.move ? i : i == S.sel ? S.move_from : i == S.move_from ? S.sel : i];
        int x = 4 + (i % 4) * (W + 2) - 3 * lifted, y = 3 + (i / 4) * (H + 2) - 3 * lifted, sel = i == S.sel;
        char num[12];
        if (lifted) ui_fill(c, x + 5, y + 5, W, H, 0xCC000000u);
        snprintf(num, sizeof num, "%d", i + 1);
        if (!p->n) {
            ui_dashed(c, x, y, W, H, 0xFF394058u);
            ui_text_right(c, x + W - 4, y + 2, th.hint, 0xFF5D6479u, num);
            ui_text(c, x + 6, y + 2, th.body, 0xFF5D6479u, "Empty");
        } else {
            int on = p->s == 2 || p->s == 3, nw = ui_text_w(th.hint, num), lines;
            char st2[48];
            uint32_t col = lc(p->l);
            ui_round(c, x, y, W, H, 3, on ? ui_mix(col, C_TILE, 38) : C_TILE);
            ui_fill(c, x, y, 3, H, col);
            ui_text_right(c, x + W - 4, y + 2, th.hint, C_DIM, num);
            lines = (H - 1 - ui_lh(th.hint)) / ui_lh(th.body);
            if (lines < 1) lines = 1;
            ui_wrap(c, x + 6, y + 2, W - 10 - nw - 2, lines, th.body, C_INK, p->n);
            if (p->s == 1) snprintf(st2, sizeof st2, "starts in %d", 4 - bar % 4);
            else if (p->s == 3) snprintf(st2, sizeof st2, "stops in %d", 4 - bar % 4);
            else snprintf(st2, sizeof st2, "%d bars " UI_MID " %s", p->bars, LN[p->l]);
            ui_text_fit(c, x + 6, y + H - ui_lh(th.hint) - 2, W - 9, th.hint, p->s == 1 || p->s == 3 ? C_YEL : C_DIM, st2);
            if (on) ui_fill(c, x, y + H - 3, W * (st % (p->bars * 16)) / (p->bars * 16), 3, col);
        }
        if (sel) ui_frame(c, x, y, W, H, lifted ? 3 : 2, C_YEL);
    }
    if (S.move) {
        snprintf(hb, sizeof hb, UI_EM "D-pad" UI_EN " move|" UI_EM "A" UI_EN " put it here|" UI_EM "B" UI_EN " put it back|Pad %d " UI_ARR " %d", S.move_from + 1, S.sel + 1);
        hints(c, bh, hb);
        return;
    }
    snprintf(hb, sizeof hb, "%s" UI_EM "A" UI_EN " start/stop|" UI_EM "Y" UI_EN " now|" UI_EM "X" UI_EN " settings|" UI_EM "R2" UI_EN " move|" UI_EM "L2" UI_EN " record|bar %d.%d " UI_MID " %d bpm",
             S.rec ? UI_DOT " REC section D|" : "", bar + 1, beat + 1, BPM);
    hints(c, bh, hb);
}

static void draw_padfx(UiCanvas *c)
{
    static const char *TURN[3] = { "At the end", "Every loop", "Off" }, *ST[3] = { "At the loop", "At the bar", "Straight away" };
    const Pad *p = &PADS[S.sel];
    Row r[13];
    char ttl[64];
    int bh = body_h();
    r[0] = row_lvl("Volume", p->vol, 0); r[1] = row("Sound", "Saw bass " UI_RIGHT);
    r[2] = row_lvl("Low", p->low + 5, 0); r[3] = row_lvl("Middle", p->mid + 5, 0); r[4] = row_lvl("High", p->high + 5, 0);
    r[5] = row_lvl("Reverb", p->rev, 0); r[6] = row_lvl("Echo", p->echo, 0); r[7] = row_lvl("Pan", p->pan + 5, 0);
    r[8] = row("Turnaround", TURN[p->turn]); r[9] = row("Starts", ST[p->start]);
    r[10] = row("Move this pad", NULL); r[11] = row("Fit to another pad" UI_ELL, NULL); r[12] = row("Empty this pad", NULL);
    snprintf(ttl, sizeof ttl, "Pad %d " UI_MID " %s", S.sel + 1, p->n);
    scr_box(c, 6, 4, 308, bh - 8, ttl);
    scr_rows(c, r, 13, S.popsel, 11, 4 + scr_box_title_h(), 294, bh - 8 - scr_box_title_h() - 4);
    hints(c, bh, UI_EM UI_UP UI_DOWN UI_EN " row|" UI_EM UI_ARL UI_ARR UI_EN " change|" UI_EM "Y" UI_EN " listen|" UI_EM "B" UI_EN " close");
}

static void draw_band(UiCanvas *c, double t)
{
    int bh = body_h(), rollh = 44 - 8 * g_size, lh = (rollh - 4) / 8, st = stepnow(t), r, k, n = 0;
    Row rw[4 + L_COUNT];
    char v[4][40], hb[200];
    ui_fill(c, 0, 0, 320, rollh, 0xFF0B0D13u);
    if (S.band.on) for (r = 0; r < L_COUNT; r++) for (k = 0; k < 40; k++) {
        unsigned s = (unsigned)(st - 39 + k), h = (s * 2654435761u) ^ ((unsigned)r * 2246822519u);
        h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
        if ((h & 1023) < (unsigned)(r == L_DRUMS ? 600 : 290))
            ui_fill(c, 4 + k * 78 / 10, 2 + r * lh, 6, lh - 1 > 1 ? lh - 1 : 1, S.band.lay_on[r] ? lc(r) : ui_mix(lc(r), 0xFF0B0D13u, 25));
    }
    if (!S.band.on) ui_text(c, 4, rollh - ui_lh(th.hint) - 1, th.hint, C_DIM, "The band is stopped");
    snprintf(v[0], 40, "%s " UI_LEFT UI_RIGHT, BSTYLES[S.band.style]);
    snprintf(v[1], 40, "%s " UI_LEFT UI_RIGHT, S.band.key ? "E minor" : "D minor");
    snprintf(v[2], 40, "%d bpm " UI_LEFT UI_RIGHT, S.band.tempo);
    snprintf(v[3], 40, "%s " UI_LEFT UI_RIGHT, FEELS[S.band.feel]);
    rw[n++] = row("Style", v[0]); rw[n++] = row("Key", v[1]); rw[n++] = row("Tempo", v[2]); rw[n++] = row("Feel", v[3]);
    for (r = 0; r < L_COUNT; r++) { rw[n] = row_lvl(LN[r], S.band.lvl[r], lc(r)); rw[n].dot = S.band.lay_on[r] ? 1 : 2; n++; }
    scr_rows(c, rw, n, S.band.row, 4, rollh + 3, 308, bh - rollh - 5);
    snprintf(hb, sizeof hb, UI_EM "Start" UI_EN " %s|" UI_EM "R2" UI_EN " catch %d bars|" UI_EM "A" UI_EN " layer on/off|" UI_EM "X" UI_EN " alone|" UI_EM "Y" UI_EN " dice",
             S.band.on ? "stop" : "start", S.band.catch_len);
    hints(c, bh, hb);
}

static void draw_catches(UiCanvas *c)
{
    int bh = body_h(), i, k, rh = scr_row_h(), used;
    Row r[12];
    char lab[12][40], sub[12][16];
    for (i = 0; i < g_ncatch; i++) {
        Catch *q = &CATCHES[i];
        lab[i][0] = 0;
        for (k = 0; k < 5; k++) strcat(lab[i], k < q->stars ? UI_STAR : UI_STAR0);   /* 0-5, as on the phone */
        strcat(lab[i], " "); strcat(lab[i], q->n);
        snprintf(sub[i], sizeof sub[i], "%d bars", q->bars);
        r[i] = row(lab[i], NULL); r[i].sub = sub[i];
        r[i].ndots = q->nl;
        for (k = 0; k < q->nl; k++) r[i].dots[k] = lc(q->ls[k]);
    }
    used = g_ncatch * rh;
    if (used > bh - 8) used = (bh - 8) / rh * rh;
    scr_rows(c, r, g_ncatch, S.cat.sel, 4, 4, 308, used);
    if (bh - 8 - used >= 2 * ui_lh(th.hint))
        ui_wrap(c, 8, 8 + used, 304, 2, th.hint, C_DIM, "Starred first. Caught on the band screen (R2), or from your phone's backup.");
    hints(c, bh, S.pop ? UI_EM "A" UI_EN " keep/leave, save|" UI_EM UI_ARL UI_ARR UI_EN " pick pad|" UI_EM "B" UI_EN " close"
                       : UI_EM "A" UI_EN " open|" UI_EM "Y" UI_EN " listen|" UI_EM "X" UI_EN " star");
}

static void draw_catch_pop(UiCanvas *c)
{
    Catch *q = &CATCHES[S.cat.sel];
    Row r[6];
    char ttl[48], pad[16];
    int n = 0, k, bh = body_h(), w = g_size ? 288 : 240, h;
    for (k = 0; k < q->nl; k++) { r[n] = row(LN[q->ls[k]], q->keep[k] ? "keep" : "leave out"); r[n].dot = q->keep[k] ? 1 : 2; r[n].col = lc(q->ls[k]); n++; }
    snprintf(pad, sizeof pad, "%d " UI_LEFT UI_RIGHT, S.cat.pad + 1);
    r[n++] = row("Save to pad", pad); r[n++] = row("Edit the notes", UI_RIGHT); r[n++] = row("Delete this catch", NULL);
    snprintf(ttl, sizeof ttl, "%s " UI_MID " %d bars", q->n, q->bars);
    h = scr_box_title_h() + n * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, ttl);
    scr_rows(c, r, n, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h(), w - 12, h - scr_box_title_h() - 4);
}

static int song_bars(void) { int i, k, b = 0; for (i = 0; i < S.song.n; i++) for (k = 0; k < 3; k++) if (SECT[k].k == S.song.order[i]) b += SECT[k].bars; return b; }

static void draw_song(UiCanvas *c, double t)
{
    int bh = body_h(), y = 2, i, ch = ui_lh(th.title) + 6, cw = ch + 4, cur = -1, w;
    char s[96];
    Row r[3];
    char lab[3][4], sub[3][80];
    if (S.song.play) { cur = S.song.from + (stepnow(t) - S.song.p0) / (16 * 8); if (cur > S.song.n - 1) cur = S.song.n - 1; }
    w = ui_text(c, 4, y, th.title, C_INK, "Song order");
    snprintf(s, sizeof s, "%d blocks " UI_MID " %d bars", S.song.n, song_bars());
    ui_text(c, 4 + w + 6, y + ui_lh(th.title) - ui_lh(th.hint), th.hint, C_DIM, s);
    y += ui_lh(th.title) + 2;
    for (i = 0; i < S.song.n; i++) {
        char k[2] = { S.song.order[i], 0 };
        int x = 4 + i * (cw + 3);
        ui_round(c, x, y, cw, ch, 3, i == cur ? 0xFF6F86C9u : C_TILE);
        ui_text(c, x + (cw - ui_text_w(th.title, k)) / 2, y + 3, th.title, C_INK, k);
        if (S.song.area == 0 && i == S.song.sel) ui_frame(c, x, y, cw, ch, 2, C_YEL);
    }
    y += ch + 3;
    snprintf(s, sizeof s, "Block %d: section %c " UI_MID " drums: %s", S.song.sel + 1, S.song.order[S.song.sel], S.song.sel == 0 ? "Intro" : DPART(S.song.order[S.song.sel]));
    ui_text_fit(c, 4, y, 312, th.hint, C_DIM, s);
    y += ui_lh(th.hint) + 6;
    ui_text(c, 4, y, th.title, C_INK, "Sections");
    y += ui_lh(th.title) + 2;
    for (i = 0; i < 3; i++) {
        lab[i][0] = SECT[i].k; lab[i][1] = 0;
        snprintf(sub[i], sizeof sub[i], "%d bars " UI_MID " %s", SECT[i].bars, SECT[i].what);
        r[i] = row(lab[i], NULL); r[i].sub = sub[i];
    }
    scr_rows(c, r, 3, S.song.area == 1 ? S.song.ssel : -1, 4, y, 308, bh - y - 2 < 3 * scr_row_h() ? bh - y - 2 : 3 * scr_row_h());
    y += 3 * scr_row_h() + 4;
    if (y + ui_lh(th.hint) < bh) ui_text_fit(c, 8, y, 304, th.hint, C_DIM, "Record a new section on Pads with L2.");
    hints(c, bh, S.song.area == 0 ? UI_EM UI_ARL UI_ARR UI_EN " move|" UI_EM "X" UI_EN " change|" UI_EM "R2" UI_EN " add|" UI_EM "L2" UI_EN " remove|" UI_EM "A" UI_EN " play from here|" UI_EM "Start" UI_EN " song"
                                  : UI_EM "A" UI_EN " loop this section|" UI_EM UI_UP UI_EN " back to the order|" UI_EM "Start" UI_EN " song");
}

static void comp_tones(int bar, int out[4])
{
    int c = bar % 4, c3 = CHORDS[c].minor ? 3 : 4, o = S.comp.oct * 12 + (S.comp.part == 1 ? 12 : 0), i;
    static const int base[4] = { 0, 0, 7, 12 };
    for (i = 0; i < 4; i++) out[i] = CHORDS[c].root + (i == 1 ? c3 : base[i]) + o;
}

static void draw_compose(UiCanvas *c, double t)
{
    static const char *LEN[4] = { "1/16", "1/8", "1/4", "1/2" };
    static const uint32_t DC[4] = { 0xFFB7BFD9, 0xFFFF8A1F, 0xFF35E6FF, 0xFFC58CFF };
    const int lens[4] = { 1, 2, 4, 8 };
    int bh = body_h(), drums = S.comp.part == 2, win = S.comp.cur / 32 * 32, ph = S.comp.play ? (stepnow(t) - S.comp.p0) % 64 : -1;
    int X0 = 14, SW = 9, hy = 2, Y0, H, dh, dw, s, i, li = 0, tones[4], hot[4] = { 0, 0, 0, 0 }, top, pw;
    char hdr[120], labs[4][16];
    const char *lab[4];
    uint32_t pc = drums ? LC[L_DRUMS] : S.comp.part ? LC[L_LEAD] : LC[L_BASS];
    for (i = 0; i < 4; i++) if (lens[i] == S.comp.len) li = i;
    pw = ui_text(c, 4, hy, th.body, C_INK, "New pad 13 " UI_MID " ");
    pw += ui_text(c, 4 + pw, hy, th.body, pc, PARTS[S.comp.part]);
    snprintf(hdr, sizeof hdr, " " UI_MID " bar %d of 4 " UI_MID " step %d " UI_MID " %s", S.comp.cur / 16 + 1, S.comp.cur % 16 + 1, LEN[li]);
    ui_text_fit(c, 4 + pw, hy + ui_lh(th.body) - ui_lh(th.hint), 312 - pw, th.hint, C_DIM, hdr);
    comp_tones(S.comp.cur / 16, tones);
    for (i = 0; i < 4; i++) {
        if (drums) lab[i] = DR[i];
        else { snprintf(labs[i], sizeof labs[i], "%s%d", NAMES[tones[i] % 12], tones[i] / 12 - 1); lab[i] = labs[i]; }
        hot[i] = S.comp.flash == i;
    }
    /* the diamond's size first: the timeline gets what's left */
    {
        UiCanvas tmp = *c;
        tmp.cx1 = tmp.cx0;   /* measure only */
        dh = diamond(&tmp, 0, 0, lab, hot, &dw);
    }
    Y0 = hy + ui_lh(th.body) + ui_lh(th.hint) + 2;
    H = bh - Y0 - dh - 8;
    if (H < 30) H = 30;
    for (s = 0; s < 32; s++) ui_fill(c, X0 + s * SW, Y0, 1, H, s % 16 == 0 ? 0xFF5D6479u : s % 4 == 0 ? 0xFF30364Au : C_TILE);
    for (i = 0; i < 2; i++) {
        char b[16];
        if (drums) snprintf(b, sizeof b, "Bar %d", win / 16 + i + 1);
        else snprintf(b, sizeof b, "%s", CHORDS[(win / 16 + i) % 4].n);
        ui_text(c, X0 + i * 16 * SW + 2, Y0 - ui_lh(th.hint), th.hint, C_YEL, b);
    }
    top = 74 + (S.comp.part == 1 ? 12 : 0) + S.comp.oct * 12;
    if (drums) {
        int rh = H / 4;
        for (i = 0; i < 4; i++) { char d[2] = { DR[i][0], 0 }; ui_text(c, 2, Y0 + i * rh + (rh - ui_lh(th.hint)) / 2, th.hint, C_DIM, d); }
        for (i = 0; i < S.comp.nd; i++) if (S.comp.drums[i].s >= win && S.comp.drums[i].s < win + 32)
            ui_round(c, X0 + (S.comp.drums[i].s - win) * SW + 1, Y0 + S.comp.drums[i].d * rh + 2, SW - 1, rh - 4, 2, DC[S.comp.drums[i].d]);
    } else {
        for (i = 0; i < S.comp.nn; i++) if (S.comp.notes[i].s >= win && S.comp.notes[i].s < win + 32) {
            int p = S.comp.notes[i].p, y = Y0 + H - 6 - (p - (top - 30)) * (H - 8) / 30;
            if (y < Y0) y = Y0;
            if (y > Y0 + H - 5) y = Y0 + H - 5;
            ui_round(c, X0 + (S.comp.notes[i].s - win) * SW + 1, y, S.comp.notes[i].len * SW - 2, 5, 1, pc);
        }
    }
    ui_fill(c, X0 + (S.comp.cur - win) * SW, Y0 - 2, 2, H + 4, C_YEL);
    if (ph >= win && ph < win + 32) ui_fill(c, X0 + (ph - win) * SW, Y0, 2, H, 0xFFFFFFFFu);
    diamond(c, 6, Y0 + H + 5, lab, hot, NULL);
    {
        char tx[120];
        if (drums) snprintf(tx, sizeof tx, "Each button is a drum. %s", S.comp.play ? "Playing: Start stops." : "Start plays it back.");
        else snprintf(tx, sizeof tx, "The buttons play the notes of %s, the chord in this bar. %s", CHORDS[(S.comp.cur / 16) % 4].n,
                      S.comp.play ? "Playing: Start stops." : "Start plays it back.");
        ui_wrap(c, 6 + dw + 8, Y0 + H + 6, 320 - (6 + dw + 8) - 4, dh / ui_lh(th.hint), th.hint, C_DIM, tx);
    }
    hints(c, bh, UI_EM "ABXY" UI_EN " note|" UI_EM UI_ARL UI_ARR UI_EN " move|" UI_EM UI_UP UI_DOWN UI_EN " octave|" UI_EM "L2" UI_EN " undo|" UI_EM "R2" UI_EN " length|" UI_EM "Select" UI_EN " part, save");
}

static void draw_drums(UiCanvas *c, double t)
{
    int bh = body_h(), y = 2, i, st = stepnow(t) % 16, dh, dw, hot[4];
    static const char *pl[4] = { "Ending", "Verse B", "Fill", "Verse A" };   /* B, Y, X, A */
    Row r[3];
    char v[3][40], nx[64], hb[160];
    ui_text(c, 4, y, th.hint, C_DIM, "Now");
    y += ui_lh(th.hint);
    ui_text(c, 4, y, th.big, C_INK, S.dm.part);
    y += ui_lh(th.big);
    if (S.dm.next[0]) snprintf(nx, sizeof nx, "Next bar: %s", S.dm.next);
    else snprintf(nx, sizeof nx, "%s", S.dm.on ? "Keeps going" : S.dm.intro ? "Start: begin with an intro" : "Start: begin");
    ui_text(c, 4, y, th.hint, C_DIM, nx);
    y += ui_lh(th.hint) + 3;
    for (i = 0; i < 16; i++) ui_round(c, 4 + i * 19, y, 15, 6, 2, S.dm.on && i == st ? C_YEL : i % 4 == 0 ? 0xFF4A536Fu : 0xFF262C40u);
    y += 11;
    for (i = 0; i < 4; i++) hot[i] = !strcmp(S.dm.next, pl[i]) || (!strcmp(S.dm.part, pl[i]) && !S.dm.next[0]);
    {
        UiCanvas tmp = *c;
        tmp.cx1 = tmp.cx0;
        dh = diamond(&tmp, 0, 0, pl, hot, &dw);
    }
    snprintf(v[0], 40, "%s " UI_LEFT UI_RIGHT, DSTYLES[S.dm.style]);
    snprintf(v[1], 40, "%s " UI_LEFT UI_RIGHT, KITS[S.dm.kit]);
    r[0] = row("Style", v[0]); r[1] = row("Kit", v[1]); r[2] = row("Intro", S.dm.intro ? "yes" : "no");
    scr_rows(c, r, 3, S.dm.row, 4, y, 316 - dw - 12, bh - y - 2);
    diamond(c, 316 - dw, y, pl, hot, NULL);
    (void)dh;
    snprintf(hb, sizeof hb, UI_EM "Start" UI_EN " %s|" UI_EM "A" UI_EN " verse A|" UI_EM "Y" UI_EN " verse B|" UI_EM "X" UI_EN " fill|" UI_EM "B" UI_EN " ending|%d bpm", S.dm.on ? "ending" : "start", BPM);
    hints(c, bh, hb);
}

static void draw_settings(UiCanvas *c)
{
    Row r[8];
    int bh = body_h();
    r[0] = row("Sound", "32 kHz"); r[1] = row("Notes at once", "64"); r[2] = row("Sound buffer", "2048 (64 ms)");
    r[3] = row_lvl("Brightness", 6, 0); r[4] = row("Load meter", "top right"); r[5] = row("Storage card", "29.7 GB free");
    r[6] = row("Battery", "76%"); r[7] = row("Button test", UI_RIGHT);
    scr_rows(c, r, 8, S.setup_row, 4, 4, 308, bh - 8);
    hints(c, bh, UI_EM UI_UP UI_DOWN UI_EN " row|" UI_EM UI_ARL UI_ARR UI_EN " change");
}

static void draw_media(UiCanvas *c, double t)
{
    int bh = body_h(), y = 2, i, pw = 312;
    Row r[5];
    char st[64];
    double p = S.media.play ? (stepnow(t) % 570) / 570.0 : 0.3;
    snprintf(st, sizeof st, "%s%s", S.media.play ? "Playing" : "Paused", S.media.under ? " " UI_MID " under the band" : "");
    ui_text(c, 4, y, th.hint, C_DIM, st);
    y += ui_lh(th.hint);
    ui_text_fit(c, 4, y, 312, th.big, C_INK, TRACKS[S.media.sel].n);
    y += ui_lh(th.big) + 3;
    ui_fill(c, 4, y, pw, 4, C_TRACK);
    ui_fill(c, 4, y, (int)(pw * p), 4, 0xFF35E6FFu);
    y += 9;
    for (i = 0; i < 5; i++) r[i] = row(TRACKS[i].n, TRACKS[i].len);
    scr_rows(c, r, 5, S.media.sel, 4, y, 308, bh - y - 2);
    hints(c, bh, UI_EM "A" UI_EN " play/pause|" UI_EM UI_ARL UI_ARR UI_EN " 10 s|" UI_EM "X" UI_EN " under the band");
}

void scr_draw(UiCanvas *c, int s, double t)
{
    tick(t);
    ui_fill(c, 0, 0, 320, 240 - scr_top_h(), C_BG);
    if (s == S_PADS && S.pop == 1) { draw_padfx(c); return; }
    switch (s) {
    case S_PADS: draw_pads(c, t); break;
    case S_BAND: draw_band(c, t); break;
    case S_CATCHES: draw_catches(c); break;
    case S_SONG: draw_song(c, t); break;
    case S_COMPOSE: draw_compose(c, t); break;
    case S_DRUMS: draw_drums(c, t); break;
    case S_SETTINGS: draw_settings(c); break;
    case S_MEDIA: draw_media(c, t); break;
    default: break;
    }
}

int scr_anim(int s, double t)
{
    int st = stepnow(t), i, any = 0;
    tick(t);
    switch (s) {
    case S_PADS:
        for (i = 0; i < 16; i++) if (PADS[i].n && PADS[i].s) any = 1;
        return any ? st : st / 4;   /* the bar and beat in the hints change every beat */
    case S_BAND: return S.band.on ? st : -1;
    case S_SONG: return S.song.play ? st / 16 : -1;
    case S_COMPOSE: return (S.comp.play ? st : 0) * 2 + (S.comp.flash >= 0);
    case S_DRUMS: return S.dm.on ? st : -1;
    case S_MEDIA: return S.media.play ? st : -1;
    default: return -1;
    }
}

void scr_draw_popups(UiCanvas *c, int s, double t)
{
    int bh = body_h();
    if (s == S_CATCHES && S.pop == 2) draw_catch_pop(c);
    if (scr_toast_on(t)) {
        int w = ui_text_w(th.body, S.toast) + 12, h = ui_lh(th.body) + 4;
        if (w > 312) w = 312;
        ui_round(c, (320 - w) / 2, bh - h - 5, w, h, 3, C_YEL);
        ui_text_fit(c, (320 - w) / 2 + 6, bh - h - 3, w - 12, th.body, C_BLACK, S.toast);
    }
}

/* ------------------------------------------------------------------ buttons */

static int clamp(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static const char *lname(int l) { return LN[l]; }

static void press_pads(int b, double t)
{
    Pad *p = &PADS[S.sel];
    char m[96];
    if (S.pop == 1) {
        int *k[10] = { &p->vol, NULL, &p->low, &p->mid, &p->high, &p->rev, &p->echo, &p->pan, &p->turn, &p->start };
        if (b == B_UP) S.popsel = (S.popsel + 12) % 13;
        else if (b == B_DOWN) S.popsel = (S.popsel + 1) % 13;
        else if (b == B_LEFT || b == B_RIGHT) {
            int d = b == B_RIGHT ? 1 : -1;
            if (S.popsel == 1) scr_toast("The sound list opens here", t);
            else if (S.popsel == 8 || S.popsel == 9) *k[S.popsel] = (*k[S.popsel] + d + 3) % 3;
            else if (S.popsel >= 2 && S.popsel <= 4) *k[S.popsel] = clamp(*k[S.popsel] + d, -5, 5);
            else if (S.popsel == 7) p->pan = clamp(p->pan + d, -5, 5);
            else if (S.popsel < 10) *k[S.popsel] = clamp(*k[S.popsel] + d, 0, 10);
        } else if (b == B_A) {
            if (S.popsel == 10) { S.pop = 0; S.move = 1; S.move_from = S.sel; }
            else if (S.popsel == 11) scr_toast("Pick the pad to fit it to", t);
            else if (S.popsel == 12) scr_toast("Asks first, then empties it", t);
        }
        else if (b == B_Y) { snprintf(m, sizeof m, "Playing pad %d on its own", S.sel + 1); scr_toast(m, t); }
        else if (b == B_B) S.pop = 0;
        return;
    }
    if (S.move) {   /* moving a pad: the D-pad moves it, A (or R2) puts it down, swapping with the pad there */
        if (b == B_A || b == B_R2) {
            Pad tmp = PADS[S.move_from];
            int from = S.move_from;
            PADS[S.move_from] = PADS[S.sel]; PADS[S.sel] = tmp;
            S.move = 0;
            if (from == S.sel) snprintf(m, sizeof m, "Put back");
            else if (!PADS[from].n) snprintf(m, sizeof m, "Moved to pad %d", S.sel + 1);
            else snprintf(m, sizeof m, "Pads %d and %d swapped", from + 1, S.sel + 1);
            scr_toast(m, t);
            return;
        }
        if (b == B_B) { S.move = 0; S.sel = S.move_from; return; }
        if (b > B_RIGHT) return;
    }
    if (b == B_LEFT) S.sel = S.sel % 4 ? S.sel - 1 : S.sel + 3;
    else if (b == B_RIGHT) S.sel = S.sel % 4 == 3 ? S.sel - 3 : S.sel + 1;
    else if (b == B_UP) S.sel = (S.sel + 12) % 16;
    else if (b == B_DOWN) S.sel = (S.sel + 4) % 16;
    else if (b == B_A) { if (!p->n) scr_toast("Empty: compose something for it", t); else p->s = p->s == 0 ? 1 : p->s == 1 ? 0 : p->s == 2 ? 3 : 2; }
    else if (b == B_Y) { if (p->n) { p->s = p->s == 0 || p->s == 1 ? 2 : 0; scr_toast(p->s == 2 ? "Started straight away" : "Stopped straight away", t); } }
    else if (b == B_X) { if (p->n) { S.pop = 1; S.popsel = 0; } else scr_toast("Nothing on this pad yet", t); }
    else if (b == B_L2) { S.rec = !S.rec; scr_toast(S.rec ? "Recording section D from the next loop" : "Section D saved: 8 bars", t); }
    else if (b == B_START) { int i; for (i = 0; i < 16; i++) if (PADS[i].n && (PADS[i].s == 2 || PADS[i].s == 1)) PADS[i].s = PADS[i].s == 2 ? 3 : 0; scr_toast("Everything stops at the end of the loop", t); }
    else if (b == B_R2) { if (p->n) { S.move = 1; S.move_from = S.sel; } else scr_toast("Nothing to move here", t); }
}

static void press_band(int b, double t)
{
    int n = 4 + L_COUNT, d = b == B_RIGHT ? 1 : -1;
    char m[96];
    if (b == B_UP) S.band.row = (S.band.row + n - 1) % n;
    else if (b == B_DOWN) S.band.row = (S.band.row + 1) % n;
    else if (b == B_LEFT || b == B_RIGHT) {
        if (S.band.row == 0) S.band.style = (S.band.style + d + 8) % 8;
        else if (S.band.row == 1) S.band.key = !S.band.key;
        else if (S.band.row == 2) S.band.tempo = clamp(S.band.tempo + d * 2, 60, 200);
        else if (S.band.row == 3) S.band.feel = clamp(S.band.feel + d, 0, 3);
        else S.band.lvl[S.band.row - 4] = clamp(S.band.lvl[S.band.row - 4] + d, 0, 10);
    } else if (b == B_A && S.band.row >= 4) {
        int l = S.band.row - 4;
        S.band.lay_on[l] = !S.band.lay_on[l];
        snprintf(m, sizeof m, "%s %s", lname(l), S.band.lay_on[l] ? "back in" : "stopped"); scr_toast(m, t);
    } else if (b == B_X && S.band.row >= 4) { snprintf(m, sizeof m, "Listening to %s alone", lname(S.band.row - 4)); scr_toast(m, t); }
    else if (b == B_START) { S.band.on = !S.band.on; scr_toast(S.band.on ? "The band starts" : "The band stops", t); }
    else if (b == B_R2) {
        if (!S.band.on) { scr_toast("Start the band first", t); return; }
        if (g_ncatch < 12) {
            memmove(&CATCHES[1], &CATCHES[0], sizeof CATCHES[0] * (size_t)g_ncatch);
            snprintf(CATCHES[0].n, sizeof CATCHES[0].n, "Catch %d", 13 + g_ncatch - 6);
            CATCHES[0].bars = S.band.catch_len; CATCHES[0].nl = 3; CATCHES[0].stars = 0;
            CATCHES[0].ls[0] = L_DRUMS; CATCHES[0].ls[1] = L_BASS; CATCHES[0].ls[2] = L_PAD;
            CATCHES[0].keep[0] = CATCHES[0].keep[1] = CATCHES[0].keep[2] = 1;
            CATCHES[0].made = ++g_made;
            g_ncatch++;
            S.cat.sel++;   /* the one picked moved down a place */
            sort_catches();
        }
        snprintf(m, sizeof m, "Caught %d bars: on the Catches screen", S.band.catch_len); scr_toast(m, t);
    } else if (b == B_L2) { S.band.catch_len = S.band.catch_len == 16 ? 2 : S.band.catch_len * 2; snprintf(m, sizeof m, "Catches take %d bars", S.band.catch_len); scr_toast(m, t); }
    else if (b == B_Y) { S.band.style = (S.band.style + 3) % 8; snprintf(m, sizeof m, "New sounds: %s", BSTYLES[S.band.style]); scr_toast(m, t); }
}

static void press_catches(int b, double t)
{
    Catch *k = &CATCHES[S.cat.sel];
    char m[96];
    if (S.pop == 2) {
        int n = k->nl + 3;
        if (b == B_UP) S.popsel = (S.popsel + n - 1) % n;
        else if (b == B_DOWN) S.popsel = (S.popsel + 1) % n;
        else if (b == B_B) S.pop = 0;
        else if ((b == B_LEFT || b == B_RIGHT) && S.popsel == k->nl) S.cat.pad = (S.cat.pad + (b == B_RIGHT ? 1 : 15)) % 16;
        else if (b == B_A) {
            if (S.popsel < k->nl) k->keep[S.popsel] = !k->keep[S.popsel];
            else if (S.popsel == k->nl) { snprintf(m, sizeof m, "Saved to pad %d%s", S.cat.pad + 1, PADS[S.cat.pad].n ? " (it asks first)" : ""); scr_toast(m, t); S.pop = 0; }
            else if (S.popsel == k->nl + 1) scr_toast("Opens Compose with its notes", t);
            else scr_toast("Asks first, then deletes it", t);
        }
        return;
    }
    if (b == B_UP) S.cat.sel = (S.cat.sel + g_ncatch - 1) % g_ncatch;
    else if (b == B_DOWN) S.cat.sel = (S.cat.sel + 1) % g_ncatch;
    else if (b == B_A) { S.pop = 2; S.popsel = 0; }
    else if (b == B_Y) { snprintf(m, sizeof m, "Playing %s", k->n); scr_toast(m, t); }
    else if (b == B_X) { k->stars = (k->stars + 1) % 6; sort_catches(); }   /* it moves, and stays picked */
}

static void press_song(int b, double t)
{
    char m[64];
    if (b == B_UP || b == B_DOWN) {
        if (S.song.area == 0 && b == B_DOWN) S.song.area = 1;
        else if (S.song.area == 1 && b == B_UP && S.song.ssel == 0) S.song.area = 0;
        else if (S.song.area == 1) S.song.ssel = clamp(S.song.ssel + (b == B_DOWN ? 1 : -1), 0, 2);
        return;
    }
    if (b == B_START) { S.song.play = !S.song.play; S.song.from = 0; S.song.p0 = stepnow(t); scr_toast(S.song.play ? "The song plays from the top" : "Stopped", t); return; }
    if (S.song.area == 1) { if (b == B_A) { snprintf(m, sizeof m, "Section %c loops", SECT[S.song.ssel].k); scr_toast(m, t); } return; }
    if (b == B_LEFT) S.song.sel = clamp(S.song.sel - 1, 0, S.song.n - 1);
    else if (b == B_RIGHT) S.song.sel = clamp(S.song.sel + 1, 0, S.song.n - 1);
    else if (b == B_X) { char *o = &S.song.order[S.song.sel]; *o = *o == 'A' ? 'B' : *o == 'B' ? 'C' : 'A'; }
    else if (b == B_R2 && S.song.n < 10) { memmove(&S.song.order[S.song.sel + 1], &S.song.order[S.song.sel], (size_t)(S.song.n - S.song.sel)); S.song.n++; S.song.sel++; }
    else if (b == B_L2 && S.song.n > 1) { memmove(&S.song.order[S.song.sel], &S.song.order[S.song.sel + 1], (size_t)(S.song.n - S.song.sel - 1)); S.song.n--; S.song.sel = clamp(S.song.sel, 0, S.song.n - 1); }
    else if (b == B_A) { S.song.play = 1; S.song.from = S.song.sel; S.song.p0 = stepnow(t); snprintf(m, sizeof m, "Playing from block %d", S.song.sel + 1); scr_toast(m, t); }
}

static void press_compose(int b, double t)
{
    int i = b == B_B ? 0 : b == B_Y ? 1 : b == B_X ? 2 : b == B_A ? 3 : -1, k;
    if (i >= 0) {
        if (S.comp.part == 2) {
            for (k = 0; k < S.comp.nd; k++) if (S.comp.drums[k].s == S.comp.cur && S.comp.drums[k].d == i) { S.comp.drums[k] = S.comp.drums[--S.comp.nd]; break; }
            if (S.comp.nd < 64) { S.comp.drums[S.comp.nd].s = S.comp.cur; S.comp.drums[S.comp.nd].d = i; S.comp.nd++; }
            if (S.comp.nh < 128) { S.comp.hist[S.comp.nh].kind = 1; S.comp.hist[S.comp.nh].s = S.comp.cur; S.comp.hist[S.comp.nh].d = i; S.comp.nh++; }
        } else {
            int tones[4];
            comp_tones(S.comp.cur / 16, tones);
            for (k = 0; k < S.comp.nn; k++) if (S.comp.notes[k].s == S.comp.cur) { S.comp.notes[k] = S.comp.notes[--S.comp.nn]; break; }
            if (S.comp.nn < 64) { S.comp.notes[S.comp.nn].s = S.comp.cur; S.comp.notes[S.comp.nn].p = tones[i]; S.comp.notes[S.comp.nn].len = S.comp.len; S.comp.nn++; }
            if (S.comp.nh < 128) { S.comp.hist[S.comp.nh].kind = 0; S.comp.hist[S.comp.nh].s = S.comp.cur; S.comp.nh++; }
        }
        S.comp.cur = (S.comp.cur + S.comp.len) % 64;
        S.comp.flash = i; S.comp.ft = t;
        return;
    }
    if (b == B_LEFT) S.comp.cur = (S.comp.cur + 63) % 64;
    else if (b == B_RIGHT) S.comp.cur = (S.comp.cur + 1) % 64;
    else if (b == B_UP) S.comp.oct = clamp(S.comp.oct + 1, -1, 1);
    else if (b == B_DOWN) S.comp.oct = clamp(S.comp.oct - 1, -1, 1);
    else if (b == B_R2) S.comp.len = S.comp.len == 8 ? 1 : S.comp.len * 2;
    else if (b == B_L2) {
        if (!S.comp.nh) { scr_toast("Nothing to undo", t); return; }
        S.comp.nh--;
        if (S.comp.hist[S.comp.nh].kind == 0) { for (k = 0; k < S.comp.nn; k++) if (S.comp.notes[k].s == S.comp.hist[S.comp.nh].s) { S.comp.notes[k] = S.comp.notes[--S.comp.nn]; break; } }
        else for (k = 0; k < S.comp.nd; k++) if (S.comp.drums[k].s == S.comp.hist[S.comp.nh].s && S.comp.drums[k].d == S.comp.hist[S.comp.nh].d) { S.comp.drums[k] = S.comp.drums[--S.comp.nd]; break; }
        S.comp.cur = S.comp.hist[S.comp.nh].s;
    } else if (b == B_START) { S.comp.play = !S.comp.play; S.comp.p0 = stepnow(t); }
}

static void press_drums(int b, double t)
{
    const char *part = b == B_A ? "Verse A" : b == B_Y ? "Verse B" : b == B_X ? "Fill" : b == B_B ? "Ending" : NULL;
    if (b == B_START) {
        if (!S.dm.on) { S.dm.on = 1; S.dm.part = S.dm.intro ? "Intro" : S.dm.verse; S.dm.next = S.dm.intro ? S.dm.verse : ""; scr_toast("Drums start", t); }
        else S.dm.next = "Ending";
        return;
    }
    if (part) {
        if (!S.dm.on) { scr_toast("Start begins the drums", t); return; }
        if (!strncmp(part, "Verse", 5)) S.dm.verse = part;
        S.dm.next = part;
        return;
    }
    if (b == B_UP) S.dm.row = (S.dm.row + 2) % 3;
    else if (b == B_DOWN) S.dm.row = (S.dm.row + 1) % 3;
    else if (b == B_LEFT || b == B_RIGHT) {
        int d = b == B_RIGHT ? 1 : -1;
        if (S.dm.row == 0) S.dm.style = (S.dm.style + d + 10) % 10;
        else if (S.dm.row == 1) S.dm.kit = (S.dm.kit + d + 5) % 5;
        else S.dm.intro = !S.dm.intro;
    }
}

static void press_settings(int b, double t)
{
    if (b == B_UP) S.setup_row = (S.setup_row + 7) % 8;
    else if (b == B_DOWN) S.setup_row = (S.setup_row + 1) % 8;
    else if (b == B_LEFT || b == B_RIGHT || b == B_A) scr_toast("Changes here", t);
}

static void press_media(int b, double t)
{
    if (b == B_UP) S.media.sel = (S.media.sel + 4) % 5;
    else if (b == B_DOWN) S.media.sel = (S.media.sel + 1) % 5;
    else if (b == B_A) S.media.play = !S.media.play;
    else if (b == B_X) { S.media.under = !S.media.under; scr_toast(S.media.under ? "Plays under the band" : "Plays on its own", t); }
    else if (b == B_LEFT || b == B_RIGHT) scr_toast(b == B_RIGHT ? "Forward 10 s" : "Back 10 s", t);
}

void scr_press(int s, int b, double t)
{
    tick(t);
    switch (s) {
    case S_PADS: press_pads(b, t); break;
    case S_BAND: press_band(b, t); break;
    case S_CATCHES: press_catches(b, t); break;
    case S_SONG: press_song(b, t); break;
    case S_COMPOSE: press_compose(b, t); break;
    case S_DRUMS: press_drums(b, t); break;
    case S_SETTINGS: press_settings(b, t); break;
    case S_MEDIA: press_media(b, t); break;
    default: break;
    }
    scr_ver++;
}

/* the part being composed, for the menu */
int scr_comp_part(void) { return S.comp.part; }
void scr_comp_set_part(int p) { S.comp.part = (p + 3) % 3; scr_ver++; }
const char *scr_part_name(int p) { return PARTS[(p + 3) % 3]; }
