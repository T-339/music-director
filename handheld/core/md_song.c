/* md_song.c: the song player (see md_song.h). Each part names the web app function it follows. */
#include "md_song.h"
#include "md_band.h"
#include "md_internal.h"
#include "md_json.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define NLANE 8              /* drums, bass, pad, arp, guitar, lead, rise, acoustic (MdLayer order) */
#define NPAD 16
#define MAXSEC 8
#define MAXIVS 8

enum { K_KICK, K_SNARE, K_HAT, K_CRASH, K_TOM, K_BASS, K_PAD, K_ARP, K_STRUM, K_PC, K_PLUCK, K_MEL, K_NONE };
static const char *kind_names[] = { "kick", "snare", "hat", "crash", "tom", "bass", "pad", "arp", "strum", "pc", "pluck", "mel" };
#define IS_DRUM(k) ((k) <= K_TOM)
enum { F_OPEN = 1, F_MUTE = 2, F_UNDER = 4, F_HASV = 8 };
/* drum parts (DPART_NAMES) */
enum { P_I, P_A, P_B, P_FA, P_FB, P_E, P_NONE, NPART = 6 };
enum { OWN_KEEP, OWN_ARR, OWN_BOTH };
enum { TURN_OFF, TURN_END, TURN_EVERY };

/* a note in a catch, or a drum hit in a part (s: its step in the bar) */
typedef struct {
    int16_t rel, s, m;
    uint8_t kind, lane, flags, nivs;
    float d, v, lvl;
    int16_t snd;              /* its own sound (kit, pad sound, bass sound, instrument, or a power chord's sampled guitar tone; MD_GM/MD_GMD + n for
                                 a sampled one): -1 none, -2 not one we know */
    int8_t ivs[MAXIVS];
} Ev;
typedef struct { Ev *ev; int n; } EvList;

typedef struct {
    char *id, *name;
    int key, bars, st0, len;   /* loopOf(c): st0, len */
    int stars, stars_set;      /* c.stars (0..5), and whether the handheld changed them */
    int saved_set, keep_set;   /* the handheld put it on a pad (c.saved = true), or changed which layers it keeps */
    int gone, gone_set;        /* deleted on the handheld (md_song_delete_catch): off the shelf; not saved yet */
    int off, off_set;          /* deleted while pads play it: off the shelf (c.shelf = false), kept for those pads */
    double made;               /* c.made (ms since 1970), 0 if the catch doesn't say */
    unsigned keep;             /* bit per lane */
    int has[NLANE];            /* the catch has this layer (c.layers[lane]) */
    int order[NLANE], norder;  /* its layers in the order they were saved */
    EvList lane[NLANE];        /* sorted by rel */
    EvList turn[NLANE];        /* makeTurn: its turnaround bar, sorted by rel */
    /* the handheld's effects on each part (c.hhFx; milestone FX, the phone leaves them out): bit per lane that has some */
    MdFxChain fxc[NLANE]; unsigned fxc_on; int fxc_set;
    int notes_set;             /* its notes rewritten on the handheld (md_song_set_catch_notes): layers and loop saved */
} Clip;

typedef struct { int kit, pad, bass, mel; } Snd;   /* a pad's own sounds (p.snd), -1 where it has none */

typedef struct {
    int dm;                    /* a drum machine bar (x.dm) */
    int style;                 /* its style (x.style), -1 if we don't know it */
    int style_shuffle_x1000; int kit; EvList ev;
    int clip;                  /* secClip(sec, x.clipId), or -1 */
    int clip_global;           /* clipById(x.clipId): to see if the pad still holds it (old sections) */
    int src1;                  /* the catch it was recorded from (x.src), plus 1; 0 none: its effects follow that catch's */
    int lane, off, turn, pad;
    int has_fx_key;            /* x.fx !== undefined */
    int owner;                 /* its channel strip (snapKey), when it has settings */
    int has_fx; MdPadFx fx;
    int has_snd; Snd snd;
} Entry;
typedef struct { Entry *x; int n; } Bar;
typedef struct { char name; Bar *bars; int nbars; int clip0, nclips; } Section;

typedef struct { int clip, lane, has_fx; MdPadFx fx; int has_snd; Snd snd; int turn; } PadDef;
typedef struct { int chip, bar, part; } Edit;
typedef struct { EvList *bars; int n; } Part;

struct MdSong {
    /* st */
    MdSettings set;
    int key; float bpm; int brain;
    int groove; float swing, human;
    int launch;                /* st.launchQ: 0 loop, 1 bar, 2 now */
    /* catches, global then each section's own copies */
    Clip *clips; int nclips, nglobal;
    Section sec[MAXSEC]; int nsec;
    char order[65]; int norder;
    PadDef pads[NPAD];
    int pad_src[NPAD];         /* which entry of the backup's pads list is at each place now, after moves */
    int pad_fx_set[NPAD];      /* the handheld changed this pad's settings */
    int pad_set[NPAD];         /* the handheld put a catch on this pad (1, assignPad) or emptied it (2) */
    int pad_turn_set[NPAD];    /* the handheld changed this pad's turnaround (p.turn) */
    int turn_new;              /* st.turnNew !== false: a catch put on a pad gets a turnaround at the end */
    unsigned changes;          /* changes made on the handheld since loading */
    /* SONG.drums */
    int dr_on, dr_style, dr_kit, dr_intro, dr_fills, dr_end, dr_phrase, dr_own;
    float dr_vol;              /* the drum machine's own volume (SONG.drums.vol, 0-1.5; Build 6.4) */
    int sec_part[MAXSEC];      /* DR.secPart, -1 where not set */
    Edit *edits; int nedits;
    int mine[NPART];           /* DR.mine[part] is set */
    Part parts[NPART];         /* partBars for the chosen style */
    int nsnaps;                /* distinct pad settings in sections (each its own channel strip) */
    /* the backup's parts as loaded (numbers keep their text), for recording sections */
    MdJson *j_song;            /* SONG (music-director-song2): recorded sections are added to it */
    MdJson *j_clips, **j_clip; /* the shelf, and each catch's own object (by global index) */
    MdJson *j_pads;            /* the pads list; j_pad_fx and j_pad_snd follow the pads when they move */
    const MdJson *j_pad_fx[NPAD], *j_pad_snd[NPAD];
    int nclips_cap;            /* room in clips */
    int song_changed;          /* sections were recorded on the handheld */
    int band_changed;          /* the band's energy, feel or levels were changed on the handheld (md_song_set_band) */
    int bstyle_set;                    /* st.bandStyle (the handheld's, Build 6.3): written once changed */
    MdMaster master; int master_set;   /* st.master: the handheld's mastering (md_player_set_master); written once changed */
    int sound_changed;         /* the band's sounds or effects were changed (md_song_set_sound) */
    unsigned char lay_set[8];  /* which parts' shaping changed */
    int rec_loops;             /* st.recLoops: how many loops a recording takes (0: until stopped) */
    char cur;                  /* SONG.cur: the section chosen */
    /* the cell editor's "Undo the last change" (SONG_UNDO in js/31-song-edit.js): one section as it was */
    char undo_name;            /* 0: nothing to undo */
    Section undo_sec;
    MdJson *undo_bars, *undo_clips;
    /* catches made on the handheld (fitted or composed), in the order made: their place in clips and their own
       object for the shelf. One may be pending (a fitting being listened to: not on the shelf yet, never saved). */
    int *xclip; MdJson **xjson; int nx, xcap, xpend;
    MdJson *pad_own[NPAD];     /* settings the handheld gave a pad ({fx, snd}): j_pad_fx and j_pad_snd point into it */
    int pad_fit_set[NPAD];     /* the handheld changed the pad's catch, layer, fx and snd together (a fitting) */
    double saved_ms, now_ms;   /* the backup's "saved" time, and now on the same clock (md_song_set_clock) */
    struct FitState *fit;      /* a fitting being listened to, or NULL */
    int scratch;               /* the composition being written (its place in clips), or -1 */
    char scale[16];            /* st.scale */
    MdBandSet band;            /* the band's settings (st) */
    MdPadFx lay_fx[8];         /* st.layFx: each band layer's channel strip */
};

/* ================================================================ names and sounds */

static int find_name(const char *const *names, int n, const char *s)
{
    int i;
    if (!s) return -1;
    for (i = 0; i < n; i++) if (!strcmp(names[i], s)) return i;
    return -1;
}

/* sampled sounds ('gm:N', 'gmd:N'): MD_GM + N and MD_GMD + N (md_gm.c plays them, or their stand-ins) */
static int gm_num(const char *s, int drums)
{
    const char *p = drums ? "gmd:" : "gm:";
    size_t n = strlen(p);
    if (!s || strncmp(s, p, n)) return -1;
    return atoi(s + n);
}
static int inst_of(const char *s)      /* INST[name]: -1 none, -2 not an instrument */
{
    int n;
    if (!s || !*s) return -1;
    if ((n = gm_num(s, 0)) >= 0) return n < 128 ? MD_GM + n : -2;
    n = md_inst_from_name(s);
    return n >= 0 ? n : -2;
}
static int pad_of(const char *s)
{
    int n;
    if (!s || !*s) return -1;
    if ((n = gm_num(s, 0)) >= 0) return n < 128 ? MD_GM + n : MD_PAD_STRINGS;
    n = md_pad_from_name(s);
    return n >= 0 ? n : MD_PAD_STRINGS;    /* padNote plays strings for a name it doesn't know */
}
static int bass_of(const char *s)
{
    int n;
    if (!s || !*s) return -1;
    if ((n = gm_num(s, 0)) >= 0) return n < 128 ? MD_GM + n : MD_BASS_PICK;
    n = md_bass_from_name(s);
    return n >= 0 ? n : MD_BASS_PULSE;     /* 'octave' and the like: bassNote's default sound */
}
static int kit_of(const char *s)
{
    int n;
    if (!s || !*s) return -1;
    if ((n = gm_num(s, 1)) >= 0) return n < 128 ? MD_GMD + n : MD_KIT_GATED;
    n = md_kit_from_name(s);
    return n >= 0 ? n : MD_KIT_GATED;
}

/* ================================================================ drum styles (DRUM_STYLES in js/24-drums.js) */

typedef struct { const char *name; int kit, bpm; float shuffle; int intro, intro_n, end, end_n, fill_a, fill_b; const char *A[2][6]; const char *B[2][6]; } Style;
enum { IN_BUILD, IN_HITS, IN_COUNT };
enum { END_TAG, END_BIG, END_HIT };
enum { FL_ROLL, FL_TOMS, FL_KICKSNARE, FL_SNARE8, FL_STOP };
/* each bar: k kick, s snare, h closed hat, o open hat, c crash, t toms (NULL: none) */
#define BAR(k, s, h, o, c, t) { k, s, h, o, c, t }
#define NOBAR { 0, 0, 0, 0, 0, 0 }
static const char *style_keys[] = { "rock", "hard", "metal", "synthwave", "pop", "dance", "industrial", "hiphop", "funk", "bossa", "country", "shuffle", "ballad" };
static const Style STYLES[] = {
    { "Rock", MD_KIT_HEAVY, 118, 0, IN_BUILD, 2, END_TAG, 2, FL_ROLL, FL_TOMS,
      { BAR("x.......x.x.....", "....X.......X...", "x.x.x.x.x.x.x.x.", 0, 0, 0), NOBAR },
      { BAR("x.....x.x.x.....", "....X.......X..g", "..x.x.x...x.x.x.", "x.......x.......", 0, 0), NOBAR } },
    { "Hard rock", MD_KIT_HEAVY, 140, 0, IN_HITS, 2, END_BIG, 2, FL_KICKSNARE, FL_TOMS,
      { BAR("x.x...x.x.x...x.", "....X.......X...", "x.x.x.x.x.x.x.x.", 0, 0, 0), NOBAR },
      { BAR("x.x.x.x.x.x.x.x.", "....X.......X...", 0, 0, "x.......x.......", 0), NOBAR } },
    { "Metal", MD_KIT_HEAVY, 160, 0, IN_COUNT, 1, END_BIG, 2, FL_TOMS, FL_ROLL,
      { BAR("x-x-x-x-x-x-x-x-", "....X.......X...", "x...x...x...x...", 0, 0, 0), NOBAR },
      { BAR("x.x.x.x.x.x.x.x.", "..X...X...X...X.", "x...x...x...x...", 0, "x...............", 0), NOBAR } },
    { "Synthwave", MD_KIT_GATED, 108, 0, IN_BUILD, 4, END_TAG, 2, FL_TOMS, FL_ROLL,
      { BAR("x.......x.......", "....X.......X...", "x.x.x.x.x.x.x.x.", 0, 0, 0), NOBAR },
      { BAR("x.....x.x.......", "....X.......X...", "xgxgxgxgxgxgxgxg", 0, 0, 0), NOBAR } },
    { "Pop", MD_KIT_GATED, 100, 0, IN_COUNT, 1, END_HIT, 1, FL_SNARE8, FL_ROLL,
      { BAR("x......x.x......", "....X.......X...", "x.x.x.x.x.x.x.x.", 0, 0, 0), NOBAR },
      { BAR("x..x..x.x.x.....", "....X.......X...", "x.x.x.x.x.x.x...", "..............x.", 0, 0), NOBAR } },
    { "Four on the floor", MD_KIT_TIGHT, 126, 0, IN_BUILD, 4, END_HIT, 1, FL_ROLL, FL_STOP,
      { BAR("x...x...x...x...", "....x.......x...", 0, "..x...x...x...x.", 0, 0), NOBAR },
      { BAR("x...x...x...x...", "....x.......x...", "xg.gxg.gxg.gxg.g", "..x...x...x...x.", 0, 0), NOBAR } },
    { "Industrial", MD_KIT_INDUSTRIAL, 112, 0, IN_HITS, 2, END_BIG, 1, FL_KICKSNARE, FL_STOP,
      { BAR("x..x..x.x..x....", "....X.......X...", "x.x.x.x.x.x.x.x.", 0, 0, 0), NOBAR },
      { BAR("x.xx..x.x.xx..x.", "....X..g....X.g.", "xxxxxxxxxxxxxxxx", 0, 0, 0), NOBAR } },
    { "Hip hop", MD_KIT_TIGHT, 90, 0.35f, IN_COUNT, 1, END_HIT, 1, FL_STOP, FL_SNARE8,
      { BAR("x......x..x.....", "....X.......X...", "x.x.x.x.x.x.x.x.", 0, 0, 0), BAR("x.x....x..x..x..", "....X.......X...", "x.x.x.x.x.x.x.xx", 0, 0, 0) },
      { BAR("x..x...x..x.....", "....X..g....X..g", "xgxgxgxgxgxgxgxg", 0, 0, 0), NOBAR } },
    { "Funk", MD_KIT_HEAVY, 104, 0, IN_COUNT, 1, END_HIT, 1, FL_SNARE8, FL_TOMS,
      { BAR("x.....x...x.....", "....X..g.g..X..g", "xgxgxgxgxgxgxgxg", 0, 0, 0), NOBAR },
      { BAR("x.x...x...x..x..", ".g..X..g.g..X.g.", "xgxgxg.gxgxgxg.g", "......x.......x.", 0, 0), NOBAR } },
    { "Bossa nova", MD_KIT_BRUSHES, 130, 0, IN_COUNT, 1, END_TAG, 2, FL_SNARE8, FL_TOMS,
      { BAR("x..-x..-x..-x..-", "-..-..-...-.-...", "gggggggggggggggg", 0, 0, 0), NOBAR },
      { BAR("x..-x..-x..-x..-", "..-.-...-..-..-.", "gggggggggggggggg", 0, 0, 0), NOBAR } },
    { "Country train", MD_KIT_BRUSHES, 118, 0, IN_COUNT, 1, END_TAG, 2, FL_SNARE8, FL_ROLL,
      { BAR("x.......x.......", "g-g-X-g-g-g-X-g-", 0, 0, 0, 0), NOBAR },
      { BAR("x.......x.......", "....X.......X...", "x.x.x.x.x.x.x.x.", 0, 0, 0), NOBAR } },
    { "Blues shuffle", MD_KIT_HEAVY, 96, 0.66f, IN_COUNT, 1, END_TAG, 2, FL_TOMS, FL_SNARE8,
      { BAR("x.......x.......", "....X.......X...", "x.x.x.x.x.x.x.x.", 0, 0, 0), NOBAR },
      { BAR("x.....x.x.......", "....X.....g.X...", "x.x.x.x.x.x.x...", "..............x.", 0, 0), NOBAR } },
    { "Half-time ballad", MD_KIT_GATED, 80, 0, IN_COUNT, 1, END_HIT, 1, FL_SNARE8, FL_TOMS,
      { BAR("x.......x.x.....", "........X.......", "x.x.x.x.x.x.x.x.", 0, 0, 0), NOBAR },
      { BAR("x.....x.x.......", "........X.......", "x.x.x.x...x.x.x.", "........x.......", 0, 0), NOBAR } },
};
#define NSTYLE ((int)(sizeof STYLES / sizeof STYLES[0]))
static const int TOM_M[5] = { 45, 55, 50, 45, 40 };   /* TOM_M[1..4] */

/* a growing list of drum hits */
typedef struct { Ev *ev; int n, cap; } Grow;
static int grow_add(Grow *g, int s, int kind, float v, int open, int m)
{
    Ev *e;
    if (g->n >= g->cap) {
        int nc = g->cap ? g->cap * 2 : 32;
        Ev *ne = (Ev *)realloc(g->ev, sizeof(Ev) * (size_t)nc);
        if (!ne) return -1;
        g->ev = ne; g->cap = nc;
    }
    e = &g->ev[g->n++];
    memset(e, 0, sizeof *e);
    e->s = (int16_t)s; e->rel = (int16_t)s; e->kind = (uint8_t)kind; e->lane = MD_LAY_DRUMS; e->v = v; e->m = (int16_t)m; e->snd = -1;
    e->flags = (uint8_t)((open ? F_OPEN : 0) | F_HASV);
    return 0;
}
static EvList grow_done(Grow *g) { EvList l; l.ev = g->ev; l.n = g->n; return l; }
static void grow_copy(Grow *g, const EvList *src)
{
    int i;
    for (i = 0; i < src->n; i++) {
        if (g->n >= g->cap) { int nc = g->cap ? g->cap * 2 : 32; Ev *ne = (Ev *)realloc(g->ev, sizeof(Ev) * (size_t)nc); if (!ne) return; g->ev = ne; g->cap = nc; }
        g->ev[g->n++] = src->ev[i];
    }
}

/* parseBar */
static EvList parse_bar(const char *const spec[6])
{
    static const int kinds[6] = { K_KICK, K_SNARE, K_HAT, K_HAT, K_CRASH, K_TOM };
    Grow g = { 0, 0, 0 };
    int line, i;
    for (line = 0; line < 6; line++) {
        const char *p = spec[line];
        if (!p) continue;
        for (i = 0; i < 16 && p[i]; i++) {
            char ch = p[i];
            float v;
            if (ch == '.') continue;
            if (line == 5) { int t = ch - '0'; grow_add(&g, i, K_TOM, 0.8f, 0, t >= 1 && t <= 4 ? TOM_M[t] : 45); continue; }
            v = ch == 'X' ? 1.0f : ch == 'x' ? 0.8f : ch == '-' ? 0.55f : ch == 'g' ? 0.3f : 0.8f;
            grow_add(&g, i, kinds[line], v, line == 3, 0);
        }
    }
    return grow_done(&g);
}

/* fillBar(base, type): the first half of a bar of groove, then a fill */
static EvList fill_bar(const EvList *base, int type)
{
    Grow g = { 0, 0, 0 };
    int i, s;
    for (i = 0; i < base->n; i++) if (base->ev[i].s < 8 && base->ev[i].kind != K_CRASH) {
        if (g.n >= g.cap) { int nc = g.cap ? g.cap * 2 : 32; Ev *ne = (Ev *)realloc(g.ev, sizeof(Ev) * (size_t)nc); if (!ne) break; g.ev = ne; g.cap = nc; }
        g.ev[g.n++] = base->ev[i];
    }
    if (type == FL_ROLL) { grow_add(&g, 8, K_KICK, 0.9f, 0, 0); for (s = 8; s < 16; s++) grow_add(&g, s, K_SNARE, 0.35f + (s - 8) * 0.09f, 0, 0); }
    else if (type == FL_TOMS) {
        static const int n[8] = { 1, 1, 2, 2, 3, 3, 4, 4 };
        grow_add(&g, 8, K_KICK, 0.9f, 0, 0); grow_add(&g, 12, K_KICK, 0.8f, 0, 0);
        for (s = 0; s < 8; s++) grow_add(&g, 8 + s, K_TOM, 0.7f + s * 0.04f, 0, TOM_M[n[s]]);
    } else if (type == FL_KICKSNARE) { for (s = 8; s < 16; s++) grow_add(&g, s, s % 2 ? K_SNARE : K_KICK, s % 2 ? 0.55f + (s - 8) * 0.06f : 0.85f, 0, 0); }
    else if (type == FL_SNARE8) { grow_add(&g, 8, K_KICK, 0.9f, 0, 0); for (s = 8; s < 16; s += 2) grow_add(&g, s, K_SNARE, 0.55f + (s - 8) * 0.06f, 0, 0); grow_add(&g, 15, K_SNARE, 0.5f, 0, 0); }
    else if (type == FL_STOP) { grow_add(&g, 8, K_KICK, 1, 0, 0); grow_add(&g, 8, K_CRASH, 0.9f, 0, 0); grow_add(&g, 14, K_SNARE, 0.4f, 0, 0); grow_add(&g, 15, K_SNARE, 0.7f, 0, 0); }
    return grow_done(&g);
}

static void part_free(Part *p)
{
    int i;
    for (i = 0; i < p->n; i++) free(p->bars[i].ev);
    free(p->bars);
    p->bars = NULL; p->n = 0;
}
static int part_alloc(Part *p, int n)
{
    p->bars = (EvList *)calloc((size_t)(n > 0 ? n : 1), sizeof(EvList));
    p->n = n;
    return p->bars ? 0 : -1;
}

/* partBars(part) for the song's style (introBars, endingBars) */
static int build_parts(MdSong *s)
{
    const Style *S = &STYLES[s->dr_style];
    EvList A[2], B[2];
    int na = S->A[1][0] || S->A[1][1] ? 2 : 1, nb = S->B[1][0] || S->B[1][1] ? 2 : 1, b, k;
    for (k = 0; k < na; k++) A[k] = parse_bar(S->A[k]);
    for (k = 0; k < nb; k++) B[k] = parse_bar(S->B[k]);
    for (k = 0; k < NPART; k++) if (!s->mine[k]) part_free(&s->parts[k]);
    if (!s->mine[P_A]) { part_alloc(&s->parts[P_A], na); for (k = 0; k < na; k++) { Grow g = { 0, 0, 0 }; grow_copy(&g, &A[k]); s->parts[P_A].bars[k] = grow_done(&g); } }
    if (!s->mine[P_B]) { part_alloc(&s->parts[P_B], nb); for (k = 0; k < nb; k++) { Grow g = { 0, 0, 0 }; grow_copy(&g, &B[k]); s->parts[P_B].bars[k] = grow_done(&g); } }
    if (!s->mine[P_FA]) { part_alloc(&s->parts[P_FA], 1); s->parts[P_FA].bars[0] = fill_bar(&A[0], S->fill_a); }
    if (!s->mine[P_FB]) { part_alloc(&s->parts[P_FB], 1); s->parts[P_FB].bars[0] = fill_bar(&B[0], S->fill_b); }
    if (!s->mine[P_I]) {   /* introBars */
        Part *p = &s->parts[P_I];
        part_alloc(p, S->intro_n);
        for (b = 0; b < S->intro_n; b++) {
            int last = b == S->intro_n - 1;
            Grow g = { 0, 0, 0 };
            if (S->intro == IN_COUNT) {
                if (last) { for (k = 0; k < 16; k += 4) grow_add(&g, k, K_HAT, 0.75f, 0, 0); grow_add(&g, 14, K_SNARE, 0.4f, 0, 0); grow_add(&g, 15, K_SNARE, 0.6f, 0, 0); }
                else { grow_add(&g, 0, K_HAT, 0.75f, 0, 0); grow_add(&g, 8, K_HAT, 0.75f, 0, 0); }
                p->bars[b] = grow_done(&g);
            } else if (S->intro == IN_HITS) {
                grow_add(&g, 0, K_KICK, 1, 0, 0); grow_add(&g, 0, K_CRASH, 0.9f, 0, 0);
                if (last) { EvList base = grow_done(&g); p->bars[b] = fill_bar(&base, FL_TOMS); free(base.ev); }
                else { grow_add(&g, 8, K_KICK, 0.9f, 0, 0); grow_add(&g, 8, K_CRASH, 0.7f, 0, 0); p->bars[b] = grow_done(&g); }
            } else {   /* build: kick and hats first, then a roll in */
                const EvList *a = &A[b % na];
                if (last) p->bars[b] = fill_bar(a, FL_ROLL);
                else { for (k = 0; k < a->n; k++) if (a->ev[k].kind != K_SNARE) grow_copy(&g, &(EvList){ &a->ev[k], 1 }); p->bars[b] = grow_done(&g); }
            }
        }
    }
    if (!s->mine[P_E]) {   /* endingBars */
        Part *p = &s->parts[P_E];
        int n = S->end == END_HIT ? 1 : S->end_n;
        part_alloc(p, n);
        for (b = 0; b < n - 1; b++) {
            Grow g = { 0, 0, 0 };
            if (S->end == END_BIG) {
                static const int t[16] = { 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4 };
                grow_add(&g, 0, K_CRASH, 0.9f, 0, 0); grow_add(&g, 0, K_KICK, 1, 0, 0);
                for (k = 0; k < 16; k++) grow_add(&g, k, k % 4 == 0 ? K_KICK : K_TOM, 0.6f + k * 0.02f, 0, TOM_M[t[k]]);
            } else { grow_copy(&g, &A[b % na]); grow_add(&g, 0, K_CRASH, 0.85f, 0, 0); }
            p->bars[b] = grow_done(&g);
        }
        {
            Grow g = { 0, 0, 0 };
            grow_add(&g, 0, K_KICK, 1, 0, 0); grow_add(&g, 0, K_CRASH, 1, 0, 0); grow_add(&g, 0, K_SNARE, 0.9f, 0, 0);
            p->bars[n - 1] = grow_done(&g);
        }
    }
    for (k = 0; k < na; k++) free(A[k].ev);
    for (k = 0; k < nb; k++) free(B[k].ev);
    return 0;
}

/* ================================================================ loading */

static float fnum(const MdJson *o, const char *k, float def) { return (float)md_json_num(md_json_get(o, k), def); }

static int lane_index(const char *s) { int l = s ? md_layer_from_name(s) : -1; return l >= 0 && l < NLANE ? l : -1; }

/* one note of a catch */
static void load_event(const MdJson *j, int lane, Ev *e)
{
    const MdJson *ivs = md_json_get(j, "ivs"), *x;
    const char *kind = md_json_str(md_json_get(j, "kind"));
    int k = find_name(kind_names, K_NONE, kind);
    memset(e, 0, sizeof *e);
    e->kind = (uint8_t)(k < 0 ? K_NONE : k);
    e->lane = (uint8_t)lane;
    e->rel = (int16_t)md_json_num(md_json_get(j, "rel"), 0);
    e->m = (int16_t)floor(md_json_num(md_json_get(j, "m"), 0) + 0.5);
    e->d = fnum(j, "d", 1);
    if (md_json_is(md_json_get(j, "v"), MDJ_NUM)) { e->v = fnum(j, "v", 0.8f); e->flags |= F_HASV; } else e->v = 0.8f;
    e->lvl = fnum(j, "lvl", 0);
    if (md_json_truthy(md_json_get(j, "open"))) e->flags |= F_OPEN;
    if (md_json_truthy(md_json_get(j, "mute"))) e->flags |= F_MUTE;
    if (md_json_truthy(md_json_get(j, "under"))) e->flags |= F_UNDER;
    if (lane == MD_LAY_DRUMS || IS_DRUM(e->kind)) e->snd = (int16_t)kit_of(md_json_str(md_json_get(j, "kit")));
    else if (e->kind == K_PAD) e->snd = (int16_t)pad_of(md_json_str(md_json_get(j, "inst")));
    else if (e->kind == K_BASS) e->snd = (int16_t)bass_of(md_json_str(md_json_get(j, "style")));
    else if (e->kind == K_PC) { int g = md_gm_code(md_json_str(md_json_get(j, "tone"))); e->snd = (int16_t)(g >= MD_GM && g < MD_GM + 128 ? g : -1); }   /* e.tone */
    else e->snd = (int16_t)inst_of(md_json_str(md_json_get(j, "inst")));
    if (ivs && ivs->type == MDJ_ARR) {
        for (x = ivs->child; x && e->nivs < MAXIVS; x = x->next) e->ivs[e->nivs++] = (int8_t)md_json_num(x, 0);
    } else { e->ivs[0] = 0; e->nivs = 1; }   /* e.ivs || [0] */
}

static int cmp_rel(const void *a, const void *b)
{
    const Ev *x = (const Ev *)a, *y = (const Ev *)b;
    return x->rel != y->rel ? x->rel - y->rel : (x->s - y->s);   /* s holds the original order here */
}
static void sort_events(EvList *l)
{
    int i;
    for (i = 0; i < l->n; i++) l->ev[i].s = (int16_t)i;
    qsort(l->ev, (size_t)l->n, sizeof(Ev), cmp_rel);   /* stable: ties keep their order through s */
    for (i = 0; i < l->n; i++) l->ev[i].s = 0;
}

static void make_turn(Clip *c);
static int iso_ms(const char *s, double *ms);

static int catch_by_id(const MdSong *s, const char *id);
/* c.hhFx: { lane: { level, fx: [[key, a, b, c], ...] } }, the handheld's effects (an effect it doesn't know is left out) */
static float fx01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static void load_hhfx(const MdJson *j, Clip *c)
{
    const MdJson *h = md_json_get(j, "hhFx"), *l, *x;
    for (l = md_json_is(h, MDJ_OBJ) ? h->child : NULL; l; l = l->next) {
        int lane = lane_index(l->key), k;
        MdFxChain *ch;
        const MdJson *arr = md_json_get(l, "fx");
        if (lane < 0 || l->type != MDJ_OBJ) continue;
        ch = &c->fxc[lane];
        md_fx_chain_init(ch);
        ch->level = (float)md_json_num(md_json_get(l, "level"), 1);
        if (!(ch->level >= 0)) ch->level = 1;
        if (ch->level > 1.5f) ch->level = 1.5f;
        for (x = md_json_is(arr, MDJ_ARR) ? arr->child : NULL; x && ch->n < MD_FX_SLOTS; x = x->next) {
            int t = md_fx_from_key(md_json_str(md_json_at(x, 0)));
            if (t < 0) continue;
            ch->slot[ch->n].type = t;
            for (k = 0; k < 3; k++) ch->slot[ch->n].p[k] = fx01((float)md_json_num(md_json_at(x, (size_t)k + 1), 0.5));
            ch->n++;
        }
        if (ch->n || ch->level != 1.0f) c->fxc_on |= 1u << lane;
    }
}

static int load_clip(const MdJson *j, Clip *c)
{
    const MdJson *layers = md_json_get(j, "layers"), *keep = md_json_get(j, "keep"), *l;
    int total;
    memset(c, 0, sizeof *c);
    {
        const char *id = md_json_str(md_json_get(j, "id"));
        char buf[32];
        if (!id) { snprintf(buf, sizeof buf, "%.0f", md_json_num(md_json_get(j, "id"), 0)); id = buf; }
        c->id = (char *)malloc(strlen(id) + 1);
        if (!c->id) return -1;
        strcpy(c->id, id);
    }
    {
        const char *nm = md_json_str(md_json_get(j, "name"));
        if (!nm) nm = "";
        c->name = (char *)malloc(strlen(nm) + 1);
        if (!c->name) return -1;
        strcpy(c->name, nm);
    }
    c->stars = (int)md_json_num(md_json_get(j, "stars"), 0);
    { const MdJson *sh = md_json_get(j, "shelf"); c->off = sh && sh->type == MDJ_FALSE; }   /* off the shelf, kept for its pads */
    if (c->stars < 0) c->stars = 0;
    if (c->stars > 5) c->stars = 5;
    c->made = md_json_num(md_json_get(j, "made"), 0);
    c->key = (int)md_json_num(md_json_get(j, "key"), 0);
    c->bars = (int)md_json_num(md_json_get(j, "bars"), 1);
    if (c->bars < 1) c->bars = 1;
    total = c->bars * 16;   /* loopOf(c) */
    c->len = (int)md_json_num(md_json_get(j, "loopLen"), 0);
    if (!md_json_truthy(md_json_get(j, "loopLen"))) c->len = total;
    if (c->len < 1) c->len = 1;
    if (c->len > total) c->len = total;
    c->st0 = (int)md_json_num(md_json_get(j, "loopStart"), 0);
    if (c->st0 < 0) c->st0 = 0;
    if (c->st0 > total - c->len) c->st0 = total - c->len;
    for (l = layers ? layers->child : NULL; l; l = l->next) {
        int lane = lane_index(l->key), i;
        const MdJson *x;
        if (lane < 0 || l->type != MDJ_ARR || c->has[lane]) continue;
        c->has[lane] = 1; c->order[c->norder++] = lane;
        if (md_json_truthy(md_json_get(keep, l->key))) c->keep |= 1u << lane;
        c->lane[lane].ev = (Ev *)calloc(l->len ? l->len : 1, sizeof(Ev));
        if (!c->lane[lane].ev) return -1;
        for (x = l->child, i = 0; x; x = x->next, i++) load_event(x, lane, &c->lane[lane].ev[i]);
        c->lane[lane].n = i;
        sort_events(&c->lane[lane]);
    }
    make_turn(c);
    load_hhfx(j, c);
    return 0;
}

static void clip_free(Clip *c)
{
    int k;
    free(c->id); free(c->name);
    for (k = 0; k < NLANE; k++) { free(c->lane[k].ev); free(c->turn[k].ev); }
}

static int clip_find(const MdSong *s, int from, int n, const char *id)
{
    int i;
    if (!id) return -1;
    for (i = from; i < from + n; i++) if (!strcmp(s->clips[i].id, id)) return i;
    return -1;
}
static const char *json_id(const MdJson *j, char *buf, size_t n)
{
    const char *id = md_json_str(j);
    if (!id && md_json_is(j, MDJ_NUM)) { snprintf(buf, n, "%.0f", j->num); id = buf; }
    return id;
}

static void load_fx(const MdJson *j, MdPadFx *f)
{
    md_pad_fx_default(f);   /* Object.assign(padFxDefault(), p.fx) */
    f->vol = fnum(j, "vol", f->vol); f->low = fnum(j, "low", 0); f->mid = fnum(j, "mid", 0); f->high = fnum(j, "high", 0);
    f->tone = fnum(j, "tone", 1); f->res = fnum(j, "res", 0); f->drive = fnum(j, "drive", 0);
    f->reverb = fnum(j, "reverb", 0); f->delay = fnum(j, "delay", 0); f->pan = fnum(j, "pan", 0);
}
static void load_snd(const MdJson *j, Snd *d)
{
    d->kit = kit_of(md_json_str(md_json_get(j, "drums")));
    d->pad = pad_of(md_json_str(md_json_get(j, "pad")));
    d->bass = bass_of(md_json_str(md_json_get(j, "bass")));
    d->mel = inst_of(md_json_str(md_json_get(j, "mel")));
}

static int part_index(const char *p)
{
    static const char *names[] = { "I", "A", "B", "FA", "FB", "E", "none" };
    int i = find_name(names, 7, p);
    return i;
}

