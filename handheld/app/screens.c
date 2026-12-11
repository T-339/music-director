/* screens.c: see screens.h. Pads, Catches, Song and Settings work on your song (app.h); Band, Compose, Drums and
 * Media are the screen test's port of the mock-up (handheld/mockup/index.html), with its made-up music, until their
 * phases come. Layouts follow the text size, so larger text shows fewer rows (the lists scroll) and shorter labels. */
#include "screens.h"
#include "app.h"
#include "media.h"
#include <math.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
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

/* ------------------------------------------------------------------ the mock-up's made-up music (Band, Compose, Drums, Media) */

enum { L_LEAD, L_RISE, L_GUITAR, L_ARP, L_ACOUSTIC, L_PAD, L_BASS, L_DRUMS, L_COUNT };
static const uint32_t LC[L_COUNT] = { 0xFFFF4FA3, 0xFFC58CFF, 0xFFFF8A1F, 0xFF35E6FF, 0xFFE9D29A, 0xFF6F86C9, 0xFF7DD9A8, 0xFFB7BFD9 };
static const char *LN[L_COUNT] = { "Lead", "Rising", "Guitar", "Arp", "Acoustic", "Pad", "Bass", "Drums" };
static const char *TNAME[S_COUNT] = { "PADS", "BAND", "CATCHES", "SONG", "COMPOSE", "DRUMS", "SETTINGS", "MEDIA" };
static const char *TTITLE[S_COUNT] = { "Pads", "Band", "Catches", "Song", "Compose", "Drums", "Settings", "Media" };
const char *scr_title(int s) { return TTITLE[(s + S_COUNT) % S_COUNT]; }
#define BPM 142
#define STEP (60.0 / BPM / 4)
static int stepnow(double t) { return (int)(t / STEP); }
static const char *BTN4[4] = { "B", "Y", "X", "A" };   /* the face buttons, lowest note first */
static const char *DSTYLES[10] = { "Rock", "Hard rock", "Metal", "Synthwave", "Pop", "Four on the floor", "Industrial", "Hip hop", "Funk", "Bossa nova" };
static const char *KITS[5] = { "Gated", "Tight", "Heavy", "Brushes", "Industrial" };
static const char *PARTS[3] = { "Bass", "Lead", "Drums" };

static struct {
    int sel, pop, popsel;        /* pop: 0 none, 1 pad settings, 2 a catch, 3 the button test, 4 record into a section,
                                    5 add a block to the song line, 6 a section's bars, 7 its grid of cells, 8 what to do
                                    with the picked cells, 9 the pads to swap them for, 10 making a pad fit another */
    int sure; double sure_t;     /* a second press needed (1 empty the pad, 2 undo the last take, 10 + row in a popup), as the phone's "Sure? Tap again" */
    int bar;                     /* the bar picked in a section (popup 6) */
    struct { char sec; int bar, row, bar0, row0, sel, padsel, from, nf, ne, nsw, turned; } cg;   /* the grid (7): the cursor,
                                    the first bar and row shown; picked cells with a pad in, empty ones, ones that can be
                                    swapped, and whether those all play turnarounds; from: the bar Start played from */
    MdCell pick[512]; int npick; /* the picked cells, in the order picked (CELLSEL) */
    struct { int pad, ref, len_i; } fit;   /* the fitting sheet (popup 10): the pad, the pad it fits to (-1: not picked) */
    int move, move_from;         /* moving a pad (Terry, 10 December): picked up from move_from, now over sel */
    char toast[160]; double toast_t;
    struct { int inited, row, catch_len, off[8], solo; float mix[8]; unsigned msgs; } band;   /* Band: mix, off and solo by MdLayer */
    struct { int sel; } cat;
    struct { int area, sel, ssel; char loop; } song;   /* loop: the section looping, 0 for the song */
    struct { int part, cur, oct, len, flash; double ft; } comp;   /* Compose: the part, the cursor (a step), octave, note length */
    struct { int on, row, style, kit, intro; const char *part, *next, *verse; } dm;
    struct { int sel, under, scanned, video_was; double osd_t, ended_t; } media;   /* Media: the picked file, under the band */
    int setup_row;
    int last_bar;
    MdPlayerState ps; int have;  /* the player, read once a frame (scr_poll) */
    double heard;                /* the clock's step heard now */
    int btn_held[B_COUNT], btn_seen[B_COUNT];
} S;

/* the composition being written (Compose) */
#define CMAX 512                 /* notes in a composition */
typedef struct { int part, s, m, len; } CNote;   /* part 0 bass, 1 lead, 2 drums (m: the drum button) */
static struct {
    int n; CNote ev[CMAX];
    int nu; struct { int n; CNote ev[CMAX]; } *undo;   /* up to 24 earlier versions */
    int bars, chords, with, mode, win[2], snd[3], saved, with_set;
} CP;

void scr_toast(const char *msg, double t) { snprintf(S.toast, sizeof S.toast, "%s", msg); S.toast_t = t; scr_ver++; }
/* things that throw work away need a second press within 2.5 s (the phone's "Sure? Tap again") */
static int confirmed(int code, double t)
{
    if (S.sure == code && t - S.sure_t <= 2.5) { S.sure = 0; return 1; }
    S.sure = code; S.sure_t = t;
    return 0;
}
int scr_toast_on(double t) { return S.toast[0] && t - S.toast_t < 1.6; }
int scr_popup_open(void) { return S.pop != 0; }
int scr_buttons_test(void) { return S.pop == 3; }
void scr_fit_cancel(void)   /* a fitting being listened to ends without keeping it (the pad gets its own back) */
{
    if (!app.song) return;
    app_lock(); md_song_fit_end(app.song, app.player, 0, 0); app_unlock();
    if (S.pop == 10) { S.pop = 1; S.popsel = 0; scr_ver++; }
}
void scr_close_popup(void)   /* also puts back a pad being moved, and ends a fitting */
{
    if (S.pop == 10) scr_fit_cancel();
    if (S.pop) { S.pop = 0; scr_ver++; }
    S.sure = 0;
    if (S.move) { S.move = 0; S.sel = S.move_from; scr_ver++; }
}
int scr_is_mockup(int s) { return s == S_DRUMS; }

static void real_init(void);
static void no_song(UiCanvas *c, int bh);
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static MdSongInfo g_inf;
void scr_init(void)
{
    memset(&S, 0, sizeof S);
    S.band.catch_len = 4; S.band.solo = -1;
    S.comp.cur = 0; S.comp.len = 2; S.comp.flash = -1;
    CP.bars = 4; CP.with = -1; CP.snd[1] = 5;   /* 4 bars, a plucked lead */
    S.dm.style = 3; S.dm.intro = 1; S.dm.part = "Stopped"; S.dm.next = ""; S.dm.verse = "Verse A";
    S.media.sel = 0; S.media.under = 1; S.media.osd_t = -10;
    S.last_bar = -1;
    real_init();
    scr_ver++;
}

/* stopRecording: the take's bars go into the section. Returns the bars added (0: no pad played, -1: out of memory). */
int scr_rec_finish(char *msg, size_t n)
{
    int r;
    char sec;
    MdPlayerState ps;
    MdTake *k;
    if (!app.player || !app.song) return 0;
    app_lock();
    md_player_state(app.player, &ps);
    if (!ps.recording) { app_unlock(); return 0; }
    sec = ps.rec_section;
    k = md_player_record_take(app.player);   /* quick: the sound waits only for this and the swap below */
    app_unlock();
    r = 0;
    if (k) {
        r = md_take_bars(k);
        if (md_song_take_prepare(app.song, k)) r = -1;   /* the slow part, while the sound goes on */
        app_lock();
        if (r > 0 && md_song_take_commit(app.song, app.player, k)) r = -1;
        md_song_info(app.song, &g_inf);
        md_player_state(app.player, &S.ps);
        app_unlock();
        md_take_free(k);
    }
    if (msg && n) {
        if (r > 0) snprintf(msg, n, "Added %d bar%s to section %c", r, r == 1 ? "" : "s", sec);
        else if (r == 0) snprintf(msg, n, "Nothing recorded: no pads played");
        else snprintf(msg, n, "Couldn't keep the recording (out of memory)");
    }
    app_log("record: %s %c: %d bars", r >= 0 ? "stopped" : "failed", sec, r);
    if (r > 0) { int i; for (i = 0; g_inf.order[i]; i++) if (g_inf.order[i] == sec) { S.song.sel = i; break; } }
    scr_ver++;
    return r;
}

static void media_poll(double t);
/* a sampled sound chosen in Compose is got ready once it has stayed chosen a moment (not each one on the way past) */
static int g_want_code[3];   /* one for each part */
static double g_want_t[3];
static void comp_want(int code, double t) { g_want_code[S.comp.part % 3] = code >= MD_GM ? code : 0; g_want_t[S.comp.part % 3] = t; }
void scr_poll(double t)
{
    media_poll(t);
    { int p; for (p = 0; p < 3; p++) if (g_want_code[p] && t - g_want_t[p] >= 0.6) { app_gm_want(g_want_code[p]); g_want_code[p] = 0; } }
    S.have = 0;
    if (!app.player) return;
    app_lock(); md_player_state(app.player, &S.ps); S.heard = app_heard_step(&S.ps); app_unlock();
    S.have = 1;
    if (app.gm) {   /* Compose's sampled sound says "(loading)" until it's ready */
        static int was = -1;
        int c = CP.snd[S.comp.part % 3], r = c >= MD_GM ? md_gm_ready(c) : 1;
        if (r != was) { was = r; scr_ver++; }
    }
    if (S.ps.recording == 3) {   /* finished by itself (its loops, or the song started): keep it */
        char m[96];
        scr_rec_finish(m, sizeof m);
        scr_toast(m, t);
    }
}

/* what the top bar shows that changes (recording) */
long scr_top_key(void) { return S.have && S.ps.recording ? S.ps.recording * 7919L + S.ps.rec_bars * 31L + S.ps.rec_section : 0; }

/* the mock-up's drum machine changes part each bar (of its own made-up clock) */
static void on_bar(int bar)
{
    (void)bar;
    if (S.dm.on) {
        if (!strcmp(S.dm.part, "Ending")) { S.dm.on = 0; S.dm.part = "Stopped"; S.dm.next = ""; }
        else if (S.dm.next[0]) {
            S.dm.part = S.dm.next;
            S.dm.next = !strcmp(S.dm.part, "Fill") || !strcmp(S.dm.part, "Intro") ? S.dm.verse : "";
            if (!strcmp(S.dm.part, "Ending")) S.dm.next = "";
        }
        scr_ver++;
    }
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
    if (S.have && S.ps.recording) {
        char r[64];
        int rw;
        if (S.ps.recording == 1) snprintf(r, sizeof r, UI_DOT " REC %c " UI_MID " play a pad", S.ps.rec_section);
        else if (S.ps.rec_limit) snprintf(r, sizeof r, UI_DOT " REC %c " UI_MID " bar %d of %d", S.ps.rec_section, S.ps.rec_bars, S.ps.rec_limit);
        else snprintf(r, sizeof r, UI_DOT " REC %c " UI_MID " %d bar%s", S.ps.rec_section, S.ps.rec_bars, S.ps.rec_bars == 1 ? "" : "s");
        rw = ui_text_w(th.hint, r) + 8;
        if (4 + w + 6 + rw > xr) rw = xr - 4 - w - 6;
        ui_round(c, 4 + w + 6, 1, rw, h - 2, 2, C_RED);
        ui_text_fit(c, 4 + w + 10, 2, rw - 8, th.hint, C_BLACK, r);
    } else if (scr_is_mockup(cur)) { if (4 + w + 8 + ui_text_w(th.hint, "mock-up: plays nothing yet") <= xr) ui_text(c, 4 + w + 8, 2, th.hint, 0xFFC58CFFu, "mock-up: plays nothing yet"); }
    else if (4 + w + 8 + ui_text_w(th.hint, "Hold L1: screens") <= xr) ui_text_em(c, 4 + w + 8, 2, th.hint, C_DIM, C_YEL, "Hold " UI_EM "L1" UI_EN ": screens");
}

/* ------------------------------------------------------------------ the mock-up screens */

/* ------------------------------------------------------------------ Band: the composer and band brain (md_band.h) */

static const int LMAP[L_COUNT] = { MD_LAY_LEAD, MD_LAY_RISE, MD_LAY_GUITAR, MD_LAY_ARP, MD_LAY_ACOUSTIC, MD_LAY_PAD, MD_LAY_BASS, MD_LAY_DRUMS };
static const char *GROOVE_NAME[MD_GROOVE_COUNT] = { "Straight", "Laid back", "Pushing", "Swung", "Shuffle" };
static const float GROOVE_SWING[MD_GROOVE_COUNT] = { 0, 0.12f, 0, 0.5f, 0.95f };
enum { BR_ENERGY, BR_GROOVE, BR_HUMAN, BR_FILLS, BR_BRAIN, BR_LAYERS };

/* the levels heard: st.mix, 0 for a part switched off, or every other part when one plays alone (layerLevel) */
static void band_levels(void)
{
    float m[8];
    int k;
    for (k = 0; k < 8; k++) m[k] = S.band.off[k] || (S.band.solo >= 0 && S.band.solo != k) ? 0 : S.band.mix[k];
    md_player_band_levels(app.player, m);
}
static void band_init(void)
{
    MdBandSet bs;
    int k;
    if (S.band.inited || !app.player) return;
    app_lock(); md_band_get(md_player_band_get(app.player), &bs); app_unlock();
    for (k = 0; k < 8; k++) { S.band.mix[k] = bs.mix[k]; S.band.off[k] = 0; }
    S.band.solo = -1; S.band.inited = 1;
}
static const char *energy_name(float e) { return e < 0.3f ? "Calm" : e < 0.55f ? "Build" : e < 0.8f ? "Battle" : "Full assault"; }


