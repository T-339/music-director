/* compose.c: Music Director Lite's catches and its Compose tab (milestone M2).
 *
 * A catch is made by L1 (the band's last 4 bars: md_band_catch) or kept from a Chords take (screens.c writes it). It
 * goes on md-core's shelf (md_song_add_catch; the pad add_catch puts it on is emptied again: pads come in M3).
 * Compose shows one catch at a time, newest first: its name on top (Left/Right changes it), a row per part in the part
 * colours. Y hears a part alone, X leaves a part out (md_song_set_keep, so M3's pads play only the kept parts), A goes
 * into a part's notes. Inside the notes the face buttons are the instrument (B Y X A, low to high: the bar's chord,
 * or kick, snare, hat, open hat), held for a longer note; R1 held is the second layer (Y delete, X undo, A paste,
 * B back out, Up copy the bar, Down quantise). Start plays the catch round (md_song_notes_scratch + md_player_listen
 * with MD_SCRATCH: the kept parts, or the one alone, with the edits), and a playhead sweeps it.
 *
 * Edits are kept here, per catch, and each one goes into the catch itself (md_song_set_catch_notes), so it's saved
 * with the song; a catch put on a pad takes them (md_song_pad_overwrite).
 *
 * Left of the newest catch (and all there is before the first catch) is a blank page: every part's row empty, Up/Down
 * its length (1 to 16 bars), A makes it a catch of its own ("Blank 1"), in the song's key and scale, with a chord a bar
 * (i VI III VII, or I V vi IV in a major scale), to write in from nothing. Plain C99. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lite.h"
#include "md_json.h"

#define EMAX 1024      /* notes in a catch, at most */
#define NUNDO 32
#define NANIM 8
#define POP_S 0.16
#define FADE_S 0.28