/* the band's settings (st: the composer's and the band brain's) */
static void name_into(char *dst, size_t n, const MdJson *st, const char *k)
{
    const char *v = md_json_str(md_json_get(st, k));
    if (v) snprintf(dst, n, "%s", v);
}
static void load_band(MdSong *s, const MdJson *st)
{
    static const char *const rhy[] = { "chug", "gallop", "sustain", "bossa", "twang", "off" };
    static const char *const bass[] = { "pulse", "octave", "sub", "pick", "upright", "grit" };
    /* LEADS in order: js/00-core.js, then js/01-audio.js, then the General MIDI ones st.leads has (js/26-samples.js) */
    static const char *const leads[12] = { "synth", "guitar", "square", "brass", "pluck", "bell", "supersaw", "organ", "nylon", "twang", "lofi", "choir" };
    static const int lead_on[12] = { 1, 1, 0, 1, 0, 0 };
    static const char *const scales[] = { "aeolian", "harmonic", "phrygian", "dorian", "mixolydian", "ionian" };
    MdBandSet *b = &s->band;
    const MdJson *x, *feel = md_json_get(st, "feel");
    int i;
    md_band_default(b);
    {   /* st.layFx[k]: Object.assign(padFxDefault(), ...) */
        static const char *mixk[8] = { "drums", "bass", "pad", "arp", "guitar", "lead", "rise", "acoustic" };
        const MdJson *lf = md_json_get(st, "layFx");
        for (i = 0; i < 8; i++) {
            const MdJson *f = md_json_is(lf, MDJ_OBJ) ? md_json_get(lf, mixk[i]) : NULL;
            if (md_json_is(f, MDJ_OBJ)) load_fx(f, &s->lay_fx[i]); else md_pad_fx_default(&s->lay_fx[i]);
        }
    }
    b->key = s->key; b->bpm = s->bpm; b->brain = s->brain; b->groove = s->groove; b->swing = s->swing; b->human = s->human;
    i = find_name(scales, 6, s->scale); b->scale = i < 0 ? 0 : i;
    for (i = 0; i < 8; i++) b->mix[i] = s->set.mix[i];
    if (md_json_is(x = md_json_get(st, "inten"), MDJ_NUM)) b->inten = (float)x->num;
    if (md_json_is(x = md_json_get(st, "evo"), MDJ_NUM)) b->evo = (int)x->num;
    if (md_json_is(x = md_json_get(st, "acFreq"), MDJ_NUM)) b->ac_freq = (float)x->num;
    if (md_json_is(x = md_json_get(st, "progEvo"), MDJ_NUM)) b->prog_evo = (float)x->num;
    if (md_json_is(x = md_json_get(st, "automix"), MDJ_OBJ)) {   /* Object.assign({ on: true, preset: 'balanced', ... }, st.automix) */
        const MdJson *y;
        if ((y = md_json_get(x, "on"))) b->am_on = md_json_truthy(y);
        if ((y = md_json_get(x, "room"))) b->am_room = md_json_truthy(y);
        if (md_json_is(y = md_json_get(x, "strength"), MDJ_NUM)) b->am_strength = (float)y->num;
        if ((i = find_name(md_automix_keys, MD_AUTOMIX_COUNT, md_json_str(md_json_get(x, "preset")))) >= 0) b->am_preset = i;
    }
    if (md_json_is(feel, MDJ_OBJ)) b->fills = fnum(feel, "fills", b->fills);
    if (md_json_is(x = md_json_get(st, "bandStyle"), MDJ_OBJ)) {   /* the handheld's: the style blend, follow, surprise, memory */
        b->blend = fnum(x, "blend", b->blend); b->surprise = fnum(x, "surprise", b->surprise); b->memory = fnum(x, "memory", b->memory);
        if ((i = find_name(md_band_style_keys, MD_BSTYLE_COUNT, md_json_str(md_json_get(x, "style")))) >= 0) b->style = i;
        if ((i = find_name(md_band_follow_keys, MD_FOLLOW_COUNT, md_json_str(md_json_get(x, "follow")))) >= 0) b->follow = i;
        s->bstyle_set = 1;
    }
    x = md_json_get(st, "leads");   /* Object.assign onto the defaults; leadRotation keeps the ones that are on */
    b->nleads = 0;
    for (i = 0; i < 12; i++) {
        const MdJson *l = md_json_is(x, MDJ_OBJ) ? md_json_get(x, leads[i]) : NULL;
        if (l ? md_json_truthy(l) : lead_on[i]) snprintf(b->leads[b->nleads++], sizeof b->leads[0], "%s", leads[i]);
    }
    if (md_json_is(x, MDJ_OBJ)) {
        const MdJson *l;
        for (l = x->child; l && b->nleads < MD_BAND_LEADS; l = l->next)
            if (l->key && !strncmp(l->key, "gm:", 3) && md_json_truthy(l)) snprintf(b->leads[b->nleads++], sizeof b->leads[0], "%s", l->key);
    }
    if ((i = find_name(rhy, 6, md_json_str(md_json_get(st, "rhythmInst")))) >= 0) b->rhythm = i;
    if ((i = find_name(bass, 6, md_json_str(md_json_get(st, "bassInst")))) >= 0) b->bass = i;
    name_into(b->kit, sizeof b->kit, st, "drumKit"); name_into(b->pad, sizeof b->pad, st, "padInst");
    name_into(b->arp, sizeof b->arp, st, "arpInst"); name_into(b->ac, sizeof b->ac, st, "acInst");
    name_into(b->bass_name, sizeof b->bass_name, st, "bassInst"); name_into(b->tone, sizeof b->tone, st, "gtrTone");
    b->arp_inst = md_inst_from_name(b->arp); if (b->arp_inst < 0) b->arp_inst = MD_INST_SQUARE;   /* INST[x] || square */
    b->ac_inst = md_inst_from_name(b->ac); if (b->ac_inst < 0) b->ac_inst = MD_INST_PLUCK;
}

/* the stored settings (st in js/00-core.js; only names st already has are read back, as the web app does) */
static void load_settings(MdSong *s, const MdJson *st)
{
    static const char *mixk[NLANE] = { "drums", "bass", "pad", "arp", "guitar", "lead", "rise", "acoustic" };
    const MdJson *fx = md_json_get(st, "fx"), *mix = md_json_get(st, "mix"), *feel = md_json_get(st, "feel"), *x;
    static const char *grooves[] = { "straight", "laid", "push", "swung", "shuffle" };
    int i;
    md_default_settings(&s->set);
    s->key = 8; s->bpm = 118; s->brain = 1; s->groove = 1; s->swing = 0.12f; s->human = 0.6f; s->launch = 0;
    if (md_json_is(x = md_json_get(st, "key"), MDJ_NUM)) s->key = (int)x->num;
    if (md_json_is(x = md_json_get(st, "bpm"), MDJ_NUM) && x->num > 20) s->bpm = (float)x->num;
    snprintf(s->scale, sizeof s->scale, "%s", md_json_str(md_json_get(st, "scale")) ? md_json_str(md_json_get(st, "scale")) : "aeolian");
    if ((x = md_json_get(st, "brain")) && (x->type == MDJ_TRUE || x->type == MDJ_FALSE)) s->brain = x->type == MDJ_TRUE;
    if ((x = md_json_get(st, "gate")) && (x->type == MDJ_TRUE || x->type == MDJ_FALSE)) s->set.gate = x->type == MDJ_TRUE;
    if (md_json_is(fx, MDJ_OBJ)) {
        s->set.reverb = fnum(fx, "reverb", s->set.reverb); s->set.delay = fnum(fx, "delay", s->set.delay);
        s->set.feedback = fnum(fx, "feedback", s->set.feedback); s->set.drive = fnum(fx, "drive", s->set.drive);
        s->set.sidechain = fnum(fx, "sidechain", s->set.sidechain); s->set.width = fnum(fx, "width", s->set.width);
        s->set.warmth = fnum(fx, "warmth", s->set.warmth);
    }
    if (md_json_is(mix, MDJ_OBJ)) for (i = 0; i < NLANE; i++) s->set.mix[i] = fnum(mix, mixk[i], s->set.mix[i]);
    if (md_json_is(feel, MDJ_OBJ)) {
        int g = find_name(grooves, 5, md_json_str(md_json_get(feel, "groove")));
        if (md_json_get(feel, "groove")) s->groove = g;   /* an unknown groove plays straight */
        s->swing = fnum(feel, "swing", s->swing); s->human = fnum(feel, "human", s->human);
    }
    {
        const char *q = md_json_str(md_json_get(st, "launchQ"));
        if (q) s->launch = !strcmp(q, "bar") ? 1 : !strcmp(q, "now") ? 2 : 0;
    }
    s->turn_new = !((x = md_json_get(st, "turnNew")) && x->type == MDJ_FALSE);
    s->rec_loops = 1;
    if (md_json_is(x = md_json_get(st, "recLoops"), MDJ_NUM)) s->rec_loops = x->num > 0 ? (int)x->num : 0;
    if ((i = pad_of(md_json_str(md_json_get(st, "padInst")))) >= 0) s->set.pad_inst = (MdPadInst)i;
    if ((i = bass_of(md_json_str(md_json_get(st, "bassInst")))) >= 0) s->set.bass_inst = (MdBassInst)i;
    if ((i = kit_of(md_json_str(md_json_get(st, "drumKit")))) >= 0) s->set.kit = (MdKit)i;
    if ((i = md_gm_code(md_json_str(md_json_get(st, "gtrTone")))) >= MD_GM && i < MD_GM + 128) s->set.gtr_tone = i;
    s->set.bpm = s->bpm;
    s->set.filter = 0.5f;   /* state.filter: the game moves it; it rests at 0.5 */
    load_band(s, st);
    md_master_default(&s->master);
    if (md_json_is(x = md_json_get(st, "master"), MDJ_OBJ)) {
        s->master.low = fnum(x, "low", 0); s->master.mid = fnum(x, "mid", 0); s->master.high = fnum(x, "high", 0);
        s->master.glue = fnum(x, "glue", 0); s->master.loud = fnum(x, "loud", 0); s->master.width = fnum(x, "width", 1);
        s->master_set = 1;
    }
}

/* a value from data, which the backup holds as JSON text */
static MdJson *inner(const MdJson *data, const char *key, char *err, size_t errlen)
{
    const char *t = md_json_str(md_json_get(data, key));
    if (!t) return NULL;
    return md_json_parse_ex(t, strlen(t), 1, err, errlen);
}

static int fx_equal(const Entry *a, const Entry *b)
{
    if (a->has_fx != b->has_fx || a->has_snd != b->has_snd) return 0;
    if (a->has_fx && memcmp(&a->fx, &b->fx, sizeof a->fx)) return 0;
    if (a->has_snd && memcmp(&a->snd, &b->snd, sizeof a->snd)) return 0;
    return 1;
}

/* own: where its own copies of catches go (room for every one in j's clips); they will be s->clips[base...] */
static int load_section(MdSong *s, Section *sec, const MdJson *j, Clip *own, int base)
{
    const MdJson *bars = md_json_get(j, "bars"), *clips = md_json_get(j, "clips"), *b, *x, *c;
    int bi;
    char buf[32];
    /* its own copies of the catches it uses */
    sec->clip0 = base; sec->nclips = 0;
    for (c = clips ? clips->child : NULL; c; c = c->next) {
        if (c->type != MDJ_OBJ) continue;
        if (load_clip(c, &own[sec->nclips])) return -1;
        sec->nclips++;
    }
    sec->nbars = bars && bars->type == MDJ_ARR ? (int)bars->len : 0;
    sec->bars = (Bar *)calloc((size_t)(sec->nbars ? sec->nbars : 1), sizeof(Bar));
    if (!sec->bars) return -1;
    for (b = bars ? bars->child : NULL, bi = 0; b; b = b->next, bi++) {
        Bar *bar = &sec->bars[bi];
        int xi;
        bar->x = (Entry *)calloc(b->len ? b->len : 1, sizeof(Entry));
        if (!bar->x) return -1;
        for (x = b->child, xi = 0; x; x = x->next) {
            Entry *e = &bar->x[xi];
            const MdJson *fx = md_json_get(x, "fx"), *snd = md_json_get(x, "snd");
            if (x->type != MDJ_OBJ) continue;
            xi++;
            if (md_json_truthy(md_json_get(x, "dm"))) {   /* the drum machine, as played */
                const MdJson *ev = md_json_get(x, "ev"), *h;
                int st = find_name(style_keys, NSTYLE, md_json_str(md_json_get(x, "style"))), i = 0;
                e->dm = 1; e->clip = -1; e->style = st;
                e->style_shuffle_x1000 = st >= 0 ? (int)(STYLES[st].shuffle * 1000 + 0.5f) : 0;
                e->kit = kit_of(md_json_str(md_json_get(x, "kit")));
                e->ev.ev = (Ev *)calloc(ev && ev->len ? ev->len : 1, sizeof(Ev));
                if (!e->ev.ev) return -1;
                for (h = ev ? ev->child : NULL; h; h = h->next) {
                    Ev *d = &e->ev.ev[i++];
                    load_event(h, MD_LAY_DRUMS, d);
                    d->s = (int16_t)md_json_num(md_json_get(h, "s"), 0);
                }
                e->ev.n = i;
                continue;
            }
            {
                const char *id = json_id(md_json_get(x, "clipId"), buf, sizeof buf);
                int k;
                e->clip = -1;
                for (k = 0; id && k < sec->nclips; k++) if (own[k].id && !strcmp(own[k].id, id)) { e->clip = base + k; break; }
                e->clip_global = clip_find(s, 0, s->nglobal, id);
                if (e->clip < 0) e->clip = e->clip_global;
                e->src1 = catch_by_id(s, json_id(md_json_get(x, "src"), buf, sizeof buf)) + 1;
            }
            e->lane = lane_index(md_json_str(md_json_get(x, "lane")));
            e->off = (int)md_json_num(md_json_get(x, "off"), 0);
            e->turn = md_json_truthy(md_json_get(x, "turn"));
            e->pad = md_json_is(md_json_get(x, "pad"), MDJ_NUM) ? (int)md_json_get(x, "pad")->num : -1;
            e->has_fx_key = fx != NULL;
            e->owner = -1;
            if (md_json_is(fx, MDJ_OBJ)) { e->has_fx = 1; load_fx(fx, &e->fx); }
            if (md_json_is(snd, MDJ_OBJ)) { e->has_snd = 1; load_snd(snd, &e->snd); }
        }
        bar->n = xi;
    }
    return 0;
}

/* snapKey: entries with the same settings share one channel strip */
static void assign_snaps(MdSong *s)
{
    int a, b, x, a2, b2, x2;
    for (a = 0; a < s->nsec; a++) for (b = 0; b < s->sec[a].nbars; b++) for (x = 0; x < s->sec[a].bars[b].n; x++) {
        Entry *e = &s->sec[a].bars[b].x[x];
        if (e->dm || !e->has_fx_key || (!e->has_fx && !e->has_snd) || e->owner >= 0) continue;
        e->owner = NPAD + s->nsnaps++;
        for (a2 = a; a2 < s->nsec; a2++) for (b2 = 0; b2 < s->sec[a2].nbars; b2++) for (x2 = 0; x2 < s->sec[a2].bars[b2].n; x2++) {
            Entry *f = &s->sec[a2].bars[b2].x[x2];
            if (!f->dm && f->has_fx_key && f->owner < 0 && fx_equal(e, f)) f->owner = e->owner;
        }
    }
}

/* Get every sampled sound the backup names ready (gmInUse and gmWarm in js/26-samples.js; here anything the backup
   mentions, catches included), if a sample pack is open. */
static void prepare_sounds(const char *t, size_t len)
{
    size_t i;
    for (i = 0; i + 3 < len; i++) {
        if (t[i] == 'g' && t[i + 1] == 'm' && (t[i + 2] == ':' || (t[i + 2] == 'd' && i + 4 < len && t[i + 3] == ':'))) {
            size_t j = i + (t[i + 2] == ':' ? 3 : 4);
            int n = 0, k = 0;
            while (j < len && t[j] >= '0' && t[j] <= '9' && k < 4) { n = n * 10 + (t[j] - '0'); j++; k++; }
            if (k && n < 128) md_gm_prepare((t[i + 2] == ':' ? MD_GM : MD_GMD) + n);
        }
    }
}

MdSong *md_song_load(const char *text, size_t len, char *err, size_t errlen)
{
    MdJson *root = NULL, *st = NULL, *clips = NULL, *pads = NULL, *song = NULL;
    const MdJson *data, *x;
    MdSong *s = NULL;
    int total = 0, i;
    char buf[32];
    if (err && errlen) err[0] = 0;
    root = md_json_parse(text, len, err, errlen);
    if (!root) goto fail;
    prepare_sounds(text, len);
    data = md_json_get(root, "data");
    if (!md_json_str(md_json_get(root, "app")) || strcmp(md_json_str(md_json_get(root, "app")), "music-director") || !md_json_is(data, MDJ_OBJ)) {
        if (err && errlen) snprintf(err, errlen, "That file isn't a Music Director backup");
        goto fail;
    }
    if (md_json_num(md_json_get(root, "format"), 1) > 1) {
        if (err && errlen) snprintf(err, errlen, "That backup was made by a newer version of the web app");
        goto fail;
    }
    st = inner(data, "music-director", NULL, 0);
    clips = inner(data, "music-director-clips", NULL, 0);
    pads = inner(data, "music-director-pads", NULL, 0);
    song = inner(data, "music-director-song2", NULL, 0);
    s = (MdSong *)calloc(1, sizeof(MdSong));
    if (!s) goto fail;
    load_settings(s, st);
    s->xpend = -1; s->scratch = -1;
    {   /* the backup's own clock: catches made here get times on it (md_song_set_clock) */
        const char *sv = md_json_str(md_json_get(root, "saved"));
        double ms;
        s->saved_ms = sv && !iso_ms(sv, &ms) ? ms : (double)time(NULL) * 1000.0;
        s->now_ms = s->saved_ms;
    }

    /* room for every catch: the shelf's and every section's own copies */
    {
        size_t n = clips && clips->type == MDJ_ARR ? clips->len : 0;
        const MdJson *secs = md_json_get(song, "sections"), *k;
        for (k = secs ? secs->child : NULL; k; k = k->next) { const MdJson *c = md_json_get(k, "clips"); if (c) n += c->len; }
        s->clips = (Clip *)calloc(n ? n : 1, sizeof(Clip));
        if (!s->clips) goto fail;
        s->nclips_cap = (int)(n ? n : 1);
        s->j_clip = (MdJson **)calloc(clips && clips->type == MDJ_ARR && clips->len ? clips->len : 1, sizeof(MdJson *));
        if (!s->j_clip) goto fail;
    }
    if (clips && clips->type == MDJ_ARR) for (x = clips->child; x; x = x->next) {
        if (x->type != MDJ_OBJ) continue;
        if (load_clip(x, &s->clips[total])) goto fail;
        s->j_clip[total] = (MdJson *)x;
        total++;
    }
    s->nglobal = total;

    /* pads */
    for (i = 0; i < NPAD; i++) { s->pads[i].clip = -1; s->pad_src[i] = i; }
    if (pads && pads->type == MDJ_ARR) for (x = pads->child, i = 0; x && i < NPAD; x = x->next, i++) {
        PadDef *p = &s->pads[i];
        const MdJson *t = md_json_get(x, "turn");
        if (x->type != MDJ_OBJ) continue;
        p->clip = clip_find(s, 0, s->nglobal, json_id(md_json_get(x, "clipId"), buf, sizeof buf));
        p->lane = lane_index(md_json_str(md_json_get(x, "lane")));
        if (md_json_is(md_json_get(x, "fx"), MDJ_OBJ)) { p->has_fx = 1; load_fx(md_json_get(x, "fx"), &p->fx); s->j_pad_fx[i] = md_json_get(x, "fx"); }
        if (md_json_is(md_json_get(x, "snd"), MDJ_OBJ)) { p->has_snd = 1; load_snd(md_json_get(x, "snd"), &p->snd); s->j_pad_snd[i] = md_json_get(x, "snd"); }
        p->turn = t && t->type == MDJ_TRUE ? TURN_END : md_json_str(t) && !strcmp(md_json_str(t), "end") ? TURN_END :
                  md_json_str(t) && !strcmp(md_json_str(t), "every") ? TURN_EVERY : TURN_OFF;
    }

    /* sections and the song line */
    {
        const MdJson *secs = md_json_get(song, "sections"), *order = md_json_get(song, "order"), *k;
        char names[MAXSEC + 1] = { 0 };
        int n = 0, a;
        for (k = secs ? secs->child : NULL; k && n < MAXSEC; k = k->next) if (k->key && k->key[0] && !k->key[1] && k->type == MDJ_OBJ) names[n++] = k->key[0];
        for (a = 0; a < n; a++) { int b; for (b = a + 1; b < n; b++) if (names[b] < names[a]) { char t = names[a]; names[a] = names[b]; names[b] = t; } }   /* secNames(): sorted */
        for (a = 0; a < n; a++) {
            char key[2] = { names[a], 0 };
            s->sec[a].name = names[a];
            if (load_section(s, &s->sec[a], md_json_get(secs, key), &s->clips[total], total)) goto fail;
            total += s->sec[a].nclips;
        }
        s->nsec = n;
        s->nclips = total;
        for (k = order ? order->child : NULL; k && s->norder < 64; k = k->next) {
            const char *o = md_json_str(k);
            if (o && o[0] && !o[1]) s->order[s->norder++] = o[0];
        }
        s->order[s->norder] = 0;
        {
            const char *c = md_json_str(md_json_get(song, "cur"));
            s->cur = c && c[0] && !c[1] ? c[0] : n ? names[0] : 'A';
        }
    }
    assign_snaps(s);

    /* the drum arrangement (SONG.drums) */
    {
        const MdJson *dr = md_json_get(song, "drums"), *sp, *ed, *mine, *k;
        const char *own;
        int st_i;
        s->dr_on = 1; s->dr_intro = 1; s->dr_fills = 1; s->dr_end = 1; s->dr_phrase = 0; s->dr_own = OWN_KEEP; s->dr_kit = -1; s->dr_vol = 1;
        for (i = 0; i < MAXSEC; i++) s->sec_part[i] = -1;
        if (md_json_is(dr, MDJ_OBJ)) {
            if (md_json_get(dr, "on")) s->dr_on = md_json_truthy(md_json_get(dr, "on"));
            if (md_json_get(dr, "intro")) s->dr_intro = md_json_truthy(md_json_get(dr, "intro"));
            if (md_json_get(dr, "fills")) s->dr_fills = md_json_truthy(md_json_get(dr, "fills"));
            if (md_json_get(dr, "end")) s->dr_end = md_json_truthy(md_json_get(dr, "end"));
            if (md_json_get(dr, "phrase")) s->dr_phrase = md_json_truthy(md_json_get(dr, "phrase"));
            own = md_json_str(md_json_get(dr, "own"));
            if (own) s->dr_own = !strcmp(own, "arr") ? OWN_ARR : !strcmp(own, "both") ? OWN_BOTH : OWN_KEEP;
            st_i = find_name(style_keys, NSTYLE, md_json_str(md_json_get(dr, "style")));
            s->dr_style = st_i >= 0 ? st_i : 0;
            s->dr_kit = kit_of(md_json_str(md_json_get(dr, "kit")));
            if (md_json_is(md_json_get(dr, "vol"), MDJ_NUM)) s->dr_vol = fnum(dr, "vol", 1);
            if (!(s->dr_vol >= 0)) s->dr_vol = 1;
            if (s->dr_vol > 1.5f) s->dr_vol = 1.5f;
            sp = md_json_get(dr, "secPart");
            for (k = sp ? sp->child : NULL; k; k = k->next) {
                int a, p = part_index(md_json_str(k));
                for (a = 0; a < s->nsec; a++) if (k->key && s->sec[a].name == k->key[0] && !k->key[1] && p >= 0) s->sec_part[a] = p;
            }
            ed = md_json_get(dr, "edits");
            if (ed && ed->len) {
                s->edits = (Edit *)calloc(ed->len, sizeof(Edit));
                if (!s->edits) goto fail;
                for (k = ed->child; k; k = k->next) {
                    int chip, bar, p = part_index(md_json_str(k));
                    if (p < 0 || !k->key || sscanf(k->key, "%d:%d", &chip, &bar) != 2) continue;
                    s->edits[s->nedits].chip = chip; s->edits[s->nedits].bar = bar; s->edits[s->nedits].part = p; s->nedits++;
                }
            }
            mine = md_json_get(dr, "mine");
            for (k = mine ? mine->child : NULL; k; k = k->next) {   /* mineBars: drums from a catch stand in for a part */
                int p = part_index(k->key), len = (int)md_json_num(md_json_get(k, "len"), 16), nb, b;
                const MdJson *ev = md_json_get(k, "ev"), *h;
                Grow *g;
                if (p < 0 || p >= NPART) continue;
                nb = len > 0 ? (len + 15) / 16 : 1;
                if (nb < 1) nb = 1;
                if (part_alloc(&s->parts[p], nb)) goto fail;
                g = (Grow *)calloc((size_t)nb, sizeof(Grow));
                if (!g) goto fail;
                for (h = ev ? ev->child : NULL; h; h = h->next) {
                    Ev e;
                    load_event(h, MD_LAY_DRUMS, &e);
                    b = e.rel / 16;
                    if (e.rel < 0 || b >= nb) continue;
                    if (grow_add(&g[b], e.rel % 16, e.kind, e.v, e.flags & F_OPEN, e.m) == 0) g[b].ev[g[b].n - 1].flags = e.flags;
                }
                for (b = 0; b < nb; b++) s->parts[p].bars[b] = grow_done(&g[b]);
                free(g);
                s->mine[p] = 1;
            }
        }
        build_parts(s);
    }

    md_json_free(root); md_json_free(st);
    s->j_clips = clips; s->j_pads = pads; s->j_song = song;   /* kept for recording sections */
    return s;
fail:
    if (err && errlen && !err[0]) snprintf(err, errlen, "Couldn't read the backup (out of memory?)");
    md_json_free(root); md_json_free(st); md_json_free(clips); md_json_free(pads); md_json_free(song);
    md_song_free(s);
    return NULL;
}

static void cells_forget(MdSong *s, char name);
static void fit_free(MdSong *s);
void md_song_free(MdSong *s)
{
    int i, b, x;
    if (!s) return;
    cells_forget(s, 0);
    for (i = 0; i < s->nclips; i++) clip_free(&s->clips[i]);
    free(s->clips);
    for (i = 0; i < s->nsec; i++) {
        for (b = 0; b < s->sec[i].nbars; b++) {
            for (x = 0; x < s->sec[i].bars[b].n; x++) free(s->sec[i].bars[b].x[x].ev.ev);
            free(s->sec[i].bars[b].x);
        }
        free(s->sec[i].bars);
    }
    for (i = 0; i < NPART; i++) part_free(&s->parts[i]);
    free(s->edits);
    md_json_free(s->j_song); md_json_free(s->j_clips); md_json_free(s->j_pads); free(s->j_clip);
    fit_free(s);
    for (i = 0; i < s->nx; i++) md_json_free(s->xjson[i]);
    free(s->xclip); free(s->xjson);
    for (i = 0; i < NPAD; i++) md_json_free(s->pad_own[i]);
    free(s);
}

/* catch indices (md_song_catch): the shelf as loaded, then the catches made on the handheld */
static int cat_clip_any(const MdSong *s, int i)   /* a catch's clip, deleted or not */
{
    if (i < 0) return -1;
    if (i < s->nglobal) return i;
    i -= s->nglobal;
    return i < s->nx ? s->xclip[i] : -1;
}
static int cat_clip(const MdSong *s, int i)   /* a catch's clip; -1 if it has been deleted */
{
    int c = cat_clip_any(s, i);
    return c >= 0 && s->clips[c].gone ? -1 : c;
}
static int clip_on_pad(const MdSong *s, int c)   /* a pad plays this clip */
{
    int k;
    for (k = 0; k < NPAD; k++) if (s->pads[k].clip == c) return 1;
    return 0;
}
/* not saved: deleted, or off the shelf with no pad playing it any more */
static int clip_dropped(const MdSong *s, int c) { return s->clips[c].gone || (s->clips[c].off && !clip_on_pad(s, c)); }
static int clip_cat(const MdSong *s, int c)
{
    int k;
    if (c < 0) return -1;
    if (c < s->nglobal) return c;
    for (k = 0; k < s->nx; k++) if (s->xclip[k] == c) return s->nglobal + k;
    return -1;
}
/* a catch's own object (clipById), for the shelf's catches and the handheld's */
static MdJson *clip_json(const MdSong *s, int c)
{
    int k;
    if (c < 0) return NULL;
    if (c < s->nglobal) return s->j_clip[c];
    for (k = 0; k < s->nx; k++) if (s->xclip[k] == c) return s->xjson[k];
    return NULL;
}
static int catch_by_id(const MdSong *s, const char *id)   /* clipById: its clip, or -1 */
{
    int k, c = clip_find(s, 0, s->nglobal, id);
    if (c >= 0 || !id) return c;
    for (k = 0; k < s->nx; k++) if (k != s->xpend && !strcmp(s->clips[s->xclip[k]].id, id)) return s->xclip[k];
    return -1;
}
void md_song_set_clock(MdSong *s, double seconds) { s->now_ms = s->saved_ms + (seconds > 0 ? seconds * 1000.0 : 0); }

void md_song_settings(const MdSong *s, MdSettings *out) { *out = s->set; }
void md_song_set_human(MdSong *s, float human) { s->human = human; }

static int sec_index(const MdSong *s, char name)
{
    int i;
    for (i = 0; i < s->nsec; i++) if (s->sec[i].name == name) return i;
    return -1;
}

/* ================================================================ the turnaround (makeTurn in js/30-turnaround.js) */

static int near_pc(int pc, float around)
{
    int m = (int)floorf(around / 12.0f + 0.5f) * 12 + pc;   /* Math.round */
    while (m - around > 6) m -= 12;
    while (around - m > 6) m += 12;
    return m;
}

static void make_turn(Clip *c)
{
    int t0 = c->st0 + c->len - 16, k, i, home_pc;
#define IN_LOOP(e) ((e)->rel >= c->st0 && (e)->rel < c->st0 + c->len)
    {   /* where "home" is: the bass's first note, or the key the loop was caught in */
        const Ev *first = NULL;
        const EvList *b = &c->lane[MD_LAY_BASS];
        for (i = 0; i < b->n; i++) if (b->ev[i].kind == K_BASS && IN_LOOP(&b->ev[i])) { first = &b->ev[i]; break; }
        home_pc = (((first ? first->m : c->key) % 12) + 12) % 12;
    }
    for (k = 0; k < c->norder; k++) {
        int lane = c->order[k], n = 0, cnt[K_NONE + 1] = { 0 }, kind = -1, firsti = -1, kinds_seen[K_NONE + 1], nseen = 0;
        const EvList *L = &c->lane[lane];
        float v = 0, mid = 0;
        Grow g = { 0, 0, 0 };
        const Ev *first = NULL, *tpl = NULL;
        for (i = 0; i < L->n; i++) if (IN_LOOP(&L->ev[i])) { n++; v += (L->ev[i].flags & F_HASV) ? L->ev[i].v : 0.8f; }
        if (!n) continue;
        v /= n; if (v > 1) v = 1; if (!(v != 0)) v = 0.8f;
        if (lane == MD_LAY_DRUMS) {   /* the groove's first bar as the base, then a fill (toms if the loop uses toms) */
            Grow f0 = { 0, 0, 0 };
            int toms = 0, kit = -1;
            EvList base, fill;
            for (i = 0; i < L->n; i++) if (IN_LOOP(&L->ev[i])) {
                if (L->ev[i].kind == K_TOM) toms = 1;
                if (kit < 0 && L->ev[i].snd >= 0) kit = L->ev[i].snd;
                if (L->ev[i].rel < c->st0 + 16) { Ev e = L->ev[i]; e.s = (int16_t)(e.rel - c->st0); grow_copy(&f0, &(EvList){ &e, 1 }); }
            }
            base = grow_done(&f0);
            fill = fill_bar(&base, toms ? FL_TOMS : FL_ROLL);
            for (i = 0; i < fill.n; i++) { fill.ev[i].rel = (int16_t)(t0 + fill.ev[i].s); if (kit >= 0 && fill.ev[i].snd < 0) fill.ev[i].snd = (int16_t)kit; fill.ev[i].lane = MD_LAY_DRUMS; }
            free(base.ev);
            c->turn[lane] = fill;
            sort_events(&c->turn[lane]);
            continue;
        }
        /* the kind of note it plays most (the first seen wins a tie, as Array.sort keeps order) */
        for (i = 0; i < L->n; i++) if (IN_LOOP(&L->ev[i])) { int kk = L->ev[i].kind; if (!cnt[kk]++) kinds_seen[nseen++] = kk; }
        (void)kinds_seen;
        for (i = 0; i < nseen; i++) if (kind < 0 || cnt[kinds_seen[i]] > cnt[kind]) kind = kinds_seen[i];
        {   /* its first note in time (the events are sorted by rel already) and its average pitch */
            int m = 0;
            for (i = 0; i < L->n; i++) if (IN_LOOP(&L->ev[i]) && L->ev[i].kind == kind) {
                if (firsti < 0) firsti = i;
                mid += L->ev[i].m; m++;
            }
            mid /= m > 0 ? m : 1;
        }
        first = tpl = &L->ev[firsti];
#define PUT(S, M, D) do { Ev e_ = *tpl; e_.rel = (int16_t)(t0 + (S)); e_.v = v; e_.flags |= F_HASV; e_.m = (int16_t)(M); e_.d = (D); grow_copy(&g, &(EvList){ &e_, 1 }); } while (0)
        if (kind == K_BASS) {
            static const int w[4][2] = { { 0, -5 }, { 4, -3 }, { 8, -2 }, { 12, -1 } };
            for (i = 0; i < 4; i++) PUT(w[i][0], first->m + w[i][1], 3.6f);
        } else if (kind == K_PAD) {
            int V = near_pc((home_pc + 7) % 12, mid);
            PUT(0, V, 15.5f); PUT(0, V + 4, 15.5f); PUT(0, V + 7, 15.5f);
        } else if (kind == K_STRUM) {
            int V = near_pc((home_pc + 7) % 12, mid);
            static const int8_t iv[4] = { 0, 4, 7, 12 };
            PUT(0, V, 6.0f); memcpy(g.ev[g.n - 1].ivs, iv, 4); g.ev[g.n - 1].nivs = 4;
            PUT(8, V, 6.0f); memcpy(g.ev[g.n - 1].ivs, iv, 4); g.ev[g.n - 1].nivs = 4; g.ev[g.n - 1].v = v * 0.85f;
        } else if (kind == K_PC) {
            int V = near_pc((home_pc + 7) % 12, mid);
            static const int hits[6][3] = { { 0, 4, 0 }, { 4, 1, 1 }, { 6, 1, 1 }, { 8, 4, 0 }, { 12, 1, 1 }, { 14, 2, 0 } };
            for (i = 0; i < 6; i++) {
                PUT(hits[i][0], V, (float)hits[i][1]);
                g.ev[g.n - 1].flags = (uint8_t)((g.ev[g.n - 1].flags & ~F_MUTE) | (hits[i][2] ? F_MUTE : 0));
                g.ev[g.n - 1].v = v * (hits[i][2] ? 0.8f : 1.0f);
            }
        } else if (kind == K_ARP) {
            int V = near_pc((home_pc + 7) % 12, mid), s;
            static const int seq[8] = { 0, 4, 7, 10, 12, 10, 7, 4 };
            for (s = 0; s < 16; s += 2) PUT(s, V + seq[(s / 2) % 8], 1.6f);
        } else {   /* melody: fall through the V7 to a half-step under the loop's first note */
            static const float w[4][3] = { { 0, 7, 3.6f }, { 4, 5, 3.6f }, { 8, 2, 3.6f }, { 12, -1, 3.8f } };
            for (i = 0; i < 4; i++) PUT((int)w[i][0], first->m + (int)w[i][1], w[i][2]);
        }
#undef PUT
        c->turn[lane] = grow_done(&g);
        sort_events(&c->turn[lane]);
    }
#undef IN_LOOP
}

/* ================================================================ the player */

typedef struct { int sec, bar, chip, dr, part, i, crash; } Item;   /* a bar of songList with its drum plan (drumPlan) */
typedef struct { int playing, queued, at, start; } PadState;          /* queued: 0, 1 on, 2 off */
/* a pad as it played in one recorded bar (songRecordStep's entry) */
typedef struct { int pad, clip, lane, off, has_fx, has_snd; MdPadFx fx; const MdJson *fx_json, *snd_json; int dm, dm_part, dm_i, dm_crash, dm_style, dm_kit; } RecEntry;   /* dm: the drum machine's bar */

struct MdPlayer {
    MdEngine *e;
    const MdSong *s;
    uint32_t rng;
    int running; double next_time; int step, bar;
    /* SP */
    int sp_on, sp_loop, sp_start, sp_idx, sp_what;   /* what: 0 song, 1 section */
    Item *list; int nlist, cap;
    PadState pads[NPAD];
    int live, live_start, live_begin;   /* a catch from the shelf playing on its own (live.clip): -1 none */
    int live_pad;                       /* ... as this pad plays it (md_player_listen_pad), or -1 */
    /* REC: recording pads into a section */
    int rec_on, rec_done, rec_started, rec_from, rec_limit; char rec_sec;
    RecEntry *rec_x; int rec_nx, rec_capx;
    int *rec_bar; int rec_nbars, rec_capb;   /* entries in each recorded bar */
    MdBand *band; int band_on, band_wanted;  /* the band (state.bandOn, bandWanted) */
    struct { int on, start_bar, verse, intro, autofill, q, has_cur, bar, part, i, crash, rec; } dm;   /* the drum machine (DM) */
};

static float prand(MdPlayer *p)
{
    uint32_t x = p->rng ? p->rng : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    p->rng = x;
    return (x >> 8) * (1.0f / 16777216.0f);
}

static int abs_step(const MdPlayer *p) { return p->bar * 16 + (p->step % 16); }
static double step_len(const MdPlayer *p) { return 60.0 / p->s->bpm / 4; }

