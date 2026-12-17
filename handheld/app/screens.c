/* screens.c: see screens.h. Pads, Catches, Song and Settings work on your song (app.h); Band, Compose, Drums and
 * Media are the screen test's port of the mock-up (handheld/mockup/index.html), with its made-up music, until their
 * phases come. Layouts follow the text size, so larger text shows fewer rows (the lists scroll) and shorter labels. */
#include "screens.h"
#include "app.h"
#include "media.h"
#include "effects.h"
#include <math.h>
#include <stdarg.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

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

int scr_top_h(void) { return 19; }   /* the restyle: 17 px of gold and a 2 px maroon line, whatever the text size */
int scr_hint_h(void) { return 14; }
int scr_row_h(void) { return ui_lh(th.body) + 3; }
int scr_box_title_h(void) { return ui_lh(th.title) + 6; }
static int body_h(void) { return 240 - scr_top_h() - scr_hint_h(); }

/* Text placed as Terry's mock-up places it: y is the top of a CSS line box lh high (the glyphs sit in its middle). */
static int dy(int f, int lh) { int d = lh - ui_lh(f); return d >= 0 ? d / 2 : -((1 - d) / 2); }
static int dtx(UiCanvas *c, int x, int y, int f, int lh, uint32_t col, const char *s) { return ui_text(c, x, y + dy(f, lh), f, col, s); }
static void dtx_r(UiCanvas *c, int xr, int y, int f, int lh, uint32_t col, const char *s) { ui_text_right(c, xr, y + dy(f, lh), f, col, s); }
static void dtx_c(UiCanvas *c, int x, int w, int y, int f, int lh, uint32_t col, const char *s)
{
    int tw = ui_text_w(f, s);
    if (tw > w) ui_text_fit(c, x, y + dy(f, lh), w, f, col, s);
    else ui_text(c, x + (w - tw) / 2, y + dy(f, lh), f, col, s);
}
static void dtx_fit(UiCanvas *c, int x, int y, int maxw, int f, int lh, uint32_t col, const char *s) { ui_text_fit(c, x, y + dy(f, lh), maxw, f, col, s); }
/* a panel: 1 px edge, 3 px corners */
static void panel(UiCanvas *c, int x, int y, int w, int h, uint32_t bg)
{
    ui_round(c, x, y, w, h, 3, C_EDGE);
    ui_round(c, x + 1, y + 1, w - 2, h - 2, 2, bg);
}
/* what's chosen: a 2 px cream outline */
static void chosen(UiCanvas *c, int x, int y, int w, int h) { ui_rframe(c, x, y, w, h, 2, C_CREAM); }
/* a meter segment: lit, or a 1 px outline */
static void seg(UiCanvas *c, int x, int y, int w, int h, int lit, uint32_t col, uint32_t off)
{
    if (lit) ui_fill(c, x, y, w, h, col);
    else ui_frame(c, x, y, w, h, 1, off);
}

/* ------------------------------------------------------------------ the mock-up's made-up music (Band, Compose, Drums, Media) */

enum { L_LEAD, L_RISE, L_GUITAR, L_ARP, L_ACOUSTIC, L_PAD, L_BASS, L_DRUMS, L_COUNT };
static const uint32_t LC[L_COUNT] = { 0xFFEC6A55, 0xFFE8907F, 0xFFF29A35, 0xFF6FC7B4, 0xFFD9B27A, 0xFFC79BD0, 0xFFA9C45C, 0xFFEBDDB8 };
static const char *LN[L_COUNT] = { "Lead", "Rising", "Guitar", "Arp", "Acoustic", "Pad", "Bass", "Drums" };
static const char *TNAME[S_COUNT] = { "PADS", "BAND", "CATCHES", "SONG", "COMPOSE", "DRUMS", "SETTINGS", "MEDIA", "CHORDS" };
static const char *TTITLE[S_COUNT] = { "Pads", "Band", "Catches", "Song", "Compose", "Drums", "Settings", "Media", "Chords" };
const char *scr_title(int s) { return TTITLE[(s + S_COUNT) % S_COUNT]; }
static const char *BTN4[4] = { "B", "Y", "X", "A" };   /* the face buttons, lowest note first */
#define NPART 6                  /* Compose's parts */
static const char *PARTS[NPART] = { "Bass", "Lead", "Drums", "Pad", "Arp", "Guitar" };
static const int PLAY[NPART] = { MD_LAY_BASS, MD_LAY_LEAD, MD_LAY_DRUMS, MD_LAY_PAD, MD_LAY_ARP, MD_LAY_GUITAR };   /* the band layer each plays as */

static struct {
    int sel, pop, popsel;        /* pop: 0 none, 1 pad settings, 2 a catch, 3 the button test, 4 record into a section,
                                    5 add a block to the song line, 6 a section's bars, 7 its grid of cells, 8 what to do
                                    with the picked cells, 9 the pads to swap them for, 10 making a pad fit another */
    int sure; double sure_t;     /* a second press needed (1 delete the pad, 2 undo the last take, 3 reset its sound, 10 + row in a popup), as the phone's "Sure? Tap again" */
    int bar;                     /* the bar picked in a section (popup 6) */
    struct { char sec; int bar, row, bar0, row0, sel, padsel, from, nf, ne, nsw, turned; } cg;   /* the grid (7): the cursor,
                                    the first bar and row shown; picked cells with a pad in, empty ones, ones that can be
                                    swapped, and whether those all play turnarounds; from: the bar Start played from */
    MdCell pick[512]; int npick; /* the picked cells, in the order picked (CELLSEL) */
    struct { int pad, ref, len_i; } fit;   /* the fitting sheet (popup 10): the pad, the pad it fits to (-1: not picked) */
    int move, move_from;         /* moving a pad (Terry, 10 December): picked up from move_from, now over sel */
    char toast[160]; double toast_t, toast_len;   /* toast_len: how long it shows (1.6 s, longer for a mastered copy saved) */
    struct { int inited, row, catch_len, off[8], solo, focus, cell; float mix[8]; unsigned msgs; } band;
    struct { int part, which, lsel, from, have0; MdSound was; } snd;   /* Part sound (pop 12) and its list (14), Band effects (13):
                                    the part (MdLayer), which list (1: the guitar's "played on"), where effects was opened from,
                                    the sound as it was loaded (Put back) */   /* Band: mix, off and solo by MdLayer; row: the column picked, focus 1: the energy and strip (cell) */
    struct { int sel; } cat;
    struct { int area, sel, ssel; char loop; } song;   /* loop: the section looping, 0 for the song */
    struct { int part, cur, oct, len, flash, r2, r2_used; double ft; } comp;   /* Compose: the part, the cursor (a step), octave, note length; R2 held (delete) */
    struct { int row; MdDrumState st; } dm;   /* Drums: the row picked, and the drum machine as it is (scr_poll) */
    struct { int sel, under, scanned, video_was; double osd_t, ended_t; } media;   /* Media: the picked file, under the band */
    int setup_row;
    int last_bar;
    MdPlayerState ps; int have;  /* the player, read once a frame (scr_poll) */
    double heard;                /* the clock's step heard now */
    /* the level meters (md_player_meters), read about 20 times a second: mtick counts the readings */
    int mtick; double mt;
    unsigned char hist[16][11];  /* each pad's last 11 readings, 0..4 segments (the tile's meter) */
    unsigned char wave[16][102]; /* each pad's loop as heard, 102 columns, half-heights 0..28 (Pad sound's picture) */
    short wcol[16];              /* the column written last (-1: none yet this time round) */
    float blv[8];                /* each band layer's level, 0..1, held and falling (Band's columns) */
    int btn_held[B_COUNT], btn_seen[B_COUNT];
} S;

/* the composition being written (Compose) */
#define CMAX 4096                /* notes in a composition */
typedef struct { int part, s, m, len, x; } CNote;   /* part: PARTS[]; drums: m is MD_DRUM_*, x a tom's pitch */
static struct {
    int n; CNote ev[CMAX];
    int nu; struct { int n, bars, chords, own[16]; CNote *ev; } undo[24];   /* up to 24 earlier versions */
    int bars, chords, with, mode, win[NPART], snd[NPART], saved, with_set;
    int own[16], has_own;        /* your own chords (CP.chords 99): root * 2 + minor, a bar each */
    int dset, cpy, from;         /* drums: the kit or the toms; how much Copy takes; which catch "Start from" offers */
    MdFxChain fx[8];             /* each part's effects (Build 6.6), by MdLayer: heard as it's written, saved with it */
} CP;
static int g_comp_only = -1;   /* comp_json: only this part (the Effects page hearing it alone), -1 all */
/* what Copy took (Compose and Edit notes share it): notes as heard, from the start of what was copied */
typedef struct { int lay, rel, m, d, drum; } ClipNote;
static struct { int n, len, off, one; ClipNote *ev; char what[48]; } CLIP;

/* the Chords screen (Build 5.9): its settings, the chord sounding, R1's radial, recording into Compose */
enum { CX_SWAP, CX_DOM7, CX_7TH, CX_9TH, CX_SUS4, CX_6TH, CX_DIM, CX_AUG, CX_COUNT };   /* the radial's changes */
enum { PM_PLAY, PM_SLOW, PM_MED, PM_FAST, PM_UP, PM_DOWN, PM_UPDOWN, PM_RANDOM, PM_REPEAT, PM_DRONE, PM_COUNT };   /* play modes */
#define NCPART 6                 /* its sounds: pad, guitar, acoustic, lead, bass, arp */
typedef struct { int root, n, iv[5], deg, hi; char name[16], roman[16]; } Chord;   /* root 0-11, intervals from it */
static struct {
    int inited, key, scale, oct, inv, vl, part, mode, rate;   /* the settings (key and scale start as the song's) */
    char inst[NCPART][10];       /* each sound's instrument, as the phone names it ("organ", "gm:48") */
    int r1;                      /* R1 held: the face buttons play V, vi, vii° and I an octave up */
    int r2, r2_used; double r2_t0;   /* R2 held; a D-pad press used it (the octave) */
    int held[B_COUNT];
    int btn, btn_idx;            /* the button whose chord is sounding, and its chord (0-7), -1 none */
    int tag, tagn;               /* its notes' tag (md_note_tag), and the last tag given */
    int arp, arp_i, arp_last; double arp_t;   /* an arpeggio or repeat going: its next note and when (engine time) */
    int arp_grid; double grid0;  /* the clock running: arp notes after the first fall on its steps (grid0: engine time of step 0) */
    double t_on; float rel_tc; int rel_wait;  /* when the chord started (engine time); let go of too soon: let go at t_on + 0.1 */
    int notes[5], nnotes, prev[5], nprev;     /* the chord's notes; the last chord's (voice leading) */
    Chord cur; int cur_inv, have_cur;
    int rec_n;                   /* a take's chords so far (the REC chip) */
    int set_row;                 /* the settings panel's row, kept for next time */
    /* Build 6.4, HiChord-style: Y X A B play I-IV (R1 held: V-I hi); the D-pad is the joystick, a change while held */
    int nmode;                   /* the buttons play: 0 chords, 1 the scale's notes one at a time (Notes mode) */
    int js_ok[B_COUNT];          /* a D-pad button pressed on its own (not with L2 or R2): it counts for the joystick */
    int js_pend; double js_t;    /* the joystick moved while a chord sounds: it's played again once it settles */
    int cur_change;              /* the change the sounding chord was played with */
    int l2, l2_used; double l2_t0;   /* L2 held (the sound: D-pad), used; tapped alone: chords or notes */
    int ntag[B_COUNT], nm[B_COUNT]; double nt_on[B_COUNT];   /* Notes: each face button's note (its tag), held on */
    int nrel[B_COUNT];           /* a note let go of too soon: let go at nt_on + 0.1 */
    int note_m, have_note;       /* the last note played (for the screen) */
} CH;
/* a Chords take (batch 1, after Build 5.9): every note played while recording, with when it started and stopped, so it
   can go round as a loop, be kept as a catch (and put on a free pad), or give its chords to Compose */
#define TKMAX 2048
typedef struct { double on, off; float v, d; int m, tag, part; char inst[10]; } TkNote;   /* d: a set length in steps (arps), 0 held */
typedef struct { double on; int root, minor; char name[16]; } TkChord;
static struct {
    int on, clock, have, kept, n, nc, zero, bars, looping, step0, played, pad, ci;   /* step0: the clock's step at t0; played: bars played; ci: the catch kept */
    double t0, ss, t_end;        /* engine time of the clock's step 0 (or the first note), seconds a step, when it stopped */
    char kept_name[32];
    TkNote ev[TKMAX];
    TkChord ch[128];
} TK;
/* takes played on Chords while a section was being recorded: they go into it when the recording stops */
static struct { int on, pad, ci, step, bars; char sec; } TKSEC[4];   /* pad -1: every pad was full, so it goes in from catch ci */
static void ch_leave(void);
static void tk_add(int m, double steps, float v, double at);
static void tk_off(int tag, double now);
static void tk_drop(void);
static void tk_finish(double t, int quiet);
static double g_tnow;            /* the screen's time at the last poll (for toasts from where it isn't passed) */
static void hold_tick(double t);
static void hold_end(double t);
static void bounce_tick(double t);
static void ch_init(void);
static void ch_tick(void);
static void ch_context(char *o, size_t n);
static void ch_stop(float tc);

void scr_toast(const char *msg, double t) { snprintf(S.toast, sizeof S.toast, "%s", msg); S.toast_t = t; S.toast_len = 1.6; scr_ver++; }
static void scr_toast_long(const char *msg, double t) { scr_toast(msg, t); S.toast_len = 6; }
/* things that throw work away need a second press within 2.5 s (the phone's "Sure? Tap again") */
static int confirmed(int code, double t)
{
    if (S.sure == code && t - S.sure_t <= 2.5) { S.sure = 0; return 1; }
    S.sure = code; S.sure_t = t;
    return 0;
}
int scr_toast_on(double t) { return S.toast[0] && t - S.toast_t < (S.toast_len > 0 ? S.toast_len : 1.6); }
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
    if (S.pop == 20) fxp_close();
    if (S.pop) { S.pop = 0; scr_ver++; }
    CH.r1 = 0;
    S.sure = 0;
    if (S.move) { S.move = 0; S.sel = S.move_from; scr_ver++; }
}
int scr_is_mockup(int s) { (void)s; return 0; }

static void real_init(void);
static void no_song(UiCanvas *c, int bh);
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static MdSongInfo g_inf;
void scr_init(void)
{
    memset(&S, 0, sizeof S);
    S.band.catch_len = 4; S.band.solo = -1;
    S.comp.cur = 0; S.comp.len = 2; S.comp.flash = -1;
    CP.bars = 4; CP.with = -1; CP.snd[1] = 5; CP.snd[4] = 2;   /* 4 bars, a plucked lead, a square arp (as the band) */
    { int l; for (l = 0; l < 8; l++) md_fx_chain_init(&CP.fx[l]); }   /* no effects */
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
    int before = 0, from, j, put = 0;
    if (!app.player || !app.song) return 0;
    if (TK.on) tk_finish(g_tnow, 1);   /* a take going on on Chords ends first, and goes in with it */
    app_lock();
    md_player_state(app.player, &ps);
    if (!ps.recording) { app_unlock(); return 0; }
    sec = ps.rec_section; from = ps.rec_from;
    md_song_info(app.song, &g_inf);
    for (j = 0; g_inf.sections[j]; j++) if (g_inf.sections[j] == sec) before = g_inf.section_bars[j];
    k = md_player_record_take(app.player);   /* quick: the sound waits only for this and the swap below */
    app_unlock();
    r = 0;
    if (k) {
        r = md_take_bars(k);
        if (md_song_take_prepare(app.song, k)) r = -1;   /* the slow part, while the sound goes on */
        app_lock();
        if (r > 0 && md_song_take_commit(app.song, app.player, k)) r = -1;
        for (j = 0; j < 4 && r > 0; j++) if (TKSEC[j].on && TKSEC[j].sec == sec) {   /* Chords' takes, where they were played */
            int b0 = before + (int)floor((TKSEC[j].step - from) / 16.0);
            if ((TKSEC[j].pad >= 0 ? md_song_section_put_pad(app.song, sec, b0, TKSEC[j].bars, TKSEC[j].pad)
                                   : md_song_section_put_catch(app.song, sec, b0, TKSEC[j].bars, TKSEC[j].ci)) > 0) put++;
            app_log("record: Chords' take (%s %d) into %c from bar %d (%d bars)", TKSEC[j].pad >= 0 ? "pad" : "catch", TKSEC[j].pad >= 0 ? TKSEC[j].pad + 1 : TKSEC[j].ci + 1, sec, b0 + 1, TKSEC[j].bars);
        }
        md_song_info(app.song, &g_inf);
        md_player_state(app.player, &S.ps);
        app_unlock();
        md_take_free(k);
    }
    if (msg && n) {
        if (r > 0 && put) snprintf(msg, n, "Added %d bar%s to section %c, with your Chords", r, r == 1 ? "" : "s", sec);
        else if (r > 0) snprintf(msg, n, "Added %d bar%s to section %c", r, r == 1 ? "" : "s", sec);
        else if (r == 0) snprintf(msg, n, "Nothing recorded: no pads played");
        else snprintf(msg, n, "Couldn't keep the recording (out of memory)");
    }
    for (j = 0; j < 4; j++) if (TKSEC[j].sec == sec) TKSEC[j].on = 0;
    app_log("record: %s %c: %d bars", r >= 0 ? "stopped" : "failed", sec, r);
    if (r > 0) { int i; for (i = 0; g_inf.order[i]; i++) if (g_inf.order[i] == sec) { S.song.sel = i; break; } }
    scr_ver++;
    return r;
}

static void media_poll(double t);
static void band_init(void);
static char *snd_field(MdSound *o, int lay, int which);
/* a sampled sound chosen in Compose is got ready once it has stayed chosen a moment (not each one on the way past) */
static int g_want_code[NPART + 2];   /* one for each of Compose's parts, the band's and Chords' */
static double g_want_t[NPART + 2];
static void comp_want(int code, double t) { g_want_code[S.comp.part % NPART] = code >= MD_GM ? code : 0; g_want_t[S.comp.part % NPART] = t; }
/* a level as the meters show it: 0..1 from -30 dB to -3 dB (parts mostly peak between -25 and -5 dB) */
static float meter_norm(float x)
{
    float d;
    if (x < 1e-5f) return 0;
    d = (20.0f * log10f(x) + 30.0f) / 27.0f;
    return d < 0 ? 0 : d > 1 ? 1 : d;
}
static void meters_take(double t)
{
    float m[MD_METERS];
    int k;
    static int once;
    if (!once) { once = 1; for (k = 0; k < 16; k++) S.wcol[k] = -1; }
    if (t - S.mt < 0.05 && t >= S.mt) return;   /* about 20 a second */
    S.mt = t; S.mtick++;
    app_lock(); md_player_meters(app.player, m); app_unlock();
    for (k = 0; k < 16; k++) {
        int playing = S.have && (S.ps.pads_playing >> k & 1);
        float n = 0;
        MdPadInfo pi;
        MdCatchInfo ci;
        memmove(S.hist[k], S.hist[k] + 1, 10);
        if (playing && md_song_pad(app.song, k, &pi) && md_song_catch(app.song, pi.catch_index, &ci) && ci.loop_len > 0) {
            double pos = fmod(S.heard - S.ps.pad_start[k], ci.loop_len) / ci.loop_len;
            int col = (int)(pos * 102), j, h;
            n = meter_norm(m[MD_METER_PAD + k] * pi.fx.vol);
            h = (int)(n * 28 + 0.5f);
            if (pos < 0) col = 0;
            if (col > 101) col = 101;
            if (S.wcol[k] < 0 || S.wcol[k] == col) S.wave[k][col] = (unsigned char)h;
            else for (j = (S.wcol[k] + 1) % 102;; j = (j + 1) % 102) { S.wave[k][j] = (unsigned char)h; if (j == col) break; }
            S.wcol[k] = (short)col;
        } else S.wcol[k] = -1;
        S.hist[k][10] = (unsigned char)(playing ? (int)(n * 4 + 0.5f) : 0);
    }
    if (!S.band.inited) band_init();
    for (k = 0; k < 8; k++) {   /* the band's parts before their levels (the Band screen scales them by the level) */
        float g = S.band.off[k] || (S.band.solo >= 0 && S.band.solo != k) ? 0 : S.band.mix[k];
        float n = g > 0.001f ? meter_norm(m[MD_METER_LAY + k] / g) : 0;
        S.blv[k] = n > S.blv[k] * 0.82f ? n : S.blv[k] * 0.82f;
    }
}
static void am_tick(double t);
void scr_poll(double t)
{
    g_tnow = t;
    media_poll(t);
    { int p; for (p = 0; p <= NPART + 1; p++) if (g_want_code[p] && t - g_want_t[p] >= 0.6) { app_gm_want(g_want_code[p]); g_want_code[p] = 0; } }
    S.have = 0;
    if (!app.player) return;
    app_lock(); md_player_state(app.player, &S.ps); md_player_dm_state(app.player, &S.dm.st); S.heard = app_heard_step(&S.ps); app_unlock();
    S.have = 1;
    ch_tick();   /* Chords' arpeggio, a little ahead */
    hold_tick(t);   /* a note button held in Compose */
    bounce_tick(t);   /* the song being recorded to a file */
    if (app.song) { meters_take(t); am_tick(t); }
    if (app.gm) {   /* Compose's sampled sound says "(loading)" until it's ready */
        static int was = -1;
        int c = CP.snd[S.comp.part % NPART], r = c >= MD_GM ? md_gm_ready(c) : 1;
        if (S.pop == 12 || S.pop == 14) {   /* Part sound's sampled ones say "getting it ready" until they are */
            MdSound o;
            const char *f;
            md_song_sound(app.song, &o);
            f = snd_field(&o, S.snd.part, 0);
            if (f && md_gm_code(f) >= MD_GM) r = r * 2 + md_gm_ready(md_gm_code(f));
            if (S.snd.part == MD_LAY_GUITAR && md_gm_code(o.tone) >= MD_GM) r = r * 2 + md_gm_ready(md_gm_code(o.tone));
        }
        if (r != was) { was = r; scr_ver++; }
    }
    if (S.ps.recording == 3) {   /* finished by itself (its loops, or the song started): keep it */
        char m[96];
        scr_rec_finish(m, sizeof m);
        scr_toast(m, t);
    }
}

/* what the top bar shows that changes (recording) */
long scr_top_key(void)
{
    unsigned long k = S.have && S.ps.recording ? (unsigned long)(S.ps.recording * 7919L + S.ps.rec_bars * 31L + S.ps.rec_section) : 0;
    k = k * 31 + (unsigned long)S.pop + 1;
    k = k * 3 + (unsigned long)scr_comp_editing();
    if (S.pop == 1) k = k * 17 + (unsigned long)S.sel;
    if (S.pop == 12 || S.pop == 14) {   /* Part sound: the part, its level, and whether it's playing or resting */
        MdBandInfo bi;
        int l = S.snd.part & 7;
        bi.layers = 0;
        if (app.player && S.have && S.ps.band_on) { app_lock(); md_band_info(md_player_band_get(app.player), &bi); app_unlock(); }
        k = ((k * 17 + (unsigned long)l) * 23 + (unsigned long)(S.band.mix[l] * 20 + 0.5f)) * 64 + (unsigned long)(S.band.off[l] + 2 * (S.band.solo + 1) +
            16 * (S.have && S.ps.band_on) + 32 * (bi.layers >> l & 1));
    }
    if (S.have && S.ps.running) k = k * 4099 + (unsigned long)floor(S.heard / 4);   /* the bar and beat */
    k = k * 211 + (unsigned long)(CH.key * 16 + CH.scale);   /* Chords' own key */
    return (long)((k * 7 + (unsigned long)g_inf.key) & 0x3FFFFFFFul);
}


static void tick(double t)
{
    if (S.comp.flash >= 0 && t - S.comp.ft > 0.25) { S.comp.flash = -1; scr_ver++; }
}

/* ------------------------------------------------------------------ pieces */

static uint32_t lc(int l) { return LC[l]; }

void scr_box(UiCanvas *c, int x, int y, int w, int h, const char *title)
{
    ui_fill(c, x + 3, y + h, w - 3, 3, 0x88000000u);
    panel(c, x, y, w, h, C_PANEL);
    if (title) {   /* a maroon band, as the screen names in the top bar */
        int tt = scr_box_title_h();
        ui_round(c, x + 1, y + 1, w - 2, tt - 3, 2, C_MAROON);
        ui_fill(c, x + 1, y + tt - 6, w - 2, 4, C_MAROON);
        ui_text_fit(c, x + 6, y + 3, w - 12, th.title, C_CREAM, title);
    }
}

/* stars, gold for each one it has: returns the width */
static int stars_draw(UiCanvas *c, int x, int y, int f, int n, int draw)
{
    int k, w = 0;
    for (k = 0; k < 5; k++) {
        if (draw) ui_text(c, x + w, y, f, k < n ? C_GOLD : C_DASH, k < n ? UI_STAR : UI_STAR0);
        w += ui_text_w(f, UI_STAR);
    }
    return w;
}
void scr_rows(UiCanvas *c, const Row *r, int n, int sel, int x, int y, int w, int h)
{
    int rh = scr_row_h(), vis = h / rh, first = 0, i, ty = (rh - ui_lh(th.body) + 1) / 2;
    if (vis < 1) vis = 1;
    if (sel >= vis) first = sel - vis + 1;
    for (i = first; i < n && i < first + vis; i++) {
        const Row *o = &r[i];
        int yy = y + (i - first) * rh, s = i == sel, xl = x + 5, xr = x + w - 5, vw = 0;
        if (i > first && !s && i - 1 != sel) ui_fill(c, x + 4, yy, w - 8, 1, C_SEGOFF);   /* a faint line between rows */
        if (s) { ui_round(c, x, yy, w, rh, 3, C_ACTIVE); chosen(c, x, yy, w, rh); }
        if (o->dot) {
            int rr = ui_lh(th.body) >= 18 ? 4 : 3;
            if (o->dot == 1) ui_disc(c, xl + rr, yy + rh / 2, rr, o->col);
            else ui_ring(c, xl + rr, yy + rh / 2, rr, o->col);
            xl += 2 * rr + 5;
        }
        if (o->stars) xl += stars_draw(c, xl, yy + ty, th.body, o->stars - 1, 1) + 5;
        if (o->lvl >= 0) {   /* a level, in segments */
            int bw = 30 + 8 * g_size, bh = 4 + g_size, k, sw = (bw + 2) / 10;
            for (k = 0; k < 10; k++) ui_fill(c, xr - bw + k * sw, yy + (rh - bh) / 2, sw - 2, bh, k < o->lvl ? (o->col ? o->col : C_GOLD) : C_SEGOFF);
            vw = bw;
        } else if (o->ndots) {
            int k, rr = ui_lh(th.body) >= 18 ? 4 : 3;
            for (k = 0; k < o->ndots; k++) ui_disc(c, xr - rr - k * (2 * rr + 4), yy + rh / 2, rr, o->dots[o->ndots - 1 - k]);
            vw = o->ndots * (2 * rr + 4);
        } else if (o->vstars) { vw = stars_draw(c, 0, 0, th.body, 0, 0); stars_draw(c, xr - vw, yy + ty, th.body, o->vstars - 1, 1); }
        else if (o->v) vw = ui_text_right(c, xr, yy + ty, th.body, s ? C_CREAM : C_GOLD, o->v);
        {
            int room = xr - xl - (vw ? vw + 6 : 0), lw = ui_text_fit(c, xl, yy + ty, room, th.body, C_CREAM, o->l);
            if (o->sub && room - lw - 6 > 12) ui_text_fit(c, xl + lw + 6, yy + ty, room - lw - 6, th.body, C_DIM, o->sub);
        }
    }
    if (n > vis) {   /* a thin scroll bar */
        int bh = h * vis / n, by = y + (h - bh) * first / (n - vis);
        ui_fill(c, x + w + 1, y, 2, h, C_SEGOFF);
        ui_fill(c, x + w + 1, by, 2, bh, C_GOLD);
    }
}
/* rows in a panel (the lists on Catches, Song, Settings, Media) */
static void list_panel(UiCanvas *c, const Row *r, int n, int sel, int x, int y, int w, int h)
{
    panel(c, x, y, w, h, C_PANEL);
    scr_rows(c, r, n, sel, x + 3, y + 2, w - 10, h - 4);
}
/* a panel's name, small and dim in capitals, as "ENERGY" on Band */
static void panel_label(UiCanvas *c, int x, int y, const char *s) { dtx(c, x, y, F_B9B, 11, C_DIM, s); }

static Row row(const char *l, const char *v) { Row r; memset(&r, 0, sizeof r); r.l = l; r.v = v; r.lvl = -1; return r; }

/* hints: items separated by '|', each drawn whole or not at all */
/* The bottom bar: items separated by '|'. In each, what's between UI_EM and UI_EN is a button, drawn as a small black
   badge with gold letters (round for one letter); the rest is its words. The items are spread across the bar; those
   that don't fit are left off the end. */
static int hint_item(UiCanvas *c, int x, int y, const char *s, int draw)
{
    int x0 = x;
    while (*s) {
        if (*s == 0x0e) {   /* a button */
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
static void hints(UiCanvas *c, int y, const char *h)
{
    char item[12][96];
    int n = 0, w[12], total = 0, k, x, gap;
    ui_fill(c, 0, y, 320, scr_hint_h(), C_MAROON);
    while (*h && n < 12) {
        int m = 0;
        while (h[m] && h[m] != '|' && m < 95) { item[n][m] = h[m]; m++; }
        item[n][m] = 0;
        h += m; if (*h == '|') h++;
        w[n] = hint_item(c, 0, 0, item[n], 0);
        if (total + w[n] + (n ? 8 : 0) > 312) break;
        total += w[n] + (n ? 8 : 0);
        n++;
    }
    if (!n) return;
    gap = n > 1 ? (312 - (total - 8 * (n - 1))) / (n - 1) : 0;
    if (gap > 40) gap = 40;
    x = 4;
    for (k = 0; k < n; k++) { hint_item(c, x, y + 1, item[k], 1); x += w[k] + gap; }
}

/* the four face buttons as a diamond: X on top, Y left, A right, B below. Returns its height. */
static int diamond(UiCanvas *c, int x, int y, const char *lab[4], int hot[4], int *wout)
{
    int pw = 0, ph = 15, i;
    for (i = 0; i < 4; i++) { int w = ui_text_w(F_B10S, lab[i]) + 24; if (w > pw) pw = w; }
    for (i = 0; i < 4; i++) {
        int px, py, bx;
        if (i == 0) { px = x + pw / 2 + 2; py = y + 2 * ph + 4; }        /* B below */
        else if (i == 1) { px = x; py = y + ph + 2; }                      /* Y left */
        else if (i == 2) { px = x + pw / 2 + 2; py = y; }                  /* X on top */
        else { px = x + pw + 4; py = y + ph + 2; }                         /* A right */
        if (hot[i]) ui_round(c, px, py, pw, ph, 3, C_AMBER); else panel(c, px, py, pw, ph, C_PANEL);
        bx = px + 3;
        ui_round(c, bx, py + 2, 11, 11, 3, C_BADGE);
        ui_text(c, bx + (11 - ui_text_w(F_B8B, BTN4[i])) / 2, py + 2 + dy(F_B8B, 11), F_B8B, C_GOLD, BTN4[i]);
        ui_text_fit(c, bx + 14, py + dy(F_B10S, 15), pw - 19, F_B10S, hot[i] ? C_DARK : C_CREAM, lab[i]);
    }
    if (wout) *wout = 2 * pw + 4;
    return 3 * ph + 4;
}

/* ------------------------------------------------------------------ the top bar */

/* "D minor", "A dorian": the song's key as the phone says it */
static void key_name(char *o, size_t n)
{
    static const char *const NOTE[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const char *sc = g_inf.scale;
    const char *say = !strcmp(sc, "aeolian") || !strcmp(sc, "minor") ? "minor" : !strcmp(sc, "ionian") || !strcmp(sc, "major") ? "major"
                    : !strcmp(sc, "harmonic") ? "harmonic minor" : sc;
    snprintf(o, n, "%s %s", NOTE[((g_inf.key % 12) + 12) % 12], say);
}
static void pad_context(char *o, size_t n);
static int in_padsound(int cur) { return cur == S_PADS && S.pop == 1 && app.song; }
static int in_partsound(int cur) { return cur == S_BAND && (S.pop == 12 || S.pop == 14) && app.song && app.player; }
static void part_context(char *o, size_t n);
static void edit_context(char *o, size_t n);
static int g_top_load;   /* the load the top bar shows (the Effects page's panel shows the same) */
void scr_draw_top(UiCanvas *c, int cur, int load)
{
    char ctx[96], pct[16];
    int k, lit = (load + 5) / 10;
    g_top_load = load;
    const char *name = in_padsound(cur) ? "EDIT PAD" : in_partsound(cur) ? "PART SOUND" : cur == S_BAND && S.pop == 13 ? "EFFECTS" : cur == S_BAND && S.pop == 18 ? "BAND STYLE"
                     : cur == S_COMPOSE && scr_comp_editing() ? "EDIT NOTES" : cur == S_CHORDS && S.pop == 16 ? "CHORD SET" : TNAME[cur];
    ui_fill(c, 0, 0, 320, 17, C_GOLD);
    ui_fill(c, 0, 17, 320, 2, C_MAROON);
    ui_round(c, 3, 2, 70, 13, 2, C_MAROON);
    dtx_c(c, 3, 70, 2, F_B11B, 13, C_CREAM, name);
    /* the load: its number and ten segments */
    snprintf(pct, sizeof pct, "LOAD %d%%", load);
    dtx_r(c, 262, 3, F_B9B, 11, C_DARK, pct);
    if (lit > 10) lit = 10;
    for (k = 0; k < 10; k++) seg(c, 266 + 5 * k, 4, 4, 9, k < lit, k >= 8 ? 0xFFA02A1Cu : C_DARK, C_DARK);
    if (S.have && S.ps.recording) {   /* recording: a red chip says so */
        char r[64];
        int rw;
        if (S.ps.recording == 1) snprintf(r, sizeof r, UI_DOT " REC %c " UI_MID " play a pad", S.ps.rec_section);
        else if (S.ps.rec_limit) snprintf(r, sizeof r, UI_DOT " REC %c " UI_MID " bar %d of %d", S.ps.rec_section, S.ps.rec_bars, S.ps.rec_limit);
        else snprintf(r, sizeof r, UI_DOT " REC %c " UI_MID " %d bar%s", S.ps.rec_section, S.ps.rec_bars, S.ps.rec_bars == 1 ? "" : "s");
        rw = ui_text_w(F_B11S, r) + 8;
        if (rw > 216 - 78) rw = 216 - 78;
        ui_round(c, 78, 2, rw, 13, 2, C_RED);
        dtx_fit(c, 82, 2, rw - 8, F_B11S, 13, C_DARK, r);
        return;
    }
    if (scr_is_mockup(cur)) snprintf(ctx, sizeof ctx, "mock-up: plays nothing yet");
    else if (!app.song) snprintf(ctx, sizeof ctx, "Hold L1: screens");
    else if (in_padsound(cur)) pad_context(ctx, sizeof ctx);
    else if (in_partsound(cur)) part_context(ctx, sizeof ctx);
    else if (cur == S_COMPOSE && scr_comp_editing()) edit_context(ctx, sizeof ctx);
    else if (cur == S_CHORDS) ch_context(ctx, sizeof ctx);
    else {
        char kn[32];
        key_name(kn, sizeof kn);
        if ((cur == S_PADS || cur == S_SONG) && S.have && S.ps.running)
            snprintf(ctx, sizeof ctx, "%.0f BPM " UI_MID " %s " UI_MID " bar %d.%d", app.bpm, kn, (int)floor(S.heard / 16) + 1, (int)floor(S.heard / 4) % 4 + 1);
        else snprintf(ctx, sizeof ctx, "%.0f BPM " UI_MID " %s", app.bpm, kn);
    }
    dtx_fit(c, 80, 2, 218 - 80, F_B11S, 13, C_DARK, ctx);
}

/* ------------------------------------------------------------------ the mock-up screens */

/* ------------------------------------------------------------------ Band: the composer and band brain (md_band.h) */

static const int LMAP[L_COUNT] = { MD_LAY_LEAD, MD_LAY_RISE, MD_LAY_GUITAR, MD_LAY_ARP, MD_LAY_ACOUSTIC, MD_LAY_PAD, MD_LAY_BASS, MD_LAY_DRUMS };
static const char *GROOVE_NAME[MD_GROOVE_COUNT] = { "Straight", "Laid back", "Pushing", "Swung", "Shuffle" };
static const float GROOVE_SWING[MD_GROOVE_COUNT] = { 0, 0.12f, 0, 0.5f, 0.95f };

/* the levels heard: st.mix, 0 for a part switched off, or every other part when one plays alone (layerLevel) */
static void band_levels(void)
{
    float m[8];
    int k;
    for (k = 0; k < 8; k++) m[k] = S.band.off[k] || (S.band.solo >= 0 && S.band.solo != k) ? 0 : S.band.mix[k];
    md_player_band_levels(app.player, m);
}
/* Auto mix (js/22-mix.js's mixTick), ten times a second: it listens to each band part that's playing and rides its level
   so that none overpowers the rest (a driven guitar is far louder than a bass at the same level). Each part goes toward
   the average, plus its style's offset, plus your slider; about 2 dB a second, quicker when far off; cuts to 18 dB,
   boosts to 12. While the lead plays, the busy parts step back a little (make room for the lead). */
static const float AM_BAL[MD_AUTOMIX_COUNT][8] = {   /* drums, bass, pad, arp, guitar, lead, rising, acoustic */
    { 0, -1, -5, -6, -3, 1, -3, -2 }, { -1, -2, -7, -8, -5, 3, -5, -4 }, { 1, 0, -8, -9, 0, 0, -4, -3 },
    { 2, 1, -6, -4, -6, -1, -4, -6 }, { -2, -1, -2, -5, -4, 0, -1, -2 }, { -2, 0, -4, -6, -3, 0, -3, -1 },
    { 0, -1, -4, -6, -3, -1, -4, -2 }, { 0, 0, 0, 0, 0, 0, 0, 0 } };
static const float AM_ROOM[MD_AUTOMIX_COUNT] = { 3, 5, 3, 3, 2, 2, 3, 0 };
static const char *const AM_NAME[MD_AUTOMIX_COUNT] = { "Balanced", "Lead out front", "Heavy", "Club", "Wide and cinematic", "Warm and lo-fi", "Under the game", "Just my faders" };
static const char *const AM_SHORT[MD_AUTOMIX_COUNT] = { "Balanced", "Lead", "Heavy", "Club", "Wide", "Warm", "Game", "Faders" };
static const char *const AM_DESC[MD_AUTOMIX_COUNT] = {
    "everything clear and even, lead a touch forward", "the melody leads; everything else makes space",
    "big drums and guitars, solid bass, pads tucked away", "kick and bass up front, tight and punchy",
    "pads fill the room", "drums sit back, cosy and close", "sits behind the action, quieter",
    "evens out how loud the parts are; your sliders decide the rest" };
static struct { float L[8], g[8], put[8]; double last[8], t; } AMX;
static void am_tick(double t)
{
    static const float MIX_DEF[8] = { 0.8f, 0.75f, 0.5f, 0.35f, 0.55f, 0.7f, 0.7f, 0.7f };
    float p[8], heard[8], trim[8];
    MdBandSet bs;
    int k, act[8], na = 0, change = 0;
    double M = 0;
    if (t - AMX.t < 0.1 && t >= AMX.t) return;
    AMX.t = t;
    app_lock(); md_player_lay_loudness(app.player, p); md_band_get(md_player_band_get(app.player), &bs); app_unlock();
    for (k = 0; k < 8; k++) {
        heard[k] = S.band.off[k] || (S.band.solo >= 0 && S.band.solo != k) ? 0 : S.band.mix[k];
        if (p[k] > 2e-6f && heard[k] > 0) { AMX.L[k] = AMX.L[k] <= 0 || t - AMX.last[k] > 1.5 ? p[k] : AMX.L[k] * 0.82f + p[k] * 0.18f; AMX.last[k] = t; }
        act[k] = heard[k] > 0 && AMX.L[k] > 0 && t - AMX.last[k] < 1.2 && t >= AMX.last[k];
    }
    if (bs.am_on && bs.am_preset >= 0 && bs.am_preset < MD_AUTOMIX_COUNT) {
        const float *bal = AM_BAL[bs.am_preset];
        float room = bs.am_room && act[MD_LAY_LEAD] ? AM_ROOM[bs.am_preset] * 0.5f : 0, S1 = bs.am_strength, x[8];
        for (k = 0; k < 8; k++) if (act[k]) {   /* how loud it is (with its slider), against where its style and slider put it */
            int carve = k == MD_LAY_PAD || k == MD_LAY_ARP || k == MD_LAY_GUITAR || k == MD_LAY_RISE || k == MD_LAY_ACOUSTIC;
            x[k] = 10.0f * log10f(AMX.L[k]) - 20.0f * log10f(heard[k] / MIX_DEF[k]) - bal[k] + (carve ? room : 0);
            M += x[k]; na++;
        }
        if (na) M /= na;
        for (k = 0; k < 8; k++) if (act[k]) {
            float want = clampf((float)(M - x[k]) * S1, -18, 12), err = want - AMX.g[k], rate = 0.2f + fabsf(err) * 0.04f;
            AMX.g[k] += clampf(err, -rate, rate);
        }
    } else for (k = 0; k < 8; k++) AMX.g[k] = 0;
    for (k = 0; k < 8; k++) { trim[k] = powf(10.0f, AMX.g[k] / 20.0f); if (fabsf(trim[k] - AMX.put[k]) > 1e-4f) change = 1; }
    if (change) { memcpy(AMX.put, trim, sizeof trim); app_lock(); md_player_lay_trim(app.player, trim); app_unlock(); }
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
/* Band (Terry's mock-up): the energy, the chord, a column for each part (its level as heard, and a cream line at its
   setting), and a strip of the band's feel. Left and right pick, up and down change; R1 moves between the parts and
   the energy and strip. */
/* every part the band plays has a column, Rising too (Build 5.7.1: in the strip, it went on playing with every slider at
   zero) */
#define NBCOL 8
static const int BCOL[NBCOL] = { L_LEAD, L_RISE, L_GUITAR, L_ARP, L_ACOUSTIC, L_PAD, L_BASS, L_DRUMS };
enum { BC_ENERGY, BC_GROOVE, BC_FEEL, BC_FILLS, BC_ACOUSTIC, BC_BRAIN, BC_COUNT };
static const int BCELL_X[BC_COUNT] = { 3, 3, 82, 139, 196, 267 }, BCELL_W[BC_COUNT] = { 204, 77, 55, 55, 69, 50 };
/* how often acoustic moments come (st.acFreq), in the phone's words */
static const char *ac_words(float f) { return f <= 0.001f ? "never" : f < 0.3f ? "rare" : f < 0.6f ? "some" : "often"; }
static void draw_band(UiCanvas *c, double t)
{
    static const char *const CELL[BC_COUNT] = { "Energy", "Groove", "Feel", "Fills", "Acoustic", "Brain" };
    int bh = body_h(), k, on = S.have && S.ps.band_on, lit, fs = S.band.focus;
    char v[BC_COUNT][24], hb[220], s1[48];
    MdBandSet bs;
    MdBandInfo bi;
    if (!app.player) { no_song(c, bh); return; }
    band_init();
    app_lock();
    md_band_get(md_player_band_get(app.player), &bs);
    md_band_info(md_player_band_get(app.player), &bi);
    app_unlock();
    if (bi.msgs != S.band.msgs) { if (on && bi.msg[0] && S.band.msgs) scr_toast(bi.msg, t); S.band.msgs = bi.msgs; }
    /* the energy */
    panel(c, 3, 3, 204, 42, C_PANEL);
    dtx(c, 9, 6, F_B9B, 11, C_DIM, "ENERGY");
    snprintf(s1, sizeof s1, "%s %d%%", energy_name(bs.inten), (int)(bs.inten * 100 + 0.5f));
    dtx_r(c, 201, 5, F_B13B, 15, C_CREAM, s1);
    lit = (int)(bs.inten * 24 + 0.5f);
    for (k = 0; k < 24; k++) seg(c, 9 + 8 * k, 24, 6, 15, k < lit, k < 10 ? C_GOLD : k < 20 ? C_AMBER : C_RED, C_EDGE);
    if (fs && S.band.cell == BC_ENERGY) chosen(c, 3, 3, 204, 42);
    /* the chord now, the next, and who leads */
    panel(c, 210, 3, 107, 42, C_PANEL);
    {
        const char *ch = on && bi.chord[0] ? bi.chord : "-";
        int big = ui_text_w(F_B26B, ch) <= 42;
        dtx(c, 216, big ? 8 : 14, big ? F_B26B : F_B15B, big ? 28 : 17, C_AMBER, ch);
        if (on && bi.next[0]) { snprintf(s1, sizeof s1, "next %s", bi.next); dtx_fit(c, 260, 9, 54, F_B10S, 12, C_CREAM, s1); }
        else dtx_fit(c, 260, 9, 54, F_B10S, 12, C_CREAM, on ? "" : "stopped");
        if (on && bi.following) dtx_fit(c, 260, 24, 54, F_B10S, 12, C_GOLD, bi.following == 1 ? "Your chords" : "Pads' chords");
        else {
            snprintf(s1, sizeof s1, "%s leads", snd_label(bi.lead));
            if (ui_text_w(F_B10S, s1) > 54) snprintf(s1, sizeof s1, "%s", snd_label(bi.lead));
            s1[0] = (char)toupper((unsigned char)s1[0]);
            dtx_fit(c, 260, 24, 54, F_B10S, 12, C_DIM, s1);
        }
    }
    /* the parts */
    panel(c, 3, 48, 314, 137, C_PANEL);
    for (k = 0; k < NBCOL; k++) {
        int r = BCOL[k], l = LMAP[r], x = 12 + 38 * k, j, n, out = S.band.off[l] || (S.band.solo >= 0 && S.band.solo != l);
        float set = S.band.mix[l];
        /* lit as high as the part sounds, under its setting (the meter is taken before the level) */
        n = on && !out ? (int)(set * S.blv[l] * 13 + 0.5f) : 0;
        if (!n && on && !out && set > 0 && S.blv[l] > 0.05f) n = 1;
        for (j = 0; j < 13; j++) seg(c, x, 151 - 8 * j, 30, 6, j < n, lc(r), C_DASH);
        if (!out) ui_fill(c, x - 2, 157 - (int)(set * 102 + 0.5f) - 2, 34, 2, C_CREAM);
        dtx_c(c, x - 4, 38, 159, F_B10B, 12, out ? C_DIM : C_CREAM, LN[r]);
        if (S.band.off[l]) snprintf(s1, sizeof s1, "off");
        else if (S.band.solo == l) snprintf(s1, sizeof s1, "alone");
        else if (l == MD_LAY_ACOUSTIC && bs.ac_freq <= 0.001f) snprintf(s1, sizeof s1, "never");   /* (no acoustic moments: the strip) */
        else if (on && !out && !(bi.layers >> l & 1)) snprintf(s1, sizeof s1, "resting");
        else snprintf(s1, sizeof s1, "%d%%", (int)(set * 100 + 0.5f));
        dtx_c(c, x - 4, 38, 170, F_B9S, 11, C_DIM, s1);
        if (!fs && S.band.row == k) chosen(c, x - 4, 50, 38, 133);
    }
    /* the strip */
    snprintf(v[BC_GROOVE], 24, "%s", bs.groove >= 0 && bs.groove < MD_GROOVE_COUNT ? GROOVE_NAME[bs.groove] : "Straight");
    snprintf(v[BC_FEEL], 24, "%d%%", (int)(bs.human * 100 + 0.5f));
    snprintf(v[BC_FILLS], 24, "%d%%", (int)(bs.fills * 100 + 0.5f));
    snprintf(v[BC_ACOUSTIC], 24, "%s", ac_words(bs.ac_freq));
    snprintf(v[BC_BRAIN], 24, "%s", bs.brain ? "On" : "Off");
    for (k = BC_GROOVE; k < BC_COUNT; k++) {
        int x = BCELL_X[k], w = BCELL_W[k], lw, sel = fs && S.band.cell == k;
        panel(c, x, 188, w, 17, sel ? C_ACTIVE : C_PANEL);
        lw = dtx(c, x + 5, 191, F_B9S, 11, C_DIM, CELL[k]) - x;
        ui_text_fit(c, x + w - 5 - (ui_text_w(F_B11B, v[k]) < w - lw - 8 ? ui_text_w(F_B11B, v[k]) : w - lw - 8), 190 + dy(F_B11B, 13), w - lw - 8, F_B11B, C_CREAM, v[k]);
        if (sel) chosen(c, x, 188, w, 17);
    }
    if (!fs) snprintf(hb, sizeof hb, UI_EM "Start" UI_EN " %s|" UI_EM UI_TRL " " UI_TRR UI_EN " part|" UI_EM UI_TRU UI_TRD UI_EN " level|" UI_EM "A" UI_EN " on/off|"
                      UI_EM "X" UI_EN " sound|" UI_EM "R2" UI_EN " catch %d|" UI_EM "R1" UI_EN " energy", on ? "stop" : "start", S.band.catch_len);
    else snprintf(hb, sizeof hb, UI_EM "Start" UI_EN " %s|" UI_EM UI_TRL " " UI_TRR UI_EN " pick|" UI_EM UI_TRU UI_TRD UI_EN " change|" UI_EM "X" UI_EN " effects|"
                  UI_EM "B" UI_EN " style|" UI_EM "R2" UI_EN " catch %d|" UI_EM "R1" UI_EN " parts", on ? "stop" : "start", S.band.catch_len);
    hints(c, bh, hb);
}

/* ---- Drums: the drum machine (md_player_dm_*), the song's drum style and kit ---- */
static const char *const DM_PART[6] = { "Intro", "Verse A", "Verse B", "Fill", "Fill", "Ending" };
/* the kits: the style's own, the five synth kits, then the sampled ones */
static const int DM_KITS[] = { -1, MD_KIT_GATED, MD_KIT_TIGHT, MD_KIT_HEAVY, MD_KIT_BRUSHES, MD_KIT_INDUSTRIAL,
                               MD_GMD + 0, MD_GMD + 8, MD_GMD + 16, MD_GMD + 24, MD_GMD + 25, MD_GMD + 26, MD_GMD + 32, MD_GMD + 40, MD_GMD + 48 };
static const char *kit_label(int k)
{
    static const char *const SYN[5] = { "80s gated", "Tight electronic", "Heavy rock", "Brushes", "Industrial metal" };
    const char *n = k >= MD_GMD ? md_gm_name(k) : NULL;
    return n ? n : k >= 0 && k < 5 ? SYN[k] : "?";
}
static void draw_drums(UiCanvas *c, double t)
{
    static const char *pl[4] = { "Ending", "Verse B", "Fill", "Verse A" };   /* B, Y, X, A */
    int bh = body_h(), i, dw, hot[4], style = 0, kit = -1, st = -1, playing;
    const MdDrumState *d = &S.dm.st;
    Row r[6];
    char v[6][64], nx[96], big[32], hb[200], sub[40], tsub[40];
    (void)t;
    if (!app.song) { no_song(c, bh); return; }
    md_song_drums(app.song, &style, &kit);
    playing = d->on && d->part >= 0 && !d->starts_in;
    if (playing && S.have) st = (int)floor(S.heard) % 16;
    if (st < 0) st += 16;
    panel(c, 3, 3, 314, 62, C_PANEL);
    panel_label(c, 9, 6, "NOW");
    if (!d->on) snprintf(big, sizeof big, "Stopped");
    else if (d->starts_in || d->part < 0) snprintf(big, sizeof big, "Starting");
    else snprintf(big, sizeof big, "%s", DM_PART[d->part]);
    dtx(c, 9, 17, F_B26B, 28, playing ? C_AMBER : C_CREAM, big);
    if (!d->on) snprintf(nx, sizeof nx, "Start: begin%s", d->intro ? " with the intro" : "");
    else if (d->starts_in) { int beats = (d->starts_in + 3) / 4; snprintf(nx, sizeof nx, "Starts in %d beat%s", beats, beats == 1 ? "" : "s"); }
    else if (d->queued == MD_DMQ_FILL) snprintf(nx, sizeof nx, "Next bar: fill into %s", d->verse == MD_DM_B ? "Verse B" : "Verse A");
    else if (d->queued == MD_DMQ_SWITCH) snprintf(nx, sizeof nx, "Next bar: %s", d->verse == MD_DM_B ? "Verse B" : "Verse A");
    else if (d->queued == MD_DMQ_END) snprintf(nx, sizeof nx, "Next bar: the ending");
    else if (d->queued == MD_DMQ_STOP) snprintf(nx, sizeof nx, "Stops at the end of the bar");
    else if (d->bars > 1) snprintf(nx, sizeof nx, "Bar %d of %d", d->bar + 1, d->bars);
    else snprintf(nx, sizeof nx, "Keeps going");
    dtx_r(c, 311, 6, F_B10S, 12, C_DIM, nx);
    for (i = 0; i < 16; i++) seg(c, 160 + i * 9, 30, 7, 15, playing && i <= st, i == st ? C_AMBER : C_GOLD, i % 4 == 0 ? C_EDGE : C_DASH);
    hot[0] = d->on && (d->part == MD_DM_END || d->queued == MD_DMQ_END);
    hot[1] = d->on && d->verse == MD_DM_B;
    hot[2] = d->on && (d->part == MD_DM_FILL_A || d->part == MD_DM_FILL_B || d->queued == MD_DMQ_FILL);
    hot[3] = d->on && d->verse == MD_DM_A;
    {
        UiCanvas tmp = *c;
        tmp.cx1 = tmp.cx0;
        diamond(&tmp, 0, 0, pl, hot, &dw);
    }
    snprintf(v[0], sizeof v[0], "%.0f bpm " UI_LEFT UI_RIGHT, app.bpm);
    snprintf(v[1], sizeof v[1], "%s " UI_LEFT UI_RIGHT, md_drum_style_name(style));
    if (kit < 0) snprintf(v[2], sizeof v[2], "style's " UI_LEFT UI_RIGHT);   /* the kit's name goes beside "Kit" */
    else snprintf(v[2], sizeof v[2], "%s " UI_LEFT UI_RIGHT, kit_label(kit));
    snprintf(v[3], sizeof v[3], "%.0f%% " UI_LEFT UI_RIGHT, md_song_drum_vol(app.song) * 100);
    r[0] = row("Tempo", v[0]); r[1] = row("Style", v[1]); r[2] = row("Kit", v[2]); r[3] = row("Volume", v[3]);
    r[4] = row("Intro", d->intro ? "on" : "off"); r[5] = row("Auto fill", d->autofill ? "on" : "off");
    snprintf(sub, sizeof sub, "about %d bpm", md_drum_style_bpm(style));
    snprintf(tsub, sizeof tsub, "the song's: L2 R2 by 5");
    r[0].sub = tsub; r[1].sub = sub;
    if (kit < 0) r[2].sub = kit_label(md_drum_style_kit(style));
    r[3].sub = "the drums' own: L2 R2 hold"; r[4].sub = "a lead-in bar"; r[5].sub = "between verses";
    list_panel(c, r, 6, S.dm.row, 3, 68, 314 - dw - 8, 6 * scr_row_h() + 6);
    diamond(c, 317 - dw, 70, pl, hot, NULL);
    {
        int y = 68 + 6 * scr_row_h() + 10, lines = (bh - 2 - y) / ui_lh(th.hint);   /* only what fits above the hints */
        if (lines >= 4)
            ui_wrap(c, 9, y, 300, lines, th.hint, C_DIM, "The drums keep time with the pads and the band, and take over the band's own drums while they play. "
                    "Recording a section (L2 on Pads) records them too, fills and all. The style and kit are the song's, and are saved with it.");
        else if (lines >= 1)
            ui_wrap(c, 9, y, 300, lines, th.hint, C_DIM, "Recording a section (L2 on Pads) records the drums too.");
    }
    snprintf(hb, sizeof hb, UI_EM "Start" UI_EN " %s|" UI_EM "A" UI_EN " verse A|" UI_EM "Y" UI_EN " verse B|" UI_EM "X" UI_EN " fill|" UI_EM "B" UI_EN " ending|" UI_EM UI_TRU UI_TRD UI_EN " row",
             !d->on ? "start" : d->queued == MD_DMQ_STOP ? "stop now" : "stop");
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
    int bh = body_h(), i, n, pw = 302, tw, k;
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
    else if (cur) snprintf(st, sizeof st, "%s%s " UI_MID " volume %d%%", ms.seeking ? "Finding the place" : ms.paused ? "Paused" : "Playing",
                           S.media.under ? " " UI_MID " under the band" : "", (int)(media_volume() * 100 + 0.5));
    else snprintf(st, sizeof st, "%d file%s " UI_MID " %s", n, n == 1 ? "" : "s", media_where());
    panel(c, 3, 3, 314, 58, C_PANEL);
    panel_label(c, 9, 6, "NOW PLAYING");
    dtx_fit(c, 80, 6, 231, F_B9S, 11, ms.error ? C_RED : C_DIM, st);
    dtx_fit(c, 9, 18, 302, F_B15B, 17, cur ? C_CREAM : C_DIM, cur ? cur->name : "Nothing playing");
    mtime(ms.pos, a, sizeof a);
    if (!cur) tm[0] = 0;
    else if (ms.len > 0) { mtime(ms.len, b, sizeof b); snprintf(tm, sizeof tm, "%s / %s", a, b); } else snprintf(tm, sizeof tm, "%s", a);
    tw = tm[0] ? ui_text_w(F_B10S, tm) + 6 : 0;
    {   /* how far through: 40 segments */
        int segs = (pw - tw) / 5, lit = cur && ms.len > 0 ? (int)(segs * (ms.pos / ms.len > 1 ? 1 : ms.pos / ms.len) + 0.5) : 0;
        for (k = 0; k < segs; k++) ui_fill(c, 9 + 5 * k, 42, 4, 10, k < lit ? (k == lit - 1 ? C_AMBER : C_GOLD) : C_SEGOFF);
    }
    if (tm[0]) dtx_r(c, 311, 41, F_B10S, 12, C_DIM, tm);
    if (!n) {
        panel(c, 3, 64, 314, 70, C_PANEL);
        ui_wrap(c, 10, 69, 300, 5, F_B10S, C_DIM, "No music or videos found. Put MP3, FLAC, WAV or Ogg files on the storage card (in any folder), "
                "and videos made on the PC with to_handheld_video (MPEG-1 .mpg files). R1 looks again.");
        hints(c, bh, UI_EM "R1" UI_EN " look again|" UI_EM "L1" UI_EN " screens");
        return;
    }
    if (!(r = (Row *)calloc((size_t)n, sizeof *r))) return;
    for (i = 0; i < n; i++) {
        const MediaItem *it = media_item(i);
        r[i] = row(it->name, it->video ? "video" : it->folder[0] ? it->folder : NULL);
        if (ms.on && ms.index == i) r[i].dot = 1, r[i].col = C_AMBER;
    }
    list_panel(c, r, n, S.media.sel, 3, 64, 314, bh - 67);
    free(r);
    hints(c, bh, ms.on && ms.index == S.media.sel ? UI_EM "A" UI_EN " pause|" UI_EM "Y" UI_EN " stop|" UI_EM UI_TRL " " UI_TRR UI_EN " 10 s|" UI_EM "L2 R2" UI_EN " volume|" UI_EM "X" UI_EN " under the band"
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
    int h = 44, y = 240 - h, k, segs = 61, lit;
    (void)t;
    media_state(&ms);
    it = media_item(ms.index);
    ui_fill(c, 0, y, 320, h, 0xE8140E0Cu);
    ui_fill(c, 0, y, 320, 1, C_EDGE);
    dtx_fit(c, 6, y + 3, 220, F_B13B, 15, C_CREAM, it ? it->name : "");
    mtime(ms.pos, a, sizeof a); mtime(ms.len, b, sizeof b);
    snprintf(tm, sizeof tm, "%s%s / %s", ms.paused ? "Paused  " : ms.seeking ? "Finding  " : "", a, b);
    dtx_r(c, 314, y + 4, F_B10S, 12, ms.paused ? C_AMBER : C_DIM, tm);
    lit = ms.len > 0 ? (int)(segs * (ms.pos / ms.len > 1 ? 1 : ms.pos / ms.len) + 0.5) : 0;
    for (k = 0; k < segs; k++) ui_fill(c, 6 + 5 * k, y + 20, 4, 6, k < lit ? (k == lit - 1 ? C_AMBER : C_GOLD) : C_SEGOFF);
    ui_text_em(c, 6, y + 29 + dy(F_B10S, 12), F_B10S, C_DIM, C_GOLD, UI_EM "A" UI_EN " pause   " UI_EM UI_TRL " " UI_TRR UI_EN " 10 s   " UI_EM "L2 R2" UI_EN " volume   " UI_EM "B" UI_EN " stop");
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

/* the song's tempo (Drums and Settings): everything follows it at once, and it's saved with the song */
static void set_tempo(float bpm, double t)
{
    char m[64];
    if (!app.song) return;
    app_lock();
    md_player_set_bpm(app.player, app.song, bpm);
    md_song_info(app.song, &g_inf);
    app.bpm = g_inf.bpm;
    app_unlock();
    snprintf(m, sizeof m, "Tempo %.0f bpm", app.bpm);
    scr_toast(m, t);
}
static void cat_pick(int ci);
static void press_partsound(int b, double t);
static void press_bandfx(int b, double t);
static void press_snd_list(int b, double t);
static void band_start_stop(double t);

/* Band style (B on Band, pop 18; Build 6.3): a style blended into the band's own settings, following your chords (or
   the pads'), surprise and memory. Heard at once, saved with the song. */
enum { BY_STYLE, BY_BLEND, BY_FOLLOW, BY_SURPRISE, BY_MEMORY, BY_COUNT };
static const char *const FOLLOW_NAME[MD_FOLLOW_COUNT] = { "Off", "Your chords", "Chords and pads" };
static void draw_bstyle_pop(UiCanvas *c)
{
    static const char *const L[BY_COUNT] = { "Blend with", "Blend", "Follow", "Surprise", "Memory" };
    Row r[BY_COUNT];
    char v[BY_COUNT][40], fsub[80];
    MdBandSet bs;
    MdBandInfo bi;
    int k, bh = body_h(), w = 300, h;
    app_lock(); md_band_get(md_player_band_get(app.player), &bs); md_band_info(md_player_band_get(app.player), &bi); app_unlock();
    snprintf(v[BY_STYLE], 40, "%s " UI_LEFT UI_RIGHT, md_band_style_names[bs.style >= 0 && bs.style < MD_BSTYLE_COUNT ? bs.style : 0]);
    snprintf(v[BY_BLEND], 40, "%d%% " UI_LEFT UI_RIGHT, (int)(bs.blend * 100 + 0.5f));
    snprintf(v[BY_FOLLOW], 40, "%s " UI_LEFT UI_RIGHT, FOLLOW_NAME[bs.follow >= 0 && bs.follow < MD_FOLLOW_COUNT ? bs.follow : 0]);
    snprintf(v[BY_SURPRISE], 40, "%d%% " UI_LEFT UI_RIGHT, (int)(bs.surprise * 100 + 0.5f));
    snprintf(v[BY_MEMORY], 40, "%d%% " UI_LEFT UI_RIGHT, (int)(bs.memory * 100 + 0.5f));
    for (k = 0; k < BY_COUNT; k++) r[k] = row(L[k], v[k]);
    r[BY_STYLE].sub = "a style to mix in";
    r[BY_BLEND].sub = bs.blend <= 0 ? "0%: just your band" : bs.blend >= 1 ? "all the style" : "your band, and the style";
    if (bs.follow && bi.prog[0]) { snprintf(fsub, sizeof fsub, "%s " UI_MID " A lets go", bi.prog); r[BY_FOLLOW].sub = fsub; }
    else r[BY_FOLLOW].sub = bs.follow == MD_FOLLOW_PADS ? "or the pads' notes" : bs.follow ? "play on Chords" : "the band's own chords";
    r[BY_SURPRISE].sub = "how far it strays";
    r[BY_MEMORY].sub = "old tunes come back";
    h = scr_box_title_h() + BY_COUNT * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, "Band style");
    scr_rows(c, r, BY_COUNT, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h() + 1, w - 12, h - scr_box_title_h() - 4);
    hints(c, bh, UI_EM UI_TRU UI_TRD UI_EN " row|" UI_EM UI_TRL " " UI_TRR UI_EN " change|" UI_EM "L2 R2" UI_EN " hold to turn|" UI_EM "Start" UI_EN " band|" UI_EM "B" UI_EN " close");
}
static void press_bstyle_pop(int b, double t)
{
    MdBand *B = md_player_band_get(app.player);
    MdBandSet bs;
    MdBandInfo bi;
    int d = b == B_RIGHT || b == B_R2 ? 1 : b == B_LEFT || b == B_L2 ? -1 : 0, sel = S.popsel;
    char m[120];
    float *f;
    if (b == B_B || b == B_SELECT) { S.pop = 0; return; }
    if (b == B_START) { band_start_stop(t); return; }
    if (b == B_UP || b == B_DOWN) { S.popsel = (sel + (b == B_DOWN ? 1 : BY_COUNT - 1)) % BY_COUNT; return; }
    app_lock(); md_band_get(B, &bs); md_band_info(B, &bi); app_unlock();
    if (b == B_A && sel == BY_FOLLOW && bs.follow && bi.prog[0]) {
        app_lock(); md_band_follow_clear(B); app_unlock();
        scr_toast("Let go of your chords: the band's own again", t);
        app_log("band: let go of the chords followed (%s)", bi.prog);
        return;
    }
    if (!d) return;
    if (sel == BY_STYLE) {
        bs.style = (bs.style + d + MD_BSTYLE_COUNT) % MD_BSTYLE_COUNT;
        if (bs.blend <= 0) snprintf(m, sizeof m, "%s: turn Blend up to hear it", md_band_style_names[bs.style]);
        else snprintf(m, sizeof m, "Blending in %s (%d%%)", md_band_style_names[bs.style], (int)(bs.blend * 100 + 0.5f));
        scr_toast(m, t);
    } else if (sel == BY_FOLLOW) {
        bs.follow = (bs.follow + d + MD_FOLLOW_COUNT) % MD_FOLLOW_COUNT;
        scr_toast(bs.follow == MD_FOLLOW_OFF ? "The band plays its own chords" : bs.follow == MD_FOLLOW_CHORDS ? "The band follows the chords you play on Chords"
                  : "The band follows your chords, or the pads' when you're not playing them", t);
    } else {
        f = sel == BY_BLEND ? &bs.blend : sel == BY_SURPRISE ? &bs.surprise : &bs.memory;
        *f = clampf(roundf(*f * 20 + d) / 20, 0, 1);
    }
    app_lock(); md_band_set(B, &bs); app_unlock();
    scr_ver++;
}

static void press_band(int b, double t)
{
    static const float PRESET[4] = { 0.2f, 0.45f, 0.72f, 0.95f };   /* Calm, Build, Battle, Full assault (the phone's buttons) */
    int d = b == B_UP ? 1 : -1, k, l;
    char m[128];
    MdBand *B;
    MdBandSet bs;
    if (!app.player) return;
    band_init();
    B = md_player_band_get(app.player);
    if (S.pop == 12) { press_partsound(b, t); return; }
    if (S.pop == 13) { press_bandfx(b, t); return; }
    if (S.pop == 14) { press_snd_list(b, t); return; }
    if (S.pop == 18) { press_bstyle_pop(b, t); return; }
    if (b == B_R1) { S.band.focus = !S.band.focus; return; }
    if (b == B_B) { S.pop = 18; S.popsel = 0; return; }   /* Band style */
    if (b == B_LEFT || b == B_RIGHT) {
        int e = b == B_RIGHT ? 1 : -1;
        if (S.band.focus) S.band.cell = (S.band.cell + e + BC_COUNT) % BC_COUNT;
        else S.band.row = (S.band.row + e + NBCOL) % NBCOL;
        return;
    }
    app_lock(); md_band_get(B, &bs); app_unlock();
    l = LMAP[BCOL[S.band.row % NBCOL]];
    if (b == B_UP || b == B_DOWN) {
        if (!S.band.focus) { S.band.mix[l] = clampf(roundf(S.band.mix[l] * 20 + d) / 20, 0, 1); bs.mix[l] = S.band.mix[l]; }
        else if (S.band.cell == BC_ENERGY) bs.inten = clampf(roundf(bs.inten * 20 + d) / 20, 0, 1);
        else if (S.band.cell == BC_GROOVE) { bs.groove = ((bs.groove < 0 ? 0 : bs.groove) + d + MD_GROOVE_COUNT) % MD_GROOVE_COUNT; bs.swing = GROOVE_SWING[bs.groove]; }
        else if (S.band.cell == BC_FEEL) bs.human = clampf(roundf(bs.human * 20 + d) / 20, 0, 1);
        else if (S.band.cell == BC_FILLS) bs.fills = clampf(roundf(bs.fills * 20 + d) / 20, 0, 1);
        else if (S.band.cell == BC_ACOUSTIC) {   /* the phone's slider in 5% steps; the toast says how often */
            bs.ac_freq = clampf(roundf(bs.ac_freq * 20 + d) / 20, 0, 1);
            snprintf(m, sizeof m, "Acoustic moments: %s (%d%%)", bs.ac_freq <= 0.001f ? "never" : bs.ac_freq < 0.3f ? "rare" : bs.ac_freq < 0.6f ? "sometimes" : "often", (int)(bs.ac_freq * 100 + 0.5f));
            scr_toast(m, t);
        }
        else if (S.band.cell == BC_BRAIN) bs.brain = !bs.brain;
        app_lock(); md_band_set(B, &bs); band_levels(); app_unlock();
        return;
    }
    if (b == B_A && S.band.focus && S.band.cell == BC_BRAIN) {
        bs.brain = !bs.brain;
        app_lock(); md_band_set(B, &bs); app_unlock();
        scr_toast(bs.brain ? "Band brain on: feel, phrasing and a conductor" : "Band brain off: the old robot band, for comparing", t);
    } else if (b == B_X && !S.band.focus) {   /* the part's sound */
        S.pop = 12; S.popsel = 0; S.snd.part = l;
    } else if (b == B_X) {   /* the band's effects */
        S.pop = 13; S.popsel = 0; S.snd.from = 0;
    } else if (b == B_A && !S.band.focus) {
        const char *nm = LN[BCOL[S.band.row % NBCOL]];
        S.band.off[l] = !S.band.off[l]; snprintf(m, sizeof m, "%s %s", nm, S.band.off[l] ? "off" : "back in");
        app_lock(); band_levels(); app_unlock();
        scr_toast(m, t);
    } else if (b == B_Y) {
        for (k = 0; k < 4 && PRESET[k] <= bs.inten + 0.01f; k++) {}
        bs.inten = PRESET[k % 4];
        app_lock(); md_band_set(B, &bs); app_unlock();
        snprintf(m, sizeof m, "Energy: %s (%d%%)", energy_name(bs.inten), (int)(bs.inten * 100 + 0.5f)); scr_toast(m, t);
    } else if (b == B_START) band_start_stop(t); else if (b == B_R2) {
        char name[40], err[96];
        int ci;
        time_t now = time(NULL);
        struct tm *tm = localtime(&now);
        if (!(S.have && S.ps.band_on)) { scr_toast("Start the band first", t); return; }
        if (tm) strftime(name, sizeof name, "Catch %H:%M:%S", tm); else snprintf(name, sizeof name, "Catch");
        app_lock();
        md_song_set_clock(app.song, app_clock());
        ci = md_player_band_catch(app.player, app.song, S.band.catch_len, name, NULL, err, sizeof err);   /* (Build 6.4: to Catches only) */
        md_song_info(app.song, &g_inf);
        app_unlock();
        if (ci < 0) { scr_toast(err, t); return; }
        real_init();
        cat_pick(ci);   /* picked in Catches, ready to work on */
        snprintf(m, sizeof m, "Caught the last %d bar%s: in Catches, picked", S.band.catch_len, S.band.catch_len == 1 ? "" : "s");
        scr_toast(m, t);
        app_log("band: caught %d bars as %s, in Catches", S.band.catch_len, name);
    } else if (b == B_L2) {
        S.band.catch_len = S.band.catch_len >= 16 ? 1 : S.band.catch_len * 2;
        snprintf(m, sizeof m, "Catches take the last %d bar%s", S.band.catch_len, S.band.catch_len == 1 ? "" : "s"); scr_toast(m, t);
    }
}

static void press_drums(int b, double t)
{
    MdDrumState d;
    int style, kit;
    char m[96];
    if (!app.song || !app.player) return;
    app_lock(); md_player_dm_state(app.player, &d); app_unlock();
    md_song_drums(app.song, &style, &kit);
    if (b == B_START) {
        app_lock();
        if (!d.on) md_player_dm_start(app.player, -1);
        else md_player_dm_stop(app.player, d.queued == MD_DMQ_STOP);
        app_unlock();
        scr_toast(!d.on ? "Drums start" : d.queued == MD_DMQ_STOP ? "Drums stopped" : "Drums stop at the end of the bar", t);
        return;
    }
    if (b == B_A || b == B_Y) {
        int v = b == B_A ? MD_DM_A : MD_DM_B;
        app_lock(); md_player_dm_verse(app.player, v); app_unlock();
        if (d.on && v != d.verse) { snprintf(m, sizeof m, d.autofill ? "Fill, then %s" : "%s from the next bar", v == MD_DM_B ? "Verse B" : "Verse A"); scr_toast(m, t); }
        return;
    }
    if (b == B_X) { if (!d.on) { scr_toast("Start the drums first", t); return; } app_lock(); md_player_dm_fill(app.player); app_unlock(); return; }
    if (b == B_B) { if (!d.on) return; app_lock(); md_player_dm_end(app.player); app_unlock(); scr_toast("The ending, then the drums stop", t); return; }
    if (b == B_UP) S.dm.row = (S.dm.row + 5) % 6;
    else if (b == B_DOWN) S.dm.row = (S.dm.row + 1) % 6;
    else if (b == B_LEFT || b == B_RIGHT || b == B_L2 || b == B_R2) {
        int dd = b == B_RIGHT || b == B_R2 ? 1 : -1, n = md_drum_styles(), k, nk = (int)(sizeof DM_KITS / sizeof DM_KITS[0]), at = 0;
        if (S.dm.row == 0) { set_tempo((float)(floor(app.bpm + 0.5) + dd * (b == B_L2 || b == B_R2 ? 5 : 1)), t); return; }
        if (S.dm.row == 1) {
            style = (style + dd + n) % n;
            app_lock(); md_song_set_drums(app.song, style, kit); app_unlock();
            snprintf(m, sizeof m, "%s (about %d bpm), from the next bar", md_drum_style_name(style), md_drum_style_bpm(style));
            scr_toast(m, t);
        } else if (S.dm.row == 2) {
            for (k = 0; k < nk; k++) if (DM_KITS[k] == kit) at = k;
            kit = DM_KITS[(at + dd + nk) % nk];
            app_lock(); md_song_set_drums(app.song, style, kit); app_unlock();
            if (kit >= MD_GMD) { g_want_code[NPART] = kit; g_want_t[NPART] = t; }
        } else if (S.dm.row == 3) {   /* the drum machine's own volume, 0-150% in 5% steps (Build 6.4) */
            float v = md_song_drum_vol(app.song) + dd * 0.05f;
            app_lock(); md_song_set_drum_vol(app.song, v); app_unlock();
        } else {
            app_lock(); md_player_dm_options(app.player, S.dm.row == 4 ? !d.intro : d.intro, S.dm.row == 5 ? !d.autofill : d.autofill); app_unlock();
        }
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
static const uint32_t LAYC[8] = { 0xFFEBDDB8, 0xFFA9C45C, 0xFFC79BD0, 0xFF6FC7B4, 0xFFF29A35, 0xFFEC6A55, 0xFFE8907F, 0xFFD9B27A };
static const char *LAYN[8] = { "Drums", "Bass", "Pad", "Arp", "Guitar", "Lead", "Rising", "Acoustic" };

static int g_nc;               /* catches on the shelf (those deleted here left out) */
static int g_ncat;             /* catch numbers (md_song_catches): g_name has one for each */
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
    for (i = 0, j = 0; i < g_ncat && j < g_nc; i++) if (md_song_catch(app.song, i, &a) && !a.off_shelf) g_ord[j++] = i;   /* off the shelf: only its pads have it */
    g_nc = j;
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

static void cat_pick(int ci) { int k; for (k = 0; k < g_nc; k++) if (g_ord[k] == ci) S.cat.sel = k; }
static void real_init(void)
{
    int i;
    MdCatchInfo ci;
    free(g_ord); free(g_name); g_ord = NULL; g_name = NULL; g_nc = g_ncat = 0;
    if (!app.song) return;
    md_song_info(app.song, &g_inf);
    g_ncat = md_song_catches(app.song);
    g_ord = (int *)calloc((size_t)(g_ncat ? g_ncat : 1), sizeof(int));
    g_name = (char (*)[48])calloc((size_t)(g_ncat ? g_ncat : 1), sizeof *g_name);
    if (!g_ord || !g_name) { g_ncat = 0; return; }
    for (i = 0; i < g_ncat; i++) if (md_song_catch(app.song, i, &ci)) { plain(ci.name, g_name[i], sizeof g_name[i]); g_nc++; }
    sort_catches();
    if (!CP.with_set) {   /* Compose starts with the song's bass sound, drum kit, pad sound and guitar tone */
        MdSettings set;
        md_song_settings(app.song, &set);
        if ((int)set.bass_inst < MD_GM) CP.snd[0] = (int)set.bass_inst % 5;
        else if (app.gm && (int)set.bass_inst < MD_GM + 128) CP.snd[0] = (int)set.bass_inst;
        if ((int)set.kit < MD_GM) CP.snd[2] = (int)set.kit % 5;
        else if (app.gm && (int)set.kit >= MD_GMD && (int)set.kit < MD_GMD + 128) CP.snd[2] = (int)set.kit;
        if ((int)set.pad_inst < MD_GM) CP.snd[3] = (int)set.pad_inst % 6;
        else if (app.gm && (int)set.pad_inst < MD_GM + 128) CP.snd[3] = (int)set.pad_inst;
        if (app.gm && set.gtr_tone >= MD_GM && set.gtr_tone < MD_GM + 128) CP.snd[5] = set.gtr_tone;
        CP.with_set = 1;
    }
}

static void no_song(UiCanvas *c, int bh)
{
    panel(c, 3, 3, 314, 80, C_PANEL);
    if (app.song) {   /* a song, but no sound to play it with */
        dtx(c, 10, 7, F_B15B, 17, C_CREAM, "No sound");
        ui_wrap(c, 10, 27, 300, 4, F_B10S, C_DIM, "The sound couldn't be started, so this screen can't play. md-app.log in the home folder says why.");
        hints(c, bh, UI_EM "L1" UI_EN " screens");
        return;
    }
    dtx(c, 10, 7, F_B15B, 17, C_CREAM, "No song");
    ui_wrap(c, 10, 27, 300, 4, F_B10S, C_DIM,
            "A new song couldn't be started (see md-app.log). To bring a song in from another device, copy its Music Director "
            "backup (.json) into the handheld's home folder: the newest one there loads when the app starts.");
    hints(c, bh, UI_EM "L1" UI_EN " screens");
}

/* the catch on a pad, its colour (the layer it plays, or its first kept layer) and its loop in bars */
static int pad_catch(int pad, MdPadInfo *pi, MdCatchInfo *ci, uint32_t *col)
{
    int k, n = 0, one = -1;
    if (!md_song_pad(app.song, pad, pi) || !md_song_catch(app.song, pi->catch_index, ci)) return 0;
    *col = C_GOLD;   /* several layers: gold */
    if (pi->lane >= 0 && pi->lane < 8) *col = LAYC[pi->lane];
    else {
        for (k = 0; k < 8; k++) if ((ci->keep ? ci->keep : ci->layers) >> k & 1) { n++; one = k; }
        if (n == 1) *col = LAYC[one];
    }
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

/* Pads: 4 x 4 tiles of 77 x 49 (Terry's mock-up): the part's colour, its name and number, its loop, a meter of the
   last 11 readings and how far through its loop it is, lit while it plays. Empty pads are dashed. */
static void draw_pads(UiCanvas *c)
{
    int bh = body_h(), k;
    double hs = S.heard;
    char hb[200];
    if (!app.song) { no_song(c, bh); return; }
    for (k = 0; k < 16; k++) {
        /* while a pad is being moved it's drawn last, lifted, over the place it would go; the pad there is shown
           where it would end up (they swap) */
        int i = S.move ? (k < 15 ? k + (k >= S.sel) : S.sel) : k;
        int lifted = S.move && i == S.sel;
        int src = !S.move ? i : i == S.sel ? S.move_from : i == S.move_from ? S.sel : i;
        int x = 3 + (i % 4) * 79 - 3 * lifted, y = 2 + (i / 4) * 51 - 3 * lifted, sel = i == S.sel;
        char num[12];
        MdPadInfo pi;
        MdCatchInfo ci;
        uint32_t col;
        if (lifted) ui_fill(c, x + 5, y + 5, 77, 49, 0xCC000000u);
        snprintf(num, sizeof num, "%d", i + 1);
        if (!pad_catch(src, &pi, &ci, &col)) {
            if (lifted) ui_round(c, x, y, 77, 49, 3, C_BG);
            ui_dashed(c, x, y, 77, 49, C_DASH);
            dtx(c, x + 6, y + 3, F_B11M, 13, C_FAINT, "Empty");
            dtx_r(c, x + 72, y + 4, F_B9S, 11, C_FAINT, num);
        } else {
            int playing = S.have && (S.ps.pads_playing >> src & 1), queued = S.have && (S.ps.pads_queued >> src & 1);
            int nw = ui_text_w(F_B9S, num), j, r;
            char st2[48], lb[24];
            panel(c, x, y, 77, 49, playing ? C_ACTIVE : C_PANEL);
            ui_fill(c, x + 2, y + 2, 3, 45, col);
            dtx_fit(c, x + 8, y + 3, 77 - 8 - 5 - nw - 3, F_B13B, 15, C_CREAM, pad_lane(&pi, &ci, lb, sizeof lb));
            dtx_r(c, x + 72, y + 4, F_B9S, 11, C_DIM, num);
            if (queued) {
                int left = (int)ceil((S.ps.pad_at[src] - hs) / 16.0 - 1e-6);
                snprintf(st2, sizeof st2, "%s in %d", playing ? "stops" : "starts", left < 1 ? 1 : left);
            } else bars_text(ci.loop_len, st2, sizeof st2);
            dtx_fit(c, x + 8, y + 18, 64, F_B9M, 11, queued ? C_AMBER : C_DIM, st2);
            for (j = 0; j < 11; j++) for (r = 0; r < 4; r++)
                ui_fill(c, x + 8 + 6 * j, y + 40 - 3 * r, 5, 2, playing && S.hist[src][j] > r ? col : C_SEGOFF);
            if (playing && hs >= S.ps.pad_start[src] && ci.loop_len > 0)
                ui_fill(c, x + 8, y + 45, (int)(65 * fmod(hs - S.ps.pad_start[src], ci.loop_len) / ci.loop_len) + 1, 2, C_CREAM);
        }
        if (sel) chosen(c, x, y, 77, 49);
    }
    if (S.move) {
        snprintf(hb, sizeof hb, UI_EM UI_PAD UI_EN " move|" UI_EM "A" UI_EN " put it here|" UI_EM "B" UI_EN " put it back|Pad %d " UI_ARR " %d", S.move_from + 1, S.sel + 1);
        hints(c, bh, hb);
        return;
    }
    if (S.pop == 4) snprintf(hb, sizeof hb, UI_EM "A" UI_EN " record|" UI_EM UI_TRL " " UI_TRR UI_EN " length|" UI_EM "B" UI_EN " close");
    else if (S.have && S.ps.recording) snprintf(hb, sizeof hb, UI_EM "L2" UI_EN " stop recording|" UI_EM "A" UI_EN " start|" UI_EM "Y" UI_EN " now|" UI_EM "Start" UI_EN " stop all");
    else snprintf(hb, sizeof hb, UI_EM "A" UI_EN " start|" UI_EM "Y" UI_EN " now|" UI_EM "X" UI_EN " edit|" UI_EM "L2" UI_EN " record|" UI_EM "R2" UI_EN " move|" UI_EM "Start" UI_EN " stop");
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

/* ---- Pad sound (X on a pad): Terry's mock-up. The pad's loop as heard, seven knobs, the turnaround, the volume
   fader, and its buttons. The D-pad picks, L2 and R2 turn, A does a button, Y hears it, B closes. ---- */
enum { PS_BASS, PS_MID, PS_TREB, PS_TONE, PS_REV, PS_ECHO, PS_PAN, PS_TURN, PS_VOL, PS_BTN };
enum { PB_MOVE, PB_FIT, PB_EMPTY, PB_RESET, PB_ORIG, PB_EDIT, PB_FX };
static const int PS_FIELD[7] = { PF_LOW, PF_MID, PF_HIGH, PF_TONE, PF_REVERB, PF_ECHO, PF_PAN };
static int ps_buttons(int *ids)
{
    int n = 0;
    ids[n++] = PB_MOVE; ids[n++] = PB_FIT; ids[n++] = PB_EDIT; ids[n++] = PB_FX; ids[n++] = PB_EMPTY; ids[n++] = PB_RESET;
    if (md_song_fitted_from(app.song, S.sel) >= 0) ids[n++] = PB_ORIG;
    return n;
}
static int g_ps_long;   /* the buttons' longer names ("Move pad"), when they fit */
static const char *ps_btn_label(int id)
{
    static const char *const L[2][7] = { { "Move", "Fit", "Delete", "Reset", "Original back", "Notes", "Effects" },
                                         { "Move pad", "Fit to a pad", "Delete pad", "Reset sound", "Put original back", "Edit notes", "Effects" } };
    if ((id == PB_EMPTY && S.sure == 1) || (id == PB_RESET && S.sure == 3)) return "Sure? A again";
    return L[g_ps_long][id];
}
/* where each part of the screen is (body coordinates); returns how many there are */
static int ps_rects(int r[][4])
{
    int ids[7], nb = ps_buttons(ids), k, n = 0, tw[7], sum = 0, room, x = 3;
    for (k = 0; k < 8; k++) { r[n][0] = 3 + 65 * (k % 4); r[n][1] = k < 4 ? 72 : 130; r[n][2] = 63; r[n][3] = 56; n++; }
    r[n][0] = 264; r[n][1] = 72; r[n][2] = 53; r[n][3] = 114; n++;
    for (g_ps_long = 1;; g_ps_long = 0) {
        for (sum = 0, k = 0; k < nb; k++) { tw[k] = ui_text_w(F_B10S, ps_btn_label(ids[k])) + 12; sum += tw[k]; }
        if (!g_ps_long || sum + 2 * (nb - 1) <= 314) break;
    }
    room = 314 - 2 * (nb - 1) - sum;
    for (k = 0; k < nb; k++) {
        int w = tw[k] + room / nb + (k < room % nb);
        r[n][0] = x; r[n][1] = 189; r[n][2] = w; r[n][3] = 16; n++;
        x += w + 2;
    }
    return n;
}
/* the knobs, drawn once: 41 turns of the cap with its gold rim and pointer, and the ring's dots lit and unlit */
static uint32_t g_knob[41][31 * 31], g_dot[2][11][6 * 6];
static void knob_init(void)
{
    static int done;
    int a, px, py, i, j, d;
    if (done) return;
    done = 1;
    for (a = 0; a < 41; a++) {
        double ang = (a / 40.0 - 0.5) * 270.0 * 3.14159265 / 180.0, sx = sin(ang), sy = -cos(ang);
        double x0 = 22 + 4 * sx, y0 = 21 + 4 * sy, x1 = 22 + 12 * sx, y1 = 21 + 12 * sy;
        for (py = 0; py < 31; py++) for (px = 0; px < 31; px++) {
            int cov = 0;
            unsigned rs = 0, gs = 0, bs = 0;
            for (j = 0; j < 4; j++) for (i = 0; i < 4; i++) {
                double x = 7 + px + (i + 0.5) / 4, y = 6 + py + (j + 0.5) / 4, dd = sqrt((x - 22) * (x - 22) + (y - 21) * (y - 21));
                double vx = x1 - x0, vy = y1 - y0, tt = ((x - x0) * vx + (y - y0) * vy) / (vx * vx + vy * vy), qx, qy;
                uint32_t col;
                if (tt < 0) tt = 0;
                if (tt > 1) tt = 1;
                qx = x0 + tt * vx - x; qy = y0 + tt * vy - y;
                if (qx * qx + qy * qy <= 1.25 * 1.25) col = C_CREAM;
                else if (dd <= 13.25) col = C_BADGE;
                else if (dd <= 14.75) col = C_GOLD;
                else continue;
                cov++; rs += col >> 16 & 255; gs += col >> 8 & 255; bs += col & 255;
            }
            g_knob[a][py * 31 + px] = cov ? (uint32_t)(cov * 255 / 16) << 24 | (rs / cov) << 16 | (gs / cov) << 8 | (bs / cov) : 0;
        }
    }
    for (d = 0; d < 11; d++) {
        double ang = (-135.0 + 27.0 * d) * 3.14159265 / 180.0, cx = 22 + 19 * sin(ang), cy = 21 - 19 * cos(ang);
        int ox = (int)floor(cx) - 2, oy = (int)floor(cy) - 2, l;
        for (l = 0; l < 2; l++) for (py = 0; py < 6; py++) for (px = 0; px < 6; px++) {
            int cov = 0;
            for (j = 0; j < 4; j++) for (i = 0; i < 4; i++) {
                double x = ox + px + (i + 0.5) / 4, y = oy + py + (j + 0.5) / 4;
                if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= 1.7 * 1.7) cov++;
            }
            g_dot[l][d][py * 6 + px] = cov ? (uint32_t)(cov * 255 / 16) << 24 | ((l ? C_AMBER : C_DASH) & 0xFFFFFF) : 0;
        }
    }
}
static void knob_dot_xy(int d, int *x, int *y)
{
    double ang = (-135.0 + 27.0 * d) * 3.14159265 / 180.0;
    *x = (int)floor(22 + 19 * sin(ang)) - 2; *y = (int)floor(21 - 19 * cos(ang)) - 2;
}
/* a knob at x, y (its cell's corner): v 0..1, bipolar ones lit from the middle */
static void draw_knob_w(UiCanvas *c, int x, int y, int w, float v, int bipolar, int sel, const char *label)
{
    int d, sx = x + (w - 43) / 2, sy = y + 2, at = (int)(v * 10 + 0.5f);
    if (v < 0) v = 0;
    if (v > 1) v = 1;
    at = (int)(v * 10 + 0.5f);
    panel(c, x, y, w, 56, sel ? C_ACTIVE : C_PANEL);
    for (d = 0; d < 11; d++) {
        int dx, ddy, lit = bipolar ? (at >= 5 ? d >= 5 && d <= at : d <= 5 && d >= at) : d <= at && v > 0.001f;
        knob_dot_xy(d, &dx, &ddy);
        ui_blit(c, sx + dx, sy + ddy, 6, 6, g_dot[lit][d]);
    }
    ui_blit(c, sx + 7, sy + 6, 31, 31, g_knob[(int)(v * 40 + 0.5f)]);
    dtx_c(c, x + 1, w - 2, y + 42, F_B10B, 12, C_CREAM, label);
    if (sel) chosen(c, x, y, w, 56);
}
static void draw_knob(UiCanvas *c, int x, int y, float v, int bipolar, int sel, const char *label) { draw_knob_w(c, x, y, 63, v, bipolar, sel, label); }
static float ps_norm(const MdPadFx *f, int field)
{
    switch (field) {
    case PF_LOW: return (f->low + 12) / 24;
    case PF_MID: return (f->mid + 12) / 24;
    case PF_HIGH: return (f->high + 12) / 24;
    case PF_PAN: return (f->pan + 1) / 2;
    case PF_VOL: return f->vol / 1.5f;
    default: { float *p = pf_field((MdPadFx *)f, field); return p ? *p : 0; }
    }
}
static void ps_short(const MdPadFx *f, int field, char *v, size_t n)   /* the value, short enough for a knob */
{
    float x = *pf_field((MdPadFx *)f, field);
    if (field == PF_TONE) { if (x >= 0.99f) snprintf(v, n, "open"); else { int hz = (int)(180.0 * pow(2.0, x * 6.8) + 0.5); if (hz >= 1000) snprintf(v, n, "%.1fk", hz / 1000.0); else snprintf(v, n, "%d", hz); } }
    else if (field == PF_PAN) { if (fabsf(x) < 0.03f) snprintf(v, n, "C"); else snprintf(v, n, "%c%d", x < 0 ? 'L' : 'R', (int)floorf(fabsf(x) * 100 + 0.5f)); }
    else if (field == PF_LOW || field == PF_MID || field == PF_HIGH) snprintf(v, n, "%s%g", x > 0 ? "+" : "", x);
    else pf_value(f, field, v, n);
}
static void pad_context(char *o, size_t n)   /* the top bar on Pad sound: "6 · Arp · 4 bars" */
{
    MdPadInfo pi;
    MdCatchInfo ci;
    uint32_t col;
    char lb[24], bars[24];
    if (!pad_catch(S.sel, &pi, &ci, &col)) { snprintf(o, n, "Pad %d", S.sel + 1); return; }
    bars_text(ci.loop_len, bars, sizeof bars);
    snprintf(o, n, "%d " UI_MID " %s " UI_MID " %s", S.sel + 1, pad_lane(&pi, &ci, lb, sizeof lb), bars);
}
static void draw_padfx(UiCanvas *c)
{
    static const char *const KN[7] = { "Bass", "Middle", "Treble", "Tone", "Reverb", "Echo", "Pan" };
    static const char *const TURN[3] = { "Off", "At end", "Every loop" };
    int r[16][4], n = ps_rects(r), bh = body_h(), k, ids[7], nb = ps_buttons(ids), playing, pc = -1, bars;
    MdPadInfo pi;
    MdCatchInfo ci;
    uint32_t col;
    char lab[48], v[24];
    knob_init();
    if (!pad_catch(S.sel, &pi, &ci, &col)) { S.pop = 0; return; }
    if (S.popsel >= n) S.popsel = n - 1;
    /* the loop as heard: what's played this time round in amber, the rest from last time */
    playing = S.have && (S.ps.pads_playing >> S.sel & 1) && ci.loop_len > 0;
    if (playing) { pc = (int)(fmod(S.heard - S.ps.pad_start[S.sel], ci.loop_len) / ci.loop_len * 102); if (pc < 0) pc = 0; if (pc > 101) pc = 101; }
    panel(c, 3, 3, 314, 66, C_PANEL);
    bars = ci.loop_len / 16; if (bars < 1) bars = 1;
    for (k = 1; k < bars; k++) if (bars <= 16 || k % 4 == 0) ui_fill(c, 7 + 306 * k / bars, 6, 1, 60, C_EDGE);
    for (k = 0; k < 102; k++) {
        int h = S.wave[S.sel][k] ? S.wave[S.sel][k] : 1;
        ui_fill(c, 8 + 3 * k, 36 - h, 2, 2 * h, playing && k <= pc ? C_AMBER : 0xFF7A5A38u);
    }
    if (playing) ui_fill(c, 8 + 3 * pc, 5, 2, 62, C_CREAM);
    /* the knobs */
    for (k = 0; k < 7; k++) {
        int f = PS_FIELD[k], sel = S.popsel == k;
        if (sel) { ps_short(&pi.fx, f, v, sizeof v); snprintf(lab, sizeof lab, "%s %s", KN[k], v); }
        draw_knob(c, r[k][0], r[k][1], ps_norm(&pi.fx, f), f == PF_LOW || f == PF_MID || f == PF_HIGH || f == PF_PAN, sel, sel ? lab : KN[k]);
    }
    /* the turnaround */
    panel(c, r[PS_TURN][0], r[PS_TURN][1], 63, 56, S.popsel == PS_TURN ? C_ACTIVE : C_PANEL);
    dtx_c(c, r[PS_TURN][0] + 1, 61, r[PS_TURN][1] + 8, F_B10B, 12, C_DIM, "Turnaround");
    dtx_c(c, r[PS_TURN][0] + 2, 59, r[PS_TURN][1] + 26, F_B15B, 17, C_CREAM, TURN[pi.turn % 3]);
    if (S.popsel == PS_TURN) chosen(c, r[PS_TURN][0], r[PS_TURN][1], 63, 56);
    /* the volume fader */
    {
        int x = r[PS_VOL][0], y = r[PS_VOL][1], lit = (int)(pi.fx.vol / 1.5f * 14 + 0.5f), sy;
        panel(c, x, y, 53, 114, S.popsel == PS_VOL ? C_ACTIVE : C_PANEL);
        for (k = 0; k < 14; k++) seg(c, 273, 162 - 6 * k, 14, 4, k < lit, k == lit - 1 ? C_AMBER : C_GOLD, C_DASH);
        ui_fill(c, 301, 78, 2, 88, C_BADGE);
        sy = 78 + (int)((1 - pi.fx.vol / 1.5f) * 80 + 0.5f);
        ui_round(c, 293, sy, 18, 8, 2, C_CREAM);
        if (S.popsel == PS_VOL) { snprintf(lab, sizeof lab, "%d%%", (int)floorf(pi.fx.vol * 100 + 0.5f)); dtx_c(c, x + 1, 51, 171, F_B10B, 12, C_CREAM, lab); chosen(c, x, y, 53, 114); }
        else dtx_c(c, x + 1, 51, 171, F_B10B, 12, C_CREAM, "Volume");
    }
    /* the buttons */
    for (k = 0; k < nb; k++) {
        int *q = r[PS_BTN + k], sel = S.popsel == PS_BTN + k;
        panel(c, q[0], q[1], q[2], q[3], sel ? C_ACTIVE : C_PANEL);
        dtx_c(c, q[0] + 2, q[2] - 4, q[1] + 2, F_B10S, 12, ids[k] == PB_EMPTY && S.sure == 1 ? C_AMBER : C_CREAM, ps_btn_label(ids[k]));
        if (sel) chosen(c, q[0], q[1], q[2], q[3]);
    }
    if (S.popsel >= PS_BTN) hints(c, bh, UI_EM "A" UI_EN " do it|" UI_EM UI_PAD UI_EN " pick|" UI_EM "Y" UI_EN " hear|" UI_EM "B" UI_EN " back");
    else if (S.popsel == PS_TURN) hints(c, bh, UI_EM UI_PAD UI_EN " pick|" UI_EM "L2" UI_EN " back a step|" UI_EM "R2" UI_EN " next|" UI_EM "Y" UI_EN " hear|" UI_EM "B" UI_EN " back");
    else hints(c, bh, UI_EM UI_PAD UI_EN " pick|" UI_EM "L2" UI_EN " turn down|" UI_EM "R2" UI_EN " turn up|" UI_EM "Y" UI_EN " hear|" UI_EM "B" UI_EN " back");
}

/* ------------------------------------------------------------------ a band part's sound, and the band's effects */

/* The phone's choices (SOUND_OPTS in js/12-sounds-ui.js, LEADS, GM_PICKS in js/26-samples.js) */
typedef struct { const char *key, *name; } SndOpt;
static const SndOpt KIT_OPT[] = { { "gated", "80s gated" }, { "heavy", "Heavy rock" }, { "tight", "Tight electronic" }, { "industrial", "Industrial metal" }, { "brushes", "Brushes" } };
static const SndOpt BASS_OPT[] = { { "pulse", "Synthwave 8th pulse" }, { "octave", "Octave bounce" }, { "sub", "Deep sub" }, { "pick", "Picked rock bass" }, { "upright", "Upright (plucked)" }, { "grit", "Industrial grind" } };
static const SndOpt PAD_OPT[] = { { "saw", "Wide saw pad" }, { "choir", "Airy choir" }, { "organ", "Dark organ" }, { "strings", "Strings" }, { "supersaw", "Trance supersaw" }, { "drawbar", "Drawbar organ (wobbly)" } };
static const SndOpt ARP_OPT[] = { { "square", "Square" }, { "pluck", "Steel pluck" }, { "nylon", "Nylon pluck" }, { "bell", "Glass bell" }, { "supersaw", "Trance supersaw" }, { "lofi", "Lo-fi pocket synth" }, { "organ", "Drawbar organ" } };
static const SndOpt RHY_OPT[] = { { "chug", "Palm-muted chugs" }, { "gallop", "Gallop" }, { "sustain", "Big power chords" }, { "bossa", "Bossa nova" }, { "twang", "Country boom-chick" }, { "off", "Off" } };
static const SndOpt AC_OPT[] = { { "pluck", "Steel-string fingerpicking" }, { "nylon", "Nylon fingerpicking" } };
static const SndOpt TONE_OPT[] = { { "", "The synth guitar" } };
static const SndOpt LEAD_OPT[] = { { "synth", "Saw synth lead" }, { "guitar", "Overdriven guitar" }, { "square", "Square lead" }, { "brass", "Synth brass" }, { "pluck", "Acoustic pluck" },
                                   { "bell", "Glass bell" }, { "supersaw", "Trance supersaw" }, { "organ", "Drawbar organ" }, { "nylon", "Nylon guitar" }, { "twang", "Twangy slide guitar" },
                                   { "lofi", "Lo-fi pocket synth" }, { "choir", "Cinematic choir" } };
static const int GMP_DRUMS[] = { 0, 8, 16, 24, 25, 26, 32, 40, 48 }, GMP_BASS[] = { 32, 33, 34, 35, 36, 38, 39, 43, 87 },
                 GMP_PAD[] = { 48, 49, 44, 50, 52, 53, 54, 89, 88, 91, 95, 19, 16, 61, 0, 4 }, GMP_ARP[] = { 0, 4, 5, 6, 8, 9, 10, 11, 12, 13, 46, 45, 24, 25, 108, 114, 80, 81 },
                 GMP_MEL[] = { 0, 4, 5, 7, 11, 12, 24, 25, 26, 27, 29, 30, 40, 56, 60, 61, 65, 66, 71, 73, 75, 79, 22, 80, 81, 84, 46, 108, 114 },
                 GMP_AC[] = { 24, 25, 26, 27, 46, 105, 104, 107, 15 }, GMP_GTR[] = { 29, 30, 27, 28, 26, 25, 24, 84 };
#define NOPT(a) ((int)(sizeof a / sizeof a[0]))

/* a part's choices: its synth sounds, then the sampled ones picked for it, then (not for drums or the guitar's
   rhythm) all the others. key: the name the phone keeps; group 0 synth, 1 sampled. Returns how many. */
static char g_okey[160][10];
static const char *g_oname[160];
static int g_ogroup[160], g_nfirst;   /* g_nfirst: synth and picked ones, which L2 and R2 go through */
static int part_opts(int lay, int which)
{
    const SndOpt *so = NULL;
    const int *gp = NULL;
    int ns = 0, ng = 0, n = 0, k, all = 1, drums = lay == MD_LAY_DRUMS;
    switch (lay) {
    case MD_LAY_DRUMS: so = KIT_OPT; ns = NOPT(KIT_OPT); gp = GMP_DRUMS; ng = NOPT(GMP_DRUMS); all = 0; break;
    case MD_LAY_BASS: so = BASS_OPT; ns = NOPT(BASS_OPT); gp = GMP_BASS; ng = NOPT(GMP_BASS); break;
    case MD_LAY_PAD: so = PAD_OPT; ns = NOPT(PAD_OPT); gp = GMP_PAD; ng = NOPT(GMP_PAD); break;
    case MD_LAY_ARP: so = ARP_OPT; ns = NOPT(ARP_OPT); gp = GMP_ARP; ng = NOPT(GMP_ARP); break;
    case MD_LAY_ACOUSTIC: so = AC_OPT; ns = NOPT(AC_OPT); gp = GMP_AC; ng = NOPT(GMP_AC); break;
    case MD_LAY_GUITAR:
        if (which) { so = TONE_OPT; ns = 1; gp = GMP_GTR; ng = NOPT(GMP_GTR); }
        else { so = RHY_OPT; ns = NOPT(RHY_OPT); all = 0; }
        break;
    default: so = LEAD_OPT; ns = NOPT(LEAD_OPT); gp = GMP_MEL; ng = NOPT(GMP_MEL); break;
    }
    for (k = 0; k < ns; k++) { snprintf(g_okey[n], sizeof g_okey[n], "%s", so[k].key); g_oname[n] = so[k].name; g_ogroup[n++] = 0; }
    for (k = 0; k < ng; k++) {
        snprintf(g_okey[n], sizeof g_okey[n], drums ? "gmd:%d" : "gm:%d", gp[k]);
        g_oname[n] = snd_label(g_okey[n]); g_ogroup[n++] = 1;
    }
    g_nfirst = n;
    if (all) for (k = 0; k < 128 && n < 160; k++) {
        int j, had = 0;
        for (j = 0; j < ng; j++) if (gp[j] == k) had = 1;
        if (had) continue;
        snprintf(g_okey[n], sizeof g_okey[n], "gm:%d", k);
        g_oname[n] = snd_label(g_okey[n]); g_ogroup[n++] = 1;
    }
    return n;
}
static int is_lead(int lay) { return lay == MD_LAY_LEAD || lay == MD_LAY_RISE; }
/* the field of the sound a part's choice is kept in */
static char *snd_field(MdSound *o, int lay, int which)
{
    switch (lay) {
    case MD_LAY_DRUMS: return o->kit;
    case MD_LAY_BASS: return o->bass;
    case MD_LAY_PAD: return o->pad;
    case MD_LAY_ARP: return o->arp;
    case MD_LAY_ACOUSTIC: return o->ac;
    case MD_LAY_GUITAR: return which ? o->tone : o->rhythm;
    default: return NULL;
    }
}
static size_t snd_field_n(int lay, int which) { return lay == MD_LAY_GUITAR && which ? sizeof ((MdSound *)0)->tone : 16; }
static const char *opt_label(int lay, int which, const char *key)
{
    int n = part_opts(lay, which), k;
    for (k = 0; k < n; k++) if (!strcmp(g_okey[k], key)) return g_oname[k];
    return snd_label(key);
}
static int lead_on(const MdSound *o, const char *key) { int j; for (j = 0; j < o->nleads; j++) if (!strcmp(o->leads[j], key)) return 1; return 0; }

/* a sampled sound chosen here is got ready once it has stayed chosen a moment */
static void band_want(const char *key, double t)
{
    int code = md_gm_code(key);
    g_want_code[NPART] = code >= MD_GM ? code : 0; g_want_t[NPART] = t;
}
static void sound_put(MdSound *n)
{
    app_lock();
    if (md_song_set_sound(app.song, n) && app.player) md_player_sound(app.player, app.song);
    app_unlock();
}
static void snd_keep_was(void) { if (!S.snd.have0 && app.song) { md_song_sound(app.song, &S.snd.was); S.snd.have0 = 1; } }

/* the shaping knobs (layFx: openLaySheet in js/13-dice.js), in the phone's ranges */
enum { PK_LOW, PK_MID, PK_HIGH, PK_TONE, PK_RES, PK_DRIVE, PK_REV, PK_ECHO, PK_PAN, PK_COUNT };
static const char *const PK_NAME[PK_COUNT] = { "Bass", "Middle", "Treble", "Tone", "Res", "Drive", "Reverb", "Echo", "Pan" };
static const float PK_LO[PK_COUNT] = { -12, -12, -12, 0, 0, 0, 0, 0, -1 }, PK_HI[PK_COUNT] = { 12, 12, 12, 1, 1, 1, 1, 1, 1 };
static const double PK_STEP[PK_COUNT] = { 0.5, 0.5, 0.5, 0.05, 0.05, 0.05, 0.05, 0.05, 0.05 };
static float *pk_field(MdPadFx *f, int k)
{
    switch (k) {
    case PK_LOW: return &f->low; case PK_MID: return &f->mid; case PK_HIGH: return &f->high; case PK_TONE: return &f->tone;
    case PK_RES: return &f->res; case PK_DRIVE: return &f->drive; case PK_REV: return &f->reverb; case PK_ECHO: return &f->delay;
    default: return &f->pan;
    }
}
static void pk_short(MdPadFx *f, int k, char *v, size_t n)
{
    float x = *pk_field(f, k);
    if (k <= PK_HIGH) snprintf(v, n, "%s%g", x > 0 ? "+" : "", x);
    else if (k == PK_TONE) { if (x >= 0.99f) snprintf(v, n, "open"); else { int hz = (int)(180.0 * pow(2.0, x * 6.8) + 0.5); if (hz >= 1000) snprintf(v, n, "%.1fk", hz / 1000.0); else snprintf(v, n, "%d", hz); } }
    else if (k == PK_PAN) { if (fabsf(x) < 0.03f) snprintf(v, n, "C"); else snprintf(v, n, "%c%d", x < 0 ? 'L' : 'R', (int)floorf(fabsf(x) * 100 + 0.5f)); }
    else snprintf(v, n, "%d%%", (int)floorf(x * 100 + 0.5f));
}
/* a value a step up or down, worked out in double so 0.35 is saved as 0.35 (the phone's steps) */
static float step_val(float v, double st, int d, float lo, float hi)
{
    float x = (float)((floor(v / st + 0.5) + d) * st);
    if (x < lo) x = lo;
    if (x > hi) x = hi;
    if (fabsf(x) < 1e-6f) x = 0;
    return x;
}

/* ---- Part sound (X on a Band column): the part's instrument, nine knobs, its level, and buttons ---- */
enum { PI_INST, PI_INST2, PI_KNOB, PI_PART = PI_KNOB + PK_COUNT, PI_VOL, PI_BTN };
enum { PSB_ALONE, PSB_RESET, PSB_FX, PSB_COUNT };
/* where each part of the screen is; ids[] says what each rect is */
static int part_rects(int r[][4], int *ids)
{
    int n = 0, k, guitar = S.snd.part == MD_LAY_GUITAR;
    static const int BX[PSB_COUNT] = { 3, 108, 213 }, BW[PSB_COUNT] = { 103, 103, 104 };
    if (guitar) { r[n][0] = 3; r[n][1] = 3; r[n][2] = 155; r[n][3] = 66; ids[n++] = PI_INST; r[n][0] = 162; r[n][1] = 3; r[n][2] = 155; r[n][3] = 66; ids[n++] = PI_INST2; }
    else { r[n][0] = 3; r[n][1] = 3; r[n][2] = 314; r[n][3] = 66; ids[n++] = PI_INST; }
    for (k = 0; k < PK_COUNT + 1; k++) { r[n][0] = 3 + 52 * (k % 5); r[n][1] = k < 5 ? 72 : 130; r[n][2] = 50; r[n][3] = 56; ids[n++] = k < PK_COUNT ? PI_KNOB + k : PI_PART; }
    r[n][0] = 264; r[n][1] = 72; r[n][2] = 53; r[n][3] = 114; ids[n++] = PI_VOL;
    for (k = 0; k < PSB_COUNT; k++) { r[n][0] = BX[k]; r[n][1] = 189; r[n][2] = BW[k]; r[n][3] = 16; ids[n++] = PI_BTN + k; }
    return n;
}
static const char *part_name(int lay) { static const char *const N[8] = { "Drums", "Bass", "Pad", "Arp", "Guitar", "Lead", "Rising", "Acoustic" }; return N[lay & 7]; }
/* how the part is now: off, alone, out (another alone), resting (not in this part of the arrangement), playing, stopped */
static const char *part_state(int lay)
{
    MdBandInfo bi;
    if (S.band.off[lay]) return "off";
    if (S.band.solo >= 0 && S.band.solo != lay) return "out (another alone)";
    if (!(S.have && S.ps.band_on)) return S.band.solo == lay ? "alone, stopped" : "stopped";
    app_lock(); md_band_info(md_player_band_get(app.player), &bi); app_unlock();
    if (!(bi.layers >> lay & 1)) return lay == MD_LAY_ACOUSTIC ? "resting (plays in acoustic moments)" : "resting";
    return S.band.solo == lay ? "alone" : "playing";
}
static void part_context(char *o, size_t n)
{
    int l = S.snd.part;
    snprintf(o, n, "%s " UI_MID " %d%% " UI_MID " %s", part_name(l), (int)(S.band.mix[l] * 100 + 0.5f), part_state(l));
}
static void inst_tile(UiCanvas *c, int x, int y, int w, int h, const char *lab, const char *name, const char *sub, int sel)
{
    panel(c, x, y, w, h, sel ? C_ACTIVE : C_PANEL);
    panel_label(c, x + 6, y + 3, lab);
    if (ui_text_w(F_B15B, name) <= w - 12) dtx(c, x + 6, y + 17, F_B15B, 17, C_CREAM, name);
    else ui_wrap(c, x + 6, y + 15, w - 12, 2, F_B11B, C_CREAM, name);
    dtx_fit(c, x + 6, y + h - 16, w - 12, F_B10S, 12, C_DIM, sub);
    if (sel) chosen(c, x, y, w, h);
}
static void sub_of(const char *key, char *o, size_t n)
{
    int code = md_gm_code(key);
    if (code >= MD_GM) snprintf(o, n, "%s", app.gm ? (md_gm_ready(code) ? "sampled" : "sampled (getting it ready)") : "sampled: no pack here");
    else snprintf(o, n, "synth");
}
static void draw_partsound(UiCanvas *c)
{
    int r[24][4], ids[24], n, bh = body_h(), k, l = S.snd.part, sel;
    MdSound o;
    MdPadFx *f;
    char lab[48], v[24], sub[64], hb[200];
    if (!app.song || !app.player) { S.pop = 0; return; }
    knob_init();
    band_init();
    md_song_sound(app.song, &o);
    f = &o.lay[l];
    n = part_rects(r, ids);
    if (S.popsel >= n) S.popsel = n - 1;
    sel = ids[S.popsel];
    /* the instrument */
    if (is_lead(l)) {
        char names[200];
        size_t at = 0;
        names[0] = 0;
        for (k = 0; k < o.nleads && at + 4 < sizeof names; k++)
            at += (size_t)snprintf(names + at, sizeof names - at, "%s%s", k ? ", " : "", opt_label(l, 0, o.leads[k]));
        snprintf(lab, sizeof lab, o.nleads == 1 ? "VOICE (SHARED BY LEAD AND RISING)" : "%d VOICES TAKING TURNS (LEAD AND RISING)", o.nleads);
        panel(c, 3, 3, 314, 66, sel == PI_INST ? C_ACTIVE : C_PANEL);
        panel_label(c, 9, 6, lab);
        ui_wrap(c, 9, 19, 302, 3, F_B11B, C_CREAM, names);
        if (sel == PI_INST) chosen(c, 3, 3, 314, 66);
    } else if (l == MD_LAY_GUITAR) {
        inst_tile(c, 3, 3, 155, 66, "RHYTHM", opt_label(l, 0, o.rhythm), "how it plays", sel == PI_INST);
        sub_of(o.tone, sub, sizeof sub);
        inst_tile(c, 162, 3, 155, 66, "PLAYED ON", opt_label(l, 1, o.tone), o.tone[0] ? sub : "synth", sel == PI_INST2);
    } else {
        const char *key = snd_field(&o, l, 0);
        sub_of(key, sub, sizeof sub);
        inst_tile(c, 3, 3, 314, 66, l == MD_LAY_DRUMS ? "KIT" : "INSTRUMENT", opt_label(l, 0, key), sub, sel == PI_INST);
    }
    /* the knobs */
    for (k = 0; k < PK_COUNT; k++) {
        int q = 1 + (l == MD_LAY_GUITAR) + k, s1 = sel == PI_KNOB + k;
        float x = *pk_field(f, k), nv = k <= PK_HIGH ? (x + 12) / 24 : k == PK_PAN ? (x + 1) / 2 : x;
        if (s1) {
            pk_short(f, k, v, sizeof v);
            snprintf(lab, sizeof lab, "%s %s", PK_NAME[k], v);
            if (ui_text_w(F_B10B, lab) > 46) snprintf(lab, sizeof lab, "%s", v);
        }
        draw_knob_w(c, r[q][0], r[q][1], 50, nv, k <= PK_HIGH || k == PK_PAN, s1, s1 ? lab : PK_NAME[k]);
    }
    /* on, off or alone */
    {
        int q = 1 + (l == MD_LAY_GUITAR) + PK_COUNT, s1 = sel == PI_PART;
        const char *st = S.band.off[l] ? "Off" : S.band.solo == l ? "Alone" : "On";
        panel(c, r[q][0], r[q][1], 50, 56, s1 ? C_ACTIVE : C_PANEL);
        dtx_c(c, r[q][0] + 1, 48, r[q][1] + 8, F_B10B, 12, C_DIM, "Part");
        dtx_c(c, r[q][0] + 1, 48, r[q][1] + 26, F_B15B, 17, S.band.off[l] ? C_DIM : S.band.solo == l ? C_AMBER : C_CREAM, st);
        if (s1) chosen(c, r[q][0], r[q][1], 50, 56);
    }
    /* the level: its setting, and the part as heard in amber */
    {
        int x = 264, y = 72, set = S.band.mix[l] > 0 ? (int)(S.band.mix[l] * 14 + 0.5f) : 0, sy, live, out = S.band.off[l] || (S.band.solo >= 0 && S.band.solo != l);
        live = S.have && S.ps.band_on && !out ? (int)(S.band.mix[l] * S.blv[l] * 14 + 0.5f) : 0;
        if (live == 0 && S.have && S.ps.band_on && !out && S.blv[l] > 0.05f && set > 0) live = 1;
        panel(c, x, y, 53, 114, sel == PI_VOL ? C_ACTIVE : C_PANEL);
        for (k = 0; k < 14; k++) seg(c, 273, 162 - 6 * k, 14, 4, k < set, k < live ? C_AMBER : C_GOLD, C_DASH);
        ui_fill(c, 301, 78, 2, 88, C_BADGE);
        sy = 78 + (int)((1 - S.band.mix[l]) * 80 + 0.5f);
        ui_round(c, 293, sy, 18, 8, 2, C_CREAM);
        snprintf(lab, sizeof lab, "%d%%", (int)(S.band.mix[l] * 100 + 0.5f));
        dtx_c(c, x + 1, 51, 171, F_B10B, 12, C_CREAM, sel == PI_VOL ? lab : "Level");
        if (sel == PI_VOL) chosen(c, x, y, 53, 114);
    }
    /* the buttons */
    for (k = 0; k < PSB_COUNT; k++) {
        int *q = r[n - PSB_COUNT + k], s1 = sel == PI_BTN + k;
        const char *bl = k == PSB_ALONE ? (S.band.solo == l ? "Everything back" : "Alone") : k == PSB_RESET ? "Reset shaping" : "Band effects";
        panel(c, q[0], q[1], q[2], q[3], s1 ? C_ACTIVE : C_PANEL);
        dtx_c(c, q[0] + 2, q[2] - 4, q[1] + 2, F_B10S, 12, C_CREAM, bl);
        if (s1) chosen(c, q[0], q[1], q[2], q[3]);
    }
    {
        const char *st = S.have && S.ps.band_on ? "stop" : "start";
        if (sel == PI_INST || sel == PI_INST2) {
            if (is_lead(l)) snprintf(hb, sizeof hb, UI_EM "A" UI_EN " choose voices|" UI_EM UI_PAD UI_EN " pick|" UI_EM "Start" UI_EN " %s|" UI_EM "B" UI_EN " back", st);
            else snprintf(hb, sizeof hb, UI_EM "L2 R2" UI_EN " change|" UI_EM "A" UI_EN " list|" UI_EM UI_PAD UI_EN " pick|" UI_EM "Start" UI_EN " %s|" UI_EM "B" UI_EN " back", st);
        } else if (sel >= PI_BTN || sel == PI_PART)
            snprintf(hb, sizeof hb, UI_EM "A" UI_EN " %s|" UI_EM UI_PAD UI_EN " pick|" UI_EM "Y" UI_EN " alone|" UI_EM "Start" UI_EN " %s|" UI_EM "B" UI_EN " back", sel == PI_PART ? "on/off" : "do it", st);
        else snprintf(hb, sizeof hb, UI_EM UI_PAD UI_EN " pick|" UI_EM "L2" UI_EN " down|" UI_EM "R2" UI_EN " up|" UI_EM "Y" UI_EN " alone|" UI_EM "Start" UI_EN " %s|" UI_EM "B" UI_EN " back", st);
    }
    hints(c, bh, hb);
}
/* the list of a part's sounds (A on the instrument) */
static void draw_snd_list(UiCanvas *c)
{
    static Row rr[160];
    int n = part_opts(S.snd.part, S.snd.which), k, bh = body_h(), l = S.snd.part;
    MdSound o;
    const char *cur;
    char ttl[64];
    md_song_sound(app.song, &o);
    cur = is_lead(l) ? NULL : snd_field(&o, l, S.snd.which);
    if (S.snd.lsel >= n) S.snd.lsel = n - 1;
    for (k = 0; k < n; k++) {
        int on = cur ? !strcmp(cur, g_okey[k]) : lead_on(&o, g_okey[k]);
        rr[k] = row(g_oname[k], is_lead(l) ? (on ? "on" : "off") : on ? "chosen" : NULL);
        rr[k].sub = g_ogroup[k] ? (k < g_nfirst ? "sampled" : "sampled, all") : NULL;
        if (on) rr[k].dot = 1, rr[k].col = C_AMBER;
    }
    if (is_lead(l)) snprintf(ttl, sizeof ttl, "Voices for the lead and rising melodies");
    else if (l == MD_LAY_GUITAR) snprintf(ttl, sizeof ttl, S.snd.which ? "The guitar plays on" : "How the guitar plays");
    else snprintf(ttl, sizeof ttl, "%s sound", part_name(l));
    scr_box(c, 6, 4, 308, bh - 8, ttl);
    scr_rows(c, rr, n, S.snd.lsel, 10, 5 + scr_box_title_h(), 294, bh - 12 - scr_box_title_h());
    hints(c, bh, is_lead(l) ? UI_EM UI_TRU UI_TRD UI_EN " pick|" UI_EM "L2 R2" UI_EN " page|" UI_EM "A" UI_EN " on/off|" UI_EM "B" UI_EN " done"
                            : UI_EM UI_TRU UI_TRD UI_EN " pick|" UI_EM "L2 R2" UI_EN " page|" UI_EM "A" UI_EN " choose|" UI_EM "B" UI_EN " back");
}

/* ---- Band effects: the effects on the whole band (st.fx, st.gate; js/18-controls.js) ---- */
enum { FX_REVERB, FX_ECHO, FX_REPEATS, FX_DRIVE, FX_PUMP, FX_WIDTH, FX_WARMTH, FX_GATE, FX_DEFAULTS, FX_PUTBACK, FX_AUTO, FX_PART, FX_COUNT };
static float *fx_field(MdSound *o, int k)
{
    switch (k) {
    case FX_REVERB: return &o->reverb; case FX_ECHO: return &o->delay; case FX_REPEATS: return &o->feedback; case FX_DRIVE: return &o->drive;
    case FX_PUMP: return &o->sidechain; case FX_WIDTH: return &o->width; default: return &o->warmth;
    }
}
static int fx_rects(int r[][4])
{
    int n = 0, k;
    for (k = 0; k < 8; k++) { r[n][0] = 3 + 79 * (k % 4); r[n][1] = k < 4 ? 72 : 130; r[n][2] = 77; r[n][3] = 56; n++; }
    {   /* Defaults, Put back, Auto mix, and back */
        static const int X[4] = { 3, 72, 141, 238 }, W[4] = { 67, 67, 95, 79 };
        for (k = 0; k < 4; k++) { r[n][0] = X[k]; r[n][1] = 189; r[n][2] = W[k]; r[n][3] = 16; n++; }
    }
    return n;
}
static void draw_bandfx(UiCanvas *c)
{
    static const char *const NAME[7] = { "Reverb", "Echo", "Repeats", "Drive", "Pumping", "Width", "Warmth" };
    static const char *const SAY[FX_COUNT] = {
        "Reverb: the room the whole band plays in.", "Echo: a dotted-eighth echo on the band.", "Echo repeats: how many times the echo comes back.",
        "Guitar drive: how hard the rhythm guitar is distorted.", "Pumping: the bass and pad duck under each kick. A lot of it can sound thin.",
        "Stereo width: how wide the band is.", "Warmth: darkens the tops. Less is brighter.", "Gated reverb on the snare: the big 80s snare.",
        "Defaults: reverb 35%, echo 25%, repeats 35%, drive 60%, pumping 60%, width 60%, warmth 50%, gated reverb on.",
        "Put back: the effects as they were when the song was loaded.",
        "Auto mix listens to each part and keeps the band even, nothing overpowering. A changes its style, Off leaves your sliders alone.",
        "The sound of the part you came from." };
    int r[16][4], n = fx_rects(r), bh = body_h(), k, sel;
    MdSound o;
    MdBandSet bs;
    char lab[48], v[32];
    if (!app.song) { S.pop = 0; return; }
    if (app.player) md_band_get(md_player_band_get(app.player), &bs); else memset(&bs, 0, sizeof bs);
    knob_init();
    snd_keep_was();
    md_song_sound(app.song, &o);
    if (S.popsel >= n) S.popsel = n - 1;
    sel = S.popsel;
    panel(c, 3, 3, 314, 66, C_PANEL);
    panel_label(c, 9, 6, "BAND EFFECTS");
    dtx_r(c, 311, 6, F_B9S, 11, C_DIM, "saved with the song");
    ui_wrap(c, 9, 20, 302, 3, F_B11S, C_CREAM, SAY[sel]);
    for (k = 0; k < 7; k++) {
        float x = *fx_field(&o, k);
        if (sel == k) snprintf(lab, sizeof lab, "%s %d%%", NAME[k], (int)floorf(x * 100 + 0.5f));
        draw_knob_w(c, r[k][0], r[k][1], 77, x, 0, sel == k, sel == k ? lab : NAME[k]);
    }
    panel(c, r[FX_GATE][0], r[FX_GATE][1], 77, 56, sel == FX_GATE ? C_ACTIVE : C_PANEL);
    dtx_c(c, r[FX_GATE][0] + 1, 75, r[FX_GATE][1] + 8, F_B10B, 12, C_DIM, "Gated reverb");
    dtx_c(c, r[FX_GATE][0] + 1, 75, r[FX_GATE][1] + 26, F_B15B, 17, o.gate ? C_CREAM : C_DIM, o.gate ? "On" : "Off");
    if (sel == FX_GATE) chosen(c, r[FX_GATE][0], r[FX_GATE][1], 77, 56);
    for (k = 0; k < 4; k++) {
        int *q = r[FX_DEFAULTS + k], s1 = sel == FX_DEFAULTS + k;
        if (k == 3) snprintf(v, sizeof v, S.snd.from == 12 ? "%s sound" : "Back to Band", part_name(S.snd.part));
        else if (k == 2) snprintf(v, sizeof v, "Auto mix: %s", bs.am_on && bs.am_preset >= 0 && bs.am_preset < MD_AUTOMIX_COUNT ? AM_SHORT[bs.am_preset] : "Off");
        panel(c, q[0], q[1], q[2], q[3], s1 ? C_ACTIVE : C_PANEL);
        dtx_c(c, q[0] + 2, q[2] - 4, q[1] + 2, F_B10S, 12, C_CREAM, k == 0 ? "Defaults" : k == 1 ? "Put back" : v);
        if (s1) chosen(c, q[0], q[1], q[2], q[3]);
    }
    if (sel == FX_AUTO) hints(c, bh, UI_EM "A" UI_EN "/" UI_EM "R2" UI_EN " next style|" UI_EM "L2" UI_EN " back a style|" UI_EM "Start" UI_EN " band|" UI_EM "B" UI_EN " back");
    else if (sel >= FX_GATE) hints(c, bh, UI_EM "A" UI_EN " do it|" UI_EM UI_PAD UI_EN " pick|" UI_EM "Start" UI_EN " band|" UI_EM "B" UI_EN " back");
    else hints(c, bh, UI_EM UI_PAD UI_EN " pick|" UI_EM "L2" UI_EN " turn down|" UI_EM "R2" UI_EN " turn up|" UI_EM "Start" UI_EN " band|" UI_EM "B" UI_EN " back");
    (void)v;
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
        else { len_label(fi.src_len, a, sizeof a); snprintf(note, sizeof note, "%s " UI_MID " %s " UI_MID " %s", fi.src >= 0 && fi.src < g_ncat ? g_name[fi.src] : "", pad_lane(&pi, &ci, lb, sizeof lb), a); }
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
    default: snprintf(note, sizeof note, "Your original catch is never changed. The fitted version is saved as a new catch, and \"Put the original back\" appears on the pad's sound screen."); break;
    }
    snprintf(ttl, sizeof ttl, "Make pad %d fit another pad", S.fit.pad + 1);
    scr_box(c, 6, 4, 308, bh - 8, ttl);
    scr_rows(c, r, n, sel, 10, 5 + scr_box_title_h(), 294, bh - 8 - scr_box_title_h() - note_h - 5);
    ui_fill(c, 10, bh - 7 - note_h, 300, 1, C_EDGE);
    ui_wrap(c, 12, bh - 4 - note_h, 296, 3, th.hint, C_DIM, note);
    hints(c, bh, UI_EM UI_TRU UI_TRD UI_EN " row|" UI_EM UI_TRL " " UI_TRR UI_EN " change|" UI_EM "A" UI_EN " do it|" UI_EM "B" UI_EN " cancel");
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
static const char *const CPAD[6] = { "saw", "choir", "supersaw", "drawbar", "organ", "strings" };
static int comp_nsynth(int p) { return p == 1 || p == 4 ? 12 : p == 3 ? 6 : p == 5 ? 1 : 5; }   /* (the guitar's one: the synth guitar) */
/* Compose's sounds for a part (PARTS[]): its synth sounds (0..), then, with the sample pack, the sampled ones
   (MD_GM + n, MD_GMD + n): its short list for that part first (GM_PICKS in js/26-samples.js), then, but for drums,
   every instrument ("All instruments"). grp[] gets where each group starts. */
#define CSND_MAX 160
static int comp_sounds(int p, int *o, int grp[3])
{
    static const int PB[] = { 32, 33, 34, 35, 36, 38, 39, 43, 87 },
                     PM[] = { 0, 4, 5, 7, 11, 12, 24, 25, 26, 27, 29, 30, 40, 56, 60, 61, 65, 66, 71, 73, 75, 79, 22, 80, 81, 84, 46, 108, 114 },
                     PD[] = { 0, 8, 16, 24, 25, 26, 32, 40, 48 },
                     PP[] = { 48, 49, 44, 50, 52, 53, 54, 89, 88, 91, 95, 19, 16, 61, 0, 4 },
                     PA[] = { 0, 4, 5, 6, 8, 9, 10, 11, 12, 13, 46, 45, 24, 25, 108, 114, 80, 81 },
                     PG[] = { 29, 30, 27, 28, 26, 25, 24, 84 };
    static const int *const PK[NPART] = { PB, PM, PD, PP, PA, PG };
    static const int NPK[NPART] = { (int)(sizeof PB / sizeof *PB), (int)(sizeof PM / sizeof *PM), (int)(sizeof PD / sizeof *PD),
                                    (int)(sizeof PP / sizeof *PP), (int)(sizeof PA / sizeof *PA), (int)(sizeof PG / sizeof *PG) };
    const int *pk;
    int n = 0, i, j, npk;
    p = (p % NPART + NPART) % NPART;
    pk = PK[p]; npk = NPK[p];
    grp[0] = 0; grp[1] = grp[2] = -1;
    for (i = 0; i < comp_nsynth(p); i++) o[n++] = i;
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
static const char *comp_synth_name(int p, int c)
{
    c = (c % comp_nsynth(p) + comp_nsynth(p)) % comp_nsynth(p);
    switch (p) {
    case 0: return CBASS[c];
    case 2: return CKIT[c];
    case 3: return CPAD[c];
    case 5: return "synth guitar";
    default: return CINST[c];
    }
}
static const char *comp_snd_key(int p)    /* as a catch names it: 'pick', 'gm:33', 'gmd:25' ("" for the synth guitar) */
{
    int c = CP.snd[p];
    if (c >= MD_GM) return md_gm_key(c);
    return p == 5 ? "" : comp_synth_name(p, c);
}
static const char *comp_snd_name(int p)   /* for the screen: 'pick', 'Finger Bass', '808/909 kit' */
{
    int c = CP.snd[p];
    return c >= MD_GM ? md_gm_name(c) : comp_synth_name(p, c);
}
/* a sound as a catch names it, back to Compose's number for it (-1: none it knows, or sampled without the pack) */
static int comp_snd_of(int p, const char *key)
{
    int c = md_gm_code(key), k;
    if (c >= MD_GM) return app.gm && ((p == 2) == (c >= MD_GMD)) ? c : -1;
    if (p == 5) return key && *key ? -1 : 0;
    for (k = 0; key && k < comp_nsynth(p); k++) if (!strcmp(key, comp_synth_name(p, k))) return k;
    return -1;
}
/* ready-made chords, as degrees of the song's scale (i VI III VII in a minor key, and so on) */
static const int PRESET[5][4] = { { 0, 5, 2, 6 }, { 0, 3, 6, 2 }, { 0, 4, 5, 3 }, { 0, 6, 5, 6 }, { 0, 0, 3, 3 } };
#define NPRESET 5
#define OWN_CHORDS 99            /* CP.chords: your own, bar by bar */


static int comp_mode(void) { int k; for (k = 0; k < 6; k++) if (!strcmp(g_inf.scale, MODEK[k])) return k; return 0; }
static int chord_parse(const char *l, int *root, int *minor)   /* "C#m" -> 1, minor; 0 if it isn't a chord */
{
    int k;
    size_t L = 0;
    for (k = 0; k < 12; k++) { L = strlen(SHARP[k]); if (!strncmp(l, SHARP[k], L) && (L == 2 || l[1] != '#')) break; }
    if (k == 12) return 0;
    *root = k; *minor = l[L] == 'm' && l[L + 1] != 'a';
    return 1;
}
/* the chord in bar b: its root (0-11, the song's key counted in) and whether it's minor; label as the phone writes it */
static int comp_chord(int b, int *root, int *minor, char *lab, size_t n)
{
    const int *sc = MODES7[comp_mode()];
    if (CP.chords == OWN_CHORDS) {
        int v = CP.own[b % 16];
        *root = v / 2 % 12; *minor = v & 1;
    } else if (CP.chords >= 100) {
        char l[16];
        if (!md_song_pad_chord(app.song, CP.chords - 100, b, l, sizeof l) || !chord_parse(l, root, minor)) return 0;
    } else {
        int d = PRESET[CP.chords % NPRESET][b % 4];
        *root = (g_inf.key + sc[d]) % 12;
        *minor = ((sc[(d + 2) % 7] - sc[d] + 12) % 12) == 3;
    }
    snprintf(lab, n, "%s%s", SHARP[*root % 12], *minor ? "m" : "");
    return 1;
}
static void comp_chord_or_key(int b, int *root, int *minor)   /* the bar's chord, or the key's when there's none */
{
    char lab[16];
    if (!comp_chord(b, root, minor, lab, sizeof lab)) { *root = g_inf.key % 12; *minor = comp_mode() < 4; }
}
/* where a part's notes sit: the C its buttons count from, and the notes the screen shows around it */
static const int CBASE[NPART] = { 36, 60, 0, 48, 60, 36 };
/* the four notes the face buttons play now (B, Y, X, A: lowest first) */
static void comp_tones(int out[4])
{
    int part = S.comp.part, base = CBASE[part], i;
    if (CP.mode && part != 2) {   /* four notes of the scale in a row, from the window's degree */
        const int *sc = MODES7[comp_mode()];
        for (i = 0; i < 4; i++) { int d = CP.win[part] + i, o = d >= 0 ? d / 7 : -((-d + 6) / 7); out[i] = base + g_inf.key % 12 + sc[d - o * 7] + 12 * o; }
    } else {   /* the bar's chord: root, third, fifth, octave */
        int root = 0, minor = 0, r;
        comp_chord_or_key(S.comp.cur / 16, &root, &minor);
        r = base + root;
        if (part == 5 && r < 40) r += 12;   /* a guitar's power chords start from its low E */
        out[0] = r; out[1] = r + (minor ? 3 : 4); out[2] = r + 7; out[3] = r + 12;
        for (i = 0; i < 4; i++) out[i] += 12 * S.comp.oct;
    }
}
static int cmp_cnote(const void *a, const void *b) { const CNote *x = (const CNote *)a, *y = (const CNote *)b; return x->s != y->s ? x->s - y->s : x->part - y->part; }
static void comp_name(char *out, size_t n)   /* "Composed 3": one more than those already on the shelf */
{
    int i, most = 0;
    for (i = 0; i < g_ncat; i++) if (!strncmp(g_name[i], "Composed ", 9) && atoi(g_name[i] + 9) > most) most = atoi(g_name[i] + 9);
    snprintf(out, n, "Composed %d", most + 1);
}
static void comp_event(const CNote *e, int rel, char *o, size_t n)   /* one note as the phone writes it in a catch */
{
    static const char *const DK[6] = { "kick", "snare", "hat", "hat", "tom", "crash" }, *const DV[6] = { "0.9", "0.85", "0.7", "0.8", "0.85", "0.9" };
    int k = e->m >= 0 && e->m < 6 ? e->m : 0;
    switch (e->part) {
    case 2:
        snprintf(o, n, "{\"lane\":\"drums\",\"kind\":\"%s\",\"m\":%d,\"d\":1,\"v\":%s,\"kit\":\"%s\",%s\"rel\":%d}", DK[k], k == MD_DRUM_TOM ? e->x : 0, DV[k],
                 comp_snd_key(2), k == MD_DRUM_OPEN ? "\"open\":true," : k == MD_DRUM_HAT ? "\"open\":false," : "", rel);
        break;
    case 0: snprintf(o, n, "{\"lane\":\"bass\",\"kind\":\"bass\",\"m\":%d,\"d\":%d,\"v\":1,\"style\":\"%s\",\"rel\":%d}", e->m, e->len, comp_snd_key(0), rel); break;
    case 3: snprintf(o, n, "{\"lane\":\"pad\",\"kind\":\"pad\",\"m\":%d,\"d\":%d,\"v\":0.8,\"inst\":\"%s\",\"rel\":%d}", e->m, e->len, comp_snd_key(3), rel); break;
    case 4: snprintf(o, n, "{\"lane\":\"arp\",\"kind\":\"arp\",\"m\":%d,\"d\":%d,\"v\":0.9,\"inst\":\"%s\",\"rel\":%d}", e->m, e->len, comp_snd_key(4), rel); break;
    case 5: {
        char tone[32] = "";
        if (CP.snd[5] >= MD_GM) snprintf(tone, sizeof tone, "\"tone\":\"%s\",", comp_snd_key(5));
        snprintf(o, n, "{\"lane\":\"guitar\",\"kind\":\"pc\",\"m\":%d,\"d\":%d,\"v\":1,\"mute\":false,%s\"rel\":%d}", e->m, e->len, tone, rel);
        break;
    }
    default: snprintf(o, n, "{\"lane\":\"lead\",\"kind\":\"mel\",\"m\":%d,\"d\":%d,\"v\":1,\"inst\":\"%s\",\"under\":false,\"lvl\":1,\"rel\":%d}", e->m, e->len, comp_snd_key(1), rel); break;
    }
}
/* the composition as a catch object (the phone's sketch pad writes its recordings the same way) */
static char *comp_json(const char *name, size_t *len)
{
    static const char *const LN[NPART] = { "bass", "lead", "drums", "pad", "arp", "guitar" };
    size_t cap = 4096 + (size_t)CP.n * 200, o = 0;
    char *b = (char *)malloc(cap), lab[16], ev[240], bpm[32];
    int p, i, b2, first, any[NPART] = { 0 }, total = CP.bars * 16;
    CNote *srt = (CNote *)malloc(sizeof(CNote) * (size_t)(CP.n ? CP.n : 1));
    if (!b || !srt) { free(b); free(srt); return NULL; }
    memcpy(srt, CP.ev, sizeof(CNote) * (size_t)CP.n);
    qsort(srt, (size_t)CP.n, sizeof(CNote), cmp_cnote);
    for (i = 0; i < CP.n; i++) if (srt[i].s < total && (g_comp_only < 0 || srt[i].part == g_comp_only)) any[srt[i].part % NPART] = 1;
    snprintf(bpm, sizeof bpm, "%g", g_inf.bpm);
    o += (size_t)snprintf(b + o, cap - o, "{\"id\":\"\",\"name\":\"%s\",\"bars\":%d,\"key\":%d,\"scale\":\"%s\",\"bpm\":%s,\"chords\":[", name, CP.bars, g_inf.key, g_inf.scale, bpm);
    for (b2 = 0; b2 < CP.bars; b2++) {
        int root, minor;
        if (!comp_chord(b2, &root, &minor, lab, sizeof lab)) snprintf(lab, sizeof lab, "%s%s", SHARP[g_inf.key % 12], comp_mode() < 4 ? "m" : "");
        o += (size_t)snprintf(b + o, cap - o, "%s\"%s\"", b2 ? "," : "", lab);
    }
    o += (size_t)snprintf(b + o, cap - o, "],\"layers\":{");
    for (p = 0, first = 1; p < NPART; p++) {
        int f2 = 1;
        if (!any[p]) continue;
        o += (size_t)snprintf(b + o, cap - o, "%s\"%s\":[", first ? "" : ",", LN[p]); first = 0;
        for (i = 0; i < CP.n; i++) if (srt[i].part == p && srt[i].s < total) {
            CNote e = srt[i];
            if (e.part != 2 && e.s + e.len > total) e.len = total - e.s;
            comp_event(&e, e.s, ev, sizeof ev);
            o += (size_t)snprintf(b + o, cap - o, "%s%s", f2 ? "" : ",", ev); f2 = 0;
        }
        o += (size_t)snprintf(b + o, cap - o, "]");
    }
    o += (size_t)snprintf(b + o, cap - o, "},\"keep\":{");
    for (p = 0, first = 1; p < NPART; p++) if (any[p]) { o += (size_t)snprintf(b + o, cap - o, "%s\"%s\":true", first ? "" : ",", LN[p]); first = 0; }
    o += (size_t)snprintf(b + o, cap - o, "},\"stars\":0,\"saved\":true,\"made\":0}");
    free(srt);
    *len = o;
    return b;
}
static int comp_listening(void) { return S.have && S.ps.listening == MD_SCRATCH; }
/* the parts' effects on the composition being listened to (hold the lock): it's made again each time, dry */
static void fx_to_scratch(const MdFxChain *fx) { int l; for (l = 0; l < 8; l++) md_song_set_catch_fx(app.song, MD_SCRATCH, l, &fx[l]); }
static void fx_value(const MdFxChain *c, const char *part, char *o, size_t n)   /* the options' "Effects" row */
{
    if (!c->n) { snprintf(o, n, "none on %s", part); return; }
    if (c->n == 1) snprintf(o, n, "%s on %s", md_fx_name(c->slot[0].type), part);
    else snprintf(o, n, "%s and %d more on %s", md_fx_name(c->slot[0].type), c->n - 1, part);
}
static void comp_update(void)   /* what plays changes to what's written (from where it was) */
{
    size_t n;
    char *j;
    if (!app.player || !comp_listening()) return;
    if (!(j = comp_json("composing", &n))) return;
    app_lock(); if (!md_song_scratch(app.song, j, n)) fx_to_scratch(CP.fx); app_unlock();
    free(j);
}
static void comp_keep(void)   /* for undo: the notes, the length and the chords */
{
    CNote *c = (CNote *)malloc(sizeof(CNote) * (size_t)(CP.n ? CP.n : 1));
    CP.saved = 0;
    if (!c) return;
    memcpy(c, CP.ev, sizeof(CNote) * (size_t)CP.n);
    if (CP.nu == 24) { free(CP.undo[0].ev); memmove(&CP.undo[0], &CP.undo[1], sizeof CP.undo[0] * 23); CP.nu--; }
    CP.undo[CP.nu].ev = c; CP.undo[CP.nu].n = CP.n; CP.undo[CP.nu].bars = CP.bars; CP.undo[CP.nu].chords = CP.chords;
    memcpy(CP.undo[CP.nu].own, CP.own, sizeof CP.own);
    CP.nu++;
}
static void comp_undo(double t)
{
    if (!CP.nu) { scr_toast("Nothing to undo", t); return; }
    CP.nu--;
    CP.n = CP.undo[CP.nu].n; memcpy(CP.ev, CP.undo[CP.nu].ev, sizeof(CNote) * (size_t)CP.n);
    CP.bars = CP.undo[CP.nu].bars; CP.chords = CP.undo[CP.nu].chords; memcpy(CP.own, CP.undo[CP.nu].own, sizeof CP.own);
    free(CP.undo[CP.nu].ev); CP.undo[CP.nu].ev = NULL;
    if (S.comp.cur >= CP.bars * 16) S.comp.cur = 0;
    comp_update();
}
static void comp_preview(const CNote *e)
{
    char ev[200];
    CNote x = *e;
    if (!app.player) return;
    if (x.part != 2 && x.len > 4) x.len = 4;   /* a short preview is enough */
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
        fx_to_scratch(CP.fx);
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
    if (ci >= 0) for (i = 0; i < 8; i++) if (md_fx_chain_on(&CP.fx[i])) md_song_set_catch_fx(app.song, ci, i, &CP.fx[i]);   /* its effects */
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

static void draw_compose(UiCanvas *c, double t);
/* ---- Edit notes (Build 5.6): a pad's catch opened in Compose (Terry, Build 5.3's feedback: "go into the pad sound ... open
   up into compose ... set the loop ... edit the notes in between ... overwrite the existing pad"). Any layer the pad plays,
   a button puts a note at the cursor (again takes it out), the loop's start and end are set from the cursor, and "Write
   over pad N" puts a new catch on the pad. The original stays on the shelf ("Put original back" on Pad sound). ---- */
#define EMAX 4096                /* notes the editor holds */
enum { FXK_PAD, FXK_COMP, FXK_EDIT };   /* what the Effects page (pop 20) works on: a pad's own catch, Compose, Edit notes */
static int g_fxk, g_fx_pad = -1, g_fx_ci = -1, g_fx_back, g_fx_back_sel;
static void fx_open_comp(double t);
static void fx_open_edit(double t);
static void fx_close_page(void);
static struct {
    int on, pad, src, lane, n, nu, ls, ll, shift, changed, dset, has0, pad_lane, cpy;
    const MdSong *song;
    MdNote *ev;
    MdCatchShape sh;
    struct { int n, ls, ll; MdNote *ev; } undo[24];
    char name[80], id[48];
    unsigned char was[sizeof S.comp];   /* Compose as it was: put back on leaving */
    MdFxChain fx[8];             /* each layer's effects (Build 6.6): the catch's, changed here, written with the notes */
} ED;
int scr_goto = -1;
int scr_comp_editing(void) { return ED.on; }
static const int EDRUM[2][4] = { { MD_DRUM_KICK, MD_DRUM_SNARE, MD_DRUM_HAT, MD_DRUM_OPEN }, { MD_DRUM_TOM, MD_DRUM_TOM, MD_DRUM_TOM, MD_DRUM_CRASH } };
static const int ETOM[4] = { 44, 48, 52, 0 };
static const char *const EDRN[2][4] = { { "Kick", "Snare", "Hat", "Open hat" }, { "Low tom", "Mid tom", "High tom", "Crash" } };
static int ed_row(int drum) { return drum == MD_DRUM_OTHER ? MD_DRUM_CRASH : drum; }   /* 0 kick (lowest) .. 5 crash */

static void ed_undo_free(void) { int k; for (k = 0; k < ED.nu; k++) free(ED.undo[k].ev); ED.nu = 0; }
static int ed_lane_ok(int l)   /* the pad's one layer, or a kept one, or one with nothing in it yet */
{
    if (ED.pad_lane >= 0) return l == ED.pad_lane;
    return (ED.sh.keep >> l & 1) || !(ED.has0 >> l & 1);
}
static int ed_load(int ci)   /* the catch's notes into the editor: 0, -1 (no memory), -2 (too many) */
{
    MdCatchInfo inf;
    int n, k;
    if (!ED.ev && !(ED.ev = (MdNote *)malloc(sizeof(MdNote) * EMAX))) return -1;
    n = md_song_catch_notes(app.song, ci, ED.ev, EMAX, &ED.sh);
    if (n < 0) return -1;
    if (n > EMAX) return -2;
    if (!md_song_catch(app.song, ci, &inf)) return -1;
    ED.n = n; ED.src = ci; ED.ls = ED.sh.loop_start; ED.ll = ED.sh.loop_len; ED.changed = 0;
    ED.shift = g_inf.key - ED.sh.key;
    for (ED.has0 = 0, k = 0; k < n; k++) ED.has0 |= 1 << ED.ev[k].lane;
    snprintf(ED.name, sizeof ED.name, "%s", inf.name ? inf.name : "");
    snprintf(ED.id, sizeof ED.id, "%s", inf.id ? inf.id : "");
    for (k = 0; k < 8; k++) md_song_catch_fx(app.song, ci, k, &ED.fx[k]);
    ed_undo_free();
    return 0;
}
static void ed_end(void)   /* back to Compose as it was */
{
    if (!ED.on) return;
    if (comp_listening()) { app_lock(); md_player_listen(app.player, -1); app_unlock(); }
    ed_undo_free();
    ED.on = 0;
    memcpy(&S.comp, ED.was, sizeof S.comp);
    S.comp.flash = -1;
    if (S.pop == 15) S.pop = 0;
    if (S.pop == 20 && fxp_is_open() && g_fxk == FXK_EDIT) { fxp_close(); S.pop = 0; }
}
void scr_edit_end(void) { ed_end(); scr_ver++; }
static void edit_context(char *o, size_t n) { snprintf(o, n, "Pad %d " UI_MID " %.60s", ED.pad + 1, ED.name); }
/* the pad still has the catch being edited (it may have moved along the shelf); if not, editing ends */
static int ed_valid(double t)
{
    MdPadInfo pi;
    MdCatchInfo ci;
    char m[96];
    if (!ED.on) return 0;
    if (app.song == ED.song && md_song_pad(app.song, ED.pad, &pi) && md_song_catch(app.song, pi.catch_index, &ci) && ci.id && !strcmp(ci.id, ED.id)) {
        ED.src = pi.catch_index;
        return 1;
    }
    ed_end();
    snprintf(m, sizeof m, "Pad %d has changed, so editing its notes ended", ED.pad + 1);
    scr_toast(m, t);
    return 0;
}
/* Pad sound's "Edit notes": Compose opens with the pad's catch */
static int ed_open(int pad, double t)
{
    MdPadInfo pi;
    int r, k;
    if (!app.song || !md_song_pad(app.song, pad, &pi)) return 0;
    if (ED.on && ED.pad == pad && ed_valid(t)) return 1;   /* still open (L1 back to Edit pad): carry on where it was */
    if (S.have && S.ps.recording) { scr_toast("Not while recording", t); return 0; }
    if (ED.on) ed_end();
    r = ed_load(pi.catch_index);
    if (r == -2) { scr_toast("This catch has more notes than the editor holds (4096)", t); return 0; }
    if (r) { scr_toast("Couldn't open its notes (out of memory?)", t); return 0; }
    ED.pad = pad; ED.song = app.song; ED.pad_lane = pi.lane;
    ED.lane = pi.lane;   /* the pad's own layer, or the first it plays that has notes */
    for (k = 0; k < 8 && ED.lane < 0; k++) if ((ED.sh.keep >> k & 1) && (ED.has0 >> k & 1)) ED.lane = k;
    for (k = 0; k < 8 && ED.lane < 0; k++) if (ed_lane_ok(k)) ED.lane = k;
    if (ED.lane < 0) ED.lane = 0;
    if (comp_listening()) { app_lock(); md_player_listen(app.player, -1); app_unlock(); }
    memcpy(ED.was, &S.comp, sizeof S.comp);
    ED.on = 1; ED.dset = 0;
    S.comp.cur = ED.ls; S.comp.oct = 0; S.comp.flash = -1;
    if (S.comp.len > 4) S.comp.len = 2;
    app_log("edit: pad %d, %s (%d notes, %d bars, loop %d steps from %d)", pad + 1, ED.name, ED.n, ED.sh.bars, ED.ll, ED.ls);
    return 1;
}
/* the chord of bar b as the pad plays it (the catch's own chords, moved to the song's key) */
static int ed_chord(int b, int *root, int *minor, char *lab, size_t n)
{
    const char *l;
    int k;
    size_t L = 0;
    if (!ED.sh.nchords) return 0;
    l = ED.sh.chords[b % ED.sh.nchords];
    for (k = 0; k < 12; k++) { L = strlen(SHARP[k]); if (!strncmp(l, SHARP[k], L) && (L == 2 || l[1] != '#')) break; }
    if (k == 12) return 0;
    *root = ((k + ED.shift) % 12 + 12) % 12;
    *minor = l[L] == 'm' && l[L + 1] != 'a';
    snprintf(lab, n, "%s%s", SHARP[*root], *minor ? "m" : "");
    return 1;
}
/* where the buttons' notes start: around the layer's notes, or where that layer usually sits */
static int ed_base(void)
{
    static const int DEF[8] = { 36, 36, 48, 60, 48, 60, 60, 48 };
    long sum = 0;
    int k, cnt = 0;
    for (k = 0; k < ED.n; k++) if (ED.ev[k].lane == ED.lane) { sum += ED.ev[k].m + ED.shift; cnt++; }
    if (!cnt) return DEF[ED.lane & 7];
    k = (int)(sum / cnt) - 4;
    return k >= 0 ? k / 12 * 12 : -((-k + 11) / 12) * 12;
}
static void ed_tones(int out[4])   /* the four notes the face buttons put in now (as heard) */
{
    int base = ed_base(), i, w = CP.win[ED.lane == MD_LAY_BASS ? 0 : 1];
    if (CP.mode) {
        const int *sc = MODES7[comp_mode()];
        for (i = 0; i < 4; i++) { int d = w + i, o = d >= 0 ? d / 7 : -((-d + 6) / 7); out[i] = base + g_inf.key % 12 + sc[d - o * 7] + 12 * o; }
    } else {
        int root, minor, r;
        char lab[16];
        if (!ed_chord(S.comp.cur / 16, &root, &minor, lab, sizeof lab)) { root = g_inf.key % 12; minor = comp_mode() < 4; }
        r = base + root;
        out[0] = r; out[1] = r + (minor ? 3 : 4); out[2] = r + 7; out[3] = r + 12;
        for (i = 0; i < 4; i++) out[i] += 12 * S.comp.oct;
    }
}
static void ed_keep(void)   /* for undo */
{
    MdNote *c = (MdNote *)malloc(sizeof(MdNote) * (size_t)(ED.n ? ED.n : 1));
    ED.changed = 1;
    if (!c) return;
    memcpy(c, ED.ev, sizeof(MdNote) * (size_t)ED.n);
    if (ED.nu == 24) { free(ED.undo[0].ev); memmove(&ED.undo[0], &ED.undo[1], sizeof ED.undo[0] * 23); ED.nu--; }
    ED.undo[ED.nu].ev = c; ED.undo[ED.nu].n = ED.n; ED.undo[ED.nu].ls = ED.ls; ED.undo[ED.nu].ll = ED.ll;
    ED.nu++;
}
static void ed_update(void)   /* what plays changes to what's written */
{
    if (!app.player || !comp_listening()) return;
    app_lock(); if (!md_song_notes_scratch(app.song, ED.src, ED.ev, ED.n, ED.ls, ED.ll)) fx_to_scratch(ED.fx); app_unlock();
}
static void ed_preview(const MdNote *e)
{
    char ev[600];
    MdNote x = *e;
    if (!app.player) return;
    if (x.d > 4) x.d = 4;
    if (md_song_note_json(app.song, ED.src, &x, ED.shift, ev, sizeof ev)) return;
    app_lock(); md_player_play_now(app.player, ev, strlen(ev)); app_unlock();
}
static void ed_play(double t)
{
    if (!app.player) { scr_toast("No sound", t); return; }
    app_lock();
    if (comp_listening()) md_player_listen(app.player, -1);
    else if (!md_song_notes_scratch(app.song, ED.src, ED.ev, ED.n, ED.ls, ED.ll)) {
        fx_to_scratch(ED.fx);
        md_player_state(app.player, &S.ps);
        if (S.ps.pads_playing >> ED.pad & 1) md_player_pad_now(app.player, ED.pad);   /* (not twice over) */
        md_player_listen_pad(app.player, MD_SCRATCH, ED.pad);
    }
    md_player_state(app.player, &S.ps);
    app_unlock();
}
static void ed_write(double t)   /* "Write over pad N" */
{
    int r, pad = ED.pad;
    char m[160];
    if (S.have && S.ps.recording) { scr_toast("Not while recording", t); return; }
    app_lock();
    md_song_set_clock(app.song, app_clock());
    r = md_song_pad_overwrite(app.song, app.player, pad, ED.src, ED.ev, ED.n, ED.ls, ED.ll);
    if (r >= 0) { int l; for (l = 0; l < 8; l++) md_song_set_catch_fx(app.song, r, l, &ED.fx[l]); }   /* the effects as set here */
    md_song_info(app.song, &g_inf);
    app_unlock();
    if (r < 0) { scr_toast("Couldn't write it (out of memory?)", t); return; }
    real_init();
    app_log("edit: pad %d written over (%d notes, loop %d steps from %d)", pad + 1, ED.n, ED.ll, ED.ls);
    if (ed_load(r)) { ed_end(); scr_toast("Written, but the notes couldn't be opened again", t); return; }
    ed_update();
    snprintf(m, sizeof m, "Pad %d plays the edited version. Its original is kept: \"Put original back\" on Edit pad", pad + 1);
    scr_toast(m, t);
}
static int g_ps_back = -1;   /* Edit pad opens again on this pad once Pads is reached (leaving Edit notes) */
static void ed_leave(void)
{
    S.sel = ED.pad;
    g_ps_back = ED.pad;
    ed_end();
    scr_goto = S_PADS;
}
/* the app changed screens: from Edit notes (left, or L1 back), Pads opens on Edit pad, where Edit notes came from */
void scr_arrived(int from, int to)
{
    if (from == S_CHORDS && to != S_CHORDS) ch_leave();
    if (from == S_COMPOSE) hold_end(g_tnow);
    if (from == S_COMPOSE || to == S_COMPOSE) S.comp.r2 = 0;   /* (R2 let go of elsewhere: no delete left waiting) */
    if (to == S_CHORDS) { int code; ch_init(); code = md_gm_code(CH.inst[CH.part]); if (code >= MD_GM) app_gm_want(code); }
    {
    int pad = g_ps_back >= 0 ? g_ps_back : ED.on ? ED.pad : -1;
    g_ps_back = -1;
    if (from != S_COMPOSE || to != S_PADS || pad < 0 || !app.song) return;
    S.sel = pad; S.pop = 1; S.popsel = PS_BTN + 2; S.sure = 0;   /* (on its Edit notes button) */
    scr_ver++;
    }
}

/* ---- Copy and paste (Build 5.7): bars of one part, or of every part, from the cursor's bar, pasted at the cursor's bar
   over what was there. Compose and Edit notes share what was copied, so bars go from a pad into a composition and back. ---- */
static const int CPYB[4] = { 1, 2, 4, 8 };
static void copy_text(char *o, size_t n, int cpy, int edit)   /* "2 bars of this part" */
{
    int loop = edit && cpy % 5 == 4, all = cpy >= (edit ? 5 : 4), nb = loop ? 0 : CPYB[cpy % (edit ? 5 : 4)];
    if (loop) snprintf(o, n, "the loop, %s " UI_LEFT UI_RIGHT, all ? "every layer" : "this layer");
    else snprintf(o, n, "%d bar%s, %s " UI_LEFT UI_RIGHT, nb, nb == 1 ? "" : "s", all ? (edit ? "every layer" : "every part") : edit ? "this layer" : "this part");
}
static int part_of_lay(int lay)   /* a layer's part in Compose (rising and acoustic play as the lead) */
{
    int p;
    for (p = 0; p < NPART; p++) if (PLAY[p] == lay) return p;
    return 1;
}
static void clip_set(ClipNote *ev, int n, int len, int off, int one, const char *what)
{
    free(CLIP.ev);
    CLIP.ev = ev; CLIP.n = n; CLIP.len = len; CLIP.off = off; CLIP.one = one;
    snprintf(CLIP.what, sizeof CLIP.what, "%s", what);
}
static int clip_drums(void) { return CLIP.n && CLIP.ev[0].lay == MD_LAY_DRUMS; }
/* one part's notes going to another layer move by whole octaves to sit nearest where that layer plays */
static int clip_octaves(int to_lay, int centre)
{
    long sum = 0;
    int k;
    if (!CLIP.one || !CLIP.n || clip_drums() || CLIP.ev[0].lay == to_lay) return 0;
    for (k = 0; k < CLIP.n; k++) sum += CLIP.ev[k].m;
    return (int)floor((centre - (double)sum / CLIP.n) / 12.0 + 0.5) * 12;
}
static void paste_toast(int at, int grew, int sh, int lost, int skipped, double t)
{
    char m[160];
    size_t k = (size_t)snprintf(m, sizeof m, "Pasted %s at bar %d", CLIP.what, at / 16 + 1);
    if (at % 16) k += (size_t)snprintf(m + k, sizeof m - k, " step %d", at % 16 + 1);
    if (grew) k += (size_t)snprintf(m + k, sizeof m - k, "; it's %d bars now", grew);
    if (sh) k += (size_t)snprintf(m + k, sizeof m - k, ", %d octave%s %s", abs(sh) / 12, abs(sh) == 12 ? "" : "s", sh > 0 ? "up" : "down");
    if (lost) k += (size_t)snprintf(m + k, sizeof m - k, " (%d past the end left out)", lost);
    if (skipped) k += (size_t)snprintf(m + k, sizeof m - k, " (%d in layers the pad doesn't play left out)", skipped);
    scr_toast(m, t);
}
static void comp_copy(double t)
{
    int nb = CPYB[CP.cpy % 4], all = CP.cpy >= 4, b0 = S.comp.cur / 16 * 16, total = CP.bars * 16, k, n = 0, len;
    ClipNote *c;
    char what[48], m[96];
    if (b0 + nb * 16 > total) nb = (total - b0) / 16;
    len = nb * 16;
    if (!(c = (ClipNote *)malloc(sizeof *c * (size_t)(CP.n ? CP.n : 1)))) return;
    for (k = 0; k < CP.n; k++) {
        const CNote *e = &CP.ev[k];
        if (e->s < b0 || e->s >= b0 + len || (!all && e->part != S.comp.part)) continue;
        c[n].lay = PLAY[e->part]; c[n].rel = e->s - b0;
        if (e->part == 2) { c[n].drum = e->m; c[n].m = e->x; c[n].d = 1; }
        else { c[n].drum = -1; c[n].m = e->m; c[n].d = e->len; }
        n++;
    }
    if (!n) { free(c); scr_toast(all ? "Nothing in those bars to copy" : "This part has nothing in those bars to copy", t); return; }
    snprintf(what, sizeof what, "%d bar%s of %s", nb, nb == 1 ? "" : "s", all ? "every part" : PARTS[S.comp.part]);
    clip_set(c, n, len, 0, !all, what);
    snprintf(m, sizeof m, "Copied %s (%d note%s)", what, n, n == 1 ? "" : "s");
    scr_toast(m, t);
}
static void comp_paste(double t)
{
    static const int bb[5] = { 1, 2, 4, 8, 16 };
    int b0 = S.comp.cur / 16 * 16 + CLIP.off, end, k, j, part = S.comp.part, mask = 0, sh = 0, lost = 0, grew = 0;
    if (!CLIP.n) { scr_toast("Nothing copied yet: Copy some bars first", t); return; }
    if (CLIP.one) {
        if (clip_drums() != (part == 2)) { scr_toast(part == 2 ? "What's copied is notes: paste it into a part that plays notes" : "What's copied is drums: paste it into Drums", t); return; }
        mask = 1 << part;
        sh = clip_octaves(PLAY[part], CBASE[part] + 6);
    } else for (k = 0; k < CLIP.n; k++) mask |= 1 << part_of_lay(CLIP.ev[k].lay);
    end = b0 + CLIP.len;
    if (end > CP.bars * 16) {   /* the piece grows to take it, up to 16 bars */
        for (k = 0; k < 4 && bb[k] * 16 < end; k++) {}
        if (bb[k] > CP.bars) grew = bb[k];
    }
    comp_keep();
    if (grew) CP.bars = grew;
    if (end > CP.bars * 16) end = CP.bars * 16;
    for (k = j = 0; k < CP.n; k++) { const CNote *e = &CP.ev[k]; if (!(mask >> e->part & 1) || e->s < b0 || e->s >= end) CP.ev[j++] = *e; }
    CP.n = j;
    for (k = 0; k < CLIP.n; k++) {
        const ClipNote *x = &CLIP.ev[k];
        CNote e;
        memset(&e, 0, sizeof e);
        e.part = CLIP.one ? part : part_of_lay(x->lay); e.s = b0 + x->rel;
        if (e.s >= end || CP.n >= CMAX) { lost++; continue; }
        if (e.part == 2) { e.m = x->drum < 0 || x->drum == MD_DRUM_OTHER ? MD_DRUM_CRASH : x->drum; e.x = e.m == MD_DRUM_TOM ? x->m : 0; e.len = 1; }
        else { e.m = x->m + sh; e.len = x->d < 1 ? 1 : x->d; }
        CP.ev[CP.n++] = e;
    }
    comp_update();
    paste_toast(b0, grew, sh, lost, 0, t);
}
static void ed_copy(double t)
{
    int total = ED.sh.bars * 16, loop = ED.cpy % 5 == 4, all = ED.cpy >= 5, nb = loop ? 0 : CPYB[ED.cpy % 5], p0, len, k, n = 0;
    ClipNote *c;
    char what[48], m[96];
    if (loop) { p0 = ED.ls; len = ED.ll; }
    else { p0 = S.comp.cur / 16 * 16; if (p0 + nb * 16 > total) nb = (total - p0) / 16; len = nb * 16; }
    if (!(c = (ClipNote *)malloc(sizeof *c * (size_t)(ED.n ? ED.n : 1)))) return;
    for (k = 0; k < ED.n; k++) {
        const MdNote *e = &ED.ev[k];
        if (e->rel < p0 || e->rel >= p0 + len || (all ? !ed_lane_ok(e->lane) : e->lane != ED.lane)) continue;
        c[n].lay = e->lane; c[n].rel = e->rel - p0; c[n].d = e->d;
        if (e->lane == MD_LAY_DRUMS) { c[n].drum = e->drum; c[n].m = e->drum == MD_DRUM_TOM ? e->m : 0; }
        else { c[n].drum = -1; c[n].m = e->m + ED.shift; }
        n++;
    }
    if (!n) { free(c); scr_toast(all ? "Nothing there to copy" : "This layer has nothing there to copy", t); return; }
    if (loop) snprintf(what, sizeof what, "the loop of %s", all ? "every layer" : part_name(ED.lane));
    else snprintf(what, sizeof what, "%d bar%s of %s", nb, nb == 1 ? "" : "s", all ? "every layer" : part_name(ED.lane));
    clip_set(c, n, len, loop ? p0 % 16 : 0, !all, what);
    snprintf(m, sizeof m, "Copied %s (%d note%s)", what, n, n == 1 ? "" : "s");
    scr_toast(m, t);
}
static void ed_paste(double t)
{
    int total = ED.sh.bars * 16, p0 = S.comp.cur / 16 * 16 + CLIP.off, end, k, j, mask = 0, sh = 0, lost = 0, skipped = 0, lane = ED.lane, room;
    if (!CLIP.n) { scr_toast("Nothing copied yet: Copy some bars first", t); return; }
    if (CLIP.one) {
        if (clip_drums() != (lane == MD_LAY_DRUMS)) { scr_toast(lane == MD_LAY_DRUMS ? "What's copied is notes: choose a layer that plays notes" : "What's copied is drums: choose the drums layer", t); return; }
        mask = 1 << lane;
        sh = clip_octaves(lane, ed_base() + 6);
    } else for (k = 0; k < CLIP.n; k++) { if (ed_lane_ok(CLIP.ev[k].lay)) mask |= 1 << CLIP.ev[k].lay; else skipped++; }
    if (!mask) { scr_toast("This pad doesn't play the layers that were copied", t); return; }
    end = p0 + CLIP.len;
    if (end > total) end = total;
    for (k = 0, room = EMAX; k < ED.n; k++) if (!(mask >> ED.ev[k].lane & 1) || ED.ev[k].rel < p0 || ED.ev[k].rel >= end) room--;
    ed_keep();
    for (k = j = 0; k < ED.n; k++) { const MdNote *e = &ED.ev[k]; if (!(mask >> e->lane & 1) || e->rel < p0 || e->rel >= end) ED.ev[j++] = *e; }
    ED.n = j;
    for (k = 0; k < CLIP.n; k++) {
        const ClipNote *x = &CLIP.ev[k];
        MdNote e;
        int l = CLIP.one ? lane : x->lay;
        if (!(mask >> l & 1)) continue;
        memset(&e, 0, sizeof e);
        e.lane = l; e.rel = p0 + x->rel; e.d = x->d < 1 ? 1 : x->d; e.src = -1;
        if (e.rel >= end || room <= 0) { lost++; continue; }
        if (l == MD_LAY_DRUMS) { e.drum = x->drum < 0 ? MD_DRUM_KICK : x->drum; e.m = e.drum == MD_DRUM_TOM ? x->m : 0; e.d = 1; }
        else { e.drum = -1; e.m = x->m + sh - ED.shift; }
        ED.ev[ED.n++] = e; room--;
    }
    ed_update();
    paste_toast(p0, 0, sh, lost, skipped, t);
}

/* ---- Start from a catch (Build 5.7): a catch's notes come into Compose to build on (in the song's key), with its chords
   as your own and its sounds. Its layers go to the parts that play them; rising and acoustic to the lead. ---- */
static void key_of(const char *j, const char *key, char *out, size_t n)   /* "key":"value" from a note's JSON */
{
    char pat[24];
    const char *p, *q;
    *out = 0;
    snprintf(pat, sizeof pat, "\"%s\":\"", key);
    if (!(p = strstr(j, pat))) return;
    p += strlen(pat);
    if ((q = strchr(p, '"'))) snprintf(out, n, "%.*s", (int)(q - p), p);
}
static void comp_from(int ci, double t)
{
    static const int bb[5] = { 1, 2, 4, 8, 16 };
    static const char *const SK[NPART] = { "style", "inst", "kit", "inst", "inst", "tone" };
    MdNote *nv = (MdNote *)malloc(sizeof(MdNote) * EMAX);
    MdCatchShape sh;
    MdCatchInfo inf;
    char m[160], name[48];
    int n, k, shift, bars, total, got[NPART] = { 0 }, lost = 0, keep;
    if (!nv) return;
    n = md_song_catch_notes(app.song, ci, nv, EMAX, &sh);
    if (n < 0 || !md_song_catch(app.song, ci, &inf)) { free(nv); scr_toast("Couldn't open its notes (out of memory?)", t); return; }
    plain(inf.name ? inf.name : "", name, sizeof name);
    if (n > EMAX) { lost = n - EMAX; n = EMAX; }
    shift = ((g_inf.key - sh.key) % 12 + 12) % 12;
    if (shift > 6) shift -= 12;
    for (k = 0; k < 4 && bb[k] < sh.bars; k++) {}
    bars = bb[k]; total = bars * 16;
    keep = sh.keep ? sh.keep : 0xFF;
    comp_keep();
    CP.n = 0;
    for (k = 0; k < n; k++) {
        const MdNote *x = &nv[k];
        CNote e;
        int p;
        if (x->lane < 0 || x->lane > 7 || !(keep >> x->lane & 1)) continue;
        if (x->rel < 0 || x->rel >= total || CP.n >= CMAX) { lost++; continue; }
        p = part_of_lay(x->lane);
        memset(&e, 0, sizeof e);
        e.part = p; e.s = x->rel;
        if (p == 2) { e.m = ed_row(x->drum < 0 ? MD_DRUM_KICK : x->drum); e.x = x->drum == MD_DRUM_TOM ? x->m : 0; e.len = 1; }
        else { e.m = x->m + shift; e.len = x->d < 1 ? 1 : x->d; }
        CP.ev[CP.n++] = e;
        if (!got[p]) {   /* the part's sound: the one its first note plays */
            char j[600], v[48];
            int c;
            got[p] = 1;
            if (!md_song_note_json(app.song, ci, x, 0, j, sizeof j)) { key_of(j, SK[p], v, sizeof v); if ((c = comp_snd_of(p, v)) >= 0) CP.snd[p] = c; }
        }
    }
    free(nv);
    memset(CP.fx, 0, sizeof CP.fx);   /* its parts' effects, on the parts they came into */
    for (k = 0; k < 8; k++) md_fx_chain_init(&CP.fx[k]);
    for (k = 7; k >= 0; k--) { MdFxChain f; if (md_song_catch_fx(app.song, ci, k, &f)) CP.fx[PLAY[part_of_lay(k)]] = f; }
    CP.bars = bars;
    if (sh.nchords) {
        CP.chords = OWN_CHORDS; CP.has_own = 1;
        for (k = 0; k < 16; k++) {
            int r, mi;
            if (chord_parse(sh.chords[k % sh.nchords], &r, &mi)) CP.own[k] = ((r + shift) % 12 + 12) % 12 * 2 + mi;
            else CP.own[k] = g_inf.key % 12 * 2 + (comp_mode() < 4);
        }
    }
    S.comp.cur = 0; S.comp.oct = 0; CP.saved = 0;
    comp_update();
    k = (int)snprintf(m, sizeof m, "Started from \"%.28s\", %d bar%s", name, bars, bars == 1 ? "" : "s");
    if (lost) snprintf(m + k, sizeof m - (size_t)k, " (%d past 16 bars left out)", lost);
    scr_toast(m, t);
    app_log("compose: started from catch %d, %s (%d notes, %d bars, moved %d)", ci, name, CP.n, bars, shift);
}
/* the chords "This bar's chord" offers: the scale's own first, then the rest of the 24 (root * 2 + minor) */
static int chord_list(int *o)
{
    const int *sc = MODES7[comp_mode()];
    int n = 0, d, k, j;
    for (d = 0; d < 7; d++) o[n++] = (g_inf.key + sc[d]) % 12 * 2 + (((sc[(d + 2) % 7] - sc[d] + 12) % 12) == 3);
    for (k = 0; k < 24; k++) { for (j = 0; j < 7 && o[j] != k; j++) {} if (j == 7) o[n++] = k; }
    return n;
}

static void draw_edit(UiCanvas *c, double t)
{
    static const char *LEN[5] = { "1/16", "1/8", "1/4", "1/2", "1 bar" };
    static const uint32_t DC[6] = { 0xFFEBDDB8, 0xFFF29A35, 0xFF6FC7B4, 0xFFC79BD0, 0xFFE0B060, 0xFFF07060 };
    const int lens[5] = { 1, 2, 4, 8, 16 }, total = ED.sh.bars * 16;
    int bh = body_h(), lane = ED.lane, drums = lane == MD_LAY_DRUMS, win, X0 = 14, SW = 9, hy = 2, Y0, H, dh, dw, s, i, li = 0, ph = -1, lo, hi;
    int tones[4], hot[4], pw, end = ED.ls + ED.ll, mk[2], cnt = 0;
    char hdr[160], labs[4][16], tx[240];
    const char *lab[4];
    uint32_t pc = LAYC[lane & 7], LOOPC = 0xFF6FC7B4u;
    if (!app.song) { no_song(c, bh); return; }
    if (!ed_valid(t)) { draw_compose(c, t); return; }
    if (S.comp.cur >= total) S.comp.cur = 0;
    win = S.comp.cur / 32 * 32;
    for (i = 0; i < 5; i++) if (lens[i] == S.comp.len) li = i;
    if (comp_listening() && S.heard >= S.ps.listen_from) ph = ED.ls + (int)fmod(S.heard - S.ps.listen_from, ED.ll);
    pw = dtx(c, 5, hy, F_B13B, 15, pc, part_name(lane)) - 5;
    snprintf(hdr, sizeof hdr, " " UI_MID " bar %d of %d " UI_MID " step %d%s%s%s", S.comp.cur / 16 + 1, ED.sh.bars, S.comp.cur % 16 + 1,
             drums ? "" : " " UI_MID " ", drums ? "" : LEN[li], ED.changed ? " " UI_MID " changed" : "");
    dtx_fit(c, 5 + pw, hy + 2, 310 - pw, F_B10S, 12, C_DIM, hdr);
    if (drums) for (i = 0; i < 4; i++) { lab[i] = EDRN[ED.dset][i]; hot[i] = S.comp.flash == i; }
    else {
        ed_tones(tones);
        for (i = 0; i < 4; i++) { snprintf(labs[i], sizeof labs[i], "%s%d", SHARP[(tones[i] % 12 + 12) % 12], (tones[i] - (((tones[i] % 12) + 12) % 12)) / 12 - 1); lab[i] = labs[i]; hot[i] = S.comp.flash == i; }
    }
    { UiCanvas tmp = *c; tmp.cx1 = tmp.cx0; dh = diamond(&tmp, 0, 0, lab, hot, &dw); }
    Y0 = 35;
    H = bh - Y0 - dh - 11;
    if (H < 30) H = 30;
    /* the pitch range: this layer's notes and the buttons', at least two octaves */
    lo = 1000; hi = -1000;
    for (i = 0; i < ED.n; i++) if (ED.ev[i].lane == lane) { int m = ED.ev[i].m + ED.shift; if (m < lo) lo = m; if (m > hi) hi = m; cnt++; }
    if (!drums) for (i = 0; i < 4; i++) { if (tones[i] < lo) lo = tones[i]; if (tones[i] > hi) hi = tones[i]; }
    lo -= 2; hi += 2;
    if (hi - lo < 24) { int mid = (lo + hi) / 2; lo = mid - 12; hi = mid + 12; }
    panel(c, 3, 19, 314, Y0 - 19 + H + 3, C_PANEL);
    for (s = 0; s < 32; s++) {
        int st = win + s, past = st >= total, out = st < ED.ls || st >= end;
        ui_fill(c, X0 + s * SW, Y0, 1, H, past ? 0xFF1C1210u : s % 16 == 0 ? C_EDGE : s % 4 == 0 ? 0xFF3A2C22u : 0xFF2E201Au);
        if (past) ui_fill(c, X0 + s * SW + 1, Y0, SW - 1, H, 0xFF1A110Fu);
        else if (out) ui_fill(c, X0 + s * SW + 1, Y0, SW - 1, H, 0xFF20150Fu);   /* outside the loop: darker */
    }
    for (i = 0; i < 2 && win + i * 16 < total; i++) {
        char b[24], ch[16];
        int root, minor;
        if (ed_chord(win / 16 + i, &root, &minor, ch, sizeof ch)) snprintf(b, sizeof b, "%d " UI_MID " %s", win / 16 + i + 1, ch);
        else snprintf(b, sizeof b, "Bar %d", win / 16 + i + 1);
        dtx(c, X0 + i * 16 * SW + 2, 21, F_B10B, 12, C_GOLD, b);
    }
    if (drums) {
        int rh = H / 6;
        static const char D6[6] = { 'K', 'S', 'H', 'O', 'T', 'C' };
        for (i = 0; i < 6; i++) { char d[2] = { D6[i], 0 }; dtx(c, 5, Y0 + (5 - i) * rh + (rh - 11) / 2, F_B9B, 11, C_DIM, d); }
    }
    for (i = 0; i < ED.n; i++) {
        const MdNote *e = &ED.ev[i];
        int x, inl = e->rel >= ED.ls && e->rel < end;
        if (e->lane != lane || e->rel < win || e->rel >= win + 32 || e->rel >= total) continue;
        x = X0 + (e->rel - win) * SW + 1;
        if (drums) { int rh = H / 6, r = ed_row(e->drum); ui_round(c, x, Y0 + (5 - r) * rh + 1, SW - 1, rh - 2, 2, inl ? DC[r] : ui_mix(DC[r], C_BG, 40)); }
        else {
            int y = Y0 + H - 6 - (e->m + ED.shift - lo) * (H - 8) / (hi - lo), w = e->d * SW - 2;
            if (y < Y0) y = Y0;
            if (y > Y0 + H - 5) y = Y0 + H - 5;
            if (x + w > X0 + 32 * SW) w = X0 + 32 * SW - x;
            ui_round(c, x, y, w > 2 ? w : 2, 4, 1, inl ? pc : ui_mix(pc, C_BG, 40));
        }
    }
    /* the loop's start and end: teal lines with a flag */
    mk[0] = ED.ls; mk[1] = end;
    for (i = 0; i < 2; i++) if (mk[i] >= win && mk[i] <= win + 32 && !(i == 1 && mk[i] == win && win)) {
        int x = X0 + (mk[i] - win) * SW - (i == 1 && mk[i] == win + 32 ? 1 : 0);
        ui_fill(c, x, Y0, 2, H, LOOPC);
        ui_fill(c, i ? x - 5 : x, Y0 - 3, 7, 3, LOOPC);
    }
    ui_fill(c, X0 + (S.comp.cur - win) * SW, Y0 - 2, 2, H + 4, C_AMBER);
    if (ph >= win && ph < win + 32) ui_fill(c, X0 + (ph - win) * SW, Y0, 2, H, C_CREAM);
    diamond(c, 4, Y0 + H + 7, lab, hot, NULL);
    snprintf(tx, sizeof tx, "%s%sEach button puts its %s in at the cursor; again takes it out. %s",
             drums ? (ED.dset ? "Toms and crash (" UI_UP UI_DOWN " for the kit)." : "The kit (" UI_UP UI_DOWN " for toms and crash).")
                   : cnt ? "" : "Nothing in this layer yet.", drums || !cnt ? " " : "", drums ? "drum" : "note",
             comp_listening() ? "Start stops." : "Start hears the loop as the pad plays it.");
    strncat(tx, " Hold R2 and press a button to delete one.", sizeof tx - strlen(tx) - 1);
    ui_wrap(c, 4 + dw + 10, Y0 + H + 8, 320 - (4 + dw + 10) - 4, dh / ui_lh(F_B10S), F_B10S, C_DIM, tx);
    if (S.comp.r2) hints(c, bh, drums ? UI_EM "R2" UI_EN " held:|" UI_EM "ABXY" UI_EN " delete that drum here|" UI_EM "L2" UI_EN " undo"
                                      : UI_EM "R2" UI_EN " held:|" UI_EM "ABXY" UI_EN " delete that note at the line|" UI_EM "L2" UI_EN " undo");
    else hints(c, bh, drums ? UI_EM "ABXY" UI_EN " drum|" UI_EM UI_TRU UI_TRD UI_EN " toms|" UI_EM "R1" UI_EN " options|" UI_EM "L2" UI_EN " undo|" UI_EM "L1" UI_EN " back"
                       : UI_EM "ABXY" UI_EN " note|" UI_EM UI_TRU UI_TRD UI_EN " octave|" UI_EM "R2" UI_EN " length|" UI_EM "R1" UI_EN " options|" UI_EM "L2" UI_EN " undo|" UI_EM "L1" UI_EN " back");
}

/* Edit notes' options (R1) */
enum { EO_LANE, EO_FX, EO_NOTES, EO_GOTO, EO_LSTART, EO_LEND, EO_CLRSTEP, EO_COPY, EO_PASTE, EO_QUANT, EO_SAVE, EO_LEAVE, EO_COUNT };
static void q_open(int ed);
static void press_q_pop(int b, double t);
static void ed_end_text(char *o, size_t n)
{
    int end = ED.ls + ED.ll;
    if (end >= ED.sh.bars * 16) snprintf(o, n, "the end " UI_LEFT UI_RIGHT);
    else if (end % 16 == 0) snprintf(o, n, "end of bar %d " UI_LEFT UI_RIGHT, end / 16);
    else snprintf(o, n, "before bar %d step %d " UI_LEFT UI_RIGHT, end / 16 + 1, end % 16 + 1);
}
static void draw_ed_pop(UiCanvas *c)
{
    static const char *const L[EO_COUNT] = { "Layer", "Effects", "Notes", "Go to bar", "Loop starts", "Loop ends", "Clear this step", "Copy from this bar", "Paste at this bar", "Quantise", "", "" };
    Row r[EO_COUNT];
    char v[EO_COUNT][64], save[48], title[40];
    int k, bh = body_h(), w = 300, h;
    for (k = 0; k < EO_COUNT; k++) { v[k][0] = 0; r[k] = row(L[k], NULL); }
    if (ED.pad_lane >= 0) snprintf(v[EO_LANE], 64, "%s (the pad plays only this)", part_name(ED.lane));
    else snprintf(v[EO_LANE], 64, "%s " UI_LEFT UI_RIGHT, part_name(ED.lane));
    snprintf(v[EO_NOTES], 64, ED.lane == MD_LAY_DRUMS ? "drums" : CP.mode ? "scale " UI_LEFT UI_RIGHT : "chord " UI_LEFT UI_RIGHT);
    snprintf(v[EO_LSTART], 64, "bar %d step %d " UI_LEFT UI_RIGHT, ED.ls / 16 + 1, ED.ls % 16 + 1);
    ed_end_text(v[EO_LEND], 64);
    snprintf(v[EO_GOTO], 64, "bar %d of %d " UI_LEFT UI_RIGHT, S.comp.cur / 16 + 1, ED.sh.bars);
    copy_text(v[EO_COPY], 64, ED.cpy, 1);
    snprintf(v[EO_PASTE], 64, "%s", CLIP.n ? CLIP.what : "nothing copied yet");
    snprintf(v[EO_QUANT], 64, "pull notes into time");
    fx_value(&ED.fx[ED.lane & 7], part_name(ED.lane), v[EO_FX], 64);
    for (k = 0; k < EO_COUNT; k++) if (v[k][0]) r[k].v = v[k];
    snprintf(save, sizeof save, "Write over pad %d", ED.pad + 1);
    r[EO_SAVE].l = S.sure == 40 ? "Sure? Press A again" : save;
    r[EO_LEAVE].l = !ED.changed ? "Back to Edit pad" : S.sure == 41 ? "Sure? Press A again" : "Leave without saving";
    h = scr_box_title_h() + EO_COUNT * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    snprintf(title, sizeof title, "Editing pad %d", ED.pad + 1);
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, title);
    scr_rows(c, r, EO_COUNT, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h() + 1, w - 12, h - scr_box_title_h() - 4);
    if (S.popsel == EO_LSTART || S.popsel == EO_LEND)
        hints(c, bh, UI_EM UI_TRL " " UI_TRR UI_EN " a beat|" UI_EM "A" UI_EN " at the cursor|" UI_EM "B" UI_EN " close");
    else if (S.popsel == EO_SAVE)
        hints(c, bh, UI_EM "A" UI_EN " a new catch on the pad (the original kept)|" UI_EM "B" UI_EN " close");
    else if (S.popsel == EO_COPY)
        hints(c, bh, UI_EM UI_TRL " " UI_TRR UI_EN " how much|" UI_EM "A" UI_EN " copy|" UI_EM "B" UI_EN " close");
    else if (S.popsel == EO_PASTE)
        hints(c, bh, UI_EM "A" UI_EN " paste over what's there|" UI_EM "L2" UI_EN " undoes it|" UI_EM "B" UI_EN " close");
}
static void press_ed_pop(int b, double t)
{
    int d = b == B_RIGHT ? 1 : b == B_LEFT ? -1 : 0, k, total = ED.sh.bars * 16, end = ED.ls + ED.ll;
    if (b == B_UP) { S.popsel = (S.popsel + EO_COUNT - 1) % EO_COUNT; S.sure = 0; return; }
    if (b == B_DOWN) { S.popsel = (S.popsel + 1) % EO_COUNT; S.sure = 0; return; }
    if (b == B_B || b == B_R1) { S.pop = 0; S.sure = 0; return; }
    if (!d && b != B_A) return;
    switch (S.popsel) {
    case EO_LANE: {
        int l = ED.lane;
        if (!d) d = 1;
        for (k = 0; k < 8; k++) { l = (l + d + 8) % 8; if (ed_lane_ok(l)) break; }
        if (l != ED.lane) { ED.lane = l; S.comp.oct = 0; ED.dset = 0; }
        break;
    }
    case EO_NOTES: if (ED.lane != MD_LAY_DRUMS) CP.mode = !CP.mode; break;
    case EO_GOTO: if (!d) d = 1; S.comp.cur = (S.comp.cur / 16 + d + ED.sh.bars) % ED.sh.bars * 16; break;
    case EO_COPY: if (b == B_A) { S.pop = 0; ed_copy(t); } else ED.cpy = (ED.cpy + d + 10) % 10; break;
    case EO_PASTE: if (b == B_A) { S.pop = 0; ed_paste(t); } break;
    case EO_QUANT: if (b == B_A) q_open(1); break;
    case EO_FX: if (b == B_A) fx_open_edit(t); break;
    case EO_LSTART: {
        int ns = d ? ED.ls + 4 * d : S.comp.cur, ne = end;
        if (ns < 0) ns = 0;
        if (ns > total - 4) ns = total - 4;
        if (ns > ne - 4) { if (d) ns = ne - 4; else { ne = ns + ED.ll; if (ne > total) ne = total; if (ne - ns < 4) ne = ns + 4; } }
        if (ns == ED.ls && ne == end) break;
        ed_keep(); ED.ls = ns; ED.ll = ne - ns; ed_update();
        break;
    }
    case EO_LEND: {
        int ne = d ? end + 4 * d : S.comp.cur ? S.comp.cur : total;
        if (ne > total) ne = total;
        if (ne < ED.ls + 4) { if (!d) scr_toast("The loop ends at least a beat after it starts", t); ne = ED.ls + 4; }
        if (ne == end) break;
        ed_keep(); ED.ll = ne - ED.ls; ed_update();
        break;
    }
    case EO_CLRSTEP: if (b == B_A) {
        int j = 0, had = ED.n;
        for (k = 0; k < ED.n; k++) if (ED.ev[k].lane == ED.lane && ED.ev[k].rel == S.comp.cur) break;
        if (k == ED.n) { scr_toast("Nothing starts on this step", t); break; }
        ed_keep();
        for (k = 0; k < ED.n; k++) if (!(ED.ev[k].lane == ED.lane && ED.ev[k].rel == S.comp.cur)) ED.ev[j++] = ED.ev[k];
        ED.n = j; ed_update(); S.pop = 0;
        { char m[64]; snprintf(m, sizeof m, "Step cleared (%d note%s, L2 undoes it)", had - j, had - j == 1 ? "" : "s"); scr_toast(m, t); }
    } break;
    case EO_SAVE: if (b == B_A) { if (!confirmed(40, t)) return; S.pop = 0; ed_write(t); } break;
    case EO_LEAVE: if (b == B_A) { if (ED.changed && !confirmed(41, t)) return; S.pop = 0; ed_leave(); } break;
    default: break;
    }
}
/* holding a note's button (batch 3, after Build 5.9): a quick tap writes the length chosen (R2); held, the note lasts as long
   as the button is held, heard while it's held; a drum held repeats at the length chosen, like a drum machine's note repeat */
#define HOLD_TAP 0.3             /* held less than this: a tap */
static struct { int on, ed, idx, btn, len0, s, drums, hits, tag, tagn, total; double t0; } HOLD;
static double hold_step_s(void) { return 60.0 / (app.bpm > 20 ? app.bpm : 100) / 4.0; }
static void hold_sound(const char *ev)   /* a held note's sound, until it's let go of */
{
    MdEngine *E;
    if (!app.player) return;
    app_lock();
    E = md_player_engine(app.player);
    if (++HOLD.tagn <= 0) HOLD.tagn = 1;
    HOLD.tag = 50000 + HOLD.tagn % 10000;   /* (well away from Chords' tags) */
    md_note_tag(E, HOLD.tag);
    md_player_play_now(app.player, ev, strlen(ev));
    md_note_tag(E, 0);
    app_unlock();
}
static void hold_begin(int ed, int idx, int b, int s0, int drums, int total, double t)
{
    HOLD.on = 1; HOLD.ed = ed; HOLD.idx = idx; HOLD.btn = b; HOLD.len0 = S.comp.len; HOLD.s = s0; HOLD.drums = drums; HOLD.hits = 0;
    HOLD.total = total; HOLD.t0 = t; HOLD.tag = 0;
}
static void comp_event(const CNote *e, int rel, char *o, size_t n);
static int hold_len(double t)   /* the length so far, in steps */
{
    double el = t - HOLD.t0;
    int len = el < HOLD_TAP ? HOLD.len0 : (int)floor(el / hold_step_s() + 0.5);
    if (len < 1) len = 1;
    if (len > HOLD.total - HOLD.s) len = HOLD.total - HOLD.s;
    if (len > 64) len = 64;
    return len < 1 ? 1 : len;
}
static void ed_update(void);
static void ed_keep(void);
static void hold_tick(double t)   /* each frame while held: the note grows on the screen, a drum repeats */
{
    int len;
    if (!HOLD.on) return;
    if (t - HOLD.t0 < HOLD_TAP) return;
    if (HOLD.drums) {   /* a hit at each length step the hold has reached */
        int every = HOLD.len0 < 1 ? 1 : HOLD.len0, want = (int)floor((t - HOLD.t0) / (every * hold_step_s()));
        while (HOLD.hits < want && HOLD.hits < 64) {
            int s1 = HOLD.s + (HOLD.hits + 1) * every, k, had = 0;
            if (s1 >= HOLD.total) { HOLD.hits = want; break; }
            HOLD.hits++;
            if (HOLD.ed) {
                MdNote e = ED.ev[HOLD.idx];
                for (k = 0; k < ED.n; k++) if (ED.ev[k].lane == e.lane && ED.ev[k].rel == s1 && ED.ev[k].drum == e.drum && ED.ev[k].m == e.m) had = 1;
                if (!had && ED.n < EMAX) { e.rel = s1; e.src = -1; ED.ev[ED.n++] = e; ed_preview(&e); }
            } else {
                CNote e = CP.ev[HOLD.idx];
                for (k = 0; k < CP.n; k++) if (CP.ev[k].part == e.part && CP.ev[k].s == s1 && CP.ev[k].m == e.m && CP.ev[k].x == e.x) had = 1;
                if (!had && CP.n < CMAX) { e.s = s1; CP.ev[CP.n++] = e; comp_preview(&e); }
            }
            scr_ver++;
        }
        return;
    }
    len = hold_len(t);
    if (HOLD.ed) { if (ED.ev[HOLD.idx].d != len) { ED.ev[HOLD.idx].d = len; scr_ver++; } }
    else if (CP.ev[HOLD.idx].len != len) { CP.ev[HOLD.idx].len = len; scr_ver++; }
}
static void hold_end(double t)
{
    int len;
    char m[48];
    if (!HOLD.on) return;
    hold_tick(t);
    HOLD.on = 0;
    if (HOLD.tag && app.player) { app_lock(); md_release_tag(md_player_engine(app.player), HOLD.tag, 0.08f); app_unlock(); }
    HOLD.tag = 0;
    if (HOLD.drums) {
        if (!HOLD.ed && HOLD.hits) S.comp.cur = (HOLD.s + (HOLD.hits + 1) * HOLD.len0) % HOLD.total;
        else if (!HOLD.ed) S.comp.cur = (HOLD.s + HOLD.len0) % HOLD.total;
        if (HOLD.hits) { snprintf(m, sizeof m, "%d hits", HOLD.hits + 1); scr_toast(m, t); }
    } else {
        len = hold_len(t);
        if (HOLD.ed) ED.ev[HOLD.idx].d = len; else CP.ev[HOLD.idx].len = len;
        if (!HOLD.ed && CP.ev[HOLD.idx].part != 3) S.comp.cur = (HOLD.s + len) % HOLD.total;   /* (the pad's notes stack where they are) */
        if (t - HOLD.t0 >= HOLD_TAP) { snprintf(m, sizeof m, "Held: %d step%s", len, len == 1 ? "" : "s"); scr_toast(m, t); }
    }
    if (HOLD.ed) ed_update(); else comp_update();
    scr_ver++;
}
/* deleting a note at the line (Build 6.2): R2 held and a note's button. A drum: that button's drum on this step. A
   note: that button's note starting here or still sounding here; failing that, the only note there (one a step on
   Bass, Lead, Arp and Guitar). Undo (L2) brings it back */
static const char *const DEL_DRUM[2][4] = { { "the kick", "the snare", "the hat", "the open hat" }, { "the low tom", "the mid tom", "the high tom", "the crash" } };
static void del_name(int m, char *out, size_t n) { snprintf(out, n, "%s%d", SHARPS[((m % 12) + 12) % 12], m / 12 - 1); }
static int over(int s0, int len, int cur, int total) { return ((cur - s0) % total + total) % total < (len < 1 ? 1 : len); }   /* sounding at cur (round the loop too) */
static void comp_delete(int i, double t)
{
    int part = S.comp.part % NPART, cur = S.comp.cur, total = CP.bars * 16, k, hit = -1, n = 0, any = -1, tones[4];
    char m[96], nm[16];
    if (part == 2) {
        int dm = EDRUM[CP.dset][i], dx = dm == MD_DRUM_TOM ? ETOM[i] : 0;
        for (k = 0; k < CP.n; k++) if (CP.ev[k].part == 2 && CP.ev[k].s == cur && CP.ev[k].m == dm && (dm != MD_DRUM_TOM || CP.ev[k].x == dx)) hit = k;
        if (hit < 0) { snprintf(m, sizeof m, "No %s on this step", DEL_DRUM[CP.dset][i] + 4); scr_toast(m, t); return; }
        snprintf(m, sizeof m, "Deleted %s (L2 brings it back)", DEL_DRUM[CP.dset][i]);
    } else {
        comp_tones(tones);
        for (k = 0; k < CP.n; k++) {
            const CNote *x = &CP.ev[k];
            if (x->part != part || !over(x->s, x->len, cur, total)) continue;
            if (x->m == tones[i] && (hit < 0 || x->s == cur)) hit = k;
            if (any < 0 || x->s == cur) any = k;
            n++;
        }
        if (hit < 0 && n == 1) hit = any;
        if (hit < 0) { scr_toast(n ? "Several notes here: hold R2 and press the one to delete" : "No note at the line", t); return; }
        del_name(CP.ev[hit].m, nm, sizeof nm);
        snprintf(m, sizeof m, "Deleted %s (L2 brings it back)", nm);
    }
    app_log("compose: %s", m);
    comp_keep();
    CP.ev[hit] = CP.ev[--CP.n];
    comp_update();
    S.comp.flash = i; S.comp.ft = t;
    scr_toast(m, t);
    scr_ver++;
}
static void ed_delete(int i, double t)
{
    int cur = S.comp.cur, total = ED.sh.bars * 16, k, hit = -1, n = 0, any = -1, tn[4];
    char m[96], nm[16];
    if (ED.lane == MD_LAY_DRUMS) {
        int dr = EDRUM[ED.dset][i], dm = dr == MD_DRUM_TOM ? ETOM[i] : 0;
        for (k = 0; k < ED.n; k++) if (ED.ev[k].lane == ED.lane && ED.ev[k].rel == cur && ED.ev[k].drum == dr && (dr != MD_DRUM_TOM || ED.ev[k].m == dm)) hit = k;
        if (hit < 0) { snprintf(m, sizeof m, "No %s on this step", DEL_DRUM[ED.dset][i] + 4); scr_toast(m, t); return; }
        snprintf(m, sizeof m, "Deleted %s (L2 brings it back)", DEL_DRUM[ED.dset][i]);
    } else {
        ed_tones(tn);
        for (k = 0; k < ED.n; k++) {
            const MdNote *x = &ED.ev[k];
            if (x->lane != ED.lane || !over(x->rel, (int)(x->d + 0.5f), cur, total)) continue;
            if (x->m == tn[i] - ED.shift && (hit < 0 || x->rel == cur)) hit = k;
            if (any < 0 || x->rel == cur) any = k;
            n++;
        }
        if (hit < 0 && n == 1) hit = any;
        if (hit < 0) { scr_toast(n ? "Several notes here: hold R2 and press the one to delete" : "No note at the line", t); return; }
        del_name(ED.ev[hit].m + ED.shift, nm, sizeof nm);
        snprintf(m, sizeof m, "Deleted %s (L2 brings it back)", nm);
    }
    app_log("edit notes: %s", m);
    ed_keep();
    ED.ev[hit] = ED.ev[--ED.n];
    ed_update();
    S.comp.flash = i; S.comp.ft = t;
    scr_toast(m, t);
    scr_ver++;
}
static void press_edit(int b, double t)
{
    int i = b == B_B ? 0 : b == B_Y ? 1 : b == B_X ? 2 : b == B_A ? 3 : -1, k, total = ED.sh.bars * 16;
    if (HOLD.on && b != HOLD.btn) hold_end(t);
    if (!ed_valid(t)) return;
    if (S.pop == 20) { if (fxp_press(b, t)) fx_close_page(); return; }
    if (S.pop == 15) { press_ed_pop(b, t); return; }
    if (S.pop == 19) { press_q_pop(b, t); return; }
    if (i >= 0 && S.comp.r2) { S.comp.r2_used = 1; ed_delete(i, t); return; }
    if (i >= 0) {
        MdNote e;
        int had = -1;
        memset(&e, 0, sizeof e);
        e.lane = ED.lane; e.rel = S.comp.cur; e.src = -1;
        if (ED.lane == MD_LAY_DRUMS) { e.drum = EDRUM[ED.dset][i]; e.m = e.drum == MD_DRUM_TOM ? ETOM[i] : 0; e.d = 1; }
        else { int tn[4]; ed_tones(tn); e.drum = -1; e.m = tn[i] - ED.shift; e.d = S.comp.len; }
        for (k = 0; k < ED.n; k++) {
            const MdNote *x = &ED.ev[k];
            if (x->lane != e.lane || x->rel != e.rel) continue;
            if (e.lane == MD_LAY_DRUMS ? x->drum == e.drum && (e.drum != MD_DRUM_TOM || x->m == e.m) : x->m == e.m) had = k;
        }
        if (had < 0 && ED.n >= EMAX) { scr_toast("That's as many notes as the editor holds", t); return; }
        ed_keep();
        hold_end(t);   /* (another button still held: that note is finished first) */
        if (had >= 0) ED.ev[had] = ED.ev[--ED.n];   /* the same note again comes out */
        else {
            ED.ev[ED.n++] = e;
            if (e.lane == MD_LAY_DRUMS) ed_preview(&e);
            else { char ev[600]; MdNote x = e; x.d = 64; if (!md_song_note_json(app.song, ED.src, &x, ED.shift, ev, sizeof ev)) hold_sound(ev); }
            hold_begin(1, ED.n - 1, b, e.rel, e.lane == MD_LAY_DRUMS, total, t);
        }
        S.comp.flash = i; S.comp.ft = t;
        ed_update();
        return;
    }
    if (b == B_LEFT) S.comp.cur = (S.comp.cur + total - 1) % total;
    else if (b == B_RIGHT) S.comp.cur = (S.comp.cur + 1) % total;
    else if (b == B_UP || b == B_DOWN) {
        int d = b == B_UP ? 1 : -1;
        if (ED.lane == MD_LAY_DRUMS) ED.dset = d > 0;
        else if (CP.mode) { int *w = &CP.win[ED.lane == MD_LAY_BASS ? 0 : 1]; *w = clamp(*w + 2 * d, -7, 10); }
        else S.comp.oct = clamp(S.comp.oct + d, -2, 2);
    }
    else if (b == B_R2) { S.comp.r2 = 1; S.comp.r2_used = 0; }   /* the length changes when it's let go of, unless a note was deleted */
    else if (b == B_L2) {
        if (!ED.nu) { scr_toast("Nothing to undo", t); return; }
        ED.nu--;
        memcpy(ED.ev, ED.undo[ED.nu].ev, sizeof(MdNote) * (size_t)ED.undo[ED.nu].n);
        ED.n = ED.undo[ED.nu].n; ED.ls = ED.undo[ED.nu].ls; ED.ll = ED.undo[ED.nu].ll;
        free(ED.undo[ED.nu].ev);
        ed_update();
    }
    else if (b == B_R1) { S.pop = 15; S.popsel = 0; S.sure = 0; }
    else if (b == B_START) ed_play(t);
}

static void draw_compose(UiCanvas *c, double t)
{
    static const char *LEN[5] = { "1/16", "1/8", "1/4", "1/2", "1 bar" };
    static const uint32_t DC[6] = { 0xFFEBDDB8, 0xFFF29A35, 0xFF6FC7B4, 0xFFC79BD0, 0xFFE0B060, 0xFFF07060 };
    const int lens[5] = { 1, 2, 4, 8, 16 }, total = CP.bars * 16;
    int bh = body_h(), part = S.comp.part % NPART, drums = part == 2, win = S.comp.cur / 32 * 32, X0 = 14, SW = 9, hy = 2, Y0, H, dh, dw, s, i, li = 0;
    int tones[4], hot[4], pw, lo = CBASE[part] - 12, hi = CBASE[part] + 28, ph = -1;
    char hdr[120], labs[4][16], tx[200];
    const char *lab[4], *go;
    uint32_t pc = LAYC[PLAY[part]];
    if (!app.song) { no_song(c, bh); return; }
    if (ED.on && ed_valid(t)) { draw_edit(c, t); return; }
    if (S.comp.cur >= total) S.comp.cur = 0, win = 0;
    for (i = 0; i < 5; i++) if (lens[i] == S.comp.len) li = i;
    if (comp_listening() && S.heard >= S.ps.listen_from) ph = (int)fmod(S.heard - S.ps.listen_from, total);
    pw = dtx(c, 5, hy, F_B13B, 15, pc, PARTS[part]) - 5;
    snprintf(hdr, sizeof hdr, " " UI_MID " bar %d of %d " UI_MID " step %d%s%s%s", S.comp.cur / 16 + 1, CP.bars, S.comp.cur % 16 + 1,
             drums ? "" : " " UI_MID " ", drums ? "" : LEN[li], CP.saved ? " " UI_MID " saved" : "");
    dtx_fit(c, 5 + pw, hy + 2, 310 - pw, F_B10S, 12, C_DIM, hdr);
    comp_tones(tones);
    for (i = 0; i < 4; i++) {
        if (drums) lab[i] = EDRN[CP.dset][i];
        else {
            snprintf(labs[i], sizeof labs[i], "%s%d", SHARP[(tones[i] % 12 + 12) % 12], (tones[i] - (tones[i] % 12 + 12) % 12) / 12 - 1); lab[i] = labs[i];
            if (tones[i] - 2 < lo) lo = tones[i] - 2;
            if (tones[i] + 2 > hi) hi = tones[i] + 2;
        }
        hot[i] = S.comp.flash == i;
    }
    for (i = 0; i < CP.n; i++) if (CP.ev[i].part == part && !drums && CP.ev[i].s >= win && CP.ev[i].s < win + 32) {
        if (CP.ev[i].m - 1 < lo) lo = CP.ev[i].m - 1;
        if (CP.ev[i].m + 1 > hi) hi = CP.ev[i].m + 1;
    }
    {
        UiCanvas tmp = *c;
        tmp.cx1 = tmp.cx0;   /* measure only */
        dh = diamond(&tmp, 0, 0, lab, hot, &dw);
    }
    Y0 = 35;
    H = bh - Y0 - dh - 11;
    if (H < 30) H = 30;
    panel(c, 3, 19, 314, Y0 - 19 + H + 3, C_PANEL);
    for (s = 0; s < 32; s++) {
        int past = win + s >= total;
        ui_fill(c, X0 + s * SW, Y0, 1, H, past ? 0xFF1C1210u : s % 16 == 0 ? C_EDGE : s % 4 == 0 ? 0xFF3A2C22u : 0xFF2E201Au);
        if (past) ui_fill(c, X0 + s * SW + 1, Y0, SW - 1, H, 0xFF1A110Fu);
    }
    for (i = 0; i < 2 && win + i * 16 < total; i++) {
        char b[24], ch[16];
        int root, minor;
        if (comp_chord((win / 16) + i, &root, &minor, ch, sizeof ch)) snprintf(b, sizeof b, "%d " UI_MID " %s", win / 16 + i + 1, ch);
        else snprintf(b, sizeof b, "Bar %d", win / 16 + i + 1);
        dtx(c, X0 + i * 16 * SW + 2, 21, F_B10B, 12, C_GOLD, b);
    }
    if (drums) {
        int rh = H / 6;
        static const char D6[6] = { 'K', 'S', 'H', 'O', 'T', 'C' };
        for (i = 0; i < 6; i++) { char d[2] = { D6[i], 0 }; dtx(c, 5, Y0 + (5 - i) * rh + (rh - 11) / 2, F_B9B, 11, C_DIM, d); }
    }
    for (int pass = 0; pass < 2; pass++)   /* the other parts faintly first, then this one */
        for (i = 0; i < CP.n; i++) {
            const CNote *e = &CP.ev[i];
            int x, mine = e->part == part;
            if (mine != pass || e->s < win || e->s >= win + 32 || e->s >= total) continue;
            x = X0 + (e->s - win) * SW + 1;
            if (drums) { if (mine) { int rh = H / 6, r = ed_row(e->m); ui_round(c, x, Y0 + (5 - r) * rh + 1, SW - 1, rh - 2, 2, DC[r]); } }
            else if (e->part != 2 && (mine || (e->m >= lo && e->m <= hi))) {
                int y = Y0 + H - 6 - (e->m - lo) * (H - 8) / (hi - lo), w = e->len * SW - 2;
                if (y < Y0) y = Y0;
                if (y > Y0 + H - 5) y = Y0 + H - 5;
                if (x + w > X0 + 32 * SW) w = X0 + 32 * SW - x;
                ui_round(c, x, y, w > 2 ? w : 2, mine ? 5 : 3, 1, mine ? pc : ui_mix(LAYC[PLAY[e->part % NPART]], C_BG, 35));
            }
        }
    ui_fill(c, X0 + (S.comp.cur - win) * SW, Y0 - 2, 2, H + 4, C_AMBER);
    if (ph >= win && ph < win + 32) ui_fill(c, X0 + (ph - win) * SW, Y0, 2, H, C_CREAM);
    diamond(c, 4, Y0 + H + 7, lab, hot, NULL);
    go = comp_listening() ? "Start stops." : "Start plays it.";
    if (drums) snprintf(tx, sizeof tx, "Each button is a drum (again to take it out). %s %s", CP.dset ? UI_UP UI_DOWN " for the kit." : UI_UP UI_DOWN " for toms and crash.", go);
    else if (part == 3) snprintf(tx, sizeof tx, "Each button adds its note here, so notes stack into chords (again takes it out). %s", go);
    else if (CP.mode) snprintf(tx, sizeof tx, "The buttons play notes of the scale (" UI_UP UI_DOWN " move along it). %s", go);
    else { char ch[16]; int r, m; if (!comp_chord(S.comp.cur / 16, &r, &m, ch, sizeof ch)) snprintf(ch, sizeof ch, "?");
           snprintf(tx, sizeof tx, "The buttons play the notes of %s, this bar's chord. %s", ch, go); }
    strncat(tx, " Hold R2 and press a button to delete one.", sizeof tx - strlen(tx) - 1);
    ui_wrap(c, 4 + dw + 10, Y0 + H + 8, 320 - (4 + dw + 10) - 4, dh / ui_lh(F_B10S), F_B10S, C_DIM, tx);
    if (S.comp.r2) hints(c, bh, drums ? UI_EM "R2" UI_EN " held:|" UI_EM "ABXY" UI_EN " delete that drum here|" UI_EM "L2" UI_EN " undo"
                                      : UI_EM "R2" UI_EN " held:|" UI_EM "ABXY" UI_EN " delete that note at the line|" UI_EM "L2" UI_EN " undo");
    else hints(c, bh, drums ? UI_EM "ABXY" UI_EN " drum|" UI_EM UI_TRU UI_TRD UI_EN " toms|" UI_EM "R2" UI_EN " step|" UI_EM "R1" UI_EN " options|" UI_EM "L2" UI_EN " undo"
                       : CP.mode ? UI_EM "ABXY" UI_EN " note|" UI_EM UI_TRU UI_TRD UI_EN " scale|" UI_EM "R2" UI_EN " length|" UI_EM "R1" UI_EN " options|" UI_EM "L2" UI_EN " undo"
                                 : UI_EM "ABXY" UI_EN " note|" UI_EM UI_TRU UI_TRD UI_EN " octave|" UI_EM "R2" UI_EN " length|" UI_EM "R1" UI_EN " options|" UI_EM "L2" UI_EN " undo");
}

/* the composition's options (R1) */
enum { CO_PART, CO_NOTES, CO_BARS, CO_GOTO, CO_CHORDS, CO_BARCHORD, CO_WITH, CO_SOUND, CO_FX, CO_COPY, CO_PASTE, CO_QUANT, CO_CLRBAR, CO_CLRPART, CO_FROM, CO_SAVE, CO_NEW, CO_COUNT };
static void chords_text(char *o, size_t n)
{
    int b, root, minor;
    size_t k = 0;
    char lab[16];
    o[0] = 0;
    if (CP.chords >= 100) k += (size_t)snprintf(o, n, "pad %d: ", CP.chords - 100 + 1);
    else if (CP.chords == OWN_CHORDS) k += (size_t)snprintf(o, n, "yours: ");
    for (b = 0; b < 4 && b < CP.bars && k + 8 < n; b++) if (comp_chord(b, &root, &minor, lab, sizeof lab)) k += (size_t)snprintf(o + k, n - k, "%s%s", b ? " " : "", lab);
    if (CP.bars > 4 && k + 4 < n) snprintf(o + k, n - k, " " UI_ELL);
}
static void draw_comp_pop(UiCanvas *c)
{
    static const char *const L[CO_COUNT] = { "Part", "Notes", "Length", "Go to bar", "Chords", "This bar's chord", "Play along with", "Sound",
                                             "Effects", "Copy from this bar", "Paste at this bar", "Quantise", "Clear this bar", "Clear this part", "Start from a catch",
                                             "Save to a free pad", "Start again" };
    Row r[CO_COUNT];
    char v[CO_COUNT][64];
    int k, bh = body_h(), w = 300, h, p = S.comp.part % NPART;
    for (k = 0; k < CO_COUNT; k++) { v[k][0] = 0; r[k] = row(L[k], NULL); }
    snprintf(v[CO_PART], 64, "%s " UI_LEFT UI_RIGHT, PARTS[p]);
    snprintf(v[CO_NOTES], 64, "%s", p == 2 ? "drums" : CP.mode ? "scale " UI_LEFT UI_RIGHT : "chord " UI_LEFT UI_RIGHT);
    snprintf(v[CO_BARS], 64, "%d bar%s " UI_LEFT UI_RIGHT, CP.bars, CP.bars > 1 ? "s" : "");
    snprintf(v[CO_GOTO], 64, "bar %d of %d " UI_LEFT UI_RIGHT, S.comp.cur / 16 + 1, CP.bars);
    chords_text(v[CO_CHORDS], 56); strcat(v[CO_CHORDS], " " UI_LEFT UI_RIGHT);
    { char ch[16]; int ro, mi; if (!comp_chord(S.comp.cur / 16, &ro, &mi, ch, sizeof ch)) snprintf(ch, sizeof ch, "none");
      snprintf(v[CO_BARCHORD], 64, "%s (bar %d) " UI_LEFT UI_RIGHT, ch, S.comp.cur / 16 + 1); }
    if (CP.with >= 0) snprintf(v[CO_WITH], 64, "pad %d " UI_LEFT UI_RIGHT, CP.with + 1); else snprintf(v[CO_WITH], 64, "nothing " UI_LEFT UI_RIGHT);
    snprintf(v[CO_SOUND], 64, "%s%s " UI_LEFT UI_RIGHT, comp_snd_name(p), CP.snd[p] >= MD_GM && !md_gm_ready(CP.snd[p]) ? " (loading)" : "");
    if (CP.snd[p] >= MD_GM) r[CO_SOUND].l = "Sampled";
    fx_value(&CP.fx[PLAY[p]], PARTS[p], v[CO_FX], 64);
    copy_text(v[CO_COPY], 64, CP.cpy, 0);
    snprintf(v[CO_PASTE], 64, "%s", CLIP.n ? CLIP.what : "nothing copied yet");
    snprintf(v[CO_QUANT], 64, "pull notes into time");
    if (g_nc) { CP.from = (CP.from % g_nc + g_nc) % g_nc; snprintf(v[CO_FROM], 64, "%.48s " UI_LEFT UI_RIGHT, g_name[g_ord[CP.from]]); }
    else snprintf(v[CO_FROM], 64, "no catches yet");
    for (k = 0; k < CO_COUNT; k++) if (v[k][0]) r[k].v = v[k];
    if (S.sure == 30) r[CO_NEW].l = "Sure? Press A again";
    if (S.sure == 31) r[CO_CLRPART].l = "Sure? Press A again";
    if (S.sure == 32) r[CO_FROM].l = "Sure? Press A again";
    h = scr_box_title_h() + CO_COUNT * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, "Composing");
    scr_rows(c, r, CO_COUNT, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h() + 1, w - 12, h - scr_box_title_h() - 4);
    switch (S.popsel) {
    case CO_SOUND:   /* X goes from the synth sounds to the sampled ones (then all of them) */
        if (app.gm) hints(c, bh, p == 2 ? UI_EM UI_TRL " " UI_TRR UI_EN " kit|" UI_EM "X" UI_EN " synth or sampled|" UI_EM "B" UI_EN " close"
                                        : UI_EM UI_TRL " " UI_TRR UI_EN " sound|" UI_EM "X" UI_EN " synth, sampled, all|" UI_EM "B" UI_EN " close");
        break;
    case CO_BARCHORD: hints(c, bh, UI_EM UI_TRL " " UI_TRR UI_EN " chord (the key's first)|" UI_EM "B" UI_EN " close"); break;
    case CO_COPY: hints(c, bh, UI_EM UI_TRL " " UI_TRR UI_EN " how much|" UI_EM "A" UI_EN " copy|" UI_EM "B" UI_EN " close"); break;
    case CO_PASTE: hints(c, bh, UI_EM "A" UI_EN " paste over what's there|" UI_EM "L2" UI_EN " undoes it|" UI_EM "B" UI_EN " close"); break;
    case CO_FROM: hints(c, bh, UI_EM UI_TRL " " UI_TRR UI_EN " catch|" UI_EM "A" UI_EN " start from it|" UI_EM "B" UI_EN " close"); break;
    default: break;
    }
}
static void press_comp_pop(int b, double t)
{
    int d = b == B_RIGHT ? 1 : b == B_LEFT ? -1 : 0, k, n, p = S.comp.part % NPART;
    if (b == B_UP) { S.popsel = (S.popsel + CO_COUNT - 1) % CO_COUNT; S.sure = 0; return; }
    if (b == B_DOWN) { S.popsel = (S.popsel + 1) % CO_COUNT; S.sure = 0; return; }
    if (b == B_B || b == B_R1) { S.pop = 0; S.sure = 0; return; }
    if (b == B_X && S.popsel == CO_SOUND) {   /* to the next list: synth, the short sampled list, all of them */
        int o[CSND_MAX], grp[3], no = comp_sounds(p, o, grp), cur = 0, g = 0;
        for (k = 0; k < no; k++) if (o[k] == CP.snd[p]) cur = k;
        for (k = 0; k < 3; k++) if (grp[k] >= 0 && cur >= grp[k]) g = k;
        for (k = 1; k <= 3; k++) if (grp[(g + k) % 3] >= 0) { g = (g + k) % 3; break; }
        if (no) { CP.snd[p] = o[grp[g]]; comp_want(CP.snd[p], t); comp_update(); }
        return;
    }
    if (!d && b != B_A) return;
    if (!d) d = 1;
    switch (S.popsel) {
    case CO_PART: S.comp.part = (p + d + NPART) % NPART; CP.dset = 0; break;
    case CO_NOTES: if (p != 2) CP.mode = !CP.mode; break;
    case CO_BARS: { static const int bb[5] = { 1, 2, 4, 8, 16 }; for (k = 0; k < 5 && bb[k] != CP.bars; k++) {} CP.bars = bb[(k + d + 5) % 5]; if (S.comp.cur >= CP.bars * 16) S.comp.cur = 0; comp_update(); break; }
    case CO_GOTO: S.comp.cur = (S.comp.cur / 16 + d + CP.bars) % CP.bars * 16; break;
    case CO_CHORDS: {   /* the ready-made ones, your own, then each pad's own */
        int opts[NPRESET + 17], no = 0, cur = 0;
        for (k = 0; k < NPRESET; k++) opts[no++] = k;
        if (CP.has_own) opts[no++] = OWN_CHORDS;
        for (k = 0; k < 16; k++) { char l[16]; if (md_song_pad_chord(app.song, k, 0, l, sizeof l)) opts[no++] = 100 + k; }
        for (k = 0; k < no; k++) if (opts[k] == CP.chords) cur = k;
        CP.chords = opts[(cur + d + no) % no];
        comp_update();
        break;
    }
    case CO_BARCHORD: {   /* your own chord for this bar: the others stay as they were */
        int o[24], no = chord_list(o), r, mi, cur = 0, bar = S.comp.cur / 16;
        comp_chord_or_key(bar, &r, &mi);
        for (k = 0; k < no; k++) if (o[k] == r * 2 + mi) { cur = k; break; }
        if (CP.chords != OWN_CHORDS) {
            int own[16];
            for (k = 0; k < 16; k++) { int r2, m2; comp_chord_or_key(k, &r2, &m2); own[k] = r2 * 2 + m2; }
            memcpy(CP.own, own, sizeof own);
            CP.chords = OWN_CHORDS;
        }
        CP.own[bar % 16] = o[(cur + d + no) % no]; CP.has_own = 1; CP.saved = 0;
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
        int o[CSND_MAX], grp[3], no = comp_sounds(p, o, grp), cur = -1;
        for (k = 0; k < no; k++) if (o[k] == CP.snd[p]) cur = k;
        if (cur < 0) cur = d > 0 ? -1 : 0;   /* (one not on the list: from the start) */
        CP.snd[p] = o[(cur + d + no) % no];
        comp_want(CP.snd[p], t);
        comp_update();
        break;
    }
    case CO_COPY: if (b == B_A) { S.pop = 0; comp_copy(t); } else CP.cpy = (CP.cpy + d + 8) % 8; break;
    case CO_PASTE: if (b == B_A) { S.pop = 0; comp_paste(t); } break;
    case CO_QUANT: if (b == B_A) q_open(0); break;
    case CO_FX: if (b == B_A) fx_open_comp(t); break;
    case CO_CLRBAR: if (b == B_A) {
        int b0 = S.comp.cur / 16 * 16, j = 0;
        comp_keep();
        for (k = 0; k < CP.n; k++) if (!(CP.ev[k].part == p && CP.ev[k].s >= b0 && CP.ev[k].s < b0 + 16)) CP.ev[j++] = CP.ev[k];
        CP.n = j; comp_update(); scr_toast("Bar cleared", t); S.pop = 0;
    } break;
    case CO_CLRPART: if (b == B_A) {
        int j = 0;
        if (!confirmed(31, t)) return;
        comp_keep();
        for (k = 0; k < CP.n; k++) if (CP.ev[k].part != p) CP.ev[j++] = CP.ev[k];
        CP.n = j; comp_update(); scr_toast("Part cleared (L2 undoes it)", t); S.pop = 0;
    } break;
    case CO_FROM:
        if (!g_nc) { scr_toast("No catches yet", t); break; }
        if (b != B_A) { CP.from = (CP.from + d + g_nc) % g_nc; S.sure = 0; break; }
        if (!CP.saved && CP.n && !confirmed(32, t)) return;
        S.pop = 0; comp_from(g_ord[CP.from % g_nc], t);
        break;
    case CO_SAVE: if (b == B_A) { S.pop = 0; comp_save(t); } break;
    case CO_NEW: if (b == B_A) {
        if (!CP.saved && CP.n && !confirmed(30, t)) return;
        comp_keep(); CP.n = 0; S.comp.cur = 0; for (k = 0; k < 8; k++) md_fx_chain_init(&CP.fx[k]); comp_update(); S.pop = 0; scr_toast("A new composition", t);
    } break;
    default: break;
    }
}

/* ---- Quantise (Build 6.5): every note starting inside a range of bars pulled onto a grid, in Compose and Edit notes
   (pop 19, from either's options). Notes are kept in sixteenths, so the grids are eighths and coarser. ---- */
#define NQGRID 4
static const int QG_STEPS[NQGRID] = { 2, 4, 8, 16 };
static const char *const QG_NAME[NQGRID] = { "1/8", "1/4 (a beat)", "1/2 bar", "a bar" };
enum { QR_FROM, QR_TO, QR_GRID, QR_STRENGTH, QR_LENGTHS, QR_DRUMS, QR_GO, QR_COUNT };
static struct { int ed, from, to, grid, half, lens, drums, back; } QZ;   /* from, to: bars (to not included); back: the pop to go back to */
typedef struct { int s, len, part, m, x, stack, drum, keep, orig; } QNote;
static int q_bars(void) { return QZ.ed ? ED.sh.bars : CP.bars; }
static void q_open(int ed)
{
    static int inited;
    if (!inited) { inited = 1; QZ.drums = 1; }   /* (drums come along unless left out) */
    QZ.ed = ed; QZ.back = ed ? 15 : 11;
    if (ed) { QZ.from = ED.ls / 16; QZ.to = (ED.ls + ED.ll + 15) / 16; }   /* the loop's bars */
    else { QZ.from = 0; QZ.to = CP.bars; }                                   /* the whole piece */
    if (QZ.to > q_bars()) QZ.to = q_bars();
    if (QZ.to <= QZ.from) QZ.to = QZ.from + 1;
    if (QZ.grid < 0 || QZ.grid >= NQGRID) QZ.grid = 0;
    S.pop = 19; S.popsel = QR_GO; S.sure = 0;
}
static int q_snap(int s, int g)
{
    int t = (int)floor((double)s / g + 0.5) * g, d = t - s;
    if (QZ.half) d = d > 0 ? (d + 1) / 2 : -((-d + 1) / 2);   /* halfway there (a step at least), so some feel stays */
    return s + d;
}
/* the notes quantised in place; how many moved, and how many went (two now on one step where only one can be) */
static int q_apply(QNote *q, int n, int total, int *gone)
{
    int i, j, g = QG_STEPS[QZ.grid], moved = 0, lo = QZ.from * 16, hi = QZ.to * 16;
    *gone = 0;
    for (i = 0; i < n; i++) {
        QNote *e = &q[i];
        int t;
        e->keep = 1; e->orig = e->s;
        if (e->s < lo || e->s >= hi || (e->drum && !QZ.drums)) continue;
        t = q_snap(e->s, g);
        if (t >= total) t -= g;   /* (rounded past the end: the grid line before) */
        if (t < 0) t = 0;
        if (QZ.lens && !e->drum) {
            int l = (int)floor((double)e->len / g + 0.5) * g;
            if (l < g) l = g;
            if (t + l > total) l = total - t;
            if (l < 1) l = 1;
            if (l != e->len) { e->len = l; if (t == e->s) moved++; }
        }
        if (t != e->s) { e->s = t; moved++; }
    }
    for (i = 0; i < n; i++) for (j = i + 1; j < n; j++) {   /* two on one step: the one that was nearer keeps it */
        QNote *a = &q[i], *b = &q[j];
        if (!a->keep || !b->keep || a->s != b->s || a->part != b->part || a->drum != b->drum) continue;
        if (a->stack && (a->m != b->m || a->x != b->x)) continue;   /* a chord or two drums: both stay */
        if (abs(b->orig - b->s) < abs(a->orig - a->s)) a->keep = 0; else b->keep = 0;
        (*gone)++;
    }
    return moved;
}
static void q_run(double t)
{
    QNote *q;
    int n = QZ.ed ? ED.n : CP.n, i, j, moved, gone, total = q_bars() * 16;
    char m[120];
    if (!n) { scr_toast("No notes to quantise", t); return; }
    if (!(q = (QNote *)calloc((size_t)n, sizeof *q))) return;
    for (i = 0; i < n; i++) {
        if (QZ.ed) { const MdNote *e = &ED.ev[i]; q[i].s = e->rel; q[i].len = e->d; q[i].part = e->lane; q[i].m = e->m; q[i].x = e->drum; q[i].drum = e->lane == MD_LAY_DRUMS; q[i].stack = 1; }
        else { const CNote *e = &CP.ev[i]; q[i].s = e->s; q[i].len = e->len; q[i].part = e->part; q[i].m = e->m; q[i].x = e->x; q[i].drum = e->part == 2; q[i].stack = e->part == 2 || e->part == 3; }
    }
    moved = q_apply(q, n, total, &gone);
    if (!moved && !gone) { free(q); scr_toast("Already in time on that grid", t); return; }
    if (QZ.ed) {
        ed_keep();
        for (i = j = 0; i < n; i++) if (q[i].keep) { ED.ev[j] = ED.ev[i]; ED.ev[j].rel = q[i].s; ED.ev[j].d = q[i].len; j++; }
        ED.n = j; ed_update();
    } else {
        comp_keep();
        for (i = j = 0; i < n; i++) if (q[i].keep) { CP.ev[j] = CP.ev[i]; CP.ev[j].s = q[i].s; CP.ev[j].len = q[i].len; j++; }
        CP.n = j; comp_update();
    }
    free(q);
    if (gone) snprintf(m, sizeof m, "Quantised to %s: %d moved, %d doubled up taken out (L2 undoes it)", QG_NAME[QZ.grid], moved, gone);
    else snprintf(m, sizeof m, "Quantised to %s: %d moved (L2 undoes it)", QG_NAME[QZ.grid], moved);
    scr_toast(m, t);
    app_log("quantise: %s, bars %d-%d, %s%s%s: %d moved, %d gone", QZ.ed ? "edit notes" : "compose", QZ.from + 1, QZ.to, QG_NAME[QZ.grid],
            QZ.half ? ", halfway" : "", QZ.lens ? ", lengths" : "", moved, gone);
    S.pop = 0; S.sure = 0;
}
static void draw_q_pop(UiCanvas *c)
{
    static const char *const L[QR_COUNT] = { "From bar", "To bar", "Grid", "Strength", "Lengths", "Drums", "Quantise now" };
    Row r[QR_COUNT];
    char v[QR_COUNT][48];
    int k, bh = body_h(), w = 300, h;
    snprintf(v[QR_FROM], 48, "%d " UI_LEFT UI_RIGHT, QZ.from + 1);
    snprintf(v[QR_TO], 48, "%d (of %d) " UI_LEFT UI_RIGHT, QZ.to, q_bars());
    snprintf(v[QR_GRID], 48, "%s " UI_LEFT UI_RIGHT, QG_NAME[QZ.grid]);
    snprintf(v[QR_STRENGTH], 48, "%s " UI_LEFT UI_RIGHT, QZ.half ? "halfway" : "all the way");
    snprintf(v[QR_LENGTHS], 48, "%s " UI_LEFT UI_RIGHT, QZ.lens ? "to the grid" : "as they are");
    snprintf(v[QR_DRUMS], 48, "%s " UI_LEFT UI_RIGHT, QZ.drums ? "quantised too" : "left as they are");
    snprintf(v[QR_GO], 48, "every part, bars %d-%d", QZ.from + 1, QZ.to);
    for (k = 0; k < QR_COUNT; k++) r[k] = row(L[k], v[k]);
    r[QR_STRENGTH].sub = "halfway keeps some feel"; r[QR_DRUMS].sub = "shuffles, flams";
    h = scr_box_title_h() + QR_COUNT * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, "Quantise");
    scr_rows(c, r, QR_COUNT, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h() + 1, w - 12, h - scr_box_title_h() - 4);
    hints(c, bh, S.popsel == QR_GO ? UI_EM "A" UI_EN " quantise|" UI_EM "L2" UI_EN " undoes it, after|" UI_EM "B" UI_EN " back"
                 : UI_EM UI_TRU UI_TRD UI_EN " row|" UI_EM UI_TRL " " UI_TRR UI_EN " change|" UI_EM "A" UI_EN " quantise|" UI_EM "B" UI_EN " back");
}
static void press_q_pop(int b, double t)
{
    int d = b == B_RIGHT ? 1 : b == B_LEFT ? -1 : 0, nb = q_bars();
    if (b == B_UP) { S.popsel = (S.popsel + QR_COUNT - 1) % QR_COUNT; return; }
    if (b == B_DOWN) { S.popsel = (S.popsel + 1) % QR_COUNT; return; }
    if (b == B_B || b == B_R1) { S.pop = QZ.back; S.sure = 0; return; }
    if (b == B_A) { q_run(t); return; }
    if (!d) return;
    switch (S.popsel) {
    case QR_FROM: QZ.from = clamp(QZ.from + d, 0, nb - 1); if (QZ.to <= QZ.from) QZ.to = QZ.from + 1; break;
    case QR_TO: QZ.to = clamp(QZ.to + d, 1, nb); if (QZ.from >= QZ.to) QZ.from = QZ.to - 1; break;
    case QR_GRID: QZ.grid = (QZ.grid + d + NQGRID) % NQGRID; break;
    case QR_STRENGTH: QZ.half = !QZ.half; break;
    case QR_LENGTHS: QZ.lens = !QZ.lens; break;
    case QR_DRUMS: QZ.drums = !QZ.drums; break;
    default: break;
    }
}

static void press_compose(int b, double t)
{
    int i = b == B_B ? 0 : b == B_Y ? 1 : b == B_X ? 2 : b == B_A ? 3 : -1, k, total = CP.bars * 16;
    if (!app.song) return;
    if (HOLD.on && b != HOLD.btn) hold_end(t);
    if (ED.on) { press_edit(b, t); return; }
    if (S.pop == 20) { if (fxp_press(b, t)) fx_close_page(); return; }
    if (S.pop == 11) { press_comp_pop(b, t); return; }
    if (S.pop == 19) { press_q_pop(b, t); return; }
    if (S.comp.cur >= total) S.comp.cur = 0;
    if (i >= 0 && S.comp.r2) { S.comp.r2_used = 1; comp_delete(i, t); return; }
    if (i >= 0) {
        CNote e;
        int part = S.comp.part % NPART, had = -1, each = part == 2 || part == 3;   /* drums and the pad: each note on its own */
        memset(&e, 0, sizeof e);
        e.part = part; e.s = S.comp.cur;
        if (part == 2) { e.m = EDRUM[CP.dset][i]; e.x = e.m == MD_DRUM_TOM ? ETOM[i] : 0; e.len = 1; }
        else { int tones[4]; comp_tones(tones); e.m = tones[i]; e.len = S.comp.len; }
        for (k = 0; k < CP.n; k++) {
            const CNote *x = &CP.ev[k];
            if (x->part != part || x->s != e.s) continue;
            if (!each || (x->m == e.m && (part != 2 || e.m != MD_DRUM_TOM || x->x == e.x))) had = k;
        }
        if (had < 0 && CP.n >= CMAX) { scr_toast("That's as many notes as a composition holds", t); return; }
        hold_end(t);   /* (another button still held: that note is finished first) */
        comp_keep();
        if (had >= 0) CP.ev[had] = CP.ev[--CP.n];   /* one note a step; a drum or a pad note again comes out */
        if (!(each && had >= 0)) {   /* the cursor moves on when it's let go of (by the length held) */
            CP.ev[CP.n++] = e;
            if (part == 2) comp_preview(&e);
            else { char ev[240]; CNote x = e; x.len = 64; comp_event(&x, 0, ev, sizeof ev); hold_sound(ev); }
            hold_begin(0, CP.n - 1, b, e.s, part == 2, total, t);
        } else if (part != 3) S.comp.cur = (S.comp.cur + S.comp.len) % total;
        S.comp.flash = i; S.comp.ft = t;
        comp_update();
        return;
    }
    if (b == B_LEFT) S.comp.cur = (S.comp.cur + total - 1) % total;
    else if (b == B_RIGHT) S.comp.cur = (S.comp.cur + 1) % total;
    else if (b == B_UP || b == B_DOWN) {
        int d = b == B_UP ? 1 : -1, p = S.comp.part % NPART;
        if (p == 2) CP.dset = d > 0;
        else if (CP.mode) CP.win[p] = clamp(CP.win[p] + 2 * d, -7, 10);
        else S.comp.oct = clamp(S.comp.oct + d, -2, 2);
    }
    else if (b == B_R2) { S.comp.r2 = 1; S.comp.r2_used = 0; }   /* the length changes when it's let go of, unless a note was deleted */
    else if (b == B_L2) comp_undo(t);
    else if (b == B_R1) { S.pop = 11; S.popsel = 0; S.sure = 0; }
    else if (b == B_START) comp_play(t);
}

static int catch_pop_rows(void);
static void draw_catches(UiCanvas *c)
{
    int bh = body_h(), i, k, rh = scr_row_h(), used, n = g_nc;
    Row *r;
    char (*lab)[64], (*sub)[16];
    if (!app.song) { no_song(c, bh); return; }
    if (!n) {
        panel(c, 3, 3, 314, 50, C_PANEL);
        ui_wrap(c, 10, 8, 300, 3, F_B11S, C_DIM, "No catches yet. Start the band on the Band screen and press R2 to catch the last few bars, or write one in Compose.");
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
        strncat(lab[i], g_name[ci], sizeof lab[i] - strlen(lab[i]) - 1);
        bars_text(q.bars * 16, sub[i], sizeof sub[i]);
        r[i] = row(lab[i], NULL); r[i].sub = sub[i]; r[i].stars = q.stars + 1;   /* 0-5, as on the phone */
        for (k = 0; k < 8 && r[i].ndots < 8; k++) if (q.layers >> k & 1) r[i].dots[r[i].ndots++] = (q.keep >> k & 1) ? LAYC[k] : ui_mix(LAYC[k], C_PANEL, 30);
    }
    used = n * rh;
    if (used > bh - 12) used = (bh - 12) / rh * rh;
    if (bh - 12 - used >= 2 * ui_lh(F_B10S) + 6) {
        panel(c, 3, 3, 314, used + 6, C_PANEL);
        scr_rows(c, r, n, S.cat.sel, 6, 6, 304, used);
        ui_wrap(c, 8, used + 14, 304, 2, F_B10S, C_DIM, "Starred first. Stars are saved with the song.");
    } else list_panel(c, r, n, S.cat.sel, 3, 3, 314, bh - 6);
    hints(c, bh, S.pop && S.popsel < catch_pop_rows() - 4 ? UI_EM "A" UI_EN " keep or leave out|" UI_EM "R2" UI_EN " just this on a pad|" UI_EM "Y" UI_EN " listen|" UI_EM "B" UI_EN " close"
                 : S.pop ? UI_EM "A" UI_EN " change|" UI_EM "Y" UI_EN " listen|" UI_EM "X" UI_EN " star|" UI_EM "B" UI_EN " close"
                       : S.have && S.ps.listening >= 0 ? UI_EM "A" UI_EN " open|" UI_EM "Y" UI_EN " stop listening|" UI_EM "X" UI_EN " star"
                                                         : UI_EM "A" UI_EN " open|" UI_EM "Y" UI_EN " listen|" UI_EM "X" UI_EN " star");
    free(r); free(lab); free(sub);
}

static void draw_catch_pop(UiCanvas *c)
{
    MdCatchInfo q;
    Row r[12];
    char ttl[80], pads[48] = "", bb[16];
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
    r[n] = row("Stars", NULL); r[n].vstars = q.stars + 1; n++;
    { static char onp[64]; snprintf(onp, sizeof onp, "on %s", on ? pads : "none"); r[n++] = row("Add to pads", onp); }
    r[n++] = row(S.have && S.ps.listening == ci ? "Stop listening" : "Listen to it alone", NULL);
    {
        static char sure[80];
        if (md_song_catch_needed(app.song, ci)) snprintf(sure, sizeof sure, "Sure? Your song plays it. A again");
        else if (on) snprintf(sure, sizeof sure, "Sure? Pad%s %s keep%s it. A again", on > 1 ? "s" : "", pads, on > 1 ? "" : "s");
        else snprintf(sure, sizeof sure, "Sure? A again");
        r[n++] = row(S.sure != 33 ? "Delete this catch" : sure, NULL);
    }
    bars_text(q.bars * 16, bb, sizeof bb);
    snprintf(ttl, sizeof ttl, "%s " UI_MID " %s", g_name[ci], bb);
    h = scr_box_title_h() + n * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, ttl);
    scr_rows(c, r, n, S.popsel, (320 - w) / 2 + 4, (bh - h) / 2 + scr_box_title_h() + 1, w - 12, h - scr_box_title_h() - 4);
}
static int catch_pop_rows(void) { MdCatchInfo q; int k, n = 4; md_song_catch(app.song, g_ord[S.cat.sel], &q); for (k = 0; k < 8; k++) n += q.layers >> k & 1; return n; }

/* Song: the song line as tiles in one panel, the sections as rows in another */
static void draw_song(UiCanvas *c)
{
    int bh = body_h(), i, cw = 26, cur = -1, n = (int)strlen(g_inf.order), vis, first = 0, ns = (int)strlen(g_inf.sections), y2;
    char s[120];
    Row r[8];
    char lab[8][4], sub[8][40];
    if (!app.song) { no_song(c, bh); return; }
    if (S.have && S.ps.song_on && S.song.loop == 0) cur = S.ps.block;
    panel(c, 3, 3, 314, 64, C_PANEL);
    panel_label(c, 9, 6, "SONG ORDER");
    snprintf(s, sizeof s, "%d block%s " UI_MID " %d bars", n, n == 1 ? "" : "s", g_inf.song_bars);
    dtx_r(c, 311, 6, F_B9S, 11, C_DIM, s);
    vis = 302 / (cw + 3);
    if (S.song.sel >= vis) first = S.song.sel - vis + 1;
    for (i = first; i < n && i < first + vis; i++) {
        char k[2] = { g_inf.order[i], 0 };
        int x = 9 + (i - first) * (cw + 3);
        panel(c, x, 20, cw, 26, i == cur ? C_MAROON : C_BG);
        dtx_c(c, x, cw, 24, F_B15B, 17, C_CREAM, k);
        if (S.song.area == 0 && i == S.song.sel) chosen(c, x, 20, cw, 26);
    }
    if (!n) dtx(c, 9, 25, F_B11S, 13, C_DIM, "The song line is empty");
    if (S.have && S.ps.song_on && S.song.loop) snprintf(s, sizeof s, "Looping section %c", S.song.loop);
    else if (S.have && S.ps.song_on) {
        if (cur >= 0) snprintf(s, sizeof s, "Playing block %d of %d", cur + 1, n);
        else snprintf(s, sizeof s, "Playing the drums' %s", S.ps.item < S.ps.items / 2 ? "intro" : "ending");
    } else if (n) {
        int b = 0;
        for (i = 0; i < ns; i++) if (g_inf.sections[i] == g_inf.order[S.song.sel]) b = g_inf.section_bars[i];
        snprintf(s, sizeof s, "Block %d: section %c " UI_MID " %d bars", S.song.sel + 1, g_inf.order[S.song.sel], b);
    } else s[0] = 0;
    dtx_fit(c, 9, 50, 302, F_B10S, 12, S.have && S.ps.song_on ? C_AMBER : C_DIM, s);
    y2 = 70;
    panel(c, 3, y2, 314, bh - y2 - 3, C_PANEL);
    panel_label(c, 9, y2 + 3, "SECTIONS");
    for (i = 0; i < ns && i < 8; i++) {
        lab[i][0] = g_inf.sections[i]; lab[i][1] = 0;
        {
            int tk = md_song_takes(app.song, g_inf.sections[i]);
            snprintf(sub[i], sizeof sub[i], "%d bars " UI_MID " %d take%s%s", g_inf.section_bars[i], tk, tk == 1 ? "" : "s",
                     S.have && S.ps.song_on && S.song.loop == g_inf.sections[i] ? " " UI_MID " looping" : "");
        }
        r[i] = row(lab[i], NULL); r[i].sub = sub[i];
    }
    if (ns) scr_rows(c, r, ns, S.song.area == 1 ? S.song.ssel : -1, 6, y2 + 16, 304, bh - y2 - 22);
    if (S.pop == 5) hints(c, bh, UI_EM UI_TRU UI_TRD UI_EN " pick|" UI_EM "A" UI_EN " do it|" UI_EM "B" UI_EN " close");
    else if (S.pop == 6) hints(c, bh, UI_EM UI_TRL " " UI_TRR UI_EN " bar|" UI_EM "L2 R2" UI_EN " 8 bars|" UI_EM UI_TRU UI_TRD UI_EN " pick|" UI_EM "A" UI_EN " do it|" UI_EM "B" UI_EN " close");
    else if (S.sure == 2) hints(c, bh, UI_EM "Y" UI_EN " again: undo the last take|" UI_EM "B" UI_EN " keep it");
    else if (S.pop == 4 && S.sure >= 37 && S.sure <= 39) hints(c, bh, UI_EM "A" UI_EN " delete|" UI_EM "B" UI_EN " keep it");
    else if (S.pop == 4) hints(c, bh, UI_EM UI_TRU UI_TRD UI_EN " pick|" UI_EM "A" UI_EN " open it|" UI_EM "X" UI_EN " delete|" UI_EM "B" UI_EN " close");
    else if (S.pop == 3) hints(c, bh, UI_EM UI_TRU UI_TRD UI_EN " row|" UI_EM UI_TRL " " UI_TRR UI_EN " change|" UI_EM "A" UI_EN " do it|" UI_EM "Start" UI_EN " play|" UI_EM "B" UI_EN " close");
    else hints(c, bh, S.song.area == 0 ? UI_EM "A" UI_EN " play|" UI_EM "X" UI_EN " add|" UI_EM "Y" UI_EN " out|" UI_EM "L2" UI_EN " master|" UI_EM "R2" UI_EN " songs|" UI_EM "Start" UI_EN " song"
                                       : UI_EM "A" UI_EN " loop|" UI_EM "X" UI_EN " bars|" UI_EM "Y" UI_EN " undo|" UI_EM "L2" UI_EN " master|" UI_EM "R2" UI_EN " songs|" UI_EM "Start" UI_EN " stop");
}

/* Master (L2 on Song, pop 3): the whole song's sound, as a BR-80's mastering, and the song recorded to a file */
enum { MS_PLAY, MS_FILE, MS_DRUMS, MS_STYLE, MS_LOW, MS_MID, MS_HIGH, MS_GLUE, MS_LOUD, MS_WIDTH, MS_COUNT };   /* (Build 6.2: the two actions first) */
static char g_master_last[96];   /* the last mastered copy saved, for its row */
static const char *const MS_NAME[7] = { "Flat", "Gentle", "Punchy", "Loud", "Warm", "Bright", "Wide" };
static const MdMaster MS_PRESET[7] = {   /* low mid high (dB), glue, loudness, width */
    { 0, 0, 0, 0, 0, 1 }, { 1, 0, 1, 0.3f, 0.3f, 1.05f }, { 2, -1, 1.5f, 0.6f, 0.5f, 1.1f }, { 2, 0, 2, 0.8f, 0.85f, 1.15f },
    { 3, -1, -2, 0.4f, 0.4f, 1 }, { -1, 0, 3, 0.4f, 0.4f, 1.1f }, { 1, 0, 1.5f, 0.4f, 0.4f, 1.4f } };
static int g_bounce_seen, g_bounce_tail; static double g_bounce_t;
static int ms_style(const MdMaster *m)   /* the preset it matches, or -1 */
{
    int k;
    for (k = 0; k < 7; k++) if (!memcmp(&MS_PRESET[k], m, sizeof *m)) return k;
    return -1;
}
static void draw_master_pop(UiCanvas *c)
{
    static const char *const L[MS_COUNT] = { "Play the song", "Save a mastered copy", "Drums under the song", "Style", "Low", "Middle", "High", "Glue", "Loudness", "Width" };
    Row r[MS_COUNT];
    char v[MS_COUNT][48];
    MdMaster m;
    int k, bh = body_h(), w = 300, h, st;
    double secs = 0;
    md_song_master(app.song, &m);
    st = ms_style(&m);
    snprintf(v[MS_STYLE], 48, "%s " UI_LEFT UI_RIGHT, st >= 0 ? MS_NAME[st] : "your own");
    snprintf(v[MS_LOW], 48, "%+.0f dB " UI_LEFT UI_RIGHT, m.low); snprintf(v[MS_MID], 48, "%+.0f dB " UI_LEFT UI_RIGHT, m.mid);
    snprintf(v[MS_HIGH], 48, "%+.0f dB " UI_LEFT UI_RIGHT, m.high);
    snprintf(v[MS_GLUE], 48, "%d%% " UI_LEFT UI_RIGHT, (int)(m.glue * 100 + 0.5f)); snprintf(v[MS_LOUD], 48, "%d%% " UI_LEFT UI_RIGHT, (int)(m.loud * 100 + 0.5f));
    snprintf(v[MS_WIDTH], 48, "%d%% " UI_LEFT UI_RIGHT, (int)(m.width * 100 + 0.5f));
    snprintf(v[MS_PLAY], 48, "%s", S.have && S.ps.song_on ? "playing" : "from the top");
    snprintf(v[MS_DRUMS], 48, "%s " UI_LEFT UI_RIGHT, md_song_drums_on(app.song) ? "on" : "off");
    if (app_bouncing(&secs)) {
        double all = app.bpm > 0 ? g_inf.song_bars * 4 * 60.0 / app.bpm : 0;   /* the song's length */
        if (all > 0) snprintf(v[MS_FILE], 48, "%d:%02d of %d:%02d " UI_MID " A stops", (int)secs / 60, (int)secs % 60, (int)all / 60, (int)all % 60);
        else snprintf(v[MS_FILE], 48, "%d:%02d " UI_MID " A stops", (int)secs / 60, (int)secs % 60);
    } else snprintf(v[MS_FILE], 48, "to Music");
    for (k = 0; k < MS_COUNT; k++) r[k] = row(L[k], v[k]);
    r[MS_LOW].sub = "120 Hz"; r[MS_MID].sub = "1 kHz"; r[MS_HIGH].sub = "6 kHz"; r[MS_GLUE].sub = "holds it together";
    r[MS_LOUD].sub = "into the limiter"; r[MS_WIDTH].sub = "100% as it is";
    r[MS_STYLE].sub = "heard now, kept with the song";
    r[MS_DRUMS].sub = "Drums' style";
    r[MS_FILE].sub = app_bouncing(NULL) ? "playing it through" : g_master_last[0] ? g_master_last : "a WAV file";
    if (app_bouncing(NULL)) { r[MS_FILE].dot = 1; r[MS_FILE].col = C_RED; }
    h = scr_box_title_h() + MS_COUNT * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, "Master");
    scr_rows(c, r, MS_COUNT, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h() + 1, w - 12, h - scr_box_title_h() - 4);
}
static void master_put(const MdMaster *m) { app_lock(); md_player_set_master(app.player, app.song, m); app_unlock(); scr_ver++; }
static void master_play(double t)
{
    int on = S.have && S.ps.song_on;
    if (!app.player) { scr_toast("No sound", t); return; }
    app_lock();
    if (on) md_player_stop(app.player); else md_player_song(app.player, 0);
    md_player_state(app.player, &S.ps);
    app_unlock();
    S.song.loop = 0;
    scr_toast(on ? "Stopped" : g_inf.order[0] ? "The song plays from the top" : "The song line is empty", t);
}
static void bounce_end(double t)
{
    char m[160];
    const char *p;
    app_bounce_stop(m, sizeof m);
    g_bounce_seen = g_bounce_tail = 0;
    if ((p = strstr(m, " saved as Music/")) && !strstr(m, "(a gap")) {
        /* "0:16 saved as Music/Song 1 mastered Loud 2026-12-13 17.04.46.wav" is too long for one line: the toast says
           the name without its date, and the Master row says the time it was saved */
        char nm[96], say[160];
        size_t k;
        snprintf(nm, sizeof nm, "%s", p + 16);
        k = strlen(nm);
        if (k > 4 && !strcmp(nm + k - 4, ".wav")) nm[k -= 4] = 0;
        if (k > 20 && nm[k - 20] == ' ' && nm[k - 3] == '.') {
            snprintf(g_master_last, sizeof g_master_last, "saved at %.5s", nm + k - 8);
            nm[k - 20] = 0;
        } else snprintf(g_master_last, sizeof g_master_last, "saved");
        snprintf(say, sizeof say, "Saved to Music (%.*s): %s", (int)(p - m), m, nm);
        scr_toast_long(say, t);
    } else scr_toast_long(m, t);   /* (long enough to read) */
    media_rescan();
}
static void press_master_pop(int b, double t)
{
    MdMaster m;
    int d = b == B_RIGHT ? 1 : b == B_LEFT ? -1 : 0, st;
    char m2[160], nm[48];
    if (b == B_UP) { S.popsel = (S.popsel + MS_COUNT - 1) % MS_COUNT; return; }
    if (b == B_DOWN) { S.popsel = (S.popsel + 1) % MS_COUNT; return; }
    if (b == B_B || b == B_L2) { S.pop = 0; return; }
    if (b == B_START) { master_play(t); return; }
    md_song_master(app.song, &m);
    switch (S.popsel) {
    case MS_DRUMS:   /* the drum arrangement under the song (Build 6.5): off at once, on from the next play */
        if (!d && b != B_A) return;
        {
            int on = !md_song_drums_on(app.song);
            app_lock(); md_song_set_drums_on(app.song, on); md_song_info(app.song, &g_inf); app_unlock();
            scr_toast(!on ? "No drums under the song (sections' own drums still play)" : S.have && S.ps.song_on ? "Drums under the song: from the next play" : "Drums under the song", t);
            scr_ver++;
        }
        return;
    case MS_STYLE:
        if (!d && b != B_A) return;
        st = ms_style(&m);
        st = st < 0 ? 0 : (st + (d ? d : 1) + 7) % 7;
        m = MS_PRESET[st]; master_put(&m);
        snprintf(m2, sizeof m2, "Master: %s", MS_NAME[st]); scr_toast(m2, t);
        return;
    case MS_LOW: if (d) { m.low = clampf(m.low + d, -12, 12); master_put(&m); } return;
    case MS_MID: if (d) { m.mid = clampf(m.mid + d, -12, 12); master_put(&m); } return;
    case MS_HIGH: if (d) { m.high = clampf(m.high + d, -12, 12); master_put(&m); } return;
    case MS_GLUE: if (d) { m.glue = clampf(roundf(m.glue * 10 + d) / 10, 0, 1); master_put(&m); } return;
    case MS_LOUD: if (d) { m.loud = clampf(roundf(m.loud * 10 + d) / 10, 0, 1); master_put(&m); } return;
    case MS_WIDTH: if (d) { m.width = clampf(roundf(m.width * 10 + d) / 10, 0, 2); master_put(&m); } return;
    case MS_PLAY: if (b == B_A) master_play(t); return;
    case MS_FILE:
        if (b != B_A) return;
        if (app_bouncing(NULL)) { app_lock(); md_player_stop(app.player); app_unlock(); bounce_end(t); return; }
        if (!g_inf.order[0]) { scr_toast("The song line is empty", t); return; }
        app_song_name(app.file, nm, sizeof nm);
        if (strchr(nm, '.')) *strchr(nm, '.') = 0;   /* (a phone backup's file name, without .json) */
        st = ms_style(&m);
        {   char fn[96]; snprintf(fn, sizeof fn, "%.48s mastered %s%s", nm, st >= 0 ? MS_NAME[st] : "own", md_song_drums_on(app.song) ? "" : " no drums");   /* "Song 1 mastered Punchy <date time>.wav" */
            if (app_bounce_start(fn, m2, sizeof m2)) { scr_toast(m2, t); return; } }
        app_lock(); md_player_song(app.player, 0); md_player_state(app.player, &S.ps); app_unlock();
        S.song.loop = 0; g_bounce_seen = 0; g_bounce_tail = 0; g_bounce_t = t;
        scr_toast_long("Saving: the song plays through once, from the top", t);
        return;
    default: return;
    }
}
/* once a frame: the song recorded to a file stops a few seconds after the song ends (for the echoes and reverb) */
static void bounce_tick(double t)
{
    if (!app_bouncing(NULL)) return;
    if (S.have && S.ps.song_on) { g_bounce_seen = 1; g_bounce_tail = 0; return; }
    if (!g_bounce_seen && t - g_bounce_t < 2) return;   /* (the song hasn't started yet) */
    if (!g_bounce_tail) { g_bounce_tail = 1; g_bounce_t = t; return; }
    if (t - g_bounce_t >= 3) bounce_end(t);
}

/* Songs (R2 on Song, pop 4): each song a backup of its own; a new one keeps the pads and catches with an empty song line */
#define MAXSONGS 24
static AppSong g_songs[MAXSONGS];
static int g_nsongs;
static void draw_songs_pop(UiCanvas *c)
{
    Row r[MAXSONGS + 1];
    static char lab[MAXSONGS][64], sub[MAXSONGS][48];
    int k, bh = body_h(), w = 300, h, n = g_nsongs;
    for (k = 0; k < n; k++) {
        time_t tt = (time_t)g_songs[k].mtime;
        struct tm *tm = localtime(&tt);
        char when[32] = "";
        int cur = !strcmp(g_songs[k].file, app.file);
        app_song_name(g_songs[k].file, lab[k], sizeof lab[k]);
        if (tm) strftime(when, sizeof when, "%d %b %H:%M", tm);
        snprintf(sub[k], sizeof sub[k], "%s%s", cur ? "open now" : when, g_songs[k].own ? "" : ", saves as a copy");   /* a file not made here is never written over */
        if (k == S.popsel && (S.sure == 37 || S.sure == 38 || S.sure == 39)) {   /* deleting it (Build 6.4) */
            char nm[48];
            snprintf(nm, sizeof nm, "%s", lab[k]);
            snprintf(lab[k], sizeof lab[k], "%s", S.sure == 37 ? "Delete it? A to delete" : S.sure == 38 ? "A phone backup: delete it? A" : "Sure? From the phone. A again");
            snprintf(sub[k], sizeof sub[k], "%.30s, to Deleted", nm);
        }
        r[k] = row(lab[k], NULL); r[k].sub = sub[k];
        if (cur) { r[k].dot = 1; r[k].col = C_AMBER; }
        if (k == S.popsel && S.sure >= 37 && S.sure <= 39) r[k].col = C_RED;
    }
    r[n] = row(S.sure == 36 ? "Sure? This song is saved first. A again" : "New song", S.sure == 36 ? NULL : "same pads and catches");
    h = scr_box_title_h() + (n + 1) * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, "Songs");
    scr_rows(c, r, n + 1, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h() + 1, w - 12, h - scr_box_title_h() - 4);
}
static void press_songs_pop(int b, double t)
{
    char m[160];
    int n = g_nsongs;
    if (b == B_UP) { S.popsel = (S.popsel + n) % (n + 1); S.sure = 0; return; }
    if (b == B_DOWN) { S.popsel = (S.popsel + 1) % (n + 1); S.sure = 0; return; }
    if (b == B_B && S.sure >= 37 && S.sure <= 39) { S.sure = 0; return; }   /* kept */
    if (b == B_B || b == B_R2) { S.pop = 0; S.sure = 0; return; }
    if (b == B_X && S.popsel < n) {   /* delete a song (Build 6.4): X, then A to be sure; a phone backup asks twice */
        if (!strcmp(g_songs[S.popsel].file, app.file)) { scr_toast("That's the song you're in: open another first", t); return; }
        S.sure = g_songs[S.popsel].own ? 37 : 38;
        return;
    }
    if (b != B_A) return;
    if (S.popsel < n && S.sure == 38) { S.sure = 39; return; }
    if (S.popsel < n && (S.sure == 37 || S.sure == 39)) {
        char f[96];
        int keep = S.popsel;
        S.sure = 0;
        snprintf(f, sizeof f, "%s", g_songs[S.popsel].file);
        app_song_delete(f, m, sizeof m);
        scr_toast(m, t);
        g_nsongs = app_songs(g_songs, MAXSONGS);
        S.popsel = keep < g_nsongs ? keep : g_nsongs > 0 ? g_nsongs - 1 : 0;
        return;
    }
    if (S.popsel == n) {
        if (S.sure != 36) { S.sure = 36; return; }
        S.sure = 0;
        if (app_song_new(m, sizeof m)) { scr_toast(m, t); return; }
        scr_toast(m, t);
        return;
    }
    if (!strcmp(g_songs[S.popsel].file, app.file)) { S.pop = 0; scr_toast("That's the song you're in", t); return; }
    {
        char f[96];
        snprintf(f, sizeof f, "%s", g_songs[S.popsel].file);
        app_song_open(f, m, sizeof m);
        scr_toast(m, t);
    }
}
static void songs_open(void)
{
    int k;
    g_nsongs = app_songs(g_songs, MAXSONGS);
    S.pop = 4; S.sure = 0; S.popsel = 0;
    for (k = 0; k < g_nsongs; k++) if (!strcmp(g_songs[k].file, app.file)) S.popsel = k;
}
/* another song: what's going on here ends first, then the screens start again with it */
void scr_song_leaving(void)
{
    tk_drop();
    if (TK.on) TK.on = 0;
    HOLD.on = 0;
    if (CH.tag) { CH.tag = 0; CH.arp = 0; CH.btn = -1; CH.btn_idx = -1; }
    ed_end();
    if (fxp_is_open()) { fxp_close(); if (S.pop == 20) S.pop = 0; }
}
void scr_song_switched(void)
{
    char comp[sizeof S.comp], media[sizeof S.media];
    memcpy(comp, &S.comp, sizeof comp); memcpy(media, &S.media, sizeof media);
    memset(&S, 0, sizeof S);
    memcpy(&S.comp, comp, sizeof comp); memcpy(&S.media, media, sizeof media);
    S.band.catch_len = 4; S.band.solo = -1; S.last_bar = -1;
    CP.with = -1;
    real_init();
    scr_ver++;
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
    scr_rows(c, r, nr, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h() + 1, w - 12, h - scr_box_title_h() - 4);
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
    scr_rows(c, r, SB_COUNT, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h() + 1, w - 12, h - scr_box_title_h() - 4);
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
    int bh = body_h(), nb = sec_bars(k), n = cells_rows(rw), y = 2, w, i, j, X0 = 4 + ui_text_w(F_B9S, "88") + 4, CW = 12 + 2 * g_size, nbv, gh, RH, vr, play = -1;
    {
        char kk[16];
        snprintf(kk, sizeof kk, "Section %c", k);
        w = dtx(c, 5, y, F_B15B, 17, C_CREAM, kk) - 5;
    }
    snprintf(s, sizeof s, "bar %d of %d " UI_MID " %d picked", nb ? S.cg.bar + 1 : 0, nb, S.npick);
    dtx_fit(c, 5 + w + 8, y + 3, 308 - w - 8, F_B10S, 12, C_DIM, s);
    y += 19;
    if (n <= 0 || !nb) {
        ui_wrap(c, 6, y + 4, 308, 4, F_B11S, C_DIM, "Nothing in this section yet. Record pads into it on the Pads screen (L2).");
        hints(c, bh, UI_EM "B" UI_EN " back");
        return;
    }
    if (S.cg.row >= n) S.cg.row = n - 1;
    {   /* the cursor's row and cell */
        unsigned char v;
        md_song_cell_grid(app.song, k, S.cg.bar, 1, g, 64);
        v = g[S.cg.row];
        panel(c, 3, y, 314, 16, C_PANEL);
        ui_fill(c, 6, y + 3, 3, 10, LAYC[rw[S.cg.row].colour & 7]);
        snprintf(s, sizeof s, "%d. %s", S.cg.row + 1, row_name(&rw[S.cg.row], nm, sizeof nm));
        w = ui_text_right(c, 312, y + 2 + dy(F_B10B, 12), F_B10B, v ? C_AMBER : C_DIM, v == 2 ? "turnaround" : v ? "plays" : "empty");
        dtx_fit(c, 13, y + 2, 312 - w - 19, F_B10S, 12, C_CREAM, s);
    }
    y += 18;
    nbv = (316 - X0) / CW;
    if (S.cg.bar < S.cg.bar0) S.cg.bar0 = S.cg.bar;
    if (S.cg.bar >= S.cg.bar0 + nbv) S.cg.bar0 = S.cg.bar - nbv + 1;
    if (S.cg.bar0 > nb - nbv) S.cg.bar0 = nb - nbv > 0 ? nb - nbv : 0;
    for (j = 0; j < nbv && S.cg.bar0 + j < nb; j++) if ((S.cg.bar0 + j) % 4 == 0) { snprintf(s, sizeof s, "%d", S.cg.bar0 + j + 1); dtx(c, X0 + j * CW + 1, y, F_B9S, 11, C_DIM, s); }
    y += 12;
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
        ui_fill(c, X0 + j * CW, y, CW - 1, vr * RH, b == play ? C_ACTIVE : b % 4 == 0 ? 0xFF2E201Au : C_PANEL);
        if (b == play) ui_fill(c, X0 + j * CW, y - 2, CW - 1, 2, C_AMBER);
    }
    for (i = S.cg.row0; i < n && i < S.cg.row0 + vr && i < 64; i++) {
        int yy = y + (i - S.cg.row0) * RH;
        uint32_t col = LAYC[rw[i].colour & 7];
        snprintf(s, sizeof s, "%d", i + 1);
        ui_fill(c, 1, yy + 1, 2, RH - 2, col);
        ui_text_right(c, X0 - 3, yy + (RH - ui_lh(F_B9S)) / 2, F_B9S, i == S.cg.row ? C_CREAM : C_DIM, s);
        for (j = 0; j < nbv && S.cg.bar0 + j < nb; j++) {
            int b = S.cg.bar0 + j, x = X0 + j * CW, v = g[i * nbv + j], pk = pick_at(b, i) >= 0;
            if (v == 1 || v == 2) {
                ui_round(c, x + 1, yy + 1, CW - 3, RH - 2, 1, col);
                if (v == 2) ui_fill(c, x + 3, yy + RH - 4, CW - 7, 2, C_BLACK);   /* a turnaround */
            }
            if (pk) { if (v) ui_frame(c, x, yy, CW - 1, RH, 1, C_CREAM); else ui_dashed(c, x, yy, CW - 1, RH, C_CREAM); }
            if (b == S.cg.bar && i == S.cg.row) ui_frame(c, x - 1, yy - 1, CW + 1, RH + 2, 2, C_CREAM);
        }
    }
    if (n > vr) {   /* more rows than fit */
        int sh = vr * RH * vr / n, sy = y + (vr * RH - sh) * S.cg.row0 / (n - vr);
        ui_fill(c, 317, y, 2, vr * RH, C_SEGOFF); ui_fill(c, 317, sy, 2, sh, C_GOLD);
    }
    if (S.pop == 8 || S.pop == 9) hints(c, bh, UI_EM UI_TRU UI_TRD UI_EN " pick|" UI_EM "A" UI_EN " do it|" UI_EM "B" UI_EN " back");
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
    scr_rows(c, r, nr, S.cg.sel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h() + 1, w - 12, h - scr_box_title_h() - 4);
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
        snprintf(sub[i], sizeof sub[i], "%s " UI_MID " %s", pi.catch_index >= 0 && pi.catch_index < g_ncat ? g_name[pi.catch_index] : "", pad_lane(&pi, &ci, lb, sizeof lb));
        r[i] = row(lab[i], NULL); r[i].sub = sub[i]; r[i].dot = 1; r[i].col = col;
    }
    if (S.cg.padsel >= n) S.cg.padsel = n ? n - 1 : 0;
    h = scr_box_title_h() + (n ? n : 1) * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, "Swap them for");
    if (n) scr_rows(c, r, n, S.cg.padsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h() + 1, w - 12, h - scr_box_title_h() - 4);
}

static const char *BTNS[B_COUNT] = { "Up", "Down", "Left", "Right", "A", "B", "X", "Y", "L1", "R1", "L2", "R2", "Start", "Select" };
enum { SET_TEMPO, SET_PADVOL, SET_OUT, SET_TEXT, SET_SLIDES, SET_SAVE, SET_FILE, SET_SOUND, SET_BUFFER, SET_BATTERY, SET_CARD, SET_CREDITS, SET_BUTTONS, SET_QUIT, SET_COUNT };

static void draw_buttons(UiCanvas *c)
{
    int bh = body_h(), i, cw = 72, ch = 20;
    scr_box(c, 6, 4, 308, bh - 8, "Button test");
    for (i = 0; i < B_COUNT; i++) {
        int x = 14 + (i % 4) * (cw + 3), y = 8 + scr_box_title_h() + (i / 4) * (ch + 4);
        if (S.btn_held[i]) ui_round(c, x, y, cw, ch, 3, C_AMBER);
        else panel(c, x, y, cw, ch, S.btn_seen[i] ? C_ACTIVE : C_BG);
        dtx_fit(c, x + 6, y + 3, cw - 12, F_B11B, 13, S.btn_held[i] ? C_DARK : S.btn_seen[i] ? C_CREAM : C_DIM, BTNS[i]);
    }
    ui_wrap(c, 14, 10 + scr_box_title_h() + 4 * (ch + 4), 292, 2, F_B10S, C_DIM, "Press each button: it lights while held. Start and Select together: leave.");
    hints(c, bh, UI_EM "Start" UI_EN "+" UI_EM "Select" UI_EN " leave");
}

/* the sound credits (pop 21, from Settings): who made the recordings in md-full.pack (CREDITS.md has them in full;
   the piano's licence, CC BY 3.0, asks for its credit where people can see it) */
static void draw_credits(UiCanvas *c, int bh)
{
    static const char *const L[5] = {
        "Piano: Salamander Grand Piano, Alexander Holm, CC BY 3.0 (creativecommons.org/licenses/by/3.0).",
        "Strings, brass, marimba: VSCO 2 CE, Versilian Studios.",
        "Finger bass: Black And Blue Basses, Karoryfer Samples.",
        "All the other sounds: GeneralUser GS, S. Christian Collins.",
        "Changed for this app: mono, shortened, squeezed and levelled.",
    };
    int f = g_size ? th.hint : th.body;   /* medium and large text: a size down, so all of it fits */
    if (f == F_PIX13) f = F_PIX10;          /* (large pixel text: two down) */
    int w = 300, x = 10, y = 6, h = bh - 12, k, yy, lh = ui_lh(f);
    scr_box(c, x, y, w, h, "Sound credits");
    yy = y + scr_box_title_h() + 3;
    for (k = 0; k < 5; k++) {   /* (large text: what doesn't fit is cut, the piano's credit first) */
        int room = (y + h - 4 - yy) / lh;
        if (room < 1) break;
        yy += ui_wrap(c, x + 8, yy, w - 16, room < 3 ? room : 3, f, k ? C_CREAM : C_GOLD, L[k]) * lh + 4;
    }
    hints(c, bh, UI_EM "A" UI_EN UI_EM "B" UI_EN " close");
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
    snprintf(v[SET_CREDITS], 100, UI_RIGHT);
    if (app.song) snprintf(v[SET_TEMPO], 100, "%.0f bpm " UI_LEFT UI_RIGHT, app.bpm); else snprintf(v[SET_TEMPO], 100, "no song");
    snprintf(v[SET_PADVOL], 100, "%d%% " UI_LEFT UI_RIGHT, (int)floorf(app.pad_vol * 100 + 0.5f));
    if (app.out_mode == 0) snprintf(v[SET_OUT], 100, "Auto: %s " UI_LEFT UI_RIGHT, app.out_spk ? "speaker" : "headphones");
    else snprintf(v[SET_OUT], 100, "%s " UI_LEFT UI_RIGHT, app.out_mode == 2 ? "Speaker" : "Headphones");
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
    r[SET_TEMPO] = row("Tempo", v[SET_TEMPO]); r[SET_TEMPO].sub = "L2 R2 by 5";
    r[SET_PADVOL] = row("Pads volume", v[SET_PADVOL]); r[SET_OUT] = row("Sound out", v[SET_OUT]); r[SET_TEXT] = row("Text", v[SET_TEXT]); r[SET_SLIDES] = row("Slides", v[SET_SLIDES]);
    r[SET_SAVE] = row("Save changes", v[SET_SAVE]); r[SET_FILE] = row("Backup", v[SET_FILE]);
    r[SET_SOUND] = row("Sound", v[SET_SOUND]); r[SET_BUFFER] = row("Sound buffer", v[SET_BUFFER]);
    r[SET_BATTERY] = row("Battery", v[SET_BATTERY]); r[SET_CARD] = row("Storage card", v[SET_CARD]);
    r[SET_CREDITS] = row("Sound credits", v[SET_CREDITS]);
    r[SET_BUTTONS] = row("Button test", v[SET_BUTTONS]); r[SET_QUIT] = row("Quit", v[SET_QUIT][0] ? v[SET_QUIT] : NULL);
    list_panel(c, r, SET_COUNT, S.setup_row, 3, 2, 314, bh - 4);
    if (S.pop == 21) { draw_credits(c, bh); return; }
    hints(c, bh, UI_EM UI_TRU UI_TRD UI_EN " row|" UI_EM UI_TRL " " UI_TRR UI_EN " change|" UI_EM "A" UI_EN " do it");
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
        snprintf(lab[k], sizeof lab[k], old ? (b ? "Add to section %c" : "Section %c") : "New section %c", names[k]);
        if (old && b) snprintf(sub[k], sizeof sub[k], "%d bars%s", b, strchr(g_inf.order, names[k]) ? "" : ", not in the song");
        else if (old) snprintf(sub[k], sizeof sub[k], "empty%s", strchr(g_inf.order, names[k]) ? "" : ", not in the song");
        else snprintf(sub[k], sizeof sub[k], "joins the song");
        r[k] = row(lab[k], NULL); r[k].sub = sub[k];
    }
    r[n] = row("Length", rec_len_text(g_inf.rec_loops, len, sizeof len));
    h = scr_box_title_h() + (n + 1) * scr_row_h() + 8;
    if (h > bh - 8) h = bh - 8;
    scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, "Record into");
    scr_rows(c, r, n + 1, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h() + 1, w - 12, h - scr_box_title_h() - 4);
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


/* ---- The Effects page (pop 20 over Pads or Compose; Build 6.6, from Lite: effects.c draws it and takes its buttons).
   Here: what it works on. From Edit pad, the pad's own catch: the first change makes the pad a copy of its own
   ("<name> (edited)", as Edit notes does), unless it has one already, so other pads with that catch stay as they were;
   "Put original back" still returns it. From Compose, the parts being written: heard as they're written, saved with
   them. From Edit notes, the catch's effects as changed there, written with the notes ("Write over pad N"). ---- */
static MdNote g_fx_nv[EMAX];
static double g_fx_copied_t = -1;   /* the pad was just given its own copy: that message stays up */
static void fx_open_page(int kind, int pad, const int *lanes, int nl, int li, const char *name, double t)
{
    FxTarget tg;
    memset(&tg, 0, sizeof tg);
    tg.pad = pad; tg.written = kind != FXK_PAD; tg.nl = nl > 8 ? 8 : nl; tg.li = li;
    memcpy(tg.lanes, lanes, sizeof(int) * (size_t)tg.nl);
    snprintf(tg.name, sizeof tg.name, "%s", name);
    g_fxk = kind; g_fx_pad = pad;
    g_fx_back = S.pop; g_fx_back_sel = S.popsel;
    fxp_open(&tg, t);
    S.pop = 20; S.sure = 0;
}
static void fx_close_page(void)   /* back where it opened from */
{
    fxp_close();
    if (S.pop == 20) { S.pop = g_fx_back; S.popsel = g_fx_back_sel; }
}
static void fx_open_pad(int pad, double t)   /* Edit pad's "Effects": the parts the pad plays */
{
    MdPadInfo pi;
    MdCatchInfo ci;
    int lanes[8], nl = 0, k;
    char name[24];
    if (!md_song_pad(app.song, pad, &pi) || !md_song_catch(app.song, pi.catch_index, &ci)) return;
    g_fx_ci = pi.catch_index;
    if (pi.lane >= 0) lanes[nl++] = pi.lane;
    else for (k = 0; k < 8; k++) if (ci.keep & ci.layers & (1u << k)) lanes[nl++] = k;
    if (!nl) for (k = 0; k < 8; k++) if (ci.layers & (1u << k)) lanes[nl++] = k;
    if (!nl) { scr_toast("This pad has no parts to put effects on", t); return; }
    snprintf(name, sizeof name, "Pad %d", pad + 1);
    fx_open_page(FXK_PAD, pad, lanes, nl, 0, name, t);
}
static void fx_open_comp(double t)   /* Compose's "Effects": its six parts, the one being written first */
{
    int lanes[NPART], k;
    for (k = 0; k < NPART; k++) lanes[k] = PLAY[k];
    fx_open_page(FXK_COMP, -1, lanes, NPART, S.comp.part % NPART, "Composing", t);
}
static void fx_open_edit(double t)   /* Edit notes' "Effects": the layers it can write, the one picked first */
{
    int lanes[8], nl = 0, li = 0, k;
    char name[32];
    for (k = 0; k < 8; k++) if (ed_lane_ok(k) || (ED.has0 >> k & 1)) { if (k == ED.lane) li = nl; lanes[nl++] = k; }
    if (!nl) { lanes[nl++] = ED.lane; li = 0; }
    snprintf(name, sizeof name, "Editing pad %d", ED.pad + 1);
    fx_open_page(FXK_EDIT, ED.pad, lanes, nl, li, name, t);
}
/* the pad's own catch, made the first time its effects change; 0 when it has one */
static int fx_pad_own(double t)
{
    MdPadInfo pi, o;
    MdCatchShape sh;
    MdCatchInfo ci;
    char m[160], nm[48];
    int k, shared = 0, n, r, pad = g_fx_pad;
    if (!md_song_pad(app.song, pad, &pi) || pi.catch_index < 0) return -1;
    g_fx_ci = pi.catch_index;
    for (k = 0; k < 16; k++) if (k != pad && md_song_pad(app.song, k, &o) && o.catch_index == pi.catch_index) shared = 1;
    if (md_song_fitted_from(app.song, pad) >= 0 && !shared) return 0;   /* an edited copy only this pad plays */
    if (S.have && S.ps.recording) { scr_toast("Not while recording", t); return -1; }
    if (ED.on && ED.pad == pad) {
        if (ED.changed) { scr_toast("Write or leave this pad's notes in Edit notes first", t); return -1; }
        ed_end();
    }
    n = md_song_catch_notes(app.song, pi.catch_index, g_fx_nv, EMAX, &sh);
    if (n < 0 || n > EMAX) { scr_toast("Couldn't copy the pad (too many notes?)", t); return -1; }
    app_lock();
    md_song_set_clock(app.song, app_clock());
    r = md_song_pad_overwrite(app.song, app.player, pad, pi.catch_index, g_fx_nv, n, sh.loop_start, sh.loop_len);
    md_song_info(app.song, &g_inf);
    app_unlock();
    if (r < 0) { scr_toast("Couldn't give the pad its own copy (out of memory?)", t); return -1; }
    real_init();
    g_fx_ci = r;
    plain(md_song_catch(app.song, r, &ci) && ci.name ? ci.name : "", nm, sizeof nm);
    snprintf(m, sizeof m, "Pad %d has its own copy now, \"%.40s\" (the original is kept)", pad + 1, nm);
    scr_toast(m, t); g_fx_copied_t = t;
    app_log("effects: pad %d given its own copy, %s (catch %d from %d)", pad + 1, nm, r + 1, pi.catch_index + 1);
    return 0;
}
int scr_fx_get(int lane, MdFxChain *out)
{
    md_fx_chain_init(out);
    if (lane < 0 || lane > 7) return 0;
    if (g_fxk == FXK_COMP) { *out = CP.fx[lane]; return out->n > 0; }
    if (g_fxk == FXK_EDIT) { *out = ED.fx[lane]; return out->n > 0; }
    { int r; app_lock(); r = md_song_catch_fx(app.song, g_fx_ci, lane, out); app_unlock(); return r; }
}
int scr_fx_set(int lane, const MdFxChain *c, double t)
{
    if (lane < 0 || lane > 7 || !app.song) return -1;
    if (g_fxk == FXK_COMP || g_fxk == FXK_EDIT) {
        if (g_fxk == FXK_COMP) { CP.fx[lane] = *c; CP.saved = 0; } else { ED.fx[lane] = *c; ED.changed = 1; }
        if (comp_listening()) { app_lock(); fx_to_scratch(g_fxk == FXK_COMP ? CP.fx : ED.fx); app_unlock(); }
        return 0;
    }
    if (fx_pad_own(t)) return -1;
    { int r; app_lock(); r = md_song_set_catch_fx(app.song, g_fx_ci, lane, c); app_unlock(); return r ? -1 : 0; }
}
/* the part alone, through its effects, as the composition being listened to (MD_SCRATCH) */
int scr_fx_hear(int lane, int start)
{
    int n = 0, k, r = -1;
    if (!app.player || !app.song) { if (start) scr_toast("No sound", g_tnow); return 0; }
    if (g_fxk == FXK_COMP) {
        int part = -1;
        size_t len;
        char *j;
        for (k = 0; k < NPART; k++) if (PLAY[k] == lane) part = k;
        for (k = 0; k < CP.n; k++) if (CP.ev[k].part == part && CP.ev[k].s < CP.bars * 16) n++;
        if (!n) { if (start) scr_toast("This part has no notes yet", g_tnow); return 0; }
        g_comp_only = part; j = comp_json("composing", &len); g_comp_only = -1;
        if (!j) return 0;
        app_lock();
        if (!(r = md_song_scratch(app.song, j, len))) { fx_to_scratch(CP.fx); if (start) md_player_listen(app.player, MD_SCRATCH); }
        md_player_state(app.player, &S.ps);
        app_unlock();
        free(j);
        return !r;
    }
    if (g_fxk == FXK_EDIT) {
        for (k = 0; k < ED.n && n < EMAX; k++) if (ED.ev[k].lane == lane) g_fx_nv[n++] = ED.ev[k];
        if (!n) { if (start) scr_toast("This part has no notes yet", g_tnow); return 0; }
        app_lock();
        if (!(r = md_song_notes_scratch(app.song, ED.src, g_fx_nv, n, ED.ls, ED.ll))) fx_to_scratch(ED.fx);
    } else {
        MdCatchShape sh;
        int m = md_song_catch_notes(app.song, g_fx_ci, g_fx_nv, EMAX, &sh), j2 = 0;
        if (m > EMAX) m = EMAX;
        for (k = 0; k < m; k++) if (g_fx_nv[k].lane == lane) g_fx_nv[j2++] = g_fx_nv[k];
        n = j2;
        if (!n) { if (start) scr_toast("This part has no notes", g_tnow); return 0; }
        app_lock();
        if (!(r = md_song_notes_scratch(app.song, g_fx_ci, g_fx_nv, n, sh.loop_start, sh.loop_len))) {
            MdFxChain f;
            md_song_catch_fx(app.song, g_fx_ci, lane, &f);
            md_song_set_catch_fx(app.song, MD_SCRATCH, lane, &f);
        }
    }
    if (!r && start) {   /* as the pad plays it (its sound and channel strip), the pad itself stopped (not twice over) */
        md_player_state(app.player, &S.ps);
        if (S.ps.pads_playing >> g_fx_pad & 1) md_player_pad_now(app.player, g_fx_pad);
        md_player_listen_pad(app.player, MD_SCRATCH, g_fx_pad);
    }
    md_player_state(app.player, &S.ps);
    app_unlock();
    return !r;
}
void scr_fx_hear_stop(void)
{
    if (!app.player) return;
    app_lock(); md_player_listen(app.player, -1); md_player_state(app.player, &S.ps); app_unlock();
}
int scr_fx_hearing(void) { return comp_listening(); }
static int fx_busy(const MdFxChain *c) { int k, n = 0; for (k = 0; k < c->n; k++) n += !md_fx_on_notes(c->slot[k].type); return n; }
int scr_fx_in_use(void)   /* every pad's, as if they all played, and the parts being written */
{
    int k, l, n = 0;
    if (!app.song) return 0;
    app_lock();
    for (k = 0; k < 16; k++) {
        MdPadInfo pi;
        MdCatchInfo ci;
        unsigned parts;
        if (g_fxk == FXK_EDIT && k == ED.pad) continue;   /* (counted below, as changed) */
        if (!md_song_pad(app.song, k, &pi) || !md_song_catch(app.song, pi.catch_index, &ci)) continue;
        parts = pi.lane >= 0 ? 1u << pi.lane : ci.keep & ci.layers;
        for (l = 0; l < 8; l++) if (parts >> l & 1) { MdFxChain f; if (md_song_catch_fx(app.song, pi.catch_index, l, &f)) n += fx_busy(&f); }
    }
    app_unlock();
    if (g_fxk == FXK_COMP) for (k = 0; k < NPART; k++) {
        int has = 0, i;
        for (i = 0; i < CP.n && !has; i++) has = CP.ev[i].part == k;
        if (has || k == S.comp.part % NPART) n += fx_busy(&CP.fx[PLAY[k]]);
    }
    if (g_fxk == FXK_EDIT) for (l = 0; l < 8; l++) if ((ED.has0 >> l & 1) || l == ED.lane) n += fx_busy(&ED.fx[l]);
    return n;
}
int scr_fx_load(void) { return g_top_load; }
void scr_fx_toast(const char *msg, double t) { if (t != g_fx_copied_t) scr_toast(msg, t); }
void scr_fx_log(const char *fmt, ...)
{
    char b[256];
    va_list ap;
    va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    app_log("%s", b);
}

static void put_fx(int pad, const MdPadFx *fx) { app_lock(); md_song_set_pad_fx(app.song, pad, fx); app_unlock(); }

/* the D-pad on Pad sound: to the nearest thing that way */
static int rect_move(int r[][4], int n, int from, int dx, int dy_)
{
    int k, best = from, bs = 1 << 30;
    int cx = r[from][0] * 2 + r[from][2], cy = r[from][1] * 2 + r[from][3];
    for (k = 0; k < n; k++) {
        int ox = r[k][0] * 2 + r[k][2] - cx, oy = r[k][1] * 2 + r[k][3] - cy, along = ox * dx + oy * dy_, side = dx ? abs(oy) : abs(ox), sc;
        if (k == from || along <= 0) continue;
        sc = along + 2 * side;
        if (sc < bs) { bs = sc; best = k; }
    }
    return best;
}
static int ps_move(int from, int dx, int dy_) { int r[16][4], n = ps_rects(r); return rect_move(r, n, from, dx, dy_); }
static void press_padsound(int b, double t, const MdPadInfo *pi, const MdCatchInfo *ci)
{
    int r[16][4], n = ps_rects(r), ids[7], nb = ps_buttons(ids), sel = S.popsel;
    char m[96];
    if (sel >= n) sel = S.popsel = n - 1;
    if (b <= B_RIGHT) {
        S.popsel = ps_move(sel, b == B_LEFT ? -1 : b == B_RIGHT ? 1 : 0, b == B_UP ? -1 : b == B_DOWN ? 1 : 0);
        S.sure = 0;
        return;
    }
    if ((b == B_L2 || b == B_R2) && (sel < 7 || sel == PS_VOL)) {
        static const float lo[8] = { 0, -12, -12, -12, 0, 0, 0, -1 }, hi[8] = { 1.5f, 12, 12, 12, 1, 1, 1, 1 };
        static const double step[8] = { 0.05, 0.5, 0.5, 0.5, 0.05, 0.05, 0.05, 0.05 };
        int f = sel == PS_VOL ? PF_VOL : PS_FIELD[sel];
        MdPadFx fx = pi->fx;
        float *p = pf_field(&fx, f), x;
        /* whole steps, worked out in double so 1.05 is saved as 1.05 (the phone's slider steps) */
        x = (float)((floor(*p / step[f] + 0.5) + (b == B_R2 ? 1 : -1)) * step[f]);
        if (x < lo[f]) x = lo[f];
        if (x > hi[f]) x = hi[f];
        if (fabsf(x) < 1e-6f) x = 0;
        if (x != *p) { *p = x; put_fx(S.sel, &fx); }
        return;
    }
    if ((b == B_A || b == B_L2 || b == B_R2) && sel == PS_TURN) {   /* turnButton: off, when it ends, every loop (2 bars or more) */
        int cnt = ci->loop_len >= 32 ? 3 : 2, nx = (pi->turn + (b == B_L2 ? cnt - 1 : 1)) % cnt;
        static const char *SAY[3] = { "Turnaround off", "Turnaround when the pad ends", "Turnaround every loop" };
        if (pi->turn >= cnt) nx = 0;
        app_lock(); md_song_set_turn(app.song, S.sel, nx); app_unlock();
        scr_toast(SAY[nx], t);
        return;
    }
    if (b == B_A && sel >= PS_BTN && sel - PS_BTN < nb) {
        int id = ids[sel - PS_BTN];
        if (id != PB_EMPTY && id != PB_RESET) S.sure = 0;
        if (id == PB_MOVE) { S.pop = 0; S.move = 1; S.move_from = S.sel; }
        else if (id == PB_FX) fx_open_pad(S.sel, t);   /* the Effects page (Build 6.6) */
        else if (id == PB_EDIT) {   /* Compose, with the pad's notes */
            if (ed_open(S.sel, t)) { S.pop = 0; scr_goto = S_COMPOSE; }
        }
        else if (id == PB_FIT) {   /* openFit */
            S.fit.pad = S.sel; S.fit.ref = -1;
            if (S.have && S.ps.recording) scr_toast("Not while recording", t);
            else if (fit_next_ref(-1, 1) < 0) scr_toast("There are no other pads yet. Put something on another pad first.", t);
            else { S.pop = 10; S.popsel = 0; }
        } else if (id == PB_ORIG) {   /* putOriginalBack */
            int rr;
            app_lock(); rr = md_song_put_original_back(app.song, S.sel); md_song_info(app.song, &g_inf); app_unlock();
            if (rr) scr_toast("Couldn't put it back (out of memory?)", t);
            else { snprintf(m, sizeof m, "Pad %d has its original back", S.sel + 1); scr_toast(m, t); app_log("fit: original back on pad %d", S.sel + 1); }
            S.popsel = PS_BTN;
        } else if (id == PB_RESET) {   /* (a second press, Build 5.8: one press lost every knob) */
            MdPadFx fx;
            if (S.sure != 3 || t - S.sure_t > 2.5) { S.sure = 3; S.sure_t = t; return; }
            S.sure = 0;
            md_pad_fx_default(&fx); put_fx(S.sel, &fx); scr_toast("The pad's sound is back to normal", t);
        }
        else if (id == PB_EMPTY) {   /* "Delete pad" (the phone's "Empty this pad"): the catch stays on the shelf */
            if (S.sure != 1 || t - S.sure_t > 2.5) { S.sure = 1; S.sure_t = t; return; }
            S.sure = 0;
            app_lock();
            md_song_empty_pad(app.song, S.sel);
            if (app.player) md_player_pad_cleared(app.player, S.sel);
            md_song_info(app.song, &g_inf);
            app_unlock();
            S.pop = 0;
            snprintf(m, sizeof m, "Pad %d deleted (its catch stays in Catches)", S.sel + 1);
            scr_toast(m, t);
            app_log("pads: deleted pad %d", S.sel + 1);
        }
        return;
    }
    if (b == B_Y && app.player) { app_lock(); md_player_pad_now(app.player, S.sel); app_unlock(); }
    else if (b == B_B) S.pop = 0;
    if (b != B_A) S.sure = 0;
}
static void band_start_stop(double t)
{
    int was;
    MdBandSet bs;
    app_lock(); was = md_player_band_on(app.player); md_player_band(app.player, !was); band_levels(); md_band_get(md_player_band_get(app.player), &bs); app_unlock();
    scr_toast(was ? "The band stops" : "The band starts", t);
    app_log("band: %s (energy %.2f)", was ? "stopped" : "started", bs.inten);
}
/* the band's levels are kept for the phone (as the Band screen's) */
static void part_level(int l, int d)
{
    MdBandSet bs;
    MdBand *B = md_player_band_get(app.player);
    S.band.mix[l] = clampf(roundf(S.band.mix[l] * 20 + d) / 20, 0, 1);
    app_lock(); md_band_get(B, &bs); bs.mix[l] = S.band.mix[l]; md_band_set(B, &bs); band_levels(); app_unlock();
}
static void part_alone(int l, double t)
{
    char m[96];
    S.band.solo = S.band.solo == l ? -1 : l;
    if (S.band.solo >= 0) snprintf(m, sizeof m, "%s alone", part_name(l)); else snprintf(m, sizeof m, "Everything back in");
    app_lock(); band_levels(); app_unlock();
    scr_toast(m, t);
}
/* a part's sound one step along its synth and picked sampled sounds */
static void part_cycle(int l, int which, int d, double t)
{
    MdSound o;
    char *f, m[96];
    int n, k, at = -1;
    md_song_sound(app.song, &o);
    f = snd_field(&o, l, which);
    if (!f) return;
    part_opts(l, which);
    n = g_nfirst;
    for (k = 0; k < n; k++) if (!strcmp(g_okey[k], f)) at = k;
    at = at < 0 ? (d > 0 ? 0 : n - 1) : (at + d + n) % n;
    snprintf(f, snd_field_n(l, which), "%s", g_okey[at]);
    sound_put(&o);
    band_want(g_okey[at], t);
    snprintf(m, sizeof m, "%s: %s", part_name(l), g_oname[at]);
    scr_toast(m, t);
}
static void press_snd_list(int b, double t)
{
    int l = S.snd.part, n = part_opts(l, S.snd.which), page = 8;
    MdSound o;
    char m[96];
    if (b == B_UP) S.snd.lsel = (S.snd.lsel + n - 1) % n;
    else if (b == B_DOWN) S.snd.lsel = (S.snd.lsel + 1) % n;
    else if (b == B_L2 || b == B_LEFT) S.snd.lsel = S.snd.lsel >= page ? S.snd.lsel - page : 0;
    else if (b == B_R2 || b == B_RIGHT) S.snd.lsel = S.snd.lsel + page < n ? S.snd.lsel + page : n - 1;
    else if (b == B_B) S.pop = 12;
    else if (b == B_START) band_start_stop(t);
    else if (b == B_A) {
        const char *key = g_okey[S.snd.lsel];
        md_song_sound(app.song, &o);
        if (is_lead(l)) {   /* switched on or off, in the phone's order: its synth voices, then the sampled ones as added */
            MdSound q = o;
            int on = lead_on(&o, key), j, k;
            if (on && o.nleads <= 1) { scr_toast("Keep at least one voice on", t); return; }
            if (!on && o.nleads >= MD_BAND_LEADS) { scr_toast("That's as many voices as there can be", t); return; }
            q.nleads = 0;
            for (k = 0; k < NOPT(LEAD_OPT); k++) {
                int want = !strcmp(LEAD_OPT[k].key, key) ? !on : lead_on(&o, LEAD_OPT[k].key);
                if (want) snprintf(q.leads[q.nleads++], sizeof q.leads[0], "%s", LEAD_OPT[k].key);
            }
            for (j = 0; j < o.nleads; j++) if (!strncmp(o.leads[j], "gm:", 3) && strcmp(o.leads[j], key)) snprintf(q.leads[q.nleads++], sizeof q.leads[0], "%s", o.leads[j]);
            if (!on && !strncmp(key, "gm:", 3)) snprintf(q.leads[q.nleads++], sizeof q.leads[0], "%s", key);
            sound_put(&q);
            if (!on) band_want(key, t);
            snprintf(m, sizeof m, "%s %s", g_oname[S.snd.lsel], on ? "off" : "on: it takes turns");
            scr_toast(m, t);
            return;
        }
        snprintf(snd_field(&o, l, S.snd.which), snd_field_n(l, S.snd.which), "%s", key);
        sound_put(&o);
        band_want(key, t);
        snprintf(m, sizeof m, "%s: %s", part_name(l), g_oname[S.snd.lsel]);
        scr_toast(m, t);
        S.pop = 12;
    }
}
static void press_partsound(int b, double t)
{
    int r[24][4], ids[24], n, l = S.snd.part, sel;
    MdSound o;
    if (!app.song || !app.player) { S.pop = 0; return; }
    n = part_rects(r, ids);
    if (S.popsel >= n) S.popsel = n - 1;
    sel = ids[S.popsel];
    if (b <= B_RIGHT) { S.popsel = rect_move(r, n, S.popsel, b == B_LEFT ? -1 : b == B_RIGHT ? 1 : 0, b == B_UP ? -1 : b == B_DOWN ? 1 : 0); return; }
    if (b == B_B) { S.pop = 0; return; }
    if (b == B_START) { band_start_stop(t); return; }
    if (b == B_Y) { part_alone(l, t); return; }
    if (sel == PI_INST || sel == PI_INST2) {
        int which = sel == PI_INST2;
        if (b == B_A) {
            MdSound q;
            const char *f;
            int k, m = part_opts(l, which);
            md_song_sound(app.song, &q);
            f = is_lead(l) ? q.leads[0] : snd_field(&q, l, which);
            S.snd.which = which; S.snd.lsel = 0;
            for (k = 0; k < m; k++) if (!strcmp(g_okey[k], f)) { S.snd.lsel = k; break; }
            S.pop = 14;
        } else if ((b == B_L2 || b == B_R2) && !is_lead(l)) part_cycle(l, which, b == B_R2 ? 1 : -1, t);
        else if (b == B_L2 || b == B_R2) scr_toast("A: choose the voices", t);
        return;
    }
    if (sel >= PI_KNOB && sel < PI_KNOB + PK_COUNT && (b == B_L2 || b == B_R2)) {
        int k = sel - PI_KNOB;
        float *p, x;
        md_song_sound(app.song, &o);
        p = pk_field(&o.lay[l], k);
        x = step_val(*p, PK_STEP[k], b == B_R2 ? 1 : -1, PK_LO[k], PK_HI[k]);
        if (x != *p) { *p = x; sound_put(&o); }
        return;
    }
    if (sel == PI_VOL && (b == B_L2 || b == B_R2 || b == B_A)) { if (b != B_A) part_level(l, b == B_R2 ? 1 : -1); return; }
    if (sel == PI_PART && (b == B_A || b == B_L2 || b == B_R2)) {
        char m[64];
        S.band.off[l] = !S.band.off[l];
        app_lock(); band_levels(); app_unlock();
        snprintf(m, sizeof m, "%s %s", part_name(l), S.band.off[l] ? "off" : "back in");
        scr_toast(m, t);
        return;
    }
    if (b == B_A && sel >= PI_BTN) {
        int k = sel - PI_BTN;
        if (k == PSB_ALONE) part_alone(l, t);
        else if (k == PSB_RESET) {
            md_song_sound(app.song, &o);
            md_pad_fx_default(&o.lay[l]);
            sound_put(&o);
            scr_toast("Its shaping is back to normal", t);
        } else { S.pop = 13; S.popsel = 0; S.snd.from = 12; }
    }
}
static void press_bandfx(int b, double t)
{
    int r[16][4], n = fx_rects(r), sel;
    MdSound o;
    if (!app.song) { S.pop = 0; return; }
    snd_keep_was();
    if (S.popsel >= n) S.popsel = n - 1;
    sel = S.popsel;
    if (b <= B_RIGHT) { S.popsel = rect_move(r, n, sel, b == B_LEFT ? -1 : b == B_RIGHT ? 1 : 0, b == B_UP ? -1 : b == B_DOWN ? 1 : 0); return; }
    if (b == B_B) { S.pop = S.snd.from == 12 ? 12 : 0; S.popsel = 0; return; }
    if (b == B_START && app.player) { band_start_stop(t); return; }
    md_song_sound(app.song, &o);
    if (sel < FX_GATE && (b == B_L2 || b == B_R2)) {
        float *p = fx_field(&o, sel), x = step_val(*p, 0.05, b == B_R2 ? 1 : -1, 0, 1);
        if (x != *p) { *p = x; sound_put(&o); }
        return;
    }
    if (sel == FX_AUTO && (b == B_A || b == B_L2 || b == B_R2) && app.player) {   /* the styles in the phone's order, then Off */
        MdBandSet bs;
        char m[120];
        int at;
        app_lock(); md_band_get(md_player_band_get(app.player), &bs); app_unlock();
        at = bs.am_on && bs.am_preset >= 0 && bs.am_preset < MD_AUTOMIX_COUNT ? bs.am_preset : MD_AUTOMIX_COUNT;
        at = (at + (b == B_L2 ? MD_AUTOMIX_COUNT : 1)) % (MD_AUTOMIX_COUNT + 1);
        if (at == MD_AUTOMIX_COUNT) bs.am_on = 0; else { bs.am_on = 1; bs.am_preset = at; }
        app_lock(); md_band_set(md_player_band_get(app.player), &bs); app_unlock();
        if (bs.am_on) snprintf(m, sizeof m, "Auto mix: %s, %s", AM_NAME[at], AM_DESC[at]);
        else snprintf(m, sizeof m, "Auto mix off: just your sliders");
        scr_toast(m, t);
        return;
    }
    if (sel == FX_GATE && (b == B_A || b == B_L2 || b == B_R2)) { o.gate = !o.gate; sound_put(&o); scr_toast(o.gate ? "Gated reverb on" : "Gated reverb off", t); return; }
    if (b != B_A) return;
    if (sel == FX_DEFAULTS) {   /* the phone's st.fx to start with (js/00-core.js) */
        o.reverb = 0.35f; o.delay = 0.25f; o.feedback = 0.35f; o.drive = 0.6f; o.sidechain = 0.6f; o.width = 0.6f; o.warmth = 0.5f; o.gate = 1;
        sound_put(&o);
        scr_toast("The default effects", t);
    } else if (sel == FX_PUTBACK) {
        o.reverb = S.snd.was.reverb; o.delay = S.snd.was.delay; o.feedback = S.snd.was.feedback; o.drive = S.snd.was.drive;
        o.sidechain = S.snd.was.sidechain; o.width = S.snd.was.width; o.warmth = S.snd.was.warmth; o.gate = S.snd.was.gate;
        sound_put(&o);
        scr_toast("The effects as they were loaded", t);
    } else if (sel == FX_PART) { S.pop = S.snd.from == 12 ? 12 : 0; S.popsel = 0; }
}
static void press_pads(int b, double t)
{
    MdPadInfo pi;
    MdCatchInfo ci;
    uint32_t col;
    char m[96];
    int has;
    if (!app.song) return;
    has = pad_catch(S.sel, &pi, &ci, &col);
    if (S.pop == 20) { if (!has) { fxp_close(); S.pop = 0; } else if (fxp_press(b, t)) fx_close_page(); return; }
    if (S.pop == 1) { if (has) press_padsound(b, t, &pi, &ci); else S.pop = 0; return; }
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
    if (pad < 0) { scr_toast("All 16 pads are full: delete one first (X on it, Delete pad)", t); return; }
    snprintf(m, sizeof m, "Added to pad %d", pad + 1);
    scr_toast(m, t);
    app_log("catches: \"%s\" put on pad %d", g_name[ci], pad + 1);
}

/* the editor's "Add this layer to pads": one layer of the catch on the first empty pad (to take the lead out of a band catch) */
static void layer_to_pad(double t)
{
    MdCatchInfo q;
    int ci = g_ord[S.cat.sel], k, row = 0, pad;
    char m[96];
    md_song_catch(app.song, ci, &q);
    for (k = 0; k < 8; k++) if (q.layers >> k & 1) { if (row == S.popsel) break; row++; }
    if (k == 8) return;
    app_lock(); pad = md_song_put_layer_on_pad(app.song, ci, k); md_song_info(app.song, &g_inf); app_unlock();
    if (pad < 0) { scr_toast("All 16 pads are full: delete one first (X on it, Delete pad)", t); return; }
    {   char ln[16]; snprintf(ln, sizeof ln, "%s", LAYN[k]); ln[0] = (char)tolower((unsigned char)ln[0]);
        snprintf(m, sizeof m, "Just the %s on pad %d", ln, pad + 1); }
    scr_toast(m, t);
    app_log("catches: just the %s of \"%s\" put on pad %d", LAYN[k], g_name[ci], pad + 1);
}
/* the shelf's Delete, after "Sure?": off the shelf. Unlike the phone, pads playing it keep it (it stays in the backup
   for them until none does); the song's sections keep their copies */
static void delete_catch(double t)
{
    int ci = g_ord[S.cat.sel], mask, k, np = 0;
    char m[120], nm[48];
    if (!confirmed(33, t)) return;
    snprintf(nm, sizeof nm, "%s", g_name[ci]);
    app_lock();
    if (app.player && S.have && S.ps.listening == ci) md_player_listen(app.player, -1);
    mask = md_song_delete_catch(app.song, ci);
    for (k = 0; mask > 0 && k < 16; k++) if (mask >> k & 1) np++;
    if (app.player) md_player_state(app.player, &S.ps);
    app_unlock();
    if (mask < 0) { scr_toast("Can't delete it while a pad is being fitted (finish on Pads)", t); return; }
    real_init();
    S.pop = 0; S.popsel = 0;
    if (S.cat.sel >= g_nc) S.cat.sel = g_nc ? g_nc - 1 : 0;
    for (k = 0; mask > 0 && k < 16 && !(mask >> k & 1); k++) {}
    if (np == 1) snprintf(m, sizeof m, "Catch deleted; pad %d keeps it", k + 1);
    else if (np) snprintf(m, sizeof m, "Catch deleted; its %d pads keep it", np);
    else snprintf(m, sizeof m, "\"%.32s\" deleted", nm);
    scr_toast(m, t);
    app_log("catches: deleted \"%s\" (%d pads keep it)", nm, np);
}
static void press_catches(int b, double t)
{
    if (!app.song || !g_nc) return;
    if (S.pop == 2) {
        int n = catch_pop_rows();
        if (b == B_UP) S.popsel = (S.popsel + n - 1) % n;
        else if (b == B_DOWN) S.popsel = (S.popsel + 1) % n;
        else if (b == B_B) S.pop = 0;
        if (!(b == B_A && S.popsel == n - 1)) S.sure = 0;
        if (b == B_X || (b == B_A && S.popsel == n - 4)) star(t);
        else if (b == B_Y || (b == B_A && S.popsel == n - 2)) listen(t);
        else if (b == B_A && S.popsel < n - 4) keep_layer(t);
        else if (b == B_R2 && S.popsel < n - 4) layer_to_pad(t);
        else if (b == B_A && S.popsel == n - 3) add_to_pads(t);
        else if (b == B_A) delete_catch(t);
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
    if (S.pop == 4) { press_songs_pop(b, t); return; }
    if (S.pop == 3) { press_master_pop(b, t); return; }
    if (b == B_L2) { S.pop = 3; S.popsel = 0; return; }
    if (b == B_R2) { if (S.have && S.ps.recording) { scr_toast("Stop recording first (L2 on Pads)", t); return; } songs_open(); return; }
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
    if (S.pop == 21) { if (b == B_A || b == B_B) S.pop = 0; return; }   /* the sound credits */
    if (b == B_UP) { S.setup_row = (S.setup_row + SET_COUNT - 1) % SET_COUNT; return; }
    if (b == B_DOWN) { S.setup_row = (S.setup_row + 1) % SET_COUNT; return; }
    switch (S.setup_row) {
    case SET_TEMPO:
        if (b == B_L2 || b == B_R2) d = b == B_R2 ? 5 : -5;
        if (d) set_tempo((float)(floor(app.bpm + 0.5) + d), t);
        break;
    case SET_PADVOL:
        if (d) { float v = (float)((floor(app.pad_vol * 20.0 + 0.5) + d) / 20.0); app_set_pad_volume(v < 0 ? 0 : v > 1.5f ? 1.5f : v); }
        break;
    case SET_OUT:   /* found by itself (the headphone socket), headphones, speaker */
        if (d) {
            app_set_output(app.out_mode + d);
            snprintf(m, sizeof m, "%s", app.out_mode == 2 ? "Sound shaped for the speaker: one channel, louder, no deep bass"
                     : app.out_mode == 1 ? "Sound for headphones: full range, stereo" : "Speaker or headphones, found from the socket");
            scr_toast(m, t);
        }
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
    case SET_CREDITS:
        if (b == B_A) S.pop = 21;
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


/* ------------------------------------------------------------------ Chords (Build 5.9, controls redone in Build 6.4):
   whole chords from the key, as on a pocket chord synth (the HiChord). Y, X, A, B play I, ii, iii, IV of the chosen key
   and scale, and with R1 held V, vi, vii° and I an octave up. The D-pad is the joystick: held in a direction (the
   diagonals too) it changes the chord (7th, sus4 ...), and moved while a chord sounds plays it again changed. L2
   tapped swaps Chords for Notes (the same buttons play the scale's notes one at a time, the D-pad a sharp, a flat or an
   octave); L2 held + the D-pad changes the sound. R2 + Up/Down is the octave, R2 + Left/Right the inversion, R2 tapped
   Chord settings; Start records a take. The sound is the band's own voices (md_player_play_at), each chord's or note's
   notes tagged so letting go of its button lets go of them (md_release_tag). */

#define NCSCALE 10
static const char *const CSC_NAME[NCSCALE] = { "Major", "Minor", "Harmonic minor", "Dorian", "Mixolydian", "Lydian",
                                               "Major pentatonic", "Minor pentatonic", "Blues", "Phrygian" };
static const char *const CSC_SAY[NCSCALE] = { "major", "minor", "harmonic minor", "dorian", "mixolydian", "lydian",
                                              "major pent.", "minor pent.", "blues", "phrygian" };
/* the seven notes the chords are stacked from (the pentatonic scales and the blues take their parent scale's chords) */
static const int CSC[NCSCALE][7] = { { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 3, 5, 7, 9, 10 },
                                     { 0, 2, 4, 5, 7, 9, 10 }, { 0, 2, 4, 6, 7, 9, 11 }, { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 },
                                     { 0, 2, 3, 5, 7, 8, 10 }, { 0, 1, 3, 5, 7, 8, 10 } };
/* the joystick's changes, each where its D-pad direction points */
static const char *const CX_SHORT[CX_COUNT] = { "maj/min", "dom 7", "7th", "9th", "sus4", "6th", "dim", "aug" };
static const int CX_DX[CX_COUNT] = { 0, 1, 1, 1, 0, -1, -1, -1 }, CX_DY[CX_COUNT] = { -1, -1, 0, 1, 1, 1, 0, -1 };
/* the four face buttons, in the order of their chords (R1 held: the next four) */
static const int CB_BTN[4] = { B_Y, B_X, B_A, B_B };
static const char *const CB_LAB[4] = { "Y", "X", "A", "B" };
/* Notes mode: what each joystick direction does to the note (as CX_DX, CX_DY: up, up-right, right ...) */
static const char *const NX_SHORT[CX_COUNT] = { "8ve up", "8ve up #", "sharp", "8ve dn #", "8ve down", "8ve dn b", "flat", "8ve up b" };
static const char *const PM_NAME[PM_COUNT] = { "Play", "Strum slow", "Strum medium", "Strum fast", "Arp up", "Arp down", "Arp up-down",
                                               "Arp random", "Repeat", "Drone" };
static const char *const CPART_NAME[NCPART] = { "Pad", "Guitar", "Acoustic", "Lead", "Bass", "Arp" };
static const int CPART_LAY[NCPART] = { MD_LAY_PAD, MD_LAY_GUITAR, MD_LAY_ACOUSTIC, MD_LAY_LEAD, MD_LAY_BASS, MD_LAY_ARP };
static const float CPART_REL[NCPART] = { 0.22f, 0.12f, 0.15f, 0.08f, 0.06f, 0.08f };   /* how fast a chord fades once let go */
static const char *const INV_NAME[4] = { "root position", "1st inversion", "2nd inversion", "3rd inversion" };

static void ch_context(char *o, size_t n) { ch_init(); snprintf(o, n, "%.0f BPM " UI_MID " %s %s", app.bpm, SHARP[CH.key % 12], CSC_SAY[CH.scale % NCSCALE]); }
static int ch_btn_index(int b) { int k; for (k = 0; k < 4; k++) if (CB_BTN[k] == b) return k; return -1; }

/* the song's scale as one of the Chords screen's */
static int ch_song_scale(void)
{
    static const char *const K[] = { "ionian", "major", "aeolian", "minor", "harmonic", "dorian", "mixolydian", "lydian", "phrygian" };
    static const int V[] = { 0, 0, 1, 1, 2, 3, 4, 5, 9 };
    int k;
    for (k = 0; k < (int)(sizeof K / sizeof K[0]); k++) if (!strcmp(g_inf.scale, K[k])) return V[k];
    return 1;
}
static void ch_init(void)
{
    if (CH.inited) return;
    CH.inited = 1;
    CH.key = app.song ? ((g_inf.key % 12) + 12) % 12 : 9; CH.scale = app.song ? ch_song_scale() : 1;
    CH.btn = -1; CH.btn_idx = -1; CH.vl = 1; CH.rate = 0; CH.mode = PM_PLAY;
    snprintf(CH.inst[0], sizeof CH.inst[0], "organ"); snprintf(CH.inst[1], sizeof CH.inst[1], "nylon");
    snprintf(CH.inst[2], sizeof CH.inst[2], "pluck"); snprintf(CH.inst[3], sizeof CH.inst[3], "brass");
    snprintf(CH.inst[4], sizeof CH.inst[4], "pick"); snprintf(CH.inst[5], sizeof CH.inst[5], "pluck");
}

/* a part's sounds for Chords: Band's lists (part_opts), but the guitar strums (its own few, then the sampled guitars) */
static const SndOpt GTR_STRUM[] = { { "nylon", "Nylon strum" }, { "pluck", "Steel strum" }, { "twang", "Twangy strum" }, { "guitar", "Overdriven strum" } };
static int ch_opts(int part)
{
    int n = 0, k;
    if (CPART_LAY[part] != MD_LAY_GUITAR) return part_opts(CPART_LAY[part], 0);
    for (k = 0; k < NOPT(GTR_STRUM); k++) { snprintf(g_okey[n], sizeof g_okey[n], "%s", GTR_STRUM[k].key); g_oname[n] = GTR_STRUM[k].name; g_ogroup[n++] = 0; }
    for (k = 0; k < NOPT(GMP_GTR); k++) { snprintf(g_okey[n], sizeof g_okey[n], "gm:%d", GMP_GTR[k]); g_oname[n] = snd_label(g_okey[n]); g_ogroup[n++] = 1; }
    g_nfirst = n;
    return n;
}
static const char *ch_inst_name(void)
{
    int n = ch_opts(CH.part), k;
    for (k = 0; k < n; k++) if (!strcmp(g_okey[k], CH.inst[CH.part])) return g_oname[k];
    return snd_label(CH.inst[CH.part]);
}
static void ch_want(double t)   /* a sampled sound is got ready once it has stayed chosen a moment */
{
    int code = md_gm_code(CH.inst[CH.part]);
    g_want_code[NPART + 1] = code >= MD_GM ? code : 0; g_want_t[NPART + 1] = t;
}

/* chord idx (0-7) of the key and scale, with a change (CX_*, -1 none) */
static void ch_make(int idx, int change, Chord *o)
{
    static const char *const RN[7] = { "I", "II", "III", "IV", "V", "VI", "VII" };
    static const char *const rn[7] = { "i", "ii", "iii", "iv", "v", "vi", "vii" };
    const int *sc = CSC[CH.scale % NCSCALE];
    int d = idx % 7, t = (sc[(d + 2) % 7] - sc[d] + 12) % 12, f = (sc[(d + 4) % 7] - sc[d] + 12) % 12, k, has3 = 0, has4 = 0, has6 = 0, has8 = 0, has7th = 0;
    const char *suf = "";
    memset(o, 0, sizeof *o);
    o->root = (CH.key + sc[d]) % 12; o->deg = d; o->hi = idx == 7;
#define IV3(a, b, c) (o->n = 3, o->iv[0] = (a), o->iv[1] = (b), o->iv[2] = (c))
#define IV4(a, b, c, e) (o->n = 4, o->iv[0] = (a), o->iv[1] = (b), o->iv[2] = (c), o->iv[3] = (e))
    if (change == CX_SWAP) { t = t == 4 ? 3 : 4; f = 7; change = -1; }
    switch (change) {
    case CX_DOM7: IV4(0, 4, 7, 10); suf = "7"; break;
    case CX_7TH:
        if (t == 4) { IV4(0, 4, 7, 11); suf = "maj7"; }
        else if (f == 6) { IV4(0, 3, 6, 10); suf = "m7b5"; }
        else { IV4(0, 3, 7, 10); suf = "m7"; }
        break;
    case CX_9TH:
        if (t == 4) { IV4(0, 4, 7, 11); suf = "maj9"; }
        else if (f == 6) { IV4(0, 3, 6, 10); suf = "m9b5"; }
        else { IV4(0, 3, 7, 10); suf = "m9"; }
        o->iv[o->n++] = 14;
        break;
    case CX_SUS4: IV3(0, 5, 7); suf = "sus4"; break;
    case CX_6TH:
        if (t == 4) { IV4(0, 4, 7, 9); suf = "6"; }
        else { IV3(0, 2, 7); suf = "sus2"; }
        break;
    case CX_DIM: IV3(0, 3, 6); suf = "dim"; break;
    case CX_AUG: IV3(0, 4, 8); suf = "aug"; break;
    default:
        IV3(0, t, f);
        suf = t == 4 && f == 8 ? "aug" : t == 3 && f == 6 ? "dim" : t == 3 ? "m" : t == 4 ? "" : "?";
        break;
    }
#undef IV3
#undef IV4
    for (k = 0; k < o->n; k++) { int v = o->iv[k] % 12; has3 |= v == 3; has4 |= v == 4; has6 |= v == 6; has8 |= v == 8; has7th |= v == 10 || v == 11; }
    snprintf(o->name, sizeof o->name, "%s%s", SHARP[o->root], suf);
    /* the numeral: capitals for a major third, small for a minor one (a sus chord keeps the scale's) */
    snprintf(o->roman, sizeof o->roman, "%s%s%s", (has4 || (!has3 && t == 4)) ? RN[d] : rn[d],
             has3 && has6 && !has7th ? UI_DEG : has3 && has6 ? UI_DEG "7" : has4 && has8 ? "+" : "", o->hi ? " hi" : "");
}
/* the joystick: the D-pad buttons held that were pressed on their own (not with L2 or R2 for the sound or the octave) */
static void ch_js(int *dx, int *dy)
{
    *dx = (CH.held[B_RIGHT] && CH.js_ok[B_RIGHT]) - (CH.held[B_LEFT] && CH.js_ok[B_LEFT]);
    *dy = (CH.held[B_DOWN] && CH.js_ok[B_DOWN]) - (CH.held[B_UP] && CH.js_ok[B_UP]);
}
static int ch_js_dir(void)   /* the direction held (CX_*), -1 none */
{
    int dx, dy, k;
    ch_js(&dx, &dy);
    for (k = 0; k < CX_COUNT; k++) if ((dx || dy) && CX_DX[k] == dx && CX_DY[k] == dy) return k;
    return -1;
}
static int ch_change_now(void) { return CH.nmode ? -1 : ch_js_dir(); }
static int ch_minor(const Chord *c) { int k, m3 = 0, M3 = 0; for (k = 0; k < c->n; k++) { m3 |= c->iv[k] == 3; M3 |= c->iv[k] == 4; } return m3 && !M3; }
static int cmp_int(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

/* the notes to play (MIDI, lowest first): the key's root sits between F3 and E4; the inversion, or the one nearest the
   last chord (voice leading); *inv says which it is */
static int ch_voice(const Chord *c, int *out, int *inv, int remember)
{
    int kr = 53 + (CH.key - 5 + 12) % 12, r = kr + CSC[CH.scale % NCSCALE][c->deg] + (c->hi ? 12 : 0) + 12 * CH.oct, n = c->n, i, k;
    int base[5], best[5], bi = 0;
    for (k = 0; k < n; k++) base[k] = r + c->iv[k];
    if (CH.vl && CH.nprev) {
        double bc = 1e9, centre = 0;
        int sh;
        for (k = 0; k < n; k++) centre += base[k];
        centre /= n;
        for (i = 0; i < n; i++) for (sh = -12; sh <= 12; sh += 12) {
            int a[5], j, l;
            double cost = 0, mean = 0;
            for (k = 0; k < n; k++) a[k] = base[k] + (k < i ? 12 : 0) + sh;
            qsort(a, (size_t)n, sizeof a[0], cmp_int);
            if (a[0] < 36 || a[n - 1] > 91) continue;
            for (j = 0; j < n; j++) { int m = 99; for (l = 0; l < CH.nprev; l++) { int dd = abs(a[j] - CH.prev[l]); if (dd < m) m = dd; } cost += m; mean += a[j]; }
            for (l = 0; l < CH.nprev; l++) { int m = 99; for (j = 0; j < n; j++) { int dd = abs(a[j] - CH.prev[l]); if (dd < m) m = dd; } cost += m; }
            cost += fabs(mean / n - centre) * 0.35 + (sh ? 0.5 : 0);   /* stay near where the chord sits, so it doesn't drift away */
            if (cost < bc) { bc = cost; bi = i; memcpy(best, a, sizeof a); }
        }
        if (bc > 1e8) { bi = 0; memcpy(best, base, sizeof base); }
    } else {
        bi = CH.inv < n ? CH.inv : n - 1;
        for (k = 0; k < n; k++) best[k] = base[k] + (k < bi ? 12 : 0);
        qsort(best, (size_t)n, sizeof best[0], cmp_int);
    }
    memcpy(out, best, sizeof best[0] * (size_t)n);
    if (inv) *inv = bi;
    if (remember) { memcpy(CH.prev, best, sizeof best[0] * (size_t)n); CH.nprev = n; }
    return n;
}

/* one note of the chosen sound, as a catch event */
static void ch_event(int m, double d, float v, char *o, size_t n)
{
    const char *k = CH.inst[CH.part];
    switch (CH.part) {
    case 0: snprintf(o, n, "{\"lane\":\"pad\",\"kind\":\"pad\",\"m\":%d,\"d\":%.4g,\"v\":%.2g,\"inst\":\"%.9s\"}", m, d, v, k); break;
    case 1: snprintf(o, n, "{\"lane\":\"guitar\",\"kind\":\"strum\",\"m\":%d,\"d\":%.4g,\"v\":%.2g,\"ivs\":[0],\"inst\":\"%.9s\"}", m, d, v, k); break;
    case 2: snprintf(o, n, "{\"lane\":\"acoustic\",\"kind\":\"pluck\",\"m\":%d,\"d\":%.4g,\"v\":%.2g,\"inst\":\"%.9s\"}", m, d, v, k); break;
    case 4: snprintf(o, n, "{\"lane\":\"bass\",\"kind\":\"bass\",\"m\":%d,\"d\":%.4g,\"v\":%.2g,\"style\":\"%.9s\"}", m, d, v, k); break;
    case 5: snprintf(o, n, "{\"lane\":\"arp\",\"kind\":\"arp\",\"m\":%d,\"d\":%.4g,\"v\":%.2g,\"inst\":\"%.9s\"}", m, d, v, k); break;
    default: snprintf(o, n, "{\"lane\":\"lead\",\"kind\":\"mel\",\"m\":%d,\"d\":%.4g,\"v\":%.2g,\"inst\":\"%.9s\"}", m, d, v, k); break;
    }
}
static void ch_note(MdPlayer *p, int m, double steps, double at)
{
    char ev[200];
    float v = CH.part == 0 ? 0.85f : CH.part == 4 ? 1.0f : CH.nnotes > 3 ? 0.62f : 0.72f;
    if (CH.part == 4) m -= 24;   /* the bass, two octaves down (it plays only the root, but in arps and repeats) */
    ch_event(m, steps, v, ev, sizeof ev);
    md_player_play_at(p, ev, strlen(ev), at);
    tk_add(m, steps, v, at);
}
static double ch_step_s(void) { return 60.0 / (app.bpm > 20 ? app.bpm : 100) / 4.0 * (CH.rate ? 1 : 2); }   /* 1/16 or 1/8 */

/* the next arpeggio or repeat notes, a little ahead (called once a frame, and when a chord starts) */
static void ch_replay(double t);
static void ch_notes_tick(void);
static void ch_tick(void)
{
    MdEngine *E;
    double now, st;
    int guard = 0;
    if (CH.js_pend && g_tnow - CH.js_t >= 0.06) {   /* the joystick moved while a chord sounds, and has settled (a diagonal is two presses) */
        CH.js_pend = 0;
        if (!CH.nmode && CH.btn >= 0 && CH.btn_idx >= 0 && ch_change_now() != CH.cur_change) ch_replay(g_tnow);
    }
    ch_notes_tick();
    if (!app.player || !CH.tag) return;
    if (CH.rel_wait) {   /* a quick tap: the chord sounds for a tenth of a second at least */
        app_lock(); now = md_time(md_player_engine(app.player)); app_unlock();
        if (now >= CH.t_on + 0.1) { CH.rel_wait = 0; ch_stop(CH.rel_tc); }
        return;
    }
    if (!CH.arp) return;
    st = ch_step_s();
    app_lock();
    E = md_player_engine(app.player);
    now = md_time(E);
    md_note_tag(E, CH.tag);
    while (CH.arp_t < now + 0.15 && guard++ < 16) {
        double at = CH.arp_t > now + 0.002 ? CH.arp_t : now + 0.002, len = (CH.rate ? 1.0 : 2.0) * (CH.mode == PM_REPEAT ? 0.7 : 0.9);
        int n = CH.nnotes, k;
        if (CH.mode == PM_REPEAT) for (k = 0; k < n; k++) ch_note(app.player, CH.notes[k], len, at);
        else {
            int i = CH.arp_i, j = 0;
            if (CH.mode == PM_UP) j = i % n;
            else if (CH.mode == PM_DOWN) j = n - 1 - i % n;
            else if (CH.mode == PM_UPDOWN) { int per = n > 1 ? 2 * n - 2 : 1, q = i % per; j = q < n ? q : per - q; }
            else { j = n > 1 ? (CH.arp_last + 1 + rand() % (n - 1)) % n : 0; }
            CH.arp_last = j;
            ch_note(app.player, CH.notes[j], len, at);
        }
        CH.arp_i++;
        CH.arp_t += st;
        if (CH.arp_grid) { double g = CH.grid0 + ceil((at + st * 0.5 - CH.grid0) / st) * st; if (g > at) CH.arp_t = g; }   /* in time with the pads and drums */
    }
    md_note_tag(E, 0);
    app_unlock();
}

/* the chord sounding stops (letting go of its button), fading as fast as the sound's own release */
static void ch_stop(float tc)
{
    if (CH.tag && app.player) { app_lock(); tk_off(CH.tag, md_time(md_player_engine(app.player))); md_release_tag(md_player_engine(app.player), CH.tag, tc); app_unlock(); }
    CH.tag = 0; CH.arp = 0; CH.btn = -1; CH.btn_idx = -1; CH.rel_wait = 0;
    scr_ver++;
}
static void ch_let_go(float tc)   /* its button let go of: at once, or once it has sounded a tenth of a second */
{
    double now = 0;
    if (CH.tag && app.player) { app_lock(); now = md_time(md_player_engine(app.player)); app_unlock(); }
    if (CH.tag && now < CH.t_on + 0.1) { CH.rel_wait = 1; CH.rel_tc = tc; CH.btn = -1; CH.btn_idx = -1; scr_ver++; return; }
    ch_stop(tc);
}

/* ---- a take: recording what's played (Start), to loop, keep as a catch (on a free pad) or give its chords to Compose ---- */
static void tk_add(int m, double steps, float v, double at)   /* a note played (holding the lock is fine: no allocation) */
{
    TkNote *e;
    if (!TK.on || S.pop == 16 || TK.n >= TKMAX) return;
    if (!TK.clock && !TK.n) TK.t0 = at;   /* free time: the take starts with its first note */
    e = &TK.ev[TK.n++];
    e->on = at; e->off = -1; e->v = v; e->d = steps < 500 ? (float)steps : 0; e->m = m; e->tag = CH.tag; e->part = CH.part;
    snprintf(e->inst, sizeof e->inst, "%s", CH.inst[CH.part]);
}
static void tk_off(int tag, double now)   /* the chord with this tag let go of: its held notes end, and notes not started yet go */
{
    int i;
    if (!tag) return;
    for (i = 0; i < TK.n; i++) if (TK.ev[i].tag == tag && TK.ev[i].off < 0) {
        if (TK.ev[i].on > now + 0.001) TK.ev[i].v = 0;   /* an arp note queued ahead that never sounded */
        TK.ev[i].off = now;
    }
}
static void tk_chord(const Chord *c, double at)
{
    TkChord *k;
    if (!TK.on || S.pop == 16 || TK.nc >= 128) return;
    if (!TK.clock && !TK.n && !TK.nc) TK.t0 = at;
    k = &TK.ch[TK.nc++];
    k->on = at; k->root = c->root; k->minor = ch_minor(c); snprintf(k->name, sizeof k->name, "%s", c->name);
    CH.rec_n = TK.nc;
}
static int tk_step(double t) { return (int)floor((t - TK.t0) / TK.ss + 0.5) - TK.zero; }   /* engine time to the take's step */
typedef struct { int rel, i; } TkOrd;
static int cmp_tkord(const void *a, const void *b) { const TkOrd *x = (const TkOrd *)a, *y = (const TkOrd *)b; return x->rel != y->rel ? x->rel - y->rel : x->i - y->i; }
/* the take as a catch object (as Compose writes one): its notes by layer, its chords a bar each */
static char *tk_json(const char *name, size_t *len)
{
    static const char *const LN[NCPART] = { "pad", "guitar", "acoustic", "lead", "bass", "arp" };
    int total = TK.bars * 16, p, i, j, first, any[NCPART] = { 0 }, nord = 0, b2;
    size_t cap = 4096 + (size_t)TK.n * 220, o = 0;
    char *b = (char *)malloc(cap), bpm[32];
    TkOrd *ord = (TkOrd *)malloc(sizeof(TkOrd) * (size_t)(TK.n ? TK.n : 1));
    unsigned char *used = (unsigned char *)calloc((size_t)(TK.n ? TK.n : 1), 1);
    if (!b || !ord || !used) { free(b); free(ord); free(used); return NULL; }
    for (i = 0; i < TK.n; i++) {
        int r = tk_step(TK.ev[i].on);
        if (TK.ev[i].v <= 0) continue;
        if (r < 0) r = 0;   /* a touch before the first bar: on it */
        if (r >= total) continue;
        ord[nord].rel = r; ord[nord].i = i; nord++;
        any[TK.ev[i].part % NCPART] = 1;
    }
    qsort(ord, (size_t)nord, sizeof ord[0], cmp_tkord);
    snprintf(bpm, sizeof bpm, "%g", g_inf.bpm);
    o += (size_t)snprintf(b + o, cap - o, "{\"id\":\"\",\"name\":\"%s\",\"bars\":%d,\"key\":%d,\"scale\":\"%s\",\"bpm\":%s,\"chords\":[", name, TK.bars, g_inf.key, g_inf.scale, bpm);
    for (b2 = 0; b2 < TK.bars; b2++) {   /* each bar: the chord sounding as it starts (or the first one) */
        int k = 0, c;
        for (c = 0; c < TK.nc; c++) if (tk_step(TK.ch[c].on) <= b2 * 16 + 2) k = c;
        if (TK.nc) o += (size_t)snprintf(b + o, cap - o, "%s\"%s%s\"", b2 ? "," : "", SHARP[TK.ch[k].root % 12], TK.ch[k].minor ? "m" : "");
        else o += (size_t)snprintf(b + o, cap - o, "%s\"%s\"", b2 ? "," : "", SHARP[g_inf.key % 12]);
    }
    o += (size_t)snprintf(b + o, cap - o, "],\"layers\":{");
    for (p = 0, first = 1; p < NCPART; p++) {
        int f2 = 1;
        if (!any[p]) continue;
        o += (size_t)snprintf(b + o, cap - o, "%s\"%s\":[", first ? "" : ",", LN[p]); first = 0;
        for (j = 0; j < nord; j++) {
            const TkNote *e = &TK.ev[ord[j].i];
            char ev[300], ivs[64];
            double d;
            int rel = ord[j].rel, m = e->m, q;
            if (e->part != p || used[ord[j].i]) continue;
            used[ord[j].i] = 1;
            d = e->d > 0 ? e->d : ((e->off >= 0 ? e->off : TK.t_end) - e->on) / TK.ss;
            if (d < 0.25) d = 0.25;
            if (rel + d > total) d = total - rel;
            snprintf(ivs, sizeof ivs, "[0");
            if (p == 1) {   /* a guitar's chord: one strum, its notes as intervals from the lowest */
                size_t il = strlen(ivs);
                for (q = j + 1; q < nord && ord[q].rel == rel; q++) {
                    const TkNote *f = &TK.ev[ord[q].i];
                    if (f->part != 1 || f->tag != e->tag || used[ord[q].i] || f->m <= m || il > 50) continue;
                    used[ord[q].i] = 1;
                    il += (size_t)snprintf(ivs + il, sizeof ivs - il, ",%d", f->m - m);
                }
            }
            strcat(ivs, "]");
            switch (p) {
            case 0: snprintf(ev, sizeof ev, "{\"lane\":\"pad\",\"kind\":\"pad\",\"m\":%d,\"d\":%.4g,\"v\":%.2g,\"inst\":\"%s\",\"rel\":%d}", m, d, e->v, e->inst, rel); break;
            case 1: snprintf(ev, sizeof ev, "{\"lane\":\"guitar\",\"kind\":\"strum\",\"m\":%d,\"d\":%.4g,\"v\":%.2g,\"ivs\":%s,\"inst\":\"%s\",\"rel\":%d}", m, d, e->v, ivs, e->inst, rel); break;
            case 2: snprintf(ev, sizeof ev, "{\"lane\":\"acoustic\",\"kind\":\"pluck\",\"m\":%d,\"d\":%.4g,\"v\":%.2g,\"inst\":\"%s\",\"rel\":%d}", m, d, e->v, e->inst, rel); break;
            case 4: snprintf(ev, sizeof ev, "{\"lane\":\"bass\",\"kind\":\"bass\",\"m\":%d,\"d\":%.4g,\"v\":%.2g,\"style\":\"%s\",\"rel\":%d}", m, d, e->v, e->inst, rel); break;
            case 5: snprintf(ev, sizeof ev, "{\"lane\":\"arp\",\"kind\":\"arp\",\"m\":%d,\"d\":%.4g,\"v\":%.2g,\"inst\":\"%s\",\"rel\":%d}", m, d, e->v, e->inst, rel); break;
            default: snprintf(ev, sizeof ev, "{\"lane\":\"lead\",\"kind\":\"mel\",\"m\":%d,\"d\":%.4g,\"v\":%.2g,\"inst\":\"%s\",\"under\":false,\"lvl\":1,\"rel\":%d}", m, d, e->v, e->inst, rel); break;
            }
            o += (size_t)snprintf(b + o, cap - o, "%s%s", f2 ? "" : ",", ev); f2 = 0;
        }
        o += (size_t)snprintf(b + o, cap - o, "]");
    }
    o += (size_t)snprintf(b + o, cap - o, "},\"keep\":{");
    for (p = 0, first = 1; p < NCPART; p++) if (any[p]) { o += (size_t)snprintf(b + o, cap - o, "%s\"%s\":true", first ? "" : ",", LN[p]); first = 0; }
    o += (size_t)snprintf(b + o, cap - o, "},\"stars\":0,\"saved\":true,\"made\":0}");
    free(ord); free(used);
    *len = o;
    return b;
}
static int tk_looping(void) { return TK.looping && S.have && S.ps.listening == MD_SCRATCH; }
static void tk_loop_stop(void)
{
    if (tk_looping() && app.player) { app_lock(); md_player_listen(app.player, -1); md_player_state(app.player, &S.ps); app_unlock(); }
    TK.looping = 0;
}
static void tk_loop(double t)   /* the take going round (with whatever pads and drums are playing), or stopping */
{
    size_t n;
    char *j;
    if (tk_looping()) { tk_loop_stop(); scr_toast("Stopped", t); return; }
    if (!app.player || !TK.have) return;
    if (!(j = tk_json("Chords take", &n))) return;
    app_lock();
    if (!md_song_scratch(app.song, j, n)) { md_player_listen(app.player, MD_SCRATCH); md_player_state(app.player, &S.ps); TK.looping = 1; }
    app_unlock();
    free(j);
}
static void tk_name(char *out, size_t n)   /* "Chords 3": one more than those already on the shelf */
{
    int i, most = 0;
    for (i = 0; i < g_ncat; i++) if (!strncmp(g_name[i], "Chords ", 7) && atoi(g_name[i] + 7) > most) most = atoi(g_name[i] + 7);
    snprintf(out, n, "Chords %d", most + 1);
}
static void tk_keep(double t)   /* a catch on the shelf, and on the first free pad */
{
    char name[32], m[120], *j;
    size_t n;
    int pad = -1, ci;
    if (!TK.have || !app.song) return;
    if (TK.kept) { snprintf(m, sizeof m, "Kept already, as \"%s\"", TK.kept_name); scr_toast(m, t); return; }
    tk_name(name, sizeof name);
    if (!(j = tk_json(name, &n))) return;
    app_lock();
    md_song_set_clock(app.song, app_clock());
    ci = md_song_add_catch(app.song, app.player, j, n, &pad);
    md_song_info(app.song, &g_inf);
    app_unlock();
    free(j);
    if (ci < 0) { scr_toast("Couldn't keep it (out of memory?)", t); return; }
    real_init();
    TK.kept = 1; TK.pad = pad; TK.ci = ci; snprintf(TK.kept_name, sizeof TK.kept_name, "%s", name);
    if (pad >= 0) snprintf(m, sizeof m, "Kept as \"%s\", on pad %d", name, pad + 1);
    else snprintf(m, sizeof m, "Kept as \"%s\" in Catches (no free pad)", name);
    scr_toast(m, t);
    if (pad >= 0) app_log("chords: kept a take as %s (%d notes, %d bars), pad %d", name, TK.n, TK.bars, pad + 1);
    else app_log("chords: kept a take as %s (%d notes, %d bars), catch %d, no free pad", name, TK.n, TK.bars, ci + 1);
}
static void tk_to_compose(double t)   /* the take's chords, a bar each, as Compose's own chords (L2 there undoes it) */
{
    char m[120];
    int b2, c, k;
    if (!TK.have || !TK.nc) { scr_toast("No chords in this take", t); return; }
    comp_keep();
    CP.bars = TK.bars; CP.chords = OWN_CHORDS;
    for (b2 = 0; b2 < 16; b2++) {
        for (k = 0, c = 0; c < TK.nc; c++) if (tk_step(TK.ch[c].on) <= (b2 % TK.bars) * 16 + 2) k = c;
        CP.own[b2] = TK.ch[k].root % 12 * 2 + TK.ch[k].minor;
    }
    CP.has_own = 1; CP.saved = 0;
    if (S.comp.cur >= CP.bars * 16) S.comp.cur = 0;
    comp_update();
    snprintf(m, sizeof m, "Its chords are Compose's own now (%d bar%s). L2 in Compose undoes it", TK.bars, TK.bars == 1 ? "" : "s");
    scr_toast(m, t);
    app_log("chords: take's chords into Compose (%d bars)", TK.bars);
}
static void tk_drop(void) { tk_loop_stop(); TK.have = TK.kept = 0; TK.n = TK.nc = 0; CH.rec_n = 0; }
static void tk_finish(double t, int quiet)   /* recording stops: the take's length, and its pop-up */
{
    static const int BB[5] = { 1, 2, 4, 8, 16 };
    double now = 0, len;
    int i, last = -1, bars, k, cut = 0;
    char m[120];
    if (app.player) { app_lock(); now = md_time(md_player_engine(app.player)); app_unlock(); }
    TK.on = 0; TK.t_end = now;
    for (i = 0; i < TK.n; i++) if (TK.ev[i].off < 0) TK.ev[i].off = now;   /* still held: ends here */
    if (!TK.n) { tk_drop(); if (!quiet) scr_toast("Recording stopped: nothing played", t); return; }
    if (TK.clock) {   /* the first note's bar (a note up to an eighth early counts as on it) */
        double x = (TK.ev[0].on - TK.t0) / TK.ss;
        for (i = 1; i < TK.n; i++) if ((TK.ev[i].on - TK.t0) / TK.ss < x) x = (TK.ev[i].on - TK.t0) / TK.ss;
        TK.zero = (int)floor((x + 2) / 16) * 16;
    } else TK.zero = 0;
    for (i = 0; i < TK.n; i++) if (TK.ev[i].v > 0 && tk_step(TK.ev[i].on) > last) last = tk_step(TK.ev[i].on);
    len = (now - TK.t0) / TK.ss - TK.zero;
    bars = (int)floor(len / 16 + 0.5);   /* stopped near a bar line: that bar line */
    if (last >= 0 && (last - 2) / 16 + 1 > bars) bars = (last - 2) / 16 + 1;   /* but a note well into a bar keeps it */
    if (bars < 1) bars = 1;
    if (bars > 16) { bars = 16; cut = 1; }
    TK.played = bars;
    for (k = 0; k < 4 && BB[k] < bars; k++) {}
    TK.bars = BB[k];
    TK.have = 1; TK.kept = 0; TK.pad = -1;
    app_log("chords: take of %d notes, %d chords, %d bars (%s)", TK.n, TK.nc, TK.bars, TK.clock ? "with the clock" : "free time");
    if (TK.clock && app.player) {   /* a section being recorded: the take goes into it too, from where it was played */
        MdPlayerState ps;
        app_lock(); md_player_state(app.player, &ps); app_unlock();
        if (ps.recording >= 2) {
            int j;
            tk_keep(t);
            for (j = 0; j < 4 && TKSEC[j].on; j++) {}
            if (TK.kept && j < 4) {   /* on a free pad if there is one; with every pad full, straight from its catch */
                TKSEC[j].on = 1; TKSEC[j].pad = TK.pad; TKSEC[j].ci = TK.ci; TKSEC[j].step = TK.step0 + TK.zero; TKSEC[j].bars = TK.played; TKSEC[j].sec = ps.rec_section;
                if (TK.pad >= 0) snprintf(m, sizeof m, "Kept on pad %d, and it goes into section %c when the recording stops", TK.pad + 1, ps.rec_section);
                else snprintf(m, sizeof m, "Kept in Catches (no free pad); it goes into section %c when the recording stops", ps.rec_section);
            } else if (TK.kept) snprintf(m, sizeof m, "Kept as \"%s\" (too many takes for section %c)", TK.kept_name, ps.rec_section);
            else snprintf(m, sizeof m, "Couldn't keep the take");
            scr_toast(m, t);
            app_log("chords: take for section %c, %s %d, from step %d, %d bars", ps.rec_section, TK.pad >= 0 ? "pad" : "catch", TK.pad >= 0 ? TK.pad + 1 : TK.ci + 1, TK.step0 + TK.zero, TK.played);
            return;
        }
    }
    if (quiet) return;
    S.pop = 17; S.popsel = 0; S.sure = 0;
    snprintf(m, sizeof m, "A take of %d bar%s%s", TK.bars, TK.bars == 1 ? "" : "s", cut ? " (the first 16)" : "");
    scr_toast(m, t);
}
static void tk_start(double t)
{
    MdPlayerState ps;
    if (!app.player || !app.song) { scr_toast("No sound", t); return; }
    tk_drop();
    memset(&ps, 0, sizeof ps);
    app_lock(); md_player_state(app.player, &ps); app_unlock();
    TK.ss = 60.0 / (app.bpm > 20 ? app.bpm : 100) / 4.0;
    TK.clock = ps.running;
    if (TK.clock) { TK.t0 = ps.next_time - (ps.step & 15) * TK.ss; TK.step0 = ps.step - (ps.step & 15); }   /* a bar line of the pads, drums and band */
    TK.on = 1;
    scr_toast(TK.clock ? "Recording, in time with what's playing. Start stops it" : "Recording: play, then Start to stop", t);
}
static void ch_rec_toggle(double t)
{
    if (TK.on) { tk_finish(t, 0); return; }
    if (TK.have) { S.pop = 17; S.popsel = 0; S.sure = 0; return; }   /* a take waiting: its pop-up again */
    tk_start(t);
}

/* ---- Notes mode (Build 6.4): each face button plays one note of the scale, held on while it's held, so notes overlap ---- */
/* the scale's own notes (the pentatonic scales five, the blues six) */
static int ch_scale_notes(int *o)
{
    static const int MP[5] = { 0, 2, 4, 7, 9 }, mP[5] = { 0, 3, 5, 7, 10 }, BL[6] = { 0, 3, 5, 6, 7, 10 };
    int k, sc = CH.scale % NCSCALE;
    if (sc == 6) { memcpy(o, MP, sizeof MP); return 5; }
    if (sc == 7) { memcpy(o, mP, sizeof mP); return 5; }
    if (sc == 8) { memcpy(o, BL, sizeof BL); return 6; }
    for (k = 0; k < 7; k++) o[k] = CSC[sc][k];
    return 7;
}
/* note idx (0-7) of the scale, from the key's root between C4 and B4, with the joystick's sharp, flat or octave */
static int ch_note_m(int idx, int with_js)
{
    int sc[7], n = ch_scale_notes(sc), m = 60 + CH.key % 12 + 12 * CH.oct + 12 * (idx / n) + sc[idx % n];
    if (with_js) { int dx, dy; ch_js(&dx, &dy); m += dx - 12 * dy; }
    return m;
}
static void ch_note_name(int m, char *o, size_t n) { snprintf(o, n, "%s%d", SHARP[((m % 12) + 12) % 12], m / 12 - 1); }
static void ch_note_off(int b, float tc)   /* a face button's note let go of */
{
    if (b < 0 || b >= B_COUNT || !CH.ntag[b]) return;
    if (app.player) { app_lock(); tk_off(CH.ntag[b], md_time(md_player_engine(app.player))); md_release_tag(md_player_engine(app.player), CH.ntag[b], tc); app_unlock(); }
    CH.ntag[b] = 0; CH.nrel[b] = 0;
    scr_ver++;
}
static void ch_notes_off(void) { int k; for (k = 0; k < 4; k++) ch_note_off(CB_BTN[k], 0.08f); }
static void ch_notes_tick(void)   /* a note tapped quickly sounds for a tenth of a second at least */
{
    int k;
    double now;
    for (k = 0; k < 4 && app.player; k++) {
        int b = CB_BTN[k];
        if (!CH.nrel[b]) continue;
        app_lock(); now = md_time(md_player_engine(app.player)); app_unlock();
        if (now >= CH.nt_on[b] + 0.1) ch_note_off(b, CPART_REL[CH.part]);
    }
}
static void ch_note_play(int idx, int b, double t)
{
    MdEngine *E;
    double now;
    int m = ch_note_m(idx, 1), keep = CH.tag;
    if (!app.player) { scr_toast("No sound", t); return; }
    if (CH.ntag[b]) ch_note_off(b, 0.03f);   /* (its last note, if it's still sounding) */
    app_lock();
    E = md_player_engine(app.player);
    if (++CH.tagn <= 0) CH.tagn = 1;
    CH.ntag[b] = CH.tag = CH.tagn;
    now = md_time(E) + 0.005;
    md_note_tag(E, CH.ntag[b]);
    ch_note(app.player, m, 960, now);
    md_note_tag(E, 0);
    app_unlock();
    CH.tag = keep;
    CH.nm[b] = m; CH.nt_on[b] = now; CH.nrel[b] = 0;
    CH.note_m = m; CH.have_note = 1;
    scr_ver++;
}
static void ch_note_let_go(int b)
{
    double now = 0;
    if (!CH.ntag[b] || !app.player) return;
    app_lock(); now = md_time(md_player_engine(app.player)); app_unlock();
    if (now < CH.nt_on[b] + 0.1) { CH.nrel[b] = 1; return; }
    ch_note_off(b, CPART_REL[CH.part]);
}

/* a chord button: its chord starts at once (within the sound's next buffer) */
static void ch_play(int idx, int b, double t, int rec)
{
    static const double GAP[PM_COUNT] = { 0, 0.09, 0.045, 0.018, 0, 0, 0, 0, 0, 0 };
    MdEngine *E;
    double now, hold = 960, gap;
    int k, n, inv, follow_said = 0;
    Chord c;
    if (!app.player) { scr_toast("No sound", t); return; }
    CH.cur_change = ch_change_now();
    ch_make(idx, CH.cur_change, &c);
    n = ch_voice(&c, CH.notes, &inv, 1);
    CH.cur = c; CH.cur_inv = inv; CH.have_cur = 1; CH.nnotes = n;
    CH.btn = b; CH.btn_idx = idx;
    gap = GAP[CH.mode];
    if (CH.part == 1 && gap == 0) gap = 0.015;   /* a guitar always strums, if quickly */
    app_lock();
    E = md_player_engine(app.player);
    if (CH.tag) { tk_off(CH.tag, md_time(E) + 0.005); md_release_tag(E, CH.tag, 0.03f); }   /* the last chord gives way */
    if (++CH.tagn <= 0) CH.tagn = 1;
    CH.tag = CH.tagn;
    now = md_time(E) + 0.005;
    tk_chord(&c, now);
    if (S.have && S.ps.band_on) {   /* the band follows it (Build 6.3), if Band style says so */
        MdBand *BD = md_player_band_get(app.player);
        MdBandSet q;
        MdBandInfo bi0;
        md_band_get(BD, &q);
        if (q.follow) {
            md_band_info(BD, &bi0);
            md_band_follow_chord(BD, c.root, c.iv, c.n);
            if (!bi0.prog[0]) follow_said = 1;
        }
    }
    CH.t_on = now; CH.rel_wait = 0;
    CH.arp = 0;
    if (CH.mode >= PM_UP && CH.mode <= PM_REPEAT) {
        CH.arp = 1; CH.arp_t = now; CH.arp_i = 0; CH.arp_last = -1;
        CH.arp_grid = 0;
        if (S.have && S.ps.running && app.bpm > 20) { CH.arp_grid = 1; CH.grid0 = S.ps.next_time - (S.ps.step & 15) * (60.0 / app.bpm / 4.0); }
    } else {
        md_note_tag(E, CH.tag);
        if (CH.part == 4) ch_note(app.player, CSC[CH.scale % NCSCALE][c.deg] + 53 + (CH.key - 5 + 12) % 12 + (c.hi ? 12 : 0) + 12 * CH.oct, hold, now);
        else for (k = 0; k < n; k++) ch_note(app.player, CH.notes[k], hold, now + k * gap);
        md_note_tag(E, 0);
    }
    app_unlock();
    if (follow_said) scr_toast("The band follows your chords", t);
    if (CH.arp) ch_tick();
    (void)rec;
    scr_ver++;
}

/* L2's inversion or R2's octave changed: the chord that's sounding is played again so it's heard */
static void ch_replay(double t)
{
    if (CH.btn >= 0 && CH.btn_idx >= 0) ch_play(CH.btn_idx, CH.btn, t, 0);
}

/* leaving the screen: everything stops (a drone too) */
static void ch_leave(void)
{
    if (CH.tag) ch_stop(0.08f);
    ch_notes_off();
    CH.r1 = CH.r2 = CH.l2 = 0; CH.js_pend = 0;
    memset(CH.held, 0, sizeof CH.held); memset(CH.js_ok, 0, sizeof CH.js_ok);
    if (TK.on) {   /* recording: it stops, and the take is kept (nothing played is lost) */
        tk_finish(g_tnow, 1);
        if (TK.have && !TK.kept) tk_keep(g_tnow);
        if (TK.have) tk_drop();
    } else tk_loop_stop();
    if (S.pop == 17) S.pop = 0;
}

/* ---- the settings panel (pop 16) ---- */
enum { CS_KEY, CS_SCALE, CS_OCT, CS_BTNS, CS_SOUND, CS_INST, CS_MODE, CS_RATE, CS_VL, CS_SONG, CS_COUNT };
static void draw_chset(UiCanvas *c)
{
    Row r[CS_COUNT];
    char v[CS_COUNT][64];
    int bh = body_h(), i;
    for (i = 0; i < CS_COUNT; i++) v[i][0] = 0;
    snprintf(v[CS_KEY], 64, "%s " UI_LEFT UI_RIGHT, SHARP[CH.key % 12]);
    snprintf(v[CS_SCALE], 64, "%s " UI_LEFT UI_RIGHT, CSC_NAME[CH.scale % NCSCALE]);
    snprintf(v[CS_OCT], 64, "%s%d " UI_LEFT UI_RIGHT, CH.oct > 0 ? "+" : "", CH.oct);
    snprintf(v[CS_BTNS], 64, "%s " UI_LEFT UI_RIGHT, CH.nmode ? "Notes" : "Chords");
    snprintf(v[CS_SOUND], 64, "%s " UI_LEFT UI_RIGHT, CPART_NAME[CH.part]);
    snprintf(v[CS_INST], 64, "%.40s%s " UI_LEFT UI_RIGHT, ch_inst_name(), md_gm_code(CH.inst[CH.part]) >= MD_GM && app.gm && !md_gm_ready(md_gm_code(CH.inst[CH.part])) ? " (loading)" : "");
    snprintf(v[CS_MODE], 64, "%s " UI_LEFT UI_RIGHT, PM_NAME[CH.mode]);
    snprintf(v[CS_RATE], 64, "%s " UI_LEFT UI_RIGHT, CH.rate ? "1/16" : "1/8");
    snprintf(v[CS_VL], 64, "%s " UI_LEFT UI_RIGHT, CH.vl ? "On" : "Off");
    if (app.song) { char kn[32]; key_name(kn, sizeof kn); snprintf(v[CS_SONG], 64, "%s", kn); }
    else snprintf(v[CS_SONG], 64, "no song");
    r[CS_KEY] = row("Key", v[CS_KEY]); r[CS_SCALE] = row("Scale", v[CS_SCALE]); r[CS_OCT] = row("Octave", v[CS_OCT]);
    r[CS_BTNS] = row("Buttons play", v[CS_BTNS]); r[CS_BTNS].sub = "L2 tapped";
    r[CS_SOUND] = row("Sound", v[CS_SOUND]); r[CS_INST] = row("Instrument", v[CS_INST]); r[CS_MODE] = row("Play mode", v[CS_MODE]);
    r[CS_RATE] = row("Arp and repeat speed", v[CS_RATE]); r[CS_VL] = row("Voice leading", v[CS_VL]);
    r[CS_SONG] = row("Back to the song's key", v[CS_SONG]);
    r[CS_VL].sub = "closest inversion"; r[CS_MODE].sub = "for chords";
    list_panel(c, r, CS_COUNT, S.popsel, 3, 2, 314, bh - 4);
    hints(c, bh, UI_EM UI_TRU UI_TRD UI_EN " row|" UI_EM UI_TRL " " UI_TRR UI_EN " change|" UI_EM "Y" UI_EN " try it|" UI_EM "A" UI_EN " song's key|" UI_EM "B" UI_EN " back");
}
static void press_chset(int b, double t)
{
    int d = b == B_RIGHT ? 1 : b == B_LEFT ? -1 : 0, n, k, cur = 0;
    if (b == B_B || b == B_R2) { S.pop = 0; return; }
    if (b == B_UP) { S.popsel = CH.set_row = (S.popsel + CS_COUNT - 1) % CS_COUNT; return; }
    if (b == B_DOWN) { S.popsel = CH.set_row = (S.popsel + 1) % CS_COUNT; return; }
    if (b == B_Y) { if (CH.nmode) ch_note_play(0, B_Y, t); else ch_play(0, B_Y, t, 0); return; }   /* (let go of Y and it stops, as on the screen) */
    if (b == B_A && S.popsel == CS_SONG && app.song) {
        CH.key = ((g_inf.key % 12) + 12) % 12; CH.scale = ch_song_scale(); CH.nprev = 0;
        scr_toast("The song's key and scale", t);
        return;
    }
    if (!d) return;
    switch (S.popsel) {
    case CS_KEY: CH.key = (CH.key + d + 12) % 12; CH.nprev = 0; break;
    case CS_SCALE: CH.scale = (CH.scale + d + NCSCALE) % NCSCALE; CH.nprev = 0; break;
    case CS_OCT: CH.oct = clamp(CH.oct + d, -2, 2); CH.nprev = 0; break;
    case CS_BTNS: if (CH.tag) ch_stop(0.05f); ch_notes_off(); CH.nmode = !CH.nmode; break;
    case CS_SOUND: if (CH.tag) ch_stop(0.05f); CH.part = (CH.part + d + NCPART) % NCPART; ch_want(t); break;
    case CS_INST:
        n = ch_opts(CH.part);
        for (k = 0; k < n; k++) if (!strcmp(g_okey[k], CH.inst[CH.part])) cur = k;
        snprintf(CH.inst[CH.part], sizeof CH.inst[CH.part], "%s", g_okey[(cur + d + n) % n]);
        ch_want(t);
        break;
    case CS_MODE: if (CH.tag) ch_stop(0.05f); CH.mode = (CH.mode + d + PM_COUNT) % PM_COUNT; break;
    case CS_RATE: CH.rate = !CH.rate; break;
    case CS_VL: CH.vl = !CH.vl; CH.nprev = 0; break;
    default: break;
    }
}
void scr_chords_settings(void) { ch_init(); S.pop = 16; S.popsel = CH.set_row; scr_ver++; }

/* ---- the screen ---- */
/* a face button's tile: its button, its numeral (or the note's place in the scale) and its chord or note in this key,
   lit while it sounds; R1 held shows the other four */
static void ch_tile(UiCanvas *c, int x, int y, int w, int h, int k, int lit)
{
    Chord ch;
    char nm[16], rn[16];
    int f, tw, bw, idx = k + (CH.r1 ? 4 : 0);
    const char *lab = CB_LAB[k];
    if (CH.nmode) {
        static const char *const ORD[8] = { "1st", "2nd", "3rd", "4th", "5th", "6th", "7th", "8th" };
        int m = ch_note_m(idx, 0);
        snprintf(nm, sizeof nm, "%s", SHARP[((m % 12) + 12) % 12]);
        snprintf(rn, sizeof rn, "%s", ORD[idx]);
    } else {
        ch_make(idx, ch_change_now(), &ch);
        snprintf(nm, sizeof nm, "%s", ch.name); snprintf(rn, sizeof rn, "%s", ch.roman);
    }
    if (lit) ui_round(c, x, y, w, h, 3, C_AMBER); else panel(c, x, y, w, h, CH.r1 ? C_ACTIVE : C_PANEL);
    bw = 11;
    ui_round(c, x + 3, y + 3, bw, 11, 4, C_BADGE);
    ui_text(c, x + 3 + (bw - ui_text_w(F_B8B, lab) + 1) / 2, y + 3 + dy(F_B8B, 11), F_B8B, C_GOLD, lab);
    ui_text_fit(c, x + 17, y + 3 + dy(F_B9B, 11), w - 20, F_B9B, lit ? C_DARK : C_DIM, rn);
    f = ui_text_w(F_B13B, nm) <= w - 6 ? F_B13B : F_B11B;
    tw = ui_text_w(f, nm);
    if (tw > w - 6) tw = w - 6;
    ui_text_fit(c, x + (w - tw) / 2, y + h - ui_lh(f) - 1, w - 6, f, lit ? C_DARK : C_CREAM, nm);
}
/* the joystick: its eight directions round the middle, each with the change it gives, lit while held */
static void ch_joystick(UiCanvas *c, int cx, int y0, int cw, int chh, int gp)
{
    int k, dir = ch_js_dir();
    for (k = 0; k < CX_COUNT; k++) {
        int x = cx - cw / 2 + CX_DX[k] * (cw + gp), y = y0 + (CX_DY[k] + 1) * (chh + gp), on = k == dir;
        const char *lab = CH.nmode ? NX_SHORT[k] : CX_SHORT[k];
        int tw = ui_text_w(F_B9B, lab);
        if (on) ui_round(c, x, y, cw, chh, 3, C_AMBER); else panel(c, x, y, cw, chh, C_PANEL);
        ui_text_fit(c, x + (cw - (tw < cw - 4 ? tw : cw - 4)) / 2, y + (chh - ui_lh(F_B9B)) / 2, cw - 4, F_B9B, on ? C_DARK : C_DIM, lab);
    }
    {   /* the middle: what the joystick gives now */
        const char *mid = dir >= 0 ? (CH.nmode ? NX_SHORT[dir] : CX_SHORT[dir]) : CH.nmode ? "as is" : "plain";
        int x = cx - cw / 2, y = y0 + chh + gp, tw = ui_text_w(F_B9B, mid);
        ui_frame(c, x, y, cw, chh, 1, C_EDGE);
        ui_text_fit(c, x + (cw - (tw < cw - 4 ? tw : cw - 4)) / 2, y + (chh - ui_lh(F_B9B)) / 2, cw - 4, F_B9B, dir >= 0 ? C_AMBER : C_FAINT, mid);
    }
}
static void draw_chords(UiCanvas *c, double t)
{
    int bh = body_h(), k, tw = 48, th2 = 30, gp = 3, cy0 = 84, lx = 80, rx = 240, held = 0;
    char l1[96], l2[120];
    (void)t;
    ch_init();
    if (S.pop == 16) { draw_chset(c); return; }
    for (k = 0; k < 4; k++) held += CH.ntag[CB_BTN[k]] != 0;
    /* the chord (or note): its name large, its numeral and inversion under it */
    panel(c, 3, 2, 314, 76, C_PANEL);
    if (CH.nmode && CH.have_note) {
        char nn[8];
        ch_note_name(CH.note_m, nn, sizeof nn);
        dtx_c(c, 60, 200, 6, F_B26B, 32, held ? C_CREAM : C_DIM, nn);
        snprintf(l1, sizeof l1, "%s %s " UI_MID " %d held", SHARP[CH.key % 12], CSC_SAY[CH.scale % NCSCALE], held);
    } else if (!CH.nmode && CH.have_cur) {
        Chord now = CH.cur;
        dtx_c(c, 60, 200, 6, F_B26B, 32, CH.btn >= 0 ? C_CREAM : C_DIM, now.name);
        snprintf(l1, sizeof l1, "%s " UI_MID " %s", now.roman, INV_NAME[CH.cur_inv & 3]);
    } else {
        dtx_c(c, 60, 200, 6, F_B26B, 32, C_DIM, CH.nmode ? "Notes" : "Chords");
        snprintf(l1, sizeof l1, "Y X A B: %s of %s %s", CH.nmode ? "notes" : "chords", SHARP[CH.key % 12], CSC_SAY[CH.scale % NCSCALE]);
    }
    dtx_c(c, 60, 200, 40, F_B10S, 12, C_DIM, l1);
    /* the sound, as L2 + the D-pad changes it (lit while L2 is held) */
    snprintf(l2, sizeof l2, "%s " UI_MID " %.26s%s", CPART_NAME[CH.part], ch_inst_name(),
             md_gm_code(CH.inst[CH.part]) >= MD_GM && app.gm && !md_gm_ready(md_gm_code(CH.inst[CH.part])) ? " (loading)" : "");
    if (!CH.nmode) { size_t ln = strlen(l2); snprintf(l2 + ln, sizeof l2 - ln, " " UI_MID " %s", PM_NAME[CH.mode]); }
    if (CH.l2) { int w = ui_text_w(F_B10S, l2) + 12; if (w > 306) w = 306; ui_round(c, 160 - w / 2, 58, w, 14, 3, C_MAROON); }
    dtx_c(c, 10, 300, 58, F_B10S, 14, CH.l2 ? C_CREAM : C_GOLD, l2);
    {   /* Chords or Notes (left), the octave and inversion (right) */
        const char *md = CH.nmode ? "Notes" : "Chords";
        int w = ui_text_w(F_B10B, md) + 10;
        panel_label(c, 9, 5, "PLAYS");
        ui_round(c, 8, 18, w, 15, 3, CH.nmode ? C_MAROON : C_ACTIVE);
        dtx(c, 13, 18, F_B10B, 15, C_CREAM, md);
        dtx(c, 9, 35, F_B9B, 11, C_DIM, "L2 tapped swaps");
        panel_label(c, 266, 5, "OCTAVE");
        snprintf(l1, sizeof l1, "%s%d", CH.oct > 0 ? "+" : "", CH.oct);
        dtx_r(c, 311, 18, F_B13B, 15, C_CREAM, l1);
        if (CH.nmode) {}
        else if (CH.vl) dtx_r(c, 311, 35, F_B9B, 11, C_DIM, "voice leading");
        else { snprintf(l1, sizeof l1, "inv. %d", CH.inv); dtx_r(c, 311, 35, F_B9B, 11, C_DIM, l1); }
    }
    if (TK.on || TK.have) {   /* recording: a red chip and the chords so far; a take waiting: Start for it */
        if (TK.on) snprintf(l1, sizeof l1, UI_DOT " REC " UI_MID " %d %s", CH.nmode ? TK.n : CH.rec_n, CH.nmode ? (TK.n == 1 ? "note" : "notes") : CH.rec_n == 1 ? "chord" : "chords");
        else snprintf(l1, sizeof l1, "TAKE %s " UI_MID " %d bar%s " UI_MID " Start", TK.kept ? "KEPT" : "WAITING", TK.bars, TK.bars == 1 ? "" : "s");
        k = ui_text_w(F_B10B, l1) + 10;
        ui_round(c, 160 - k / 2, cy0 - 3 + 0, k, 13, 3, TK.on ? C_RED : C_AMBER);
        dtx(c, 165 - k / 2, cy0 - 3, F_B10B, 13, C_DARK, l1);
    }
    /* the joystick (the D-pad) on the left, the face buttons as a diamond on the right */
    ch_joystick(c, lx, cy0 + 14, tw, th2, gp);
    for (k = 0; k < 4; k++) {
        static const int DX[4] = { -1, 0, 1, 0 }, DY[4] = { 0, -1, 0, 1 };   /* Y left, X top, A right, B bottom */
        int x = rx - tw / 2 + DX[k] * (tw + gp), y = cy0 + 14 + (DY[k] + 1) * (th2 + gp), b = CB_BTN[k];
        ch_tile(c, x, y, tw, th2, k, CH.nmode ? CH.ntag[b] != 0 && !CH.nrel[b] : CH.btn == b);
    }
    {   const char *lo = CH.nmode ? "1-4" : "I-IV", *hi = CH.nmode ? "R1: 5-8" : "R1: V-I";
        dtx_c(c, rx - tw / 2, tw, cy0 + 14 + th2 + gp + 3, F_B9B, 11, CH.r1 ? C_AMBER : C_FAINT, CH.r1 ? hi : lo);
        dtx_c(c, rx - tw / 2, tw, cy0 + 14 + th2 + gp + 15, F_B9B, 11, C_FAINT, CH.r1 ? "" : hi); }
    hints(c, bh, CH.nmode ? UI_EM "YXAB" UI_EN " notes|" UI_EM "R1" UI_EN " 5-8|" UI_EM UI_PAD UI_EN " #b 8ve|" UI_EM "L2" UI_EN " sound|" UI_EM "R2" UI_EN " oct/set|" UI_EM "Start" UI_EN " rec"
                 : UI_EM "YXAB" UI_EN " chords|" UI_EM "R1" UI_EN " V-I|" UI_EM UI_PAD UI_EN " change|" UI_EM "L2" UI_EN " sound|" UI_EM "R2" UI_EN " oct/set|" UI_EM "Start" UI_EN " rec");
}
/* the take's pop-up (17): loop it, keep it, its chords to Compose, record again, throw it away */
enum { TP_LOOP, TP_KEEP, TP_COMPOSE, TP_AGAIN, TP_DROP, TP_COUNT };
static void draw_take_pop(UiCanvas *c)
{
    Row r[TP_COUNT];
    char v[TP_COUNT][64];
    int bh = body_h(), w = 300, h, k;
    for (k = 0; k < TP_COUNT; k++) v[k][0] = 0;
    r[TP_LOOP] = row(tk_looping() ? "Stop it going round" : "Play it round", NULL);
    r[TP_KEEP] = row(TK.kept ? "Kept" : "Keep it: a catch, on a free pad", NULL);
    r[TP_COMPOSE] = row("Its chords into Compose", NULL);
    r[TP_AGAIN] = row(S.sure == 34 ? "Sure? It isn't kept. A again" : "Record another take", NULL);
    r[TP_DROP] = row(S.sure == 35 ? "Sure? It isn't kept. A again" : "Throw it away", NULL);
    snprintf(v[TP_LOOP], 64, "with what's playing");
    if (TK.kept) snprintf(v[TP_KEEP], 64, "as \"%.40s\"", TK.kept_name);
    snprintf(v[TP_COMPOSE], 64, "%d chord%s, a bar each", TK.nc, TK.nc == 1 ? "" : "s");
    for (k = 0; k < TP_COUNT; k++) if (v[k][0]) r[k].v = v[k];
    h = scr_box_title_h() + TP_COUNT * scr_row_h() + 8;
    {   char ttl[64]; snprintf(ttl, sizeof ttl, "Your take " UI_MID " %d bar%s " UI_MID " %d notes", TK.bars, TK.bars == 1 ? "" : "s", TK.n);
        scr_box(c, (320 - w) / 2, (bh - h) / 2, w, h, ttl); }
    scr_rows(c, r, TP_COUNT, S.popsel, (320 - w) / 2 + 5, (bh - h) / 2 + scr_box_title_h() + 1, w - 12, h - scr_box_title_h() - 4);
    hints(c, bh, UI_EM UI_TRU UI_TRD UI_EN " row|" UI_EM "A" UI_EN " do it|" UI_EM "B" UI_EN " close (Start brings it back)");
}
static void press_take_pop(int b, double t)
{
    if (b == B_UP) { S.popsel = (S.popsel + TP_COUNT - 1) % TP_COUNT; S.sure = 0; return; }
    if (b == B_DOWN) { S.popsel = (S.popsel + 1) % TP_COUNT; S.sure = 0; return; }
    if (b == B_B || b == B_START) { S.pop = 0; S.sure = 0; return; }
    if (b != B_A) return;
    switch (S.popsel) {
    case TP_LOOP: tk_loop(t); break;
    case TP_KEEP: tk_keep(t); break;
    case TP_COMPOSE: tk_to_compose(t); break;
    case TP_AGAIN:
        if (!TK.kept && S.sure != 34) { S.sure = 34; return; }
        S.sure = 0; S.pop = 0; tk_start(t);
        break;
    case TP_DROP:
        if (!TK.kept && S.sure != 35) { S.sure = 35; return; }
        S.sure = 0; S.pop = 0; scr_toast(TK.kept ? "Closed (it's still in Catches)" : "Thrown away", t); tk_drop();
        break;
    default: break;
    }
}
/* a face button: its chord, or its note in Notes mode (R1 held: the next four) */
static void ch_face(int k, int b, double t)
{
    int idx = k + (CH.r1 ? 4 : 0);
    if (CH.nmode) { ch_note_play(idx, b, t); return; }
    if (CH.mode == PM_DRONE && CH.tag && CH.btn_idx == idx) { ch_stop(0.25f); return; }   /* the drone's own button again: off */
    ch_play(idx, b, t, 1);
}
/* L2 held + the D-pad: Up/Down the sound (Pad, Guitar ...), Left/Right its instrument (the synth ones, then all 128
   sampled ones); its name shows on the screen */
static void ch_sound_step(int part_d, int inst_d, double t)
{
    char m[96];
    if (part_d) { if (CH.tag) ch_stop(0.05f); ch_notes_off(); CH.part = (CH.part + part_d + NCPART) % NCPART; }
    if (inst_d) {
        int n = ch_opts(CH.part), k, cur = 0;
        for (k = 0; k < n; k++) if (!strcmp(g_okey[k], CH.inst[CH.part])) cur = k;
        snprintf(CH.inst[CH.part], sizeof CH.inst[CH.part], "%s", g_okey[(cur + inst_d + n) % n]);
    }
    ch_want(t);
    snprintf(m, sizeof m, "%s: %.60s", CPART_NAME[CH.part], ch_inst_name());
    scr_toast(m, t);
    scr_ver++;
}
static void press_chords(int b, double t)
{
    int k;
    ch_init();
    if (b >= 0 && b < B_COUNT) {
        CH.held[b] = 1;
        if (b <= B_RIGHT) CH.js_ok[b] = !S.pop && !CH.l2 && !CH.r2;   /* with L2 or R2 it's the sound or the octave, not the joystick */
    }
    if (S.pop == 16) { press_chset(b, t); return; }
    if (S.pop == 17) { press_take_pop(b, t); return; }
    if (b == B_R1) { CH.r1 = 1; scr_ver++; return; }
    if (b == B_R2) { CH.r2 = 1; CH.r2_used = 0; CH.r2_t0 = t; return; }
    if (b == B_L2) { CH.l2 = 1; CH.l2_used = 0; CH.l2_t0 = t; scr_ver++; return; }
    if (b <= B_RIGHT && CH.l2) {
        CH.l2_used = 1;
        ch_sound_step(b == B_UP ? -1 : b == B_DOWN ? 1 : 0, b == B_LEFT ? -1 : b == B_RIGHT ? 1 : 0, t);
        return;
    }
    if (b <= B_RIGHT && CH.r2) {
        char m[96];
        CH.r2_used = 1;
        if (b == B_UP || b == B_DOWN) {
            int o = clamp(CH.oct + (b == B_UP ? 1 : -1), -2, 2);
            if (o == CH.oct) { scr_toast(b == B_UP ? "As high as it goes (+2)" : "As low as it goes (-2)", t); return; }
            CH.oct = o; CH.nprev = 0;
            snprintf(m, sizeof m, "Octave %s%d", o > 0 ? "+" : "", o); scr_toast(m, t);
            if (!CH.nmode) ch_replay(t);
        } else if (CH.nmode) scr_toast("Inversions are for chords", t);
        else if (CH.vl) scr_toast("Voice leading picks the inversion (turn it off in Chord settings: R2 tapped)", t);
        else {
            CH.inv = (CH.inv + (b == B_RIGHT ? 1 : 2)) % 3;
            if (CH.btn >= 0) ch_replay(t); else { snprintf(m, sizeof m, "Chords in %s", INV_NAME[CH.inv]); scr_toast(m, t); }
        }
        return;
    }
    if (b <= B_RIGHT) {   /* the joystick moved: a chord sounding is played again with the change, once it settles */
        if (!CH.nmode && CH.btn >= 0) { CH.js_pend = 1; CH.js_t = t; }
        scr_ver++;
        return;
    }
    if ((k = ch_btn_index(b)) >= 0) { ch_face(k, b, t); return; }
    if (b == B_START) { ch_rec_toggle(t); return; }
}
static void release_chords(int b, double t)
{
    int was;
    if (b < 0 || b >= B_COUNT) return;
    CH.held[b] = 0;
    if (b <= B_RIGHT) {   /* the joystick let go of (back to the plain chord) */
        was = CH.js_ok[b]; CH.js_ok[b] = 0;
        if (was && !CH.nmode && CH.btn >= 0) { CH.js_pend = 1; CH.js_t = t; }
        scr_ver++;
        return;
    }
    if (b == B_R1) { CH.r1 = 0; scr_ver++; return; }
    if (b == B_R2 && CH.r2) {
        CH.r2 = 0;
        if (!CH.r2_used && t - CH.r2_t0 < 0.5) scr_chords_settings();
        scr_ver++;
        return;
    }
    if (b == B_L2 && CH.l2) {   /* L2 tapped alone: chords or notes */
        CH.l2 = 0;
        if (!CH.l2_used && t - CH.l2_t0 < 0.5 && S.pop != 16 && S.pop != 17) {
            if (CH.tag) ch_stop(0.08f);
            ch_notes_off();
            CH.nmode = !CH.nmode;
            scr_toast(CH.nmode ? "Notes: Y X A B (and R1) play the scale's notes" : "Chords: Y X A B (and R1) play chords", t);
        }
        scr_ver++;
        return;
    }
    if (CH.nmode && ch_btn_index(b) >= 0) { ch_note_let_go(b); return; }
    if (b == CH.btn && CH.mode != PM_DRONE) ch_let_go(CPART_REL[CH.part]);
}
int scr_no_repeat(int s) { return s == S_CHORDS && S.pop != 16 && S.pop != 17 && !CH.l2; }   /* (L2 held: the D-pad steps through the sounds) */
/* L2/R2 held go on turning (Build 6.2): only where they turn a knob, a fader, the tempo or the volume */
int scr_repeat_ok(int s, int b)
{
    if (b != B_L2 && b != B_R2) return 0;
    if ((s == S_PADS || s == S_COMPOSE) && S.pop == 20) return fxp_repeat_ok(b);   /* the Effects page's settings */
    switch (s) {
    case S_PADS: return S.pop == 1 && (S.popsel < 7 || S.popsel == PS_VOL);   /* Edit pad: its knobs and volume */
    case S_BAND: return (S.pop == 12 && ((S.popsel >= PI_KNOB && S.popsel < PI_KNOB + PK_COUNT) || S.popsel == PI_VOL))
                     || (S.pop == 13 && S.popsel < FX_GATE)   /* Part sound's knobs and level; Band effects */
                     || (S.pop == 18 && (S.popsel == BY_BLEND || S.popsel == BY_SURPRISE || S.popsel == BY_MEMORY));   /* Band style */
    case S_SETTINGS: return S.pop == 0 && S.setup_row == SET_TEMPO;
    case S_DRUMS: return S.pop == 0 && (S.dm.row == 0 || S.dm.row == 3);   /* the tempo and the volume */
    case S_MEDIA: return 1;   /* the volume */
    default: return 0;
    }
}


void scr_draw(UiCanvas *c, int s, double t)
{
    tick(t);
    ui_fill(c, 0, 0, 320, 240 - scr_top_h(), C_BG);
    if ((s == S_PADS || s == S_COMPOSE) && S.pop == 20 && fxp_is_open()) {   /* the Effects page (Build 6.6) */
        char h[200];
        fxp_draw(c, t, body_h(), h, sizeof h);
        hints(c, body_h(), h);
        return;
    }
    if (s == S_PADS && S.pop == 1) { draw_padfx(c); return; }
    if (s == S_PADS && S.pop == 10) { draw_fit(c); return; }
    if (s == S_SONG && S.pop >= 7) { draw_cells(c); return; }
    if (s == S_BAND && S.pop == 12) { draw_partsound(c); return; }
    if (s == S_BAND && S.pop == 13) { draw_bandfx(c); return; }
    if (s == S_BAND && S.pop == 14) { draw_snd_list(c); return; }
    switch (s) {
    case S_PADS: draw_pads(c); break;
    case S_BAND: draw_band(c, t); if (S.pop == 18) draw_bstyle_pop(c); break;
    case S_CATCHES: draw_catches(c); break;
    case S_SONG: draw_song(c); break;
    case S_COMPOSE: draw_compose(c, t); break;
    case S_DRUMS: draw_drums(c, t); break;
    case S_SETTINGS: draw_settings(c, t); break;
    case S_MEDIA: draw_media(c, t); break;
    case S_CHORDS: draw_chords(c, t); break;
    default: break;
    }
}

int scr_anim(int s, double t)
{
    tick(t);
    if ((s == S_PADS || s == S_COMPOSE) && S.pop == 20 && fxp_is_open()) { int k = fxp_anim(t); return k >= 0 ? k : (int)(t * 4); }   /* the pictures; the load */
    switch (s) {
    case S_PADS: return S.have && (S.ps.running || S.ps.pads_queued) ? S.mtick : -1;   /* waiting, playing, the meters (20 a second) */
    case S_CATCHES: return S.have ? S.ps.listening + 1 : -1;
    case S_SONG: return S.have && S.ps.song_on ? S.ps.item * 2 + 1 : 0;
    case S_SETTINGS: return S.pop == 3 ? -1 : (int)(t / 30);   /* the battery */
    case S_BAND: return S.have && S.ps.band_on ? S.mtick : -1;   /* the meters (20 a second) */
    case S_COMPOSE: return (S.have && S.ps.listening == MD_SCRATCH ? (int)floor(S.heard) + 1 : 0) * 2 + (S.comp.flash >= 0);
    case S_DRUMS: return S.have && S.dm.st.on ? (int)floor(S.heard) * 8 + S.dm.st.queued + 1 : S.dm.st.on ? 1 : -1;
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
    if (s == S_SONG && S.pop == 4) draw_songs_pop(c);
    if (s == S_SONG && S.pop == 3) draw_master_pop(c);
    if (s == S_SONG && S.pop == 6) draw_sec_pop(c);
    if (s == S_SONG && S.pop == 8) draw_cells_pop(c);
    if (s == S_SONG && S.pop == 9) draw_swap_pop(c);
    if (s == S_COMPOSE && S.pop == 11) draw_comp_pop(c);
    if (s == S_COMPOSE && S.pop == 15 && ED.on) draw_ed_pop(c);
    if (s == S_COMPOSE && S.pop == 19) draw_q_pop(c);
    if (s == S_CHORDS && S.pop == 17) draw_take_pop(c);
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
    case S_CHORDS: press_chords(b, t); break;
    default: break;
    }
    scr_ver++;
}

void scr_release(int s, int b, double t)
{
    if (s == S_CHORDS) { release_chords(b, t); return; }
    if (s == S_COMPOSE && b == B_R2 && S.comp.r2) {   /* R2 let go of: the next length, if it didn't delete */
        S.comp.r2 = 0;
        if (!S.comp.r2_used) S.comp.len = S.comp.len >= 16 ? 1 : S.comp.len * 2;
        scr_ver++;
        return;
    }
    if (s == S_COMPOSE && HOLD.on && b == HOLD.btn) { hold_end(t); return; }
    if (s == S_SETTINGS && S.pop == 3 && b >= 0 && b < B_COUNT) { S.btn_held[b] = 0; scr_ver++; }
}

/* the part being composed, for the menu */
int scr_comp_part(void) { return S.comp.part; }
void scr_comp_set_part(int p) { S.comp.part = (p % NPART + NPART) % NPART; CP.dset = 0; scr_ver++; }
const char *scr_part_name(int p) { return PARTS[(p % NPART + NPART) % NPART]; }