/* a sound as Terry sees it on the phone: "gm:40" is "Violin", "gmd:0" "Standard kit" */
static const char *snd_label(const char *k)
{
    const char *n = k && (!strncmp(k, "gm:", 3) || !strncmp(k, "gmd:", 4)) ? md_gm_name(md_gm_code(k)) : NULL;
    return n ? n : k ? k : "";
}
static void draw_band(UiCanvas *c, double t)
{
    static MdBandNote nt[600];
    int bh = body_h(), rollh = 56 - 8 * g_size, lh, r, n = 0, k, nn = 0, on = S.have && S.ps.band_on, infoh = ui_lh(th.hint) + 2;
    Row rw[BR_LAYERS + L_COUNT];
    char v[5][48], info[160], hb[220];
    MdBandSet bs;
    MdBandInfo bi;
    double heard = S.heard, from;
    (void)t;
    if (!app.player) { no_song(c, bh); return; }
    band_init();
    app_lock();
    md_band_get(md_player_band_get(app.player), &bs);
    md_band_info(md_player_band_get(app.player), &bi);
    from = heard - 32;
    if (on) nn = md_band_notes(md_player_band_get(app.player), (int)from - 16, nt, 600);
    app_unlock();
    if (bi.msgs != S.band.msgs) { if (on && bi.msg[0] && S.band.msgs) scr_toast(bi.msg, t); S.band.msgs = bi.msgs; }
    /* the notes of the last two bars, a row for each part */
    lh = (rollh - 4) / L_COUNT;
    ui_fill(c, 0, 0, 320, rollh, 0xFF0B0D13u);
    for (k = 0; k <= 2; k++) { int bx = 4 + (int)((((int)from / 16 + k) * 16 - from) * 312 / 32); if (bx >= 4 && bx < 316) ui_fill(c, bx, 0, 1, rollh, 0xFF1C2030u); }
    for (k = 0; k < nn; k++) {
        const MdBandNote *e = &nt[k];
        double x0 = (e->abs - from) * 312 / 32, w = e->lane == MD_LAY_DRUMS ? 3 : e->d * 312 / 32;
        if (e->abs > heard || e->abs + (e->lane == MD_LAY_DRUMS ? 1 : e->d) < from) continue;
        for (r = 0; r < L_COUNT && LMAP[r] != e->lane; r++) {}
        if (r == L_COUNT) continue;
        if (x0 < 0) { w += x0; x0 = 0; }
        if (x0 + w > 312) w = 312 - x0;
        if (w < 2) w = 2;
        ui_fill(c, 4 + (int)x0, 2 + r * lh, (int)w, lh - 1 > 1 ? lh - 1 : 1,
                S.band.off[e->lane] || (S.band.solo >= 0 && S.band.solo != e->lane) ? ui_mix(lc(r), 0xFF0B0D13u, 25) : lc(r));
    }
    if (!on) ui_text(c, 4, rollh - ui_lh(th.hint) - 1, th.hint, C_DIM, "The band is stopped: Start plays it");
    /* what it is doing */
    if (on) snprintf(info, sizeof info, "%s " UI_MID " %s " UI_MID " lead %s, rising %s %d%%", bi.chord, bi.section, snd_label(bi.lead), snd_label(bi.rise), (int)(bi.rise_level * 100 + 0.5f));
    else snprintf(info, sizeof info, "Lead %s, rising %s " UI_MID " key from your song", snd_label(bi.lead), snd_label(bi.rise));
    ui_text_fit(c, 4, rollh + 1, 312, th.hint, C_HINT, info);
    snprintf(v[0], 48, "%s %d%% " UI_LEFT UI_RIGHT, energy_name(bs.inten), (int)(bs.inten * 100 + 0.5f));
    snprintf(v[1], 48, "%s " UI_LEFT UI_RIGHT, bs.groove >= 0 && bs.groove < MD_GROOVE_COUNT ? GROOVE_NAME[bs.groove] : "Straight");
    snprintf(v[2], 48, "%d%% " UI_LEFT UI_RIGHT, (int)(bs.human * 100 + 0.5f));
    snprintf(v[3], 48, "%d%% " UI_LEFT UI_RIGHT, (int)(bs.fills * 100 + 0.5f));
    snprintf(v[4], 48, "%s", bs.brain ? "On" : "Off (robot band)");
    rw[n++] = row("Energy", v[0]); rw[n++] = row("Groove", v[1]); rw[n++] = row("Human feel", v[2]); rw[n++] = row("Fills", v[3]); rw[n++] = row("Band brain", v[4]);
    for (r = 0; r < L_COUNT; r++) {
        int l = LMAP[r];
        rw[n] = row_lvl(LN[r], (int)(S.band.mix[l] * 10 + 0.5f), lc(r));
        rw[n].dot = S.band.off[l] || (S.band.solo >= 0 && S.band.solo != l) ? 2 : 1;
        if (S.band.solo == l) rw[n].sub = "alone";
        else if (S.band.off[l]) rw[n].sub = "off";
        else if (on && !(bi.layers & (1u << l))) rw[n].sub = "resting";
        n++;
    }
    scr_rows(c, rw, n, S.band.row, 4, rollh + infoh + 2, 308, bh - rollh - infoh - 4);
    snprintf(hb, sizeof hb, UI_EM "Start" UI_EN " %s|" UI_EM "R2" UI_EN " catch %d bars|" UI_EM "L2" UI_EN " length|" UI_EM "Y" UI_EN " next energy|" UI_EM "A" UI_EN " part on/off|" UI_EM "X" UI_EN " alone",
             on ? "stop" : "start", S.band.catch_len);
    hints(c, bh, hb);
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

static void mtime(double sec, char *o, size_t n) { int x = sec > 0 ? (int)sec : 0; if (x >= 3600) snprintf(o, n, "%d:%02d:%02d", x / 3600, x / 60 % 60, x % 60); else snprintf(o, n, "%d:%02d", x / 60, x % 60); }

static void media_rescan(void)
{
    media_scan(app_home());
    S.media.scanned = 1;
    if (S.media.sel >= media_count()) S.media.sel = 0;
}

/* the Media screen (Phase 4): the storage card's music and videos */
static void draw_media(UiCanvas *c, double t)
{
    int bh = body_h(), y = 2, i, n, pw = 312, tw;
    MediaState ms;
    const MediaItem *cur;
    char st[160], tm[48], a[16], b[16];
    Row *r;
    (void)t;
    if (!S.media.scanned) media_rescan();
    media_state(&ms);
    n = media_count();
    cur = ms.on ? media_item(ms.index) : NULL;
    if (ms.error) snprintf(st, sizeof st, "Couldn't play it: %s", ms.msg);
    else if (cur) snprintf(st, sizeof st, "%s%s " UI_MID " volume %d%%%s", ms.seeking ? "Finding the place" : ms.paused ? "Paused" : "Playing",
                           S.media.under ? " " UI_MID " under the band" : "", (int)(media_volume() * 100 + 0.5), ms.cpu > 0.005 ? "" : "");
    else snprintf(st, sizeof st, "%d file%s " UI_MID " %s", n, n == 1 ? "" : "s", media_where());
    ui_text_fit(c, 4, y, 312, th.hint, ms.error ? 0xFFFF6B6Bu : C_DIM, st);
    y += ui_lh(th.hint);
    ui_text_fit(c, 4, y, 312, th.big, cur ? C_INK : C_DIM, cur ? cur->name : "Nothing playing");
    y += ui_lh(th.big) + 3;
    mtime(ms.pos, a, sizeof a);
    if (!cur) tm[0] = 0;
    else if (ms.len > 0) { mtime(ms.len, b, sizeof b); snprintf(tm, sizeof tm, "%s / %s", a, b); } else snprintf(tm, sizeof tm, "%s", a);
    tw = tm[0] ? ui_text_w(th.hint, tm) + 6 : 0;
    ui_fill(c, 4, y + 2, pw - tw, 4, C_TRACK);
    if (cur && ms.len > 0) ui_fill(c, 4, y + 2, (int)((pw - tw) * (ms.pos / ms.len > 1 ? 1 : ms.pos / ms.len)), 4, 0xFF35E6FFu);
    if (tm[0]) ui_text(c, 4 + pw - tw + 6, y + 4 - ui_lh(th.hint) / 2, th.hint, C_DIM, tm);
    y += 10;
    if (!n) {
        ui_wrap(c, 8, y + 4, 304, 6, th.body, C_DIM, "No music or videos found. Put MP3, FLAC, WAV or Ogg files on the storage card (in any folder), "
                "and videos made on the PC with to_handheld_video (MPEG-1 .mpg files). R1 looks again.");
        hints(c, bh, UI_EM "R1" UI_EN " look again|" UI_EM "L1" UI_EN " screens");
        return;
    }
    if (!(r = (Row *)calloc((size_t)n, sizeof *r))) return;
    for (i = 0; i < n; i++) {
        const MediaItem *it = media_item(i);
        r[i] = row(it->name, it->video ? "video" : it->folder[0] ? it->folder : NULL);
        if (ms.on && ms.index == i) r[i].dot = 1, r[i].col = 0xFF35E6FFu;
    }
    scr_rows(c, r, n, S.media.sel, 4, y, 308, bh - y - 2);
    free(r);
    hints(c, bh, ms.on && ms.index == S.media.sel ? UI_EM "A" UI_EN " pause|" UI_EM "Y" UI_EN " stop|" UI_EM UI_ARL UI_ARR UI_EN " 10 s|" UI_EM "L2 R2" UI_EN " volume|" UI_EM "X" UI_EN " under the band"
                                                  : UI_EM "A" UI_EN " play|" UI_EM "Y" UI_EN " stop|" UI_EM "L2 R2" UI_EN " volume|" UI_EM "X" UI_EN " under the band|" UI_EM "R1" UI_EN " look again");
}

/* a video takes the whole screen; its bar shows for a moment after a button, and while paused */
int scr_video_on(void) { MediaState ms; media_state(&ms); return ms.on && ms.video; }
long scr_video_osd_key(double t)
{
    MediaState ms;
    media_state(&ms);
    if (!ms.paused && !ms.seeking && t - S.media.osd_t > 2.5 && !scr_toast_on(t)) return -1;
    return (long)ms.pos * 4 + ms.paused * 2 + ms.seeking + (long)(media_volume() * 20) * 100000L;
}
void scr_draw_video_osd(UiCanvas *c, double t)
{
    MediaState ms;
    const MediaItem *it;
    char a[16], b[16], tm[64];
    int h = ui_lh(th.body) + ui_lh(th.hint) + 12, y = 240 - h, w;
    (void)t;
    media_state(&ms);
    it = media_item(ms.index);
    ui_fill(c, 0, y, 320, h, 0xE0101420u);
    ui_text_fit(c, 6, y + 3, 230, th.body, C_INK, it ? it->name : "");
    mtime(ms.pos, a, sizeof a); mtime(ms.len, b, sizeof b);
    snprintf(tm, sizeof tm, "%s%s / %s", ms.paused ? "Paused  " : ms.seeking ? "Finding  " : "", a, b);
    w = ui_text_w(th.hint, tm);
    ui_text(c, 320 - 6 - w, y + 3 + (ui_lh(th.body) - ui_lh(th.hint)) / 2, th.hint, C_DIM, tm);
    ui_fill(c, 6, y + ui_lh(th.body) + 5, 320 - 12, 3, C_TRACK);
    if (ms.len > 0) ui_fill(c, 6, y + ui_lh(th.body) + 5, (int)((320 - 12) * (ms.pos / ms.len > 1 ? 1 : ms.pos / ms.len)), 3, 0xFF35E6FFu);
    ui_text_fit(c, 6, y + ui_lh(th.body) + 9, 320 - 12, th.hint, C_DIM, UI_EM "A" UI_EN " pause   " UI_EM UI_ARL UI_ARR UI_EN " 10 s   " UI_EM "L2 R2" UI_EN " volume   " UI_EM "B" UI_EN " stop");
}

/* leaving the Media screen: a track not "under the band" waits there */
void scr_media_leaving(void)
{
    MediaState ms;
    media_state(&ms);
    if (ms.on && !ms.video && !S.media.under && !ms.paused) media_pause(1);
}

/* once a frame: a track that ended goes on to the next music file; a video that ended goes back to the list */
static void media_poll(double t)
{
    MediaState ms;
    int i, n = media_count();
    media_state(&ms);
    if (S.media.video_was && !ms.video) S.media.osd_t = -10;
    S.media.video_was = ms.on && ms.video;
    if (!ms.on || !ms.ended || t - S.media.ended_t < 0.5) return;
    S.media.ended_t = t;
    if (ms.video) { media_stop(); return; }
    for (i = ms.index + 1; i < n; i++) if (!media_item(i)->video) { media_play(i); return; }
    media_stop();
}

/* ------------------------------------------------------------------ buttons on the mock-up screens */

static int clamp(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

static void press_band(int b, double t)
{
    static const float PRESET[4] = { 0.2f, 0.45f, 0.72f, 0.95f };   /* Calm, Build, Battle, Full assault (the phone's buttons) */
    int n = BR_LAYERS + L_COUNT, d = b == B_RIGHT ? 1 : -1, row = S.band.row, k;
    char m[128];
    MdBand *B;
    MdBandSet bs;
    if (!app.player) return;
    band_init();
    B = md_player_band_get(app.player);
    if (b == B_UP) { S.band.row = (row + n - 1) % n; return; }
    if (b == B_DOWN) { S.band.row = (row + 1) % n; return; }
    app_lock(); md_band_get(B, &bs); app_unlock();
    if (b == B_LEFT || b == B_RIGHT) {
        if (row == BR_ENERGY) bs.inten = clampf(roundf(bs.inten * 20 + d) / 20, 0, 1);
        else if (row == BR_GROOVE) { bs.groove = ((bs.groove < 0 ? 0 : bs.groove) + d + MD_GROOVE_COUNT) % MD_GROOVE_COUNT; bs.swing = GROOVE_SWING[bs.groove]; }
        else if (row == BR_HUMAN) bs.human = clampf(roundf(bs.human * 20 + d) / 20, 0, 1);
        else if (row == BR_FILLS) bs.fills = clampf(roundf(bs.fills * 20 + d) / 20, 0, 1);
        else if (row == BR_BRAIN) bs.brain = !bs.brain;
        else { int l = LMAP[row - BR_LAYERS]; S.band.mix[l] = clampf(roundf(S.band.mix[l] * 20 + d) / 20, 0, 1); bs.mix[l] = S.band.mix[l]; }
        app_lock(); md_band_set(B, &bs); band_levels(); app_unlock();
        return;
    }
    if (b == B_A && row == BR_BRAIN) {
        bs.brain = !bs.brain;
        app_lock(); md_band_set(B, &bs); app_unlock();
        scr_toast(bs.brain ? "Band brain on: feel, phrasing and a conductor" : "Band brain off: the old robot band, for comparing", t);
    } else if (b == B_A && row >= BR_LAYERS) {
        int l = LMAP[row - BR_LAYERS];
        S.band.off[l] = !S.band.off[l];
        app_lock(); band_levels(); app_unlock();
        snprintf(m, sizeof m, "%s %s", LN[row - BR_LAYERS], S.band.off[l] ? "off" : "back in"); scr_toast(m, t);
    } else if (b == B_X && row >= BR_LAYERS) {
        int l = LMAP[row - BR_LAYERS];
        S.band.solo = S.band.solo == l ? -1 : l;
        app_lock(); band_levels(); app_unlock();
        if (S.band.solo >= 0) snprintf(m, sizeof m, "%s alone (X again: everything)", LN[row - BR_LAYERS]); else snprintf(m, sizeof m, "Everything back in");
        scr_toast(m, t);
    } else if (b == B_Y) {
        for (k = 0; k < 4 && PRESET[k] <= bs.inten + 0.01f; k++) {}
        bs.inten = PRESET[k % 4];
        app_lock(); md_band_set(B, &bs); app_unlock();
        snprintf(m, sizeof m, "Energy: %s (%d%%)", energy_name(bs.inten), (int)(bs.inten * 100 + 0.5f)); scr_toast(m, t);
    } else if (b == B_START) {
        int was;
        app_lock(); was = md_player_band_on(app.player); md_player_band(app.player, !was); band_levels(); app_unlock();
        scr_toast(was ? "The band stops" : "The band starts", t);
        app_log("band: %s (energy %.2f)", was ? "stopped" : "started", bs.inten);
    } else if (b == B_R2) {
        char name[40], err[96];
        int pad = -1, ci;
        time_t now = time(NULL);
        struct tm *tm = localtime(&now);
        if (!(S.have && S.ps.band_on)) { scr_toast("Start the band first", t); return; }
        if (tm) strftime(name, sizeof name, "Catch %H:%M:%S", tm); else snprintf(name, sizeof name, "Catch");
        app_lock();
        md_song_set_clock(app.song, app_clock());
        ci = md_player_band_catch(app.player, app.song, S.band.catch_len, name, &pad, err, sizeof err);
        md_song_info(app.song, &g_inf);
        app_unlock();
        if (ci < 0) { scr_toast(err, t); return; }
        real_init();
        if (pad >= 0) snprintf(m, sizeof m, "Caught the last %d bars, on pad %d", S.band.catch_len, pad + 1);
        else snprintf(m, sizeof m, "Caught the last %d bars: in Catches (no free pad)", S.band.catch_len);
        scr_toast(m, t);
        if (pad >= 0) app_log("band: caught %d bars as %s, on pad %d", S.band.catch_len, name, pad + 1);
        else app_log("band: caught %d bars as %s, in Catches (no free pad)", S.band.catch_len, name);
    } else if (b == B_L2) {
        S.band.catch_len = S.band.catch_len >= 16 ? 1 : S.band.catch_len * 2;
        snprintf(m, sizeof m, "Catches take the last %d bar%s", S.band.catch_len, S.band.catch_len == 1 ? "" : "s"); scr_toast(m, t);
    }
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

static void press_media(int b, double t)
{
    MediaState ms;
    int n = media_count();
    char m[96];
    media_state(&ms);
    if (ms.on && ms.video) {   /* the video's own buttons */
        S.media.osd_t = t;
        if (b == B_B || b == B_Y) { media_stop(); return; }
        if (b == B_A || b == B_START) { media_pause(!ms.paused); return; }
        if (b == B_LEFT || b == B_RIGHT) { media_seek(b == B_RIGHT ? 10 : -10); return; }
        if (b == B_L2 || b == B_R2) { media_set_volume(media_volume() + (b == B_R2 ? 0.1f : -0.1f)); return; }
        return;
    }
    if (b == B_R1) { media_rescan(); snprintf(m, sizeof m, "%d file%s found", media_count(), media_count() == 1 ? "" : "s"); scr_toast(m, t); return; }
    if (b == B_X) { S.media.under = !S.media.under; scr_toast(S.media.under ? "Plays on under the pads and the song" : "Plays only on this screen", t); return; }
    if (b == B_L2 || b == B_R2) {
        media_set_volume(media_volume() + (b == B_R2 ? 0.1f : -0.1f));
        snprintf(m, sizeof m, "Volume %d%%", (int)(media_volume() * 100 + 0.5)); scr_toast(m, t);
        return;
    }
    if (b == B_Y) { if (ms.on) media_stop(); return; }
    if (ms.on && (b == B_LEFT || b == B_RIGHT)) { media_seek(b == B_RIGHT ? 10 : -10); return; }
    if (!n) return;
    if (b == B_UP) S.media.sel = (S.media.sel + n - 1) % n;
    else if (b == B_DOWN) S.media.sel = (S.media.sel + 1) % n;
    else if (b == B_A || b == B_START) {
        if (ms.on && ms.index == S.media.sel && !ms.error) media_pause(!ms.paused);
        else { media_play(S.media.sel); S.media.osd_t = t; }
    }
}

/* ================================================================== your song: Pads, Catches, Song, Settings */

/* layers in md-core's order (MdLayer): drums, bass, pad, arp, guitar, lead, rise, acoustic */
static const uint32_t LAYC[8] = { 0xFFB7BFD9, 0xFF7DD9A8, 0xFF6F86C9, 0xFF35E6FF, 0xFFFF8A1F, 0xFFFF4FA3, 0xFFC58CFF, 0xFFE9D29A };
static const char *LAYN[8] = { "Drums", "Bass", "Pad", "Arp", "Guitar", "Lead", "Rising", "Acoustic" };

static int g_nc;               /* catches on the shelf */
static int *g_ord;             /* the shelf's catches as shown: starred first */
static char (*g_name)[48];     /* each catch's name in the letters the fonts have */

/* a name from the phone in the fonts' letters (ASCII and a few symbols) */
static void plain(const char *in, char *out, size_t n)
{
    const unsigned char *u = (const unsigned char *)in;
    size_t o = 0;
    while (*u && o + 2 < n) {
        if (*u < 0x80) { out[o++] = *u >= 0x20 ? (char)*u : ' '; u++; continue; }
        if (u[0] == 0xE2 && u[1] == 0x80 && u[2]) {   /* general punctuation */
            unsigned char k = u[2];
            out[o++] = k == 0xA6 ? UI_ELL[0] : k == 0x98 || k == 0x99 ? '\'' : k == 0x9C || k == 0x9D ? '"' : k == 0x93 || k == 0x94 ? '-' : '?';
            u += 3; continue;
        }
        out[o++] = '?';
        u++;
        while ((*u & 0xC0) == 0x80) u++;   /* the rest of that letter */
    }
    out[o] = 0;
}

/* Starred first, most stars first; otherwise the shelf's own order (newest first), as on the phone. The one picked
   stays picked. */
static void sort_catches(void)
{
    int i, j, keep = S.cat.sel < g_nc ? g_ord[S.cat.sel] : -1;
    MdCatchInfo a, b;
    for (i = 0; i < g_nc; i++) g_ord[i] = i;
    for (i = 1; i < g_nc; i++) {   /* the shelf's order: catches made here first */
        int k = g_ord[i];
        md_song_catch(app.song, k, &a);
        for (j = i - 1; j >= 0; j--) { md_song_catch(app.song, g_ord[j], &b); if (b.order <= a.order) break; g_ord[j + 1] = g_ord[j]; }
        g_ord[j + 1] = k;
    }
    for (i = 1; i < g_nc; i++) {
        int k = g_ord[i];
        md_song_catch(app.song, k, &a);
        for (j = i - 1; j >= 0; j--) { md_song_catch(app.song, g_ord[j], &b); if (b.stars >= a.stars) break; g_ord[j + 1] = g_ord[j]; }
        g_ord[j + 1] = k;
    }
    for (i = 0; i < g_nc; i++) if (g_ord[i] == keep) S.cat.sel = i;
}

static void real_init(void)
{
    int i;
    MdCatchInfo ci;
    free(g_ord); free(g_name); g_ord = NULL; g_name = NULL; g_nc = 0;
    if (!app.song) return;
    md_song_info(app.song, &g_inf);
    g_nc = md_song_catches(app.song);
    g_ord = (int *)calloc((size_t)(g_nc ? g_nc : 1), sizeof(int));
    g_name = (char (*)[48])calloc((size_t)(g_nc ? g_nc : 1), sizeof *g_name);
    if (!g_ord || !g_name) { g_nc = 0; return; }
    for (i = 0; i < g_nc; i++) { md_song_catch(app.song, i, &ci); plain(ci.name, g_name[i], sizeof g_name[i]); }
    sort_catches();
    if (!CP.with_set) {   /* Compose starts with the song's bass sound and drum kit */
        MdSettings set;
        md_song_settings(app.song, &set);
        if ((int)set.bass_inst < MD_GM) CP.snd[0] = (int)set.bass_inst % 5;
        else if (app.gm && (int)set.bass_inst < MD_GM + 128) CP.snd[0] = (int)set.bass_inst;
        if ((int)set.kit < MD_GM) CP.snd[2] = (int)set.kit % 5;
        else if (app.gm && (int)set.kit >= MD_GMD && (int)set.kit < MD_GMD + 128) CP.snd[2] = (int)set.kit;
        CP.with_set = 1;
    }
}

static void no_song(UiCanvas *c, int bh)
{
    ui_text(c, 8, 8, th.title, C_INK, "No song yet");
    ui_wrap(c, 8, 10 + ui_lh(th.title), 304, 6, th.body, C_DIM,
            "Save a backup on your phone (Song tab, Save a backup file) and copy the .json file to the handheld's home folder. "
            "The newest one there is loaded when the app starts.");
    hints(c, bh, UI_EM "L1" UI_EN " screens");
}

/* the catch on a pad, its colour (the layer it plays, or its first kept layer) and its loop in bars */
static int pad_catch(int pad, MdPadInfo *pi, MdCatchInfo *ci, uint32_t *col)
{
    int k;
    if (!md_song_pad(app.song, pad, pi) || !md_song_catch(app.song, pi->catch_index, ci)) return 0;
    *col = 0xFF8C93A6u;
    if (pi->lane >= 0 && pi->lane < 8) *col = LAYC[pi->lane];
    else for (k = 0; k < 8; k++) if ((ci->keep ? ci->keep : ci->layers) >> k & 1) { *col = LAYC[k]; break; }
    return 1;
}
static const char *pad_lane(const MdPadInfo *pi, const MdCatchInfo *ci, char *buf, size_t n)
{
    int k, cnt = 0;
    if (pi->lane >= 0 && pi->lane < 8) return LAYN[pi->lane];
    for (k = 0; k < 8; k++) if ((ci->keep ? ci->keep : ci->layers) >> k & 1) cnt++;
    if (cnt == 1) { for (k = 0; k < 8; k++) if ((ci->keep ? ci->keep : ci->layers) >> k & 1) return LAYN[k]; }
    snprintf(buf, n, "%d layers", cnt);
    return buf;
}
static void bars_text(int steps, char *buf, size_t n) { if (steps % 16) snprintf(buf, n, "%.1f bars", steps / 16.0); else snprintf(buf, n, "%d bar%s", steps / 16, steps == 16 ? "" : "s"); }

static void draw_pads(UiCanvas *c)
{
    int bh = body_h(), W = 76, H = (bh - 6 - 6) / 4, k, running = S.have && S.ps.running;
    double hs = S.heard;
    char hb[200];
    if (!app.song) { no_song(c, bh); return; }
    for (k = 0; k < 16; k++) {
        /* while a pad is being moved it's drawn last, lifted, over the place it would go; the pad there is shown
           where it would end up (they swap) */
        int i = S.move ? (k < 15 ? k + (k >= S.sel) : S.sel) : k;
        int lifted = S.move && i == S.sel;
        int src = !S.move ? i : i == S.sel ? S.move_from : i == S.move_from ? S.sel : i;
        int x = 4 + (i % 4) * (W + 2) - 3 * lifted, y = 3 + (i / 4) * (H + 2) - 3 * lifted, sel = i == S.sel;
        char num[12];
        MdPadInfo pi;
        MdCatchInfo ci;
        uint32_t col;
        if (lifted) ui_fill(c, x + 5, y + 5, W, H, 0xCC000000u);
        snprintf(num, sizeof num, "%d", i + 1);
        if (!pad_catch(src, &pi, &ci, &col)) {
            ui_dashed(c, x, y, W, H, 0xFF394058u);
            ui_text_right(c, x + W - 4, y + 2, th.hint, 0xFF5D6479u, num);
            ui_text(c, x + 6, y + 2, th.body, 0xFF5D6479u, "Empty");
        } else {
            int playing = S.have && (S.ps.pads_playing >> src & 1), queued = S.have && (S.ps.pads_queued >> src & 1);
            int nw = ui_text_w(th.hint, num), lines;
            char st2[48], lb[24];
            const char *nm = g_name[pi.catch_index];
            /* what it plays first (Terry's catches are mostly named by the time they were caught), then its name if
               there's room, then its loop or when it comes in */
            ui_round(c, x, y, W, H, 3, playing ? ui_mix(col, C_TILE, 38) : C_TILE);
            ui_fill(c, x, y, 3, H, col);
            ui_text_right(c, x + W - 4, y + 2, th.hint, C_DIM, num);
            ui_text_fit(c, x + 6, y + 2, W - 10 - nw - 2, th.body, C_INK, pad_lane(&pi, &ci, lb, sizeof lb));
            if (!strncmp(nm, "Catch ", 6)) nm += 6;
            lines = (H - 4 - ui_lh(th.body) - ui_lh(th.hint)) / ui_lh(th.hint);
            if (lines > 0) ui_wrap(c, x + 6, y + 2 + ui_lh(th.body), W - 9, lines, th.hint, C_DIM, nm);
            if (queued) {
                int left = (int)ceil((S.ps.pad_at[src] - hs) / 16.0 - 1e-6);
                snprintf(st2, sizeof st2, "%s in %d", playing ? "stops" : "starts", left < 1 ? 1 : left);
            } else bars_text(ci.loop_len, st2, sizeof st2);
            ui_text_fit(c, x + 6, y + H - ui_lh(th.hint) - 2, W - 9, th.hint, queued ? C_YEL : C_DIM, st2);
            if (playing && hs >= S.ps.pad_start[src] && ci.loop_len > 0)   /* (inside the yellow frame when chosen) */
                ui_fill(c, x + 2 * sel, y + H - 3 - 2 * sel, (int)((W - 4 * sel) * fmod(hs - S.ps.pad_start[src], ci.loop_len) / ci.loop_len), 3, col);
        }
        if (sel) ui_frame(c, x, y, W, H, lifted ? 3 : 2, C_YEL);
    }
    if (S.move) {
        snprintf(hb, sizeof hb, UI_EM "D-pad" UI_EN " move|" UI_EM "A" UI_EN " put it here|" UI_EM "B" UI_EN " put it back|Pad %d " UI_ARR " %d", S.move_from + 1, S.sel + 1);
        hints(c, bh, hb);
        return;
    }
    {
        char where[48];
        if (running) snprintf(where, sizeof where, "bar %d.%d " UI_MID " %.0f bpm", (int)floor(hs / 16) + 1, (int)floor(hs / 4) % 4 + 1, app.bpm);
        else snprintf(where, sizeof where, "%.0f bpm", app.bpm);
        if (S.pop == 4) snprintf(hb, sizeof hb, UI_EM "A" UI_EN " record|" UI_EM UI_ARL UI_ARR UI_EN " length|" UI_EM "B" UI_EN " close");
        else if (S.have && S.ps.recording) snprintf(hb, sizeof hb, UI_EM "L2" UI_EN " stop recording|" UI_EM "A" UI_EN " start/stop|" UI_EM "Y" UI_EN " now|" UI_EM "Start" UI_EN " stop all|%s", where);
        else snprintf(hb, sizeof hb, UI_EM "A" UI_EN " start/stop|" UI_EM "Y" UI_EN " now|" UI_EM "X" UI_EN " settings|" UI_EM "L2" UI_EN " record|" UI_EM "R2" UI_EN " move|" UI_EM "Start" UI_EN " stop all|%s", where);
    }
    hints(c, bh, hb);
}

/* the pad settings, in the phone's units and steps (the pad sheet in js/09-pads.js) */
enum { PF_VOL, PF_LOW, PF_MID, PF_HIGH, PF_TONE, PF_REVERB, PF_ECHO, PF_PAN, PF_TURN, PF_FIT, PF_ORIG, PF_MOVE, PF_RESET, PF_EMPTY, PF_COUNT };
static float *pf_field(MdPadFx *f, int r)
{
    switch (r) {
    case PF_VOL: return &f->vol; case PF_LOW: return &f->low; case PF_MID: return &f->mid; case PF_HIGH: return &f->high;
    case PF_TONE: return &f->tone; case PF_REVERB: return &f->reverb; case PF_ECHO: return &f->delay; case PF_PAN: return &f->pan;
    default: return NULL;
    }
}
static void pf_value(const MdPadFx *f, int r, char *v, size_t n)
{
    float x = r <= PF_PAN ? *pf_field((MdPadFx *)f, r) : 0;
    switch (r) {
    case PF_VOL: case PF_REVERB: case PF_ECHO: snprintf(v, n, "%d%%", (int)floorf(x * 100 + 0.5f)); break;
    case PF_LOW: case PF_MID: case PF_HIGH: snprintf(v, n, "%s%g dB", x > 0 ? "+" : "", x); break;
    case PF_TONE: if (x >= 0.99f) snprintf(v, n, "open"); else snprintf(v, n, "%d Hz", (int)(180.0 * pow(2.0, x * 6.8) + 0.5)); break;
    case PF_PAN: if (fabsf(x) < 0.03f) snprintf(v, n, "centre"); else snprintf(v, n, "%s %d%%", x < 0 ? "left" : "right", (int)floorf(fabsf(x) * 100 + 0.5f)); break;
    default: v[0] = 0;
    }
}

static void draw_padfx(UiCanvas *c)
{
    static const char *LAB[PF_COUNT] = { "Volume", "Bass (low EQ)", "Middle (mid EQ)", "Treble (high EQ)", "Tone", "Reverb", "Echo", "Pan",
                                         "Turnaround", "Make it fit another pad", "Put the original back", "Move this pad", "Put the sound back to normal",
                                         "Empty this pad" };
    static const char *TURN[3] = { "off " UI_LEFT UI_RIGHT, "when it ends " UI_LEFT UI_RIGHT, "every loop " UI_LEFT UI_RIGHT };
    Row r[PF_COUNT];
    char v[PF_COUNT][32], ttl[80];
    int bh = body_h(), i;
    MdPadInfo pi;
    md_song_pad(app.song, S.sel, &pi);
    for (i = 0; i < PF_COUNT; i++) {
        v[i][0] = 0;
        if (i <= PF_PAN) { pf_value(&pi.fx, i, v[i], sizeof v[i] - 8); strcat(v[i], " " UI_LEFT UI_RIGHT); }
        r[i] = row(LAB[i], v[i][0] ? v[i] : NULL);
    }
    r[PF_TURN].v = TURN[pi.turn % 3];
    r[PF_FIT].v = UI_ELL;
    if (md_song_fitted_from(app.song, S.sel) < 0) r[PF_ORIG].sub = "(not a fitted catch)";
    if (S.sure == 1) r[PF_EMPTY].l = "Sure? Press A again";
    snprintf(ttl, sizeof ttl, "Pad %d " UI_MID " %s", S.sel + 1, pi.catch_index >= 0 ? g_name[pi.catch_index] : "");
    scr_box(c, 6, 4, 308, bh - 8, ttl);
    scr_rows(c, r, PF_COUNT, S.popsel, 11, 4 + scr_box_title_h(), 294, bh - 8 - scr_box_title_h() - 4);
    hints(c, bh, UI_EM UI_UP UI_DOWN UI_EN " row|" UI_EM UI_ARL UI_ARR UI_EN " change|" UI_EM "Y" UI_EN " start/stop now|" UI_EM "B" UI_EN " close");
}

/* ------------------------------------------------------------------ making a pad fit another (the fitting sheet, js/21-fit.js) */

static const char *const SHARPS[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };   /* as the phone names keys and chords */
enum { FR_TO, FR_LEN, FR_NOTES, FR_OCT, FR_TONE, FR_INST, FR_PLAY, FR_HEAR, FR_KEEP, FR_FREE, FR_CANCEL };
static void len_label(int steps, char *b, size_t n) { if (steps % 16) snprintf(b, n, "%d beats", steps / 4); else snprintf(b, n, "%d bar%s", steps / 16, steps > 16 ? "s" : ""); }
/* the length choices the phone offers, as (len, win) pairs; 0 if the lengths line up already */
static int fit_lens(const MdFitInfo *fi, int *len, int *win)
{
    int N = fi->src_len, L = fi->ref_len, n = 0, w, k;
    if (N == L || !L || !N) return 0;
    if (N > L) {
        len[n] = MD_FIT_FOLD; win[n++] = 0;
        k = N / L < 4 ? N / L : 4;
        for (w = 0; w < k; w++) { len[n] = MD_FIT_WIN; win[n++] = w; }
        len[n] = MD_FIT_LEAVE; win[n++] = 0;
    } else if (L % N) { len[n] = MD_FIT_REPEAT; win[n++] = 0; len[n] = MD_FIT_LEAVE; win[n++] = 0; }
    return n;
}
static void fit_len_text(const MdFitInfo *fi, int len, int win, char *b, size_t n)
{
    char a[24], c[24];
    int L = fi->ref_len, x = win * L;
    len_label(L, a, sizeof a); len_label(fi->src_len, c, sizeof c);
    if (len == MD_FIT_FOLD) snprintf(b, n, "Fold into %s", a);
    else if (len == MD_FIT_REPEAT) snprintf(b, n, "Make it %s (repeat, trim)", a);
    else if (len == MD_FIT_WIN) { if (L % 16) snprintf(b, n, "Use beats %d-%d", x / 4 + 1, (x + L) / 4); else snprintf(b, n, "Use bars %d-%d", x / 16 + 1, (x + L) / 16); }
    else snprintf(b, n, "Leave it %s", c);
}
static int fit_rows(const MdFitInfo *fi, int *ids)
{
    int n = 0;
    ids[n++] = FR_TO;
    if (fi->on) {
        ids[n++] = FR_LEN;
        if (fi->melodic) { ids[n++] = FR_NOTES; ids[n++] = FR_OCT; }
        ids[n++] = FR_TONE;
        if (fi->insts[0]) ids[n++] = FR_INST;
        ids[n++] = FR_PLAY; ids[n++] = FR_HEAR; ids[n++] = FR_KEEP; ids[n++] = FR_FREE;
    }
    ids[n++] = FR_CANCEL;
    return n;
}
/* the other pads it can fit to */
static int fit_next_ref(int from, int d)
{
    int k, r = from;
    for (k = 0; k < 16; k++) {
        MdPadInfo q;
        r = r < 0 ? (d > 0 ? 0 : 15) : (r + d + 16) % 16;
        if (r != S.fit.pad && md_song_pad(app.song, r, &q)) return r;
    }
    return -1;
}
static void draw_fit(UiCanvas *c)
{
    MdFitInfo fi;
    Row r[12];
    int ids[12], n, i, bh = body_h(), lens[8], wins[8], nl, note_h = 3 * ui_lh(th.hint) + 4, sel;
    char ttl[64], v[12][64], note[320], a[24], lb[24];
    MdPadInfo pi, rp;
    MdCatchInfo ci, rc;
    uint32_t col;
    md_song_fit_info(app.song, &fi);
    n = fit_rows(&fi, ids);
    sel = S.popsel < n ? S.popsel : n - 1;
    nl = fi.on ? fit_lens(&fi, lens, wins) : 0;
    pad_catch(S.fit.pad, &pi, &ci, &col);
    if (fi.on) md_song_catch(app.song, fi.src, &ci);   /* (while listening the pad plays the fitted catch: name the original) */
    note[0] = 0;
    for (i = 0; i < n; i++) {
        v[i][0] = 0;
        switch (ids[i]) {
        case FR_TO:
            if (S.fit.ref >= 0 && pad_catch(S.fit.ref, &rp, &rc, &col)) {
                len_label(rc.loop_len, a, sizeof a);
                snprintf(v[i], sizeof v[i], "pad %d " UI_MID " %s " UI_MID " %s " UI_LEFT UI_RIGHT, S.fit.ref + 1, pad_lane(&rp, &rc, lb, sizeof lb), a);
            } else snprintf(v[i], sizeof v[i], "pick a pad " UI_LEFT UI_RIGHT);
            r[i] = row("Fit it to", v[i]);
            break;
        case FR_LEN:
            if (!nl) { snprintf(v[i], sizeof v[i], "they line up"); r[i] = row("Length", v[i]); break; }
            fit_len_text(&fi, fi.opt.len, fi.opt.win, v[i], sizeof v[i] - 8); strcat(v[i], " " UI_LEFT UI_RIGHT);
            r[i] = row("Length", v[i]);
            break;
        case FR_NOTES:
            snprintf(v[i], sizeof v[i], "%s " UI_LEFT UI_RIGHT, fi.opt.notes == MD_FIT_GENTLE ? "gently fit" : fi.opt.notes == MD_FIT_STRICT ? "strictly fit" : "leave them");
            r[i] = row("Notes", v[i]);
            break;
        case FR_OCT:
            if (fi.opt.oct) snprintf(v[i], sizeof v[i], "%+d octave%s " UI_LEFT UI_RIGHT, fi.opt.oct, abs(fi.opt.oct) > 1 ? "s" : "");
            else snprintf(v[i], sizeof v[i], "as it is " UI_LEFT UI_RIGHT);
            r[i] = row("Octave", v[i]);
            break;
        case FR_TONE: r[i] = row("Match its tone and space", fi.opt.tone ? "on" : "off"); break;
        case FR_INST:
            snprintf(v[i], sizeof v[i], "Use its instrument (%.40s)", fi.insts);
            r[i] = row(v[i], fi.opt.inst ? "on" : "off");
            break;
        case FR_PLAY: {
            int both = S.have && (S.ps.pads_playing >> fi.pad & 1) && (S.ps.pads_playing >> fi.ref & 1);
            r[i] = row(both ? "Stop both" : "Play both together", NULL);
            break;
        }
        case FR_HEAR: r[i] = row("Hearing", fi.hearing ? "fitted " UI_LEFT UI_RIGHT : "original " UI_LEFT UI_RIGHT); break;
        case FR_KEEP: snprintf(v[i], sizeof v[i], "Keep it on pad %d", fi.pad + 1); r[i] = row(v[i], NULL); break;
        case FR_FREE: r[i] = row("Put it on a free pad", NULL); break;
        default: r[i] = row("Cancel", NULL); break;
        }
    }
    /* what the chosen row means, as the phone's notes say it */
    switch (ids[sel]) {
    case FR_TO:
        if (!fi.on) snprintf(note, sizeof note, "Pick the pad this one should sit with. Nothing changes until you keep it.");
        else { len_label(fi.src_len, a, sizeof a); snprintf(note, sizeof note, "%s " UI_MID " %s " UI_MID " %s", fi.src >= 0 && fi.src < g_nc ? g_name[fi.src] : "", pad_lane(&pi, &ci, lb, sizeof lb), a); }
        break;
    case FR_LEN: {
        char x[24], y[24];
        len_label(fi.ref_len, x, sizeof x); len_label(fi.src_len, y, sizeof y);
        if (!nl && fi.src_len == fi.ref_len) snprintf(note, sizeof note, "Both are %s, so they already line up.", x);
        else if (!nl) snprintf(note, sizeof note, "It's %s, so it repeats %d times under pad %d's %s. That lines up already.", y, fi.ref_len / fi.src_len, fi.ref + 1, x);
        else if (fi.opt.len == MD_FIT_FOLD) {
            size_t o = (size_t)snprintf(note, sizeof note, "Fold: for each %s of pad %d's loop it keeps the part of yours that sits best on its chords. Picked:",
                                        fi.ref_len % 16 ? "beat" : "bar", fi.ref + 1);
            for (i = 0; i < fi.npicks && o + 12 < sizeof note; i++) o += (size_t)snprintf(note + o, sizeof note - o, " %d", fi.picks[i] + 1);
        } else if (fi.opt.len == MD_FIT_LEAVE && fi.src_len > fi.ref_len) snprintf(note, sizeof note, "Left at %s: it plays across %g of pad %d's loops.", y, (double)fi.src_len / fi.ref_len, fi.ref + 1);
        else if (fi.opt.len == MD_FIT_LEAVE) snprintf(note, sizeof note, "%s doesn't divide into %s, so left alone it drifts against pad %d.", y, x, fi.ref + 1);
        else if (fi.opt.len == MD_FIT_REPEAT) snprintf(note, sizeof note, "Repeated, then trimmed to pad %d's %s.", fi.ref + 1, x);
        else snprintf(note, sizeof note, "Uses just that part, as a %s loop.", x);
        break;
    }
    case FR_NOTES: case FR_OCT:
        snprintf(note, sizeof note, "%s%s Pad %d: %s %s, chords %s.",
                 fi.opt.notes == MD_FIT_NOTES_LEAVE ? "Notes untouched." : fi.opt.notes == MD_FIT_GENTLE ? "Gently: moves notes out of key or a semitone off the chord, and lands strong notes on chord notes."
                                                                       : "Strictly: every strong note lands on a chord note, the rest stay in key.",
                 "", fi.ref + 1, SHARPS[(fi.ref_key % 12 + 12) % 12], fi.ref_scale, fi.ref_chords);
        if (fi.opt.notes != MD_FIT_NOTES_LEAVE) { char m[48]; snprintf(m, sizeof m, " %d of %d notes moved.", fi.moved, fi.notes); strncat(note, m, sizeof note - strlen(note) - 1); }
        break;
    case FR_TONE: case FR_INST:
        snprintf(note, sizeof note, "Tone copies pad %d's EQ, tone and resonance, and meets its reverb and echo halfway. Volume and pan stay yours.", fi.ref + 1);
        break;
    case FR_PLAY: case FR_HEAR: snprintf(note, sizeof note, "Listen to them together, and switch between the fitted version and the original."); break;
    default: snprintf(note, sizeof note, "Your original catch is never changed. The fitted version is saved as a new catch, and \"Put the original back\" appears in the pad's settings."); break;
    }
    snprintf(ttl, sizeof ttl, "Make pad %d fit another pad", S.fit.pad + 1);
    scr_box(c, 6, 4, 308, bh - 8, ttl);
    scr_rows(c, r, n, sel, 11, 4 + scr_box_title_h(), 294, bh - 8 - scr_box_title_h() - note_h - 4);
    ui_wrap(c, 12, bh - 4 - note_h, 296, 3, th.hint, C_DIM, note);
    hints(c, bh, UI_EM UI_UP UI_DOWN UI_EN " row|" UI_EM UI_ARL UI_ARR UI_EN " change|" UI_EM "A" UI_EN " do it|" UI_EM "B" UI_EN " cancel");
}
static void fit_changed(const MdFitOpt *o, int hearing, double t)
{
    int r;
    app_lock(); r = md_song_fit_set(app.song, o, hearing); app_unlock();
    if (r) scr_toast("Couldn't fit it (out of memory?)", t);
}
static void press_fit(int b, double t)
{
    MdFitInfo fi;
    int ids[12], n, id, d = b == B_RIGHT ? 1 : b == B_LEFT ? -1 : 0;
    char m[120];
    md_song_fit_info(app.song, &fi);
    n = fit_rows(&fi, ids);
    if (S.popsel >= n) S.popsel = n - 1;
    id = ids[S.popsel];
    if (b == B_UP) { S.popsel = (S.popsel + n - 1) % n; return; }
    if (b == B_DOWN) { S.popsel = (S.popsel + 1) % n; return; }
    if (b == B_B) { scr_fit_cancel(); return; }
    if (b == B_Y && app.player) { app_lock(); md_player_pad_now(app.player, S.fit.pad); app_unlock(); return; }
    switch (id) {
    case FR_TO:
        if (d || b == B_A) {
            int r = fit_next_ref(S.fit.ref, d ? d : 1), was = fi.on, ok;
            if (r < 0) { scr_toast("There are no other pads yet", t); return; }
            app_lock(); ok = !md_song_fit(app.song, S.fit.pad, r); app_unlock();
            if (!ok) { scr_toast("Couldn't fit it (out of memory?)", t); return; }
            S.fit.ref = r;
            if (!was) S.popsel = 0;
            app_log("fit: pad %d to pad %d", S.fit.pad + 1, r + 1);
        }
        break;
    case FR_LEN: {
        int lens[8], wins[8], nl = fit_lens(&fi, lens, wins), k, cur = 0;
        MdFitOpt o = fi.opt;
        if (!nl || (!d && b != B_A)) break;
        for (k = 0; k < nl; k++) if (lens[k] == o.len && (o.len != MD_FIT_WIN || wins[k] == o.win)) cur = k;
        cur = (cur + (d < 0 ? nl - 1 : 1)) % nl;
        o.len = lens[cur]; o.win = wins[cur];
        fit_changed(&o, fi.hearing, t);
        break;
    }
    case FR_NOTES:
        if (d || b == B_A) { MdFitOpt o = fi.opt; o.notes = (o.notes + (d < 0 ? 2 : 1)) % 3; fit_changed(&o, fi.hearing, t); }
        break;
    case FR_OCT:
        if (d) { MdFitOpt o = fi.opt; o.oct += d; if (o.oct >= -2 && o.oct <= 2) fit_changed(&o, fi.hearing, t); }
        break;
    case FR_TONE: if (d || b == B_A) { MdFitOpt o = fi.opt; o.tone = !o.tone; fit_changed(&o, fi.hearing, t); } break;
    case FR_INST: if (d || b == B_A) { MdFitOpt o = fi.opt; o.inst = !o.inst; fit_changed(&o, fi.hearing, t); } break;
    case FR_HEAR: if (d || b == B_A) fit_changed(&fi.opt, !fi.hearing, t); break;
    case FR_PLAY:
        if (b == B_A && app.player) {   /* both stop, or the ones not playing start (on the launch timing) */
            int both = S.have && (S.ps.pads_playing >> fi.pad & 1) && (S.ps.pads_playing >> fi.ref & 1), k, p2[2];
            p2[0] = fi.pad; p2[1] = fi.ref;
            app_lock();
            for (k = 0; k < 2; k++) {
                int on = S.ps.pads_playing >> p2[k] & 1, q = S.ps.pads_queued >> p2[k] & 1;
                if (both ? on : !on && !q) md_player_pad(app.player, p2[k]);
            }
            md_player_state(app.player, &S.ps);
            app_unlock();
        }
        break;
    case FR_KEEP: case FR_FREE:
        if (b == B_A) {
            int at, from = fi.pad;
            app_lock();
            md_song_set_clock(app.song, app_clock());
            at = md_song_fit_end(app.song, app.player, 1, id == FR_FREE);
            md_song_info(app.song, &g_inf);
            app_unlock();
            real_init();
            if (at < 0) { scr_toast("Couldn't keep it (out of memory?)", t); S.pop = 1; S.popsel = 0; return; }
            if (id == FR_FREE && at != from) { snprintf(m, sizeof m, "Fitted one on pad %d, pad %d unchanged", at + 1, from + 1); S.pop = 0; S.sel = from; }
            else if (id == FR_FREE) { snprintf(m, sizeof m, "No free pad: it's on pad %d", at + 1); S.pop = 1; S.popsel = PF_ORIG; }
            else { snprintf(m, sizeof m, "Pad %d plays the fitted one now", at + 1); S.pop = 1; S.popsel = PF_ORIG; }
            scr_toast(m, t);
            app_log("fit: kept, on pad %d", at + 1);
        }
        break;
    default:
        if (b == B_A) scr_fit_cancel();
        break;
    }
}

/* ------------------------------------------------------------------ Compose: step entry (BRIEFING: each press marks a note on the
   timeline and moves on; the timeline plays back once the notes are set). The parts make one new catch, saved to a free pad. */

static const char *const SHARP[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static const int MODES7[6][7] = { { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 1, 3, 5, 7, 8, 10 },
                                  { 0, 2, 3, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 11 } };
static const char *const MODEK[6] = { "aeolian", "harmonic", "phrygian", "dorian", "mixolydian", "ionian" };
static const char *const CINST[12] = { "synth", "guitar", "square", "brass", "bell", "pluck", "supersaw", "organ", "nylon", "twang", "lofi", "choir" };
static const char *const CBASS[5] = { "pulse", "sub", "pick", "upright", "grit" };
static const char *const CKIT[5] = { "gated", "tight", "heavy", "brushes", "industrial" };
/* Compose's sounds for a part (0 bass, 1 lead, 2 drums): its synth sounds (0..), then, with the sample pack, the
   phone's sampled ones (MD_GM + n, MD_GMD + n): its short list for that part first (GM_PICKS in js/26-samples.js),
   then for bass and lead every instrument, as the phone's "All instruments". grp[] gets where each group starts. */
#define CSND_MAX 160
static int comp_sounds(int p, int *o, int grp[3])
{
    static const int PB[] = { 32, 33, 34, 35, 36, 38, 39, 43, 87 },
                     PM[] = { 0, 4, 5, 7, 11, 12, 24, 25, 26, 27, 29, 30, 40, 56, 60, 61, 65, 66, 71, 73, 75, 79, 22, 80, 81, 84, 46, 108, 114 },
                     PD[] = { 0, 8, 16, 24, 25, 26, 32, 40, 48 };
    const int *pk = p == 0 ? PB : p == 1 ? PM : PD;
    int npk = p == 0 ? (int)(sizeof PB / sizeof *PB) : p == 1 ? (int)(sizeof PM / sizeof *PM) : (int)(sizeof PD / sizeof *PD);
    int n = 0, i, j, cnt = p == 1 ? 12 : 5;
    grp[0] = 0; grp[1] = grp[2] = -1;
    for (i = 0; i < cnt; i++) o[n++] = i;
    if (!app.gm) return n;
    grp[1] = n;
    for (i = 0; i < npk; i++) o[n++] = (p == 2 ? MD_GMD : MD_GM) + pk[i];
    if (p == 2) return n;
    grp[2] = n;
    for (i = 0; i < 128; i++) {
        for (j = 0; j < npk && pk[j] != i; j++) {}
        if (j == npk) o[n++] = MD_GM + i;
    }
    return n;
}
static const char *comp_snd_key(int p)    /* as a catch names it: 'pick', 'gm:33', 'gmd:25' */
{
    int c = CP.snd[p];
    if (c >= MD_GM) return md_gm_key(c);
    return p == 0 ? CBASS[c] : p == 1 ? CINST[c] : CKIT[c];
}
static const char *comp_snd_name(int p)   /* for the screen: 'pick', 'Finger Bass', '808/909 kit' */
{
    int c = CP.snd[p];
    return c >= MD_GM ? md_gm_name(c) : comp_snd_key(p);
}
static const char *const DKIND[4] = { "kick", "snare", "hat", "hat" };   /* the drum buttons: B kick, Y snare, X hat, A open hat */
/* ready-made chords, as degrees of the song's scale (i VI III VII in a minor key, and so on) */
static const int PRESET[5][4] = { { 0, 5, 2, 6 }, { 0, 3, 6, 2 }, { 0, 4, 5, 3 }, { 0, 6, 5, 6 }, { 0, 0, 3, 3 } };
#define NPRESET 5


static int comp_mode(void) { int k; for (k = 0; k < 6; k++) if (!strcmp(g_inf.scale, MODEK[k])) return k; return 0; }
/* the chord in bar b: its root (0-11, the song's key counted in) and whether it's minor; label as the phone writes it */
static int comp_chord(int b, int *root, int *minor, char *lab, size_t n)
{
    const int *sc = MODES7[comp_mode()];
    if (CP.chords >= 100) {
        char l[16];
        int k;
        if (!md_song_pad_chord(app.song, CP.chords - 100, b, l, sizeof l)) return 0;
        for (k = 0; k < 12; k++) { size_t L = strlen(SHARP[k]); if (!strncmp(l, SHARP[k], L) && (L == 2 || l[1] != '#')) break; }
        if (k == 12) return 0;
        *root = k; *minor = l[strlen(SHARP[k])] == 'm';
    } else {
        int d = PRESET[CP.chords][b % 4];
        *root = (g_inf.key + sc[d]) % 12;
        *minor = ((sc[(d + 2) % 7] - sc[d] + 12) % 12) == 3;
    }
    snprintf(lab, n, "%s%s", SHARP[*root % 12], *minor ? "m" : "");
    return 1;
}
/* the four notes the face buttons play now (B, Y, X, A: lowest first) */
static void comp_tones(int out[4])
{
    int part = S.comp.part, base = part == 0 ? 36 : 60, i;
    if (CP.mode && part < 2) {   /* four notes of the scale in a row, from the window's degree */
        const int *sc = MODES7[comp_mode()];
        for (i = 0; i < 4; i++) { int d = CP.win[part] + i, o = d >= 0 ? d / 7 : -((-d + 6) / 7); out[i] = base + g_inf.key % 12 + sc[d - o * 7] + 12 * o; }
    } else {   /* the bar's chord: root, third, fifth, octave */
        int root = 0, minor = 0, r;
        char lab[16];
        if (!comp_chord(S.comp.cur / 16, &root, &minor, lab, sizeof lab)) { root = g_inf.key % 12; minor = comp_mode() < 4; }
        r = base + root;
        out[0] = r; out[1] = r + (minor ? 3 : 4); out[2] = r + 7; out[3] = r + 12;
        for (i = 0; i < 4; i++) out[i] += 12 * S.comp.oct;
    }
}
static int cmp_cnote(const void *a, const void *b) { const CNote *x = (const CNote *)a, *y = (const CNote *)b; return x->s != y->s ? x->s - y->s : x->part - y->part; }
static void comp_name(char *out, size_t n)   /* "Composed 3": one more than those already on the shelf */
{
    int i, most = 0;
    for (i = 0; i < g_nc; i++) if (!strncmp(g_name[i], "Composed ", 9) && atoi(g_name[i] + 9) > most) most = atoi(g_name[i] + 9);
    snprintf(out, n, "Composed %d", most + 1);
}
static void comp_event(const CNote *e, int rel, char *o, size_t n)   /* one note as the phone writes it in a catch */
{
    if (e->part == 2) snprintf(o, n, "{\"lane\":\"drums\",\"kind\":\"%s\",\"m\":0,\"d\":1,\"v\":%s,\"kit\":\"%s\",%s\"rel\":%d}", DKIND[e->m],
                               e->m == 0 ? "0.9" : e->m == 1 ? "0.85" : e->m == 2 ? "0.7" : "0.8", comp_snd_key(2), e->m == 3 ? "\"open\":true," : "", rel);
    else if (e->part == 0) snprintf(o, n, "{\"lane\":\"bass\",\"kind\":\"bass\",\"m\":%d,\"d\":%d,\"v\":1,\"style\":\"%s\",\"rel\":%d}", e->m, e->len, comp_snd_key(0), rel);
    else snprintf(o, n, "{\"lane\":\"lead\",\"kind\":\"mel\",\"m\":%d,\"d\":%d,\"v\":1,\"inst\":\"%s\",\"under\":false,\"lvl\":1,\"rel\":%d}", e->m, e->len, comp_snd_key(1), rel);
}
/* the composition as a catch object (the phone's sketch pad writes its recordings the same way) */
static char *comp_json(const char *name, size_t *len)
{
    static const char *const LN3[3] = { "bass", "lead", "drums" };
    size_t cap = 4096 + (size_t)CP.n * 160, o = 0;
    char *b = (char *)malloc(cap), lab[16], ev[200], bpm[32];
    int p, i, b2, first, any[3] = { 0, 0, 0 };
    CNote srt[CMAX];
    if (!b) return NULL;
    memcpy(srt, CP.ev, sizeof(CNote) * (size_t)CP.n);
    qsort(srt, (size_t)CP.n, sizeof(CNote), cmp_cnote);
    for (i = 0; i < CP.n; i++) if (srt[i].s < CP.bars * 16) any[srt[i].part] = 1;
    snprintf(bpm, sizeof bpm, "%g", g_inf.bpm);
    o += (size_t)snprintf(b + o, cap - o, "{\"id\":\"\",\"name\":\"%s\",\"bars\":%d,\"key\":%d,\"scale\":\"%s\",\"bpm\":%s,\"chords\":[", name, CP.bars, g_inf.key, g_inf.scale, bpm);
    for (b2 = 0; b2 < CP.bars; b2++) {
        int root, minor;
        if (!comp_chord(b2, &root, &minor, lab, sizeof lab)) snprintf(lab, sizeof lab, "%s%s", SHARP[g_inf.key % 12], comp_mode() < 4 ? "m" : "");
        o += (size_t)snprintf(b + o, cap - o, "%s\"%s\"", b2 ? "," : "", lab);
    }
    o += (size_t)snprintf(b + o, cap - o, "],\"layers\":{");
    for (p = 0, first = 1; p < 3; p++) {
        int f2 = 1;
        if (!any[p]) continue;
        o += (size_t)snprintf(b + o, cap - o, "%s\"%s\":[", first ? "" : ",", LN3[p]); first = 0;
        for (i = 0; i < CP.n; i++) if (srt[i].part == p && srt[i].s < CP.bars * 16) {
            CNote e = srt[i];
            if (e.part < 2 && e.s + e.len > CP.bars * 16) e.len = CP.bars * 16 - e.s;
            comp_event(&e, e.s, ev, sizeof ev);
            o += (size_t)snprintf(b + o, cap - o, "%s%s", f2 ? "" : ",", ev); f2 = 0;
        }
        o += (size_t)snprintf(b + o, cap - o, "]");
    }
    o += (size_t)snprintf(b + o, cap - o, "},\"keep\":{");
    for (p = 0, first = 1; p < 3; p++) if (any[p]) { o += (size_t)snprintf(b + o, cap - o, "%s\"%s\":true", first ? "" : ",", LN3[p]); first = 0; }
    o += (size_t)snprintf(b + o, cap - o, "},\"stars\":0,\"saved\":true,\"made\":0}");
    *len = o;
    return b;
}
static int comp_listening(void) { return S.have && S.ps.listening == MD_SCRATCH; }
static void comp_update(void)   /* what plays changes to what's written (from where it was) */
{
    size_t n;
    char *j;
    if (!app.player || !comp_listening()) return;
    if (!(j = comp_json("composing", &n))) return;
    app_lock(); md_song_scratch(app.song, j, n); app_unlock();
    free(j);
}
static void comp_keep(void)   /* for undo */
{
    if (!CP.undo && !(CP.undo = calloc(24, sizeof *CP.undo))) return;
    if (CP.nu == 24) { memmove(&CP.undo[0], &CP.undo[1], sizeof *CP.undo * 23); CP.nu--; }
    CP.undo[CP.nu].n = CP.n; memcpy(CP.undo[CP.nu].ev, CP.ev, sizeof(CNote) * (size_t)CP.n); CP.nu++;
    CP.saved = 0;
}
static void comp_preview(const CNote *e)
{
    char ev[200];
    CNote x = *e;
    if (!app.player) return;
    if (x.part < 2 && x.len > 4) x.len = 4;   /* a short preview is enough */
    comp_event(&x, 0, ev, sizeof ev);
    app_lock(); md_player_play_now(app.player, ev, strlen(ev)); app_unlock();
}
static void comp_play(double t)
{
    size_t n;
    char *j;
    if (!app.player) { scr_toast("No sound", t); return; }
    if (comp_listening()) {
        app_lock();
        md_player_listen(app.player, -1);
        if (CP.with >= 0 && (S.ps.pads_playing >> CP.with & 1)) md_player_pad_now(app.player, CP.with);
        md_player_state(app.player, &S.ps);
        app_unlock();
        return;
    }
    if (!(j = comp_json("composing", &n))) return;
    app_lock();
    if (!md_song_scratch(app.song, j, n)) {
        md_player_state(app.player, &S.ps);
        if (CP.with >= 0 && !(S.ps.pads_playing >> CP.with & 1) && !(S.ps.pads_queued >> CP.with & 1)) md_player_pad_now(app.player, CP.with);
        md_player_listen(app.player, MD_SCRATCH);
        md_player_state(app.player, &S.ps);
    }
    app_unlock();
    free(j);
}
static void comp_save(double t)
{
    char name[32], m[120], *j;
    size_t n;
    int i, pad = -1, ci, any = 0;
    for (i = 0; i < CP.n; i++) if (CP.ev[i].s < CP.bars * 16) any = 1;
    if (!any) { scr_toast("Nothing to save yet: put some notes in first", t); return; }
    comp_name(name, sizeof name);
    if (!(j = comp_json(name, &n))) return;
    app_lock();
    md_song_set_clock(app.song, app_clock());
    ci = md_song_add_catch(app.song, app.player, j, n, &pad);
    md_song_info(app.song, &g_inf);
    app_unlock();
    free(j);
    if (ci < 0) { scr_toast("Couldn't save it (out of memory?)", t); return; }
    real_init();
    CP.saved = 1;
    if (pad >= 0) snprintf(m, sizeof m, "Saved as \"%s\", on pad %d", name, pad + 1);
    else snprintf(m, sizeof m, "Saved as \"%s\" in Catches (no free pad)", name);
    scr_toast(m, t);
    if (pad >= 0) app_log("compose: saved %s (%d notes, %d bars) on pad %d", name, CP.n, CP.bars, pad + 1);
    else app_log("compose: saved %s (%d notes, %d bars) on the shelf (no free pad)", name, CP.n, CP.bars);
}

static void draw_compose(UiCanvas *c, double t)
{
    static const char *LEN[5] = { "1/16", "1/8", "1/4", "1/2", "1 bar" };
    static const uint32_t DC[4] = { 0xFFB7BFD9, 0xFFFF8A1F, 0xFF35E6FF, 0xFFC58CFF };
    const int lens[5] = { 1, 2, 4, 8, 16 }, total = CP.bars * 16;
    int bh = body_h(), part = S.comp.part, drums = part == 2, win = S.comp.cur / 32 * 32, X0 = 14, SW = 9, hy = 2, Y0, H, dh, dw, s, i, li = 0;
    int tones[4], hot[4], pw, lo = part == 0 ? 24 : 48, hi = part == 0 ? 64 : 88, ph = -1;
    char hdr[120], labs[4][16], tx[160];
    const char *lab[4];
    uint32_t pc = drums ? LAYC[0] : part ? LAYC[5] : LAYC[1];
    (void)t;
    if (!app.song) { no_song(c, bh); return; }
    for (i = 0; i < 5; i++) if (lens[i] == S.comp.len) li = i;
    if (comp_listening() && S.heard >= S.ps.listen_from) ph = (int)fmod(S.heard - S.ps.listen_from, total);
    pw = ui_text(c, 4, hy, th.body, pc, PARTS[part]);
    snprintf(hdr, sizeof hdr, " " UI_MID " bar %d of %d " UI_MID " step %d " UI_MID " %s%s", S.comp.cur / 16 + 1, CP.bars, S.comp.cur % 16 + 1,
             LEN[li], CP.saved ? " " UI_MID " saved" : "");
    ui_text_fit(c, 4 + pw, hy + ui_lh(th.body) - ui_lh(th.hint), 312 - pw, th.hint, C_DIM, hdr);
    comp_tones(tones);
    for (i = 0; i < 4; i++) {
        static const char *const DRN[4] = { "Kick", "Snare", "Hat", "Open hat" };
        if (drums) lab[i] = DRN[i];
        else { snprintf(labs[i], sizeof labs[i], "%s%d", SHARP[(tones[i] % 12 + 12) % 12], tones[i] / 12 - 1); lab[i] = labs[i]; }
        hot[i] = S.comp.flash == i;
    }
    {
        UiCanvas tmp = *c;
        tmp.cx1 = tmp.cx0;   /* measure only */
        dh = diamond(&tmp, 0, 0, lab, hot, &dw);
    }
    Y0 = hy + ui_lh(th.body) + ui_lh(th.hint) + 2;
    H = bh - Y0 - dh - 8;
    if (H < 30) H = 30;
    for (s = 0; s < 32; s++) {
        int past = win + s >= total;
        ui_fill(c, X0 + s * SW, Y0, 1, H, past ? 0xFF1C2030u : s % 16 == 0 ? 0xFF5D6479u : s % 4 == 0 ? 0xFF30364Au : C_TILE);
        if (past) ui_fill(c, X0 + s * SW + 1, Y0, SW - 1, H, 0xFF151822u);
    }
    for (i = 0; i < 2 && win + i * 16 < total; i++) {
        char b[24], ch[16];
        int root, minor;
        if (comp_chord((win / 16) + i, &root, &minor, ch, sizeof ch)) snprintf(b, sizeof b, "%d " UI_MID " %s", win / 16 + i + 1, ch);
        else snprintf(b, sizeof b, "Bar %d", win / 16 + i + 1);
        ui_text(c, X0 + i * 16 * SW + 2, Y0 - ui_lh(th.hint), th.hint, C_YEL, b);
    }
    if (drums) {
        int rh = H / 4;
        for (i = 0; i < 4; i++) { static const char d4[4] = { 'K', 'S', 'H', 'O' }; char d[2] = { d4[i], 0 }; ui_text(c, 2, Y0 + (3 - i) * rh + (rh - ui_lh(th.hint)) / 2, th.hint, C_DIM, d); }
    }
    for (i = 0; i < CP.n; i++) {
        const CNote *e = &CP.ev[i];
        int x;
        if (e->s < win || e->s >= win + 32 || e->s >= total) continue;
        x = X0 + (e->s - win) * SW + 1;
        if (e->part == 2 && drums) { int rh = H / 4; ui_round(c, x, Y0 + (3 - e->m) * rh + 2, SW - 1, rh - 4, 2, DC[e->m]); }
        else if (e->part < 2) {
            int y = Y0 + H - 6 - (e->m - lo) * (H - 8) / (hi - lo), w = e->len * SW - 2;
            if (y < Y0) y = Y0;
            if (y > Y0 + H - 5) y = Y0 + H - 5;
            if (x + w > X0 + 32 * SW) w = X0 + 32 * SW - x;
            if (!drums) ui_round(c, x, y, w > 2 ? w : 2, 5, 1, e->part == part ? pc : ui_mix(e->part ? LAYC[5] : LAYC[1], C_BG, 35));
        }
    }
    ui_fill(c, X0 + (S.comp.cur - win) * SW, Y0 - 2, 2, H + 4, C_YEL);
    if (ph >= win && ph < win + 32) ui_fill(c, X0 + (ph - win) * SW, Y0, 2, H, 0xFFFFFFFFu);
    diamond(c, 6, Y0 + H + 5, lab, hot, NULL);
    if (drums) snprintf(tx, sizeof tx, "Each button is a drum (again to take it out). %s", comp_listening() ? "Start stops." : "Start plays it.");
    else if (CP.mode) snprintf(tx, sizeof tx, "The buttons play notes of the scale (" UI_UP UI_DOWN " move along it). %s", comp_listening() ? "Start stops." : "Start plays it.");
    else { char ch[16]; int r, m; if (!comp_chord(S.comp.cur / 16, &r, &m, ch, sizeof ch)) snprintf(ch, sizeof ch, "?");
           snprintf(tx, sizeof tx, "The buttons play the notes of %s, this bar's chord. %s", ch, comp_listening() ? "Start stops." : "Start plays it."); }
    ui_wrap(c, 6 + dw + 8, Y0 + H + 6, 320 - (6 + dw + 8) - 4, dh / ui_lh(th.hint), th.hint, C_DIM, tx);
    hints(c, bh, drums ? UI_EM "ABXY" UI_EN " drum|" UI_EM "R2" UI_EN " step|" UI_EM "R1" UI_EN " options|" UI_EM "L2" UI_EN " undo"
                       : CP.mode ? UI_EM "ABXY" UI_EN " note|" UI_EM UI_UP UI_DOWN UI_EN " scale|" UI_EM "R2" UI_EN " length|" UI_EM "R1" UI_EN " options|" UI_EM "L2" UI_EN " undo"
                                 : UI_EM "ABXY" UI_EN " note|" UI_EM UI_UP UI_DOWN UI_EN " octave|" UI_EM "R2" UI_EN " length|" UI_EM "R1" UI_EN " options|" UI_EM "L2" UI_EN " undo");
}

/* the composition's options (R1) */
enum { CO_PART, CO_NOTES, CO_BARS, CO_CHORDS, CO_WITH, CO_SOUND, CO_CLRBAR, CO_CLRPART, CO_SAVE, CO_NEW, CO_COUNT };
static void chords_text(char *o, size_t n)
{
    int b, root, minor;
    size_t k = 0;
    char lab[16];
    if (CP.chords >= 100) k += (size_t)snprintf(o, n, "pad %d: ", CP.chords - 100 + 1);
    for (b = 0; b < 4 && k + 8 < n; b++) if (comp_chord(b, &root, &minor, lab, sizeof lab)) k += (size_t)snprintf(o + k, n - k, "%s%s", b ? " " : "", lab);
}
static void draw_comp_pop(UiCanvas *c)
{
    static const char *const L[CO_COUNT] = { "Part", "Notes", "Length", "Chords", "Play along with", "Sound", "Clear this bar", "Clear this part",
                                             "Save to a free pad", "Start again" };
    Row r[CO_COUNT];
    char v[CO_COUNT][64];
    int k, bh = body_h(), w = 300, h;
    for (k = 0; k < CO_COUNT; k++) { v[k][0] = 0; r[k] = row(L[k], NULL); }
    snprintf(v[CO_PART], 64, "%s " UI_LEFT UI_RIGHT, PARTS[S.comp.part]);
    snprintf(v[CO_NOTES], 64, "%s " UI_LEFT UI_RIGHT, S.comp.part == 2 ? "drums" : CP.mode ? "scale" : "chord");
    snprintf(v[CO_BARS], 64, "%d bar%s " UI_LEFT UI_RIGHT, CP.bars, CP.bars > 1 ? "s" : "");
    chords_text(v[CO_CHORDS], 56); strcat(v[CO_CHORDS], " " UI_LEFT UI_RIGHT);
    if (CP.with >= 0) snprintf(v[CO_WITH], 64, "pad %d " UI_LEFT UI_RIGHT, CP.with + 1); else snprintf(v[CO_WITH], 64, "nothing " UI_LEFT UI_RIGHT);
    snprintf(v[CO_SOUND], 64, "%s%s " UI_LEFT UI_RIGHT, comp_snd_name(S.comp.part),
             CP.snd[S.comp.part] >= MD_GM && !md_gm_ready(CP.snd[S.comp.part]) ? " (loading)" : "");
    if (CP.snd[S.comp.part] >= MD_GM) r[CO_SOUND].l = "Sampled";
    for (k = 0; k <= CO_SOUND; k++) r[k].v = v[k];
    if (S.sure == 30) r[CO_NEW].l = "Sure? Press A again";
    if (S.sure == 31) r[CO_CLRPART].l = "Sure? Press A again";
    h = scr_box_title_h() + CO_COUNT * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, "Composing");
    scr_rows(c, r, CO_COUNT, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h(), w - 12, h - scr_box_title_h() - 4);
    if (S.popsel == CO_SOUND && app.gm)   /* X goes from the synth sounds to the sampled ones (then all of them) */
        hints(c, bh, S.comp.part == 2 ? UI_EM UI_LEFT UI_RIGHT UI_EN " kit|" UI_EM "X" UI_EN " synth or sampled|" UI_EM "B" UI_EN " close"
                                      : UI_EM UI_LEFT UI_RIGHT UI_EN " sound|" UI_EM "X" UI_EN " synth, sampled, all|" UI_EM "B" UI_EN " close");
}
static void press_comp_pop(int b, double t)
{
    int d = b == B_RIGHT ? 1 : b == B_LEFT ? -1 : 0, k, n;
    if (b == B_UP) { S.popsel = (S.popsel + CO_COUNT - 1) % CO_COUNT; S.sure = 0; return; }
    if (b == B_DOWN) { S.popsel = (S.popsel + 1) % CO_COUNT; S.sure = 0; return; }
    if (b == B_B || b == B_R1) { S.pop = 0; S.sure = 0; return; }
    if (b == B_X && S.popsel == CO_SOUND) {   /* to the next list: synth, the short sampled list, all of them */
        int o[CSND_MAX], grp[3], no = comp_sounds(S.comp.part, o, grp), cur = 0, g = 0, p = S.comp.part;
        for (k = 0; k < no; k++) if (o[k] == CP.snd[p]) cur = k;
        for (k = 0; k < 3; k++) if (grp[k] >= 0 && cur >= grp[k]) g = k;
        for (k = 1; k <= 3; k++) if (grp[(g + k) % 3] >= 0) { g = (g + k) % 3; break; }
        if (no) { CP.snd[p] = o[grp[g]]; comp_want(CP.snd[p], t); comp_update(); }
        return;
    }
    if (!d && b != B_A) return;
    if (!d) d = 1;
    switch (S.popsel) {
    case CO_PART: S.comp.part = (S.comp.part + d + 3) % 3; break;
    case CO_NOTES: if (S.comp.part < 2) CP.mode = !CP.mode; break;
    case CO_BARS: { static const int bb[3] = { 1, 2, 4 }; for (k = 0; k < 3 && bb[k] != CP.bars; k++) {} CP.bars = bb[(k + d + 3) % 3]; if (S.comp.cur >= CP.bars * 16) S.comp.cur = 0; comp_update(); break; }
    case CO_CHORDS: {   /* the ready-made ones, then each pad's own */
        int opts[NPRESET + 16], no = 0, cur = 0;
        for (k = 0; k < NPRESET; k++) opts[no++] = k;
        for (k = 0; k < 16; k++) { char l[16]; if (md_song_pad_chord(app.song, k, 0, l, sizeof l)) opts[no++] = 100 + k; }
        for (k = 0; k < no; k++) if (opts[k] == CP.chords) cur = k;
        CP.chords = opts[(cur + d + no) % no];
        comp_update();
        break;
    }
    case CO_WITH: {
        int r = CP.with;
        for (n = 0; n < 17; n++) { MdPadInfo q; r = r + d < -1 ? 15 : r + d > 15 ? -1 : r + d; if (r < 0 || md_song_pad(app.song, r, &q)) break; }
        CP.with = r;
        break;
    }
    case CO_SOUND: {
        int p = S.comp.part, o[CSND_MAX], grp[3], no = comp_sounds(p, o, grp), cur = -1;
        for (k = 0; k < no; k++) if (o[k] == CP.snd[p]) cur = k;
        if (cur < 0) cur = d > 0 ? -1 : 0;   /* (one not on the list: from the start) */
        CP.snd[p] = o[(cur + d + no) % no];
        comp_want(CP.snd[p], t);
        comp_update();
        break;
    }
    case CO_CLRBAR: if (b == B_A) {
        int b0 = S.comp.cur / 16 * 16, j = 0;
        comp_keep();
        for (k = 0; k < CP.n; k++) if (!(CP.ev[k].part == S.comp.part && CP.ev[k].s >= b0 && CP.ev[k].s < b0 + 16)) CP.ev[j++] = CP.ev[k];
        CP.n = j; comp_update(); scr_toast("Bar cleared", t); S.pop = 0;
    } break;
    case CO_CLRPART: if (b == B_A) {
        int j = 0;
        if (!confirmed(31, t)) return;
        comp_keep();
        for (k = 0; k < CP.n; k++) if (CP.ev[k].part != S.comp.part) CP.ev[j++] = CP.ev[k];
        CP.n = j; comp_update(); scr_toast("Part cleared (L2 undoes it)", t); S.pop = 0;
    } break;
    case CO_SAVE: if (b == B_A) { S.pop = 0; comp_save(t); } break;
    case CO_NEW: if (b == B_A) {
        if (!CP.saved && CP.n && !confirmed(30, t)) return;
        comp_keep(); CP.n = 0; S.comp.cur = 0; comp_update(); S.pop = 0; scr_toast("A new composition", t);
    } break;
    default: break;
    }
}

static void press_compose(int b, double t)
{
    int i = b == B_B ? 0 : b == B_Y ? 1 : b == B_X ? 2 : b == B_A ? 3 : -1, k, total = CP.bars * 16;
    if (!app.song) return;
    if (S.pop == 11) { press_comp_pop(b, t); return; }
    if (i >= 0) {
        CNote e;
        int part = S.comp.part, had = -1;
        memset(&e, 0, sizeof e);
        e.part = part; e.s = S.comp.cur;
        if (part == 2) { e.m = i; e.len = 1; }
        else { int tones[4]; comp_tones(tones); e.m = tones[i]; e.len = S.comp.len; }
        for (k = 0; k < CP.n; k++) if (CP.ev[k].part == part && CP.ev[k].s == e.s && (part < 2 || CP.ev[k].m == i)) had = k;
        comp_keep();
        if (had >= 0) CP.ev[had] = CP.ev[--CP.n];   /* one note a step (a drum again comes out) */
        if (!(part == 2 && had >= 0)) {
            if (CP.n >= CMAX) { scr_toast("That's as many notes as a composition holds", t); return; }
            CP.ev[CP.n++] = e;
            comp_preview(&e);
        }
        S.comp.cur = (S.comp.cur + S.comp.len) % total;
        S.comp.flash = i; S.comp.ft = t;
        comp_update();
        return;
    }
    if (b == B_LEFT) S.comp.cur = (S.comp.cur + total - 1) % total;
    else if (b == B_RIGHT) S.comp.cur = (S.comp.cur + 1) % total;
    else if (b == B_UP || b == B_DOWN) {
        int d = b == B_UP ? 1 : -1;
        if (S.comp.part == 2) return;
        if (CP.mode) CP.win[S.comp.part] = clamp(CP.win[S.comp.part] + 2 * d, -7, 10);
        else S.comp.oct = clamp(S.comp.oct + d, -2, 2);
    }
    else if (b == B_R2) S.comp.len = S.comp.len >= 16 ? 1 : S.comp.len * 2;
    else if (b == B_L2) {
        if (!CP.nu) { scr_toast("Nothing to undo", t); return; }
        CP.nu--; CP.n = CP.undo[CP.nu].n; memcpy(CP.ev, CP.undo[CP.nu].ev, sizeof(CNote) * (size_t)CP.n);
        comp_update();
    }
    else if (b == B_R1) { S.pop = 11; S.popsel = 0; S.sure = 0; }
    else if (b == B_START) comp_play(t);
}

static void draw_catches(UiCanvas *c)
{
    int bh = body_h(), i, k, rh = scr_row_h(), used, n = g_nc;
    Row *r;
    char (*lab)[64], (*sub)[16];
    if (!app.song) { no_song(c, bh); return; }
    if (!n) {
        ui_wrap(c, 8, 8, 304, 4, th.body, C_DIM, "No catches in this backup yet. Catch some on the phone's Band tab, then save a backup.");
        hints(c, bh, UI_EM "L1" UI_EN " screens");
        return;
    }
    r = (Row *)calloc((size_t)n, sizeof *r);
    lab = (char (*)[64])calloc((size_t)n, sizeof *lab);
    sub = (char (*)[16])calloc((size_t)n, sizeof *sub);
    if (!r || !lab || !sub) { free(r); free(lab); free(sub); return; }
    for (i = 0; i < n; i++) {
        MdCatchInfo q;
        int ci = g_ord[i];
        md_song_catch(app.song, ci, &q);
        lab[i][0] = 0;
        if (S.have && S.ps.listening == ci) strcat(lab[i], UI_RIGHT " ");
        for (k = 0; k < 5; k++) strcat(lab[i], k < q.stars ? UI_STAR : UI_STAR0);   /* 0-5, as on the phone */
        strcat(lab[i], " ");
        strncat(lab[i], g_name[ci], sizeof lab[i] - strlen(lab[i]) - 1);
        bars_text(q.bars * 16, sub[i], sizeof sub[i]);
        r[i] = row(lab[i], NULL); r[i].sub = sub[i];
        for (k = 0; k < 8 && r[i].ndots < 8; k++) if (q.layers >> k & 1) r[i].dots[r[i].ndots++] = (q.keep >> k & 1) ? LAYC[k] : ui_mix(LAYC[k], C_BG, 30);
    }
    used = n * rh;
    if (used > bh - 8) used = (bh - 8) / rh * rh;
    scr_rows(c, r, n, S.cat.sel, 4, 4, 308, used);
    if (bh - 8 - used >= 2 * ui_lh(th.hint))
        ui_wrap(c, 8, 8 + used, 304, 2, th.hint, C_DIM, "Starred first. Stars are saved to your backup, so the phone gets them too.");
    hints(c, bh, S.pop ? UI_EM "A" UI_EN " change|" UI_EM "Y" UI_EN " listen|" UI_EM "X" UI_EN " star|" UI_EM "B" UI_EN " close"
                       : S.have && S.ps.listening >= 0 ? UI_EM "A" UI_EN " open|" UI_EM "Y" UI_EN " stop listening|" UI_EM "X" UI_EN " star"
                                                         : UI_EM "A" UI_EN " open|" UI_EM "Y" UI_EN " listen|" UI_EM "X" UI_EN " star");
    free(r); free(lab); free(sub);
}

static void draw_catch_pop(UiCanvas *c)
{
    MdCatchInfo q;
    Row r[12];
    char ttl[80], pads[48] = "", stars[16] = "", bb[16];
    int n = 0, k, bh = body_h(), w = g_size ? 300 : 260, h, ci = g_ord[S.cat.sel], on = 0;
    md_song_catch(app.song, ci, &q);
    for (k = 0; k < 8; k++) if (q.layers >> k & 1) { r[n] = row(LAYN[k], (q.keep >> k & 1) ? "kept" : "left out"); r[n].dot = (q.keep >> k & 1) ? 1 : 2; r[n].col = LAYC[k]; n++; }
    for (k = 0; k < 16; k++) {
        MdPadInfo pi;
        if (md_song_pad(app.song, k, &pi) && pi.catch_index == ci && strlen(pads) < sizeof pads - 6) {
            char s[8];
            snprintf(s, sizeof s, "%s%d", on++ ? ", " : "", k + 1);
            strcat(pads, s);
        }
    }
    for (k = 0; k < 5; k++) strcat(stars, k < q.stars ? UI_STAR : UI_STAR0);
    r[n++] = row("Stars", stars);
    { static char onp[64]; snprintf(onp, sizeof onp, "on %s", on ? pads : "none"); r[n++] = row("Add to pads", onp); }
    r[n++] = row(S.have && S.ps.listening == ci ? "Stop listening" : "Listen to it alone", NULL);
    bars_text(q.bars * 16, bb, sizeof bb);
    snprintf(ttl, sizeof ttl, "%s " UI_MID " %s", g_name[ci], bb);
    h = scr_box_title_h() + n * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, ttl);
    scr_rows(c, r, n, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h(), w - 12, h - scr_box_title_h() - 4);
}
static int catch_pop_rows(void) { MdCatchInfo q; int k, n = 3; md_song_catch(app.song, g_ord[S.cat.sel], &q); for (k = 0; k < 8; k++) n += q.layers >> k & 1; return n; }

static void draw_song(UiCanvas *c)
{
    int bh = body_h(), y = 2, i, ch = ui_lh(th.title) + 6, cw = ch + 4, cur = -1, w, n = (int)strlen(g_inf.order), vis, first = 0, ns = (int)strlen(g_inf.sections);
    char s[120];
    Row r[8];
    char lab[8][4], sub[8][40];
    if (!app.song) { no_song(c, bh); return; }
    if (S.have && S.ps.song_on && S.song.loop == 0) cur = S.ps.block;
    w = ui_text(c, 4, y, th.title, C_INK, "Song order");
    snprintf(s, sizeof s, "%d block%s " UI_MID " %d bars", n, n == 1 ? "" : "s", g_inf.song_bars);
    ui_text(c, 4 + w + 6, y + ui_lh(th.title) - ui_lh(th.hint), th.hint, C_DIM, s);
    y += ui_lh(th.title) + 2;
    vis = 312 / (cw + 3);
    if (S.song.sel >= vis) first = S.song.sel - vis + 1;
    for (i = first; i < n && i < first + vis; i++) {
        char k[2] = { g_inf.order[i], 0 };
        int x = 4 + (i - first) * (cw + 3);
        ui_round(c, x, y, cw, ch, 3, i == cur ? 0xFF6F86C9u : C_TILE);
        ui_text(c, x + (cw - ui_text_w(th.title, k)) / 2, y + 3, th.title, C_INK, k);
        if (S.song.area == 0 && i == S.song.sel) ui_frame(c, x, y, cw, ch, 2, C_YEL);
    }
    if (!n) ui_text(c, 4, y + 3, th.body, C_DIM, "The song line is empty");
    y += ch + 3;
    if (S.have && S.ps.song_on && S.song.loop) snprintf(s, sizeof s, "Looping section %c", S.song.loop);
    else if (S.have && S.ps.song_on) {
        if (cur >= 0) snprintf(s, sizeof s, "Playing block %d of %d", cur + 1, n);
        else snprintf(s, sizeof s, "Playing the drums' %s", S.ps.item < S.ps.items / 2 ? "intro" : "ending");
    } else if (n) {
        int b = 0;
        for (i = 0; i < ns; i++) if (g_inf.sections[i] == g_inf.order[S.song.sel]) b = g_inf.section_bars[i];
        snprintf(s, sizeof s, "Block %d: section %c " UI_MID " %d bars", S.song.sel + 1, g_inf.order[S.song.sel], b);
    } else s[0] = 0;
    ui_text_fit(c, 4, y, 312, th.hint, C_DIM, s);
    y += ui_lh(th.hint) + 6;
    ui_text(c, 4, y, th.title, C_INK, "Sections");
    y += ui_lh(th.title) + 2;
    for (i = 0; i < ns && i < 8; i++) {
        lab[i][0] = g_inf.sections[i]; lab[i][1] = 0;
        {
            int tk = md_song_takes(app.song, g_inf.sections[i]);
            snprintf(sub[i], sizeof sub[i], "%d bars " UI_MID " %d take%s%s", g_inf.section_bars[i], tk, tk == 1 ? "" : "s",
                     S.have && S.ps.song_on && S.song.loop == g_inf.sections[i] ? " " UI_MID " looping" : "");
        }
        r[i] = row(lab[i], NULL); r[i].sub = sub[i];
    }
    if (ns) scr_rows(c, r, ns, S.song.area == 1 ? S.song.ssel : -1, 4, y, 308, bh - y - 2);
    if (S.pop == 5) hints(c, bh, UI_EM UI_UP UI_DOWN UI_EN " pick|" UI_EM "A" UI_EN " do it|" UI_EM "B" UI_EN " close");
    else if (S.pop == 6) hints(c, bh, UI_EM UI_ARL UI_ARR UI_EN " bar|" UI_EM "L2 R2" UI_EN " 8 bars|" UI_EM UI_UP UI_DOWN UI_EN " pick|" UI_EM "A" UI_EN " do it|" UI_EM "B" UI_EN " close");
    else if (S.sure == 2) hints(c, bh, UI_EM "Y" UI_EN " again: undo the last take|" UI_EM "B" UI_EN " keep it");
    else hints(c, bh, S.song.area == 0 ? UI_EM "A" UI_EN " play|" UI_EM "X" UI_EN " add|" UI_EM "Y" UI_EN " take out|" UI_EM UI_DOWN UI_EN " sections|" UI_EM "Start" UI_EN " song"
                                       : UI_EM "A" UI_EN " loop|" UI_EM "X" UI_EN " its bars|" UI_EM "Y" UI_EN " undo take|" UI_EM "Start" UI_EN " stop|" UI_EM UI_UP UI_EN " the order");
}

/* X on the song line: which section goes in after the picked block */
/* the popup's rows: each section, then the phone's ready-made lines and "Clear the line" */
static const char *const PATS[3] = { "ABABCB", "AABA", "ABAB" };
static int add_rows(void) { return (int)strlen(g_inf.sections) + 4; }
static void draw_add_pop(UiCanvas *c)
{
    Row r[12];
    static char lab[12][32], sub[8][24];
    char ttl[48];
    int ns = (int)strlen(g_inf.sections), k, bh = body_h(), w = g_size ? 300 : 260, h, n = (int)strlen(g_inf.order), nr = add_rows();
    for (k = 0; k < ns && k < 8; k++) {
        snprintf(lab[k], sizeof lab[k], "Section %c", g_inf.sections[k]);
        snprintf(sub[k], sizeof sub[k], "%d bars", g_inf.section_bars[k]);
        r[k] = row(lab[k], NULL); r[k].sub = sub[k];
    }
    for (k = 0; k < 3; k++) {
        const char *p = PATS[k];
        int j, o = 0;
        o += snprintf(lab[ns + k] + o, sizeof lab[0] - (size_t)o, "Make it");
        for (j = 0; p[j]; j++) o += snprintf(lab[ns + k] + o, sizeof lab[0] - (size_t)o, " %c", p[j]);
        r[ns + k] = row(S.sure == 10 + ns + k ? "Sure? Press A again" : lab[ns + k], NULL);
    }
    r[ns + 3] = row(S.sure == 10 + ns + 3 ? "Sure? Press A again" : "Clear the line", NULL);
    if (n) snprintf(ttl, sizeof ttl, "Add after block %d", S.song.sel + 1); else snprintf(ttl, sizeof ttl, "Start the song line");
    h = scr_box_title_h() + nr * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, ttl);
    scr_rows(c, r, nr, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h(), w - 12, h - scr_box_title_h() - 4);
}

/* X on a section: its bars, one at a time (renderSongCtl: from bar, repeat bar, delete bar, undo last take, clear) */
enum { SB_BAR, SB_CELLS, SB_FROM, SB_REPEAT, SB_DELETE, SB_UNDO, SB_CLEAR, SB_COUNT };
static void draw_sec_pop(UiCanvas *c)
{
    Row r[SB_COUNT];
    char ttl[48], bv[48], uv[24], cl[32];
    char k = g_inf.sections[S.song.ssel];
    int nb = g_inf.section_bars[S.song.ssel], bh = body_h(), w = g_size ? 300 : 260, h, tk = md_song_takes(app.song, k);
    if (nb) {
        int e = md_song_bar_entries(app.song, k, S.bar);
        snprintf(bv, sizeof bv, UI_LEFT " %d of %d " UI_RIGHT " " UI_MID " %d pad%s", S.bar + 1, nb, e, e == 1 ? "" : "s");
    } else snprintf(bv, sizeof bv, "none yet");
    snprintf(uv, sizeof uv, "%d take%s", tk, tk == 1 ? "" : "s");
    snprintf(cl, sizeof cl, "Clear section %c", k);
    r[SB_BAR] = row("Bar", bv);
    r[SB_CELLS] = row("Edit pads bar by bar", NULL);
    r[SB_FROM] = row("Play from this bar", NULL);
    r[SB_REPEAT] = row("Repeat this bar", NULL);
    r[SB_DELETE] = row(S.sure == 10 + SB_DELETE ? "Sure? Press A again" : "Delete this bar", NULL);
    r[SB_UNDO] = row(S.sure == 10 + SB_UNDO ? "Sure? Press A again" : "Undo last take", uv);
    r[SB_CLEAR] = row(S.sure == 10 + SB_CLEAR ? "Sure? Press A again" : cl, NULL);
    snprintf(ttl, sizeof ttl, "Section %c " UI_MID " %d bars", k, nb);
    h = scr_box_title_h() + SB_COUNT * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, ttl);
    scr_rows(c, r, SB_COUNT, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h(), w - 12, h - scr_box_title_h() - 4);
}