/* humanT: where a player sits against the beat (GROOVES and JITTER in js/03-brain.js) */
enum { FL_KICK_, FL_SNARE_, FL_HAT_, FL_CRASH_, FL_TOM_, FL_BASS_, FL_PAD_, FL_ARP_, FL_GUITAR_, FL_LEAD_, FL_RISE_, FL_ACOUSTIC_, FL_N };
static int feel_lane(int lane, int kind)
{
    static const int by_lane[NLANE] = { -1, FL_BASS_, FL_PAD_, FL_ARP_, FL_GUITAR_, FL_LEAD_, FL_RISE_, FL_ACOUSTIC_ };
    if (lane == MD_LAY_DRUMS) return kind == K_KICK ? FL_KICK_ : kind == K_SNARE ? FL_SNARE_ : kind == K_HAT ? FL_HAT_ : kind == K_CRASH ? FL_CRASH_ : kind == K_TOM ? FL_TOM_ : -1;
    return by_lane[lane];
}
static double human_t(MdPlayer *p, double t, int fl, int s)
{
    static const float bias[5][FL_N] = {
        /* kick snare hat crash tom bass pad arp guitar lead rise acoustic */
        { 0 },                                                   /* straight */
        { 0, 9, 5, 0, 0, 3, 0, 4, 6, 14, 18, 8 },                /* laid */
        { -2, 0, -6, 0, 0, 0, 0, -5, -3, -9, -6, 0 },            /* push */
        { 0, 5, 0, 0, 0, 0, 0, 0, 0, 8, 0, 0 },                  /* swung */
        { 0, 4, 0, 0, 0, 0, 0, 0, 0, 6, 0, 0 },                  /* shuffle */
    };
    static const float jitter[FL_N] = { 3, 5, 6, 4, 6, 4, 15, 5, 7, 12, 14, 9 };
    const MdSong *S = p->s;
    double off = 0, now = md_time(p->e) + 0.002;
    int g = S->groove >= 0 ? S->groove : 0;
    if (!S->brain) return t;
    if (s % 2 == 1) off += step_len(p) * S->swing / 3;
    if (fl >= 0) off += bias[g][fl] / 1000.0;
    off += (prand(p) * 2 - 1) * (fl >= 0 ? jitter[fl] : 6) / 1000.0 * S->human * 1.5;
    return t + off > now ? t + off : now;
}

/* playClipEvent: one note, with the pad's own sounds (padSound) if it has them */
static void play_event(MdPlayer *p, const Ev *e, double t, int shift, const Snd *ov, int kit_override)
{
    MdEngine *E = p->e;
    double d = e->d * step_len(p);
    int m = e->m + shift;
    MdSettings keep = E->st;
    if (E->cur == MD_GRAPH_BAND && e->lane < NLANE) {   /* post-fader sends (28-sends.js): only on the band's path */
        static const float mix_default[NLANE] = { 0.8f, 0.75f, 0.5f, 0.35f, 0.55f, 0.7f, 0.7f, 0.7f };   /* MIX_DEFAULT */
        float g = E->st.mix[e->lane] / mix_default[e->lane];
        md_note_sends(E, g < 1.5f ? g : 1.5f);
    }
    if (e->lane == MD_LAY_DRUMS || IS_DRUM(e->kind)) {
        int k = ov && ov->kit >= 0 ? ov->kit : e->snd >= 0 ? e->snd : kit_override;
        if (k >= 0) E->st.kit = (MdKit)k;
    } else if (e->kind == K_PAD) {
        int k = ov && ov->pad >= 0 ? ov->pad : e->snd;
        if (k >= 0) E->st.pad_inst = (MdPadInst)k;
    } else if (e->kind == K_BASS) {
        int k = ov && ov->bass >= 0 ? ov->bass : e->snd;
        if (k >= 0) E->st.bass_inst = (MdBassInst)k;
    }
    switch (e->kind) {
    case K_KICK: md_kick(E, t, e->v); break;
    case K_SNARE: md_snare(E, t, e->v); break;
    case K_HAT: md_hat(E, t, e->v, e->flags & F_OPEN); break;
    case K_CRASH: md_crash(E, t, e->v); break;
    case K_TOM: md_tom(E, t, e->m, e->v); break;
    case K_BASS: md_bass_note(E, t, m, d, e->v); break;
    case K_PAD: md_pad_note(E, t, m, d, e->v); break;
    case K_ARP: {   /* a gain of e.v into the arp layer; INST[ov || e.inst] (square if it isn't one) at 0.8 */
        int in = ov && ov->mel != -1 ? ov->mel : e->snd;
        md_note_dry(E, e->v, 0);
        md_inst(E, (MdInst)(in >= 0 ? in : MD_INST_SQUARE), MD_LAY_ARP, t, m, d, 0.8f);
        md_note_dry(E, 1, 0);
        break;
    }
    case K_STRUM: {
        int in = ov && ov->mel >= 0 ? ov->mel : e->snd >= 0 ? e->snd : MD_INST_NYLON, iv[MAXIVS], k;
        for (k = 0; k < e->nivs; k++) iv[k] = e->ivs[k];
        md_strum(E, t, m, iv, e->nivs, d, e->v, (MdInst)in, MD_LAY_GUITAR);
        break;
    }
    case K_PC: {   /* st.gtrTone = e.tone || '' while it plays */
        int g = E->st.gtr_tone;
        E->st.gtr_tone = e->snd >= MD_GM ? e->snd : -1;
        md_power_chord(E, t, m, d, e->v, e->flags & F_MUTE);
        E->st.gtr_tone = g;
        break;
    }
    case K_PLUCK: {
        int in = ov && ov->mel != -1 ? ov->mel : e->snd;
        md_inst(E, (MdInst)(in >= 0 ? in : MD_INST_PLUCK), MD_LAY_ACOUSTIC, t, m, d, e->v);
        break;
    }
    case K_MEL: {   /* a gain of e.v (through a low-pass when played under) into lead or rise */
        int in = ov && ov->mel >= 0 ? ov->mel : e->snd >= 0 ? e->snd : MD_INST_SYNTH;
        md_note_dry(E, e->v, (e->flags & F_UNDER) ? 900.0f + 3000.0f * (e->lvl != 0 ? e->lvl : 0.3f) : 0.0f);
        md_inst(E, (MdInst)in, e->lane == MD_LAY_LEAD ? MD_LAY_LEAD : MD_LAY_RISE, t, m, d, 0.9f);
        md_note_dry(E, 1, 0);
        break;
    }
    default: break;
    }
    E->st.kit = keep.kit; E->st.pad_inst = keep.pad_inst; E->st.bass_inst = keep.bass_inst;
    md_note_sends(E, 1.0f);
}

/* withPad: the pads' sound path, through the pad's channel strip if its settings aren't all at their defaults */
static void route_pad(MdPlayer *p, int owner, int has_fx, const MdPadFx *fx, const Clip *c, int alt)
{
    if (c && c->fxc_on && md_fx_ready(p->e)) {   /* the handheld's effects: a strip of its own even with no pad settings */
        MdPadFx d;
        md_pad_fx_default(&d);
        md_route_pads(p->e, owner >= 0 ? owner : alt, has_fx ? fx : &d);
        return;
    }
    if (owner >= 0 && has_fx && md_pad_fx_on(fx)) md_route_pads(p->e, owner, fx);
    else md_route_pads(p->e, owner, NULL);   /* (no strip, but its notes show on its meter) */
}
static void play_fx(MdPlayer *p, const Clip *c, int lane, const Ev *e, double t, int shift, const Snd *ov);

/* the events of one lane at step rel (sorted by rel) */
static int first_at(const EvList *l, int rel)
{
    int lo = 0, hi = l->n;
    while (lo < hi) { int m = (lo + hi) / 2; if (l->ev[m].rel < rel) lo = m + 1; else hi = m; }
    return lo;
}

/* ---- a catch from the shelf on its own (live.clip in playEntry): its kept layers, on the band's path ---- */
static void play_live(MdPlayer *p, double t)
{
    const MdSong *S = p->s;
    const Clip *c;
    int abs = abs_step(p), rel, shift, k;
    if (p->live < 0 || abs < p->live_begin) return;
    c = &S->clips[p->live];
    rel = c->st0 + (abs - p->live_start) % c->len;
    shift = S->key - c->key;
    if (p->live_pad >= 0) {   /* as the pad plays it: its layer, sound settings and channel strip */
        const PadDef *pd = &S->pads[p->live_pad];
        route_pad(p, p->live_pad, pd->has_fx, &pd->fx, c, p->live_pad);
        for (k = 0; k < c->norder; k++) {
            int lane = c->order[k], j;
            const EvList *L = &c->lane[lane];
            if (pd->lane >= 0 ? pd->lane != lane : !(c->keep & (1u << lane))) continue;
            for (j = first_at(L, rel); j < L->n && L->ev[j].rel == rel; j++) {
                const Ev *e = &L->ev[j];
                double tt = human_t(p, t, feel_lane(lane, e->kind), abs % 16);
                play_fx(p, c, lane, e, tt, IS_DRUM(e->kind) ? 0 : shift, pd->has_snd ? &pd->snd : NULL);
            }
        }
        md_route_band(p->e);
        return;
    }
    if (c->fxc_on && md_fx_ready(p->e)) route_pad(p, -1, 0, NULL, c, 100000 + p->live);   /* its effects: through a strip */
    for (k = 0; k < c->norder; k++) {
        int lane = c->order[k], j;
        const EvList *L = &c->lane[lane];
        if (!(c->keep & (1u << lane))) continue;
        for (j = first_at(L, rel); j < L->n && L->ev[j].rel == rel; j++) {
            const Ev *e = &L->ev[j];
            double tt = human_t(p, t, feel_lane(lane, e->kind), abs % 16);
            play_fx(p, c, lane, e, tt, IS_DRUM(e->kind) ? 0 : shift, NULL);
        }
    }
    md_route_band(p->e);
}

/* ---- pads (clipStep, playEntry and turnFor) ---- */
static void play_pads(MdPlayer *p, double t)
{
    const MdSong *S = p->s;
    int abs = abs_step(p), i;
    for (i = 0; i < NPAD; i++) {
        PadState *ps = &p->pads[i];
        const PadDef *pd = &S->pads[i];
        const Clip *c;
        int rel, rr, shift, k, turn = 0;
        if (pd->clip < 0) continue;
        if (ps->queued == 1 && abs >= ps->at) { ps->playing = 1; ps->queued = 0; ps->start = ps->at; }
        if (ps->queued == 2 && abs >= ps->at) { ps->playing = 0; ps->queued = 0; }
        if (!ps->playing || abs < ps->start) continue;
        c = &S->clips[pd->clip];
        rel = c->st0 + (abs - ps->start) % c->len; rr = rel;
        shift = S->key - c->key;
        {   /* turnFor */
            int t0 = c->st0 + c->len - 16;
            if (pd->turn == TURN_END) {
                if (ps->queued == 2 && c->len >= 16 && abs >= ps->at - 16 && abs < ps->at) { turn = 1; rr = t0 + (abs - (ps->at - 16)); }
            } else if (pd->turn == TURN_EVERY) {
                if (c->len >= 32 && rel >= t0) turn = 1;
            }
        }
        route_pad(p, i, pd->has_fx, &pd->fx, c, i);
        for (k = 0; k < c->norder; k++) {
            int lane = c->order[k], j;
            const EvList *L = turn ? &c->turn[lane] : &c->lane[lane];
            if (pd->lane >= 0 ? pd->lane != lane : !(c->keep & (1u << lane))) continue;
            for (j = first_at(L, rr); j < L->n && L->ev[j].rel == rr; j++) {
                const Ev *e = &L->ev[j];
                double tt = human_t(p, t, feel_lane(lane, e->kind), abs % 16);
                play_fx(p, c, lane, e, tt, IS_DRUM(e->kind) ? 0 : shift, pd->has_snd ? &pd->snd : NULL);
            }
        }
    }
    md_route_band(p->e);
}

/* ---- the song (songPlayStep, drumStep, muteOwnDrums, barHasDrums) ---- */
static int sec_part_of(const MdSong *S, int sec)
{
    int i, k = 0;
    char seen[65];
    if (S->sec_part[sec] >= 0) return S->sec_part[sec];
    for (i = 0; i < S->norder; i++) if (!memchr(seen, S->order[i], (size_t)k)) seen[k++] = S->order[i];
    for (i = 0; i < k; i++) if (seen[i] == S->sec[sec].name) return i % 2 == 1 ? P_B : P_A;
    return P_A;   /* not in the song: indexOf gives -1, which is even */
}

static int bar_has_drums(const MdSong *S, const Item *it)
{
    const Bar *b;
    int x;
    if (it->sec < 0 || it->bar >= S->sec[it->sec].nbars) return 0;
    b = &S->sec[it->sec].bars[it->bar];
    for (x = 0; x < b->n; x++) {
        const Entry *e = &b->x[x];
        const Clip *c;
        if (e->dm) return 1;
        if (e->clip < 0) continue;
        c = &S->clips[e->clip];
        if (e->lane >= 0 ? e->lane == MD_LAY_DRUMS : (c->keep & 1u) && c->has[MD_LAY_DRUMS] && c->lane[MD_LAY_DRUMS].n) return 1;
    }
    return 0;
}

static int mute_own_drums(const MdSong *S, const Item *it)
{
    if (it->part < 0 || !S->dr_on || (it->part == P_NONE && S->dr_own != OWN_ARR)) return 0;
    return S->dr_own == OWN_ARR || (S->dr_own == OWN_KEEP && (it->part == P_FA || it->part == P_FB));
}

/* a drum machine hit, at the drum machine's own volume */
static void play_dm(MdPlayer *p, const Ev *e, double t, int kit)
{
    Ev h = *e;
    h.v *= p->s->dr_vol;
    if (h.v > 0.001f) play_event(p, &h, t, 0, NULL, kit);
}
static void drum_step(MdPlayer *p, const Item *it, double t, int s)
{
    const MdSong *S = p->s;
    const Part *P;
    const EvList *bar;
    const Style *st = &STYLES[S->dr_style];
    int kit = S->dr_kit >= 0 ? S->dr_kit : st->kit, j, has_crash = 0, has_kick = 0;
    if (it->part < 0 || it->part == P_NONE) return;
    if (!(it->dr || S->dr_on)) return;
    /* a section that has its own drums keeps them in its verses, unless told otherwise */
    if (!it->dr && (it->part == P_A || it->part == P_B) && S->dr_own == OWN_KEEP && bar_has_drums(S, it)) return;
    P = &S->parts[it->part];
    if (!P->n) return;
    bar = &P->bars[it->i % P->n];
    for (j = 0; j < bar->n; j++) if (bar->ev[j].s == s) { has_crash |= bar->ev[j].kind == K_CRASH; has_kick |= bar->ev[j].kind == K_KICK; }
    for (j = 0; j <= bar->n + 1; j++) {   /* the bar's hits on this step, then the landing crash and kick after a change */
        Ev extra;
        const Ev *e;
        double tt;
        if (j < bar->n) { e = &bar->ev[j]; if (e->s != s) continue; }
        else {
            if (!(it->crash && s == 0)) break;
            if (j == bar->n ? has_crash : has_kick) continue;
            memset(&extra, 0, sizeof extra);
            extra.kind = j == bar->n ? K_CRASH : K_KICK; extra.v = j == bar->n ? 0.9f : 0.95f; extra.lane = MD_LAY_DRUMS; extra.snd = -1;
            e = &extra;
        }
        tt = human_t(p, t, feel_lane(MD_LAY_DRUMS, e->kind), s);
        if (st->shuffle > 0 && s % 4 == 2 && !S->mine[it->part]) tt += step_len(p) * st->shuffle;
        play_dm(p, e, tt, kit);
    }
}

static void song_step(MdPlayer *p, double t)
{
    const MdSong *S = p->s;
    int abs = abs_step(p), i, s, x, mute;
    const Item *it;
    const Bar *bar;
    if (!p->sp_on || abs < p->sp_start) return;
    i = (abs - p->sp_start) / 16; s = (abs - p->sp_start) % 16;
    if (i >= p->nlist) {
        if (p->sp_loop && p->nlist) { p->sp_start += p->nlist * 16; i = 0; }
        else { p->sp_on = 0; p->sp_idx = -1; return; }
    }
    p->sp_idx = i;
    it = &p->list[i];
    md_route_band(p->e);   /* the drum arrangement and recorded drum machine bars play through the band's path (as the web app does) */
    drum_step(p, it, t, s);
    if (it->sec < 0 || it->bar >= S->sec[it->sec].nbars) return;
    bar = &S->sec[it->sec].bars[it->bar];
    mute = mute_own_drums(S, it);
    for (x = 0; x < bar->n; x++) {
        const Entry *e = &bar->x[x];
        const Clip *c, *fc;
        int rel, shift, k, owner, has_fx, j;
        const MdPadFx *fx;
        const Snd *snd;
        if (e->dm) {   /* the drum machine, recorded with the section */
            if (mute) continue;
            md_route_band(p->e);
            for (j = 0; j < e->ev.n; j++) if (e->ev.ev[j].s == s) {
                const Ev *h = &e->ev.ev[j];
                double tt = human_t(p, t, feel_lane(MD_LAY_DRUMS, h->kind), s);
                if (e->style_shuffle_x1000 && s % 4 == 2) tt += step_len(p) * e->style_shuffle_x1000 / 1000.0;
                play_dm(p, h, tt, e->kit);
            }
            continue;
        }
        if (e->clip < 0) continue;
        c = &S->clips[e->clip];
        shift = S->key - c->key;
        rel = c->st0 + (((e->off + s) % c->len) + c->len) % c->len;
        if (e->turn) rel = c->st0 + c->len - 16 + s;   /* this bar is a turnaround (31-song-edit.js) */
        /* the pad's settings: its own snapshot, or (older sections) the pad's, if it still holds this catch */
        owner = -1; has_fx = 0; fx = NULL; snd = NULL;
        if (e->has_fx_key) { owner = e->owner; has_fx = e->has_fx; fx = &e->fx; snd = e->has_snd ? &e->snd : NULL; }
        else if (e->pad >= 0 && e->pad < NPAD && S->pads[e->pad].clip >= 0 && S->pads[e->pad].clip == e->clip_global && S->pads[e->pad].lane == e->lane) {
            const PadDef *pd = &S->pads[e->pad];
            owner = e->pad; has_fx = pd->has_fx; fx = &pd->fx; snd = pd->has_snd ? &pd->snd : NULL;
        }
        fc = e->src1 > 0 && !S->clips[e->src1 - 1].gone ? &S->clips[e->src1 - 1] : c;   /* its effects as its catch has them now */
        route_pad(p, owner, has_fx, fx, fc, 200000 + e->clip);
        for (k = 0; k < c->norder; k++) {
            int lane = c->order[k];
            const EvList *L = e->turn ? &c->turn[lane] : &c->lane[lane];
            if (e->lane >= 0 ? e->lane != lane : !(c->keep & (1u << lane))) continue;
            if (mute && lane == MD_LAY_DRUMS) continue;
            for (j = first_at(L, rel); j < L->n && L->ev[j].rel == rel; j++) {
                const Ev *h = &L->ev[j];
                double tt = human_t(p, t, feel_lane(lane, h->kind), s);
                play_fx(p, fc, lane, h, tt, IS_DRUM(h->kind) ? 0 : shift, snd);
            }
        }
    }
    md_route_band(p->e);
}

/* songRecordStep: at each bar line, what every playing pad is doing. Memory only grows now and then (doubling). */
static void record_step(MdPlayer *p)
{
    const MdSong *S = p->s;
    int abs = abs_step(p), i, n = 0;
    if (!p->rec_on || p->rec_done || abs % 16 || abs < p->rec_from) return;
    for (i = 0; i < NPAD; i++) if (p->pads[i].playing && S->pads[i].clip >= 0) n++;
    if (p->dm.on && p->dm.has_cur && p->dm.bar == abs / 16) n++;   /* the drum machine, as played */
    if (!n && !p->rec_started) return;   /* the take begins at the first bar a pad plays */
    if (!p->rec_started) {
        int best = 0;   /* masterCycle(null, true): the longest loop playing */
        for (i = 0; i < NPAD; i++) if (p->pads[i].playing && S->pads[i].clip >= 0 && S->clips[S->pads[i].clip].len > best) best = S->clips[S->pads[i].clip].len;
        if (!best) best = 16;
        p->rec_limit = S->rec_loops ? S->rec_loops * ((best + 8) / 16 > 1 ? (best + 8) / 16 : 1) : 0;
        p->rec_started = 1;
        p->rec_from = abs;   /* from now: the step the take's first bar starts on */
    }
    if (p->rec_nbars >= p->rec_capb) {
        int c = p->rec_capb ? p->rec_capb * 2 : 64, *b = (int *)realloc(p->rec_bar, sizeof(int) * (size_t)c);
        if (!b) { p->rec_done = 1; return; }
        p->rec_bar = b; p->rec_capb = c;
    }
    if (p->rec_nx + n > p->rec_capx) {
        int c = p->rec_capx ? p->rec_capx * 2 : 256;
        RecEntry *x;
        while (c < p->rec_nx + n) c *= 2;
        if (!(x = (RecEntry *)realloc(p->rec_x, sizeof(RecEntry) * (size_t)c))) { p->rec_done = 1; return; }
        p->rec_x = x; p->rec_capx = c;
    }
    for (i = 0; i < NPAD; i++) {
        const PadDef *d = &S->pads[i];
        RecEntry *x;
        int len;
        if (!p->pads[i].playing || d->clip < 0) continue;
        x = &p->rec_x[p->rec_nx++];
        len = S->clips[d->clip].len;
        x->pad = i; x->clip = d->clip; x->lane = d->lane; x->dm = 0;
        x->off = ((abs - p->pads[i].start) % len + len) % len;
        x->has_fx = d->has_fx; x->fx = d->fx; x->fx_json = S->j_pad_fx[i];
        x->has_snd = d->has_snd; x->snd_json = S->j_pad_snd[i];
    }
    if (p->dm.on && p->dm.has_cur && p->dm.bar == abs / 16) {
        RecEntry *x = &p->rec_x[p->rec_nx];
        memset(x, 0, sizeof *x);
        x->pad = -1; x->clip = -1; x->lane = MD_LAY_DRUMS; x->dm = 1;
        x->dm_part = p->dm.part; x->dm_i = p->dm.i; x->dm_crash = p->dm.crash; x->dm_style = S->dr_style; x->dm_kit = S->dr_kit;
        p->dm.rec = p->rec_nx++;
    }
    p->rec_bar[p->rec_nbars++] = n;
    if (p->rec_limit && p->rec_nbars >= p->rec_limit) p->rec_done = 1;   /* done: md_player_record_stop finishes it */
}

/* ---- the drum machine (js/25-drum-machine.js) */
static int nothing_running(const MdPlayer *p);
static int dm_bars(const MdPlayer *p, int part) { int n = p->s->parts[part].n; return n > 0 ? n : 1; }
static int dm_fill_into(int verse) { return verse == P_B ? P_FB : P_FA; }
static void dm_off(MdPlayer *p) { p->dm.on = 0; p->dm.q = MD_DMQ_NONE; p->dm.has_cur = 0; if (nothing_running(p)) p->running = 0; }
/* dmDecide: what plays on a bar, once, at its first step */
static void dm_decide(MdPlayer *p, int bar)
{
    int part, i = 0, crash = 0, prev = p->dm.has_cur && p->dm.bar == bar - 1;
    if (!p->dm.on || bar < p->dm.start_bar) return;
    if (bar == p->dm.start_bar || !prev) part = p->dm.intro && bar == p->dm.start_bar ? P_I : p->dm.verse;
    else {
        int pp = p->dm.part, len = dm_bars(p, pp);
        if (p->dm.q == MD_DMQ_STOP) { dm_off(p); return; }
        if (p->dm.q == MD_DMQ_END) { part = P_E; p->dm.q = MD_DMQ_NONE; }
        else if (p->dm.q == MD_DMQ_FILL) { part = dm_fill_into(p->dm.verse); p->dm.q = MD_DMQ_NONE; }
        else if (p->dm.q == MD_DMQ_SWITCH) { part = p->dm.verse; crash = 1; p->dm.q = MD_DMQ_NONE; }
        else if (pp == P_E) { if (p->dm.i + 1 < len) { part = P_E; i = p->dm.i + 1; } else { dm_off(p); return; } }
        else if (p->dm.i + 1 < len) { part = pp; i = p->dm.i + 1; }
        else if (pp == P_I || pp == P_FA || pp == P_FB) { part = p->dm.verse; crash = 1; }
        else { part = p->dm.verse; i = pp == p->dm.verse ? (p->dm.i + 1) % dm_bars(p, p->dm.verse) : 0; }
    }
    p->dm.has_cur = 1; p->dm.bar = bar; p->dm.part = part; p->dm.i = i; p->dm.crash = crash; p->dm.rec = -1;
}
static void dm_step(MdPlayer *p, double t)
{
    int abs = abs_step(p), bar = abs / 16, s = abs % 16;
    Item it;
    if (!p->dm.on) return;
    if (s == 0) dm_decide(p, bar);
    if (!p->dm.on || !p->dm.has_cur || p->dm.bar != bar) return;
    memset(&it, 0, sizeof it);
    it.sec = -1; it.dr = 1; it.part = p->dm.part; it.i = p->dm.i; it.crash = p->dm.crash;
    md_route_band(p->e);
    drum_step(p, &it, t, s);
}

/* Follow the pads (Build 6.3): the notes the pads will play in the bar about to start (from abs), by pitch class, for
   the band to find their chord. Bass counts more (it says the root), the lead less; drums not at all. */
static void pads_pcs(const MdPlayer *p, int abs, float *w)
{
    const MdSong *S = p->s;
    int i, k, x;
    memset(w, 0, 12 * sizeof *w);
    for (i = 0; i < NPAD; i++) {
        const PadState *ps = &p->pads[i];
        const PadDef *pd = &S->pads[i];
        const Clip *c;
        int start, shift;
        if (pd->clip < 0) continue;
        if (ps->playing && !(ps->queued == 2 && ps->at <= abs)) start = ps->start;
        else if (ps->queued == 1 && ps->at < abs + 16) start = ps->at;
        else continue;
        c = &S->clips[pd->clip];
        if (c->len <= 0) continue;
        shift = S->key - c->key;
        for (k = 0; k < c->norder; k++) {
            int lane = c->order[k];
            const EvList *L = &c->lane[lane];
            float lw = lane == MD_LAY_BASS ? 1.5f : lane == MD_LAY_LEAD || lane == MD_LAY_RISE ? 0.6f : 1;
            if (lane == MD_LAY_DRUMS || (pd->lane >= 0 ? pd->lane != lane : !(c->keep & (1u << lane)))) continue;
            for (x = abs; x < abs + 16; x++) {
                int rel, j;
                if (x < start) continue;
                rel = c->st0 + (x - start) % c->len;
                for (j = first_at(L, rel); j < L->n && L->ev[j].rel == rel; j++) {
                    const Ev *e = &L->ev[j];
                    int q, m;
                    if (IS_DRUM(e->kind)) continue;
                    m = e->m + shift;
                    w[((m % 12) + 12) % 12] += lw * (e->d < 16 ? e->d : 16) * e->v;
                    for (q = 0; q < e->nivs && q < MAXIVS; q++) w[(((m + e->ivs[q]) % 12) + 12) % 12] += lw * 0.7f * (e->d < 16 ? e->d : 16) * e->v;
                }
            }
        }
    }
}

/* one step of the clock (clipStep) */
static void clip_step(MdPlayer *p, double t)
{
    play_live(p, t);
    play_pads(p, t);
    dm_step(p, t);
    record_step(p);
    song_step(p, t);
}

void md_player_run(MdPlayer *p, double until)
{
    while (p->running && p->next_time < until) {
        if (p->step % 16 == 0) md_fx_clock(p->e, p->next_time, p->s->bpm);   /* the effects that follow the tempo */
        md_route_band(p->e);
        md_band_drum_machine(p->band, p->dm.on && p->dm.has_cur);
        md_band_step(p->band, p->e, p->next_time, p->step % 16, p->bar, p->band_on);   /* playStep */
        clip_step(p, p->next_time);
        p->next_time += step_len(p);
        p->step++;
        if (p->step % 16 == 0) {
            p->bar++;
            if (p->band_on && md_band_wants_pads(p->band)) { float w[12]; pads_pcs(p, abs_step(p), w); md_band_follow_pads(p->band, w); }
            md_band_bar(p->band, p->bar);   /* barTick */
        }
    }
}

/* startMusic */
static void start_clock(MdPlayer *p)
{
    p->step = 0; p->bar = 0;
    p->next_time = md_time(p->e) + 0.12;
    p->running = 1;
    md_band_reset(p->band);
}
/* rephaseClock(true): put the clock on a fresh bar so whatever starts now sits on the bar */
static void rephase(MdPlayer *p) { p->bar += 1; p->step = p->bar * 16; }

static int nothing_running(const MdPlayer *p)
{
    int i;
    if (p->sp_on || p->live >= 0 || p->band_on || p->dm.on) return 0;
    for (i = 0; i < NPAD; i++) if (p->pads[i].playing || p->pads[i].queued) return 0;
    return 1;
}

/* drumPlan(list, what) */
static void drum_plan(MdPlayer *p, int song)
{
    const MdSong *S = p->s;
    int n = p->nlist, i, first_chip, last_chip, whole_end, ending, intro, prev, b0;
    Item *out = p->list;
    for (i = 0; i < n; i++) { out[i].part = -1; out[i].i = 0; out[i].crash = 0; out[i].dr = 0; }
    if (!S->dr_on || !n) return;
    first_chip = out[0].chip; last_chip = out[n - 1].chip;
    whole_end = !song || last_chip == S->norder - 1;
    ending = song && S->dr_end && whole_end;
    intro = song && S->dr_intro && first_chip == 0;
    prev = intro ? P_I : -1;
    for (b0 = 0; b0 < n;) {   /* blocks: runs of bars from one chip of the song line (one block for a section) */
        int b1 = b0, verse, into, has_next, b;
        while (b1 < n && (!song || out[b1].chip == out[b0].chip)) b1++;
        has_next = song ? b1 < n : 1;
        verse = sec_part_of(S, out[b0].sec);
        into = has_next ? sec_part_of(S, song ? out[b1].sec : out[b0].sec) : ending ? P_E : -1;
        for (b = b0; b < b1; b++) {
            int last = b == b1 - 1, part = verse, k;
            if (S->dr_fills && last && into >= 0 && verse != P_NONE && (!song || has_next || ending)) part = into == P_B ? P_FB : P_FA;
            else if (S->dr_phrase && (b - b0 + 1) % 8 == 0 && !last && verse != P_NONE) part = P_FA;
            if (song) for (k = 0; k < S->nedits; k++) if (S->edits[k].chip == out[b].chip && S->edits[k].bar == out[b].bar) part = S->edits[k].part;
            out[b].part = part; out[b].i = b - b0;
            out[b].crash = (prev == P_FA || prev == P_FB || prev == P_I) && (part == P_A || part == P_B);
            prev = part;
        }
        b0 = b1;
    }
    if (intro) {
        int ni = S->parts[P_I].n;
        memmove(out + ni, out, sizeof(Item) * (size_t)n);
        for (i = 0; i < ni; i++) { Item it = { -1, 0, -1, 1, P_I, 0, 0 }; it.i = i; out[i] = it; }
        n += ni;
    }
    if (ending) {
        int ne = S->parts[P_E].n;
        for (i = 0; i < ne; i++) { Item it = { -1, 0, -1, 1, P_E, 0, 0 }; it.i = i; out[n + i] = it; }
        n += ne;
    }
    p->nlist = n;
}

/* playList */
static void play_list(MdPlayer *p, int loop, int what)
{
    int i;
    if (!p->nlist) return;
    if (p->rec_on) p->rec_done = 1;   /* playing the song stops recording */
    for (i = 0; i < NPAD; i++) { p->pads[i].playing = 0; p->pads[i].queued = 0; }
    p->live = -1;
    p->band_on = p->band_wanted = 0;   /* quietForSong */
    if (!p->running) start_clock(p); else rephase(p);
    drum_plan(p, what == 0);
    p->sp_on = 1; p->sp_loop = loop; p->sp_what = what; p->sp_start = abs_step(p); p->sp_idx = -1;
    p->dm.on = 0; p->dm.q = MD_DMQ_NONE; p->dm.has_cur = 0;   /* the song has its own drums */
}

void md_player_song(MdPlayer *p, int from_block)
{
    const MdSong *S = p->s;
    int ci, b, n = 0;
    for (ci = from_block < 0 ? 0 : from_block; ci < S->norder; ci++) {   /* songList */
        int si = sec_index(S, S->order[ci]);
        if (si < 0) continue;
        for (b = 0; b < S->sec[si].nbars && n < p->cap; b++) { Item it = { si, b, ci, 0, -1, 0, 0 }; it.bar = b; p->list[n++] = it; }
    }
    p->nlist = n;
    play_list(p, 0, 0);
}

void md_player_section(MdPlayer *p, char section, int loop)
{
    const MdSong *S = p->s;
    int si = sec_index(S, section), b, n = 0;
    if (si < 0) return;
    for (b = 0; b < S->sec[si].nbars && n < p->cap; b++) { Item it = { si, b, 0, 0, -1, 0, 0 }; it.bar = b; p->list[n++] = it; }
    p->nlist = n;
    play_list(p, loop, 1);
}

/* togglePad and launchPoint */
static int next_boundary(int abs, int s0, int len) { return abs <= s0 ? s0 : s0 + (abs - s0 + len - 1) / len * len; }
static int launch_point(MdPlayer *p, int exclude, int exclude_live)
{
    const MdSong *S = p->s;
    int abs = abs_step(p), i, best_len = 0, best_s = 0;
    if (S->launch == 2) return abs;
    if (S->launch == 1) return (p->bar + 1) * 16;
    for (i = 0; i < NPAD; i++) {   /* masterCycle: the longest loop playing */
        int len;
        if (i == exclude || !p->pads[i].playing || S->pads[i].clip < 0) continue;
        len = S->clips[S->pads[i].clip].len;
        if (len > best_len) { best_len = len; best_s = p->pads[i].start; }
    }
    if (!exclude_live && p->live >= 0 && abs >= p->live_begin && S->clips[p->live].len > best_len) { best_len = S->clips[p->live].len; best_s = p->live_start; }
    if (best_len) return next_boundary(abs, best_s, best_len);
    for (i = 0; i < NPAD; i++) if (i != exclude && p->pads[i].queued == 1) return p->pads[i].at;
    if (!exclude_live && p->live >= 0 && p->live_begin > abs) return p->live_begin;
    return (p->bar + 1) * 16;
}

/* launch: the song's launch timing (st.launchQ), or 2 for straight away */
static void pad_press(MdPlayer *p, int i, int launch)
{
    const MdSong *S = p->s;
    PadState *ps;
    int abs0;
    if (i < 0 || i >= NPAD || S->pads[i].clip < 0) return;
    ps = &p->pads[i];
    abs0 = p->running ? abs_step(p) : 0;
    if (ps->playing) {
        int len = S->clips[S->pads[i].clip].len;
        if (ps->queued == 2 && launch != 2) { ps->queued = 0; return; }
        /* stopping: let its own loop finish (or the bar, or right now) */
        ps->at = launch == 2 ? abs0 : launch == 1 ? (p->bar + 1) * 16 : next_boundary(abs0, ps->start, len);
        ps->queued = 2;
        /* a turnaround at the end needs a whole bar */
        if (launch != 2 && S->pads[i].turn == TURN_END && ps->at - abs0 < 19) ps->at += 16;
    } else {
        if (ps->queued == 1 && launch != 2) { ps->queued = 0; return; }
        if (!p->running) { start_clock(p); ps->at = 0; }
        else if (nothing_running(p)) { rephase(p); ps->at = abs_step(p); }
        else ps->at = launch == 2 ? abs0 : launch_point(p, i, 0);
        ps->queued = 1;
    }
}
void md_player_pad(MdPlayer *p, int i) { pad_press(p, i, p->s->launch); }
void md_player_pad_now(MdPlayer *p, int i) { pad_press(p, i, 2); }

/* "Stop all pads" (js/13-dice.js): the ones playing stop at the next bar line; ones waiting to start still start */
void md_player_stop_pads(MdPlayer *p)
{
    int i, at = (p->bar + 1) * 16;
    if (!p->running) return;
    for (i = 0; i < NPAD; i++) if (p->pads[i].playing) { p->pads[i].queued = 2; p->pads[i].at = at; }
}

void md_player_swap_pads(MdPlayer *p, int a, int b)
{
    PadState t;
    if (a < 0 || b < 0 || a >= NPAD || b >= NPAD || a == b) return;
    t = p->pads[a]; p->pads[a] = p->pads[b]; p->pads[b] = t;
}

/* launchClip(c, null, true) and stopClip(): "Play alone" on the shelf */
void md_player_listen(MdPlayer *p, int c)
{
    const MdSong *S = p->s;
    int others;
    if ((c = c == MD_SCRATCH ? S->scratch : cat_clip(S, c)) < 0) { p->live = -1; return; }
    p->band_on = p->band_wanted = 0;   /* playing alone: the band stops */
    if (!p->running) start_clock(p);
    if (p->sp_on) { p->sp_on = 0; p->sp_idx = -1; }   /* stopSong */
    p->live = -1;
    others = !nothing_running(p);
    if (!others) rephase(p);
    p->live_begin = others ? launch_point(p, -1, 1) : abs_step(p);
    p->live_start = p->live_begin;
    p->live = c;
    p->live_pad = -1;
}

void md_player_listen_pad(MdPlayer *p, int c, int pad)
{
    md_player_listen(p, c);
    if (p->live >= 0 && pad >= 0 && pad < NPAD && p->s->pads[pad].clip >= 0) p->live_pad = pad;
}

void md_player_skip(MdPlayer *p, int bars)
{
    if (!p->sp_on || bars <= 0) return;
    if (bars > p->nlist - 1) bars = p->nlist - 1;
    p->sp_start -= bars * 16;   /* the bar played is counted from sp_start, so this moves the song on */
}

void md_player_stop(MdPlayer *p)
{
    int i;
    p->sp_on = 0; p->sp_idx = -1; p->live = -1;
    p->band_on = p->band_wanted = 0;
    p->dm.on = 0; p->dm.q = MD_DMQ_NONE; p->dm.has_cur = 0;
    if (p->rec_on) p->rec_done = 1;
    for (i = 0; i < NPAD; i++) { p->pads[i].playing = 0; p->pads[i].queued = 0; }
    p->running = 0;
}