static const char *const SHARP[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static const int LANE_BASE[NPART] = { 0, 36, 48, 60, 52, 60, 60, 52 };   /* where each part's chord notes sit */
static const char *const DRUM_ROW[6] = { "Kick", "Snare", "Hat", "Open", "Tom", "Crash" };
static const int LEN_STEPS[5] = { 1, 2, 4, 8, 16 };
static const char *const LEN_NAME[5] = { "1/16", "1/8", "1/4", "1/2 bar", "a bar" };
static const int FACE[4] = { B_B, B_Y, B_X, B_A };   /* low to high */
static const int BLANK_BARS[5] = { 1, 2, 4, 8, 16 };
static const char *const FACE_LAB[4] = { "B", "Y", "X", "A" };

/* a catch's notes as Lite has them (with the edits) */
typedef struct { MdNote *ev; int n, loaded; MdCatchShape sh; } CNotes;
static CNotes *g_cn;
static int g_ncn;

typedef struct { int lane, rel, d, m, drum; double t0; int fade; } Anim;

static struct {
    int list[256], ncat;   /* the catches on the shelf, newest first */
    int pos, ci;           /* the one shown (place in list, md_song_catch index), -1 none */
    char name[64];
    int sel;               /* 0 the name, 1.. the part rows */
    int lanes[NPART], nl;  /* its parts, in the part order */
    unsigned keep;         /* the kept parts (md-core's) */
    int solo;              /* the part alone, -1 none */
    int listen;            /* playing round (md_player_listen MD_SCRATCH) */
    int edit, lane;        /* in a part's notes */
    int cur, oct, toms, len;
    int r1;                /* R1 held: the second layer */
    struct { int on, btn, idx; double t0; } hold;
    MdNote *undo[NUNDO]; int nundo[NUNDO], un;
    MdNote clip[64]; int nclip, clip_lane;
    Anim anim[NANIM];
    int ph_px;             /* the playhead as drawn (x), -1 none */
    int blank, blank_len;  /* the blank page shown (left of the newest catch); its length (BLANK_BARS) */
    double now;
} CP = { .pos = -1, .ci = -1, .solo = -1, .len = 1, .ph_px = -1, .clip_lane = -1, .blank_len = 2 };

static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

/* ------------------------------------------------------------------ the shelf */

static CNotes *cn(int ci)
{
    if (ci < 0) return NULL;
    if (ci >= g_ncn) {
        int n = ci + 16;
        CNotes *g = (CNotes *)realloc(g_cn, sizeof *g * (size_t)n);
        if (!g) return NULL;
        memset(g + g_ncn, 0, sizeof *g * (size_t)(n - g_ncn));
        g_cn = g; g_ncn = n;
    }
    if (!g_cn[ci].loaded && lite_song()) {
        CNotes *c = &g_cn[ci];
        int n;
        if (!c->ev && !(c->ev = (MdNote *)malloc(sizeof(MdNote) * EMAX))) return NULL;
        lite_lock();
        n = md_song_catch_notes(lite_song(), ci, c->ev, EMAX, &c->sh);
        lite_unlock();
        c->n = n < 0 ? 0 : n > EMAX ? EMAX : n;
        if (c->sh.loop_len < 16) { c->sh.loop_start = 0; c->sh.loop_len = (c->sh.bars > 0 ? c->sh.bars : 1) * 16; }
        c->loaded = 1;
    }
    return &g_cn[ci];
}

static void list_refresh(void)
{
    int i, n = lite_song() ? md_song_catches(lite_song()) : 0, ord[256], j;
    CP.ncat = 0;
    for (i = 0; i < n && CP.ncat < 256; i++) {
        MdCatchInfo inf;
        if (!md_song_catch(lite_song(), i, &inf) || inf.pending || inf.off_shelf) continue;
        for (j = CP.ncat; j > 0 && ord[j - 1] > inf.order; j--) { ord[j] = ord[j - 1]; CP.list[j] = CP.list[j - 1]; }
        ord[j] = inf.order; CP.list[j] = i; CP.ncat++;
    }
}

static void undo_clear(void) { while (CP.un > 0) free(CP.undo[--CP.un]); }

/* show catch ci (its parts as rows) */
static void show(int ci)
{
    MdCatchInfo inf;
    int k;
    CP.ci = -1; CP.nl = 0; CP.solo = -1; CP.edit = 0; CP.hold.on = 0; CP.blank = 0;
    undo_clear();
    memset(CP.anim, 0, sizeof CP.anim);
    for (k = 0; k < CP.ncat; k++) if (CP.list[k] == ci) CP.pos = k;
    if (ci < 0 || !lite_song() || !md_song_catch(lite_song(), ci, &inf) || !cn(ci)) { CP.pos = -1; CP.blank = 1; CP.sel = 0; lite_mark_all(); return; }
    CP.ci = ci;
    snprintf(CP.name, sizeof CP.name, "%s", inf.name ? inf.name : "Catch");
    CP.keep = inf.keep;
    for (k = 0; k < NPART; k++) {
        int i, has = (int)(inf.layers >> k & 1);
        for (i = 0; !has && i < g_cn[ci].n; i++) has = g_cn[ci].ev[i].lane == k;
        if (has) CP.lanes[CP.nl++] = k;
    }
    if (CP.sel > CP.nl) CP.sel = CP.nl;
    lite_mark_all();
}

int comp_catches(void) { return CP.ncat; }
int comp_in_notes(void) { return CP.edit && CP.ci >= 0; }
const char *comp_len_name(void) { return LEN_NAME[CP.len]; }
void comp_len_change(int d) { CP.len = (CP.len + d + 5) % 5; }

void comp_init(void) { list_refresh(); show(CP.ncat ? CP.list[0] : -1); }

/* ------------------------------------------------------------------ listening */

static void listen_update(int start)   /* the catch as it stands: the part alone, or the kept parts, with the edits */
{
    static MdNote buf[EMAX];
    CNotes *c = cn(CP.ci);
    MdPlayer *p = lite_player();
    int i, n = 0, r;
    if (!c || !p || (!CP.listen && !start)) return;
    for (i = 0; i < c->n; i++) {
        int lane = c->ev[i].lane;
        if (CP.solo >= 0 ? lane == CP.solo : (int)(CP.keep >> lane & 1)) buf[n++] = c->ev[i];
    }
    lite_lock();
    r = md_song_notes_scratch(lite_song(), CP.ci, buf, n, c->sh.loop_start, c->sh.loop_len);
    if (!r && !CP.listen) md_player_listen(p, MD_SCRATCH);
    lite_unlock();
    if (r) { lite_log("compose: couldn't make the catch to listen to"); return; }
    if (!CP.listen) { CP.listen = 1; lite_band_off(); lite_log("compose: playing %s", CP.name); lite_mark_all(); }
}

void comp_stop(void)
{
    if (!CP.listen) return;
    if (lite_player()) { lite_lock(); md_player_listen(lite_player(), -1); lite_unlock(); }
    CP.listen = 0;
    lite_log("compose: stopped");
    lite_mark_all();
}

/* ------------------------------------------------------------------ making catches */

/* Lite's song keeps its key while the band's Key moves, and md-core plays a catch moved by the song's key less the
   catch's. So a catch is written in the song's key, its notes and chord names as they were heard. */
static int add_json(const char *json, size_t len)
{
    MdJson *o = md_json_parse(json, len, NULL, 0), *k;
    MdSongInfo inf;
    char *t;
    size_t tl;
    int ci, pad = -1;
    if (!o || !lite_song()) { md_json_free(o); return -1; }
    md_song_info(lite_song(), &inf);
    for (k = o->child; k; k = k->next) if (k->key && !strcmp(k->key, "key") && k->type == MDJ_NUM) k->num = inf.key;
    t = md_json_write(o, &tl);
    md_json_free(o);
    if (!t) return -1;
    lite_lock();
    ci = md_song_add_catch(lite_song(), lite_player(), t, tl, &pad);
    if (ci >= 0 && pad >= 0) {   /* the catch stays on the shelf; the pads are M3's */
        md_song_empty_pad(lite_song(), pad);
        if (lite_player()) md_player_pad_cleared(lite_player(), pad);
    }
    lite_unlock();
    free(t);
    return ci;
}

static void made(int ci)
{
    CNotes *c;
    comp_stop();
    list_refresh();
    CP.sel = 0;
    show(ci);
    if ((c = cn(ci)) != NULL) {
        char parts[64];
        int k, o = 0;
        parts[0] = 0;
        for (k = 0; k < CP.nl && o < 56; k++) o += snprintf(parts + o, sizeof parts - (size_t)o, " %s", LITE_PART[CP.lanes[k]].tag);
        lite_log("catch: %s, %d bars, %d notes, parts:%s", CP.name, c->sh.bars, c->n, parts);
    }
}

/* MD_STILL (the test pictures): the PC and the RG280V build under QEMU must catch the same notes, but the live band
   plays them at different moments. So the catch comes from a band of its own with the same settings, run for 5 bars
   off the clock; the live band carries on as it is. */
static char *still_catch(const char *name, size_t *n, char *err, size_t el)
{
    MdEngine *e = md_create(32000, 64, 3u);
    MdBand *b = md_band_new(7u);
    MdBandSet st;
    char *j = NULL;
    double t = 0.1;
    int s;
    if (e && b) {
        lite_lock(); md_band_get(md_player_band_get(lite_player()), &st); lite_unlock();
        md_band_set(b, &st);
        md_band_reset(b);
        for (s = 0; s < 16 * 5; s++) {
            md_route_band(e);
            md_band_step(b, e, t, s % 16, s / 16, 1);
            t += 15.0 / (st.bpm > 20 ? st.bpm : 100);
            if ((s + 1) % 16 == 0) md_band_bar(b, (s + 1) / 16);
        }
        j = md_band_catch(b, 4, 5, name, n, err, el);
    }
    if (b) md_band_free(b);
    if (e) md_destroy(e);
    return j;
}

int comp_catch_band(double t)
{
    MdPlayer *p = lite_player();
    MdPlayerState ps;
    char name[32], err[120];
    size_t n = 0;
    char *j;
    int ci;
    if (!p) { lite_toast("No sound", t); return -1; }
    snprintf(name, sizeof name, "Catch %d", CP.ncat + 1);
    err[0] = 0;
    lite_lock(); md_player_state(p, &ps); lite_unlock();
    if (!ps.band_on) { lite_toast("Start plays the band first", t); return -1; }
    if (Lite.still) j = still_catch(name, &n, err, sizeof err);
    else { lite_lock(); j = md_band_catch(md_player_band_get(p), 4, ps.step / 16, name, &n, err, sizeof err); lite_unlock(); }
    if (!j) { lite_toast(err[0] ? err : "Nothing to catch yet", t); lite_log("catch: none (%s)", err); return -1; }
    ci = add_json(j, n);
    free(j);
    if (ci < 0) { lite_toast("Couldn't keep the catch", t); return -1; }
    made(ci);
    lite_save_soon(t);
    return ci;
}

int comp_add_take(const char *json, size_t len, const char *name)
{
    int ci = add_json(json, len);
    (void)name;
    if (ci >= 0) { made(ci); lite_save_soon(CP.now); }
    return ci;
}

/* A: the blank page made into a catch, every part empty */
static void make_blank(double t)
{
    static const int MIN_OFF[4] = { 0, 8, 3, 10 }, MAJ_OFF[4] = { 0, 7, 9, 5 };
    static const int MIN_M[4] = { 1, 0, 0, 0 }, MAJ_M[4] = { 0, 0, 1, 0 };
    MdSongInfo inf;
    char j[2048], name[32];
    int bars = BLANK_BARS[CP.blank_len], major, i, k, o = 0, ci;
    if (!lite_song()) return;
    md_song_info(lite_song(), &inf);
    major = !strcmp(inf.scale, "ionian") || !strcmp(inf.scale, "mixolydian");
    for (i = 1, k = 0; i < 1000 && !k; i++) {   /* "Blank n": the first n no catch has */
        int c2, nc = md_song_catches(lite_song());
        snprintf(name, sizeof name, "Blank %d", i);
        for (k = 1, c2 = 0; c2 < nc && k; c2++) { MdCatchInfo ci2; if (md_song_catch(lite_song(), c2, &ci2) && ci2.name && !strcmp(ci2.name, name)) k = 0; }
    }
    o += snprintf(j + o, sizeof j - (size_t)o, "{\"name\":\"%s\",\"bars\":%d,\"key\":%d,\"scale\":\"%s\",\"bpm\":%g,\"chords\":[",
                  name, bars, inf.key, inf.scale[0] ? inf.scale : "aeolian", inf.bpm > 20 ? inf.bpm : 100.0);
    for (i = 0; i < bars; i++) {
        int off = (major ? MAJ_OFF : MIN_OFF)[i % 4], m = (major ? MAJ_M : MIN_M)[i % 4];
        o += snprintf(j + o, sizeof j - (size_t)o, "%s\"%s%s\"", i ? "," : "", SHARP[(inf.key + off) % 12], m ? "m" : "");
    }
    o += snprintf(j + o, sizeof j - (size_t)o, "],\"layers\":{");
    for (k = 0; k < NPART; k++) o += snprintf(j + o, sizeof j - (size_t)o, "%s\"%s\":[]", k ? "," : "", md_layer_name((MdLayer)k));
    o += snprintf(j + o, sizeof j - (size_t)o, "},\"keep\":{");
    for (k = 0; k < NPART; k++) o += snprintf(j + o, sizeof j - (size_t)o, "%s\"%s\":true", k ? "," : "", md_layer_name((MdLayer)k));
    o += snprintf(j + o, sizeof j - (size_t)o, "},\"stars\":0,\"loopStart\":0,\"loopLen\":%d}", bars * 16);
    ci = add_json(j, (size_t)o);
    if (ci < 0) { lite_toast("Couldn't make the blank piece", t); lite_log("compose: blank piece not made"); return; }
    made(ci);
    CP.sel = 1;
    lite_log("compose: new blank piece %s, %d bar%s", name, bars, bars == 1 ? "" : "s");
    snprintf(name, sizeof name, "Blank: %d bar%s", bars, bars == 1 ? "" : "s");
    lite_toast(name, t);
    lite_save_soon(t);
}

/* ------------------------------------------------------------------ the layout */

#define NM_Y (BODY_Y + 3)
#define NM_H 20
#define ROW0 (BODY_Y + 27)
#define ROWH 20
#define TX 100                 /* the rows' notes */
#define TW (W - 8 - TX)
#define GX 34                  /* the notes inside a part */
#define GY (BODY_Y + 27)
#define GW (W - 6 - GX)
#define GH 130
#define ST_Y (GY + GH + 5)     /* what the buttons play now, and the second layer */
#define ST_H 16

static int row_y(int k) { return ROW0 + k * ROWH; }

static int is_pitched(void) { return CP.lane != MD_LAY_DRUMS; }

/* the chord at a step, from the catch's chord names ("Am", "F#"): root 0-11, and minor */
static void chord_at(const CNotes *c, int step, int *root, int *minor)
{
    static const int L[7] = { 9, 11, 0, 2, 4, 5, 7 };
    const char *s;
    int bar = step / 16;
    *root = 9; *minor = 1;
    if (!c || c->sh.nchords <= 0) return;
    s = c->sh.chords[(bar % c->sh.nchords + c->sh.nchords) % c->sh.nchords];
    if (s[0] < 'A' || s[0] > 'G') return;
    *root = L[s[0] - 'A'];
    s++;
    if (*s == '#') { *root = (*root + 1) % 12; s++; } else if (*s == 'b') { *root = (*root + 11) % 12; s++; }
    *minor = s[0] == 'm' && strncmp(s, "maj", 3) != 0;
}

/* what face button i (0 B .. 3 A) plays at the line: a pitch, or a drum (*drum) with its pitch for a tom */
static int button_note(int i, int *drum)
{
    *drum = -1;
    if (!is_pitched()) {
        static const int KIT[4] = { MD_DRUM_KICK, MD_DRUM_SNARE, MD_DRUM_HAT, MD_DRUM_OPEN };
        static const int TOMS[4] = { 41, 47, 53, 0 };
        if (!CP.toms) { *drum = KIT[i]; return 0; }
        *drum = i == 3 ? MD_DRUM_CRASH : MD_DRUM_TOM;
        return TOMS[i];
    } else {
        int root, minor, base = LANE_BASE[CP.lane] + 12 * CP.oct, r;
        const int iv[4] = { 0, 0, 7, 12 };
        chord_at(cn(CP.ci), CP.cur, &root, &minor);
        r = base + ((root - base % 12) + 12) % 12;
        return r + (i == 1 ? (minor ? 3 : 4) : iv[i]);
    }
}

static int drum_row(int drum) { return drum == MD_DRUM_KICK ? 0 : drum == MD_DRUM_SNARE ? 1 : drum == MD_DRUM_OPEN ? 3 : drum == MD_DRUM_TOM ? 4 : drum == MD_DRUM_CRASH ? 5 : 2; }

/* the pitches shown for the part being edited: its notes and the buttons', at least an octave */
static void pitch_range(const CNotes *c, int *lo, int *hi)
{
    int i, d, a = 999, b = -999;
    for (i = 0; i < c->n; i++) if (c->ev[i].lane == CP.lane) { if (c->ev[i].m < a) a = c->ev[i].m; if (c->ev[i].m > b) b = c->ev[i].m; }
    for (i = 0; i < 4; i++) { int m = button_note(i, &d); if (m < a) a = m; if (m > b) b = m; }
    if (b - a < 12) { int mid = (a + b) / 2; a = mid - 6; b = a + 12; }
    if (b - a > 36) a = b - 36;
    *lo = a; *hi = b;
}

/* a note's box in the notes view */
static int note_box(const CNotes *c, const MdNote *x, int lo, int hi, int *bx, int *by, int *bw, int *bh)
{
    int ls = c->sh.loop_start, ll = c->sh.loop_len, rows, row;
    if (x->rel < ls || x->rel >= ls + ll) return 0;
    *bx = GX + (x->rel - ls) * GW / ll;
    *bw = (x->rel + (x->lane == MD_LAY_DRUMS ? 1 : x->d) - ls) * GW / ll - (*bx - GX);
    if (*bw < 2) *bw = 2;
    if (*bx + *bw > GX + GW) *bw = GX + GW - *bx;
    if (x->lane == MD_LAY_DRUMS) { rows = 6; row = drum_row(x->drum); }
    else { rows = hi - lo + 1; row = hi - x->m; if (row < 0 || row >= rows) return 0; }
    *by = GY + row * GH / rows + 1;
    *bh = (row + 1) * GH / rows - row * GH / rows - 1;
    if (*bh < 2) *bh = 2;
    return 1;
}

static void mark_grid(void) { lite_mark(GX - 2, GY - 2, GW + 4, GH + 4); }

static void name_of(int m, char *o, size_t n) { snprintf(o, n, "%s%d", SHARP[((m % 12) + 12) % 12], m / 12 - 1); }

/* ------------------------------------------------------------------ editing */

static void push_undo(void)
{
    CNotes *c = cn(CP.ci);
    MdNote *cp;
    if (!c) return;
    if (CP.un == NUNDO) { free(CP.undo[0]); memmove(CP.undo, CP.undo + 1, sizeof CP.undo[0] * (NUNDO - 1)); memmove(CP.nundo, CP.nundo + 1, sizeof CP.nundo[0] * (NUNDO - 1)); CP.un--; }
    if (!(cp = (MdNote *)malloc(sizeof(MdNote) * (size_t)(c->n ? c->n : 1)))) return;
    memcpy(cp, c->ev, sizeof(MdNote) * (size_t)c->n);
    CP.undo[CP.un] = cp; CP.nundo[CP.un] = c->n; CP.un++;
}

/* The notes as they stand go into the catch itself (md_song_set_catch_notes), so they're saved with the song. Each
   note's place among the catch's notes (src) moves, so the notes are read back, and the ones kept for undo follow
   them (a note taken out has no place left: undone, it comes back as a new note). */
static void keep_edits(double t)
{
    static MdNote nv[EMAX];
    static int map[EMAX];
    static unsigned char used[EMAX];
    CNotes *c = cn(CP.ci);
    MdCatchInfo inf;
    int r, n, i, k;
    if (!c || !lite_song() || CP.hold.on) return;   /* (a note held: when it's let go) */
    lite_lock();
    r = md_song_set_catch_notes(lite_song(), CP.ci, c->ev, c->n, c->sh.loop_start, c->sh.loop_len);
    n = r ? -1 : md_song_catch_notes(lite_song(), CP.ci, nv, EMAX, NULL);
    if (!r && md_song_catch(lite_song(), CP.ci, &inf)) CP.keep = inf.keep;
    lite_unlock();
    if (r || n < 0) { lite_log("compose: couldn't keep the notes in %s", CP.name); return; }
    if (n > EMAX) n = EMAX;
    for (i = 0; i < EMAX; i++) map[i] = -1;
    memset(used, 0, (size_t)n);
    for (i = 0; i < c->n; i++) {   /* each note as it was to the same note read back */
        const MdNote *a = &c->ev[i];
        for (k = 0; k < n; k++) {
            const MdNote *b = &nv[k];
            if (used[k] || a->lane != b->lane || a->rel != b->rel || a->m != b->m || (a->lane != MD_LAY_DRUMS && a->d != b->d) || a->drum != b->drum) continue;
            used[k] = 1;
            if (a->src >= 0 && a->src < EMAX) map[a->src] = b->src;
            break;
        }
    }
    for (k = 0; k < CP.un; k++) for (i = 0; i < CP.nundo[k]; i++) {
        MdNote *x = &CP.undo[k][i];
        x->src = x->src >= 0 && x->src < EMAX ? map[x->src] : -1;
    }
    memcpy(c->ev, nv, sizeof(MdNote) * (size_t)n);
    c->n = n;
    lite_save_soon(t);
}

static void anim_add(const MdNote *x, int fade)
{
    int k, best = 0;
    if (lite_calm()) return;
    for (k = 0; k < NANIM; k++) if (CP.anim[k].t0 < CP.anim[best].t0) best = k;
    CP.anim[best].lane = x->lane; CP.anim[best].rel = x->rel; CP.anim[best].d = x->d; CP.anim[best].m = x->m;
    CP.anim[best].drum = x->drum; CP.anim[best].t0 = CP.now; CP.anim[best].fade = fade;
    if (CP.anim[best].t0 <= 0) CP.anim[best].t0 = 1e-6;
}

static void remove_note(CNotes *c, int i, int fade)
{
    if (fade) anim_add(&c->ev[i], 1);
    memmove(c->ev + i, c->ev + i + 1, sizeof(MdNote) * (size_t)(c->n - i - 1));
    c->n--;
}

static void hear_note(const MdNote *x)
{
    char ev[256];
    MdPlayer *p = lite_player();
    if (!p) return;
    lite_lock();
    if (!md_song_note_json(lite_song(), CP.ci, x, 0, ev, sizeof ev)) md_player_play_now(p, ev, strlen(ev));
    lite_unlock();
}

static int same_note(const MdNote *a, int lane, int rel, int m, int drum)
{
    if (a->lane != lane || a->rel != rel) return 0;
    if (lane == MD_LAY_DRUMS) return a->drum == drum && (drum != MD_DRUM_TOM || a->m == m);
    return a->m == m;
}

static void place(int i, double t)   /* face button i at the line: a new note, or the same one again comes out */
{
    CNotes *c = cn(CP.ci);
    MdNote x;
    int drum, m = button_note(i, &drum), k;
    char nm[16];
    if (!c) return;
    for (k = 0; k < c->n; k++) if (same_note(&c->ev[k], CP.lane, CP.cur, m, drum)) {
        push_undo();
        remove_note(c, k, 1);
        lite_log("compose: %s note out at step %d", LITE_PART[CP.lane].name, CP.cur);
        mark_grid(); lite_mark(0, ROW0, W, ROWH * NPART);
        keep_edits(t);
        listen_update(0);
        return;
    }
    if (c->n >= EMAX) { lite_toast("That's the most notes a catch takes", t); return; }
    push_undo();
    memset(&x, 0, sizeof x);
    x.lane = CP.lane; x.rel = CP.cur; x.m = m; x.drum = drum; x.src = -1;
    x.d = CP.lane == MD_LAY_DRUMS ? 1 : LEN_STEPS[CP.len];
    if (x.rel + x.d > c->sh.loop_start + c->sh.loop_len) x.d = c->sh.loop_start + c->sh.loop_len - x.rel;
    if (x.d < 1) x.d = 1;
    c->ev[c->n] = x;
    CP.hold.on = 1; CP.hold.btn = FACE[i]; CP.hold.idx = c->n; CP.hold.t0 = t;
    c->n++;
    anim_add(&x, 0);
    hear_note(&x);
    if (drum >= 0) snprintf(nm, sizeof nm, "%s", drum == MD_DRUM_TOM ? "tom" : DRUM_ROW[drum_row(drum)]);
    else name_of(m, nm, sizeof nm);
    lite_log("compose: %s note %s at step %d", LITE_PART[CP.lane].name, nm, CP.cur);
    lite_tip_done(TIP_NOTES);
    mark_grid();
}

static void move_line(int d)
{
    CNotes *c = cn(CP.ci);
    int ls, ll;
    if (!c) return;
    ls = c->sh.loop_start; ll = c->sh.loop_len;
    mark_grid(); lite_mark(0, ST_Y, W, ST_H);
    CP.cur = ls + ((CP.cur - ls + d) % ll + ll) % ll;
}

static void let_go(double t)   /* the held note ends: the line moves on by its length (on the Pad part it stays, for chords) */
{
    CNotes *c = cn(CP.ci);
    int d;
    if (!CP.hold.on || !c) { CP.hold.on = 0; return; }
    CP.hold.on = 0;
    if (CP.hold.idx >= c->n) return;
    d = c->ev[CP.hold.idx].lane == MD_LAY_DRUMS ? LEN_STEPS[CP.len] : c->ev[CP.hold.idx].d;
    if (CP.lane != MD_LAY_PAD) move_line(d);
    keep_edits(t);
    listen_update(0);
}

static void delete_at_line(double t)   /* R1 + Y: the part's note at the line (the latest to start; the highest) */
{
    CNotes *c = cn(CP.ci);
    int k, best = -1;
    if (!c) return;
    for (k = 0; k < c->n; k++) {
        const MdNote *x = &c->ev[k];
        int len = x->lane == MD_LAY_DRUMS ? 1 : x->d;
        if (x->lane != CP.lane || CP.cur < x->rel || CP.cur >= x->rel + len) continue;
        if (best < 0 || x->rel > c->ev[best].rel || (x->rel == c->ev[best].rel && x->m > c->ev[best].m)) best = k;
    }
    if (best < 0) { lite_toast("No note at the line", t); return; }
    push_undo();
    remove_note(c, best, 1);
    lite_log("compose: deleted a %s note at step %d", LITE_PART[CP.lane].name, CP.cur);
    mark_grid();
    keep_edits(t);
    listen_update(0);
}

static void undo(double t)
{
    CNotes *c = cn(CP.ci);
    if (!c) return;
    if (!CP.un) { lite_toast("Nothing to undo", t); return; }
    CP.un--;
    memcpy(c->ev, CP.undo[CP.un], sizeof(MdNote) * (size_t)CP.nundo[CP.un]);
    c->n = CP.nundo[CP.un];
    free(CP.undo[CP.un]);
    lite_log("compose: undo (%d notes)", c->n);
    lite_toast("Undone", t);
    mark_grid();
    keep_edits(t);
    listen_update(0);
}

static void copy_bar(double t)
{
    CNotes *c = cn(CP.ci);
    int k, b0 = CP.cur / 16 * 16;
    char m[48];
    if (!c) return;
    CP.nclip = 0; CP.clip_lane = CP.lane;
    for (k = 0; k < c->n && CP.nclip < 64; k++) if (c->ev[k].lane == CP.lane && c->ev[k].rel >= b0 && c->ev[k].rel < b0 + 16) {
        CP.clip[CP.nclip] = c->ev[k]; CP.clip[CP.nclip].rel -= b0; CP.clip[CP.nclip].src = -1; CP.nclip++;
    }
    snprintf(m, sizeof m, "Copied bar %d (%d note%s)", b0 / 16 + 1, CP.nclip, CP.nclip == 1 ? "" : "s");
    lite_toast(m, t);
}

static void paste_bar(double t)
{
    CNotes *c = cn(CP.ci);
    int k, b0 = CP.cur / 16 * 16, end;
    char m[48];
    if (!c) return;
    if (CP.clip_lane < 0) { lite_toast("Copy a bar first: R1 and Up", t); return; }
    if (CP.clip_lane != CP.lane && (CP.clip_lane == MD_LAY_DRUMS || CP.lane == MD_LAY_DRUMS)) { lite_toast("The copy is drums", t); return; }
    push_undo();
    for (k = c->n - 1; k >= 0; k--) if (c->ev[k].lane == CP.lane && c->ev[k].rel >= b0 && c->ev[k].rel < b0 + 16) remove_note(c, k, 0);
    end = c->sh.loop_start + c->sh.loop_len;
    for (k = 0; k < CP.nclip && c->n < EMAX; k++) {
        MdNote x = CP.clip[k];
        x.lane = CP.lane; x.rel += b0;
        if (x.rel >= end) continue;
        if (x.rel + x.d > end) x.d = end - x.rel;
        c->ev[c->n++] = x;
        anim_add(&x, 0);
    }
    snprintf(m, sizeof m, "Pasted into bar %d", b0 / 16 + 1);
    lite_toast(m, t);
    lite_log("compose: pasted %d notes into bar %d", CP.nclip, b0 / 16 + 1);
    mark_grid();
    keep_edits(t);
    listen_update(0);
}

static void quantise(double t)   /* the part's notes onto the grid of the tapped length (an 8th at least) */
{
    CNotes *c = cn(CP.ci);
    int g = LEN_STEPS[CP.len] < 2 ? 2 : LEN_STEPS[CP.len], k, j, moved = 0, ls, end;
    char m[48];
    if (!c) return;
    ls = c->sh.loop_start; end = ls + c->sh.loop_len;
    push_undo();
    for (k = 0; k < c->n; k++) {
        MdNote *x = &c->ev[k];
        int r;
        if (x->lane != CP.lane) continue;
        r = ls + (int)lround((double)(x->rel - ls) / g) * g;
        if (r >= end) r -= g;
        if (r != x->rel) { x->rel = r; moved++; }
    }
    for (k = c->n - 1; k >= 0; k--)   /* two notes that land on one spot: one stays */
        for (j = 0; j < k; j++) if (same_note(&c->ev[j], c->ev[k].lane, c->ev[k].rel, c->ev[k].m, c->ev[k].drum)) { remove_note(c, k, 0); break; }
    snprintf(m, sizeof m, "Quantised to %s: %d moved", LEN_NAME[g == 2 ? 1 : CP.len], moved);
    lite_toast(m, t);
    lite_log("compose: quantised %s, %d moved", LITE_PART[CP.lane].name, moved);
    mark_grid();
    keep_edits(t);
    listen_update(0);
}

/* ------------------------------------------------------------------ buttons */

static void press_notes(int b, double t)
{
    int i;
    if (b == B_R1) { CP.r1 = 1; lite_mark(0, ST_Y, W, 2 * ST_H + 4); lite_mark(0, H - HINT_H, W, HINT_H); return; }
    if (CP.r1) {   /* the second layer */
        if (b == B_Y) delete_at_line(t);
        else if (b == B_X) undo(t);
        else if (b == B_A) paste_bar(t);
        else if (b == B_UP) copy_bar(t);
        else if (b == B_DOWN) quantise(t);
        else if (b == B_B) { CP.edit = 0; CP.hold.on = 0; lite_log("compose: back to the parts"); lite_mark_all(); }
        return;
    }
    for (i = 0; i < 4; i++) if (b == FACE[i]) { if (!CP.hold.on) place(i, t); return; }
    if (b == B_LEFT || b == B_RIGHT) { if (CP.hold.on) let_go(t); move_line(b == B_LEFT ? -1 : 1); }
    else if (b == B_UP || b == B_DOWN) {
        if (is_pitched()) CP.oct = clampi(CP.oct + (b == B_UP ? 1 : -1), -2, 2);
        else CP.toms = b == B_UP;
        mark_grid(); lite_mark(0, NM_Y, W, NM_H); lite_mark(0, ST_Y, W, ST_H);
    }
}

static void comp_press1(int b, double t);
void comp_press(int b, double t)
{
    comp_press1(b, t);
    lite_mark(0, H - HINT_H, W, HINT_H);   /* the hints follow what's picked and playing */
}
static void comp_press1(int b, double t)
{
    CP.now = t;
    if (b == B_START) {
        if (CP.blank || CP.ci < 0) { lite_toast(CP.ncat ? "A makes the blank piece; Right: your catches" : "A makes a blank piece", t); return; }
        if (CP.listen) comp_stop(); else listen_update(1);
        return;
    }
    if (CP.blank || CP.ci < 0) {   /* the blank page */
        if (b == B_UP || b == B_DOWN) {
            int nl = clampi(CP.blank_len + (b == B_UP ? 1 : -1), 0, 4);
            if (nl != CP.blank_len) { CP.blank_len = nl; lite_mark(0, BODY_Y, W, BODY_H); }
        } else if (b == B_A) make_blank(t);
        else if (b == B_RIGHT && CP.ncat) { show(CP.list[0]); lite_log("compose: catch %s", CP.name); }
        return;
    }
    if (CP.edit) { press_notes(b, t); return; }
    if (b == B_UP || b == B_DOWN) {
        int old = CP.sel;
        CP.sel = clampi(CP.sel + (b == B_UP ? -1 : 1), 0, CP.nl);
        if (CP.sel == old) return;
        lite_mark(0, old ? row_y(old - 1) : NM_Y, W, old ? ROWH : NM_H);
        lite_mark(0, CP.sel ? row_y(CP.sel - 1) : NM_Y, W, CP.sel ? ROWH : NM_H);
        lite_mark(0, H - HINT_H, W, HINT_H);
    } else if ((b == B_LEFT || b == B_RIGHT) && CP.sel == 0) {   /* the next catch (newest first); left of the newest, the blank page */
        int np = clampi(CP.pos + (b == B_LEFT ? -1 : 1), -1, CP.ncat - 1);
        if (np == CP.pos) return;
        comp_stop();
        if (np < 0) { show(-1); lite_log("compose: the blank page"); return; }
        show(CP.list[np]);
        lite_log("compose: catch %s", CP.name);
    } else if (b == B_Y && CP.sel == 0) {
        CP.solo = -1;
        if (CP.listen) comp_stop(); else listen_update(1);
    } else if ((b == B_Y || b == B_X) && CP.sel > 0) {
        int k = CP.lanes[CP.sel - 1];
        if (b == B_Y) { CP.solo = CP.solo == k ? -1 : k; listen_update(1); }
        else {
            int keep = !(CP.keep >> k & 1);
            lite_lock(); md_song_set_keep(lite_song(), CP.ci, k, keep); lite_unlock();
            if (keep) CP.keep |= 1u << k; else CP.keep &= ~(1u << k);
            lite_save_soon(t);
            if (!keep && CP.solo == k) CP.solo = -1;
            listen_update(0);
        }
        lite_log("compose: %s %s", LITE_PART[k].name, CP.solo == k ? "alone" : !(CP.keep >> k & 1) ? "left out" : CP.solo >= 0 ? "(another alone)" : "kept");
        lite_mark(0, ROW0, W, ROWH * NPART);
    } else if (b == B_A && CP.sel > 0) {
        CNotes *c = cn(CP.ci);
        CP.edit = 1; CP.lane = CP.lanes[CP.sel - 1]; CP.oct = 0; CP.toms = 0; CP.hold.on = 0;
        CP.cur = c ? c->sh.loop_start : 0;
        lite_log("compose: %s notes", LITE_PART[CP.lane].name);
        lite_mark_all();
    } else if (b == B_RIGHT && CP.sel > 0) {   /* the part's effects (effects.c) */
        comp_stop();
        fx_open(T_COMPOSE, CP.ci, -1, CP.lanes, CP.nl, CP.sel - 1, t);
    } else if (b == B_A) { CP.sel = 1; lite_mark_all(); }
    else if (b == B_B && CP.sel > 0) { CP.sel = 0; lite_mark_all(); }
}

void comp_release(int b, double t)
{
    CP.now = t;
    if (b == B_R1 && CP.r1) { CP.r1 = 0; lite_mark(0, ST_Y, W, 2 * ST_H + 4); lite_mark(0, H - HINT_H, W, HINT_H); return; }
    if (CP.hold.on && b == CP.hold.btn) let_go(t);
}

/* ------------------------------------------------------------------ the tick: a held note grows, the playhead, pops and fades */

static int playhead_x(double t)   /* -1: none */
{
    CNotes *c = cn(CP.ci);
    MdPlayerState ps;
    double pos, hs;
    if (!CP.listen || !c || !lite_player()) return -1;
    if (Lite.still) pos = 0;
    else {
        lite_lock(); md_player_state(lite_player(), &ps); lite_unlock();
        hs = lite_heard_step();
        if (hs < 0 || hs < ps.listen_from) return -1;
        pos = fmod(hs - ps.listen_from, c->sh.loop_len);
    }
    (void)t;
    return CP.edit ? GX + (int)(pos * GW / c->sh.loop_len) : TX + (int)(pos * TW / c->sh.loop_len);
}

int comp_tick(double t)
{
    CNotes *c = cn(CP.ci);
    int moving = 0, k, px;
    CP.now = t;
    if (CP.listen && lite_player()) {   /* something else stopped it (the band, a tab's Start) */
        MdPlayerState ps;
        lite_lock(); md_player_state(lite_player(), &ps); lite_unlock();
        if (ps.listening != MD_SCRATCH) { CP.listen = 0; lite_mark_all(); }
    }
    if (Lite.tab != T_COMPOSE || Lite.help) return 0;
    if (CP.hold.on) moving = 1;   /* a note held is still being played: no picture until it's let go */
    if (CP.hold.on && c && CP.hold.idx < c->n && CP.lane != MD_LAY_DRUMS && t - CP.hold.t0 > 0.25) {   /* held: it grows */
        double ss = 15.0 / 100;
        MdSongInfo inf;
        int d, end = c->sh.loop_start + c->sh.loop_len;
        if (lite_song()) { md_song_info(lite_song(), &inf); if (inf.bpm > 20) ss = 15.0 / inf.bpm; }
        d = (int)((t - CP.hold.t0) / ss) + 1;
        if (d < LEN_STEPS[CP.len]) d = LEN_STEPS[CP.len];
        if (c->ev[CP.hold.idx].rel + d > end) d = end - c->ev[CP.hold.idx].rel;
        if (d != c->ev[CP.hold.idx].d) { c->ev[CP.hold.idx].d = d; mark_grid(); }
        moving = 1;
    }
    for (k = 0; k < NANIM; k++) if (CP.anim[k].t0 > 0) {
        double age = t - CP.anim[k].t0;
        if (age > (CP.anim[k].fade ? FADE_S : POP_S) + 0.06 || lite_calm()) CP.anim[k].t0 = 0;
        else moving = 1;
        mark_grid();
    }
    px = playhead_x(t);
    if (px != CP.ph_px) {
        int y0 = CP.edit ? GY : ROW0, h = CP.edit ? GH : ROWH * CP.nl;
        if (CP.ph_px >= 0) lite_mark(CP.ph_px - 1, y0, 3, h);
        if (px >= 0) lite_mark(px - 1, y0, 3, h);
        CP.ph_px = px;
    }
    return moving;
}

/* ------------------------------------------------------------------ drawing */

static void draw_name(UiCanvas *c, const CNotes *cn0)
{
    char s[96];
    int sel = !CP.edit && CP.sel == 0;
    if (!lite_vis(c, 4, NM_Y, W - 8, NM_H)) return;
    ui_round(c, 4, NM_Y, W - 8, NM_H, 3, sel ? C_PANEL2 : C_PANEL);
    ui_rframe(c, 4, NM_Y, W - 8, NM_H, 1, sel ? C_CREAM : C_EDGE);
    if (CP.edit) {
        int x = 10;
        ui_round(c, x, NM_Y + 5, 8, NM_H - 10, 1, LITE_PART[CP.lane].col);
        x += 13;
        x += ui_text(c, x, NM_Y + lite_dy(F_B13B, NM_H), F_B13B, C_CREAM, LITE_PART[CP.lane].name);
        snprintf(s, sizeof s, "  in %s", CP.name);
        ui_text_fit(c, x, NM_Y + lite_dy(F_B10S, NM_H), 150 - x > 40 ? 150 - x + 40 : 40, F_B10S, C_DIM, s);
        if (is_pitched()) snprintf(s, sizeof s, UI_TRU UI_TRD " octave %s%d", CP.oct > 0 ? "+" : "", CP.oct);
        else snprintf(s, sizeof s, UI_TRU UI_TRD " %s", CP.toms ? "toms, crash" : "kick to open hat");
        ui_text_right(c, W - 10, NM_Y + lite_dy(F_B10S, NM_H), F_B10S, C_GOLD, s);
        return;
    }
    if (sel) {
        int x = 10;
        x += ui_text(c, x, NM_Y + lite_dy(F_B13B, NM_H), F_B13B, C_GOLD, UI_LEFT) + 4;
        x += ui_text(c, x, NM_Y + lite_dy(F_B13B, NM_H), F_B13B, C_CREAM, CP.name) + 4;
        ui_text(c, x, NM_Y + lite_dy(F_B13B, NM_H), F_B13B, C_GOLD, UI_RIGHT);
    } else ui_text(c, 10, NM_Y + lite_dy(F_B13B, NM_H), F_B13B, C_CREAM, CP.name);
    snprintf(s, sizeof s, "%s%d of %d " UI_MID " %d bar%s", CP.listen ? "playing " UI_MID " " : "", CP.pos + 1, CP.ncat,
             cn0->sh.bars, cn0->sh.bars == 1 ? "" : "s");
    ui_text_right(c, W - 10, NM_Y + lite_dy(F_B10S, NM_H), F_B10S, CP.listen ? C_GOLD : C_DIM, s);
}

static void draw_rows(UiCanvas *c, const CNotes *n0)
{
    int r, i, ls = n0->sh.loop_start, ll = n0->sh.loop_len;
    for (r = 0; r < CP.nl; r++) {
        int k = CP.lanes[r], y = row_y(r), sel = CP.sel == r + 1, kept = (int)(CP.keep >> k & 1), heard = CP.solo >= 0 ? CP.solo == k : kept;
        uint32_t col = LITE_PART[k].col, nc = heard ? col : ui_mix(col, C_PANEL, 30);
        int lo = 999, hi = -999, b, eff_w;
        if (!lite_vis(c, 4, y, W - 8, ROWH)) continue;
        ui_round(c, 4, y, W - 8, ROWH - 2, 3, sel ? C_PANEL2 : C_PANEL);
        if (sel) ui_rframe(c, 4, y, W - 8, ROWH - 2, 1, C_CREAM);
        ui_round(c, 9, y + 4, 6, ROWH - 10, 1, nc);
        ui_text(c, 19, y + lite_dy(F_B10S, ROWH - 2), F_B10S, heard ? C_CREAM : C_FAINT, LITE_PART[k].name);
        if (CP.solo == k) ui_text_right(c, TX - 6, y + lite_dy(F_B9B, ROWH - 2), F_B9B, C_GOLD, "ALONE");
        else if (!kept) ui_text_right(c, TX - 6, y + lite_dy(F_B9B, ROWH - 2), F_B9B, C_FAINT, "OUT");
        /* its notes, small: a bar line every bar */
        ui_fill(c, TX, y + 2, TW, ROWH - 6, ui_mix(C_BG, C_PANEL, 50));
        for (b = 16; b < ll; b += 16) ui_fill(c, TX + b * TW / ll, y + 2, 1, ROWH - 6, C_EDGE);
        for (i = 0; i < n0->n; i++) if (n0->ev[i].lane == k && k != MD_LAY_DRUMS) { if (n0->ev[i].m < lo) lo = n0->ev[i].m; if (n0->ev[i].m > hi) hi = n0->ev[i].m; }
        if (hi - lo < 6) { lo -= 3; hi = lo + 6; }
        for (i = 0; i < n0->n; i++) {
            const MdNote *x = &n0->ev[i];
            int xx, ww, yy, hh = ROWH - 6 - 2;
            if (x->lane != k || x->rel < ls || x->rel >= ls + ll) continue;
            xx = TX + (x->rel - ls) * TW / ll;
            ww = (x->rel + (k == MD_LAY_DRUMS ? 1 : x->d) - ls) * TW / ll - (xx - TX);
            if (ww < 1) ww = 1;
            if (xx + ww > TX + TW) ww = TX + TW - xx;
            yy = k == MD_LAY_DRUMS ? y + 3 + drum_row(x->drum) * (hh - 1) / 5 : y + 3 + (hi - x->m) * (hh - 2) / (hi - lo);
            ui_fill(c, xx, yy, ww, 2, nc);
        }
        {   /* its effects, over the row's end: the way in (Right) when it's picked, and how many it has */
            int nf = fx_count(CP.ci, k);
            if (sel || nf) {
                char fs[16];
                snprintf(fs, sizeof fs, nf ? "FX %d" : "FX", nf);
                if (sel) strcat(fs, " " UI_RIGHT);
                eff_w = ui_text_w(F_B9B, fs) + 8;
                ui_round(c, W - 8 - eff_w, y + 3, eff_w, ROWH - 8, 2, nf ? ui_mix(col, C_PANEL, 70) : C_BG);
                ui_text(c, W - 4 - eff_w, y + 3 + lite_dy(F_B9B, ROWH - 8), F_B9B, nf ? C_DARK : C_GOLD, fs);
            }
        }
    }
    if (CP.ph_px >= 0 && lite_vis(c, CP.ph_px, ROW0, 1, ROWH * CP.nl))
        for (r = 0; r < CP.nl; r++) ui_fill(c, CP.ph_px, row_y(r) + 2, 1, ROWH - 6, C_CREAM);
}

static void draw_notes(UiCanvas *c, const CNotes *n0)
{
    char s[160];
    int lo = 0, hi = 0, i, b, ls = n0->sh.loop_start, ll = n0->sh.loop_len, rows, d;
    uint32_t col = LITE_PART[CP.lane].col;
    if (is_pitched()) pitch_range(n0, &lo, &hi);
    rows = is_pitched() ? hi - lo + 1 : 6;
    if (lite_vis(c, 0, GY - 2, W, GH + 4)) {
        ui_fill(c, GX, GY, GW, GH, ui_mix(C_BG, C_PANEL, 40));
        ui_rframe(c, GX - 1, GY - 1, GW + 2, GH + 2, 1, C_EDGE);
        for (i = 0; i < rows; i++) {   /* the rows: the buttons' own lit faintly; a label for each C (or drum) */
            int y = GY + i * GH / rows, h = (i + 1) * GH / rows - i * GH / rows, m = hi - i, lit = 0, k;
            if (is_pitched()) for (k = 0; k < 4; k++) lit |= button_note(k, &d) == m;
            else lit = CP.toms ? i >= 4 : i < 4;
            if (lit) ui_fill(c, GX, y, GW, h, ui_mix(C_GOLD, C_BG, 10));
            if (!is_pitched()) ui_text_right(c, GX - 4, y + lite_dy(F_B9M, h), F_B9M, lit ? C_CREAM : C_DIM, DRUM_ROW[i]);
            else if (m % 12 == 0 || rows <= 13) {
                if (rows > 13 || m % 12 == 0) { name_of(m, s, sizeof s); ui_text_right(c, GX - 4, y + lite_dy(F_B9M, h > 9 ? h : 9) - (h < 9 ? (9 - h) / 2 : 0), F_B9M, m % 12 == 0 ? C_DIM : C_FAINT, s); }
            }
        }
        for (b = 4; b < ll; b += 4) ui_fill(c, GX + b * GW / ll, GY, 1, GH, b % 16 ? ui_mix(C_EDGE, C_BG, 35) : C_EDGE);
        for (i = 0; i < n0->n; i++) {
            const MdNote *x = &n0->ev[i];
            int bx, by, bw, bh;
            if (x->lane != CP.lane || !note_box(n0, x, lo, hi, &bx, &by, &bw, &bh)) continue;
            ui_round(c, bx, by, bw, bh, bh > 4 && bw > 4 ? 1 : 0, col);
        }
        for (i = 0; i < NANIM; i++) {   /* a note popping in, or fading out */
            const Anim *a = &CP.anim[i];
            MdNote x;
            int bx, by, bw, bh, k2;
            double p;
            if (a->t0 <= 0 || a->lane != CP.lane) continue;
            memset(&x, 0, sizeof x);
            x.lane = a->lane; x.rel = a->rel; x.d = a->d; x.m = a->m; x.drum = a->drum;
            if (!note_box(n0, &x, lo, hi, &bx, &by, &bw, &bh)) continue;
            p = (CP.now - a->t0) / (a->fade ? FADE_S : POP_S);
            if (p >= 1 || p < 0) continue;
            if (a->fade) ui_round(c, bx, by, bw, bh, 0, ui_mix(col, ui_mix(C_BG, C_PANEL, 40), (int)lround(70 * (1 - p))));
            else {
                k2 = (int)lround(3 * (1 - p));
                ui_round(c, bx - k2, by - k2, bw + 2 * k2, bh + 2 * k2, 1, ui_mix(C_CREAM, col, (int)lround(80 * (1 - p))));
            }
        }
        {   /* the line: where the next note goes */
            int lx = GX + (CP.cur - ls) * GW / ll;
            ui_fill(c, lx, GY, 1, GH, C_AMBER);
            ui_fill(c, lx - 2, GY - 2, 5, 2, C_AMBER);
        }
        if (CP.ph_px >= 0) ui_fill(c, CP.ph_px, GY, 1, GH, C_CREAM);
    }
    /* what the buttons play at the line; then the second layer, lit while R1 is held */
    if (lite_vis(c, 4, ST_Y, W - 8, ST_H)) {
        int x = 9, o = 0;
        ui_round(c, 4, ST_Y, W - 8, ST_H, 3, CP.r1 ? C_PANEL : C_PANEL2);
        for (i = 0; i < 4; i++) {
            int m = button_note(i, &d);
            char nm[16];
            if (d >= 0) snprintf(nm, sizeof nm, "%s", d == MD_DRUM_TOM ? (m < 45 ? "low tom" : m < 50 ? "mid tom" : "high tom") : DRUM_ROW[drum_row(d)]);
            else name_of(m, nm, sizeof nm);
            snprintf(s, sizeof s, UI_EM "%s" UI_EN " %s", FACE_LAB[i], nm);
            x += lite_hint_item(c, x, ST_Y + 2, s, 1) + 8;
        }
        o = snprintf(s, sizeof s, "%s " UI_MID " bar %d.%d", LEN_NAME[CP.len], CP.cur / 16 + 1, CP.cur % 16 / 4 + 1);
        (void)o;
        ui_text_right(c, W - 9, ST_Y + lite_dy(F_B10S, ST_H), F_B10S, C_DIM, s);
    }
    if (lite_vis(c, 4, ST_Y + ST_H + 3, W - 8, ST_H)) {
        ui_round(c, 4, ST_Y + ST_H + 3, W - 8, ST_H, 3, CP.r1 ? C_PANEL2 : C_PANEL);
        if (CP.r1) ui_rframe(c, 4, ST_Y + ST_H + 3, W - 8, ST_H, 1, C_EDGE);
        lite_hint_item(c, 9, ST_Y + ST_H + 5, CP.r1 ? UI_EM "R1" UI_EN " held:" : UI_EM "R1" UI_EN " held:", 1);
        snprintf(s, sizeof s, UI_EM "Y" UI_EN " delete  " UI_EM "X" UI_EN " undo  " UI_EM UI_TRU UI_EN " copy  " UI_EM "A" UI_EN " paste  " UI_EM UI_TRD UI_EN " quantise  " UI_EM "B" UI_EN " back");
        if (CP.r1) lite_hint_item(c, 58, ST_Y + ST_H + 5, s, 1);
        else ui_text(c, 58, ST_Y + ST_H + 3 + lite_dy(F_B10S, ST_H), F_B10S, C_FAINT, "delete, undo, copy, paste, quantise, back");
    }
}

void comp_draw(UiCanvas *c)
{
    const CNotes *n0 = CP.ci >= 0 && CP.ci < g_ncn && g_cn[CP.ci].loaded ? &g_cn[CP.ci] : NULL;
    if (!n0 || CP.blank) {   /* the blank page: every part's row, empty, ready for A */
        char s[64];
        int k, b, bars = BLANK_BARS[CP.blank_len];
        if (lite_vis(c, 4, NM_Y, W - 8, NM_H)) {
            int x = 10;
            ui_round(c, 4, NM_Y, W - 8, NM_H, 3, C_PANEL2);
            ui_rframe(c, 4, NM_Y, W - 8, NM_H, 1, C_CREAM);
            x += ui_text(c, x, NM_Y + lite_dy(F_B13B, NM_H), F_B13B, C_CREAM, "New blank piece") + 4;
            if (CP.ncat) ui_text(c, x, NM_Y + lite_dy(F_B13B, NM_H), F_B13B, C_GOLD, UI_RIGHT);
            snprintf(s, sizeof s, UI_TRU UI_TRD " %d bar%s", bars, bars == 1 ? "" : "s");
            ui_text_right(c, W - 10, NM_Y + lite_dy(F_B10S, NM_H), F_B10S, C_GOLD, s);
        }
        for (k = 0; k < NPART; k++) {
            int y = row_y(k);
            if (!lite_vis(c, 4, y, W - 8, ROWH)) continue;
            ui_round(c, 4, y, W - 8, ROWH - 2, 3, C_PANEL);
            ui_round(c, 9, y + 4, 6, ROWH - 10, 1, ui_mix(LITE_PART[k].col, C_PANEL, 60));
            ui_text(c, 19, y + lite_dy(F_B10S, ROWH - 2), F_B10S, C_DIM, LITE_PART[k].name);
            ui_fill(c, TX, y + 2, TW, ROWH - 6, ui_mix(C_BG, C_PANEL, 50));
            for (b = 1; b < bars; b++) ui_fill(c, TX + b * TW / bars, y + 2, 1, ROWH - 6, C_EDGE);
        }
        if (lite_vis(c, 4, row_y(NPART), W - 8, ROWH))
            ui_text(c, 10, row_y(NPART) + 1, F_B9M, C_FAINT, "A makes it, then A on a part writes its notes.");
        return;
    }
    draw_name(c, n0);
    if (CP.edit) draw_notes(c, n0); else draw_rows(c, n0);
}

const char *comp_hints(char *h, size_t n)
{
    if (CP.blank || CP.ci < 0) {
        if (CP.ncat) snprintf(h, n, UI_EM "A" UI_EN " make it|" UI_EM UI_TRU UI_TRD UI_EN " length|" UI_EM UI_TRR UI_EN " your catches|" UI_EM "L1" UI_EN " held: screens");
        else snprintf(h, n, UI_EM "A" UI_EN " make it|" UI_EM UI_TRU UI_TRD UI_EN " length|" UI_EM "L1" UI_EN " held: screens|" UI_EM "Select" UI_EN " help");
    }
    else if (CP.edit && CP.r1) snprintf(h, n, UI_EM "Y" UI_EN " delete|" UI_EM "X" UI_EN " undo|" UI_EM "A" UI_EN " paste|" UI_EM "B" UI_EN " back");
    else if (CP.edit) snprintf(h, n, UI_EM "B" UI_EN UI_EM "Y" UI_EN UI_EM "X" UI_EN UI_EM "A" UI_EN " notes|" UI_EM UI_TRL UI_TRR UI_EN " move|" UI_EM "R1" UI_EN " more|" UI_EM "Start" UI_EN " %s", CP.listen ? "stop" : "play");
    else if (CP.sel == 0) snprintf(h, n, UI_EM UI_TRL UI_TRR UI_EN " catch|" UI_EM UI_TRD UI_EN " parts|" UI_EM "Start" UI_EN " %s|" UI_EM "R1" UI_EN " catch", CP.listen ? "stop" : "play");
    else snprintf(h, n, UI_EM "Y" UI_EN " alone|" UI_EM "X" UI_EN " %s|" UI_EM "A" UI_EN " notes|" UI_EM UI_TRR UI_EN " effects|" UI_EM "Start" UI_EN " %s",
                  CP.keep >> CP.lanes[CP.sel - 1] & 1 ? "leave out" : "back in", CP.listen ? "stop" : "play");
    return h;
}

int comp_current(void) { return CP.blank ? -1 : CP.ci; }

int comp_part_notes(int ci, int lane, MdNote *out, int max, int *loop_start, int *loop_len)
{
    CNotes *c = cn(ci);
    int i, n = 0;
    if (!c) return 0;
    for (i = 0; i < c->n && n < max; i++) if (c->ev[i].lane == lane) out[n++] = c->ev[i];
    *loop_start = c->sh.loop_start; *loop_len = c->sh.loop_len;
    return n;
}

int comp_kept_notes(int ci, MdNote *out, int max, int *loop_start, int *loop_len)
{
    CNotes *c = cn(ci);
    MdCatchInfo inf;
    int i, n = 0;
    if (!c || !lite_song() || !md_song_catch(lite_song(), ci, &inf)) return 0;
    for (i = 0; i < c->n && n < max; i++) if (inf.keep >> c->ev[i].lane & 1) out[n++] = c->ev[i];
    *loop_start = c->sh.loop_start; *loop_len = c->sh.loop_len;
    return n;
}

/* another song opened: what Lite held for the old one's catches goes, and the newest catch is shown */
void comp_reload(void)
{
    int i;
    comp_stop();
    CP.listen = 0;
    for (i = 0; i < g_ncn; i++) { free(g_cn[i].ev); g_cn[i].ev = NULL; g_cn[i].loaded = 0; g_cn[i].n = 0; }
    CP.sel = 0; CP.edit = 0;
    list_refresh();
    show(CP.ncat ? CP.list[0] : -1);
}

void comp_free(void)
{
    int i;
    undo_clear();
    for (i = 0; i < g_ncn; i++) free(g_cn[i].ev);
    free(g_cn);
    g_cn = NULL; g_ncn = 0;
}