/* ---- the grid (js/31-song-edit.js): a row for each pad that played, a column for each bar. A picks a cell, Y a row,
   X says what to do with the picks. ---- */
static int cells_rows(MdCellRow *rw) { return md_song_cell_rows(app.song, S.cg.sec, rw, 64); }
static int sec_bars(char k) { int i; for (i = 0; i < 8 && g_inf.sections[i]; i++) if (g_inf.sections[i] == k) return g_inf.section_bars[i]; return 0; }
static int pick_at(int bar, int row) { int i; for (i = 0; i < S.npick; i++) if (S.pick[i].bar == bar && S.pick[i].row == row) return i; return -1; }
/* picked(): how many picked cells have a pad in, how many are empty, which can be swapped, and if they all turn */
static void count_picks(void)
{
    MdCellRow rw[64];
    unsigned char col[64];
    int i, n = cells_rows(rw);
    S.cg.nf = S.cg.ne = S.cg.nsw = 0; S.cg.turned = 1;
    for (i = 0; i < S.npick; i++) {
        int r = S.pick[i].row, v;
        if (n < 0 || r >= n || r >= 64 || md_song_cell_grid(app.song, S.cg.sec, S.pick[i].bar, 1, col, 64) < 0) continue;
        v = col[r];
        if (v == 3) continue;
        if (!v) { S.cg.ne++; continue; }
        S.cg.nf++;
        if (!rw[r].drums) { S.cg.nsw++; if (v != 2) S.cg.turned = 0; }
    }
    if (!S.cg.nsw) S.cg.turned = 0;
}
static const char *row_name(const MdCellRow *r, char *buf, size_t n)
{
    char nm[48];
    plain(r->name, nm, sizeof nm);
    if (r->drums) snprintf(buf, n, "Drum machine " UI_MID " %s", nm);
    else snprintf(buf, n, "%s " UI_MID " %s", nm, r->lane >= 0 && r->lane < 8 ? LAYN[r->lane] : "all kept layers");
    return buf;
}
static void draw_cells(UiCanvas *c)
{
    MdCellRow rw[64];
    static unsigned char g[64 * 40];
    char k = S.cg.sec, s[160], nm[96];
    int bh = body_h(), nb = sec_bars(k), n = cells_rows(rw), y = 2, w, i, j, X0 = 4 + ui_text_w(th.hint, "88") + 4, CW = 12 + 2 * g_size, nbv, gh, RH, vr, play = -1;
    w = ui_text(c, 4, y, th.title, C_INK, "Section ");
    { char kk[2] = { k, 0 }; w += ui_text(c, 4 + w, y, th.title, C_INK, kk); }
    snprintf(s, sizeof s, "bar %d of %d " UI_MID " %d picked", nb ? S.cg.bar + 1 : 0, nb, S.npick);
    ui_text_fit(c, 4 + w + 8, y + ui_lh(th.title) - ui_lh(th.hint), 312 - w - 8, th.hint, C_DIM, s);
    y += ui_lh(th.title) + 2;
    if (n <= 0 || !nb) {
        ui_wrap(c, 6, y + 4, 308, 4, th.body, C_DIM, "Nothing in this section yet. Record pads into it on the Pads screen (L2).");
        hints(c, bh, UI_EM "B" UI_EN " back");
        return;
    }
    if (S.cg.row >= n) S.cg.row = n - 1;
    {   /* the cursor's row and cell */
        unsigned char v;
        md_song_cell_grid(app.song, k, S.cg.bar, 1, g, 64);
        v = g[S.cg.row];
        ui_disc(c, 8, y + ui_lh(th.hint) / 2, 3, LAYC[rw[S.cg.row].colour & 7]);
        snprintf(s, sizeof s, "%d. %s", S.cg.row + 1, row_name(&rw[S.cg.row], nm, sizeof nm));
        w = ui_text_right(c, 316, y, th.hint, v ? C_INK : C_DIM, v == 2 ? "turnaround" : v ? "plays" : "empty");
        ui_text_fit(c, 15, y, 316 - w - 21, th.hint, C_INK, s);
    }
    y += ui_lh(th.hint) + 2;
    nbv = (316 - X0) / CW;
    if (S.cg.bar < S.cg.bar0) S.cg.bar0 = S.cg.bar;
    if (S.cg.bar >= S.cg.bar0 + nbv) S.cg.bar0 = S.cg.bar - nbv + 1;
    if (S.cg.bar0 > nb - nbv) S.cg.bar0 = nb - nbv > 0 ? nb - nbv : 0;
    for (j = 0; j < nbv && S.cg.bar0 + j < nb; j++) if ((S.cg.bar0 + j) % 4 == 0) { snprintf(s, sizeof s, "%d", S.cg.bar0 + j + 1); ui_text(c, X0 + j * CW + 1, y, th.hint, C_DIM, s); }
    y += ui_lh(th.hint);
    gh = bh - y - 2;
    RH = n ? gh / n : gh;
    if (RH > 16 + 2 * g_size) RH = 16 + 2 * g_size;
    if (RH < 10 + g_size) RH = 10 + g_size;
    vr = gh / RH;
    if (S.cg.row < S.cg.row0) S.cg.row0 = S.cg.row;
    if (S.cg.row >= S.cg.row0 + vr) S.cg.row0 = S.cg.row - vr + 1;
    if (nbv > 40) nbv = 40;
    md_song_cell_grid(app.song, k, S.cg.bar0, nbv, g, 64);
    if (S.have && S.ps.song_on && S.song.loop == k) play = S.ps.item;
    else if (S.have && S.ps.song_on && S.cg.from >= 0) play = S.cg.from + S.ps.item;
    for (j = 0; j < nbv && S.cg.bar0 + j < nb; j++) {   /* bars: every fourth lighter, the one playing marked */
        int b = S.cg.bar0 + j;
        ui_fill(c, X0 + j * CW, y, CW - 1, vr * RH, b == play ? 0xFF2A3466u : b % 4 == 0 ? 0xFF1A1F30u : 0xFF151926u);
        if (b == play) ui_fill(c, X0 + j * CW, y - 2, CW - 1, 2, C_INK);
    }
    for (i = S.cg.row0; i < n && i < S.cg.row0 + vr && i < 64; i++) {
        int yy = y + (i - S.cg.row0) * RH;
        uint32_t col = LAYC[rw[i].colour & 7];
        snprintf(s, sizeof s, "%d", i + 1);
        ui_fill(c, 1, yy + 1, 2, RH - 2, col);
        ui_text_right(c, X0 - 3, yy + (RH - ui_lh(th.hint)) / 2, th.hint, i == S.cg.row ? C_INK : C_DIM, s);
        for (j = 0; j < nbv && S.cg.bar0 + j < nb; j++) {
            int b = S.cg.bar0 + j, x = X0 + j * CW, v = g[i * nbv + j], pk = pick_at(b, i) >= 0;
            if (v == 1 || v == 2) {
                ui_round(c, x + 1, yy + 1, CW - 3, RH - 2, 1, col);
                if (v == 2) ui_fill(c, x + 3, yy + RH - 4, CW - 7, 2, C_BLACK);   /* a turnaround */
            }
            if (pk) { if (v) ui_frame(c, x, yy, CW - 1, RH, 1, 0xFFFFFFFFu); else ui_dashed(c, x, yy, CW - 1, RH, 0xFFFFFFFFu); }
            if (b == S.cg.bar && i == S.cg.row) ui_frame(c, x - 1, yy - 1, CW + 1, RH + 2, 2, C_YEL);
        }
    }
    if (n > vr) {   /* more rows than fit */
        int sh = vr * RH * vr / n, sy = y + (vr * RH - sh) * S.cg.row0 / (n - vr);
        ui_fill(c, 317, y, 2, vr * RH, C_TILE); ui_fill(c, 317, sy, 2, sh, C_DIM);
    }
    if (S.pop == 8 || S.pop == 9) hints(c, bh, UI_EM UI_UP UI_DOWN UI_EN " pick|" UI_EM "A" UI_EN " do it|" UI_EM "B" UI_EN " back");
    else hints(c, bh, UI_EM "A" UI_EN " pick|" UI_EM "Y" UI_EN " row|" UI_EM "X" UI_EN " edit|" UI_EM "L2 R2" UI_EN " 8 bars|" UI_EM "Start" UI_EN " play|" UI_EM "B" UI_EN " back");
}