/* the drum machine's buttons (dmStart, dmVerse, dmFill, dmEnd, dmStop) */
void md_player_dm_start(MdPlayer *p, int verse)
{
    int bar;
    if (verse == MD_DM_A || verse == MD_DM_B) p->dm.verse = verse == MD_DM_B ? P_B : P_A;
    if (p->sp_on) { p->sp_on = 0; p->sp_idx = -1; }   /* stopSong */
    if (!p->running) { start_clock(p); bar = 0; }
    else if (nothing_running(p)) { rephase(p); bar = p->bar; }
    else bar = (abs_step(p) + 16) / 16;   /* the next bar line */
    p->dm.on = 1; p->dm.start_bar = bar; p->dm.q = MD_DMQ_NONE; p->dm.has_cur = 0;
}
void md_player_dm_verse(MdPlayer *p, int verse)
{
    int v = verse == MD_DM_B ? P_B : P_A;
    if (!p->dm.on) { md_player_dm_start(p, verse); return; }
    if (v == p->dm.verse && !p->dm.q) return;
    p->dm.verse = v;
    p->dm.q = p->dm.autofill ? MD_DMQ_FILL : MD_DMQ_SWITCH;
}
void md_player_dm_fill(MdPlayer *p)
{
    int abs = abs_step(p), bar = abs / 16;
    if (!p->dm.on) return;
    /* early in a verse bar: this bar becomes the fill (its first half is the same groove, so it carries on) */
    if (p->dm.has_cur && p->dm.bar == bar && abs % 16 < 8 && (p->dm.part == P_A || p->dm.part == P_B)) {
        p->dm.part = dm_fill_into(p->dm.verse); p->dm.i = 0;
        if (p->rec_on && p->dm.rec >= 0 && p->dm.rec < p->rec_nx && p->rec_x[p->dm.rec].dm) p->rec_x[p->dm.rec].dm_part = p->dm.part;
    } else p->dm.q = MD_DMQ_FILL;
}
void md_player_dm_end(MdPlayer *p) { if (p->dm.on) p->dm.q = MD_DMQ_END; }
void md_player_dm_stop(MdPlayer *p, int now)
{
    if (!p->dm.on) return;
    if (now || !p->dm.has_cur) dm_off(p); else p->dm.q = MD_DMQ_STOP;
}
void md_player_dm_options(MdPlayer *p, int intro, int autofill) { p->dm.intro = !!intro; p->dm.autofill = !!autofill; }
void md_player_dm_state(const MdPlayer *p, MdDrumState *o)
{
    static const int map[NPART] = { MD_DM_INTRO, MD_DM_A, MD_DM_B, MD_DM_FILL_A, MD_DM_FILL_B, MD_DM_END };
    int abs = abs_step(p);
    memset(o, 0, sizeof *o);
    o->on = p->dm.on; o->verse = p->dm.verse == P_B ? MD_DM_B : MD_DM_A; o->intro = p->dm.intro; o->autofill = p->dm.autofill;
    o->queued = p->dm.on ? p->dm.q : MD_DMQ_NONE;
    o->part = p->dm.on && p->dm.has_cur && p->dm.part >= 0 && p->dm.part < NPART ? map[p->dm.part] : -1;
    o->bar = p->dm.i; o->bars = o->part >= 0 ? dm_bars(p, p->dm.part) : 0;
    o->starts_in = p->dm.on && p->dm.start_bar * 16 > abs ? p->dm.start_bar * 16 - abs : 0;
}

/* the song's drum style and kit */
int md_drum_styles(void) { return NSTYLE; }
const char *md_drum_style_name(int i) { return i >= 0 && i < NSTYLE ? STYLES[i].name : ""; }
int md_drum_style_bpm(int i) { return i >= 0 && i < NSTYLE ? STYLES[i].bpm : 0; }
int md_drum_style_kit(int i) { return i >= 0 && i < NSTYLE ? STYLES[i].kit : MD_KIT_GATED; }
void md_song_drums(const MdSong *s, int *style, int *kit) { if (style) *style = s->dr_style; if (kit) *kit = s->dr_kit; }
float md_song_drum_vol(const MdSong *s) { return s->dr_vol; }
static void kit_key(int k, char *o, size_t n)
{
    static const char *const names[5] = { "gated", "tight", "heavy", "brushes", "industrial" };
    if (k >= MD_GMD && k < MD_GMD + 128) snprintf(o, n, "gmd:%d", k - MD_GMD);
    else snprintf(o, n, "%s", k >= 0 && k < 5 ? names[k] : "gated");
}
static MdJson *song_json(MdSong *s);
static MdJson *obj_item(MdJson *o, const char *key);
static MdJson *obj_put(MdJson *o, const char *key, MdJsonType t);
static int put_str(MdJson *o, const char *key, const char *v);
static int put_num(MdJson *o, const char *key, const char *text);
int md_song_set_drums(MdSong *s, int style, int kit)
{
    MdJson *song, *dr;
    char kn[16];
    if (style < 0 || style >= NSTYLE) style = s->dr_style;
    if (style == s->dr_style && kit == s->dr_kit) return 0;
    if (!(song = song_json(s))) return -1;
    if (!md_json_is(dr = obj_item(song, "drums"), MDJ_OBJ) && !(dr = obj_put(song, "drums", MDJ_OBJ))) return -1;
    if (put_str(dr, "style", style_keys[style])) return -1;
    if (kit < 0) { if (!obj_put(dr, "kit", MDJ_NULL)) return -1; }
    else { kit_key(kit, kn, sizeof kn); if (put_str(dr, "kit", kn)) return -1; }
    if (style != s->dr_style) { s->dr_style = style; if (build_parts(s)) return -1; }
    s->dr_kit = kit;
    s->song_changed = 1; s->changes++;
    return 1;
}

/* the drum arrangement under the song (SONG.drums.on, as the phone's Song tab sets it; Build 6.5). Off stops it at
   once; on is planned from the next time the song or a section starts */
int md_song_drums_on(const MdSong *s) { return s->dr_on; }
int md_song_set_drums_on(MdSong *s, int on)
{
    MdJson *song, *dr;
    on = !!on;
    if (on == s->dr_on) return 0;
    if (!(song = song_json(s))) return -1;
    if (!md_json_is(dr = obj_item(song, "drums"), MDJ_OBJ) && !(dr = obj_put(song, "drums", MDJ_OBJ))) return -1;
    if (!obj_put(dr, "on", on ? MDJ_TRUE : MDJ_FALSE)) return -1;
    s->dr_on = on;
    s->song_changed = 1; s->changes++;
    return 1;
}
/* the drum machine's own volume, 0 to 1.5, saved as SONG.drums.vol (Build 6.4) */
int md_song_set_drum_vol(MdSong *s, float v)
{
    MdJson *song, *dr;
    char t[16];
    v = floorf(v * 20 + 0.5f) / 20;
    if (v < 0) v = 0;
    if (v > 1.5f) v = 1.5f;
    if (fabsf(v - s->dr_vol) < 0.001f) return 0;
    if (!(song = song_json(s))) return -1;
    if (!md_json_is(dr = obj_item(song, "drums"), MDJ_OBJ) && !(dr = obj_put(song, "drums", MDJ_OBJ))) return -1;
    snprintf(t, sizeof t, "%.2f", v);
    if (put_num(dr, "vol", t)) return -1;
    s->dr_vol = v;
    s->song_changed = 1; s->changes++;
    return 1;
}

/* the band's own switch (the top button in js/19-start.js): the clock starts if it isn't running; stopping the band
   stops the clock if nothing else is playing */
void md_player_band(MdPlayer *p, int on)
{
    if (on) {
        p->band_wanted = p->band_on = 1;
        if (!p->running) start_clock(p);
    } else {
        p->band_wanted = p->band_on = 0;
        if (nothing_running(p)) p->running = 0;
    }
}
int md_player_band_on(const MdPlayer *p) { return p->band_on; }
void md_player_band_levels(MdPlayer *p, const float *mix)
{
    MdSettings set = *md_settings(p->e);
    int i;
    for (i = 0; i < 8; i++) set.mix[i] = mix[i] < 0 ? 0 : mix[i];
    md_set_settings(p->e, &set);
}
MdBand *md_player_band_get(MdPlayer *p) { return p->band; }

void md_song_master(const MdSong *s, MdMaster *out) { *out = s->master; }
void md_player_set_master(MdPlayer *p, MdSong *s, const MdMaster *m)
{
    if (!memcmp(&s->master, m, sizeof *m)) return;
    s->master = *m; s->master_set = 1;
    s->band_changed = 1; s->changes++;
    if (p) md_set_master(p->e, m);
}

void md_player_set_bpm(MdPlayer *p, MdSong *s, float bpm)
{
    if (bpm < 40) bpm = 40;
    if (bpm > 240) bpm = 240;
    if (s->bpm == bpm) return;
    s->bpm = bpm; s->set.bpm = bpm; s->band.bpm = bpm;
    s->band_changed = 1; s->changes++;
    if (p) {
        MdSettings set = *md_settings(p->e);
        MdBandSet b;
        set.bpm = bpm;
        md_set_settings(p->e, &set);
        md_band_get(p->band, &b);
        b.bpm = bpm;
        md_band_set(p->band, &b);
    }
}
void md_player_meters(MdPlayer *p, float *out) { md_meters(p->e, out); }
void md_player_lay_loudness(MdPlayer *p, float *out) { md_lay_loudness(p->e, out); }
void md_player_lay_trim(MdPlayer *p, const float *trim) { md_set_lay_trim(p->e, trim); }
const MdBandSet *md_song_band(const MdSong *s) { return &s->band; }

/* The Band screen's settings that the phone keeps in st: the energy, the band brain, the feel and the mixer levels.
   (Parts switched off or played alone aren't kept, as on the phone: LAYER_OFF is "for this visit only".) */
int md_song_set_band(MdSong *s, const MdBandSet *b)
{
    MdBandSet *o = &s->band;
    int i, diff = o->inten != b->inten || o->brain != b->brain || o->groove != b->groove || o->swing != b->swing ||
                  o->human != b->human || o->fills != b->fills || o->ac_freq != b->ac_freq || o->am_on != b->am_on ||
                  o->am_preset != b->am_preset, sty = o->style != b->style || o->blend != b->blend || o->follow != b->follow ||
                  o->surprise != b->surprise || o->memory != b->memory;
    for (i = 0; i < 8; i++) if (o->mix[i] != b->mix[i]) diff = 1;
    if (!diff && !sty) return 0;
    o->inten = b->inten; o->brain = b->brain; o->groove = b->groove; o->swing = b->swing; o->human = b->human; o->fills = b->fills;
    o->ac_freq = b->ac_freq; o->am_on = b->am_on; o->am_preset = b->am_preset;
    o->style = b->style; o->blend = b->blend; o->follow = b->follow; o->surprise = b->surprise; o->memory = b->memory;
    if (sty) s->bstyle_set = 1;
    for (i = 0; i < 8; i++) o->mix[i] = b->mix[i];
    s->band_changed = 1; s->changes++;
    return 1;
}

static const char *const RHY_NAMES[MD_RHY_COUNT] = { "chug", "gallop", "sustain", "bossa", "twang", "off" };
static const char *const BSTY_NAMES[MD_BSTY_COUNT] = { "pulse", "octave", "sub", "pick", "upright", "grit" };
/* the synth lead voices in LEADS order, and the ones on when st.leads doesn't say (load_band) */
static const char *const LEAD_NAMES[12] = { "synth", "guitar", "square", "brass", "pluck", "bell", "supersaw", "organ", "nylon", "twang", "lofi", "choir" };
static const int LEAD_ON[12] = { 1, 1, 0, 1, 0, 0 };

void md_song_sound(const MdSong *s, MdSound *o)
{
    const MdBandSet *b = &s->band;
    int i;
    memset(o, 0, sizeof *o);
    o->reverb = s->set.reverb; o->delay = s->set.delay; o->feedback = s->set.feedback; o->drive = s->set.drive;
    o->sidechain = s->set.sidechain; o->width = s->set.width; o->warmth = s->set.warmth; o->gate = s->set.gate;
    for (i = 0; i < 8; i++) o->lay[i] = s->lay_fx[i];
    snprintf(o->kit, sizeof o->kit, "%s", b->kit); snprintf(o->bass, sizeof o->bass, "%s", b->bass_name);
    snprintf(o->pad, sizeof o->pad, "%s", b->pad); snprintf(o->arp, sizeof o->arp, "%s", b->arp);
    snprintf(o->ac, sizeof o->ac, "%s", b->ac); snprintf(o->tone, sizeof o->tone, "%s", b->tone);
    snprintf(o->rhythm, sizeof o->rhythm, "%s", b->rhythm >= 0 && b->rhythm < MD_RHY_COUNT ? RHY_NAMES[b->rhythm] : "chug");
    o->nleads = b->nleads;
    for (i = 0; i < b->nleads && i < MD_BAND_LEADS; i++) snprintf(o->leads[i], sizeof o->leads[i], "%s", b->leads[i]);
}

int md_song_set_sound(MdSong *s, const MdSound *n)
{
    MdSound o;
    MdBandSet *b = &s->band, def;
    int i, k;
    md_song_sound(s, &o);
    for (i = 0; i < 8; i++) if (memcmp(&o.lay[i], &n->lay[i], sizeof o.lay[i])) s->lay_set[i] = 1;
    if (!memcmp(&o, n, sizeof o)) return 0;
    s->set.reverb = n->reverb; s->set.delay = n->delay; s->set.feedback = n->feedback; s->set.drive = n->drive;
    s->set.sidechain = n->sidechain; s->set.width = n->width; s->set.warmth = n->warmth; s->set.gate = n->gate;
    for (i = 0; i < 8; i++) s->lay_fx[i] = n->lay[i];
    /* as load_settings and load_band read them */
    if ((k = pad_of(n->pad)) >= 0) s->set.pad_inst = (MdPadInst)k;
    if ((k = bass_of(n->bass)) >= 0) s->set.bass_inst = (MdBassInst)k;
    if ((k = kit_of(n->kit)) >= 0) s->set.kit = (MdKit)k;
    k = md_gm_code(n->tone); s->set.gtr_tone = k >= MD_GM && k < MD_GM + 128 ? k : -1;
    md_band_default(&def);
    snprintf(b->kit, sizeof b->kit, "%s", n->kit); snprintf(b->pad, sizeof b->pad, "%s", n->pad);
    snprintf(b->arp, sizeof b->arp, "%s", n->arp); snprintf(b->ac, sizeof b->ac, "%s", n->ac);
    snprintf(b->bass_name, sizeof b->bass_name, "%s", n->bass); snprintf(b->tone, sizeof b->tone, "%s", n->tone);
    k = find_name(RHY_NAMES, MD_RHY_COUNT, n->rhythm); b->rhythm = k >= 0 ? k : def.rhythm;
    k = find_name(BSTY_NAMES, MD_BSTY_COUNT, n->bass); if (k >= 0) b->bass = k;
    b->arp_inst = md_inst_from_name(b->arp); if (b->arp_inst < 0) b->arp_inst = MD_INST_SQUARE;
    b->ac_inst = md_inst_from_name(b->ac); if (b->ac_inst < 0) b->ac_inst = MD_INST_PLUCK;
    b->nleads = 0;
    for (i = 0; i < n->nleads && i < MD_BAND_LEADS; i++) snprintf(b->leads[b->nleads++], sizeof b->leads[0], "%s", n->leads[i]);
    if (!b->nleads) { strcpy(b->leads[0], "synth"); b->nleads = 1; }   /* leadRotation: ['synth'] when none is on */
    s->sound_changed = 1; s->changes++;
    return 1;
}

void md_player_sound(MdPlayer *p, const MdSong *s)
{
    MdSettings set = *md_settings(p->e);
    MdBandSet b;
    int i;
    set.reverb = s->set.reverb; set.delay = s->set.delay; set.feedback = s->set.feedback; set.drive = s->set.drive;
    set.sidechain = s->set.sidechain; set.width = s->set.width; set.warmth = s->set.warmth; set.gate = s->set.gate;
    set.pad_inst = s->set.pad_inst; set.bass_inst = s->set.bass_inst; set.kit = s->set.kit; set.gtr_tone = s->set.gtr_tone;
    md_set_settings(p->e, &set);
    for (i = 0; i < 8; i++) md_set_layer_fx(p->e, (MdLayer)i, &s->lay_fx[i]);
    md_band_get(p->band, &b);
    memcpy(b.kit, s->band.kit, sizeof b.kit); memcpy(b.pad, s->band.pad, sizeof b.pad); memcpy(b.arp, s->band.arp, sizeof b.arp);
    memcpy(b.ac, s->band.ac, sizeof b.ac); memcpy(b.bass_name, s->band.bass_name, sizeof b.bass_name); memcpy(b.tone, s->band.tone, sizeof b.tone);
    b.rhythm = s->band.rhythm; b.bass = s->band.bass; b.arp_inst = s->band.arp_inst; b.ac_inst = s->band.ac_inst;
    b.nleads = s->band.nleads; memcpy(b.leads, s->band.leads, sizeof b.leads);
    md_band_set(p->band, &b);
}

static int add_catch(MdSong *s, MdPlayer *p, const char *json, size_t len, int *pad, int to_pad);
int md_player_band_catch(MdPlayer *p, MdSong *s, int bars, const char *name, int *pad, char *err, size_t errlen)
{
    size_t n;
    char *j;
    int ci;
    if (pad) *pad = -1;
    if (!p->running) { snprintf(err, errlen, "Start the band first"); return -1; }
    if (!(j = md_band_catch(p->band, bars, p->bar, name, &n, err, errlen))) return -1;
    ci = add_catch(s, p, j, n, pad, pad != NULL);
    free(j);
    if (ci < 0) snprintf(err, errlen, "Couldn't keep the catch (out of memory)");
    return ci;
}

/* room for the longest list: the whole song line, or the longest section, with intro and ending */
static int player_fit(MdPlayer *p)
{
    const MdSong *s = p->s;
    int i, most = 0, cap = 0;
    Item *l;
    for (i = 0; i < s->norder; i++) { int si = sec_index(s, s->order[i]); if (si >= 0) cap += s->sec[si].nbars; }
    for (i = 0; i < s->nsec; i++) if (s->sec[i].nbars > most) most = s->sec[i].nbars;
    if (most > cap) cap = most;
    cap += s->parts[P_I].n + s->parts[P_E].n + 1;
    if (cap <= p->cap && p->list) return 0;
    if (!(l = (Item *)realloc(p->list, sizeof(Item) * (size_t)cap))) return -1;
    p->list = l; p->cap = cap;
    return 0;
}

MdPlayer *md_player_new(MdEngine *e, const MdSong *s, uint32_t seed)
{
    MdPlayer *p = (MdPlayer *)calloc(1, sizeof(MdPlayer));
    int i;
    if (!p) return NULL;
    p->e = e; p->s = s; p->rng = seed ? seed : 1; p->live = -1; p->live_pad = -1;
    p->dm.intro = 1; p->dm.autofill = 1; p->dm.verse = P_A; p->dm.part = -1; p->dm.rec = -1;
    for (i = 0; i < 8; i++) prand(p);
    if (player_fit(p) || !(p->band = md_band_new((seed ? seed : 1) * 2654435761u + 12345))) { free(p->list); free(p); return NULL; }
    md_band_set(p->band, &s->band);
    md_set_settings(e, &s->set);
    md_set_master(e, &s->master);
    for (i = 0; i < 8; i++) md_set_layer_fx(e, (MdLayer)i, &s->lay_fx[i]);
    md_set_pad_volume(e, 1.0f);   /* st.padVol isn't read back by the web app after a reload, so it's 1 */
    md_route_band(e);
    return p;
}

void md_player_free(MdPlayer *p)
{
    if (!p) return;
    free(p->list); free(p->rec_x); free(p->rec_bar);
    md_band_free(p->band);
    free(p);
}

void md_player_state(const MdPlayer *p, MdPlayerState *o)
{
    int i;
    memset(o, 0, sizeof *o);
    o->running = p->running; o->song_on = p->sp_on; o->step = abs_step(p); o->band_on = p->band_on;
    o->item = p->sp_idx; o->items = p->nlist; o->listening = p->live >= 0 && p->live == p->s->scratch ? MD_SCRATCH : clip_cat(p->s, p->live);
    o->block = p->sp_on && p->sp_what == 0 && p->sp_idx >= 0 && p->sp_idx < p->nlist ? p->list[p->sp_idx].chip : -1;
    o->next_time = p->next_time;
    o->recording = !p->rec_on ? 0 : p->rec_done ? 3 : p->rec_started ? 2 : 1;
    o->rec_section = p->rec_on ? p->rec_sec : 0;
    o->rec_bars = p->rec_on ? p->rec_nbars : 0;
    o->rec_limit = p->rec_on ? p->rec_limit : 0;
    o->rec_from = p->rec_from;
    o->listen_from = p->live_start;
    for (i = 0; i < NPAD; i++) {
        if (p->pads[i].playing) o->pads_playing |= 1u << i;
        if (p->pads[i].queued) o->pads_queued |= 1u << i;
        o->pad_at[i] = p->pads[i].at; o->pad_start[i] = p->pads[i].start;
    }
}

void md_song_info(const MdSong *s, MdSongInfo *o)
{
    int i;
    memset(o, 0, sizeof *o);
    o->bpm = s->bpm; o->key = s->key; o->clips = md_song_catches(s);
    o->cur = s->cur; o->rec_loops = s->rec_loops;
    memcpy(o->scale, s->scale, sizeof o->scale);
    for (i = 0; i < NPAD; i++) if (s->pads[i].clip >= 0) o->pads++;
    for (i = 0; i < s->nsec; i++) { o->sections[i] = s->sec[i].name; o->section_bars[i] = s->sec[i].nbars; }
    memcpy(o->order, s->order, sizeof o->order);
    for (i = 0; i < s->norder; i++) { int si = sec_index(s, s->order[i]); if (si >= 0) o->song_bars += s->sec[si].nbars; }
    if (o->song_bars && s->dr_on) {
        if (s->dr_intro) o->song_bars += s->parts[P_I].n;
        if (s->dr_end) o->song_bars += s->parts[P_E].n;
    }
}

/* ---- what the handheld shows and changes ---- */
int md_song_pad(const MdSong *s, int i, MdPadInfo *o)
{
    const PadDef *d;
    memset(o, 0, sizeof *o);
    o->catch_index = -1; o->lane = -1;
    md_pad_fx_default(&o->fx);
    if (i < 0 || i >= NPAD) return 0;
    d = &s->pads[i];
    o->catch_index = clip_cat(s, d->clip); o->lane = d->lane; o->turn = d->turn;
    o->has_fx = d->has_fx;
    if (d->has_fx) o->fx = d->fx;
    return d->clip >= 0;
}

int md_song_catches(const MdSong *s) { return s->nglobal + s->nx; }

int md_song_catch(const MdSong *s, int i, MdCatchInfo *o)
{
    const Clip *c;
    int k;
    memset(o, 0, sizeof *o);
    if ((k = cat_clip(s, i)) < 0) return 0;
    c = &s->clips[k];
    o->id = c->id; o->name = c->name;
    o->bars = c->bars; o->key = c->key; o->stars = c->stars; o->loop_len = c->len;
    o->made = c->made; o->off_shelf = c->off;
    for (k = 0; k < NLANE; k++) if (c->has[k]) o->layers |= 1u << k;
    o->keep = c->keep;
    /* its place on the shelf: the handheld's catches newest first, then the shelf as loaded; a pending one last */
    if (i >= s->nglobal) {
        int x = i - s->nglobal, y;
        o->made_here = 1; o->pending = x == s->xpend;
        if (o->pending) o->order = md_song_catches(s);
        else for (y = x + 1; y < s->nx; y++) if (y != s->xpend) o->order++;
    } else {
        int y;
        o->order = i;
        for (y = 0; y < s->nx; y++) if (y != s->xpend) o->order++;
    }
    return 1;
}

void md_song_set_stars(MdSong *s, int i, int stars)
{
    if ((i = cat_clip(s, i)) < 0) return;
    if (stars < 0) stars = 0;
    if (stars > 5) stars = 5;
    if (s->clips[i].stars == stars) return;
    s->clips[i].stars = stars; s->clips[i].stars_set = 1;
    s->changes++;
}

void md_song_set_pad_fx(MdSong *s, int i, const MdPadFx *fx)
{
    if (i < 0 || i >= NPAD || !fx) return;
    s->pads[i].fx = *fx; s->pads[i].has_fx = 1; s->pad_fx_set[i] = 1;
    s->changes++;
}

/* padMoveTo: the pads at a and b change places, settings and all */
void md_song_swap_pads(MdSong *s, int a, int b)
{
    PadDef t; int x;
    if (a < 0 || b < 0 || a >= NPAD || b >= NPAD || a == b) return;
    t = s->pads[a]; s->pads[a] = s->pads[b]; s->pads[b] = t;
    x = s->pad_src[a]; s->pad_src[a] = s->pad_src[b]; s->pad_src[b] = x;
    x = s->pad_fx_set[a]; s->pad_fx_set[a] = s->pad_fx_set[b]; s->pad_fx_set[b] = x;
    x = s->pad_set[a]; s->pad_set[a] = s->pad_set[b]; s->pad_set[b] = x;
    x = s->pad_turn_set[a]; s->pad_turn_set[a] = s->pad_turn_set[b]; s->pad_turn_set[b] = x;
    x = s->pad_fit_set[a]; s->pad_fit_set[a] = s->pad_fit_set[b]; s->pad_fit_set[b] = x;
    { MdJson *o = s->pad_own[a]; s->pad_own[a] = s->pad_own[b]; s->pad_own[b] = o; }
    { const MdJson *j = s->j_pad_fx[a]; s->j_pad_fx[a] = s->j_pad_fx[b]; s->j_pad_fx[b] = j;
      j = s->j_pad_snd[a]; s->j_pad_snd[a] = s->j_pad_snd[b]; s->j_pad_snd[b] = j; }
    s->changes++;
}

unsigned md_song_changes(const MdSong *s) { return s->changes; }

/* assignPad: the catch goes on the first empty pad, with no settings of its own, and is kept on the shelf */
int md_song_put_on_pad(MdSong *s, int c) { return md_song_put_layer_on_pad(s, c, -1); }
int md_song_put_layer_on_pad(MdSong *s, int c, int lane)
{
    int i;
    PadDef *d;
    if ((c = cat_clip(s, c)) < 0 || s->clips[c].off || lane < -1 || lane >= NLANE) return -1;
    for (i = 0; i < NPAD && s->pads[i].clip >= 0; i++) {}
    if (i == NPAD) return -1;   /* "The pad grid is full: clear a pad first" */
    d = &s->pads[i];
    memset(d, 0, sizeof *d);
    d->clip = c; d->lane = lane; md_pad_fx_default(&d->fx);
    d->snd.kit = d->snd.pad = d->snd.bass = d->snd.mel = -1;
    d->turn = s->turn_new ? TURN_END : TURN_OFF;
    s->pad_set[i] = 1; s->pad_fx_set[i] = 0; s->pad_fit_set[i] = 0;
    s->j_pad_fx[i] = s->j_pad_snd[i] = NULL;
    md_json_free(s->pad_own[i]); s->pad_own[i] = NULL;
    s->clips[c].saved_set = 1;
    s->changes++;
    return i;
}

/* "Empty this pad": the catch stays on the shelf, the pad keeps its turnaround setting */
void md_song_empty_pad(MdSong *s, int i)
{
    PadDef *d;
    if (i < 0 || i >= NPAD || s->pads[i].clip < 0) return;
    d = &s->pads[i];
    d->clip = -1; d->lane = -1; d->has_fx = 0; md_pad_fx_default(&d->fx); d->has_snd = 0;
    s->pad_set[i] = 2; s->pad_fx_set[i] = 0; s->pad_fit_set[i] = 0;
    s->j_pad_fx[i] = s->j_pad_snd[i] = NULL;
    md_json_free(s->pad_own[i]); s->pad_own[i] = NULL;
    s->changes++;
}

/* the shelf's Delete (js/17-shelf.js): the catch goes from the shelf, and the pads that hold it are emptied. The song's
   sections keep their own copies, so they play on. Catch numbers stay as they were (md_song_catch says 0 for this one
   from now on). Returns the pads emptied (a bit each: tell the player with md_player_pad_cleared), or -1. */
int md_song_catch_needed(const MdSong *s, int ci)
{
    int c = cat_clip(s, ci), a, b, x, n = 0;
    if (c < 0) return 0;
    for (a = 0; a < s->nsec; a++) for (b = 0; b < s->sec[a].nbars; b++) for (x = 0; x < s->sec[a].bars[b].n; x++)
        if (!s->sec[a].bars[b].x[x].dm && s->sec[a].bars[b].x[x].clip == c) n++;
    return n;
}

int md_song_delete_catch(MdSong *s, int ci)
{
    int c = cat_clip(s, ci), k, mask = 0;
    if (c < 0 || s->clips[c].off || s->fit || (ci >= s->nglobal && ci - s->nglobal == s->xpend) || c == s->scratch) return -1;
    for (k = 0; k < NPAD; k++) if (s->pads[k].clip == c) mask |= 1 << k;
    if (mask) s->clips[c].off = s->clips[c].off_set = 1;   /* its pads keep it: off the shelf only */
    else s->clips[c].gone = s->clips[c].gone_set = 1;
    s->changes++;
    return mask;
}

/* the shelf's layer buttons: keep a layer of a catch or drop it (c.keep[k]) */
void md_song_set_keep(MdSong *s, int c, int lane, int keep)
{
    Clip *k;
    unsigned bit;
    if ((c = cat_clip(s, c)) < 0 || lane < 0 || lane >= NLANE) return;
    k = &s->clips[c]; bit = 1u << lane;
    if (!k->has[lane] || !(k->keep & bit) == !keep) return;
    if (keep) k->keep |= bit; else k->keep &= ~bit;
    k->keep_set = 1;
    s->changes++;
}

/* ================================================================ saving (makeBackup, savePads, saveClips) */

static MdJson *obj_item(MdJson *o, const char *key)
{
    MdJson *c;
    if (!o || o->type != MDJ_OBJ) return NULL;
    for (c = o->child; c; c = c->next) if (c->key && !strcmp(c->key, key)) return c;
    return NULL;
}
/* o[key], added at the end (as a JavaScript assignment adds it) if it isn't there */
static MdJson *obj_put(MdJson *o, const char *key, MdJsonType t)
{
    MdJson *c = obj_item(o, key), **tail;
    if (c) {
        md_json_free(c->child); c->child = NULL;
        free(c->str); c->str = NULL; c->len = 0;
        c->type = t;
        return c;
    }
    if (!(c = md_json_new(t, key))) return NULL;
    for (tail = &o->child; *tail; tail = &(*tail)->next) {}
    *tail = c; o->len++;
    return c;
}
/* o[key] = a number, written as text (so the C library's reading of numbers can't change it) */
static int put_num(MdJson *o, const char *key, const char *text)
{
    MdJson *c = obj_put(o, key, MDJ_NUM);
    size_t n = strlen(text);
    if (!c || !(c->str = (char *)malloc(n + 1))) return -1;
    memcpy(c->str, text, n + 1); c->len = n;
    c->num = strtod(text, NULL);
    return 0;
}

/* ISO time (Date.toISOString) <-> ms since 1970 */
static long long days_from_civil(int y, int m, int d)
{
    long long era;
    unsigned yoe, doy, doe;
    y -= m <= 2;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = (unsigned)(y - era * 400);
    doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long long)doe - 719468;
}
static int iso_ms(const char *s, double *ms)
{
    int y, mo, d, h, mi, n = 0;
    double sec;
    if (!s || sscanf(s, "%d-%d-%dT%d:%d:%lf%n", &y, &mo, &d, &h, &mi, &sec, &n) != 6 || s[n] != 'Z') return -1;
    *ms = ((double)days_from_civil(y, mo, d) * 86400.0 + h * 3600.0 + mi * 60.0 + sec) * 1000.0;
    return 0;
}
static void ms_iso(double ms, char out[48])
{
    long long t = (long long)floor(ms + 0.5), days = t / 86400000, rem = t % 86400000, era, z;
    unsigned doe, yoe, doy, mp, d, m;
    long long y;
    if (rem < 0) { rem += 86400000; days--; }
    z = days + 719468;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = (unsigned)(z - era * 146097);
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = (long long)yoe + era * 400;
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp < 10 ? mp + 3 : mp - 9;
    y += m <= 2;
    snprintf(out, 48, "%04lld-%02u-%02uT%02d:%02d:%02d.%03dZ", y, m, d, (int)(rem / 3600000), (int)(rem / 60000 % 60),
             (int)(rem / 1000 % 60), (int)(rem % 1000));
}

/* the pad settings the web app keeps (padFxDefault, in its order) */
static const char *const fx_keys[10] = { "vol", "low", "mid", "high", "tone", "res", "drive", "reverb", "delay", "pan" };
static float fx_field(const MdPadFx *f, int k)
{
    switch (k) {
    case 0: return f->vol; case 1: return f->low; case 2: return f->mid; case 3: return f->high; case 4: return f->tone;
    case 5: return f->res; case 6: return f->drive; case 7: return f->reverb; case 8: return f->delay; default: return f->pan;
    }
}

static int put_copy(MdJson *o, const char *key, const MdJson *v);
static int put_str(MdJson *o, const char *key, const char *v);
/* p.turn as savePads writes it: 'end', 'every' or false */
static int put_turn(MdJson *x, int turn)
{
    const char *w = turn == TURN_EVERY ? "every" : "end";
    MdJson *c;
    if (turn == TURN_OFF) return obj_put(x, "turn", MDJ_FALSE) ? 0 : -1;
    c = obj_put(x, "turn", MDJ_STR);
    return c && !md_json_set_str(c, w, strlen(w)) ? 0 : -1;
}
/* a pad the handheld filled or emptied, as savePads writes it: { clipId, lane, fx, snd, turn } */
static MdJson *pad_json(const MdSong *s, int i)
{
    MdJson *x = md_json_new(MDJ_OBJ, NULL);
    const PadDef *d = &s->pads[i];
    int ok;
    if (!x) return NULL;
    if (s->pad_set[i] == 1 && d->clip >= 0) {
        const MdJson *id = md_json_get(clip_json(s, d->clip), "id");
        ok = id ? !put_copy(x, "clipId", id) : !!obj_put(x, "clipId", MDJ_NULL);
    } else ok = !!obj_put(x, "clipId", MDJ_NULL);
    ok = ok && obj_put(x, "lane", MDJ_NULL) && obj_put(x, "fx", MDJ_NULL) && obj_put(x, "snd", MDJ_NULL);
    ok = ok && !put_turn(x, d->turn);   /* filled: st.turnNew === false ? false : 'end' (or changed since); emptied: it keeps p.turn */
    if (!ok) { md_json_free(x); return NULL; }
    return x;
}

/* the pads list (savePads) with the handheld's moves and settings */
static MdJson *save_pads(const MdSong *s, MdJson *old)
{
    MdJson *arr = md_json_new(MDJ_ARR, NULL), *src[64], **tail;
    size_t nsrc = 0, i;
    if (!arr) return NULL;
    if (old && old->type == MDJ_ARR) {
        MdJson *c = old->child;
        old->child = NULL;
        while (c && nsrc < 64) { MdJson *n = c->next; c->next = NULL; src[nsrc++] = c; c = n; }
        md_json_free(c);   /* past 64: not something the web app writes */
    }
    tail = &arr->child;
    for (i = 0; i < NPAD || i < nsrc; i++) {
        int from = i < NPAD ? s->pad_src[i] : (int)i;
        MdJson *x = (size_t)from < nsrc ? src[from] : NULL;
        if ((size_t)from < nsrc) src[from] = NULL;
        if (i < NPAD && s->pad_set[i]) {
            MdJson *y = pad_json(s, (int)i);
            md_json_free(x);
            if (!(x = y)) goto fail;
        }
        else if (i < NPAD && s->pad_turn_set[i] && x && x->type == MDJ_OBJ && put_turn(x, s->pads[i].turn)) { md_json_free(x); goto fail; }
        if (x && x->type != MDJ_OBJ && i < NPAD && (s->pad_fit_set[i] || s->pad_fx_set[i] || s->pad_turn_set[i])) {
            md_json_free(x); x = NULL;   /* a pad that was null (or not a pad at all) and is changed: written afresh */
        }
        if (!x) {   /* an empty pad, as savePads writes one */
            x = md_json_new(MDJ_OBJ, NULL);
            if (!x || !obj_put(x, "clipId", MDJ_NULL) || !obj_put(x, "lane", MDJ_NULL) || !obj_put(x, "fx", MDJ_NULL) ||
                !obj_put(x, "snd", MDJ_NULL) || !obj_put(x, "turn", MDJ_FALSE)) { md_json_free(x); goto fail; }
        }
        if (i < NPAD && s->pad_fit_set[i] && x->type == MDJ_OBJ) {   /* fitEnd, putOriginalBack: { clipId, lane, fx, snd } */
            const PadDef *d = &s->pads[i];
            const MdJson *id = md_json_get(clip_json(s, d->clip), "id");
            int ok = id ? !put_copy(x, "clipId", id) : !!obj_put(x, "clipId", MDJ_NULL);
            ok = ok && (d->lane >= 0 ? !put_str(x, "lane", md_layer_name((MdLayer)d->lane)) : !!obj_put(x, "lane", MDJ_NULL));
            ok = ok && (s->j_pad_fx[i] ? !put_copy(x, "fx", s->j_pad_fx[i]) : !!obj_put(x, "fx", MDJ_NULL));
            ok = ok && (s->j_pad_snd[i] ? !put_copy(x, "snd", s->j_pad_snd[i]) : !!obj_put(x, "snd", MDJ_NULL));
            if (!ok) { md_json_free(x); goto fail; }
        }
        *tail = x; tail = &x->next; arr->len++;
        if (i < NPAD && s->pad_fx_set[i] && x->type == MDJ_OBJ) {
            MdJson *fx = obj_item(x, "fx");
            int k;
            if (!fx || fx->type != MDJ_OBJ) { if (!(fx = obj_put(x, "fx", MDJ_OBJ))) goto fail; }
            for (k = 0; k < 10; k++) {
                float v = fx_field(&s->pads[i].fx, k);
                const MdJson *o = md_json_get(fx, fx_keys[k]);
                char t[32];
                if (o && o->type == MDJ_NUM && (float)o->num == v) continue;   /* unchanged: keep its exact number */
                md_json_float_text(v, t);
                if (put_num(fx, fx_keys[k], t)) goto fail;
            }
        }
    }
    for (i = 0; i < nsrc; i++) md_json_free(src[i]);   /* none left, unless the list had pads twice */
    return arr;
fail:
    for (i = 0; i < nsrc; i++) md_json_free(src[i]);
    md_json_free(arr);
    return NULL;
}

/* one catch's object as saveClips writes it now: stars changed on the handheld (starring a catch also keeps it:
   c.saved = true), put on a pad (kept too), and layers kept or dropped (c.keep[k], true or false) */
static int write_hhfx(MdJson *j, const Clip *c);
static int patch_clip(const Clip *k, MdJson *c, const MdJson *now)
{
    if (k->notes_set && now && now != c) {   /* the notes written on the handheld: its layers, kept layers and loop */
        static const char *const KEYS[4] = { "layers", "keep", "loopStart", "loopLen" };
        int i;
        for (i = 0; i < 4; i++) { const MdJson *v = md_json_get(now, KEYS[i]); if (v && put_copy(c, KEYS[i], v)) return -1; }
    }
    if (k->fxc_set && write_hhfx(c, k)) return -1;
    if (k->off && !obj_put(c, "shelf", MDJ_FALSE)) return -1;
    if (k->stars_set) {
        const MdJson *o = md_json_get(c, "stars");
        if (!(o && o->type == MDJ_NUM && o->num == k->stars)) {
            char t[8];
            snprintf(t, sizeof t, "%d", k->stars);
            if (put_num(c, "stars", t) || !obj_put(c, "saved", MDJ_TRUE)) return -1;
        }
    }
    if (k->saved_set) {
        const MdJson *o = md_json_get(c, "saved");
        if (!(o && o->type == MDJ_TRUE) && !obj_put(c, "saved", MDJ_TRUE)) return -1;
    }
    if (k->keep_set) {
        const MdJson *layers = md_json_get(c, "layers"), *l;
        MdJson *keep = obj_item(c, "keep");
        if (!keep || keep->type != MDJ_OBJ) { if (!(keep = obj_put(c, "keep", MDJ_OBJ))) return -1; }
        for (l = layers ? layers->child : NULL; l; l = l->next) {
            int lane = lane_index(l->key), on;
            const MdJson *o;
            if (lane < 0 || l->type != MDJ_ARR) continue;
            on = !!(k->keep & (1u << lane));
            o = md_json_get(keep, l->key);
            if (md_json_truthy(o) == on) continue;   /* unchanged: as it was */
            if (!obj_put(keep, l->key, on ? MDJ_TRUE : MDJ_FALSE)) return -1;
        }
    }
    return 0;
}
/* a copy of a catch's object as the web app has it now (with the handheld's changes) */
static MdJson *clip_now(const MdSong *s, int c)
{
    const MdJson *j = clip_json(s, c);
    MdJson *o = j ? md_json_copy(j, NULL) : NULL;
    if (o && patch_clip(&s->clips[c], o, NULL)) { md_json_free(o); return NULL; }
    return o;
}

/* the shelf (saveClips): each catch found by its id gets the handheld's changes, and the catches made on the
   handheld that aren't on it yet go at the front, newest first (clips.unshift) */
static int save_clips(const MdSong *s, MdJson *clips)
{
    MdJson *c, **at;
    int k;
    if (!clips || clips->type != MDJ_ARR) return 0;
    for (at = &clips->child; (c = *at) != NULL;) {
        char buf[32];
        int ci;
        if (c->type == MDJ_OBJ && (ci = catch_by_id(s, json_id(md_json_get(c, "id"), buf, sizeof buf))) >= 0) {
            if (clip_dropped(s, ci)) {   /* deleted here: gone (its copies in the song's sections stay) */
                *at = c->next; c->next = NULL; md_json_free(c); clips->len--;
                continue;
            }
            if (patch_clip(&s->clips[ci], c, clip_json(s, ci))) return -1;
        }
        at = &c->next;
    }
    for (k = 0; k < s->nx; k++) {
        const char *id = s->clips[s->xclip[k]].id;
        MdJson *x;
        int there = 0;
        if (k == s->xpend || clip_dropped(s, s->xclip[k])) continue;
        for (c = clips->child; c && !there; c = c->next) { char buf[32]; const char *t = json_id(md_json_get(c, "id"), buf, sizeof buf); there = t && !strcmp(t, id); }
        if (there) continue;
        if (!(x = clip_now(s, s->xclip[k]))) return -1;
        x->next = clips->child; clips->child = x; clips->len++;
    }
    return 0;
}

/* replace data[key] (a string holding JSON) with the tree written out; adds the key, in sorted order, if missing */
static int set_data(MdJson *data, const char *key, const MdJson *val)
{
    size_t n;
    char *text = md_json_write(val, &n);
    MdJson *c = obj_item(data, key), **at;
    int r;
    if (!text) return -1;
    if (!c) {
        if (!(c = md_json_new(MDJ_STR, key))) { free(text); return -1; }
        for (at = &data->child; *at && (*at)->key && strcmp((*at)->key, key) < 0; at = &(*at)->next) {}
        c->next = *at; *at = c; data->len++;
    }
    r = md_json_set_str(c, text, n);
    free(text);
    return r;
}

/* o[key] = a setting the handheld changed in steps, as the phone's slider has it (left as it was if it's that already) */
static int put_set(MdJson *o, const char *key, float v)
{
    const MdJson *was = md_json_get(o, key);
    char t[32];
    if (was && was->type == MDJ_NUM && (float)was->num == v) return 0;
    md_json_float_text(v, t);
    return put_num(o, key, t);
}
/* the band's sounds (md_song_set_sound) in st, as the phone's panels write them; only what changed */
static int save_sound(const MdSong *s, MdJson *st)
{
    static const char *const fxk[7] = { "reverb", "delay", "feedback", "drive", "sidechain", "width", "warmth" };
    static const char *const lane[8] = { "drums", "bass", "pad", "arp", "guitar", "lead", "rise", "acoustic" };
    const MdSettings *t = &s->set;
    const MdBandSet *b = &s->band;
    const float fxv[7] = { t->reverb, t->delay, t->feedback, t->drive, t->sidechain, t->width, t->warmth };
    MdJson *fx = obj_item(st, "fx"), *lf, *leads, *g;
    const char *names[6][2] = { { "drumKit", b->kit }, { "bassInst", b->bass_name }, { "padInst", b->pad }, { "arpInst", b->arp },
                                { "acInst", b->ac }, { "gtrTone", b->tone } };
    int i, j;
    if (!fx || fx->type != MDJ_OBJ) { if (!(fx = obj_put(st, "fx", MDJ_OBJ))) return -1; }
    for (i = 0; i < 7; i++) if (put_set(fx, fxk[i], fxv[i])) return -1;
    g = obj_item(st, "gate");
    if (!g || (g->type == MDJ_TRUE) != !!t->gate) { if (!obj_put(st, "gate", t->gate ? MDJ_TRUE : MDJ_FALSE)) return -1; }
    for (i = 0; i < 6; i++) {
        const char *was = md_json_str(obj_item(st, names[i][0]));
        if ((!was || strcmp(was, names[i][1])) && (was || names[i][1][0]) && put_str(st, names[i][0], names[i][1])) return -1;
    }
    {
        const char *was = md_json_str(obj_item(st, "rhythmInst")), *now = b->rhythm >= 0 && b->rhythm < MD_RHY_COUNT ? RHY_NAMES[b->rhythm] : "chug";
        if ((!was || strcmp(was, now)) && put_str(st, "rhythmInst", now)) return -1;
    }
    lf = obj_item(st, "layFx");
    for (i = 0; i < 8; i++) {
        const MdPadFx *f = &s->lay_fx[i];
        MdJson *o;
        if (!s->lay_set[i]) continue;
        if (!lf || lf->type != MDJ_OBJ) { if (!(lf = obj_put(st, "layFx", MDJ_OBJ))) return -1; }
        o = obj_item(lf, lane[i]);
        if (!o || o->type != MDJ_OBJ) { if (!(o = obj_put(lf, lane[i], MDJ_OBJ))) return -1; }
        if (put_set(o, "low", f->low) || put_set(o, "mid", f->mid) || put_set(o, "high", f->high) || put_set(o, "tone", f->tone) ||
            put_set(o, "res", f->res) || put_set(o, "drive", f->drive) || put_set(o, "reverb", f->reverb) || put_set(o, "delay", f->delay) ||
            put_set(o, "pan", f->pan)) return -1;
    }
    leads = obj_item(st, "leads");   /* each voice on or off, as the phone's lead buttons */
    if (!leads || leads->type != MDJ_OBJ) { if (!(leads = obj_put(st, "leads", MDJ_OBJ))) return -1; }
    for (i = 0; i < 12; i++) {
        const MdJson *l = obj_item(leads, LEAD_NAMES[i]);
        int on = 0, was = l ? md_json_truthy(l) : LEAD_ON[i];
        for (j = 0; j < b->nleads; j++) if (!strcmp(b->leads[j], LEAD_NAMES[i])) on = 1;
        if (on != was && !obj_put(leads, LEAD_NAMES[i], on ? MDJ_TRUE : MDJ_FALSE)) return -1;
    }
    for (j = 0; j < b->nleads; j++) if (!strncmp(b->leads[j], "gm:", 3)) {
        const MdJson *l = obj_item(leads, b->leads[j]);
        if ((!l || !md_json_truthy(l)) && !obj_put(leads, b->leads[j], MDJ_TRUE)) return -1;
    }
    {
        MdJson *l;
        for (l = leads->child; l; l = l->next) if (l->key && !strncmp(l->key, "gm:", 3) && md_json_truthy(l)) {
            int on = 0;
            for (j = 0; j < b->nleads; j++) if (!strcmp(b->leads[j], l->key)) on = 1;
            if (!on && !obj_put(leads, l->key, MDJ_FALSE)) return -1;
        }
    }
    return 0;
}
static int save_band(const MdSong *s, MdJson *st)
{
    static const char *const mixk[8] = { "drums", "bass", "pad", "arp", "guitar", "lead", "rise", "acoustic" };
    static const char *const grooves[] = { "straight", "laid", "push", "swung", "shuffle" };
    const MdBandSet *b = &s->band;
    MdJson *feel = obj_item(st, "feel"), *mix = obj_item(st, "mix"), *br;
    int i;
    if (put_set(st, "inten", b->inten) || put_set(st, "acFreq", b->ac_freq) || put_set(st, "bpm", s->bpm)) return -1;
    if (s->master_set) {   /* st.master (the handheld's; the phone keeps it as it is) */
        MdJson *m = obj_item(st, "master");
        if (!m || m->type != MDJ_OBJ) { if (!(m = obj_put(st, "master", MDJ_OBJ))) return -1; }
        if (put_set(m, "low", s->master.low) || put_set(m, "mid", s->master.mid) || put_set(m, "high", s->master.high) ||
            put_set(m, "glue", s->master.glue) || put_set(m, "loud", s->master.loud) || put_set(m, "width", s->master.width)) return -1;
    }
    {   /* st.automix: on and the preset (its other settings as they were) */
        MdJson *am = obj_item(st, "automix");
        const MdJson *on;
        const char *pr;
        if (!am || am->type != MDJ_OBJ) { if (!(am = obj_put(st, "automix", MDJ_OBJ))) return -1; }
        on = md_json_get(am, "on");
        if ((on ? md_json_truthy(on) : 1) != !!b->am_on && !obj_put(am, "on", b->am_on ? MDJ_TRUE : MDJ_FALSE)) return -1;
        pr = md_json_str(md_json_get(am, "preset"));
        if (b->am_preset >= 0 && b->am_preset < MD_AUTOMIX_COUNT && (!pr || strcmp(pr, md_automix_keys[b->am_preset])) &&
            put_str(am, "preset", md_automix_keys[b->am_preset])) return -1;
    }
    if (s->bstyle_set) {   /* st.bandStyle (the handheld's; the phone keeps it as it is) */
        MdJson *m = obj_item(st, "bandStyle");
        const char *k;
        if (!m || m->type != MDJ_OBJ) { if (!(m = obj_put(st, "bandStyle", MDJ_OBJ))) return -1; }
        k = md_json_str(md_json_get(m, "style"));
        if (b->style >= 0 && b->style < MD_BSTYLE_COUNT && (!k || strcmp(k, md_band_style_keys[b->style])) && put_str(m, "style", md_band_style_keys[b->style])) return -1;
        k = md_json_str(md_json_get(m, "follow"));
        if (b->follow >= 0 && b->follow < MD_FOLLOW_COUNT && (!k || strcmp(k, md_band_follow_keys[b->follow])) && put_str(m, "follow", md_band_follow_keys[b->follow])) return -1;
        if (put_set(m, "blend", b->blend) || put_set(m, "surprise", b->surprise) || put_set(m, "memory", b->memory)) return -1;
    }
    br = obj_item(st, "brain");
    if (br ? (br->type != MDJ_FALSE) != !!b->brain : !b->brain) {   /* brainOn: st.brain !== false */
        if (!obj_put(st, "brain", b->brain ? MDJ_TRUE : MDJ_FALSE)) return -1;
    }
    if (!feel || feel->type != MDJ_OBJ) { if (!(feel = obj_put(st, "feel", MDJ_OBJ))) return -1; }
    if (b->groove >= 0 && b->groove < 5) {
        const char *g = md_json_str(obj_item(feel, "groove"));
        if ((!g || strcmp(g, grooves[b->groove])) && put_str(feel, "groove", grooves[b->groove])) return -1;
    }
    if (put_set(feel, "swing", b->swing) || put_set(feel, "human", b->human) || put_set(feel, "fills", b->fills)) return -1;
    if (!mix || mix->type != MDJ_OBJ) { if (!(mix = obj_put(st, "mix", MDJ_OBJ))) return -1; }
    for (i = 0; i < 8; i++) if (put_set(mix, mixk[i], b->mix[i])) return -1;
    return 0;
}

char *md_song_save(const MdSong *s, const char *orig, size_t len, double seconds, size_t *outlen, char *err, size_t errlen)
{
    MdJson *root, *data, *clips = NULL, *saved;
    char *out = NULL;
    int i, pads_changed = 0, stars_changed = 0;
    if (err && errlen) err[0] = 0;
    root = md_json_parse_ex(orig, len, 1, err, errlen);
    data = obj_item(root, "data");
    if (!root || !data || data->type != MDJ_OBJ) { if (err && errlen && !err[0]) snprintf(err, errlen, "That isn't a Music Director backup"); goto done; }
    for (i = 0; i < NPAD; i++) if (s->pad_src[i] != i || s->pad_fx_set[i] || s->pad_set[i] || s->pad_turn_set[i] || s->pad_fit_set[i]) pads_changed = 1;
    for (i = 0; i < md_song_catches(s); i++) {
        int kc = cat_clip_any(s, i);
        const Clip *k = &s->clips[kc];
        if (k->off_set || (k->off && !clip_on_pad(s, kc)) || k->gone_set || k->stars_set || k->saved_set || k->keep_set || k->fxc_set || k->notes_set || (i >= s->nglobal && i - s->nglobal != s->xpend)) stars_changed = 1;
    }
    if (pads_changed) {
        MdJson *old = NULL, *arr;
        const char *t = md_json_str(obj_item(data, "music-director-pads"));
        if (t) old = md_json_parse_ex(t, strlen(t), 1, NULL, 0);
        arr = save_pads(s, old);
        md_json_free(old);
        if (!arr || set_data(data, "music-director-pads", arr)) { md_json_free(arr); goto nomem; }
        md_json_free(arr);
    }
    if (stars_changed) {
        const MdJson *t = obj_item(data, "music-director-clips");
        if (md_json_str(t)) clips = md_json_parse_ex(t->str, t->len, 1, NULL, 0);
        else if (!t) clips = md_json_new(MDJ_ARR, NULL);   /* no shelf yet: the catches made here start one */
        if (clips && clips->type == MDJ_ARR) {
            if (save_clips(s, clips) || set_data(data, "music-director-clips", clips)) goto nomem;
        }
    }
    if (s->song_changed && s->j_song && set_data(data, "music-director-song2", s->j_song)) goto nomem;
    if (s->band_changed || s->sound_changed) {   /* st (save() in js/00-core.js: JSON.stringify(st)): the band's settings in their places */
        const char *t = md_json_str(obj_item(data, "music-director"));
        MdJson *st = t ? md_json_parse_ex(t, strlen(t), 1, NULL, 0) : NULL;
        int bad = !st || st->type != MDJ_OBJ || (s->band_changed && save_band(s, st)) || (s->sound_changed && save_sound(s, st)) ||
                  set_data(data, "music-director", st);
        md_json_free(st);
        if (bad) goto nomem;
    }
    /* saved: the backup's own time moved on by the time since it was loaded (the handheld's clock may be wrong) */
    saved = obj_item(root, "saved");
    if (md_json_str(saved) && seconds > 0) {
        double ms;
        char iso[48];
        if (!iso_ms(saved->str, &ms)) { ms_iso(ms + seconds * 1000.0, iso); if (md_json_set_str(saved, iso, strlen(iso))) goto nomem; }
    }
    out = md_json_write(root, outlen);
    if (!out) goto nomem;
    goto done;
nomem:
    if (err && errlen) snprintf(err, errlen, "Out of memory while saving");
done:
    md_json_free(clips);
    md_json_free(root);
    return out;
}

void md_song_saved(MdSong *s)
{
    int i;
    for (i = 0; i < NPAD; i++) { s->pad_src[i] = i; s->pad_fx_set[i] = 0; s->pad_set[i] = 0; s->pad_turn_set[i] = 0; s->pad_fit_set[i] = 0; }
    for (i = 0; i < md_song_catches(s); i++) { Clip *k = &s->clips[cat_clip_any(s, i)]; k->stars_set = k->saved_set = k->keep_set = k->gone_set = k->off_set = k->fxc_set = k->notes_set = 0; }
    s->changes = 0; s->song_changed = 0; s->band_changed = 0; s->sound_changed = 0; memset(s->lay_set, 0, sizeof s->lay_set);
}

/* ================================================================ recording sections (startRecording, songRecordStep,
   stopRecording and snapshotBars in js/14-song.js) */

static MdJson *arr_add(MdJson *a, MdJsonType t) { MdJson *c = md_json_new(t, NULL); if (c) md_json_append(a, c); return c; }
static int put_int(MdJson *o, const char *key, int v) { char b[16]; snprintf(b, sizeof b, "%d", v); return put_num(o, key, b); }
static int put_str(MdJson *o, const char *key, const char *v) { MdJson *c = obj_put(o, key, MDJ_STR); return c ? md_json_set_str(c, v, strlen(v)) : -1; }
static int put_copy(MdJson *o, const char *key, const MdJson *v)
{
    MdJson *c = md_json_copy(v, key), *old = obj_item(o, key), **at;
    if (!c) return -1;
    if (old) {   /* in its place */
        for (at = &o->child; *at != old; at = &(*at)->next) {}
        c->next = old->next; old->next = NULL; *at = c;
        md_json_free(old);
    } else md_json_append(o, c);
    return 0;
}

/* Object.assign({}, p.fx), with the handheld's settings in place of any it changed */
static MdJson *fx_json(const RecEntry *x, const char *key)
{
    MdJson *o = x->fx_json ? md_json_copy(x->fx_json, key) : md_json_new(MDJ_OBJ, key);
    MdPadFx d;
    int k;
    if (!o) return NULL;
    md_pad_fx_default(&d);
    for (k = 0; k < 10; k++) {
        float v = fx_field(&x->fx, k);
        const MdJson *was = md_json_get(o, fx_keys[k]);
        char t[32];
        if (was ? was->type == MDJ_NUM && (float)was->num == v : v == fx_field(&d, k)) continue;
        md_json_float_text(v, t);
        if (put_num(o, fx_keys[k], t)) { md_json_free(o); return NULL; }
    }
    return o;
}

/* 'snap' + Date.now().toString(36) + a random number to 1e6 in base 36 */
static void snap_id(MdSong *s, const MdJson *clips, char out[40])
{
    static unsigned n;
    unsigned long long ms = (unsigned long long)time(NULL) * 1000ULL + (n++ % 1000);
    do {
        char a[16], b[8];
        unsigned long long v = ms;
        unsigned r = (unsigned)(((unsigned long long)(s->changes + 1) * 2654435761u + n * 40503u + (unsigned)clock()) % 1000000u);
        int i = 0, j = 0, k;
        do { a[i++] = "0123456789abcdefghijklmnopqrstuvwxyz"[v % 36]; v /= 36; } while (v && i < 15);
        do { b[j++] = "0123456789abcdefghijklmnopqrstuvwxyz"[r % 36]; r /= 36; } while (r && j < 7);
        memcpy(out, "snap", 4);
        for (k = 0; k < i; k++) out[4 + k] = a[i - 1 - k];
        for (k = 0; k < j; k++) out[4 + i + k] = b[j - 1 - k];
        out[4 + i + j] = 0;
        n++;
    } while (md_json_get(clips, out));
}

/* the copy of catch c a section keeps (snapClip), with just these layers */
static MdJson *snap_clip(const MdJson *c, const char *id, const char (*lanes)[16], int nl)
{
    static const char *const same[] = { "key", "scale", "bpm", "bars" };
    MdJson *o = md_json_new(MDJ_OBJ, id), *layers, *keep;
    const MdJson *from = md_json_get(c, "layers"), *v;
    int i;
    if (!o || put_str(o, "id", id)) goto fail;
    if ((v = md_json_get(c, "name")) && put_copy(o, "name", v)) goto fail;
    for (i = 0; i < 4; i++) if ((v = md_json_get(c, same[i])) && put_copy(o, same[i], v)) goto fail;
    if (md_json_is(v = md_json_get(c, "chords"), MDJ_ARR) ? put_copy(o, "chords", v) : !obj_put(o, "chords", MDJ_ARR)) goto fail;
    if ((v = md_json_get(c, "loopStart")) && put_copy(o, "loopStart", v)) goto fail;
    if ((v = md_json_get(c, "loopLen")) && put_copy(o, "loopLen", v)) goto fail;
    if (!(layers = obj_put(o, "layers", MDJ_OBJ)) || !(keep = obj_put(o, "keep", MDJ_OBJ))) goto fail;
    for (i = 0; i < nl; i++) {
        const MdJson *l = md_json_get(from, lanes[i]);
        if (!l) continue;
        if (put_copy(layers, lanes[i], l) || !obj_put(keep, lanes[i], MDJ_TRUE)) goto fail;
    }
    if (!obj_put(o, "snap", MDJ_TRUE)) goto fail;
    return o;
fail:
    md_json_free(o);
    return NULL;
}

static void free_section(Section *sec)
{
    int b, x;
    for (b = 0; b < sec->nbars; b++) {
        for (x = 0; x < sec->bars[b].n; x++) free(sec->bars[b].x[x].ev.ev);
        free(sec->bars[b].x);
    }
    free(sec->bars);
    sec->bars = NULL; sec->nbars = 0;
}

/* stopRecording: the take's bars go on the end of the section, each catch they use copied into the section */
/* a take on its way into the song: the section made again, ready to swap in */
struct MdTake {
    char name;
    RecEntry *x; int *bar; int nbars;   /* what the player kept */
    Section sec;                        /* the section with the take */
    Clip *clips; int nclips, base;      /* its own copies of catches, to go at s->clips[base...] */
    int nsnaps;                         /* channel strips it adds */
    int add_order;                      /* it joins the song line */
    Section old;                        /* the one it takes the place of (freed after) */
};

/* Object.keys(c.layers).filter(l => c.keep[l]): the catch's kept layers, in the order it has them */
static int kept_lanes(const Clip *c, const char *out[NLANE])
{
    int z, n = 0;
    for (z = 0; z < c->norder; z++) if (c->keep & (1u << c->order[z])) out[n++] = md_layer_name((MdLayer)c->order[z]);
    return n;
}

static void cells_forget(MdSong *s, char name);

/* SONG, as the web app starts it if the backup has none */
static MdJson *song_json(MdSong *s)
{
    MdJson *secs, *sec;
    if (s->j_song) return s->j_song;
    if (!(s->j_song = md_json_new(MDJ_OBJ, NULL)) || !(secs = obj_put(s->j_song, "sections", MDJ_OBJ)) ||
        !(sec = obj_put(secs, "A", MDJ_OBJ)) || !obj_put(sec, "bars", MDJ_ARR) || !obj_put(sec, "takes", MDJ_ARR) ||
        !obj_put(s->j_song, "order", MDJ_ARR) || put_str(s->j_song, "cur", "A")) return NULL;
    return s->j_song;
}

/* the drum machine's bar in a take: { dm: true, part, kit, style, ev } (songRecordStep in js/14-song.js) */
static int put_dm_entry(const MdSong *s, MdJson *e, const RecEntry *x)
{
    static const char *const pn[NPART] = { "I", "A", "B", "FA", "FB", "E" };
    const Part *P = x->dm_part >= 0 && x->dm_part < NPART ? &s->parts[x->dm_part] : NULL;
    const EvList *bar = P && P->n ? &P->bars[x->dm_i % P->n] : NULL;
    int kit = x->dm_kit >= 0 ? x->dm_kit : STYLES[x->dm_style].kit, j, crash = 0, kick = 0;
    char kn[16];
    MdJson *ev;
    kit_key(kit, kn, sizeof kn);
    if (!obj_put(e, "dm", MDJ_TRUE) || put_str(e, "part", pn[x->dm_part >= 0 && x->dm_part < NPART ? x->dm_part : 1]) || put_str(e, "kit", kn) ||
        put_str(e, "style", style_keys[x->dm_style]) || !(ev = obj_put(e, "ev", MDJ_ARR))) return -1;
    for (j = 0; bar && j < bar->n; j++) {
        const Ev *h = &bar->ev[j];
        MdJson *o = arr_add(ev, MDJ_OBJ);
        char v[32];
        if (!o || put_int(o, "s", h->s) || put_str(o, "kind", kind_names[h->kind])) return -1;
        md_json_float_text(h->v, v);
        if (put_num(o, "v", v)) return -1;
        if ((h->flags & F_OPEN) && !obj_put(o, "open", MDJ_TRUE)) return -1;
        if (h->kind == K_TOM && put_int(o, "m", h->m)) return -1;
        if (h->s == 0) { crash |= h->kind == K_CRASH; kick |= h->kind == K_KICK; }
    }
    if (x->dm_crash) {   /* dmBarEvents: the landing crash and kick */
        MdJson *o;
        if (!crash && (!(o = arr_add(ev, MDJ_OBJ)) || put_int(o, "s", 0) || put_str(o, "kind", "crash") || put_num(o, "v", "0.9"))) return -1;
        if (!kick && (!(o = arr_add(ev, MDJ_OBJ)) || put_int(o, "s", 0) || put_str(o, "kind", "kick") || put_num(o, "v", "0.95"))) return -1;
    }
    return 0;
}

static int add_take(MdSong *s, char name, const int *bar_n, int nbars, const RecEntry *rx, MdJson **sec_out)
{
    MdJson *secs, *sec, *bars, *takes, *clips, *order, *first = NULL;
    const MdJson *k;
    char key[2] = { name, 0 }, lanes[NLANE * 4][16];
    int b, i, xi = 0, take;
    if (!song_json(s)) return -1;
    if (!md_json_is(secs = obj_item(s->j_song, "sections"), MDJ_OBJ) && !(secs = obj_put(s->j_song, "sections", MDJ_OBJ))) return -1;
    if (!md_json_is(sec = obj_item(secs, key), MDJ_OBJ)) {   /* "+ New": { bars: [], takes: [] } */
        if (!(sec = obj_put(secs, key, MDJ_OBJ)) || !obj_put(sec, "bars", MDJ_ARR) || !obj_put(sec, "takes", MDJ_ARR)) return -1;
    }
    if (!md_json_is(bars = obj_item(sec, "bars"), MDJ_ARR) && !(bars = obj_put(sec, "bars", MDJ_ARR))) return -1;
    if (!md_json_is(takes = obj_item(sec, "takes"), MDJ_ARR) && !(takes = obj_put(sec, "takes", MDJ_ARR))) return -1;
    take = (int)bars->len;
    {
        MdJson *n = arr_add(takes, MDJ_NUM);
        char t[16];
        if (!n) return -1;
        snprintf(t, sizeof t, "%d", take);
        if (!(n->str = (char *)malloc(strlen(t) + 1))) return -1;
        strcpy(n->str, t); n->len = strlen(t); n->num = take;
    }
    /* the bars, as songRecordStep writes them */
    for (b = 0; b < nbars; b++) {
        MdJson *bar = arr_add(bars, MDJ_ARR);
        if (!bar) return -1;
        if (!first) first = bar;
        for (i = 0; i < bar_n[b]; i++, xi++) {
            const RecEntry *x = &rx[xi];
            const MdJson *id;
            MdJson *e = arr_add(bar, MDJ_OBJ), *f;
            if (!e) return -1;
            if (x->dm) { if (put_dm_entry(s, e, x)) return -1; continue; }
            id = md_json_get(clip_json(s, x->clip), "id");
            if (put_int(e, "pad", x->pad)) return -1;
            if (x->has_fx) { if (!(f = fx_json(x, "fx"))) return -1; md_json_append(e, f); }
            else if (!obj_put(e, "fx", MDJ_NULL)) return -1;
            if (x->has_snd && x->snd_json) { if (put_copy(e, "snd", x->snd_json)) return -1; }
            else if (!obj_put(e, "snd", MDJ_NULL)) return -1;
            if (id ? put_copy(e, "clipId", id) : !obj_put(e, "clipId", MDJ_NULL)) return -1;
            if (x->lane >= 0 ? put_str(e, "lane", md_layer_name((MdLayer)x->lane)) : !obj_put(e, "lane", MDJ_NULL)) return -1;
            if (put_int(e, "off", x->off)) return -1;
        }
    }
    /* snapshotBars: one copy of each catch the take used, with the layers it played */
    if (!md_json_is(clips = obj_item(sec, "clips"), MDJ_OBJ) && !(clips = obj_put(sec, "clips", MDJ_OBJ))) return -1;
    {
        int done[256], ndone = 0, c0;
        int total = 0;
        for (b = 0; b < nbars; b++) total += bar_n[b];
        for (c0 = 0; c0 < total; c0++) {
            int clip = rx[c0].clip, nl = 0, y, seen = 0;
            const MdJson *cj;
            char id[40];
            MdJson *copy, *bb, *e;
            if (rx[c0].dm || clip < 0) continue;
            cj = clip_json(s, clip);
            for (y = 0; y < ndone; y++) if (done[y] == clip) seen = 1;
            if (seen || ndone >= 256) continue;
            done[ndone++] = clip;
            for (y = c0; y < total; y++) {   /* the lanes, in the order the bars first use them */
                const char *one[NLANE];
                int n1 = 0, z, w;
                if (rx[y].clip != clip) continue;
                if (rx[y].lane >= 0) one[n1++] = md_layer_name((MdLayer)rx[y].lane);
                else n1 = kept_lanes(&s->clips[clip], one);   /* c.keep as it is now, with the handheld's changes */
                for (z = 0; z < n1; z++) {
                    for (w = 0; w < nl; w++) if (!strcmp(lanes[w], one[z])) break;
                    if (w == nl && nl < (int)(sizeof lanes / sizeof lanes[0]) && strlen(one[z]) < 16) strcpy(lanes[nl++], one[z]);
                }
            }
            snap_id(s, clips, id);
            if (!(copy = snap_clip(cj, id, (const char (*)[16])lanes, nl))) return -1;
            md_json_append(clips, copy);
            /* x.src = x.clipId; x.clipId = the copy */
            y = 0;
            for (bb = first; bb; bb = bb->next) for (e = bb->child; e; e = e->next, y++) {
                const MdJson *was = md_json_get(e, "clipId");
                if (rx[y].clip != clip) continue;
                if (was && put_copy(e, "src", was)) return -1;
                if (put_str(e, "clipId", id)) return -1;
            }
        }
    }
    /* the section joins the song line if it isn't in it */
    if (!md_json_is(order = obj_item(s->j_song, "order"), MDJ_ARR) && !(order = obj_put(s->j_song, "order", MDJ_ARR))) return -1;
    for (k = order->child; k; k = k->next) if (md_json_str(k) && !strcmp(md_json_str(k), key)) break;
    if (!k) {
        MdJson *o = arr_add(order, MDJ_STR);
        if (!o || md_json_set_str(o, key, 1)) return -1;
    }
    if (put_str(s->j_song, "cur", key)) return -1;
    *sec_out = sec;
    return 0;
}

int md_player_record(MdPlayer *p, char section)
{
    if (p->rec_on || section < 'A' || section > 'H') return -1;
    if (p->sp_on) { p->sp_on = 0; p->sp_idx = -1; }   /* stopSong */
    if (!p->running) start_clock(p);
    p->rec_on = 1; p->rec_done = 0; p->rec_started = 0; p->rec_limit = 0;
    p->rec_sec = section; p->rec_from = (p->bar + 1) * 16;
    p->rec_nx = 0; p->rec_nbars = 0;
    if (!p->rec_bar) { p->rec_capb = 256; p->rec_bar = (int *)malloc(sizeof(int) * 256); }
    if (!p->rec_x) { p->rec_capx = 1024; p->rec_x = (RecEntry *)malloc(sizeof(RecEntry) * 1024); }
    if (!p->rec_bar || !p->rec_x) { p->rec_on = 0; return -1; }
    return 0;
}

MdTake *md_player_record_take(MdPlayer *p)
{
    MdTake *k;
    if (!p->rec_on) return NULL;
    p->rec_on = 0;
    while (p->rec_nbars > 0 && !p->rec_bar[p->rec_nbars - 1]) p->rec_nbars--;   /* trailing empty bars */
    if (p->rec_nbars <= 0 || !(k = (MdTake *)calloc(1, sizeof(MdTake)))) return NULL;
    k->name = p->rec_sec; k->nbars = p->rec_nbars;
    k->x = p->rec_x; k->bar = p->rec_bar;   /* handed over: the player makes new ones for its next recording */
    p->rec_x = NULL; p->rec_bar = NULL; p->rec_capx = p->rec_capb = 0; p->rec_nx = p->rec_nbars = 0;
    return k;
}

static void take_free(MdTake *k)
{
    int i;
    if (!k) return;
    free_section(&k->sec); free_section(&k->old);
    for (i = 0; i < k->nclips; i++) clip_free(&k->clips[i]);
    free(k->clips); free(k->x); free(k->bar);
    free(k);
}
void md_take_free(MdTake *k) { take_free(k); }
int md_take_bars(const MdTake *k) { return k ? k->nbars : 0; }
char md_take_section(const MdTake *k) { return k ? k->name : 0; }

int md_song_take_prepare(MdSong *s, MdTake *k)
{
    MdJson *sec = NULL;
    const MdJson *clips;
    int b, x, si;
    if (!k || k->clips) return -1;
    if (add_take(s, k->name, k->bar, k->nbars, k->x, &sec)) return -1;
    clips = md_json_get(sec, "clips");
    k->base = s->nclips;
    if (!(k->clips = (Clip *)calloc(clips && clips->len ? clips->len : 1, sizeof(Clip)))) return -1;
    if (load_section(s, &k->sec, sec, k->clips, k->base)) { k->nclips = k->sec.nclips; return -1; }
    k->sec.name = k->name;
    k->nclips = k->sec.nclips;
    /* channel strips (snapKey): the same settings as an entry in another section share its strip */
    si = sec_index(s, k->name);
    for (b = 0; b < k->sec.nbars; b++) for (x = 0; x < k->sec.bars[b].n; x++) {
        Entry *e = &k->sec.bars[b].x[x];
        int a2, b2, x2, found = -1;
        if (e->dm || !e->has_fx_key || (!e->has_fx && !e->has_snd) || e->owner >= 0) continue;
        for (a2 = 0; a2 < s->nsec && found < 0; a2++) {
            if (a2 == si) continue;
            for (b2 = 0; b2 < s->sec[a2].nbars && found < 0; b2++) for (x2 = 0; x2 < s->sec[a2].bars[b2].n; x2++) {
                const Entry *f = &s->sec[a2].bars[b2].x[x2];
                if (!f->dm && f->has_fx_key && f->owner >= 0 && fx_equal(e, f)) { found = f->owner; break; }
            }
        }
        if (found < 0) found = NPAD + s->nsnaps + k->nsnaps++;
        e->owner = found;
        for (b2 = b; b2 < k->sec.nbars; b2++) for (x2 = 0; x2 < k->sec.bars[b2].n; x2++) {
            Entry *f = &k->sec.bars[b2].x[x2];
            if (!f->dm && f->has_fx_key && f->owner < 0 && fx_equal(e, f)) f->owner = found;
        }
    }
    k->add_order = !strchr(s->order, k->name);
    return 0;
}