enum { CA_DEL, CA_ADD, CA_SWAP, CA_TURN, CA_CLEAR, CA_UNDO, CA_COUNT };
static void draw_cells_pop(UiCanvas *c)
{
    Row r[CA_COUNT];
    char ttl[64], v[CA_COUNT][24];
    int bh = body_h(), w = g_size ? 300 : 270, h, nr = CA_COUNT - !md_song_cells_can_undo(app.song, S.cg.sec);
    if (S.cg.nf && S.cg.ne) snprintf(ttl, sizeof ttl, "Picked: %d block%s, %d empty", S.cg.nf, S.cg.nf == 1 ? "" : "s", S.cg.ne);
    else if (S.cg.nf || S.cg.ne) snprintf(ttl, sizeof ttl, "Picked: %d %s", S.cg.nf + S.cg.ne, S.cg.nf ? (S.cg.nf == 1 ? "block" : "blocks") : "empty");
    else snprintf(ttl, sizeof ttl, "Nothing picked");
    snprintf(v[CA_DEL], sizeof v[0], "%d", S.cg.nf); snprintf(v[CA_ADD], sizeof v[0], "%d", S.cg.ne); snprintf(v[CA_SWAP], sizeof v[0], "%d", S.cg.nsw);
    r[CA_DEL] = row("Delete them", S.cg.nf ? v[CA_DEL] : "-");
    r[CA_ADD] = row("Add the pad to empty bars", S.cg.ne ? v[CA_ADD] : "-");
    r[CA_SWAP] = row("Swap for a pad" UI_ELL, S.cg.nsw ? v[CA_SWAP] : "-");
    r[CA_TURN] = row(S.cg.turned ? "No turnaround" : "Make a turnaround", S.cg.nsw ? v[CA_SWAP] : "-");
    r[CA_CLEAR] = row("Clear the picks", NULL);
    r[CA_UNDO] = row("Undo the last change", NULL);
    if (S.cg.sel >= nr) S.cg.sel = nr - 1;
    h = scr_box_title_h() + nr * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, ttl);
    scr_rows(c, r, nr, S.cg.sel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h(), w - 12, h - scr_box_title_h() - 4);
}
static int swap_pads(int *pads)   /* the pads with a catch on them, for "Swap for a pad" */
{
    int i, n = 0;
    MdPadInfo pi;
    for (i = 0; i < 16; i++) if (md_song_pad(app.song, i, &pi)) pads[n++] = i;
    return n;
}
static void draw_swap_pop(UiCanvas *c)
{
    Row r[16];
    static char lab[16][24], sub[16][64];
    int pads[16], n = swap_pads(pads), i, bh = body_h(), w = g_size ? 304 : 280, h;
    for (i = 0; i < n; i++) {
        MdPadInfo pi; MdCatchInfo ci; uint32_t col; char lb[24];
        pad_catch(pads[i], &pi, &ci, &col);
        snprintf(lab[i], sizeof lab[i], "Pad %d", pads[i] + 1);
        snprintf(sub[i], sizeof sub[i], "%s " UI_MID " %s", pi.catch_index >= 0 && pi.catch_index < g_nc ? g_name[pi.catch_index] : "", pad_lane(&pi, &ci, lb, sizeof lb));
        r[i] = row(lab[i], NULL); r[i].sub = sub[i]; r[i].dot = 1; r[i].col = col;
    }
    if (S.cg.padsel >= n) S.cg.padsel = n ? n - 1 : 0;
    h = scr_box_title_h() + (n ? n : 1) * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, "Swap them for");
    if (n) scr_rows(c, r, n, S.cg.padsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h(), w - 12, h - scr_box_title_h() - 4);
}

static const char *BTNS[B_COUNT] = { "Up", "Down", "Left", "Right", "A", "B", "X", "Y", "L1", "R1", "L2", "R2", "Start", "Select" };
enum { SET_PADVOL, SET_TEXT, SET_SLIDES, SET_SAVE, SET_FILE, SET_SOUND, SET_BUFFER, SET_BATTERY, SET_CARD, SET_BUTTONS, SET_QUIT, SET_COUNT };

static void draw_buttons(UiCanvas *c)
{
    int bh = body_h(), i, cw = 74, ch = ui_lh(th.body) + 8;
    scr_box(c, 6, 4, 308, bh - 8, "Button test");
    for (i = 0; i < B_COUNT; i++) {
        int x = 14 + (i % 4) * (cw + 3), y = 8 + scr_box_title_h() + (i / 4) * (ch + 4);
        uint32_t bg = S.btn_held[i] ? C_YEL : S.btn_seen[i] ? 0xFF2F4A3Cu : C_TILE;
        ui_round(c, x, y, cw, ch, 3, bg);
        ui_text_fit(c, x + 5, y + 4, cw - 10, th.body, S.btn_held[i] ? C_BLACK : C_INK, BTNS[i]);
    }
    ui_wrap(c, 14, 8 + scr_box_title_h() + 4 * (ch + 4), 292, 2, th.hint, C_DIM, "Press each button: it lights while held. Start and Select together: leave.");
    hints(c, bh, UI_EM "Start" UI_EN "+" UI_EM "Select" UI_EN " leave");
}