int md_song_take_commit(MdSong *s, MdPlayer *p, MdTake *k)
{
    int si, need;
    if (!k || !k->clips || (p && p->s != s)) return -1;
    need = k->base + k->nclips;
    if (k->base != s->nclips) return -1;   /* the song changed since it was prepared */
    if (need > s->nclips_cap) {
        Clip *c = (Clip *)realloc(s->clips, sizeof(Clip) * (size_t)need);
        if (!c) return -1;
        memset(c + s->nclips_cap, 0, sizeof(Clip) * (size_t)(need - s->nclips_cap));
        s->clips = c; s->nclips_cap = need;
    }
    si = sec_index(s, k->name);
    if (si < 0) {   /* a new section, in letter order (secNames) */
        if (s->nsec >= MAXSEC) return -1;
        for (si = 0; si < s->nsec && s->sec[si].name < k->name; si++) {}
        memmove(&s->sec[si + 1], &s->sec[si], sizeof(Section) * (size_t)(s->nsec - si));
        memmove(&s->sec_part[si + 1], &s->sec_part[si], sizeof(int) * (size_t)(s->nsec - si));
        memset(&s->sec[si], 0, sizeof(Section));
        s->sec_part[si] = -1;
        s->nsec++;
        if (p) { int i; for (i = 0; i < p->nlist; i++) if (p->list[i].sec >= si) p->list[i].sec++; }   /* a song playing keeps its sections */
    }
    cells_forget(s, k->name);
    k->old = s->sec[si];
    s->sec[si] = k->sec;
    memset(&k->sec, 0, sizeof k->sec);
    memcpy(s->clips + k->base, k->clips, sizeof(Clip) * (size_t)k->nclips);
    s->nclips = need;
    free(k->clips); k->clips = NULL; k->nclips = 0;   /* the song has them now */
    s->nsnaps += k->nsnaps;
    if (k->add_order && s->norder < 64) { s->order[s->norder++] = k->name; s->order[s->norder] = 0; }
    s->cur = k->name;
    s->song_changed = 1; s->changes++;
    if (p && player_fit(p)) return -1;
    return 0;
}

int md_player_record_stop(MdPlayer *p, MdSong *s)
{
    MdTake *k;
    int n;
    if (s != p->s) return -1;
    if (!(k = md_player_record_take(p))) return 0;
    n = k->nbars;
    if (md_song_take_prepare(s, k) || md_song_take_commit(s, p, k)) n = -1;
    take_free(k);
    return n;
}

void md_song_set_rec_loops(MdSong *s, int loops) { s->rec_loops = loops > 0 ? loops : 0; }

/* ================================================================ the song line and takes (renderStruct and
   renderSongCtl in js/14-song.js). The song line is SONG.order; a take is a number in sec.takes, the bar it began on. */

static int write_order(MdSong *s, const char *order, int n)
{
    MdJson *arr = md_json_new(MDJ_ARR, "order"), *old, **at;
    int i;
    if (!arr) return -1;
    for (i = 0; i < n; i++) {
        MdJson *c = md_json_new(MDJ_STR, NULL);
        if (!c || md_json_set_str(c, order + i, 1)) { md_json_free(c); md_json_free(arr); return -1; }
        md_json_append(arr, c);
    }
    if ((old = obj_item(s->j_song, "order")) != NULL) {   /* in its place */
        for (at = &s->j_song->child; *at != old; at = &(*at)->next) {}
        arr->next = old->next; old->next = NULL; *at = arr;
        md_json_free(old);
    } else md_json_append(s->j_song, arr);
    return 0;
}

/* "+ A" (after the picked block, or at the end): returns 0, or -1 (no such section, the line is full, or out of
   memory). The player makes room for the longer song (pass the player, or NULL). Hold the player's lock. */
int md_song_line_insert(MdSong *s, MdPlayer *p, int at, char name)
{
    char o[65];
    if (!s->j_song || sec_index(s, name) < 0 || s->norder >= 64) return -1;
    if (at < 0 || at > s->norder) at = s->norder;
    memcpy(o, s->order, (size_t)at); o[at] = name; memcpy(o + at + 1, s->order + at, (size_t)(s->norder - at));
    o[s->norder + 1] = 0;
    if (write_order(s, o, s->norder + 1)) return -1;
    memcpy(s->order, o, sizeof o); s->norder++;
    s->song_changed = 1; s->changes++;
    if (p && player_fit(p)) return -1;
    return 0;
}

/* "Remove the picked block" */
int md_song_line_remove(MdSong *s, int at)
{
    char o[65];
    if (!s->j_song || at < 0 || at >= s->norder) return -1;
    memcpy(o, s->order, (size_t)at); memcpy(o + at, s->order + at + 1, (size_t)(s->norder - at - 1));
    o[s->norder - 1] = 0;
    if (write_order(s, o, s->norder - 1)) return -1;
    memcpy(s->order, o, sizeof o); s->norder--;
    s->song_changed = 1; s->changes++;
    return 0;
}

static MdJson *sec_json(const MdSong *s, char name)
{
    char key[2] = { name, 0 };
    return obj_item(obj_item(s->j_song, "sections"), key);
}

int md_song_takes(const MdSong *s, char name)
{
    const MdJson *t = obj_item(sec_json(s, name), "takes"), *c;
    int n = 0;
    for (c = t && t->type == MDJ_ARR ? t->child : NULL; c; c = c->next) n++;
    return n;
}

/* "Undo last take": the section goes back to the bars it had before its last take. Returns the bars taken off
   (0 if the take had none left), or -1 if the section has no takes. A song or section playing carries on (bars
   that are gone play nothing). Not while recording into the section. Hold the player's lock. */
int md_song_undo_take(MdSong *s, char name)
{
    MdJson *sec = sec_json(s, name), *takes = obj_item(sec, "takes"), *bars = obj_item(sec, "bars"), **at, *last;
    int si = sec_index(s, name), t, b, x, gone = 0;
    if (si < 0 || !takes || takes->type != MDJ_ARR || !takes->child) return -1;
    cells_forget(s, name);
    for (at = &takes->child; (*at)->next; at = &(*at)->next) {}
    last = *at; *at = NULL; takes->len--;
    t = last->type == MDJ_NUM ? (int)last->num : 0;
    md_json_free(last);
    if (t < 0) t = 0;
    if (t < s->sec[si].nbars) {   /* sec.bars.length = t */
        Section *S = &s->sec[si];
        gone = S->nbars - t;
        if (bars && bars->type == MDJ_ARR) {
            int k = 0;
            for (at = &bars->child; *at && k < t; at = &(*at)->next) k++;
            md_json_free(*at); *at = NULL; bars->len = k;
        }
        for (b = t; b < S->nbars; b++) {
            for (x = 0; x < S->bars[b].n; x++) free(S->bars[b].x[x].ev.ev);
            free(S->bars[b].x);
        }
        S->nbars = t;
    }
    s->song_changed = 1; s->changes++;
    return gone;
}

/* "Empty this pad", for the player: a pad that was playing stops (notes already sounding ring on) */
void md_player_pad_cleared(MdPlayer *p, int i)
{
    if (i < 0 || i >= NPAD) return;
    p->pads[i].playing = 0; p->pads[i].queued = 0;
}

/* the pad's options sheet: turnaround off (0), when it ends (1) or every loop (2) (turnButton in js/30-turnaround.js) */
void md_song_set_turn(MdSong *s, int i, int turn)
{
    if (i < 0 || i >= NPAD || turn < TURN_OFF || turn > TURN_EVERY || s->pads[i].turn == turn) return;
    s->pads[i].turn = turn; s->pad_turn_set[i] = 1;
    s->changes++;
}

/* ---- a section's bars (renderSongCtl: "Repeat bar", "Delete bar", "Clear section"), and ready-made song lines ---- */

static MdJson *arr_nth(MdJson *a, int n)
{
    MdJson *c = a && a->type == MDJ_ARR ? a->child : NULL;
    while (c && n-- > 0) c = c->next;
    return c;
}
/* sec.takes = the numbers in t (each written as the web app writes a whole number) */
static int write_takes(MdJson *sec, const int *t, int n)
{
    MdJson *arr = obj_item(sec, "takes");
    int i;
    if (!arr) { if (!(arr = obj_put(sec, "takes", MDJ_ARR))) return -1; }
    else { md_json_free(arr->child); arr->child = NULL; arr->len = 0; arr->type = MDJ_ARR; }
    for (i = 0; i < n; i++) {
        MdJson *c = md_json_new(MDJ_NUM, NULL);
        char b[16];
        if (!c) return -1;
        snprintf(b, sizeof b, "%d", t[i]);
        if (!(c->str = (char *)malloc(strlen(b) + 1))) { md_json_free(c); return -1; }
        strcpy(c->str, b); c->len = strlen(b); c->num = t[i];
        md_json_append(arr, c);
    }
    return 0;
}
static int read_takes(const MdJson *sec, int **out)
{
    const MdJson *arr = obj_item((MdJson *)sec, "takes"), *c;
    int n = 0, *t;
    *out = NULL;
    for (c = arr && arr->type == MDJ_ARR ? arr->child : NULL; c; c = c->next) n++;
    if (!(t = (int *)malloc(sizeof(int) * (size_t)(n + 1)))) return -1;
    n = 0;
    for (c = arr && arr->type == MDJ_ARR ? arr->child : NULL; c; c = c->next) t[n++] = c->type == MDJ_NUM ? (int)c->num : 0;
    *out = t;
    return n;
}
static void bar_free(Bar *b)
{
    int x;
    for (x = 0; x < b->n; x++) free(b->x[x].ev.ev);
    free(b->x); b->x = NULL; b->n = 0;
}

int md_song_bar_entries(const MdSong *s, char name, int b)
{
    int si = sec_index(s, name);
    if (si < 0 || b < 0 || b >= s->sec[si].nbars) return -1;
    return s->sec[si].bars[b].n;
}

/* "Repeat bar": a copy of bar b goes in after it, and later takes move on by one */
int md_song_bar_repeat(MdSong *s, MdPlayer *p, char name, int b)
{
    MdJson *sec = sec_json(s, name), *jb, *cp;
    int si = sec_index(s, name), n, k, *t, x;
    Section *S;
    Bar nb;
    Bar *grown;
    if (si < 0 || !sec || b < 0 || b >= s->sec[si].nbars || !(jb = arr_nth(obj_item(sec, "bars"), b))) return -1;
    S = &s->sec[si];
    nb.n = S->bars[b].n;
    if (!(nb.x = (Entry *)calloc((size_t)(nb.n ? nb.n : 1), sizeof(Entry)))) return -1;
    for (x = 0; x < nb.n; x++) {
        nb.x[x] = S->bars[b].x[x];
        nb.x[x].ev.ev = NULL;
        if (S->bars[b].x[x].ev.n) {
            if (!(nb.x[x].ev.ev = (Ev *)malloc(sizeof(Ev) * (size_t)S->bars[b].x[x].ev.n))) { bar_free(&nb); return -1; }
            memcpy(nb.x[x].ev.ev, S->bars[b].x[x].ev.ev, sizeof(Ev) * (size_t)S->bars[b].x[x].ev.n);
        }
    }
    if (!(grown = (Bar *)realloc(S->bars, sizeof(Bar) * (size_t)(S->nbars + 1)))) { bar_free(&nb); return -1; }
    S->bars = grown;
    if (!(cp = md_json_copy(jb, NULL))) { bar_free(&nb); return -1; }
    if ((n = read_takes(sec, &t)) < 0) { md_json_free(cp); bar_free(&nb); return -1; }
    for (k = 0; k < n; k++) if (t[k] > b) t[k]++;
    if (write_takes(sec, t, n)) { free(t); md_json_free(cp); bar_free(&nb); return -1; }
    free(t);
    cells_forget(s, name);
    cp->next = jb->next; jb->next = cp; obj_item(sec, "bars")->len++;
    memmove(&S->bars[b + 2], &S->bars[b + 1], sizeof(Bar) * (size_t)(S->nbars - b - 1));
    S->bars[b + 1] = nb; S->nbars++;
    s->song_changed = 1; s->changes++;
    if (p && player_fit(p)) return -1;
    return 0;
}

/* "Delete bar": takes after it move back by one; a take that started on the last bar goes */
int md_song_bar_delete(MdSong *s, char name, int b)
{
    MdJson *sec = sec_json(s, name), *bars = obj_item(sec, "bars"), **at;
    int si = sec_index(s, name), n, k, m = 0, *t, nb;
    Section *S;
    if (si < 0 || !sec || !bars || b < 0 || b >= s->sec[si].nbars || !arr_nth(bars, b)) return -1;
    S = &s->sec[si];
    nb = S->nbars - 1;
    if ((n = read_takes(sec, &t)) < 0) return -1;
    for (k = 0; k < n; k++) {   /* takes.map(t => t > b ? t - 1 : t).filter((t, i, a) => t < bars.length && a.indexOf(t) === i) */
        int v = t[k] > b ? t[k] - 1 : t[k], j, dup = 0;
        for (j = 0; j < m; j++) if (t[j] == v) dup = 1;
        if (v < nb && !dup) t[m++] = v;
    }
    if (write_takes(sec, t, m)) { free(t); return -1; }
    free(t);
    cells_forget(s, name);
    for (at = &bars->child, k = 0; k < b; k++) at = &(*at)->next;
    { MdJson *gone = *at; *at = gone->next; gone->next = NULL; md_json_free(gone); bars->len--; }
    bar_free(&S->bars[b]);
    memmove(&S->bars[b], &S->bars[b + 1], sizeof(Bar) * (size_t)(S->nbars - b - 1));
    S->nbars = nb;
    s->song_changed = 1; s->changes++;
    return 0;
}

/* "Clear section": no bars, no takes (its copies of catches stay, as on the phone) */
int md_song_section_clear(MdSong *s, char name)
{
    MdJson *sec = sec_json(s, name), *bars;
    int si = sec_index(s, name), b;
    if (si < 0 || !sec) return -1;
    if (!(bars = obj_put(sec, "bars", MDJ_ARR)) || write_takes(sec, NULL, 0)) return -1;
    (void)bars;
    cells_forget(s, name);
    for (b = 0; b < s->sec[si].nbars; b++) bar_free(&s->sec[si].bars[b]);
    s->sec[si].nbars = 0;
    s->song_changed = 1; s->changes++;
    return 0;
}

/* SONG.sections[k] = { bars: [], takes: [] }, in letter order among the sections (secNames) */
static int section_add_empty(MdSong *s, MdPlayer *p, char name)
{
    MdJson *secs = obj_item(s->j_song, "sections"), *o;
    char key[2] = { name, 0 };
    int si;
    if (s->nsec >= MAXSEC || name < 'A' || name > 'Z') return -1;
    if (!secs || secs->type != MDJ_OBJ) { if (!(secs = obj_put(s->j_song, "sections", MDJ_OBJ))) return -1; }
    if (!(o = obj_put(secs, key, MDJ_OBJ)) || !obj_put(o, "bars", MDJ_ARR) || !obj_put(o, "takes", MDJ_ARR)) return -1;
    for (si = 0; si < s->nsec && s->sec[si].name < name; si++) {}
    memmove(&s->sec[si + 1], &s->sec[si], sizeof(Section) * (size_t)(s->nsec - si));
    memmove(&s->sec_part[si + 1], &s->sec_part[si], sizeof(int) * (size_t)(s->nsec - si));
    memset(&s->sec[si], 0, sizeof(Section));
    s->sec[si].name = name; s->sec_part[si] = -1;
    s->nsec++;
    if (p) { int i; for (i = 0; i < p->nlist; i++) if (p->list[i].sec >= si) p->list[i].sec++; }   /* a song playing keeps its sections */
    return 0;
}

/* the ready-made song lines ("ABABCB", "AABA", "ABAB"): sections that don't exist yet are made, empty */
int md_song_line_pattern(MdSong *s, MdPlayer *p, const char *pat)
{
    int n = (int)strlen(pat), i, need = 0;
    char seen[27] = { 0 };
    if (!s->j_song || n < 1 || n > 64) return -1;
    for (i = 0; i < n; i++) {
        if (pat[i] < 'A' || pat[i] > 'Z') return -1;
        if (sec_index(s, pat[i]) < 0 && !strchr(seen, pat[i])) { seen[need++] = pat[i]; }
    }
    if (s->nsec + need > MAXSEC) return -1;
    for (i = 0; i < need; i++) if (section_add_empty(s, p, seen[i])) return -1;
    if (write_order(s, pat, n)) return -1;
    memcpy(s->order, pat, (size_t)n); s->order[n] = 0; s->norder = n;
    s->song_changed = 1; s->changes++;
    if (p && player_fit(p)) return -1;
    return 0;
}

/* "Clear the line" */
int md_song_line_clear(MdSong *s)
{
    if (!s->j_song || write_order(s, "", 0)) return -1;
    s->order[0] = 0; s->norder = 0;
    s->song_changed = 1; s->changes++;
    return 0;
}

/* "From bar n": the section from that bar, once */
void md_player_section_from(MdPlayer *p, char section, int from)
{
    const MdSong *S = p->s;
    int si = sec_index(S, section), b, n = 0;
    if (si < 0 || from < 0 || from >= S->sec[si].nbars) return;
    for (b = from; b < S->sec[si].nbars && n < p->cap; b++) { Item it = { si, b, 0, 0, -1, 0, 0 }; it.bar = b; p->list[n++] = it; }
    p->nlist = n;
    play_list(p, 0, 1);
}

/* ================================================================ the cell editor (js/31-song-edit.js): a section's
   grid has a row for each pad (catch and layer) that played and a column for each bar. Picked cells can be
   deleted, filled with their row's pad, swapped for another pad, or made turnarounds, and the last change undone. */

#define MAXROWS 64
typedef struct { int dm, clip, lane; } RowKey;   /* rowKeyOf: 'dm', or clipId + lane */
static int same_row(const Entry *e, const RowKey *r) { return e->dm ? r->dm : !r->dm && e->clip == r->clip && e->lane == r->lane; }
/* songRows: each row in the order the bars first use it */
static int sec_rows(const Section *S, RowKey *out, int max)
{
    int b, x, n = 0, k;
    for (b = 0; b < S->nbars; b++) for (x = 0; x < S->bars[b].n; x++) {
        const Entry *e = &S->bars[b].x[x];
        for (k = 0; k < n; k++) if (same_row(e, &out[k])) break;
        if (k < n || n >= max) continue;
        out[n].dm = e->dm; out[n].clip = e->dm ? -1 : e->clip; out[n].lane = e->dm ? -1 : e->lane;
        n++;
    }
    return n;
}
/* bar.find(y => rowKeyOf(y) === rk) */
static int cell_find(const Bar *bar, const RowKey *r)
{
    int x;
    for (x = 0; x < bar->n; x++) if (same_row(&bar->x[x], r)) return x;
    return -1;
}
/* the x-th entry of a bar in the backup (the entries md-core loaded are the bar's objects, in order) */
static MdJson *bar_obj(MdJson *bar, int x)
{
    MdJson *c;
    for (c = bar && bar->type == MDJ_ARR ? bar->child : NULL; c; c = c->next) if (c->type == MDJ_OBJ && x-- == 0) return c;
    return NULL;
}
/* take c out of its array or object (c is not freed) */
static void unlink_item(MdJson *parent, MdJson *c)
{
    MdJson **at;
    for (at = &parent->child; *at && *at != c; at = &(*at)->next) {}
    if (*at) { *at = c->next; c->next = NULL; parent->len--; }
}
/* put c (named) in o in place of the item with its name, or at the end */
static void obj_set_node(MdJson *o, MdJson *c)
{
    MdJson *old = obj_item(o, c->key), **at;
    if (!old) { md_json_append(o, c); return; }
    for (at = &o->child; *at != old; at = &(*at)->next) {}
    c->next = old->next; old->next = NULL; *at = c;
    md_json_free(old);
}
static void obj_del(MdJson *o, const char *key)
{
    MdJson *c = obj_item(o, key);
    if (c) { unlink_item(o, c); md_json_free(c); }
}
static int entry_copy(Entry *to, const Entry *from)
{
    *to = *from;
    to->ev.ev = NULL;
    if (from->ev.n) {
        if (!(to->ev.ev = (Ev *)malloc(sizeof(Ev) * (size_t)from->ev.n))) { to->ev.n = 0; return -1; }
        memcpy(to->ev.ev, from->ev.ev, sizeof(Ev) * (size_t)from->ev.n);
    }
    return 0;
}
static int sec_copy(const Section *a, Section *o)
{
    int b, x;
    memset(o, 0, sizeof *o);
    o->name = a->name; o->clip0 = a->clip0; o->nclips = a->nclips;
    if (!(o->bars = (Bar *)calloc((size_t)(a->nbars ? a->nbars : 1), sizeof(Bar)))) return -1;
    for (b = 0; b < a->nbars; b++) {
        const Bar *f = &a->bars[b];
        Bar *t = &o->bars[b];
        o->nbars = b + 1;
        if (!(t->x = (Entry *)calloc((size_t)(f->n ? f->n : 1), sizeof(Entry)))) return -1;
        for (x = 0; x < f->n; x++) { if (entry_copy(&t->x[x], &f->x[x])) return -1; t->n = x + 1; }
    }
    return 0;
}
/* a pad's settings in a section get the channel strip of the same settings elsewhere (snapKey), or a new one */
static int find_owner(MdSong *s, const Entry *e)
{
    int a, b, x;
    if (e->dm || !e->has_fx_key || (!e->has_fx && !e->has_snd)) return -1;
    for (a = 0; a < s->nsec; a++) for (b = 0; b < s->sec[a].nbars; b++) for (x = 0; x < s->sec[a].bars[b].n; x++) {
        const Entry *f = &s->sec[a].bars[b].x[x];
        if (f != e && !f->dm && f->has_fx_key && f->owner >= 0 && fx_equal(e, f)) return f->owner;
    }
    return NPAD + s->nsnaps++;
}

static void cells_forget(MdSong *s, char name)
{
    if (!s->undo_name || (name && name != s->undo_name)) return;
    free_section(&s->undo_sec);
    md_json_free(s->undo_bars); md_json_free(s->undo_clips);
    s->undo_bars = s->undo_clips = NULL;
    s->undo_name = 0;
}

int md_song_cell_rows(const MdSong *s, char name, MdCellRow *out, int max)
{
    static const int colour_order[] = { MD_LAY_LEAD, MD_LAY_RISE, MD_LAY_GUITAR, MD_LAY_ARP, MD_LAY_ACOUSTIC, MD_LAY_PAD, MD_LAY_BASS, MD_LAY_DRUMS };   /* LANES */
    RowKey r[MAXROWS];
    int si = sec_index(s, name), n, i, b;
    const Section *S;
    if (si < 0) return -1;
    S = &s->sec[si];
    n = sec_rows(S, r, MAXROWS);
    for (i = 0; i < n && i < max; i++) {
        MdCellRow *o = &out[i];
        memset(o, 0, sizeof *o);
        o->drums = r[i].dm; o->lane = r[i].lane;
        if (r[i].dm) {
            int st = -1;
            for (b = 0; b < S->nbars && st < 0; b++) { int x = cell_find(&S->bars[b], &r[i]); if (x >= 0) st = S->bars[b].x[x].style; }
            o->name = st >= 0 ? STYLES[st].name : "drums";
            o->colour = MD_LAY_DRUMS;
        } else {
            const Clip *c = r[i].clip >= 0 ? &s->clips[r[i].clip] : NULL;
            o->name = c ? c->name : "deleted catch";
            o->colour = MD_LAY_LEAD;   /* padLane(c, lane) */
            if (r[i].lane >= 0) o->colour = r[i].lane;
            else if (c) { int k; for (k = 0; k < 8; k++) if (c->has[colour_order[k]] && (c->keep >> colour_order[k] & 1)) { o->colour = colour_order[k]; break; } }
        }
        for (b = 0; b < S->nbars; b++) if (cell_find(&S->bars[b], &r[i]) >= 0) o->cells++;
    }
    return n;
}

int md_song_cell_grid(const MdSong *s, char name, int bar0, int nb, unsigned char *out, int maxrows)
{
    RowKey r[MAXROWS];
    int si = sec_index(s, name), n, i, j;
    const Section *S;
    if (si < 0 || nb < 0) return -1;
    S = &s->sec[si];
    n = sec_rows(S, r, MAXROWS);
    for (i = 0; i < n && i < maxrows; i++) for (j = 0; j < nb; j++) {
        int b = bar0 + j, x;
        if (b < 0 || b >= S->nbars) { out[i * nb + j] = 3; continue; }
        x = cell_find(&S->bars[b], &r[i]);
        out[i * nb + j] = x < 0 ? 0 : S->bars[b].x[x].turn ? 2 : 1;
    }
    return n;
}

int md_song_cells_mark(MdSong *s, char name)
{
    MdJson *sec = sec_json(s, name);
    const MdJson *b, *c;
    int si = sec_index(s, name);
    if (si < 0 || !sec) return -1;
    cells_forget(s, 0);
    b = obj_item(sec, "bars"); c = obj_item(sec, "clips");
    s->undo_bars = b ? md_json_copy(b, "bars") : md_json_new(MDJ_ARR, "bars");
    s->undo_clips = c ? md_json_copy(c, "clips") : md_json_new(MDJ_OBJ, "clips");   /* sec.clips || {} */
    s->undo_name = name;
    if (!s->undo_bars || !s->undo_clips || sec_copy(&s->sec[si], &s->undo_sec)) { cells_forget(s, 0); return -1; }
    return 0;
}

int md_song_cells_can_undo(const MdSong *s, char name) { return name && s->undo_name == name; }

int md_song_cells_undo(MdSong *s, char name)
{
    MdJson *sec = sec_json(s, name);
    int si = sec_index(s, name);
    Section old;
    if (!md_song_cells_can_undo(s, name) || si < 0 || !sec) return -1;
    obj_set_node(sec, s->undo_bars); obj_set_node(sec, s->undo_clips);
    s->undo_bars = s->undo_clips = NULL;
    old = s->sec[si];
    s->sec[si] = s->undo_sec;
    memset(&s->undo_sec, 0, sizeof s->undo_sec);
    free_section(&old);
    s->undo_name = 0;
    s->song_changed = 1; s->changes++;
    return 0;
}

/* the picks, as rows of the grid as it is now */
static int cells_begin(MdSong *s, char name, MdJson **jbars, Section **S, RowKey *rows)
{
    MdJson *sec = sec_json(s, name);
    int si = sec_index(s, name);
    if (si < 0 || !sec || !(*jbars = obj_item(sec, "bars")) || (*jbars)->type != MDJ_ARR) return -1;
    *S = &s->sec[si];
    return sec_rows(*S, rows, MAXROWS);
}
static int pick_ok(const Section *S, const MdCell *c, int nrows) { return c->bar >= 0 && c->bar < S->nbars && c->row >= 0 && c->row < nrows; }

int md_song_cells_delete(MdSong *s, char name, const MdCell *c, int n)
{
    RowKey rows[MAXROWS];
    MdJson *jbars;
    Section *S;
    int nr = cells_begin(s, name, &jbars, &S, rows), i, done = 0;
    if (nr < 0) return -1;
    for (i = 0; i < n; i++) {
        Bar *bar;
        MdJson *jb, *jx;
        int x;
        if (!pick_ok(S, &c[i], nr)) continue;
        bar = &S->bars[c[i].bar];
        if ((x = cell_find(bar, &rows[c[i].row])) < 0) continue;
        if (!(jb = arr_nth(jbars, c[i].bar)) || !(jx = bar_obj(jb, x))) return -1;
        unlink_item(jb, jx); md_json_free(jx);
        free(bar->x[x].ev.ev);
        memmove(&bar->x[x], &bar->x[x + 1], sizeof(Entry) * (size_t)(bar->n - x - 1));
        bar->n--;
        done++;
    }
    if (done) { s->song_changed = 1; s->changes++; }
    return done;
}

/* carryOff: where the row's loop would be in bar b, carrying on from its nearest neighbour in the row */
static int carry_off(const Section *S, const RowKey *r, int b, int len)
{
    int d, k;
    for (d = 1; d < S->nbars; d++) for (k = 0; k < 2; k++) {
        int bb = k ? b + d : b - d, x;
        if (bb < 0 || bb >= S->nbars || (x = cell_find(&S->bars[bb], r)) < 0 || S->bars[bb].x[x].dm) continue;
        return ((S->bars[bb].x[x].off + 16 * (b - bb)) % len + len) % len;
    }
    return 0;
}

int md_song_cells_add(MdSong *s, char name, const MdCell *c, int n)
{
    RowKey rows[MAXROWS];
    MdJson *jbars;
    Section *S;
    int nr = cells_begin(s, name, &jbars, &S, rows), i, done = 0;
    if (nr < 0) return -1;
    for (i = 0; i < n; i++) {
        const RowKey *r;
        Bar *bar;
        MdJson *jb, *cp;
        Entry nx, *grown;
        int tb, tx = -1;
        if (!pick_ok(S, &c[i], nr)) continue;
        r = &rows[c[i].row]; bar = &S->bars[c[i].bar];
        if (cell_find(bar, r) >= 0) continue;   /* not an empty one */
        for (tb = 0; tb < S->nbars && tx < 0; tb++) tx = cell_find(&S->bars[tb], r);   /* s.bars.flat().find(...) */
        if (tx < 0) continue;
        tb--;
        if (!(jb = arr_nth(jbars, c[i].bar)) || !(cp = bar_obj(arr_nth(jbars, tb), tx))) return -1;
        if (!(cp = md_json_copy(cp, NULL))) return -1;
        obj_del(cp, "turn");
        if (entry_copy(&nx, &S->bars[tb].x[tx])) { md_json_free(cp); return -1; }
        nx.turn = 0;
        if (!nx.dm) {
            nx.off = nx.clip >= 0 ? carry_off(S, r, c[i].bar, s->clips[nx.clip].len) : 0;
            if (put_int(cp, "off", nx.off)) { md_json_free(cp); free(nx.ev.ev); return -1; }
        }
        if (!(grown = (Entry *)realloc(bar->x, sizeof(Entry) * (size_t)(bar->n + 1)))) { md_json_free(cp); free(nx.ev.ev); return -1; }
        bar->x = grown;
        bar->x[bar->n++] = nx;
        md_json_append(jb, cp);
        done++;
    }
    if (done) { s->song_changed = 1; s->changes++; }
    return done;
}

int md_song_cells_swap(MdSong *s, char name, const MdCell *c, int n, int pad)
{
    RowKey rows[MAXROWS];
    MdJson *jbars, *sec = sec_json(s, name), *clips, *copy;
    Section *S;
    const PadDef *d;
    const char *one[NLANE];
    char lanes[NLANE][16], id[40];
    int nr = cells_begin(s, name, &jbars, &S, rows), i, k, nl, ci, len, done = 0, any = 0;
    Clip nc;
    RecEntry rx;
    if (nr < 0 || pad < 0 || pad >= NPAD || s->pads[pad].clip < 0) return -1;
    d = &s->pads[pad];
    for (i = 0; i < n; i++) {   /* swappable: picked cells with a pad in (not the drum machine) */
        int x;
        if (pick_ok(S, &c[i], nr) && !rows[c[i].row].dm && (x = cell_find(&S->bars[c[i].bar], &rows[c[i].row])) >= 0) any = 1;
        (void)x;
    }
    if (!any) return 0;
    /* snapClip(c, pd.lane ? [pd.lane] : the kept layers, s) */
    if (d->lane >= 0) { one[0] = md_layer_name((MdLayer)d->lane); nl = 1; } else nl = kept_lanes(&s->clips[d->clip], one);
    for (k = 0; k < nl; k++) { strncpy(lanes[k], one[k], 15); lanes[k][15] = 0; }
    if (!md_json_is(clips = obj_item(sec, "clips"), MDJ_OBJ) && !(clips = obj_put(sec, "clips", MDJ_OBJ))) return -1;
    snap_id(s, clips, id);
    if (!(copy = snap_clip(clip_json(s, d->clip), id, (const char (*)[16])lanes, nl))) return -1;
    if (load_clip(copy, &nc)) { clip_free(&nc); md_json_free(copy); return -1; }
    if (s->nclips >= s->nclips_cap) {
        int cap = s->nclips_cap ? s->nclips_cap * 2 : 16;
        Clip *g = (Clip *)realloc(s->clips, sizeof(Clip) * (size_t)cap);
        if (!g) { clip_free(&nc); md_json_free(copy); return -1; }
        memset(g + s->nclips_cap, 0, sizeof(Clip) * (size_t)(cap - s->nclips_cap));
        s->clips = g; s->nclips_cap = cap;
    }
    md_json_append(clips, copy);
    ci = s->nclips; s->clips[s->nclips++] = nc;
    len = s->clips[d->clip].len;
    memset(&rx, 0, sizeof rx);
    rx.pad = pad; rx.clip = d->clip; rx.lane = d->lane; rx.has_fx = d->has_fx; rx.fx = d->fx; rx.fx_json = s->j_pad_fx[pad];
    rx.has_snd = d->has_snd; rx.snd_json = s->j_pad_snd[pad];
    for (i = 0; i < n; i++) {
        Bar *bar;
        Entry *e;
        MdJson *jb, *jx, *o, *f, **at;
        const MdJson *src = md_json_get(clip_json(s, d->clip), "id");
        int x, turn, off;
        if (!pick_ok(S, &c[i], nr) || rows[c[i].row].dm) continue;
        bar = &S->bars[c[i].bar];
        if ((x = cell_find(bar, &rows[c[i].row])) < 0) continue;
        e = &bar->x[x];
        if (!(jb = arr_nth(jbars, c[i].bar)) || !(jx = bar_obj(jb, x))) return -1;
        turn = e->turn;
        off = (e->off % len + len) % len;
        /* { pad, fx, snd, clipId: the copy, src: c.id, lane, off } (and turn: true if it had one) */
        if (!(o = md_json_new(MDJ_OBJ, NULL)) || put_int(o, "pad", pad)) { md_json_free(o); return -1; }
        if (rx.has_fx) { if (!(f = fx_json(&rx, "fx"))) { md_json_free(o); return -1; } md_json_append(o, f); }
        else if (!obj_put(o, "fx", MDJ_NULL)) { md_json_free(o); return -1; }
        if ((rx.has_snd && rx.snd_json) ? put_copy(o, "snd", rx.snd_json) : !obj_put(o, "snd", MDJ_NULL)) { md_json_free(o); return -1; }
        if (put_str(o, "clipId", id) || (src ? put_copy(o, "src", src) : !obj_put(o, "src", MDJ_NULL)) ||
            (d->lane >= 0 ? put_str(o, "lane", md_layer_name((MdLayer)d->lane)) : !obj_put(o, "lane", MDJ_NULL)) ||
            put_int(o, "off", off) || (turn && !obj_put(o, "turn", MDJ_TRUE))) { md_json_free(o); return -1; }
        for (at = &jb->child; *at != jx; at = &(*at)->next) {}
        o->next = jx->next; jx->next = NULL; *at = o;
        md_json_free(jx);
        free(e->ev.ev);
        memset(e, 0, sizeof *e);
        e->clip = ci; e->clip_global = -1; e->style = -1; e->src1 = d->clip + 1;
        e->lane = d->lane; e->off = off; e->turn = turn; e->pad = pad;
        e->has_fx_key = 1; e->has_fx = d->has_fx; e->fx = d->fx; e->has_snd = d->has_snd; e->snd = d->snd;
        e->owner = find_owner(s, e);
        done++;
    }
    s->song_changed = 1; s->changes++;
    return done;
}

/* A pad put into a run of a section's bars, as if it had been playing from bar0 (the section keeps a copy of its catch,
   as the grid's swap does). For a take played live on Chords while the section was recorded. */
/* a catch (ci0, lane0: one layer or -1 for its kept layers) into a section's bars, with pad's sound settings, or none
   when pad is -1 (the entry then has no pad: the section's copy plays with a pad's plain sound) */