static void draw_settings(UiCanvas *c, double t)
{
    Row r[SET_COUNT];
    char v[SET_COUNT][100];
    int bh = body_h(), i, bat = app_battery();
    double gb = app_free_gb();
    unsigned ch = app.song ? md_song_changes(app.song) : 0;
    (void)t;
    if (S.pop == 3) { draw_buttons(c); return; }
    for (i = 0; i < SET_COUNT; i++) v[i][0] = 0;
    snprintf(v[SET_PADVOL], 100, "%d%% " UI_LEFT UI_RIGHT, (int)floorf(app.pad_vol * 100 + 0.5f));
    snprintf(v[SET_TEXT], 100, "%s, %s " UI_LEFT UI_RIGHT, app.style ? "Smooth" : "Pixel", app.size == 0 ? "small" : app.size == 1 ? "medium" : "large");
    if (app_slide_ms(app.slide_i)) snprintf(v[SET_SLIDES], 100, "%.2g s " UI_LEFT UI_RIGHT, app_slide_ms(app.slide_i) / 1000.0);
    else snprintf(v[SET_SLIDES], 100, "off " UI_LEFT UI_RIGHT);
    if (!app.song) snprintf(v[SET_SAVE], 100, "no song");
    else if (ch) snprintf(v[SET_SAVE], 100, "%u change%s", ch, ch == 1 ? "" : "s");
    else snprintf(v[SET_SAVE], 100, "nothing new");
    snprintf(v[SET_FILE], 100, "%s", app.song ? app.file : "none");
    if (app.rate) snprintf(v[SET_SOUND], 100, "%d Hz " UI_MID " %d notes", app.rate, app.voices); else snprintf(v[SET_SOUND], 100, "off");
    if (app.rate) snprintf(v[SET_BUFFER], 100, "%d (%d ms)", app.buffer, app.buffer * 1000 / app.rate); else snprintf(v[SET_BUFFER], 100, "-");
    if (bat >= 0) snprintf(v[SET_BATTERY], 100, "%d%%", bat); else snprintf(v[SET_BATTERY], 100, "unknown");
    if (gb >= 0) snprintf(v[SET_CARD], 100, "%.1f GB free", gb); else snprintf(v[SET_CARD], 100, "unknown");
    snprintf(v[SET_BUTTONS], 100, UI_RIGHT);
    snprintf(v[SET_QUIT], 100, "%s", ch ? "saves first" : "");
    r[SET_PADVOL] = row("Pads volume", v[SET_PADVOL]); r[SET_TEXT] = row("Text", v[SET_TEXT]); r[SET_SLIDES] = row("Slides", v[SET_SLIDES]);
    r[SET_SAVE] = row("Save changes", v[SET_SAVE]); r[SET_FILE] = row("Backup", v[SET_FILE]);
    r[SET_SOUND] = row("Sound", v[SET_SOUND]); r[SET_BUFFER] = row("Sound buffer", v[SET_BUFFER]);
    r[SET_BATTERY] = row("Battery", v[SET_BATTERY]); r[SET_CARD] = row("Storage card", v[SET_CARD]);
    r[SET_BUTTONS] = row("Button test", v[SET_BUTTONS]); r[SET_QUIT] = row("Quit", v[SET_QUIT][0] ? v[SET_QUIT] : NULL);
    scr_rows(c, r, SET_COUNT, S.setup_row, 4, 4, 308, bh - 8);
    hints(c, bh, UI_EM UI_UP UI_DOWN UI_EN " row|" UI_EM UI_ARL UI_ARR UI_EN " change|" UI_EM "A" UI_EN " do it");
}

/* ---- buttons on your song's screens ---- */

/* the Record popup (pop 4): the sections there are, a new one, and how long a recording takes */
static int rec_rows(char *names)   /* the sections to offer, in order, then 0 for a new one */
{
    int n = (int)strlen(g_inf.sections), k;
    for (k = 0; k < n; k++) names[k] = g_inf.sections[k];
    if (n < 8) { char nw; for (nw = 'A'; nw <= 'H' && strchr(g_inf.sections, nw); nw++) {} names[n++] = nw; }
    names[n] = 0;
    return n;
}
static const char *rec_len_text(int loops, char *b, size_t n)
{
    if (!loops) snprintf(b, n, "until I stop");
    else snprintf(b, n, "%d loop%s", loops, loops == 1 ? "" : "s");
    return b;
}
static void draw_rec_pop(UiCanvas *c)
{
    Row r[10];
    char names[10], sub[9][40], len[24];
    int n = rec_rows(names), k, bh = body_h(), w = g_size ? 300 : 260, h;
    static char lab[9][24];
    for (k = 0; k < n; k++) {
        int old = strchr(g_inf.sections, names[k]) != NULL, b = 0, j;
        for (j = 0; g_inf.sections[j]; j++) if (g_inf.sections[j] == names[k]) b = g_inf.section_bars[j];
        snprintf(lab[k], sizeof lab[k], old ? "Section %c" : "New section %c", names[k]);
        if (old) snprintf(sub[k], sizeof sub[k], "%d bars%s", b, strchr(g_inf.order, names[k]) ? "" : ", not in the song");
        else snprintf(sub[k], sizeof sub[k], "joins the song");
        r[k] = row(lab[k], NULL); r[k].sub = sub[k];
    }
    r[n] = row("Length", rec_len_text(g_inf.rec_loops, len, sizeof len));
    h = scr_box_title_h() + (n + 1) * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, "Record into");
    scr_rows(c, r, n + 1, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h(), w - 12, h - scr_box_title_h() - 4);
}
static void press_rec_pop(int b, double t)
{
    char names[10], m[96];
    int n = rec_rows(names);
    static const int lens[4] = { 1, 2, 4, 0 };
    if (b == B_UP) S.popsel = (S.popsel + n) % (n + 1);
    else if (b == B_DOWN) S.popsel = (S.popsel + 1) % (n + 1);
    else if (b == B_B || b == B_L2) S.pop = 0;
    else if ((b == B_LEFT || b == B_RIGHT || b == B_A) && S.popsel == n) {   /* 1, 2, 4 loops or until I stop, as on the phone */
        int k, cur = 3;
        for (k = 0; k < 4; k++) if (lens[k] == g_inf.rec_loops) cur = k;
        cur = (cur + (b == B_LEFT ? 3 : 1)) % 4;
        app_lock(); md_song_set_rec_loops(app.song, lens[cur]); md_song_info(app.song, &g_inf); app_unlock();
    } else if (b == B_A && S.popsel < n) {
        char sec = names[S.popsel];
        int r;
        if (!app.player) { scr_toast("No sound", t); return; }
        app_lock();
        r = md_player_record(app.player, sec);
        md_player_state(app.player, &S.ps);
        app_unlock();
        S.pop = 0;
        if (r) { scr_toast("Couldn't start recording", t); return; }
        snprintf(m, sizeof m, "Recording %c from the first pad", sec);
        scr_toast(m, t);
        app_log("record: into %c, %d loops", sec, g_inf.rec_loops);
    }
}

static void put_fx(int pad, const MdPadFx *fx) { app_lock(); md_song_set_pad_fx(app.song, pad, fx); app_unlock(); }