static int sec_put(MdSong *s, char name, int bar0, int nbars, int pad, int ci0, int lane0)
{
    MdJson *jbars, *sec = sec_json(s, name), *clips, *copy;
    Section *S;
    const PadDef *d;
    const char *one[NLANE];
    const MdJson *src;
    char lanes[NLANE][16], id[40];
    int si = sec_index(s, name), i, k, nl, ci, len;
    Clip nc;
    RecEntry rx;
    PadDef none;
    if (si < 0 || !sec || !(jbars = obj_item(sec, "bars")) || jbars->type != MDJ_ARR) return -1;
    if (ci0 < 0 || ci0 >= s->nglobal) return -1;
    S = &s->sec[si];
    if (pad >= 0) d = &s->pads[pad];
    else { memset(&none, 0, sizeof none); none.clip = ci0; none.lane = lane0; d = &none; }
    if (bar0 < 0) { nbars += bar0; bar0 = 0; }
    if (bar0 + nbars > S->nbars) nbars = S->nbars - bar0;
    if (nbars <= 0) return 0;
    if (d->lane >= 0) { one[0] = md_layer_name((MdLayer)d->lane); nl = 1; } else nl = kept_lanes(&s->clips[d->clip], one);
    for (k = 0; k < nl; k++) { strncpy(lanes[k], one[k], 15); lanes[k][15] = 0; }
    if (!md_json_is(clips = obj_item(sec, "clips"), MDJ_OBJ) && !(clips = obj_put(sec, "clips", MDJ_OBJ))) return -1;
    snap_id(s, clips, id);
    if (!(copy = snap_clip(clip_json(s, d->clip), id, (const char (*)[16])lanes, nl))) return -1;
    if (load_clip(copy, &nc)) { clip_free(&nc); md_json_free(copy); return -1; }
    if (s->nclips >= s->nclips_cap) {
        int cap = s->nclips_cap ? s->nclips_cap * 2 : 16;
        Clip *g = (Clip *)realloc(s->clips, sizeof(Clip) * (size_t)cap);
        if (!g) { clip_free(&nc); md_json_free(copy); return -1; }
        memset(g + s->nclips_cap, 0, sizeof(Clip) * (size_t)(cap - s->nclips_cap));
        s->clips = g; s->nclips_cap = cap;
    }
    md_json_append(clips, copy);
    ci = s->nclips; s->clips[s->nclips++] = nc;
    len = s->clips[d->clip].len > 0 ? s->clips[d->clip].len : 16;
    src = md_json_get(clip_json(s, d->clip), "id");
    memset(&rx, 0, sizeof rx);
    rx.pad = pad; rx.clip = d->clip; rx.lane = d->lane; rx.has_fx = d->has_fx; rx.fx = d->fx; rx.fx_json = pad >= 0 ? s->j_pad_fx[pad] : NULL;
    rx.has_snd = d->has_snd; rx.snd_json = pad >= 0 ? s->j_pad_snd[pad] : NULL;
    for (i = 0; i < nbars; i++) {
        Bar *bar = &S->bars[bar0 + i];
        MdJson *jb = arr_nth(jbars, bar0 + i), *o, *f;
        Entry *grown, *e;
        int off = (i * 16) % len;
        if (!jb) return -1;
        /* { pad, fx, snd, clipId: the copy, src: c.id, lane, off } */
        if (!(o = md_json_new(MDJ_OBJ, NULL)) || (pad >= 0 && put_int(o, "pad", pad))) { md_json_free(o); return -1; }
        if (rx.has_fx) { if (!(f = fx_json(&rx, "fx"))) { md_json_free(o); return -1; } md_json_append(o, f); }
        else if (!obj_put(o, "fx", MDJ_NULL)) { md_json_free(o); return -1; }
        if ((rx.has_snd && rx.snd_json) ? put_copy(o, "snd", rx.snd_json) : !obj_put(o, "snd", MDJ_NULL)) { md_json_free(o); return -1; }
        if (put_str(o, "clipId", id) || (src ? put_copy(o, "src", src) : !obj_put(o, "src", MDJ_NULL)) ||
            (d->lane >= 0 ? put_str(o, "lane", md_layer_name((MdLayer)d->lane)) : !obj_put(o, "lane", MDJ_NULL)) ||
            put_int(o, "off", off)) { md_json_free(o); return -1; }
        if (!(grown = (Entry *)realloc(bar->x, sizeof(Entry) * (size_t)(bar->n + 1)))) { md_json_free(o); return -1; }
        bar->x = grown;
        md_json_append(jb, o);
        e = &bar->x[bar->n++];
        memset(e, 0, sizeof *e);
        e->clip = ci; e->clip_global = -1; e->style = -1; e->src1 = d->clip + 1;
        e->lane = d->lane; e->off = off; e->turn = 0; e->pad = pad;
        e->has_fx_key = 1; e->has_fx = d->has_fx; e->fx = d->fx; e->has_snd = d->has_snd; e->snd = d->snd;
        e->owner = find_owner(s, e);
    }
    s->song_changed = 1; s->changes++;
    return nbars;
}
int md_song_section_put_pad(MdSong *s, char name, int bar0, int nbars, int pad)
{
    if (pad < 0 || pad >= NPAD || s->pads[pad].clip < 0) return -1;
    return sec_put(s, name, bar0, nbars, pad, s->pads[pad].clip, s->pads[pad].lane);
}
int md_song_section_put_catch(MdSong *s, char name, int bar0, int nbars, int ci)
{
    int c = cat_clip(s, ci);   /* the catch's number (md_song_catch) to its clip */
    return c < 0 ? -1 : sec_put(s, name, bar0, nbars, -1, c, -1);
}

int md_song_cells_turn(MdSong *s, char name, const MdCell *c, int n)
{
    RowKey rows[MAXROWS];
    MdJson *jbars;
    Section *S;
    int nr = cells_begin(s, name, &jbars, &S, rows), i, pass, all = 1, some = 0;
    if (nr < 0) return -1;
    for (pass = 0; pass < 2; pass++) for (i = 0; i < n; i++) {   /* first: are they all turnarounds already? then: change them */
        Bar *bar;
        MdJson *jx;
        int x;
        if (!pick_ok(S, &c[i], nr) || rows[c[i].row].dm) continue;
        bar = &S->bars[c[i].bar];
        if ((x = cell_find(bar, &rows[c[i].row])) < 0) continue;
        if (!pass) { some = 1; if (!bar->x[x].turn) all = 0; continue; }
        if (!(jx = bar_obj(arr_nth(jbars, c[i].bar), x))) return -1;
        if (all) obj_del(jx, "turn"); else if (!obj_put(jx, "turn", MDJ_TRUE)) return -1;
        bar->x[x].turn = !all;
    }
    if (!some) return -1;
    s->song_changed = 1; s->changes++;
    return !all;
}


/* ================================================================ catches made on the handheld */

/* room for one more catch in clips (a pending fitting reuses its place) */
static int clips_room(MdSong *s)
{
    if (s->nclips < s->nclips_cap) return 0;
    {
        int cap = s->nclips_cap ? s->nclips_cap * 2 : 16;
        Clip *g = (Clip *)realloc(s->clips, sizeof(Clip) * (size_t)cap);
        if (!g) return -1;
        memset(g + s->nclips_cap, 0, sizeof(Clip) * (size_t)(cap - s->nclips_cap));
        s->clips = g; s->nclips_cap = cap;
    }
    return 0;
}
/* a new catch made on the handheld: j (taken over) and its loaded form go on the end; returns its clip, or -1 */
static int x_add(MdSong *s, MdJson *j, Clip *c)
{
    if (clips_room(s)) return -1;
    if (s->nx >= s->xcap) {
        int cap = s->xcap ? s->xcap * 2 : 8;
        int *a = (int *)realloc(s->xclip, sizeof(int) * (size_t)cap);
        MdJson **b;
        if (!a) return -1;
        s->xclip = a;
        if (!(b = (MdJson **)realloc(s->xjson, sizeof(MdJson *) * (size_t)cap))) return -1;
        s->xjson = b; s->xcap = cap;
    }
    s->clips[s->nclips] = *c;
    s->xclip[s->nx] = s->nclips; s->xjson[s->nx] = j; s->nx++;
    return s->nclips++;
}
/* an id no catch has: prefix + Date.now() + a number below 1000 (the web app's 'fit' + Date.now() + random) */
static void new_id(MdSong *s, const char *prefix, char out[48])
{
    static unsigned n;
    do {
        unsigned r = (unsigned)(((unsigned long long)(s->changes + 7) * 2654435761u + (n++) * 40503u + (unsigned)clock()) % 1000u);
        snprintf(out, 48, "%s%.0f%u", prefix, floor(s->now_ms), r);
    } while (catch_by_id(s, out) >= 0 || (s->xpend >= 0 && !strcmp(s->clips[s->xclip[s->xpend]].id, out)));
}
static int put_dbl(MdJson *o, const char *key, double v)   /* o[key] = v (left as it was if it is that already) */
{
    const MdJson *was = md_json_get(o, key);
    char t[32];
    if (was && was->type == MDJ_NUM && was->num == v) return 0;
    md_json_num_text(v, t);
    return put_num(o, key, t);
}
static int set_dbl(MdJson *n, double v)   /* an item of an array */
{
    char t[32];
    size_t k;
    if (n->type == MDJ_NUM && n->num == v) return 0;
    md_json_num_text(v, t); k = strlen(t);
    free(n->str);
    if (!(n->str = (char *)malloc(k + 1))) return -1;
    memcpy(n->str, t, k + 1); n->len = k; n->num = v; n->type = MDJ_NUM;
    return 0;
}

/* ================================================================ making a pad fit another pad (js/21-fit.js) */

struct FitState {
    int pad, ref, src;         /* FIT.i, FIT.ref, and the original catch (pv.clipId) */
    MdFitOpt opt;
    int hearing;               /* FIT.hearing: 1 'fitted', 0 'original' */
    PadDef orig;               /* the pad as it was (P.fitPreview) */
    MdJson *orig_own; const MdJson *orig_fx, *orig_snd; int orig_fx_set, orig_fit_set;
    MdJson *pv;                /* { fx: pv.fx, snd: pv.snd } as the web app has them */
    MdJson *heard;             /* fitSound's { fx, snd }, while the pad plays the fitted version */
    int moved, notes, npicks, picks[64];
};

static const char *const DRUMK[] = { "crash", "hat", "snare", "tom", "kick" };
static int j_drum(const MdJson *e) { return find_name(DRUMK, 5, md_json_str(md_json_get(e, "kind"))) >= 0; }   /* isDrum */
static int j_has(const MdJson *e, const char *k) { const MdJson *v = md_json_get(e, k); return v && v->type != MDJ_NULL; }   /* e[k] != null */
static double j_num(const MdJson *e, const char *k) { return md_json_num(md_json_get(e, k), 0); }
static int j_kind(const MdJson *e, const char *k) { const char *x = md_json_str(md_json_get(e, "kind")); return x && !strcmp(x, k); }

static const int MODE_PCS[6][7] = { { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 1, 3, 5, 7, 8, 10 },
                                    { 0, 2, 3, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 11 } };