static void press_pads(int b, double t)
{
    MdPadInfo pi;
    MdCatchInfo ci;
    uint32_t col;
    char m[96];
    int has;
    if (!app.song) return;
    has = pad_catch(S.sel, &pi, &ci, &col);
    if (S.pop == 1) {
        if (b == B_UP) S.popsel = (S.popsel + PF_COUNT - 1) % PF_COUNT;
        else if (b == B_DOWN) S.popsel = (S.popsel + 1) % PF_COUNT;
        else if ((b == B_LEFT || b == B_RIGHT) && S.popsel <= PF_PAN) {
            static const float lo[8] = { 0, -12, -12, -12, 0, 0, 0, -1 }, hi[8] = { 1.5f, 12, 12, 12, 1, 1, 1, 1 };
            static const double step[8] = { 0.05, 0.5, 0.5, 0.5, 0.05, 0.05, 0.05, 0.05 };
            MdPadFx fx = pi.fx;
            float *f = pf_field(&fx, S.popsel), x;
            /* whole steps, worked out in double so 1.05 is saved as 1.05 (the phone's slider steps) */
            x = (float)((floor(*f / step[S.popsel] + 0.5) + (b == B_RIGHT ? 1 : -1)) * step[S.popsel]);
            if (x < lo[S.popsel]) x = lo[S.popsel];
            if (x > hi[S.popsel]) x = hi[S.popsel];
            if (fabsf(x) < 1e-6f) x = 0;
            if (x != *f) { *f = x; put_fx(S.sel, &fx); }
        } else if (b == B_A && S.popsel == PF_MOVE) { S.pop = 0; S.move = 1; S.move_from = S.sel; }
        else if (b == B_A && S.popsel == PF_FIT) {   /* openFit */
            S.fit.pad = S.sel; S.fit.ref = -1;
            if (S.have && S.ps.recording) scr_toast("Not while recording", t);
            else if (fit_next_ref(-1, 1) < 0) scr_toast("There are no other pads yet. Put something on another pad first.", t);
            else { S.pop = 10; S.popsel = 0; }
        }
        else if (b == B_A && S.popsel == PF_ORIG) {   /* putOriginalBack */
            int o = md_song_fitted_from(app.song, S.sel), r;
            if (o < 0) { scr_toast("This pad's catch isn't a fitted one", t); return; }
            app_lock(); r = md_song_put_original_back(app.song, S.sel); md_song_info(app.song, &g_inf); app_unlock();
            if (r) scr_toast("Couldn't put it back (out of memory?)", t);
            else { snprintf(m, sizeof m, "Pad %d has its original back", S.sel + 1); (void)o; scr_toast(m, t); app_log("fit: original back on pad %d", S.sel + 1); }
        }
        else if (b == B_A && S.popsel == PF_RESET) { MdPadFx fx; md_pad_fx_default(&fx); put_fx(S.sel, &fx); scr_toast("The pad's sound is back to normal", t); }
        else if ((b == B_A || b == B_LEFT || b == B_RIGHT) && S.popsel == PF_TURN) {   /* turnButton: off, when it ends, every loop (2 bars or more) */
            int n = ci.loop_len >= 32 ? 3 : 2, nx = (pi.turn + (b == B_LEFT ? n - 1 : 1)) % n;
            static const char *SAY[3] = { "Turnaround off", "Turnaround when the pad ends", "Turnaround every loop" };
            if (pi.turn >= n) nx = 0;
            app_lock(); md_song_set_turn(app.song, S.sel, nx); app_unlock();
            scr_toast(SAY[nx], t);
        }
        else if (b == B_A && S.popsel == PF_EMPTY) {   /* "Empty this pad": the catch stays on the shelf */
            if (S.sure != 1 || t - S.sure_t > 2.5) { S.sure = 1; S.sure_t = t; return; }
            S.sure = 0;
            app_lock();
            md_song_empty_pad(app.song, S.sel);
            if (app.player) md_player_pad_cleared(app.player, S.sel);
            md_song_info(app.song, &g_inf);
            app_unlock();
            S.pop = 0;
            snprintf(m, sizeof m, "Pad %d emptied (the catch stays)", S.sel + 1);
            scr_toast(m, t);
            app_log("pads: emptied pad %d", S.sel + 1);
            return;
        }
        else if (b == B_Y && app.player) { app_lock(); md_player_pad_now(app.player, S.sel); app_unlock(); }
        else if (b == B_B) S.pop = 0;
        if (b != B_A) S.sure = 0;
        return;
    }
    if (S.pop == 4) { press_rec_pop(b, t); return; }
    if (S.pop == 10) { press_fit(b, t); return; }
    if (S.move) {   /* moving a pad: the D-pad moves it, A (or R2) puts it down, swapping with the pad there */
        if (b == B_A || b == B_R2) {
            int from = S.move_from, to = S.sel;
            MdPadInfo there;
            S.move = 0;
            if (from == to) { scr_toast("Put back", t); return; }
            app_lock();
            md_song_swap_pads(app.song, from, to);
            if (app.player) md_player_swap_pads(app.player, from, to);
            app_unlock();
            if (!md_song_pad(app.song, from, &there)) snprintf(m, sizeof m, "Moved to pad %d", to + 1);
            else snprintf(m, sizeof m, "Pads %d and %d swapped", from + 1, to + 1);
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
    else if (b == B_A || b == B_Y) {
        if (!has) { scr_toast("Empty: add a catch from Catches", t); return; }
        if (!app.player) { scr_toast("No sound", t); return; }
        app_lock();
        if (b == B_A) md_player_pad(app.player, S.sel); else md_player_pad_now(app.player, S.sel);
        app_unlock();
    }
    else if (b == B_X) { if (has) { S.pop = 1; S.popsel = 0; } else scr_toast("Nothing on this pad yet", t); }
    else if (b == B_L2) {
        if (S.have && S.ps.recording) { char m2[96]; scr_rec_finish(m2, sizeof m2); scr_toast(m2, t); }
        else {   /* choose the section: the one chosen last (SONG.cur) to start with */
            char names[10];
            int n = rec_rows(names), k;
            S.pop = 4; S.popsel = 0;
            for (k = 0; k < n; k++) if (names[k] == g_inf.cur) S.popsel = k;
        }
    }
    else if (b == B_START && app.player) {
        int song = S.have && S.ps.song_on;
        app_lock();
        if (song) md_player_stop(app.player);
        else { md_player_stop_pads(app.player); md_player_listen(app.player, -1); }
        app_unlock();
        scr_toast(song ? "Stopped" : "The pads stop at the next bar", t);
    }
    else if (b == B_R2) { if (has) { S.move = 1; S.move_from = S.sel; } else scr_toast("Nothing to move here", t); }
}

static void star(double t)
{
    MdCatchInfo q;
    char m[64];
    int ci = g_ord[S.cat.sel];
    md_song_catch(app.song, ci, &q);
    md_song_set_stars(app.song, ci, (q.stars + 1) % 6);
    sort_catches();   /* it moves, and stays picked */
    snprintf(m, sizeof m, (q.stars + 1) % 6 ? "%d star%s" : "No stars", (q.stars + 1) % 6, (q.stars + 1) % 6 == 1 ? "" : "s");
    scr_toast(m, t);
}
static void listen(double t)
{
    int ci = g_ord[S.cat.sel], on;
    char m[80];
    if (!app.player) { scr_toast("No sound", t); return; }
    on = S.have && S.ps.listening == ci;
    app_lock(); md_player_listen(app.player, on ? -1 : ci); md_player_state(app.player, &S.ps); app_unlock();
    snprintf(m, sizeof m, on ? "Stopped" : "Playing \"%s\" alone", g_name[ci]);
    scr_toast(m, t);
}

/* the catch popup's layer rows: keep the layer or leave it out (c.keep[k]); pads play only kept layers */
static void keep_layer(double t)
{
    MdCatchInfo q;
    int ci = g_ord[S.cat.sel], k, row = 0, on;
    char m[80];
    md_song_catch(app.song, ci, &q);
    for (k = 0; k < 8; k++) if (q.layers >> k & 1) { if (row == S.popsel) break; row++; }
    if (k == 8) return;
    on = !(q.keep >> k & 1);
    app_lock(); md_song_set_keep(app.song, ci, k, on); app_unlock();
    snprintf(m, sizeof m, on ? "%s kept" : "%s left out", LAYN[k]);
    scr_toast(m, t);
}
/* "Add to pads" (assignPad): the first empty pad */
static void add_to_pads(double t)
{
    int ci = g_ord[S.cat.sel], pad;
    char m[80];
    app_lock(); pad = md_song_put_on_pad(app.song, ci); md_song_info(app.song, &g_inf); app_unlock();
    if (pad < 0) { scr_toast("All 16 pads are full: empty one first", t); return; }
    snprintf(m, sizeof m, "Added to pad %d", pad + 1);
    scr_toast(m, t);
    app_log("catches: \"%s\" put on pad %d", g_name[ci], pad + 1);
}

static void press_catches(int b, double t)
{
    if (!app.song || !g_nc) return;
    if (S.pop == 2) {
        int n = catch_pop_rows();
        if (b == B_UP) S.popsel = (S.popsel + n - 1) % n;
        else if (b == B_DOWN) S.popsel = (S.popsel + 1) % n;
        else if (b == B_B) S.pop = 0;
        else if (b == B_X || (b == B_A && S.popsel == n - 3)) star(t);
        else if (b == B_Y || (b == B_A && S.popsel == n - 1)) listen(t);
        else if (b == B_A && S.popsel < n - 3) keep_layer(t);
        else if (b == B_A) add_to_pads(t);
        return;
    }
    if (b == B_UP) S.cat.sel = (S.cat.sel + g_nc - 1) % g_nc;
    else if (b == B_DOWN) S.cat.sel = (S.cat.sel + 1) % g_nc;
    else if (b == B_A) { S.pop = 2; S.popsel = 0; }
    else if (b == B_Y) listen(t);
    else if (b == B_X) star(t);
}

static void press_sec_pop(int b, double t)
{
    char k = g_inf.sections[S.song.ssel], m[96];
    int nb = g_inf.section_bars[S.song.ssel], r = 0;
    if (b != B_A) S.sure = 0;
    if (b == B_UP) S.popsel = (S.popsel + SB_COUNT - 1) % SB_COUNT;
    else if (b == B_DOWN) S.popsel = (S.popsel + 1) % SB_COUNT;
    else if (b == B_LEFT || b == B_RIGHT) { if (nb) S.bar = (S.bar + (b == B_LEFT ? nb - 1 : 1)) % nb; }
    else if (b == B_L2 || b == B_R2) { if (nb) S.bar = clamp(S.bar + (b == B_L2 ? -8 : 8), 0, nb - 1); }   /* 8 bars at a time */
    else if (b == B_B || b == B_X) S.pop = 0;
    else if (b == B_A && S.popsel == SB_CELLS) {   /* the grid, at the bar picked */
        S.pop = 7; S.cg.sec = k; S.cg.bar = S.bar; S.cg.row = 0; S.cg.bar0 = 0; S.cg.row0 = 0; S.cg.from = -1; S.npick = 0;
    }
    else if (b == B_A && S.popsel != SB_BAR) {
        if (S.popsel == SB_FROM) {
            if (!nb) { scr_toast("No bars yet", t); return; }
            if (!app.player) { scr_toast("No sound", t); return; }
            app_lock(); md_player_section_from(app.player, k, S.bar); app_unlock();
            S.song.loop = 0;
            snprintf(m, sizeof m, "Section %c from bar %d", k, S.bar + 1); scr_toast(m, t);
            return;
        }
        if (S.have && S.ps.recording && S.ps.rec_section == k) { scr_toast("Stop recording first (L2 on Pads)", t); return; }
        if ((S.popsel == SB_REPEAT || S.popsel == SB_DELETE) && !nb) { scr_toast("No bars yet", t); return; }
        if (S.popsel == SB_UNDO && !md_song_takes(app.song, k)) { snprintf(m, sizeof m, "Section %c has no takes to undo", k); scr_toast(m, t); return; }
        if (S.popsel == SB_CLEAR && !nb && !md_song_takes(app.song, k)) { snprintf(m, sizeof m, "Section %c is already empty", k); scr_toast(m, t); return; }
        if (S.popsel != SB_REPEAT && !confirmed(10 + S.popsel, t)) return;
        app_lock();
        switch (S.popsel) {
        case SB_REPEAT: r = md_song_bar_repeat(app.song, app.player, k, S.bar); break;
        case SB_DELETE: r = md_song_bar_delete(app.song, k, S.bar); break;
        case SB_UNDO: r = md_song_undo_take(app.song, k); break;
        default: r = md_song_section_clear(app.song, k); break;
        }
        md_song_info(app.song, &g_inf);
        app_unlock();
        nb = g_inf.section_bars[S.song.ssel];
        if (r < 0) { scr_toast("Couldn't do that", t); return; }
        switch (S.popsel) {
        case SB_REPEAT: snprintf(m, sizeof m, "Bar %d repeated: %d bars", S.bar + 1, nb); S.bar++; break;
        case SB_DELETE: snprintf(m, sizeof m, "Bar %d deleted: %d bars", S.bar + 1, nb); break;
        case SB_UNDO: snprintf(m, sizeof m, "Last take taken off %c (%d bar%s)", k, r, r == 1 ? "" : "s"); break;
        default: snprintf(m, sizeof m, "Section %c cleared", k); break;
        }
        if (S.bar >= nb) S.bar = nb > 0 ? nb - 1 : 0;
        scr_toast(m, t);
        app_log("song: %s", m);
    }
}

/* an edit of the picked cells (songEdit): kept for "Undo the last change", the picks cleared after */
static void cells_edit(int what, int pad, double t)
{
    char k = S.cg.sec, m[96];
    int r;
    if (S.have && S.ps.recording) { scr_toast("Stop recording first (L2 on Pads)", t); return; }
    if (what != CA_UNDO && md_song_cells_mark(app.song, k)) { scr_toast("Out of memory", t); return; }
    app_lock();
    switch (what) {
    case CA_DEL: r = md_song_cells_delete(app.song, k, S.pick, S.npick); break;
    case CA_ADD: r = md_song_cells_add(app.song, k, S.pick, S.npick); break;
    case CA_SWAP: r = md_song_cells_swap(app.song, k, S.pick, S.npick, pad); break;
    case CA_TURN: r = md_song_cells_turn(app.song, k, S.pick, S.npick); break;
    default: r = md_song_cells_undo(app.song, k); break;
    }
    md_song_info(app.song, &g_inf);
    app_unlock();
    if (r < 0 && what != CA_TURN) { scr_toast("Couldn't do that", t); return; }
    switch (what) {   /* as the phone says it */
    case CA_DEL: snprintf(m, sizeof m, "Deleted %d block%s", r, r == 1 ? "" : "s"); break;
    case CA_ADD: snprintf(m, sizeof m, "Added to %d bar%s", r, r == 1 ? "" : "s"); break;
    case CA_SWAP: snprintf(m, sizeof m, "Swapped %d block%s for pad %d", r, r == 1 ? "" : "s", pad + 1); break;
    case CA_TURN: snprintf(m, sizeof m, "%s", r == 1 ? "Those bars play a turnaround" : "Back to the recording"); break;
    default: snprintf(m, sizeof m, "Change undone"); break;
    }
    S.npick = 0; S.pop = 7;
    scr_toast(m, t);
    app_log("cells: %c: %s", k, m);
}

static void press_cells(int b, double t)
{
    char k = S.cg.sec;
    int nb = sec_bars(k), n;
    MdCellRow rw[64];
    if (S.pop == 9) {   /* the pads to swap in */
        int pads[16], np = swap_pads(pads);
        if (b == B_UP && np) S.cg.padsel = (S.cg.padsel + np - 1) % np;
        else if (b == B_DOWN && np) S.cg.padsel = (S.cg.padsel + 1) % np;
        else if (b == B_B) S.pop = 8;
        else if (b == B_A && np) cells_edit(CA_SWAP, pads[S.cg.padsel], t);
        return;
    }
    if (S.pop == 8) {   /* what to do with the picks */
        int nr = CA_COUNT - !md_song_cells_can_undo(app.song, k);
        if (b == B_UP) S.cg.sel = (S.cg.sel + nr - 1) % nr;
        else if (b == B_DOWN) S.cg.sel = (S.cg.sel + 1) % nr;
        else if (b == B_B || b == B_X) S.pop = 7;
        else if (b == B_A) {
            switch (S.cg.sel) {
            case CA_DEL: if (S.cg.nf) cells_edit(CA_DEL, 0, t); else scr_toast("None of the picks has a pad in", t); break;
            case CA_ADD: if (S.cg.ne) cells_edit(CA_ADD, 0, t); else scr_toast("Pick empty cells to add a row's pad", t); break;
            case CA_SWAP:
                if (!S.cg.nsw) { scr_toast("Pick cells with a pad in (not drums)", t); break; }
                { int pads[16]; if (!swap_pads(pads)) { scr_toast("No pads have a catch on them", t); break; } }
                S.pop = 9; S.cg.padsel = 0; break;
            case CA_TURN: if (S.cg.nsw) cells_edit(CA_TURN, 0, t); else scr_toast("Pick cells with a pad in (not drums)", t); break;
            case CA_CLEAR: S.npick = 0; S.pop = 7; scr_toast("Picks cleared", t); break;
            default: cells_edit(CA_UNDO, 0, t); break;
            }
        }
        return;
    }
    n = cells_rows(rw);
    if (b == B_B) { S.pop = 6; S.bar = nb ? (S.cg.bar < nb ? S.cg.bar : nb - 1) : 0; return; }
    if (n <= 0 || !nb) return;
    if (b == B_LEFT) S.cg.bar = (S.cg.bar + nb - 1) % nb;
    else if (b == B_RIGHT) S.cg.bar = (S.cg.bar + 1) % nb;
    else if (b == B_UP) S.cg.row = (S.cg.row + n - 1) % n;
    else if (b == B_DOWN) S.cg.row = (S.cg.row + 1) % n;
    else if (b == B_L2 || b == B_R2) S.cg.bar = clamp(S.cg.bar + (b == B_L2 ? -8 : 8), 0, nb - 1);
    else if (b == B_A) {   /* pick the cell, or unpick it */
        int i = pick_at(S.cg.bar, S.cg.row);
        if (i >= 0) { memmove(&S.pick[i], &S.pick[i + 1], sizeof(MdCell) * (size_t)(S.npick - i - 1)); S.npick--; }
        else if (S.npick < 512) { S.pick[S.npick].bar = S.cg.bar; S.pick[S.npick].row = S.cg.row; S.npick++; }
        else scr_toast("512 picks at most", t);
    }
    else if (b == B_Y) {   /* the whole row (tapping its name): every bar it plays in, or none if they're all picked */
        unsigned char *g = (unsigned char *)malloc((size_t)(n > 64 ? 64 : n) * (size_t)nb);
        int x, all = 1, r = S.cg.row, cnt = 0;
        if (!g) return;
        md_song_cell_grid(app.song, k, 0, nb, g, 64);
        for (x = 0; x < nb; x++) if (g[r * nb + x] && pick_at(x, r) < 0) all = 0;
        for (x = 0; x < nb; x++) {
            int i;
            if (!g[r * nb + x]) continue;
            i = pick_at(x, r);
            if (all && i >= 0) { memmove(&S.pick[i], &S.pick[i + 1], sizeof(MdCell) * (size_t)(S.npick - i - 1)); S.npick--; }
            else if (!all && i < 0 && S.npick < 512) { S.pick[S.npick].bar = x; S.pick[S.npick].row = r; S.npick++; cnt++; }
        }
        free(g);
        if (!all) { char m[64]; snprintf(m, sizeof m, "Row %d picked (%d more)", r + 1, cnt); scr_toast(m, t); }
    }
    else if (b == B_X) {
        if (!S.npick && !md_song_cells_can_undo(app.song, k)) { scr_toast("Pick cells first: A picks one, Y a row", t); return; }
        count_picks(); S.pop = 8; S.cg.sel = S.npick ? 0 : CA_UNDO;
    }
    else if (b == B_START) {   /* play the section from the cursor's bar, or stop */
        if (!app.player) { scr_toast("No sound", t); return; }
        app_lock();
        if (S.have && S.ps.song_on) md_player_stop(app.player); else md_player_section_from(app.player, k, S.cg.bar);
        app_unlock();
        if (S.have && S.ps.song_on) { S.cg.from = -1; scr_toast("Stopped", t); }
        else { char m[64]; S.cg.from = S.cg.bar; S.song.loop = 0; snprintf(m, sizeof m, "Section %c from bar %d", k, S.cg.bar + 1); scr_toast(m, t); }
    }
}

static void press_song(int b, double t)
{
    char m[96];
    int n = (int)strlen(g_inf.order), ns = (int)strlen(g_inf.sections);
    if (!app.song) return;
    if (S.pop >= 7) { press_cells(b, t); return; }
    if (S.pop == 6) { press_sec_pop(b, t); return; }
    if (S.pop == 5) {   /* "+ A": in after the picked block, or at the end of an empty line; the ready-made lines; clear */
        int nr = add_rows();
        if (b != B_A) S.sure = 0;
        if (b == B_UP) S.popsel = (S.popsel + nr - 1) % nr;
        else if (b == B_DOWN) S.popsel = (S.popsel + 1) % nr;
        else if (b == B_B || b == B_X) S.pop = 0;
        else if (b == B_A && S.popsel >= ns) {
            int k = S.popsel - ns, r;
            if (S.have && S.ps.recording) { scr_toast("Stop recording first (L2 on Pads)", t); return; }
            if (!confirmed(10 + S.popsel, t)) return;
            app_lock();
            r = k < 3 ? md_song_line_pattern(app.song, app.player, PATS[k]) : md_song_line_clear(app.song);
            md_song_info(app.song, &g_inf);
            app_unlock();
            S.pop = 0; S.song.sel = 0;
            if (r) { scr_toast(k < 3 ? "Couldn't: 8 sections at most" : "Couldn't clear it", t); return; }
            if (k < 3) snprintf(m, sizeof m, "Song line %s (empty sections are skipped)", PATS[k]);
            else snprintf(m, sizeof m, "The song line is empty");
            scr_toast(m, t);
            app_log("song: line %s", g_inf.order);
        }
        else if (b == B_A) {
            char k = g_inf.sections[S.popsel];
            int at = n ? S.song.sel + 1 : 0, r;
            app_lock(); r = md_song_line_insert(app.song, app.player, at, k); md_song_info(app.song, &g_inf); app_unlock();
            S.pop = 0;
            if (r) { scr_toast(n >= 64 ? "The song line is full (64 blocks)" : "Couldn't add it", t); return; }
            S.song.sel = at;
            snprintf(m, sizeof m, "Section %c added as block %d", k, at + 1); scr_toast(m, t);
            app_log("song: %c added as block %d, line %s", k, at + 1, g_inf.order);
        }
        return;
    }
    if (S.sure == 2 && b != B_Y) { S.sure = 0; if (b == B_B) return; }
    if (b == B_UP || b == B_DOWN) {
        if (S.song.area == 0 && b == B_DOWN && ns) S.song.area = 1;
        else if (S.song.area == 1 && b == B_UP && S.song.ssel == 0) S.song.area = 0;
        else if (S.song.area == 1) S.song.ssel = clamp(S.song.ssel + (b == B_DOWN ? 1 : -1), 0, ns - 1);
        return;
    }
    if (!app.player && (b == B_A || b == B_START)) { scr_toast("No sound", t); return; }
    if (b == B_START) {
        int on = S.have && S.ps.song_on;
        app_lock();
        if (on) md_player_stop(app.player); else md_player_song(app.player, 0);
        app_unlock();
        S.song.loop = 0;
        scr_toast(on ? "Stopped" : n ? "The song plays from the top" : "The song line is empty", t);
        return;
    }
    if (S.song.area == 1) {
        if (b == B_X && ns) { S.pop = 6; S.popsel = SB_BAR; S.bar = 0; S.sure = 0; return; }
        if (b == B_Y && ns) {   /* "Undo last take": twice, as it takes bars off */
            char k = g_inf.sections[S.song.ssel];
            int gone;
            if (S.have && S.ps.recording && S.ps.rec_section == k) { scr_toast("Stop recording first (L2 on Pads)", t); return; }
            if (!md_song_takes(app.song, k)) { snprintf(m, sizeof m, "Section %c has no takes to undo", k); scr_toast(m, t); return; }
            if (S.sure != 2 || t - S.sure_t > 2.5) { S.sure = 2; S.sure_t = t; snprintf(m, sizeof m, "Press Y again to take off %c's last take", k); scr_toast(m, t); return; }
            S.sure = 0;
            app_lock(); gone = md_song_undo_take(app.song, k); md_song_info(app.song, &g_inf); app_unlock();
            snprintf(m, sizeof m, "Last take taken off %c (%d bar%s)", k, gone, gone == 1 ? "" : "s"); scr_toast(m, t);
            app_log("song: undid %c's last take, %d bars", k, gone);
            return;
        }
        if (b == B_A && ns) {
            char k = g_inf.sections[S.song.ssel];
            app_lock(); md_player_section(app.player, k, 1); app_unlock();
            S.song.loop = k;
            snprintf(m, sizeof m, "Section %c loops", k); scr_toast(m, t);
        }
        return;
    }
    if (b == B_LEFT) S.song.sel = clamp(S.song.sel - 1, 0, n > 0 ? n - 1 : 0);
    else if (b == B_RIGHT) S.song.sel = clamp(S.song.sel + 1, 0, n > 0 ? n - 1 : 0);
    else if (b == B_A && n) {
        app_lock(); md_player_song(app.player, S.song.sel); app_unlock();
        S.song.loop = 0;
        snprintf(m, sizeof m, "Playing from block %d", S.song.sel + 1); scr_toast(m, t);
    }
    else if (b == B_X) {
        S.pop = 5; S.popsel = 0;
        if (n) { int k; for (k = 0; k < ns; k++) if (g_inf.sections[k] == g_inf.order[S.song.sel]) S.popsel = k; }
    }
    else if (b == B_Y && n) {   /* "Remove the picked block" */
        char k = g_inf.order[S.song.sel];
        int at = S.song.sel;
        app_lock(); md_song_line_remove(app.song, at); md_song_info(app.song, &g_inf); app_unlock();
        S.song.sel = clamp(at, 0, n - 2 > 0 ? n - 2 : 0);
        snprintf(m, sizeof m, "Block %d (%c) taken out of the song line", at + 1, k); scr_toast(m, t);
        app_log("song: block %d (%c) taken out, line %s", at + 1, k, g_inf.order);
    }
}

static void press_settings(int b, double t)
{
    int d = b == B_RIGHT ? 1 : b == B_LEFT ? -1 : 0;
    char m[160];
    if (S.pop == 3) {   /* the button test: Start and Select together leave */
        if ((b == B_START && S.btn_held[B_SELECT]) || (b == B_SELECT && S.btn_held[B_START])) { S.pop = 0; memset(S.btn_held, 0, sizeof S.btn_held); return; }
        S.btn_held[b] = 1; S.btn_seen[b] = 1;
        return;
    }
    if (b == B_UP) { S.setup_row = (S.setup_row + SET_COUNT - 1) % SET_COUNT; return; }
    if (b == B_DOWN) { S.setup_row = (S.setup_row + 1) % SET_COUNT; return; }
    switch (S.setup_row) {
    case SET_PADVOL:
        if (d) { float v = (float)((floor(app.pad_vol * 20.0 + 0.5) + d) / 20.0); app_set_pad_volume(v < 0 ? 0 : v > 1.5f ? 1.5f : v); }
        break;
    case SET_TEXT:
        if (d) { int k = (app.style * 3 + app.size + d + 6) % 6; app_set_text(k / 3, k % 3); }
        break;
    case SET_SLIDES:
        if (d) app_set_slides((app.slide_i + d + 6) % 6);
        break;
    case SET_SAVE:
        if (b == B_A) { app_save(m, sizeof m); scr_toast(m, t); }
        break;
    case SET_BUTTONS:
        if (b == B_A) { S.pop = 3; memset(S.btn_seen, 0, sizeof S.btn_seen); memset(S.btn_held, 0, sizeof S.btn_held); }
        break;
    case SET_QUIT:
        if (b == B_A) app_quit();
        break;
    default: break;
    }
}


void scr_draw(UiCanvas *c, int s, double t)
{
    tick(t);
    ui_fill(c, 0, 0, 320, 240 - scr_top_h(), C_BG);
    if (s == S_PADS && S.pop == 1) { draw_padfx(c); return; }
    if (s == S_PADS && S.pop == 10) { draw_fit(c); return; }
    if (s == S_SONG && S.pop >= 7) { draw_cells(c); return; }
    switch (s) {
    case S_PADS: draw_pads(c); break;
    case S_BAND: draw_band(c, t); break;
    case S_CATCHES: draw_catches(c); break;
    case S_SONG: draw_song(c); break;
    case S_COMPOSE: draw_compose(c, t); break;
    case S_DRUMS: draw_drums(c, t); break;
    case S_SETTINGS: draw_settings(c, t); break;
    case S_MEDIA: draw_media(c, t); break;
    default: break;
    }
}

int scr_anim(int s, double t)
{
    int st = stepnow(t);
    tick(t);
    switch (s) {
    case S_PADS: return S.have && (S.ps.running || S.ps.pads_queued) ? (int)floor(S.heard) : -1;   /* waiting, playing, the bar and beat */
    case S_CATCHES: return S.have ? S.ps.listening + 1 : -1;
    case S_SONG: return S.have && S.ps.song_on ? S.ps.item * 2 + 1 : 0;
    case S_SETTINGS: return S.pop == 3 ? -1 : (int)(t / 30);   /* the battery */
    case S_BAND: return S.have && S.ps.band_on ? (int)floor(S.heard * 2) : -1;   /* the notes scroll by half steps */
    case S_COMPOSE: return (S.have && S.ps.listening == MD_SCRATCH ? (int)floor(S.heard) + 1 : 0) * 2 + (S.comp.flash >= 0);
    case S_DRUMS: return S.dm.on ? st : -1;
    case S_MEDIA: { MediaState ms; media_state(&ms); return ms.on ? (int)(ms.pos * 2) * 8 + ms.paused * 4 + ms.seeking * 2 + ms.error + ms.index * 7919 : ms.error; }
    default: return -1;
    }
}

void scr_draw_popups(UiCanvas *c, int s, double t)
{
    int bh = body_h();
    if (s == S_CATCHES && S.pop == 2) draw_catch_pop(c);
    if (s == S_PADS && S.pop == 4) draw_rec_pop(c);
    if (s == S_SONG && S.pop == 5) draw_add_pop(c);
    if (s == S_SONG && S.pop == 6) draw_sec_pop(c);
    if (s == S_SONG && S.pop == 8) draw_cells_pop(c);
    if (s == S_SONG && S.pop == 9) draw_swap_pop(c);
    if (s == S_COMPOSE && S.pop == 11) draw_comp_pop(c);
    if (scr_toast_on(t)) {
        int w = ui_text_w(th.body, S.toast) + 12, h = ui_lh(th.body) + 4;
        if (w > 312) w = 312;
        ui_round(c, (320 - w) / 2, bh - h - 5, w, h, 3, C_YEL);
        ui_text_fit(c, (320 - w) / 2 + 6, bh - h - 3, w - 12, th.body, C_BLACK, S.toast);
    }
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

void scr_release(int s, int b, double t)
{
    (void)t;
    if (s == S_SETTINGS && S.pop == 3 && b >= 0 && b < B_COUNT) { S.btn_held[b] = 0; scr_ver++; }
}

/* the part being composed, for the menu */
int scr_comp_part(void) { return S.comp.part; }
void scr_comp_set_part(int p) { S.comp.part = (p + 3) % 3; scr_ver++; }
const char *scr_part_name(int p) { return PARTS[(p + 3) % 3]; }