static const char *const MODE_KEYS[6] = { "aeolian", "harmonic", "phrygian", "dorian", "mixolydian", "ionian" };
static const char *const MODE_SAY[6] = { "minor", "harmonic minor", "phrygian", "dorian", "mixolydian", "major" };
static const char *const NOTE_NAMES[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static int mode_of(const char *sc) { int m = find_name(MODE_KEYS, 6, sc); return m < 0 ? 0 : m; }   /* MODES[x] || MODES.aeolian */

static double pc_of(double m, double key) { return fmod(fmod(m - key, 12) + 12, 12); }
typedef struct { double tones[3]; int nt; double root, fifth; int minor; } Chord;
/* chordInfo(labelToChord(label)): 0 if it isn't a chord */
static int chord_info(const char *label, double key, Chord *c)
{
    int root = -1, k;
    if (!label || label[0] < 'A' || label[0] > 'G') return 0;
    for (k = 0; k < 12; k++) {
        size_t n = strlen(NOTE_NAMES[k]);
        if (!strncmp(label, NOTE_NAMES[k], n) && (n == 2 || label[1] != '#')) { root = k; break; }
    }
    if (root < 0) return 0;
    c->minor = label[1 + (label[1] == '#')] == 'm';
    c->root = pc_of(root, key);
    c->tones[0] = c->root; c->tones[1] = fmod(c->root + (c->minor ? 3 : 4), 12); c->tones[2] = fmod(c->root + 7, 12); c->nt = 3;
    c->fifth = c->tones[2];
    return 1;
}
static int has_pc(const double *pcs, int n, double pc) { int i; for (i = 0; i < n; i++) if (pcs[i] == pc) return 1; return 0; }
/* nearestIn: the nearest note whose pitch class is in pcs, trying down a semitone before up */
static double nearest_in(double m, const double *pcs, int n, double key)
{
    static const int d[13] = { 0, -1, 1, -2, 2, -3, 3, -4, 4, -5, 5, -6, 6 };
    int i;
    for (i = 0; i < 13; i++) if (has_pc(pcs, n, pc_of(m + d[i], key))) return m + d[i];
    return m;
}
static int is_strong(const MdJson *e, int strict)
{
    const char *k = md_json_str(md_json_get(e, "kind"));
    double d = j_num(e, "d");
    if (strict || (k && (!strcmp(k, "pad") || !strcmp(k, "arp") || !strcmp(k, "pluck")))) return 1;
    if (fmod(j_num(e, "rel"), 4) == 0) return 1;
    if (!md_json_truthy(md_json_get(e, "d"))) d = 1;
    return d >= 4;
}
static const char *chord_label(const MdJson *chords, int i)   /* c.chords[i] || c.chords[0] */
{
    const char *x = md_json_str(md_json_at(chords, (size_t)i));
    if (i >= 0 && x && x[0]) return x;
    return md_json_str(md_json_at(chords, 0));
}
static const MdJson *chord_node(const MdJson *chords, int i)
{
    const MdJson *x = i >= 0 ? md_json_at(chords, (size_t)i) : NULL;
    return md_json_truthy(x) ? x : md_json_at(chords, 0);
}
/* refChordAt: the other pad's chord at a step of the fitted loop */
static int ref_chord_at(const MdJson *ref, const Clip *R, double step, Chord *c)
{
    double s = R->st0 + fmod(fmod(step, R->len) + R->len, R->len);
    return chord_info(chord_label(md_json_get(ref, "chords"), (int)floor(s / 16)), j_num(ref, "key"), c);
}
/* padLanes / padSoundCats: the layers a pad plays (lane, or -1 for the kept ones), as names */
static int pad_lanes(const MdJson *c, int lane, const char *out[NLANE])
{
    const MdJson *layers = md_json_get(c, "layers"), *keep = md_json_get(c, "keep"), *l;
    int n = 0;
    if (lane >= 0) { out[0] = md_layer_name((MdLayer)lane); return 1; }
    for (l = layers ? layers->child : NULL; l && n < NLANE; l = l->next)
        if (l->key && md_json_truthy(md_json_get(keep, l->key)) && l->len) out[n++] = l->key;
    return n;
}
/* eventCat */
static const char *event_cat(const MdJson *e)
{
    const char *ln = md_json_str(md_json_get(e, "lane")), *k = md_json_str(md_json_get(e, "kind"));
    if (ln && !strcmp(ln, "drums")) return "drums";
    if (!k) return NULL;
    if (!strcmp(k, "pad")) return "pad";
    if (!strcmp(k, "bass")) return "bass";
    if (!strcmp(k, "mel") || !strcmp(k, "arp") || !strcmp(k, "pluck") || !strcmp(k, "strum")) return "mel";
    return NULL;
}
static int sound_cats(const MdJson *c, int lane, const char *out[4])
{
    const char *ls[NLANE];
    int nl = pad_lanes(c, lane, ls), n = 0, i, j, k;
    for (i = 0; i < nl; i++) {
        const MdJson *l = md_json_get(md_json_get(c, "layers"), ls[i]), *e;
        for (e = l ? l->child : NULL, j = 0; e && j < 40; e = e->next, j++) {
            const char *cat = event_cat(e);
            if (!cat) continue;
            for (k = 0; k < n && strcmp(out[k], cat); k++) {}
            if (k == n && n < 4) out[n++] = cat;
        }
    }
    return n;
}
/* refInst: the other pad's sound for a category (its own choice, else what it was caught with) */
static const char *ref_inst(const MdJson *rsnd, const MdJson *ref, int rlane, const char *cat)
{
    const char *ls[NLANE], *v = md_json_str(md_json_get(rsnd, cat));
    int nl, i;
    if (v && v[0]) return v;
    nl = pad_lanes(ref, rlane, ls);
    for (i = 0; i < nl; i++) {
        const MdJson *l = md_json_get(md_json_get(ref, "layers"), ls[i]), *e;
        for (e = l ? l->child : NULL; e; e = e->next) {
            const char *c = event_cat(e);
            if (!c || strcmp(c, cat)) continue;
            v = md_json_str(md_json_get(e, !strcmp(cat, "drums") ? "kit" : !strcmp(cat, "bass") ? "style" : "inst"));
            if (v && v[0]) return v;
        }
    }
    return NULL;
}

/* fitScore: how well a bit of melody sits on the other pad's chords */
static double fit_score(const MdJson *const *evs, int n, double src_key, const MdJson *ref, const Clip *R, int shift_from, int at0, int *count)
{
    const int *sc = MODE_PCS[mode_of(md_json_str(md_json_get(ref, "scale")))];
    double pcs[7], score = 0;
    int i, k;
    for (k = 0; k < 7; k++) pcs[k] = sc[k];
    *count = 0;
    for (i = 0; i < n; i++) {
        const MdJson *e = evs[i];
        Chord ch;
        double pc;
        if (j_drum(e) || !j_has(e, "m")) continue;
        (*count)++;
        if (!ref_chord_at(ref, R, at0 + (j_num(e, "rel") - shift_from), &ch)) continue;
        pc = pc_of(j_num(e, "m"), src_key);
        if (is_strong(e, 0)) score += has_pc(ch.tones, 3, pc) ? 2 : has_pc(pcs, 7, pc) ? -0.5 : -2;
        else score += has_pc(pcs, 7, pc) ? 0.3 : -1;
    }
    return score;
}

typedef struct { int from, to, len; } FitPart;
typedef struct { MdJson *e; double rel; int i; } FitEv;
static int cmp_fitev(const void *a, const void *b)
{
    const FitEv *x = (const FitEv *)a, *y = (const FitEv *)b;
    return x->rel < y->rel ? -1 : x->rel > y->rel ? 1 : x->i - y->i;
}

/* buildFit: the fitted catch (a new object), from the original's and the other pad's objects as they are now */
static MdJson *fit_build(const MdJson *src, const Clip *S, int lane, const MdJson *ref, const Clip *R, const MdFitOpt *o, double made, struct FitState *F)
{
    const char *lanes[NLANE];
    int nl = pad_lanes(src, lane, lanes), N = S->len, L = R->len, newLen = N, np = 0, i, k, notes_on, nev = 0, cap = 0;
    FitPart *parts = (FitPart *)calloc((size_t)(L > N ? L : N) + 1, sizeof(FitPart));
    const MdJson *slayers = md_json_get(src, "layers");
    double key, shift_key, pcs[7];
    const int *sc;
    MdJson *c = NULL, *layers, *keep, *chords;
    FitEv *ev = NULL;
    if (!parts) return NULL;
    F->moved = F->notes = F->npicks = 0;
    if (o->len == MD_FIT_LEAVE || N == L) { parts[np].from = S->st0; parts[np].to = 0; parts[np++].len = N; newLen = N; }
    else if (o->len == MD_FIT_REPEAT) { int t; newLen = L; for (t = 0; t < L; t += N) { parts[np].from = S->st0; parts[np].to = t; parts[np++].len = N < L - t ? N : L - t; } }
    else if (o->len == MD_FIT_WIN) { parts[np].from = S->st0 + o->win * L; parts[np].to = 0; parts[np++].len = L; newLen = L; }
    else {   /* fold: bar by bar (or beat by beat), the part of the long pad that sits best on the other pad's chords */
        int U = L % 16 == 0 ? 16 : 4, kk = N / L > 1 ? N / L : 1, j, prev = -1, nall = 0, w;
        const MdJson **all, **win, *e;
        for (i = 0; i < nl; i++) { const MdJson *l = md_json_get(slayers, lanes[i]); nall += l ? (int)l->len : 0; }
        all = (const MdJson **)calloc((size_t)nall + 1, sizeof *all); win = (const MdJson **)calloc((size_t)nall + 1, sizeof *win);
        if (!all || !win) { free(all); free(win); free(parts); return NULL; }
        nall = 0;
        for (i = 0; i < nl; i++) { const MdJson *l = md_json_get(slayers, lanes[i]); for (e = l ? l->child : NULL; e; e = e->next) all[nall++] = e; }
        newLen = L;
        for (j = 0; j * U < L; j++) {
            int best = 0;
            double best_sc = -1e9;
            for (w = 0; w < kk; w++) {
                int from = S->st0 + w * L + j * U, nw = 0, cnt;
                double sco;
                for (i = 0; i < nall; i++) { double r = j_num(all[i], "rel"); if (r >= from && r < from + U) win[nw++] = all[i]; }
                sco = fit_score(win, nw, j_num(src, "key"), ref, R, from, j * U, &cnt);
                sco = sco + (cnt ? 0 : -1.5) + (w == prev ? 1.5 : 0);
                if (sco > best_sc) { best_sc = sco; best = w; }
            }
            prev = best;
            if (F->npicks < 64) F->picks[F->npicks++] = best;
            parts[np].from = S->st0 + best * L + j * U; parts[np].to = j * U; parts[np++].len = U;
        }
        free(all); free(win);
    }
    /* fitting the notes moves the catch into the other pad's key and scale */
    notes_on = o->notes != MD_FIT_NOTES_LEAVE;
    key = notes_on ? j_num(ref, "key") : j_num(src, "key");
    shift_key = key - j_num(src, "key");
    sc = MODE_PCS[mode_of(md_json_str(md_json_get(notes_on ? ref : src, "scale")))];
    for (k = 0; k < 7; k++) pcs[k] = sc[k];
    if (!(c = md_json_copy(src, NULL))) goto fail;
    if (!(layers = md_json_new(MDJ_OBJ, "layers"))) goto fail;
    obj_set_node(c, layers);
    for (i = 0; i < nl; i++) {
        const MdJson *l = md_json_get(slayers, lanes[i]), *e0;
        MdJson *out;
        int p;
        nev = 0;
        for (p = 0; p < np; p++) for (e0 = l ? l->child : NULL; e0; e0 = e0->next) {
            double rel0 = j_num(e0, "rel"), m, before;
            MdJson *e;
            if (rel0 < parts[p].from || rel0 >= parts[p].from + parts[p].len) continue;
            if (!(e = md_json_copy(e0, NULL))) goto fail;
            if (nev >= cap) {
                FitEv *g = (FitEv *)realloc(ev, sizeof(FitEv) * (size_t)(cap = cap ? cap * 2 : 64));
                if (!g) { md_json_free(e); goto fail; }
                ev = g;
            }
            ev[nev].e = e; ev[nev].i = nev; ev[nev].rel = parts[p].to + (rel0 - parts[p].from); nev++;
            if (put_dbl(e, "rel", ev[nev - 1].rel)) goto fail;
            if (j_has(e, "d")) { double d = j_num(e, "d"), lim = newLen - ev[nev - 1].rel; if (put_dbl(e, "d", fmax(1, fmin(d, lim)))) goto fail; }
            if (j_drum(e) || !j_has(e, "m")) continue;
            m = j_num(e, "m") + shift_key;
            if (notes_on) {
                Chord ch;
                double pc = pc_of(m, key);
                int strict = o->notes == MD_FIT_STRICT;
                F->notes++;
                before = m;
                if (ref_chord_at(ref, R, ev[nev - 1].rel, &ch)) {
                    int strong = is_strong(e, strict), in_scale = has_pc(pcs, 7, pc), on_chord = has_pc(ch.tones, 3, pc), clash = 0, t;
                    if (!on_chord) for (t = 0; t < 3; t++) if (fmin(fmod(pc - ch.tones[t] + 12, 12), fmod(ch.tones[t] - pc + 12, 12)) == 1) clash = 1;
                    if (j_kind(e, "pc") || j_kind(e, "strum")) {
                        MdJson *ivs = obj_item(e, "ivs"), *iv;
                        if (strict || !on_chord || clash) m = nearest_in(m, &ch.root, 1, key);
                        if (md_json_truthy(ivs) && ivs->type == MDJ_ARR) for (iv = ivs->child; iv; iv = iv->next) {
                            double x = md_json_num(iv, 0), r = fmod(x, 12);
                            if (iv->type == MDJ_NUM && (r == 3 || r == 4) && set_dbl(iv, x - r + (ch.minor ? 3 : 4))) goto fail;
                        }
                    } else if (j_kind(e, "bass")) {
                        double rf[2]; rf[0] = ch.root; rf[1] = ch.fifth;
                        if (strong && (strict || !on_chord || clash)) m = nearest_in(m, rf, 2, key);
                        else if (!in_scale) m = nearest_in(m, pcs, 7, key);
                    } else if (strong && (strict || clash || !in_scale)) m = nearest_in(m, ch.tones, 3, key);
                    else if (!in_scale) m = nearest_in(m, pcs, 7, key);
                } else if (!has_pc(pcs, 7, pc)) m = nearest_in(m, pcs, 7, key);
                if (m != before) F->moved++;
            }
            if (o->oct) m += 12 * o->oct;
            if (put_dbl(e, "m", m)) goto fail;
        }
        qsort(ev, (size_t)nev, sizeof(FitEv), cmp_fitev);   /* out.sort by rel (stable) */
        if (!nev) continue;
        if (!(out = md_json_new(MDJ_ARR, lanes[i]))) goto fail;
        for (k = 0; k < nev; k++) { md_json_append(out, ev[k].e); ev[k].e = NULL; }
        md_json_append(layers, out);
        nev = 0;
    }
    /* smooth the loop's join: if the last melody note leaps far from the first, try it an octave closer */
    {
        MdJson *l, *e;
        for (l = obj_item(c, "layers")->child; l; l = l->next) {
            MdJson *a = NULL, *z = NULL;
            int n = 0;
            for (e = l->child; e; e = e->next) if (!j_drum(e) && j_has(e, "m") && !j_kind(e, "pad")) { if (!a) a = e; z = e; n++; }
            if (n < 3) continue;
            {
                double am = j_num(a, "m"), zm = j_num(z, "m"), alt;
                if (fabs(zm - am) > 9) { alt = zm + (zm > am ? -12 : 12); if (fabs(alt - am) < fabs(zm - am) && put_dbl(z, "m", alt)) goto fail; }
            }
        }
    }
    /* keep, bars, chords, key, scale, loop, saved, made, fitFrom, fitTo (Object.assign onto a copy of the original) */
    if (!(keep = obj_put(c, "keep", MDJ_OBJ))) goto fail;
    for (layers = obj_item(c, "layers"), layers = layers->child; layers; layers = layers->next) if (!obj_put(keep, layers->key, MDJ_TRUE)) goto fail;
    {
        int bars = (newLen + 15) / 16, b;
        const MdJson *rch = md_json_get(ref, "chords"), *sch = md_json_get(src, "chords");
        if (bars < 1) bars = 1;
        if (put_int(c, "bars", bars) || !(chords = obj_put(c, "chords", MDJ_ARR))) goto fail;
        for (b = 0; b < bars; b++) {
            const MdJson *x;
            MdJson *y;
            if (notes_on) x = chord_node(rch, (R->st0 + (b * 16) % R->len) / 16);
            else {
                int p = 0;
                for (k = 0; k < np; k++) if (b * 16 >= parts[k].to && b * 16 < parts[k].to + parts[k].len) { p = k; break; }
                x = chord_node(sch, (int)floor((parts[p].from + (b * 16 - parts[p].to)) / 16.0));
            }
            if (!(y = x ? md_json_copy(x, NULL) : md_json_new(MDJ_NULL, NULL))) goto fail;
            md_json_append(chords, y);
        }
    }
    {
        const MdJson *kx = md_json_get(notes_on ? ref : src, "key"), *sx = md_json_get(notes_on ? ref : src, "scale");
        if (kx ? put_copy(c, "key", kx) : (obj_del(c, "key"), 0)) goto fail;
        if (sx ? put_copy(c, "scale", sx) : (obj_del(c, "scale"), 0)) goto fail;
    }
    if (put_int(c, "loopStart", 0) || put_int(c, "loopLen", newLen) || !obj_put(c, "saved", MDJ_FALSE) || put_dbl(c, "made", made)) goto fail;
    if (put_copy(c, "fitFrom", md_json_get(src, "id")) || put_copy(c, "fitTo", md_json_get(ref, "id"))) goto fail;
    free(parts); free(ev);
    return c;
fail:
    for (k = 0; k < nev; k++) md_json_free(ev[k].e);
    free(parts); free(ev); md_json_free(c);
    return NULL;
}

/* Object.assign({}, p.fx) as the web app has it now, named key; NULL if the pad has none (or out of memory) */
static MdJson *pad_fx_obj(const MdSong *s, int i, const char *key)
{
    RecEntry rx;
    const PadDef *d = &s->pads[i];
    if (!d->has_fx) return NULL;
    memset(&rx, 0, sizeof rx);
    rx.has_fx = 1; rx.fx = d->fx; rx.fx_json = s->j_pad_fx[i];
    return fx_json(&rx, key);
}
/* { fx: p.fx || null, snd: p.snd || null } for pad i */
static MdJson *pad_sound_obj(const MdSong *s, int i)
{
    MdJson *o = md_json_new(MDJ_OBJ, NULL), *f;
    if (!o) return NULL;
    if (s->pads[i].has_fx) { if (!(f = pad_fx_obj(s, i, "fx"))) goto fail; md_json_append(o, f); }
    else if (!obj_put(o, "fx", MDJ_NULL)) goto fail;
    if (s->pads[i].has_snd && s->j_pad_snd[i] ? put_copy(o, "snd", s->j_pad_snd[i]) : !obj_put(o, "snd", MDJ_NULL)) goto fail;
    return o;
fail:
    md_json_free(o);
    return NULL;
}
/* the pad takes its fx and snd from own ({fx, snd}); own stays the caller's */
static void pad_use(MdSong *s, int i, const MdJson *own)
{
    PadDef *d = &s->pads[i];
    const MdJson *fx = md_json_get(own, "fx"), *snd = md_json_get(own, "snd");
    d->has_fx = md_json_is(fx, MDJ_OBJ);
    if (d->has_fx) load_fx(fx, &d->fx); else md_pad_fx_default(&d->fx);
    d->has_snd = md_json_is(snd, MDJ_OBJ);
    if (d->has_snd) load_snd(snd, &d->snd); else d->snd.kit = d->snd.pad = d->snd.bass = d->snd.mel = -1;
    s->j_pad_fx[i] = d->has_fx ? fx : NULL;
    s->j_pad_snd[i] = d->has_snd ? snd : NULL;
}
/* the pad's settings become own's for good (savePads writes them) */
static void pad_own_set(MdSong *s, int i, MdJson *own)
{
    pad_use(s, i, own);
    md_json_free(s->pad_own[i]);
    s->pad_own[i] = own;
    s->pad_fit_set[i] = 1; s->pad_fx_set[i] = 0;
}
static MdJson *default_fx(const char *key)   /* padFxDefault() */
{
    static const char *const v[10] = { "1", "0", "0", "0", "1", "0", "0", "0", "0", "0" };
    MdJson *o = md_json_new(MDJ_OBJ, key);
    int k;
    for (k = 0; o && k < 10; k++) if (put_num(o, fx_keys[k], v[k])) { md_json_free(o); return NULL; }
    return o;
}
static int assign_items(MdJson *to, const MdJson *from)   /* Object.assign(to, from) */
{
    const MdJson *c;
    for (c = md_json_is(from, MDJ_OBJ) ? from->child : NULL; c; c = c->next) if (c->key && put_copy(to, c->key, c)) return -1;
    return 0;
}

/* fitSound: the fitted pad's { fx, snd } */
static MdJson *fit_sound(const MdSong *s, const struct FitState *F)
{
    const MdJson *pfx = md_json_get(F->pv, "fx"), *psnd = md_json_get(F->pv, "snd");
    MdJson *own = md_json_new(MDJ_OBJ, NULL), *fx = NULL, *snd = NULL, *rf = NULL, *src = NULL, *ref = NULL;
    const PadDef *rp = &s->pads[F->ref];
    if (!own) return NULL;
    if (F->opt.tone) {
        static const char *const tk[5] = { "low", "mid", "high", "tone", "res" };
        const char *ln = F->orig.lane >= 0 ? md_layer_name((MdLayer)F->orig.lane) : NULL;
        double cap = ln && (!strcmp(ln, "bass") || !strcmp(ln, "drums")) ? 0.12 : 0.4;
        MdJson *rfx = pad_fx_obj(s, F->ref, NULL);
        int k;
        fx = default_fx("fx"); rf = default_fx(NULL);
        if (!fx || !rf || assign_items(fx, pfx) || assign_items(rf, rfx)) { md_json_free(rfx); goto fail; }
        md_json_free(rfx);
        for (k = 0; k < 5; k++) if (put_copy(fx, tk[k], md_json_get(rf, tk[k]))) goto fail;
        /* fitSpace: reverb and echo meet the other pad's halfway, capped (bass and drums stay nearly dry) */
        if (put_dbl(fx, "reverb", fmin(cap, (md_json_num(md_json_get(fx, "reverb"), 0) + md_json_num(md_json_get(rf, "reverb"), 0)) / 2)) ||
            put_dbl(fx, "delay", fmin(cap, (md_json_num(md_json_get(fx, "delay"), 0) + md_json_num(md_json_get(rf, "delay"), 0)) / 2))) goto fail;
    } else if (md_json_is(pfx, MDJ_OBJ) ? !(fx = md_json_copy(pfx, "fx")) : !(fx = md_json_new(MDJ_NULL, "fx"))) goto fail;
    md_json_append(own, fx); fx = NULL;
    if (md_json_is(psnd, MDJ_OBJ) && !(snd = md_json_copy(psnd, "snd"))) goto fail;
    if (F->opt.inst) {   /* sharedCats: the sounds both pads have; the other pad's instrument for each */
        const char *a[4], *b[4];
        int na, nb, i, j;
        if (!(src = clip_now(s, F->src)) || !(ref = clip_now(s, rp->clip))) goto fail;
        na = sound_cats(src, F->orig.lane, a); nb = sound_cats(ref, rp->lane, b);
        for (i = 0; i < na; i++) {
            const char *v;
            for (j = 0; j < nb && strcmp(a[i], b[j]); j++) {}
            if (j == nb || !(v = ref_inst(s->j_pad_snd[F->ref], ref, rp->lane, a[i]))) continue;
            if (!snd && !(snd = md_json_new(MDJ_OBJ, "snd"))) goto fail;
            if (put_str(snd, a[i], v)) goto fail;
        }
    }
    if (!snd && !(snd = md_json_new(MDJ_NULL, "snd"))) goto fail;
    md_json_append(own, snd);
    md_json_free(rf); md_json_free(src); md_json_free(ref);
    return own;
fail:
    md_json_free(own); md_json_free(fx); md_json_free(snd); md_json_free(rf); md_json_free(src); md_json_free(ref);
    return NULL;
}

/* the pad back as it was (the fitting's preview ends) */
static void fit_restore(MdSong *s, struct FitState *F)
{
    int i = F->pad;
    s->pads[i] = F->orig;
    s->j_pad_fx[i] = F->orig_fx; s->j_pad_snd[i] = F->orig_snd;
    s->pad_own[i] = F->orig_own; F->orig_own = NULL;
    s->pad_fx_set[i] = F->orig_fx_set; s->pad_fit_set[i] = F->orig_fit_set;
}
static void fit_drop(MdSong *s)   /* the pending catch goes (fitEnd without keeping) */
{
    if (s->xpend >= 0) {
        int ci = s->xclip[s->xpend];
        clip_free(&s->clips[ci]); memset(&s->clips[ci], 0, sizeof(Clip));
        md_json_free(s->xjson[s->xpend]);
        s->nx--; s->xpend = -1;   /* it is always the last one made */
        if (ci == s->nclips - 1) s->nclips--;
    }
}
static void fit_state_free(struct FitState *F)
{
    if (!F) return;
    md_json_free(F->pv); md_json_free(F->heard); md_json_free(F->orig_own);
    free(F);
}
static void fit_free(MdSong *s)
{
    if (!s->fit) return;
    fit_restore(s, s->fit);
    fit_drop(s);
    fit_state_free(s->fit); s->fit = NULL;
}

/* fitApply: build the fitted catch again, and the pad plays it (or its original) */
static int fit_apply(MdSong *s)
{
    struct FitState *F = s->fit;
    int refc = s->pads[F->ref].clip, ci;
    MdJson *src = clip_now(s, F->src), *ref = clip_now(s, refc), *j = NULL, *heard = NULL;
    char id[48], *name = NULL;
    const char *sn;
    Clip nc;
    memset(&nc, 0, sizeof nc);
    if (!src || !ref) goto fail;
    if (!(j = fit_build(src, &s->clips[F->src], F->orig.lane, ref, &s->clips[refc], &F->opt, floor(s->now_ms), F))) goto fail;
    if (s->xpend >= 0) snprintf(id, sizeof id, "%s", s->clips[s->xclip[s->xpend]].id);
    else new_id(s, "fit", id);
    sn = md_json_str(md_json_get(src, "name"));
    if (!(name = (char *)malloc(strlen(sn ? sn : "undefined") + 16))) goto fail;
    sprintf(name, "%s (fitting\xE2\x80\xA6)", sn ? sn : "undefined");
    if (put_str(j, "id", id) || put_str(j, "name", name)) goto fail;
    if (load_clip(j, &nc) || !(heard = fit_sound(s, F))) goto fail;
    if (s->xpend >= 0) {
        ci = s->xclip[s->xpend];
        clip_free(&s->clips[ci]); s->clips[ci] = nc;
        md_json_free(s->xjson[s->xpend]); s->xjson[s->xpend] = j;
    } else {
        if ((ci = x_add(s, j, &nc)) < 0) goto fail;
        s->xpend = s->nx - 1;
    }
    md_json_free(F->heard); F->heard = heard;
    if (F->hearing) { s->pads[F->pad].clip = ci; pad_use(s, F->pad, heard); }
    else { struct FitState t = *F; s->pads[F->pad] = t.orig; s->j_pad_fx[F->pad] = t.orig_fx; s->j_pad_snd[F->pad] = t.orig_snd; }
    free(name); md_json_free(src); md_json_free(ref);
    return 0;
fail:
    clip_free(&nc);
    free(name); md_json_free(src); md_json_free(ref); md_json_free(j); md_json_free(heard);
    return -1;
}

int md_song_fit(MdSong *s, int pad, int ref)
{
    struct FitState *F;
    int N, L;
    if (pad < 0 || pad >= NPAD || ref < 0 || ref >= NPAD || pad == ref || s->pads[ref].clip < 0) return -1;
    if (s->fit && s->fit->pad != pad) md_song_fit_end(s, NULL, 0, 0);
    if (!s->fit) {   /* fitStartPreview */
        if (s->pads[pad].clip < 0 || !(F = (struct FitState *)calloc(1, sizeof *F))) return -1;
        F->pad = pad; F->src = s->pads[pad].clip; F->orig = s->pads[pad];
        if (!(F->pv = pad_sound_obj(s, pad))) { free(F); return -1; }
        F->orig_own = s->pad_own[pad]; s->pad_own[pad] = NULL;
        F->orig_fx = s->j_pad_fx[pad]; F->orig_snd = s->j_pad_snd[pad];
        F->orig_fx_set = s->pad_fx_set[pad]; F->orig_fit_set = s->pad_fit_set[pad];
        s->pad_fx_set[pad] = s->pad_fit_set[pad] = 0;
        s->fit = F;
    }
    F = s->fit;
    F->ref = ref;
    N = s->clips[F->src].len; L = s->clips[s->pads[ref].clip].len;   /* defaultFitOpt */
    memset(&F->opt, 0, sizeof F->opt);
    F->opt.len = N > L ? MD_FIT_FOLD : N < L && L % N ? MD_FIT_REPEAT : MD_FIT_LEAVE;
    F->opt.notes = MD_FIT_GENTLE; F->opt.tone = 1;
    F->hearing = 1;
    if (fit_apply(s)) { if (s->xpend < 0) fit_free(s); return -1; }
    return 0;
}

int md_song_fit_set(MdSong *s, const MdFitOpt *o, int hearing)
{
    MdFitOpt keep;
    if (!s->fit || !o) return -1;
    keep = s->fit->opt;
    s->fit->opt = *o;
    if (s->fit->opt.oct < -2) s->fit->opt.oct = -2;
    if (s->fit->opt.oct > 2) s->fit->opt.oct = 2;
    s->fit->hearing = !!hearing;
    if (fit_apply(s)) { s->fit->opt = keep; return -1; }
    return 0;
}

int md_song_fit_end(MdSong *s, MdPlayer *p, int keep, int free_pad)
{
    struct FitState *F = s->fit;
    MdJson *snd = NULL, *j;
    int i, ci, at = -1;
    if (!F) return -1;
    i = F->pad;
    if (keep && s->xpend >= 0 && (snd = fit_sound(s, F)) != NULL) {
        Clip *c;
        char *name;
        const char *sn = s->clips[F->src].name;
        MdJson *orig;
        ci = s->xclip[s->xpend]; j = s->xjson[s->xpend]; c = &s->clips[ci];
        if (!(name = (char *)malloc(strlen(sn) + 32)) || !(orig = md_json_copy(F->pv, "fitOrig"))) { free(name); md_json_free(snd); goto cancel; }
        sprintf(name, "%s (fits pad %d)", sn, F->ref + 1);
        if (put_str(j, "name", name) || !obj_put(j, "saved", MDJ_TRUE)) { free(name); md_json_free(orig); md_json_free(snd); goto cancel; }
        obj_set_node(j, orig);
        free(c->name); c->name = name;
        fit_restore(s, F);
        s->clips[F->src].saved_set = 1;   /* if (!src.saved) src.saved = true */
        if (free_pad) {
            int k;
            for (k = 0; k < NPAD && (k == i || s->pads[k].clip >= 0); k++) {}
            if (k < NPAD) {
                s->pads[k].clip = ci; s->pads[k].lane = F->orig.lane;
                pad_own_set(s, k, snd);
                if (p) { p->pads[k].playing = 0; p->pads[k].queued = 0; }
                at = k;
            }
        }
        if (at < 0) { s->pads[i].clip = ci; pad_own_set(s, i, snd); at = i; }   /* the pad keeps playing if it was */
        s->xpend = -1;
        s->changes++;
        fit_state_free(F); s->fit = NULL;
        return at;
    }
cancel:
    fit_free(s);
    return -1;
}

int md_song_fit_info(const MdSong *s, MdFitInfo *o)
{
    const struct FitState *F = s->fit;
    MdJson *src, *ref;
    const char *ls[NLANE], *sc;
    int n, k, st;
    memset(o, 0, sizeof *o);
    o->pad = o->ref = -1;
    if (!F) return 0;
    o->on = 1; o->pad = F->pad; o->ref = F->ref; o->opt = F->opt; o->hearing = F->hearing; o->src = clip_cat(s, F->src);
    o->src_len = s->clips[F->src].len; o->ref_len = s->clips[s->pads[F->ref].clip].len;
    o->notes = F->notes; o->moved = F->moved; o->npicks = F->npicks;
    memcpy(o->picks, F->picks, sizeof o->picks);
    src = clip_now(s, F->src); ref = clip_now(s, s->pads[F->ref].clip);
    n = pad_lanes(src, F->orig.lane, ls);
    for (k = 0; k < n; k++) if (strcmp(ls[k], "drums")) o->melodic = 1;
    o->ref_key = (int)j_num(ref, "key");
    sc = md_json_str(md_json_get(ref, "scale"));
    k = sc ? find_name(MODE_KEYS, 6, sc) : -1;
    snprintf(o->ref_scale, sizeof o->ref_scale, "%s", k >= 0 ? MODE_SAY[k] : sc ? sc : "undefined");
    {
        const Clip *R = &s->clips[s->pads[F->ref].clip];
        size_t len = 0;
        for (st = R->st0; st < R->st0 + R->len && len + 8 < sizeof o->ref_chords; st += 16) {
            const char *c = md_json_str(md_json_at(md_json_get(ref, "chords"), (size_t)(st / 16)));
            len += (size_t)snprintf(o->ref_chords + len, sizeof o->ref_chords - len, "%s%s", len ? " " : "", c ? c : "?");
        }
    }
    {
        const char *a[4], *b[4];
        int na = sound_cats(src, F->orig.lane, a), nb = sound_cats(ref, s->pads[F->ref].lane, b), i, j;
        size_t len = 0;
        for (i = 0; i < na; i++) {
            const char *v;
            for (j = 0; j < nb && strcmp(a[i], b[j]); j++) {}
            if (j == nb || !(v = ref_inst(s->j_pad_snd[F->ref], ref, s->pads[F->ref].lane, a[i]))) continue;
            if (len + strlen(v) + 3 < sizeof o->insts) len += (size_t)snprintf(o->insts + len, sizeof o->insts - len, "%s%s", len ? ", " : "", v);
        }
    }
    md_json_free(src); md_json_free(ref);
    return 1;
}

int md_song_fitted_from(const MdSong *s, int pad)
{
    char buf[32];
    int c;
    if (pad < 0 || pad >= NPAD || s->pads[pad].clip < 0 || (s->fit && s->fit->pad == pad)) return -1;
    c = catch_by_id(s, json_id(md_json_get(clip_json(s, s->pads[pad].clip), "fitFrom"), buf, sizeof buf));
    return c >= 0 && s->clips[c].gone ? -1 : clip_cat(s, c);   /* deleted on the handheld: no original to put back */
}

int md_song_put_original_back(MdSong *s, int pad)
{
    const MdJson *c, *fo;
    MdJson *own;
    int o = cat_clip(s, md_song_fitted_from(s, pad));
    if (o < 0) return -1;
    c = clip_json(s, s->pads[pad].clip);
    fo = md_json_get(c, "fitOrig");
    if (md_json_truthy(fo)) {   /* fx: c.fitOrig ? c.fitOrig.fx : P.fx (and snd) */
        const MdJson *f = md_json_get(fo, "fx"), *n = md_json_get(fo, "snd");
        MdJson *x;
        if (!(own = md_json_new(MDJ_OBJ, NULL))) return -1;
        if (!(x = f ? md_json_copy(f, "fx") : md_json_new(MDJ_NULL, "fx"))) { md_json_free(own); return -1; }
        md_json_append(own, x);
        if (!(x = n ? md_json_copy(n, "snd") : md_json_new(MDJ_NULL, "snd"))) { md_json_free(own); return -1; }
        md_json_append(own, x);
    } else if (!(own = pad_sound_obj(s, pad))) return -1;
    s->pads[pad].clip = o;
    pad_own_set(s, pad, own);
    s->changes++;
    return 0;
}

/* ================================================================ editing a catch's notes (Compose's "Edit notes") */

static int drum_of(const MdJson *e)
{
    const char *k = md_json_str(md_json_get(e, "kind"));
    if (!k) return MD_DRUM_OTHER;
    if (!strcmp(k, "kick")) return MD_DRUM_KICK;
    if (!strcmp(k, "snare")) return MD_DRUM_SNARE;
    if (!strcmp(k, "hat")) return md_json_truthy(md_json_get(e, "open")) ? MD_DRUM_OPEN : MD_DRUM_HAT;
    if (!strcmp(k, "tom")) return MD_DRUM_TOM;
    if (!strcmp(k, "crash")) return MD_DRUM_CRASH;
    return MD_DRUM_OTHER;
}
static int note_len(const MdJson *e) { int d = (int)ceil(md_json_num(md_json_get(e, "d"), 1) - 1e-9); return d < 1 ? 1 : d; }
static int note_m(const MdJson *e) { return (int)floor(md_json_num(md_json_get(e, "m"), 0) + 0.5); }

/* every note of the catch, in the order md_song_catch_notes numbers them (the lanes as load_clip takes them) */
static int each_note(const MdJson *c, const MdJson **out, int *lanes, int max)
{
    const MdJson *layers = md_json_get(c, "layers"), *l, *x;
    int n = 0, seen = 0;
    for (l = layers && layers->type == MDJ_OBJ ? layers->child : NULL; l; l = l->next) {
        int lane = lane_index(l->key);
        if (lane < 0 || l->type != MDJ_ARR || (seen >> lane & 1)) continue;
        seen |= 1 << lane;
        for (x = l->child; x; x = x->next) { if (n < max) { out[n] = x; lanes[n] = lane; } n++; }
    }
    return n;
}

int md_song_catch_notes(const MdSong *s, int ci, MdNote *out, int max, MdCatchShape *shape)
{
    int c = cat_clip(s, ci), n, i, k;
    const MdJson *j, **ev;
    int *ln;
    if (c < 0 || !(j = clip_json(s, c))) return -1;
    n = each_note(j, NULL, NULL, 0);
    ev = (const MdJson **)malloc(sizeof *ev * (size_t)(n ? n : 1)); ln = (int *)malloc(sizeof *ln * (size_t)(n ? n : 1));
    if (!ev || !ln) { free(ev); free(ln); return -1; }
    each_note(j, ev, ln, n);
    for (i = 0; i < n && i < max; i++) {
        MdNote *o = &out[i];
        o->lane = ln[i]; o->src = i;
        o->rel = (int)floor(md_json_num(md_json_get(ev[i], "rel"), 0) + 0.5);
        o->d = note_len(ev[i]);
        o->drum = ln[i] == MD_LAY_DRUMS ? drum_of(ev[i]) : -1;
        o->m = o->drum < 0 || o->drum == MD_DRUM_TOM ? note_m(ev[i]) : 0;
    }
    free(ev); free(ln);
    if (shape) {
        const Clip *k2 = &s->clips[c];
        const MdJson *ch = md_json_get(j, "chords"), *x;
        memset(shape, 0, sizeof *shape);
        shape->bars = k2->bars; shape->key = k2->key; shape->loop_start = k2->st0; shape->loop_len = k2->len; shape->keep = k2->keep;
        for (x = ch && ch->type == MDJ_ARR ? ch->child : NULL, k = 0; x && k < 16; x = x->next, k++) {
            const char *t = md_json_str(x);
            snprintf(shape->chords[k], sizeof shape->chords[k], "%s", t ? t : "");
        }
        shape->nchords = k;
    }
    return n;
}

/* a new note for a lane: the phone's TEMPLATE, then what the lane's first note has (its sound), then the note */
static MdJson *new_note(const MdJson *first, int lane, const MdNote *x)
{
    static const char *const DK[] = { "kick", "snare", "hat", "hat", "tom", "crash", "hat" };
    MdJson *e;
    int ok = 1;
    if (lane != MD_LAY_DRUMS && first) {
        const MdJson *f;
        if (!(e = md_json_new(MDJ_OBJ, NULL))) return NULL;
        for (f = first->child; f; f = f->next) {   /* ({ rel, m, d, v, ...o }) => o */
            MdJson *cp;
            if (!f->key || !strcmp(f->key, "rel") || !strcmp(f->key, "m") || !strcmp(f->key, "d") || !strcmp(f->key, "v")) continue;
            if (!(cp = md_json_copy(f, f->key))) { md_json_free(e); return NULL; }
            md_json_append(e, cp);
        }
    } else {
        if (!(e = md_json_new(MDJ_OBJ, NULL))) return NULL;
        if (lane == MD_LAY_DRUMS) {
            const MdJson *kit = first ? md_json_get(first, "kit") : NULL;
            ok = !put_str(e, "kind", DK[x->drum < 0 ? 0 : x->drum]);
            if (ok && kit) ok = !put_copy(e, "kit", kit);
        } else {
            static const char *const TK[8] = { "", "bass", "pad", "arp", "pc", "mel", "mel", "pluck" };
            ok = !put_str(e, "kind", TK[lane]);
            if (ok && lane == MD_LAY_GUITAR) ok = !!obj_put(e, "mute", MDJ_FALSE);
            if (ok && (lane == MD_LAY_LEAD || lane == MD_LAY_RISE)) ok = !put_str(e, "inst", "synth");
        }
    }
    ok = ok && !put_str(e, "lane", md_layer_name((MdLayer)lane)) && !put_int(e, "rel", x->rel) && !put_int(e, "d", x->d) && !put_dbl(e, "v", 0.9);
    if (lane == MD_LAY_DRUMS) {
        ok = ok && !put_int(e, "m", x->drum == MD_DRUM_TOM ? x->m : 0) && !put_str(e, "kind", DK[x->drum < 0 ? 0 : x->drum]);
        if (ok && x->drum == MD_DRUM_OPEN) ok = !!obj_put(e, "open", MDJ_TRUE);
        else if (ok && x->drum == MD_DRUM_HAT) ok = !!obj_put(e, "open", MDJ_FALSE);
    } else ok = ok && !put_int(e, "m", x->m);
    if (!ok) { md_json_free(e); return NULL; }
    return e;
}
static int cmp_note_rel(const void *a, const void *b)
{
    const MdNote *x = *(const MdNote *const *)a, *y = *(const MdNote *const *)b;
    return x->rel != y->rel ? x->rel - y->rel : (x < y ? -1 : x > y);
}
/* the catch as edited: a copy of it with its layers written from the notes (each note it had keeps everything about
   it but what changed), and the loop */
static MdJson *edited_json(const MdSong *s, int clip, const MdNote *notes, int n, int ls, int ll)
{
    const MdJson *src = clip_json(s, clip), *layers0 = md_json_get(src, "layers"), **ev = NULL, *keep0 = md_json_get(src, "keep");
    MdJson *j = NULL, *layers, *keep;
    const MdNote **srt = NULL;
    int nev, *ln = NULL, i, k, order[NLANE], nord = 0, total, had = 0, hadn = 0;
    const MdJson *l;
    if (!src || !(j = md_json_copy(src, NULL))) return NULL;
    nev = each_note(src, NULL, NULL, 0);
    ev = (const MdJson **)malloc(sizeof *ev * (size_t)(nev + 1)); ln = (int *)malloc(sizeof *ln * (size_t)(nev + 1));
    srt = (const MdNote **)malloc(sizeof *srt * (size_t)(n + 1));
    if (!ev || !ln || !srt) goto fail;
    each_note(src, ev, ln, nev);
    for (i = 0; i < nev; i++) hadn |= 1 << ln[i];
    for (l = layers0 && layers0->type == MDJ_OBJ ? layers0->child : NULL; l; l = l->next) {   /* the lanes in the catch's order */
        int lane = lane_index(l->key);
        if (lane < 0 || l->type != MDJ_ARR || (had >> lane & 1)) continue;
        had |= 1 << lane; order[nord++] = lane;
    }
    for (k = 0; k < NLANE; k++) if (!(had >> k & 1)) for (i = 0; i < n; i++) if (notes[i].lane == k) { order[nord++] = k; break; }
    if (!(layers = obj_put(j, "layers", MDJ_OBJ))) goto fail;   /* (in its place, emptied) */
    for (k = 0; k < nord; k++) {
        int lane = order[k], m = 0;
        const MdJson *first = NULL;
        MdJson *arr;
        for (i = 0; i < nev; i++) if (ln[i] == lane) { first = ev[i]; break; }
        for (i = 0; i < n; i++) if (notes[i].lane == lane) srt[m++] = &notes[i];
        if (!m && !(had >> lane & 1)) continue;
        qsort(srt, (size_t)m, sizeof *srt, cmp_note_rel);
        if (!(arr = md_json_new(MDJ_ARR, md_layer_name((MdLayer)lane)))) goto fail;
        md_json_append(layers, arr);
        for (i = 0; i < m; i++) {
            const MdNote *x = srt[i];
            MdJson *e;
            if (x->src >= 0 && x->src < nev && ln[x->src] == lane) {
                const MdJson *o = ev[x->src];
                int same_drum = lane != MD_LAY_DRUMS || drum_of(o) == x->drum;
                if (same_drum) {
                    if (!(e = md_json_copy(o, NULL))) goto fail;
                    if ((int)floor(md_json_num(md_json_get(o, "rel"), 0) + 0.5) != x->rel && put_int(e, "rel", x->rel)) { md_json_free(e); goto fail; }
                    if (note_len(o) != x->d && put_int(e, "d", x->d)) { md_json_free(e); goto fail; }
                    if ((lane != MD_LAY_DRUMS || x->drum == MD_DRUM_TOM) && note_m(o) != x->m && put_int(e, "m", x->m)) { md_json_free(e); goto fail; }
                } else if (!(e = new_note(o, lane, x))) goto fail;
            } else if (!(e = new_note(first, lane, x))) goto fail;
            md_json_append(arr, e);
        }
        /* a lane that had no notes before is kept once it has some, so it's heard */
        if (m && !(hadn >> lane & 1)) {
            if (!(keep = obj_item(j, "keep")) || keep->type != MDJ_OBJ) keep = obj_put(j, "keep", MDJ_OBJ);
            if (!keep || !obj_put(keep, md_layer_name((MdLayer)lane), MDJ_TRUE)) goto fail;
        }
    }
    (void)keep0;
    total = s->clips[clip].bars * 16;
    if (ll < 4) ll = 4;
    if (ll > total) ll = total;
    if (ls < 0) ls = 0;
    if (ls > total - ll) ls = total - ll;
    if (put_int(j, "loopStart", ls) || put_int(j, "loopLen", ll)) goto fail;
    free(ev); free(ln); free(srt);
    return j;
fail:
    free(ev); free(ln); free(srt); md_json_free(j);
    return NULL;
}

int md_song_note_json(const MdSong *s, int ci, const MdNote *x, int shift, char *out, size_t n)
{
    int c = cat_clip(s, ci), nev, i;
    const MdJson *j, **ev, *first = NULL;
    int *ln;
    MdJson *e;
    MdNote y = *x;
    char *t;
    size_t len;
    if (c < 0 || !(j = clip_json(s, c)) || !out || n < 2) return -1;
    nev = each_note(j, NULL, NULL, 0);
    ev = (const MdJson **)malloc(sizeof *ev * (size_t)(nev + 1)); ln = (int *)malloc(sizeof *ln * (size_t)(nev + 1));
    if (!ev || !ln) { free(ev); free(ln); return -1; }
    each_note(j, ev, ln, nev);
    for (i = 0; i < nev; i++) if (ln[i] == x->lane) { first = ev[i]; break; }
    if (x->lane != MD_LAY_DRUMS) y.m += shift;
    y.rel = 0;
    e = new_note(first, x->lane, &y);
    free(ev); free(ln);
    if (!e) return -1;
    t = md_json_write(e, &len);
    md_json_free(e);
    if (!t) return -1;
    if (len >= n) { free(t); return -1; }
    memcpy(out, t, len + 1);
    free(t);
    return 0;
}

int md_song_notes_scratch(MdSong *s, int ci, const MdNote *notes, int n, int loop_start, int loop_len)
{
    int c = cat_clip(s, ci), r;
    MdJson *j;
    char *t;
    size_t len;
    if (c < 0 || !(j = edited_json(s, c, notes, n, loop_start, loop_len))) return -1;
    t = md_json_write(j, &len);
    md_json_free(j);
    if (!t) return -1;
    r = md_song_scratch(s, t, len);
    free(t);
    return r;
}

int md_song_set_catch_notes(MdSong *s, int ci, const MdNote *notes, int n, int loop_start, int loop_len)
{
    static const char *const KEYS[3] = { "layers", "loopStart", "loopLen" };
    int c = cat_clip(s, ci), i;
    unsigned keep;
    MdJson *src, *j, *kp;
    const MdJson *l;
    Clip nk, *old;
    if (c < 0 || s->fit || !(src = clip_json(s, c))) return -1;
    if (!(j = edited_json(s, c, notes, n, loop_start, loop_len))) return -1;
    old = &s->clips[c];
    keep = old->keep;   /* the layers kept as they are now, and a layer that had no notes is kept once it has some */
    for (i = 0; i < n; i++) if (notes[i].lane >= 0 && notes[i].lane < NLANE && !old->lane[notes[i].lane].n) keep |= 1u << notes[i].lane;
    for (i = 0; i < 3; i++) {   /* into the catch's own object, in place (its id, name, sounds and effects as they were) */
        const MdJson *v = md_json_get(j, KEYS[i]);
        if (v && put_copy(src, KEYS[i], v)) { md_json_free(j); return -1; }
    }
    md_json_free(j);
    if (!(kp = obj_item(src, "keep")) || kp->type != MDJ_OBJ) { if (!(kp = obj_put(src, "keep", MDJ_OBJ))) return -1; }
    for (l = md_json_get(src, "layers") ? md_json_get(src, "layers")->child : NULL; l; l = l->next) {
        int lane = lane_index(l->key);
        if (lane < 0 || l->type != MDJ_ARR) continue;
        if (md_json_truthy(md_json_get(kp, l->key)) != !!(keep >> lane & 1) && !obj_put(kp, l->key, keep >> lane & 1 ? MDJ_TRUE : MDJ_FALSE)) return -1;
    }
    if (load_clip(src, &nk)) return -1;
    /* what the handheld changed and hasn't saved yet stays changed */
    nk.stars = old->stars; nk.stars_set = old->stars_set; nk.saved_set = old->saved_set; nk.keep_set = old->keep_set;
    nk.gone = old->gone; nk.gone_set = old->gone_set; nk.off = old->off; nk.off_set = old->off_set;
    memcpy(nk.fxc, old->fxc, sizeof nk.fxc); nk.fxc_on = old->fxc_on; nk.fxc_set = old->fxc_set;
    nk.notes_set = 1;
    clip_free(old);
    *old = nk;
    s->changes++;
    return 0;
}

int md_song_pad_overwrite(MdSong *s, MdPlayer *p, int pad, int ci, const MdNote *notes, int n, int loop_start, int loop_len)
{
    int c = cat_clip(s, ci), nc;
    const MdJson *src;
    MdJson *j = NULL, *own = NULL;
    Clip k;
    char id[48], buf[32];
    memset(&k, 0, sizeof k);
    if (c < 0 || pad < 0 || pad >= NPAD || s->fit || !(src = clip_json(s, c))) return -1;
    if (!(j = edited_json(s, c, notes, n, loop_start, loop_len))) return -1;
    new_id(s, "", id);
    if (put_str(j, "id", id) || !obj_put(j, "saved", MDJ_TRUE) || put_dbl(j, "made", floor(s->now_ms)) || !obj_put(j, "edited", MDJ_TRUE)) goto fail;
    {   /* "<name> (edited)" (not twice) */
        const char *nm = md_json_str(md_json_get(src, "name"));
        char name[200];
        size_t L;
        if (!nm) nm = "";
        L = strlen(nm);
        if (L >= 9 && !strcmp(nm + L - 9, " (edited)")) snprintf(name, sizeof name, "%.190s", nm);
        else snprintf(name, sizeof name, "%s (edited)", nm);
        if (put_str(j, "name", name)) goto fail;
    }
    /* where "Put the original back" goes: the catch it came from, with the pad's settings as they are now; an edited
       catch edited again keeps pointing at the first */
    if (!(md_json_truthy(md_json_get(src, "edited")) && md_json_get(src, "fitFrom"))) {
        MdJson *fo = pad_sound_obj(s, pad);
        if (!fo) goto fail;
        if (put_str(j, "fitFrom", json_id(md_json_get(src, "id"), buf, sizeof buf))) { md_json_free(fo); goto fail; }
        if (put_copy(j, "fitOrig", fo)) { md_json_free(fo); goto fail; }
        md_json_free(fo);
    }
    if (load_clip(j, &k)) goto fail;
    if ((nc = x_add(s, j, &k)) < 0) goto fail;
    j = NULL;
    if (!(own = pad_sound_obj(s, pad))) return -1;   /* (the catch is on the shelf by now) */
    s->pads[pad].clip = nc;
    pad_own_set(s, pad, own);
    s->changes++;
    (void)p;   /* a playing pad plays on, from the new catch */
    return clip_cat(s, nc);
fail:
    clip_free(&k); md_json_free(j);
    return -1;
}

/* ================================================================ composing on the handheld */

static int load_obj(const char *json, size_t len, MdJson **j, Clip *c)
{
    memset(c, 0, sizeof *c);
    if (!(*j = md_json_parse_ex(json, len, 1, NULL, 0)) || (*j)->type != MDJ_OBJ) { md_json_free(*j); *j = NULL; return -1; }
    if (!md_json_get(*j, "id") && put_str(*j, "id", "scratch")) goto fail;
    if (load_clip(*j, c)) goto fail;
    return 0;
fail:
    clip_free(c); md_json_free(*j); *j = NULL;
    return -1;
}

int md_song_scratch(MdSong *s, const char *json, size_t len)
{
    MdJson *j;
    Clip c;
    if (load_obj(json, len, &j, &c)) return -1;
    md_json_free(j);
    if (s->scratch < 0) {
        if (clips_room(s)) { clip_free(&c); return -1; }
        s->scratch = s->nclips++;
    } else clip_free(&s->clips[s->scratch]);
    s->clips[s->scratch] = c;
    return 0;
}

void md_song_scratch_drop(MdSong *s)
{
    if (s->scratch < 0) return;
    clip_free(&s->clips[s->scratch]); memset(&s->clips[s->scratch], 0, sizeof(Clip));
    if (s->scratch == s->nclips - 1) s->nclips--;
    s->scratch = -1;
}

int md_song_add_catch(MdSong *s, MdPlayer *p, const char *json, size_t len, int *pad) { return add_catch(s, p, json, len, pad, 1); }
static int add_catch(MdSong *s, MdPlayer *p, const char *json, size_t len, int *pad, int to_pad)
{
    MdJson *j = NULL, *own = NULL;
    Clip c;
    char id[48];
    int ci, k;
    if (pad) *pad = -1;
    if (s->fit) return -1;   /* (a fitting's pending catch is the last one made) */
    memset(&c, 0, sizeof c);
    if (!(j = md_json_parse_ex(json, len, 1, NULL, 0)) || j->type != MDJ_OBJ) goto fail;
    new_id(s, "", id);   /* Date.now() + '' + a random number to 1000 */
    if (put_str(j, "id", id) || !obj_put(j, "saved", MDJ_TRUE) || put_dbl(j, "made", floor(s->now_ms))) goto fail;
    if (load_clip(j, &c)) goto fail;
    if ((ci = x_add(s, j, &c)) < 0) goto fail;
    j = NULL;
    s->changes++;
    /* Object.assign(PADS[free], { clipId, lane: null, playing: false, queued: null, fx: null, snd: null }) */
    for (k = 0; to_pad && k < NPAD && s->pads[k].clip >= 0; k++) {}
    if (to_pad && k < NPAD && (own = md_json_new(MDJ_OBJ, NULL)) && obj_put(own, "fx", MDJ_NULL) && obj_put(own, "snd", MDJ_NULL)) {
        s->pads[k].clip = ci; s->pads[k].lane = -1;
        pad_own_set(s, k, own);
        if (p) { p->pads[k].playing = 0; p->pads[k].queued = 0; }
        if (pad) *pad = k;
    } else md_json_free(own);
    return clip_cat(s, ci);
fail:
    clip_free(&c); md_json_free(j);
    return -1;
}

int md_song_pad_chord(const MdSong *s, int pad, int bar, char *out, size_t n)
{
    const Clip *c;
    const char *lab;
    Chord ch;
    int root;
    if (pad < 0 || pad >= NPAD || s->pads[pad].clip < 0 || bar < 0) return 0;
    c = &s->clips[s->pads[pad].clip];
    lab = chord_label(md_json_get(clip_json(s, s->pads[pad].clip), "chords"), (c->st0 + (bar * 16) % c->len) / 16);
    if (!chord_info(lab, 0, &ch)) return 0;
    root = ((int)ch.root + s->key - c->key) % 12;
    if (root < 0) root += 12;
    snprintf(out, n, "%s%s", NOTE_NAMES[root], ch.minor ? "m" : "");
    return 1;
}

void md_player_play_now(MdPlayer *p, const char *json, size_t len) { md_player_play_at(p, json, len, md_time(p->e) + 0.005); }
void md_player_play_at(MdPlayer *p, const char *json, size_t len, double t)
{
    MdJson *j = md_json_parse(json, len, NULL, 0);
    Ev e;
    int lane;
    if (!j) return;
    lane = lane_index(md_json_str(md_json_get(j, "lane")));
    load_event(j, lane < 0 ? MD_LAY_LEAD : lane, &e);
    md_json_free(j);
    md_route_band(p->e);
    play_event(p, &e, t, 0, NULL, -1);
}
MdEngine *md_player_engine(MdPlayer *p) { return p->e; }

/* ================================================================ the handheld's effects (milestone FX of Lite)

   Each part of a catch can have a chain of effects (c.hhFx, which the phone leaves alone and plays without). Its notes
   go through a channel strip with the chain (md_note_chain), its pitch shifter moves them, and its harmoniser adds a
   note in the song's key and scale for each. All of it only once md_fx_reserve has been called on the engine. */

static int fx_step(float v, int n) { int k = (int)(v * (n - 1) + 0.5f); return k < 0 ? 0 : k >= n ? n - 1 : k; }

/* m moved by steps of the song's scale (a note outside the scale keeps its distance from the one below it) */
static int harm_note(int m, int key, int mode, int steps)
{
    const int *pcs = MODE_PCS[mode];
    int rel = ((m - key) % 12 + 12) % 12, oct = (m - key - rel) / 12, best = 0, k, d, o2;
    for (k = 0; k < 7; k++) if (pcs[k] <= rel) best = k;
    d = best + steps;
    o2 = d >= 0 ? d / 7 : -((-d + 6) / 7);
    d -= 7 * o2;
    return key + 12 * (oct + o2) + pcs[d] + (rel - pcs[best]);
}

static void play_fx(MdPlayer *p, const Clip *c, int lane, const Ev *e, double t, int shift, const Snd *ov)
{
    static const int IV[7][2] = { { 2, 99 }, { 4, 99 }, { 7, 99 }, { 2, 4 }, { 5, 99 }, { -2, 99 }, { -7, 99 } };
    const MdFxChain *ch;
    int k, semis = 0, mode;
    float cents = 0;
    if (!md_fx_ready(p->e)) { play_event(p, e, t, shift, ov, -1); return; }
    if (!(c->fxc_on >> lane & 1)) { md_note_chain(p->e, NULL); play_event(p, e, t, shift, ov, -1); return; }
    ch = &c->fxc[lane];
    md_note_chain(p->e, ch);
    if (lane == MD_LAY_DRUMS || IS_DRUM(e->kind)) { play_event(p, e, t, shift, ov, -1); return; }
    for (k = 0; k < ch->n; k++) if (ch->slot[k].type == MD_FX_PITCH) {
        semis += fx_step(ch->slot[k].p[0], 25) - 12 + 12 * (fx_step(ch->slot[k].p[1], 5) - 2);
        cents += (ch->slot[k].p[2] - 0.5f) * 100.0f;
    }
    md_note_tune(p->e, cents);
    play_event(p, e, t, shift + semis, ov, -1);
    mode = mode_of(p->s->scale);
    for (k = 0; k < ch->n; k++) if (ch->slot[k].type == MD_FX_HARMONY && ch->slot[k].p[1] > 0.01f) {
        const int *iv = IV[fx_step(ch->slot[k].p[0], 7)];
        int q, m0 = e->m + shift + semis;
        for (q = 0; q < 2 && iv[q] != 99; q++) {
            Ev h = *e;
            h.v = e->v * ch->slot[k].p[1];
            h.m = (int16_t)(harm_note(m0, p->s->key, mode, iv[q]) - shift - semis);
            play_event(p, &h, t + ch->slot[k].p[2] * 0.04, shift + semis, ov, -1);
        }
    }
    md_note_tune(p->e, 0);
}

int md_song_catch_fx(const MdSong *s, int ci, int lane, MdFxChain *out)
{
    int c = ci == MD_SCRATCH ? s->scratch : cat_clip(s, ci);
    md_fx_chain_init(out);
    if (c < 0 || lane < 0 || lane >= NLANE || !(s->clips[c].fxc_on >> lane & 1)) return 0;
    *out = s->clips[c].fxc[lane];
    return 1;
}

static MdJson *num_item(float v)
{
    MdJson *x = md_json_new(MDJ_NUM, NULL);
    char t[32];
    size_t n;
    if (!x) return NULL;
    md_json_float_text(roundf(v * 1000.0f) / 1000.0f, t);
    n = strlen(t);
    if (!(x->str = (char *)malloc(n + 1))) { md_json_free(x); return NULL; }
    memcpy(x->str, t, n + 1); x->len = n; x->num = strtod(t, NULL);
    return x;
}

static int write_hhfx(MdJson *j, const Clip *c)
{
    MdJson **at, *h;
    int lane, k, q;
    for (at = &j->child; *at; at = &(*at)->next)
        if ((*at)->key && !strcmp((*at)->key, "hhFx")) { MdJson *x = *at; *at = x->next; x->next = NULL; md_json_free(x); j->len--; break; }
    if (!c->fxc_on) return 0;
    if (!(h = obj_put(j, "hhFx", MDJ_OBJ))) return -1;
    for (lane = 0; lane < NLANE; lane++) {
        const MdFxChain *ch = &c->fxc[lane];
        MdJson *o, *arr, *lv;
        if (!(c->fxc_on >> lane & 1)) continue;
        if (!(o = obj_put(h, md_layer_name((MdLayer)lane), MDJ_OBJ)) || !(lv = num_item(ch->level))) return -1;
        lv->key = (char *)malloc(6); if (!lv->key) { md_json_free(lv); return -1; } strcpy(lv->key, "level");
        md_json_append(o, lv);
        if (!(arr = obj_put(o, "fx", MDJ_ARR))) return -1;
        for (k = 0; k < ch->n; k++) {
            MdJson *a = md_json_new(MDJ_ARR, NULL), *nm = md_json_new(MDJ_STR, NULL);
            const char *key = md_fx_key(ch->slot[k].type);
            if (!a || !nm || md_json_set_str(nm, key, strlen(key))) { md_json_free(a); md_json_free(nm); return -1; }
            md_json_append(a, nm);
            for (q = 0; q < 3; q++) { MdJson *x = num_item(ch->slot[k].p[q]); if (!x) { md_json_free(a); return -1; } md_json_append(a, x); }
            md_json_append(arr, a);
        }
    }
    return 0;
}

int md_song_set_catch_fx(MdSong *s, int ci, int lane, const MdFxChain *fx)
{
    int c = ci == MD_SCRATCH ? s->scratch : cat_clip(s, ci), k;
    Clip *cl;
    MdJson *j;
    if (c < 0 || lane < 0 || lane >= NLANE) return -1;
    cl = &s->clips[c];
    md_fx_chain_init(&cl->fxc[lane]);
    if (fx) {
        cl->fxc[lane].level = fx->level >= 0 && fx->level <= 1.5f ? fx->level : 1.0f;
        for (k = 0; k < fx->n && k < MD_FX_SLOTS; k++) if (md_fx_key(fx->slot[k].type) && fx->slot[k].type != MD_FX_NONE) {
            MdFxSlot *o = &cl->fxc[lane].slot[cl->fxc[lane].n++];
            int q;
            o->type = fx->slot[k].type;
            for (q = 0; q < 3; q++) o->p[q] = fx01(fx->slot[k].p[q]);
        }
    }
    if (cl->fxc[lane].n || cl->fxc[lane].level != 1.0f) cl->fxc_on |= 1u << lane; else cl->fxc_on &= ~(1u << lane);
    if (ci == MD_SCRATCH) return 0;   /* the composition being listened to: heard, never saved */
    cl->fxc_set = 1;
    s->changes++;
    j = clip_json(s, c);   /* the catch's own object too, so copies made from it (a pad's, the one listened to) carry them */
    if (j && write_hhfx(j, cl)) return -1;
    return 0;
}
