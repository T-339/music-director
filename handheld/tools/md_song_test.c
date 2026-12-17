/* md_song_test.c: checks the song calls the handheld's screens use (pad and catch details, stars, moving pads,
 * a pad's settings, play now, stop all pads, playing a catch alone, recording pads into a section).
 *
 *   md_song_test backup.json [saved.json]
 * Prints one line per check and exits 1 if any fails. With saved.json it also writes the backup with this test's
 * changes there (pads a and b swapped, the first catch's stars, a pad's settings, a recorded section) for
 * tools/save_check.js and tools/phone_load_check.js. */
#include "md_core.h"
#include "md_song.h"
#include "md_json.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
static int tempo_set_ok(const MdSong *s) { MdSettings st; md_song_settings(s, &st); return st.bpm == 97; }
#define CHECK(cond, ...) do { checks++; if (cond) { printf("ok    "); } else { fails++; printf("FAIL  "); } printf(__VA_ARGS__); printf("\n"); } while (0)

static char *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    char *buf;
    long n;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    buf = (char *)malloc((size_t)n + 1);
    if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); buf = NULL; }
    fclose(f);
    if (buf) { buf[n] = 0; *len = (size_t)n; }
    return buf;
}

static MdEngine *E;
static MdPlayer *P;

/* play for a while; returns the loudness (RMS) of what played */
static double play(double seconds)
{
    static float buf[2 * 512];
    long frames = (long)(seconds * 44100), done = 0;
    double sum = 0;
    while (done < frames) {
        int n = frames - done > 512 ? 512 : (int)(frames - done), i;
        md_player_run(P, md_time(E) + 0.25);
        md_render(E, buf, n);
        for (i = 0; i < 2 * n; i++) sum += (double)buf[i] * buf[i];
        done += n;
    }
    return sqrt(sum / (2.0 * (double)frames));
}

static MdPlayerState state(void) { MdPlayerState s; md_player_state(P, &s); return s; }

/* Build 3.3: Fit (a pad made to fit another), catches made on the handheld saved by id, "Put the original back",
   and composing (a scratch catch played alone, saved to a free pad, a note played now) */
static const char TUNE[] = "{\"id\":\"\",\"name\":\"Test tune\",\"bars\":1,\"key\":9,\"scale\":\"aeolian\",\"bpm\":120,\"chords\":[\"Am\"],"
    "\"layers\":{\"bass\":[{\"lane\":\"bass\",\"kind\":\"bass\",\"m\":45,\"d\":4,\"v\":1,\"style\":\"grit\",\"rel\":0},"
    "{\"lane\":\"bass\",\"kind\":\"bass\",\"m\":52,\"d\":4,\"v\":1,\"style\":\"grit\",\"rel\":8}],"
    "\"drums\":[{\"lane\":\"drums\",\"kind\":\"kick\",\"m\":0,\"d\":1,\"v\":0.9,\"kit\":\"tight\",\"rel\":0},"
    "{\"lane\":\"drums\",\"kind\":\"snare\",\"m\":0,\"d\":1,\"v\":0.85,\"kit\":\"tight\",\"rel\":4}]}}";
/* Build 5.1: the Band screen's settings saved for the phone (st.inten, st.brain, st.feel, st.mix), nothing else changed */
static const MdJson *st_of(const MdJson *root, MdJson **own)
{
    const char *t = md_json_str(md_json_get(md_json_get(root, "data"), "music-director"));
    *own = t ? md_json_parse(t, strlen(t), NULL, 0) : NULL;
    return *own;
}
static void build51(const char *text, size_t len)
{
    char err[200];
    MdSong *S = md_song_load(text, len, err, sizeof err), *S2;
    MdBandSet bs, b0;
    MdJson *r0, *r1, *s0o, *s1o;
    const MdJson *s0, *s1, *c, *f;
    char *t2, *t3;
    size_t n2, n3;
    int same = 1, others = 1;
    if (!S) { CHECK(0, "Build 5.1: the backup loads (%s)", err); return; }
    E = md_create(44100, 32, 7);
    P = md_player_new(E, S, 7);
    md_band_get(md_player_band_get(P), &bs);
    b0 = bs;
    CHECK(md_song_set_band(S, &bs) == 0 && md_song_changes(S) == 0, "the band's settings untouched: nothing new to save");
    bs.inten = 0.35f; bs.groove = 3; bs.swing = 0.5f; bs.human = 0.3f; bs.fills = 0.75f; bs.brain = !bs.brain; bs.mix[MD_LAY_GUITAR] = 0.25f;
    CHECK(md_song_set_band(S, &bs) == 1 && md_song_changes(S) > 0, "changed on the Band screen: something to save");
    t2 = md_song_save(S, text, len, 0, &n2, err, sizeof err);
    CHECK(t2 != NULL, "and it saves (%s)", t2 ? "ok" : err);
    if (!t2) goto out;
    r0 = md_json_parse(text, len, NULL, 0); r1 = md_json_parse(t2, n2, NULL, 0);
    s0 = st_of(r0, &s0o); s1 = st_of(r1, &s1o);
    f = md_json_get(s1, "feel");
    CHECK(s1 && md_json_get(s1, "inten") && md_json_get(s1, "inten")->num == 0.35 && f && md_json_str(md_json_get(f, "groove")) &&
          !strcmp(md_json_str(md_json_get(f, "groove")), "swung") && md_json_get(f, "swing")->num == 0.5 && md_json_get(f, "human")->num == 0.3 &&
          md_json_get(f, "fills")->num == 0.75 && md_json_get(md_json_get(s1, "mix"), "guitar")->num == 0.25 &&
          (md_json_get(s1, "brain") ? md_json_get(s1, "brain")->type == MDJ_TRUE : 1) == !!bs.brain,
          "the phone's settings have them: energy 0.35, Swung, feel 0.3 and 0.75, guitar level 0.25, band brain %s", bs.brain ? "on" : "off");
    {   /* every other setting as it was, in its place; the other parts of the backup as they were */
        const MdJson *a, *b;
        for (a = s0 ? s0->child : NULL, b = s1 ? s1->child : NULL; a && b; a = a->next, b = b->next) {
            char *x, *y;
            size_t nx, ny;
            if (!a->key || !b->key || strcmp(a->key, b->key)) { same = 0; break; }
            if (!strcmp(a->key, "inten") || !strcmp(a->key, "brain") || !strcmp(a->key, "feel") || !strcmp(a->key, "mix")) continue;
            x = md_json_write(a, &nx); y = md_json_write(b, &ny);
            if (!x || !y || nx != ny || memcmp(x, y, nx)) same = 0;
            free(x); free(y);
        }
        if ((a == NULL) != (b == NULL) && !(a == NULL && b && !strcmp(b->key, "brain") && !b->next)) same = 0;
        for (c = md_json_get(r0, "data") ? md_json_get(r0, "data")->child : NULL; c; c = c->next) {
            const MdJson *d = md_json_get(md_json_get(r1, "data"), c->key);
            if (!strcmp(c->key, "music-director")) continue;
            if (!d || !md_json_str(c) || !md_json_str(d) || strcmp(md_json_str(c), md_json_str(d))) others = 0;
        }
    }
    CHECK(same, "every other phone setting as it was, in the same order");
    CHECK(others, "and the rest of the backup (pads, catches, song) untouched");
    md_json_free(s0o); md_json_free(s1o); md_json_free(r0); md_json_free(r1);
    S2 = md_song_load(t2, n2, err, sizeof err);
    CHECK(S2 != NULL, "the save loads again");
    if (S2) {
        const MdBandSet *g = md_song_band(S2);
        CHECK(g->inten == 0.35f && g->groove == 3 && g->swing == 0.5f && g->human == 0.3f && g->fills == 0.75f && g->brain == bs.brain &&
              g->mix[MD_LAY_GUITAR] == 0.25f && g->mix[MD_LAY_DRUMS] == b0.mix[MD_LAY_DRUMS], "with the band's settings as they were left");
        t3 = md_song_save(S2, t2, n2, 0, &n3, err, sizeof err);
        CHECK(t3 && n3 == n2 && !memcmp(t3, t2, n2), "and saving it again changes nothing");
        free(t3);
        md_song_free(S2);
    }
    free(t2);
out:
    md_player_free(P); md_destroy(E); P = NULL; E = NULL;
    md_song_free(S);
}

/* the same sound, field by field (the names' unused ends can differ) */
static int snd_same(const MdSound *a, const MdSound *b, char *why, size_t n)
{
    int i;
    #define F(x) if (a->x != b->x) { snprintf(why, n, #x " %g/%g", (double)a->x, (double)b->x); return 0; }
    #define S_(x) if (strcmp(a->x, b->x)) { snprintf(why, n, #x " %s/%s", a->x, b->x); return 0; }
    F(reverb) F(delay) F(feedback) F(drive) F(sidechain) F(width) F(warmth) F(gate) F(nleads)
    S_(kit) S_(bass) S_(pad) S_(arp) S_(ac) S_(rhythm) S_(tone)
    for (i = 0; i < a->nleads; i++) S_(leads[i])
    for (i = 0; i < 8; i++) { F(lay[i].low) F(lay[i].mid) F(lay[i].high) F(lay[i].tone) F(lay[i].res) F(lay[i].drive) F(lay[i].reverb) F(lay[i].delay) F(lay[i].pan) }
    #undef F
    #undef S_
    return 1;
}

/* Build 5.4: the band's sounds and effects (Part sound, Band effects) saved in the phone's places */
static void build54(const char *text, size_t len)
{
    char err[200];
    MdSong *S = md_song_load(text, len, err, sizeof err), *S2;
    MdSound o, n, g;
    MdJson *r1, *s1o;
    const MdJson *s1, *lf, *ld;
    char *t2, *t3;
    size_t n2, n3;
    if (!S) { CHECK(0, "Build 5.4: the backup loads (%s)", err); return; }
    E = md_create(44100, 32, 7);
    P = md_player_new(E, S, 7);
    md_song_sound(S, &o);
    n = o;
    CHECK(md_song_set_sound(S, &n) == 0 && md_song_changes(S) == 0, "the band's sounds untouched: nothing new to save");
    n.reverb = 0.2f; n.gate = 0; n.sidechain = 0.25f;
    n.lay[MD_LAY_LEAD].reverb = 0; n.lay[MD_LAY_LEAD].high = -6;
    snprintf(n.arp, sizeof n.arp, "pluck"); snprintf(n.pad, sizeof n.pad, "strings"); snprintf(n.tone, sizeof n.tone, "gm:29");
    n.nleads = 2; snprintf(n.leads[0], sizeof n.leads[0], "brass"); snprintf(n.leads[1], sizeof n.leads[1], "gm:73");
    CHECK(md_song_set_sound(S, &n) == 1 && md_song_changes(S) > 0, "changed on Part sound and Band effects: something to save");
    md_player_sound(P, S);
    {
        MdBandSet b;
        md_band_get(md_player_band_get(P), &b);
        CHECK(md_settings(E)->reverb == 0.2f && !md_settings(E)->gate && md_settings(E)->sidechain == 0.25f && b.nleads == 2 &&
              !strcmp(b.leads[1], "gm:73") && b.arp_inst == md_inst_from_name("pluck"), "and the band plays them now");
    }
    t2 = md_song_save(S, text, len, 0, &n2, err, sizeof err);
    CHECK(t2 != NULL, "and it saves (%s)", t2 ? "ok" : err);
    if (!t2) goto out;
    r1 = md_json_parse(t2, n2, NULL, 0);
    s1 = st_of(r1, &s1o);
    lf = md_json_get(md_json_get(s1, "layFx"), "lead");
    ld = md_json_get(s1, "leads");
    CHECK(s1 && md_json_get(md_json_get(s1, "fx"), "reverb")->num == 0.2 && md_json_get(s1, "gate")->type == MDJ_FALSE &&
          lf && md_json_get(lf, "reverb")->num == 0 && md_json_get(lf, "high")->num == -6 &&
          !strcmp(md_json_str(md_json_get(s1, "arpInst")), "pluck") && !strcmp(md_json_str(md_json_get(s1, "padInst")), "strings") &&
          !strcmp(md_json_str(md_json_get(s1, "gtrTone")), "gm:29") && ld && md_json_truthy(md_json_get(ld, "brass")) &&
          md_json_truthy(md_json_get(ld, "gm:73")) && !md_json_truthy(md_json_get(ld, "synth")),
          "the phone's settings have them: reverb 0.2, gated reverb off, lead's reverb off and treble -6, pluck arp, strings pad, leads brass and gm:73");
    md_json_free(s1o); md_json_free(r1);
    S2 = md_song_load(t2, n2, err, sizeof err);
    CHECK(S2 != NULL, "the save loads again");
    if (S2) {
        char why[80] = "";
        md_song_sound(S2, &g);
        CHECK(snd_same(&g, &n, why, sizeof why), "with the band's sounds as they were left%s%s", why[0] ? ": " : "", why);
        t3 = md_song_save(S2, t2, n2, 0, &n3, err, sizeof err);
        CHECK(t3 && n3 == n2 && !memcmp(t3, t2, n2), "and saving it again changes nothing");
        free(t3);
        md_song_free(S2);
    }
    free(t2);
out:
    md_player_free(P); md_destroy(E); P = NULL; E = NULL;
    md_song_free(S);
}

/* Build 5.5: the drum machine (start with the intro, verses, a fill, the ending), recorded into a section, and the
   song's drum style saved */
static void build55(const char *text, size_t len)
{
    char err[200], sec = 0, *t2;
    MdSong *S = md_song_load(text, len, err, sizeof err), *S2;
    MdDrumState d;
    MdSongInfo inf;
    double bar, loud;
    size_t n2;
    int k, saw_fill = 0, style, kit, rb;
    if (!S) { CHECK(0, "Build 5.5: the backup loads (%s)", err); return; }
    E = md_create(44100, 32, 7);
    P = md_player_new(E, S, 7);
    md_song_info(S, &inf);
    bar = 16 * 60.0 / inf.bpm / 4;
    md_player_dm_start(P, MD_DM_A);
    play(0.05);
    md_player_dm_state(P, &d);
    CHECK(d.on && d.intro && (d.part == MD_DM_INTRO || d.starts_in > 0), "the drum machine starts, with its intro (part %d)", d.part);
    loud = play(bar * 4);
    md_player_dm_state(P, &d);
    CHECK(loud > 0.003 && d.part == MD_DM_A, "and plays: Verse A after the intro (level %.3f)", loud);
    md_player_dm_verse(P, MD_DM_B);
    md_player_dm_state(P, &d);
    CHECK(d.queued == MD_DMQ_FILL && d.verse == MD_DM_B, "Verse B: a fill first");
    for (k = 0; k < 8; k++) { play(bar / 4); md_player_dm_state(P, &d); if (d.part == MD_DM_FILL_B) saw_fill = 1; }
    md_player_dm_state(P, &d);
    CHECK(saw_fill && d.part == MD_DM_B, "the fill, then Verse B");
    md_player_dm_end(P);
    play(bar * 6);
    md_player_dm_state(P, &d);
    CHECK(!d.on && !state().running, "Ending, then it stops (and the clock with it)");
    /* recorded into a new section with a pad */
    for (sec = 'A'; sec <= 'H' && strchr(inf.sections, sec); sec++) {}
    if (sec > 'H') { CHECK(0, "a free section to record into"); goto out; }
    md_song_set_rec_loops(S, 0);
    md_player_dm_options(P, 0, 1);
    md_player_record(P, sec);
    md_player_dm_start(P, MD_DM_A);
    play(bar * 3.2);
    CHECK(state().recording == 2 && state().rec_bars >= 2, "recording takes the drum machine's bars (%d)", state().rec_bars);
    rb = md_player_record_stop(P, S);
    md_player_dm_stop(P, 1);
    CHECK(rb >= 2, "and keeps them (%d bars into %c)", rb, sec);
    md_player_stop(P);
    md_player_section(P, sec, 0);
    loud = play(bar * 2);
    CHECK(loud > 0.003, "the section plays its drums (level %.3f)", loud);
    md_player_stop(P);
    /* Build 6.4: the drum machine's own volume, on its recorded bars too */
    {
        double half, none;
        CHECK(md_song_set_drum_vol(S, 0.5f) == 1 && md_song_drum_vol(S) == 0.5f, "the drum machine's volume set to 50%%");
        md_player_section(P, sec, 0);
        half = play(bar * 2);
        md_player_stop(P);
        md_song_set_drum_vol(S, 0);
        play(bar * 2);   /* let the last bars' tails die away */
        md_player_section(P, sec, 0);
        none = play(bar * 2);
        md_player_stop(P);
        CHECK(half < loud * 0.8 && half > loud * 0.2 && none < loud * 0.05, "its recorded bars play quieter at 50%% (%.3f) and silent at 0 (%.4f)", half, none);
        CHECK(md_song_set_drum_vol(S, 1.234f) == 1 && fabsf(md_song_drum_vol(S) - 1.25f) < 0.001f, "to the nearest 5%% (1.25)");
    }
    /* Build 6.5: the drums under the song, off (Master's row): the band path's drums meter, bars 2 to 5 of the song */
    {
        float with = 0, without = 0;
        int pass, k2;
        md_song_set_drum_vol(S, 1);
        md_song_info(S, &inf);
        for (pass = 0; pass < 2; pass++) {
            float mt[MD_METERS], *peak = pass ? &without : &with;
            if (pass) CHECK(md_song_set_drums_on(S, 0) == 1 && !md_song_drums_on(S) && md_song_set_drums_on(S, 0) == 0, "the drums under the song turned off");
            md_player_song(P, 0);
            play(bar * 2);
            md_player_meters(P, mt);
            for (k2 = 0; k2 < 16; k2++) { play(bar / 4); md_player_meters(P, mt); if (mt[MD_METER_LAY + MD_LAY_DRUMS] > *peak) *peak = mt[MD_METER_LAY + MD_LAY_DRUMS]; }
            md_player_stop(P); play(bar * 2);
        }
        {
            MdSongInfo off;
            md_song_info(S, &off);
            CHECK(inf.song_bars > off.song_bars, "the song loses the drums' intro and ending (%d bars, was %d)", off.song_bars, inf.song_bars);
        }
        if (without > 0.01f)   /* (sections with drums of their own, recorded from the drum machine, play on, as they should) */
            CHECK(1, "the song (%s): its sections' own recorded drums play on (%.3f), so nothing more to hear", inf.order, without);
        else CHECK(inf.order[0] && with > 0.01f, "the song (%s) plays without them (drums %.3f, were %.3f)", inf.order, without, with);
        md_song_set_drum_vol(S, 1.25f);
    }
    /* the style, saved */
    md_song_drums(S, &style, &kit);
    CHECK(md_song_set_drums(S, (style + 3) % md_drum_styles(), 2) == 1, "the drum style changed to %s, heavy kit", md_drum_style_name((style + 3) % md_drum_styles()));
    t2 = md_song_save(S, text, len, 0, &n2, err, sizeof err);
    CHECK(t2 != NULL, "and it saves (%s)", t2 ? "ok" : err);
    if (t2 && (S2 = md_song_load(t2, n2, err, sizeof err))) {
        int st2, k2;
        MdSongInfo i2;
        md_song_drums(S2, &st2, &k2);
        md_song_info(S2, &i2);
        CHECK(st2 == (style + 3) % md_drum_styles() && k2 == 2 && strchr(i2.sections, sec), "it loads back with the style, the kit and section %c", sec);
        CHECK(fabsf(md_song_drum_vol(S2) - 1.25f) < 0.001f, "and the drum machine's volume (%.2f)", md_song_drum_vol(S2));
        CHECK(!md_song_drums_on(S2), "and the drums under the song left off");
        md_song_free(S2);
    } else CHECK(0, "the save loads back (%s)", err);
    free(t2);
out:
    md_player_free(P); md_destroy(E); P = NULL; E = NULL;
    md_song_free(S);
}

/* Build 5.6: a pad's notes edited in Compose, and written over the pad (the original kept) */
static int notes_same(const MdNote *a, int na, const MdNote *b, int nb)
{
    int i, j, used[4096];
    if (na != nb || na > 4096) return 0;
    memset(used, 0, sizeof(int) * (size_t)na);
    for (i = 0; i < na; i++) {   /* the same notes, in any order */
        for (j = 0; j < nb; j++) if (!used[j] && a[i].lane == b[j].lane && a[i].rel == b[j].rel && a[i].m == b[j].m && a[i].d == b[j].d && a[i].drum == b[j].drum) break;
        if (j == nb) return 0;
        used[j] = 1;
    }
    return 1;
}
/* Lite's Compose (FX.1): a catch's notes rewritten in place, kept with the song, its effects kept; a blank piece
   (every part empty) made, written in, saved, loaded and written again */
static const char BLANK[] = "{\"name\":\"Blank 1\",\"bars\":2,\"key\":9,\"scale\":\"aeolian\",\"bpm\":100,\"chords\":[\"A\",\"F\"],"
    "\"layers\":{\"drums\":[],\"bass\":[],\"pad\":[],\"arp\":[],\"guitar\":[],\"lead\":[],\"rise\":[],\"acoustic\":[]},"
    "\"keep\":{\"drums\":true,\"bass\":true,\"pad\":true,\"arp\":true,\"guitar\":true,\"lead\":true,\"rise\":true,\"acoustic\":true},"
    "\"stars\":0,\"loopStart\":0,\"loopLen\":32}";
/* Build 6.6: effects on the composition being listened to (Compose's and Edit notes' Effects, not yet saved) */
static void scratch_fx(const char *text, size_t len)
{
    char err[200];
    MdSong *S = md_song_load(text, len, err, sizeof err);
    MdFxChain fx, got, cat0, cat1;
    unsigned ch0;
    if (!S) { CHECK(0, "6.6: the backup loads (%s)", err); return; }
    md_fx_chain_init(&fx);
    fx.n = 2; fx.slot[0].type = MD_FX_ECHO; fx.slot[0].p[0] = 0.6f; fx.slot[0].p[1] = 0.3f; fx.slot[0].p[2] = 0.5f;
    fx.slot[1].type = MD_FX_HALL; fx.slot[1].p[0] = 0.4f; fx.slot[1].p[1] = 0.5f; fx.slot[1].p[2] = 0.5f; fx.level = 1.2f;
    CHECK(md_song_set_catch_fx(S, MD_SCRATCH, MD_LAY_BASS, &fx) == -1, "6.6: no composition being listened to, so nothing to put effects on");
    md_song_catch_fx(S, 0, MD_LAY_BASS, &cat0);
    CHECK(md_song_scratch(S, BLANK, strlen(BLANK)) == 0, "6.6: a blank composition to listen to");
    ch0 = md_song_changes(S);
    CHECK(md_song_set_catch_fx(S, MD_SCRATCH, MD_LAY_BASS, &fx) == 0 && md_song_catch_fx(S, MD_SCRATCH, MD_LAY_BASS, &got) == 1
          && got.n == 2 && got.slot[0].type == MD_FX_ECHO && got.slot[1].type == MD_FX_HALL && got.level > 1.19f && got.level < 1.21f,
          "6.6: an echo and a hall on the composition's bass, heard as it is written");
    md_song_catch_fx(S, 0, MD_LAY_BASS, &cat1);
    CHECK(md_song_changes(S) == ch0 && cat1.n == cat0.n, "6.6: nothing to save from that, and catch 1 left as it was");
    md_song_scratch(S, BLANK, strlen(BLANK));
    CHECK(md_song_catch_fx(S, MD_SCRATCH, MD_LAY_BASS, &got) == 0, "6.6: a new version of the composition starts dry (the screen puts them back)");
    md_song_scratch_drop(S);
    md_song_free(S);
}

static void lite_notes(const char *text, size_t len)
{
    char err[200], nm0[64], *t0 = NULL, *t2 = NULL, *t3 = NULL;
    MdSong *S = md_song_load(text, len, err, sizeof err), *S2 = NULL, *S3 = NULL;
    static MdNote a[4096], b[4096], c[4096];
    MdCatchShape sh, sh2;
    MdCatchInfo ci, ci2;
    MdFxChain fx, fx2;
    int na, nb, nc, i, del = -1, pad = -1, bl, n0, lane = MD_LAY_BASS, bm = 45;
    int had_dr = 0;   /* a catch with no drums can't have them left out: the new kick is its first drum part */
    size_t n0t = 0, n2, n3;
    if (!S) { CHECK(0, "FX.1: the backup loads (%s)", err); return; }
    md_song_set_clock(S, 11);
    n0 = md_song_catches(S);
    na = md_song_catch_notes(S, 0, a, 4096, &sh);
    md_song_catch(S, 0, &ci);
    snprintf(nm0, sizeof nm0, "%s", ci.name ? ci.name : "");   /* (the song owns the name: gone once rewritten) */
    if (na <= 0 || na >= 4090) { CHECK(0, "FX.1: catch 1 has notes (%d)", na); md_song_free(S); return; }
    for (i = 0; i < na; i++) if (a[i].lane != MD_LAY_DRUMS) { lane = a[i].lane; break; }
    for (i = 0; i < na; i++) if (a[i].lane == MD_LAY_DRUMS) had_dr = 1;
    memset(&fx, 0, sizeof fx);
    fx.n = 1; fx.slot[0].type = MD_FX_CHORUS; fx.slot[0].p[0] = 0.5f; fx.slot[0].p[1] = 0.4f; fx.slot[0].p[2] = 0.5f; fx.level = 0.9f;
    CHECK(md_song_set_catch_fx(S, 0, lane, &fx) == 0, "catch 1 (\"%s\"): a chorus on its %s", ci.name, md_layer_name((MdLayer)lane));
    /* the drums left out and saved first: rewriting the notes leaves them out still */
    md_song_set_keep(S, 0, MD_LAY_DRUMS, 0);
    t0 = md_song_save(S, text, len, 0, &n0t, err, sizeof err);
    if (t0) md_song_saved(S);
    CHECK(t0 != NULL, "the drums left out, saved");
    if (!t0) { md_song_free(S); return; }
    memcpy(b, a, sizeof(MdNote) * (size_t)na); nb = na;
    for (i = 0; i < nb; i++) if (b[i].lane != MD_LAY_DRUMS) { del = i; break; }
    if (del >= 0) b[del] = b[--nb];
    b[nb].lane = MD_LAY_DRUMS; b[nb].rel = 3; b[nb].m = 0; b[nb].d = 1; b[nb].drum = MD_DRUM_KICK; b[nb].src = -1; nb++;
    CHECK(md_song_set_catch_notes(S, 0, b, nb, sh.loop_start, sh.loop_len) == 0, "its notes rewritten: %d notes (one out, a kick in)", nb);
    nc = md_song_catch_notes(S, 0, c, 4096, &sh2);
    md_song_catch(S, 0, &ci2);
    CHECK(notes_same(b, nb, c, nc) && md_song_catches(S) == n0 && !strcmp(nm0, ci2.name) && md_song_catch_fx(S, 0, lane, &fx2) == 1 && fx2.n == 1 && fx2.slot[0].type == MD_FX_CHORUS
          && (!had_dr || !(ci2.keep >> MD_LAY_DRUMS & 1)),
          "the same catch (\"%s\", %d on the shelf), the new notes, its chorus still on, %s", ci2.name, md_song_catches(S),
          had_dr ? "the drums still left out" : "(it had no drums to leave out)");
    /* a blank piece */
    bl = md_song_add_catch(S, NULL, BLANK, sizeof BLANK - 1, &pad);
    nc = bl >= 0 ? md_song_catch_notes(S, bl, c, 4096, &sh2) : -1;
    CHECK(bl >= 0 && nc == 0 && sh2.bars == 2 && sh2.loop_len == 32, "a blank piece: catch %d, %d notes, %d bars", bl + 1, nc, sh2.bars);
    if (pad >= 0) md_song_empty_pad(S, pad);
    nb = 0;
    b[nb].lane = MD_LAY_DRUMS; b[nb].rel = 0; b[nb].m = 0; b[nb].d = 1; b[nb].drum = MD_DRUM_KICK; b[nb].src = -1; nb++;
    b[nb].lane = MD_LAY_DRUMS; b[nb].rel = 4; b[nb].m = 0; b[nb].d = 1; b[nb].drum = MD_DRUM_SNARE; b[nb].src = -1; nb++;
    b[nb].lane = MD_LAY_BASS; b[nb].rel = 16; b[nb].m = bm; b[nb].d = 4; b[nb].drum = -1; b[nb].src = -1; nb++;
    CHECK(bl >= 0 && md_song_set_catch_notes(S, bl, b, nb, 0, 32) == 0, "written in: a kick, a snare and a bass note");
    nc = bl >= 0 ? md_song_catch_notes(S, bl, c, 4096, &sh2) : -1;
    CHECK(notes_same(b, nb, c, nc), "it has them (%d notes)", nc);
    t2 = md_song_save(S, t0, n0t, 0, &n2, err, sizeof err);
    CHECK(t2 != NULL, "it saves (%s)", t2 ? "ok" : err);
    if (t2 && (S2 = md_song_load(t2, n2, err, sizeof err))) {
        int k, b2 = -1, o2 = -1;
        for (k = 0; k < md_song_catches(S2); k++) if (md_song_catch(S2, k, &ci2) && ci2.name) {
            if (!strcmp(ci2.name, "Blank 1")) b2 = k;
            else if (o2 < 0 && !strcmp(ci2.name, nm0)) o2 = k;   /* (the first: the demo's catches share a name) */
        }
        nc = o2 >= 0 ? md_song_catch_notes(S2, o2, c, 4096, &sh2) : -1;
        na = md_song_catch_notes(S, 0, a, 4096, &sh);
        CHECK(o2 >= 0 && notes_same(a, na, c, nc) && md_song_catch_fx(S2, o2, lane, &fx2) == 1 && fx2.n == 1 && fx2.slot[0].type == MD_FX_CHORUS
              && md_song_catch(S2, o2, &ci2) && (!had_dr || !(ci2.keep >> MD_LAY_DRUMS & 1)),
              "loaded back: \"%s\" with its new notes (%d), its chorus%s", nm0, nc, had_dr ? ", the drums left out" : "");
        nc = b2 >= 0 ? md_song_catch_notes(S2, b2, c, 4096, &sh2) : -1;
        CHECK(b2 >= 0 && notes_same(b, nb, c, nc), "and Blank 1 with its %d notes", nc);
        /* written again, now that it came from the file */
        b[nb].lane = MD_LAY_DRUMS; b[nb].rel = 8; b[nb].m = 0; b[nb].d = 1; b[nb].drum = MD_DRUM_HAT; b[nb].src = -1; nb++;
        CHECK(b2 >= 0 && md_song_set_catch_notes(S2, b2, b, nb, 0, 16) == 0, "loaded, written again: a hat in, the loop bar 1");
        t3 = md_song_save(S2, t2, n2, 0, &n3, err, sizeof err);
        if (t3 && (S3 = md_song_load(t3, n3, err, sizeof err))) {
            int b3 = -1;
            for (k = 0; k < md_song_catches(S3); k++) if (md_song_catch(S3, k, &ci2) && ci2.name && !strcmp(ci2.name, "Blank 1")) b3 = k;
            nc = b3 >= 0 ? md_song_catch_notes(S3, b3, c, 4096, &sh2) : -1;
            CHECK(b3 >= 0 && notes_same(b, nb, c, nc) && sh2.loop_start == 0 && sh2.loop_len == 16 && md_song_catches(S3) == md_song_catches(S2),
                  "saved and loaded again: %d notes, the loop %d steps, %d catches", nc, sh2.loop_len, md_song_catches(S3));
        } else CHECK(0, "the second save loads back (%s)", err);
    } else CHECK(0, "the save loads back (%s)", err);
    free(t0); free(t2); free(t3);
    if (S3) md_song_free(S3);
    if (S2) md_song_free(S2);
    md_song_free(S);
}
static void build56(const char *text, size_t len)
{
    char err[200], *t2;
    MdSong *S = md_song_load(text, len, err, sizeof err), *S2;
    static MdNote a[4096], b[4096], c[4096];
    MdCatchShape sh, sh2;
    MdPadInfo pi;
    MdCatchInfo ci;
    int pad = -1, src, na, nb, nc, e1, e2, i, del = -1, bass = 0, bm = 48;
    size_t n2;
    double loud;
    if (!S) { CHECK(0, "Build 5.6: the backup loads (%s)", err); return; }
    md_song_set_clock(S, 9);
    E = md_create(44100, 32, 7);
    P = md_player_new(E, S, 7);
    for (i = 0; i < 16 && pad < 0; i++) if (md_song_pad(S, i, &pi) && md_song_catch(S, pi.catch_index, &ci) && ci.bars >= 2) pad = i;
    if (pad < 0) { printf("      (Build 5.6 checks need a pad with a catch of 2 bars or more)\n"); goto out; }
    md_song_pad(S, pad, &pi); src = pi.catch_index;
    na = md_song_catch_notes(S, src, a, 4096, &sh);
    CHECK(na > 0 && na <= 4096 && sh.bars >= 2 && sh.loop_len >= 4, "pad %d's catch: %d notes, %d bars, loop %d steps from %d", pad + 1, na, sh.bars, sh.loop_len, sh.loop_start);
    /* unchanged, it comes out the same */
    e1 = md_song_pad_overwrite(S, P, pad, src, a, na, sh.loop_start, sh.loop_len);
    nb = e1 >= 0 ? md_song_catch_notes(S, e1, b, 4096, &sh2) : -1;
    CHECK(e1 >= 0 && notes_same(a, na, b, nb) && sh2.loop_start == sh.loop_start && sh2.loop_len == sh.loop_len && sh2.bars == sh.bars,
          "written over unchanged: the same %d notes and loop", nb);
    md_song_pad(S, pad, &pi); md_song_catch(S, pi.catch_index, &ci);
    CHECK(pi.catch_index == e1 && strstr(ci.name, "(edited)") && md_song_fitted_from(S, pad) == src, "pad %d now has \"%s\", and knows its original", pad + 1, ci.name);
    /* edited: a note out, a kick and a bass note in, the loop the second bar */
    memcpy(b, a, sizeof(MdNote) * (size_t)na); nb = na;
    for (i = 0; i < nb; i++) if (b[i].lane != MD_LAY_DRUMS) { del = i; break; }
    if (del >= 0) b[del] = b[--nb];
    for (i = 0; i < nb; i++) if (b[i].lane == MD_LAY_BASS) { bass = 1; bm = b[i].m; break; }
    b[nb].lane = MD_LAY_DRUMS; b[nb].rel = 17; b[nb].m = 0; b[nb].d = 1; b[nb].drum = MD_DRUM_KICK; b[nb].src = -1; nb++;
    b[nb].lane = MD_LAY_BASS; b[nb].rel = 18; b[nb].m = bm + 7; b[nb].d = 2; b[nb].drum = -1; b[nb].src = -1; nb++;
    CHECK(md_song_notes_scratch(S, pi.catch_index, b, nb, 16, 16) == 0, "the edited version to listen to");
    md_player_listen_pad(P, MD_SCRATCH, pad);
    loud = play(2.0);
    CHECK(state().listening == MD_SCRATCH && loud > 0.0005, "heard as pad %d plays it (level %.4f)", pad + 1, loud);
    md_player_listen(P, -1); md_player_stop(P);
    e2 = md_song_pad_overwrite(S, P, pad, pi.catch_index, b, nb, 16, 16);
    nc = e2 >= 0 ? md_song_catch_notes(S, e2, c, 4096, &sh2) : -1;
    CHECK(e2 >= 0 && notes_same(b, nb, c, nc) && sh2.loop_start == 16 && sh2.loop_len == 16, "written over again, edited: %d notes, the loop bar 2 (%s bass before)", nc, bass ? "a" : "no");
    md_song_catch(S, e2, &ci);
    CHECK(strstr(ci.name, "(edited)") && !strstr(ci.name, "(edited) (edited)") && md_song_fitted_from(S, pad) == src,
          "edited twice: \"%s\", and the original is still the first one", ci.name);
    md_player_pad_now(P, pad);
    loud = play(2.0);
    CHECK(loud > 0.0005, "pad %d plays it (level %.4f)", pad + 1, loud);
    md_player_stop(P);
    /* saved, loaded back */
    t2 = md_song_save(S, text, len, 0, &n2, err, sizeof err);
    CHECK(t2 != NULL, "it saves (%s)", t2 ? "ok" : err);
    if (t2 && (S2 = md_song_load(t2, n2, err, sizeof err))) {
        MdPadInfo p2;
        MdCatchInfo c2;
        md_song_pad(S2, pad, &p2);
        md_song_catch(S2, p2.catch_index, &c2);
        nc = md_song_catch_notes(S2, p2.catch_index, c, 4096, &sh2);
        CHECK(strstr(c2.name, "(edited)") && notes_same(b, nb, c, nc) && sh2.loop_start == 16 && sh2.loop_len == 16 && md_song_fitted_from(S2, pad) >= 0,
              "and loads back: pad %d with \"%s\", its notes and loop, and its original", pad + 1, c2.name);
        CHECK(md_song_put_original_back(S2, pad) == 0 && (md_song_pad(S2, pad, &p2), md_song_catch(S2, p2.catch_index, &c2), !strstr(c2.name, "(edited)")),
              "\"Put the original back\": \"%s\"", c2.name);
        md_song_free(S2);
    } else CHECK(0, "the save loads back (%s)", err);
    free(t2);
    CHECK(md_song_put_original_back(S, pad) == 0 && (md_song_pad(S, pad, &pi), pi.catch_index == src), "and here: pad %d has its own catch again", pad + 1);
out:
    md_player_free(P); md_destroy(E); P = NULL; E = NULL;
    md_song_free(S);
}

static void build33(const char *text, size_t len)
{
    char err[200], nm[64];
    MdSong *S = md_song_load(text, len, err, sizeof err);
    MdSongInfo inf;
    MdCatchInfo ci;
    MdPadInfo pi;
    MdFitInfo fi;
    int a = -1, b = -1, i, n0, src, put, back, ci2, pad = -1, fa;
    double loud;
    if (!S) { CHECK(0, "Build 3.3: the backup loads (%s)", err); return; }
    md_song_set_clock(S, 5);
    E = md_create(44100, 32, 7);
    P = md_player_new(E, S, 7);
    for (i = 0; i < 16; i++) if (md_song_pad(S, i, &pi)) { if (a < 0) a = i; else if (b < 0) b = i; }
    n0 = md_song_catches(S);
    if (b < 0) { printf("      (Build 3.3 checks need two pads with catches)\n"); goto out; }
    md_song_pad(S, a, &pi); src = pi.catch_index; fa = md_song_fitted_from(S, a);   /* it may be a fitted one itself */
    md_song_info(S, &inf);
    if (inf.pads == 16) {   /* a full grid: "a free pad" is the pad itself, and a composition goes on the shelf only */
        int on;
        CHECK(md_song_fit(S, a, b) == 0 && (on = md_song_fit_end(S, P, 1, 1)) == a && (md_song_pad(S, a, &pi), md_song_fitted_from(S, a) == src),
              "a full grid: the fitted one goes on pad %d itself", a + 1);
        CHECK(md_song_put_original_back(S, a) == 0 && (md_song_pad(S, a, &pi), pi.catch_index == src), "and the original goes back");
        ci2 = md_song_add_catch(S, P, TUNE, sizeof TUNE - 1, &pad);
        CHECK(ci2 >= 0 && pad == -1, "a composition goes on the shelf, with no pad");
        md_song_empty_pad(S, 14); md_song_empty_pad(S, 15);
        n0 = md_song_catches(S);
        printf("      (pads 15 and 16 emptied for the checks below)\n");
        md_song_info(S, &inf);
    }
    /* Fit */
    CHECK(md_song_fit(S, a, b) == 0 && md_song_fit_info(S, &fi) && fi.on && fi.pad == a && fi.ref == b && fi.src == src,
          "Fit: pad %d made to fit pad %d (%d of %d notes moved)", a + 1, b + 1, fi.moved, fi.notes);
    CHECK(md_song_catches(S) == n0 + 1 && md_song_catch(S, n0, &ci) && ci.pending, "the fitted one waits, not on the shelf yet");
    CHECK(md_song_fit(S, a, a) == -1 || (md_song_fit_info(S, &fi) && fi.on), "a pad can't fit itself");
    md_player_pad_now(P, a);
    loud = play(1.0);
    CHECK(loud > 0.001, "pad %d plays the fitted version while it's open (level %.3f)", a + 1, loud);
    md_player_stop(P);
    put = md_song_fit_end(S, P, 1, 1);
    md_song_info(S, &inf);
    CHECK(put >= 0 && md_song_pad(S, put, &pi) && md_song_catch(S, pi.catch_index, &ci) && strstr(ci.name, "(fits pad") && ci.made_here && !ci.pending,
          "\"Put it on a free pad\": pad %d has \"%s\"", put + 1, put >= 0 ? ci.name : "");
    md_song_pad(S, a, &pi);
    CHECK(pi.catch_index == src, "pad %d keeps its own catch", a + 1);
    CHECK(md_song_fitted_from(S, put) == src && md_song_fitted_from(S, a) == fa, "the fitted one knows where it came from");
    back = md_song_put_original_back(S, put);
    md_song_pad(S, put, &pi);
    CHECK(back == 0 && pi.catch_index == src && md_song_fitted_from(S, put) == fa, "\"Put the original back\" on pad %d", put + 1);
    CHECK(md_song_fit(S, a, b) == 0 && md_song_fit_end(S, P, 0, 0) == -1 && md_song_catches(S) == n0 + 1 &&
          (md_song_pad(S, a, &pi), pi.catch_index == src), "a fitting cancelled leaves nothing behind");
    /* composing */
    CHECK(md_song_scratch(S, TUNE, sizeof TUNE - 1) == 0, "a composition to listen to");
    md_player_listen(P, MD_SCRATCH);
    loud = play(1.0);
    CHECK(state().listening == MD_SCRATCH && loud > 0.001, "it plays alone (level %.3f)", loud);
    md_player_listen(P, -1);
    md_song_scratch_drop(S);
    {
        static const char NOTE[] = "{\"lane\":\"lead\",\"kind\":\"mel\",\"m\":69,\"d\":2,\"v\":1,\"inst\":\"pluck\",\"under\":false,\"lvl\":1,\"rel\":0}";
        md_player_play_now(P, NOTE, sizeof NOTE - 1);
    }
    loud = play(0.3);
    CHECK(loud > 0.001, "a note played now sounds (level %.3f)", loud);
    {   /* a held chord let go of (Chords, Build 5.9): tagged notes fade at once, others play on, later ones never start */
        static const int M[3] = { 57, 60, 64 };
        char ev[160];
        double held, after, other;
        int k, before, mid;
        MdStats st;
        play(1.5);
        md_stats(E, &st); before = st.voices_active;
        md_note_tag(E, 7);
        for (k = 0; k < 3; k++) {
            snprintf(ev, sizeof ev, "{\"lane\":\"pad\",\"kind\":\"pad\",\"m\":%d,\"d\":400,\"v\":0.85,\"inst\":\"organ\"}", M[k]);
            md_player_play_at(P, ev, strlen(ev), md_time(E) + 0.005);
        }
        snprintf(ev, sizeof ev, "{\"lane\":\"pad\",\"kind\":\"pad\",\"m\":67,\"d\":400,\"v\":0.85,\"inst\":\"organ\"}");
        md_player_play_at(P, ev, strlen(ev), md_time(E) + 5.0);   /* a later string of the same chord */
        md_note_tag(E, 0);
        held = play(0.5);
        md_stats(E, &st); mid = st.voices_active;
        md_release_tag(E, 7, 0.05f);
        play(0.6);
        after = play(0.3);
        md_stats(E, &st);
        CHECK(held > 0.002 && after < held * 0.05 && st.voices_active <= before, "a held chord let go of fades (%.4f to %.4f) and frees its voices (%d, then %d)", held, after, mid, st.voices_active);
        md_note_tag(E, 8);
        snprintf(ev, sizeof ev, "{\"lane\":\"pad\",\"kind\":\"pad\",\"m\":60,\"d\":400,\"v\":0.85,\"inst\":\"organ\"}");
        md_player_play_at(P, ev, strlen(ev), md_time(E) + 0.005);
        md_note_tag(E, 0);
        md_release_tag(E, 9, 0.05f);   /* another chord's let go of: this one plays on */
        other = play(0.5);
        CHECK(other > 0.002, "letting go of another chord leaves this one sounding (%.4f)", other);
        md_release_tag(E, 8, 0.05f);
        play(1.0);
    }
    ci2 = md_song_add_catch(S, P, TUNE, sizeof TUNE - 1, &pad);
    CHECK(ci2 >= 0 && md_song_catch(S, ci2, &ci) && !strcmp(ci.name, "Test tune") && ci.made_here && pad >= 0 &&
          md_song_pad(S, pad, &pi) && pi.catch_index == ci2 && !pi.has_fx, "saved to a free pad: pad %d", pad + 1);
    {   /* Am, moved into the song's key as the phone does */
        static const char *const SH[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        char want[8];
        md_song_info(S, &inf);
        snprintf(want, sizeof want, "%sm", SH[(inf.key % 12 + 12) % 12]);
        CHECK(md_song_pad_chord(S, pad, 0, nm, sizeof nm) && !strcmp(nm, want), "its chord in bar 1, in the song's key, is %s (%s)", nm, want);
    }
    /* saved and loaded again */
    {
        size_t n2;
        char *t2 = md_song_save(S, text, len, 0, &n2, err, sizeof err);
        MdSong *S2 = t2 ? md_song_load(t2, n2, err, sizeof err) : NULL;
        int fit_ok = 0, tune_ok = 0;
        CHECK(S2 != NULL, "Build 3.3 changes save and load again (%s)", S2 ? "ok" : err);
        if (S2) {
            for (i = 0; i < md_song_catches(S2); i++) if (md_song_catch(S2, i, &ci)) {
                if (strstr(ci.name, "(fits pad")) fit_ok = 1;
                if (!strcmp(ci.name, "Test tune")) tune_ok = 1;
            }
            CHECK(md_song_catches(S2) == n0 + 2 && fit_ok && tune_ok, "with both new catches (%d catches)", md_song_catches(S2));
            CHECK(md_song_pad(S2, pad, &pi) && md_song_catch(S2, pi.catch_index, &ci) && !strcmp(ci.name, "Test tune"), "and the tune on pad %d", pad + 1);
            md_song_free(S2);
        }
        free(t2);
    }
out:
    md_player_free(P);
    md_destroy(E);
    md_song_free(S);
}

/* Build 6.3: the band follows your chords (and loops them), follows the pads, blends in a style, and saves its
   Band style settings */
static int band_lane_notes(MdBand *B, int from, int lane)
{
    static MdBandNote nt[4096];
    int n = md_band_notes(B, from, nt, 4096), i, k = 0;
    for (i = 0; i < n; i++) if (nt[i].lane == lane) k++;
    return k;
}
static void build63(const char *text, size_t len)
{
    char err[200], *t2;
    size_t n2;
    MdSong *S = md_song_load(text, len, err, sizeof err), *S2;
    MdBand *B;
    MdBandSet bs, b2;
    MdBandInfo bi;
    MdSongInfo inf;
    double bar;
    int ivs_maj[3] = { 0, 4, 7 }, ivs_min[3] = { 0, 3, 7 }, i, a = -1, from, g_sus, g_style;
    if (!S) { CHECK(0, "Build 6.3: the backup loads (%s)", err); return; }
    md_song_info(S, &inf);
    bar = 60.0 / inf.bpm * 4;
    E = md_create(44100, 32, 7);
    P = md_player_new(E, S, 7);
    B = md_player_band_get(P);
    md_band_get(B, &bs);
    CHECK(bs.follow == MD_FOLLOW_CHORDS && bs.blend == 0 && bs.surprise > 0.34f && bs.surprise < 0.36f, "Band style starts as: follows your chords, no style blended in, surprise 35%%");
    bs.inten = 0.9f; md_band_set(B, &bs);
    md_player_band(P, 1);
    play(bar * 2.3);
    md_band_follow_chord(B, 2, ivs_maj, 3);   /* D */
    play(bar * 0.4);
    md_band_info(B, &bi);
    CHECK(!strcmp(bi.chord, "D") && bi.following == 1, "a chord played on Chords: the band takes it within a beat (%s)", bi.chord);
    while (state().step % 16 != 2) play(bar / 64);   /* early in the next bar */
    md_band_follow_chord(B, 6, ivs_min, 3);   /* F#m */
    play(bar * 0.4);
    md_band_info(B, &bi);
    CHECK(!strcmp(bi.chord, "F#m"), "and the next one (%s)", bi.chord);
    play(bar * 6);
    md_band_info(B, &bi);
    CHECK(!strcmp(bi.prog, "D F#m") && bi.following == 1, "once you stop, it loops what you played (\"%s\")", bi.prog);
    {
        char c1[8], c2[8];
        md_band_info(B, &bi); snprintf(c1, sizeof c1, "%s", bi.chord);
        play(bar); md_band_info(B, &bi); snprintf(c2, sizeof c2, "%s", bi.chord);
        CHECK(strcmp(c1, c2) && (!strcmp(c1, "D") || !strcmp(c1, "F#m")) && (!strcmp(c2, "D") || !strcmp(c2, "F#m")), "a bar of each, in turn (%s, %s)", c1, c2);
    }
    md_player_band(P, 0); play(0.5); md_player_band(P, 1); play(bar * 0.5);
    md_band_info(B, &bi);
    CHECK(!strcmp(bi.chord, "D") && !strcmp(bi.prog, "D F#m"), "stopped and started again: your chords go on from the top (%s)", bi.chord);
    md_band_get(B, &bs); bs.follow = MD_FOLLOW_OFF; md_band_set(B, &bs);
    play(bar * 1.5);
    md_band_info(B, &bi);
    CHECK(bi.following == 0 && !bi.prog[0], "Follow off: the band's own chords again (%s)", bi.chord);
    /* the pads */
    for (i = 0; i < 16 && a < 0; i++) { MdPadInfo pi; if (md_song_pad(S, i, &pi) && pi.lane != MD_LAY_DRUMS) a = i; }
    md_band_get(B, &bs); bs.follow = MD_FOLLOW_PADS; md_band_set(B, &bs);
    if (a >= 0) md_player_pad_now(P, a);
    play(bar * 3.5);
    md_band_info(B, &bi);
    CHECK(a >= 0 && bi.following == 2, "Follow the pads: with pad %d playing, the band plays the pads' chord (%s)", a + 1, bi.chord);
    if (a >= 0) md_player_pad_now(P, a);
    md_player_stop_pads(P);
    /* a style blended in: Metal's galloping guitar in place of your sustained one */
    md_band_get(B, &bs); bs.follow = MD_FOLLOW_OFF; bs.rhythm = MD_RHY_SUSTAIN; bs.style = MD_BSTYLE_METAL; bs.blend = 0; bs.inten = 0.9f; md_band_set(B, &bs);
    play(bar * 2);
    from = state().step; play(bar * 4); g_sus = band_lane_notes(B, from, MD_LAY_GUITAR);
    bs.blend = 1; md_band_set(B, &bs);
    play(bar * 2);
    from = state().step; play(bar * 4); g_style = band_lane_notes(B, from, MD_LAY_GUITAR);
    CHECK(g_sus <= 12 && g_style >= 36, "blended all the way to Metal, the guitar gallops (%d notes in 4 bars, against %d)", g_style, g_sus);
    md_band_get(B, &b2);
    CHECK(b2.rhythm == MD_RHY_SUSTAIN, "and your own guitar setting is kept underneath");
    /* surprise and memory at the most, for a long while */
    bs.blend = 0.5f; bs.surprise = 1; bs.memory = 1; bs.style = MD_BSTYLE_FUNK; md_band_set(B, &bs);
    play(bar * 48);
    from = state().step; play(bar * 4);
    CHECK(band_lane_notes(B, from, MD_LAY_LEAD) + band_lane_notes(B, from, MD_LAY_RISE) > 4, "surprise and memory at 100%%, 52 bars: the melodies still play");
    /* Build 6.4: a band catch goes to Catches only, even with an empty pad */
    {
        int nc = md_song_catches(S), ci, k, filled0 = 0, filled1 = 0, pad = -7, first = -1;
        MdPadInfo pi;
        md_song_empty_pad(S, 15); md_player_pad_cleared(P, 15);
        for (k = 0; k < 16; k++) filled0 += md_song_pad(S, k, &pi) != 0;
        ci = md_player_band_catch(P, S, 2, "Band test", NULL, err, sizeof err);
        for (k = 0; k < 16; k++) { filled1 += md_song_pad(S, k, &pi) != 0; if (first < 0 && !md_song_pad(S, k, &pi)) first = k; }
        CHECK(ci >= 0 && md_song_catches(S) == nc + 1 && filled1 == filled0, "a band catch goes to Catches (%d to %d), not onto the empty pad (%d pads filled, was %d)",
              nc, md_song_catches(S), filled1, filled0);
        ci = md_player_band_catch(P, S, 2, "Band test 2", &pad, err, sizeof err);
        CHECK(ci >= 0 && first >= 0 && pad == first, "asked for a pad (the tool md_play), it still takes the empty one (pad %d)", pad + 1);
    }
    md_player_band(P, 0);
    md_player_free(P); md_destroy(E); P = NULL; E = NULL;
    /* saved with the song */
    md_band_get(md_player_band_get(P = md_player_new(E = md_create(44100, 32, 7), S, 7)), &bs);
    bs.style = MD_BSTYLE_BOSSA; bs.blend = 0.4f; bs.follow = MD_FOLLOW_PADS; bs.surprise = 0.7f; bs.memory = 0.2f;
    CHECK(md_song_set_band(S, &bs) == 1, "Band style changed: something to save");
    t2 = md_song_save(S, text, len, 0, &n2, err, sizeof err);
    S2 = t2 ? md_song_load(t2, n2, err, sizeof err) : NULL;
    if (S2) {
        const MdBandSet *l = md_song_band(S2);
        CHECK(l->style == MD_BSTYLE_BOSSA && fabsf(l->blend - 0.4f) < 1e-6f && l->follow == MD_FOLLOW_PADS && fabsf(l->surprise - 0.7f) < 1e-6f &&
              fabsf(l->memory - 0.2f) < 1e-6f, "saved and loaded: Bossa nova 40%%, follow the pads, surprise 70%%, memory 20%%");
        md_song_free(S2);
    } else CHECK(0, "saved and loaded (%s)", err);
    free(t2);
    md_player_free(P); md_destroy(E); P = NULL; E = NULL;
    md_song_free(S);
}

int main(int argc, char **argv)
{
    char err[200];
    size_t len;
    char *text;
    MdSong *S;
    MdSongInfo inf;
    MdCatchInfo ci;
    MdPadInfo pi, pa, pb;
    int i, a = -1, b = -1, n, rec_bars = 0;
    char rec_sec = 0;
    double bar, loud, quiet;
    unsigned ch;
    if (argc < 2) { fprintf(stderr, "usage: md_song_test backup.json [saved.json]\n"); return 2; }
    text = read_file(argv[1], &len);
    if (!text) { perror(argv[1]); return 1; }
    S = md_song_load(text, len, err, sizeof err);
    if (!S) { fprintf(stderr, "%s: %s\n", argv[1], err); return 1; }
    {
        size_t n2;
        char *t2 = md_song_save(S, text, len, 0, &n2, err, sizeof err), *t1;
        MdJson *j = md_json_parse_ex(text, len, 1, NULL, 0);
        size_t n1 = 0;
        t1 = j ? md_json_write(j, &n1) : NULL;   /* the file as the web app writes one (JSON.stringify): no spaces */
        md_json_free(j);
        CHECK(t2 && t1 && n2 == n1 && !memcmp(t2, t1, n1), "saved with no changes, the backup comes out the same (%lu bytes; %s)",
              (unsigned long)n2, n2 == len && t2 && !memcmp(t2, text, len) ? "byte for byte the file" : "the file had spaces");
        free(t1); free(t2);
    }
    md_song_set_human(S, 0);
    md_song_info(S, &inf);
    bar = 60.0 / inf.bpm * 4;

    /* catches */
    n = md_song_catches(S);
    CHECK(n == inf.clips, "%d catches on the shelf", n);
    {
        int named = 1, starsok = 1, layered = 1;
        for (i = 0; i < n; i++) {
            md_song_catch(S, i, &ci);
            if (!ci.name || !ci.id) named = 0;
            if (ci.stars < 0 || ci.stars > 5) starsok = 0;
            if (!ci.layers || ci.bars < 1 || ci.loop_len < 1) layered = 0;
        }
        CHECK(named, "every catch has an id and a name (first: \"%s\")", n ? (md_song_catch(S, 0, &ci), ci.name) : "");
        CHECK(starsok, "stars are 0 to 5");
        CHECK(layered, "every catch has layers, bars and a loop");
    }
    CHECK(!md_song_catch(S, n, &ci) && !md_song_catch(S, -1, &ci), "asking past the shelf says no");
    ch = md_song_changes(S);
    md_song_catch(S, 0, &ci);
    md_song_set_stars(S, 0, ci.stars == 4 ? 3 : 4);
    md_song_set_stars(S, 0, 9);
    md_song_catch(S, 0, &ci);
    CHECK(ci.stars == 5 && md_song_changes(S) == ch + 2, "stars change, held to 5, and count as changes");

    /* pads */
    for (i = 0; i < 16; i++) {
        if (md_song_pad(S, i, &pi)) { if (a < 0) a = i; else if (b < 0) b = i; }
    }
    CHECK(a >= 0 && b >= 0, "two pads with catches (%d and %d)", a + 1, b + 1);
    if (a < 0 || b < 0) goto done;
    md_song_pad(S, a, &pa); md_song_pad(S, b, &pb);
    CHECK(pa.catch_index >= 0 && pa.catch_index < n, "pad %d holds catch %d", a + 1, pa.catch_index);

    E = md_create(44100, 32, 7);
    P = md_player_new(E, S, 7);

    md_player_pad(P, a);
    loud = play(bar * 2);
    CHECK((state().pads_playing >> a) & 1, "pad %d plays (level %.3f)", a + 1, loud);

    /* play now: comes in straight away, not on the loop */
    md_player_pad(P, b);
    play(0.1);
    {
        int waiting = (state().pads_queued >> b) & 1;
        md_player_pad(P, b);   /* cancel it */
        md_player_pad_now(P, b);
        play(0.4);
        CHECK(waiting && ((state().pads_playing >> b) & 1), "pad %d waits for the loop, but with play now it starts at once", b + 1);
    }

    /* moving a playing pad: the sound and the playing go with it */
    md_song_swap_pads(S, a, b); md_player_swap_pads(P, a, b);
    md_song_pad(S, a, &pi);
    CHECK(pi.catch_index == pb.catch_index, "after the swap pad %d holds what pad %d had", a + 1, b + 1);
    md_song_pad(S, b, &pi);
    CHECK(pi.catch_index == pa.catch_index, "and pad %d holds what pad %d had", b + 1, a + 1);
    play(bar);
    CHECK(((state().pads_playing >> a) & 1) && ((state().pads_playing >> b) & 1), "both still play after the swap");
    md_song_swap_pads(S, a, b); md_player_swap_pads(P, a, b);

    /* a pad's settings apply from its next notes: volume 0 quietens it */
    md_player_pad_now(P, b);
    play(bar * 2);
    loud = play(bar * 2);
    {
        MdPadFx fx;
        md_song_pad(S, a, &pi);
        fx = pi.fx; fx.vol = 0; fx.reverb = 0; fx.delay = 0;
        md_song_set_pad_fx(S, a, &fx);
        play(bar * 2);   /* notes already planned and their tails */
        quiet = play(bar * 2);
        md_song_pad(S, a, &pi);
        CHECK(pi.has_fx && pi.fx.vol == 0, "the pad keeps its new settings");
        CHECK(quiet < loud * 0.05, "volume 0 quietens pad %d (%.4f, was %.4f)", a + 1, quiet, loud);
        fx.vol = 1;
        md_song_set_pad_fx(S, a, &fx);
        quiet = play(bar * 2);
        CHECK(quiet > loud * 0.3, "and back at 1 it plays again (%.4f)", quiet);
    }

    /* stop all pads: they stop at the next bar */
    md_player_pad_now(P, b);
    play(0.3);
    md_player_stop_pads(P);
    CHECK(state().pads_queued != 0 && state().pads_playing != 0, "stop all pads waits for the bar line");
    play(bar + 0.3);
    CHECK(state().pads_playing == 0, "and then every pad has stopped");

    /* a catch alone */
    md_player_stop(P);
    play(3);
    md_player_listen(P, pa.catch_index);
    loud = play(bar * 2);
    CHECK(state().listening == pa.catch_index && loud > 0.001, "a catch plays alone (level %.3f)", loud);
    md_player_pad(P, b);
    play(bar * 3);
    CHECK((state().pads_playing >> b) & 1, "a pad joins it");
    md_player_song(P, 0);
    CHECK(state().listening == -1, "playing the song stops it");
    md_player_stop(P);
    md_player_listen(P, pa.catch_index);
    md_player_listen(P, -1);
    CHECK(state().listening == -1, "and listen(-1) stops it");

    /* recording pads into a new section */
    {
        MdSongInfo before, after;
        int sec_bars = 0, k, limit;
        md_player_stop(P);
        play(1);
        md_song_info(S, &before);
        for (rec_sec = 'A'; rec_sec <= 'H' && strchr(before.sections, rec_sec); rec_sec++) {}
        md_song_set_rec_loops(S, 0);
        CHECK(md_player_record(P, rec_sec) == 0 && state().recording == 1, "recording into a new section, %c, waits for a pad", rec_sec);
        play(bar * 2);
        CHECK(state().recording == 1 && state().rec_bars == 0, "no bars are kept while no pad plays");
        md_player_pad(P, a);
        play(bar * 3 + 0.1);
        CHECK(state().recording == 2 && state().rec_bars >= 2, "once a pad plays, bars are kept (%d)", state().rec_bars);
        md_player_pad_now(P, b);
        play(bar * 3);
        md_player_stop_pads(P);
        play(bar * 3);
        k = state().rec_bars;
        rec_bars = md_player_record_stop(P, S);
        md_song_info(S, &after);
        for (i = 0; after.sections[i]; i++) if (after.sections[i] == rec_sec) sec_bars = after.section_bars[i];
        CHECK(rec_bars >= 5 && rec_bars < k && sec_bars == rec_bars, "stopping adds the bars, less the empty ones at the end (%d of %d)", rec_bars, k);
        CHECK(strchr(after.order, rec_sec) && strlen(after.order) == strlen(before.order) + 1 && after.cur == rec_sec,
              "the section joins the song line (%s) and is the one chosen", after.order);
        CHECK(md_song_changes(S) > ch, "recording counts as a change");
        md_player_section(P, rec_sec, 0);
        loud = play(bar * 2);
        CHECK(state().song_on && loud > 0.001, "the new section plays (level %.3f)", loud);
        md_player_song(P, 0);
        CHECK(state().items >= rec_bars, "and the song plays with it (%d bars)", state().items);
        /* a set number of loops: it finishes by itself */
        md_player_stop(P);
        play(1);
        md_song_set_rec_loops(S, 1);
        md_player_record(P, rec_sec);
        md_player_pad(P, a);
        md_song_catch(S, pa.catch_index, &ci);
        limit = (ci.loop_len + 8) / 16 > 1 ? (ci.loop_len + 8) / 16 : 1;
        for (k = 0; k < 40 && state().recording != 3; k++) play(bar);
        CHECK(state().recording == 3 && state().rec_bars == limit, "one loop: it finishes after %d bars (%d)", limit, state().rec_bars);
        n = md_player_record_stop(P, S);
        md_song_info(S, &after);
        for (i = 0; after.sections[i]; i++) if (after.sections[i] == rec_sec) sec_bars = after.section_bars[i];
        CHECK(n == limit && sec_bars == rec_bars + limit, "and those bars go on the end of the section (%d)", sec_bars);
        rec_bars = sec_bars;
        /* nothing played: nothing added */
        md_player_stop(P);
        play(1);
        md_player_record(P, rec_sec);
        play(bar * 3);
        md_player_song(P, 0);
        CHECK(state().recording == 3, "playing the song stops recording");
        CHECK(md_player_record_stop(P, S) == 0 && state().recording == 0, "with no pad played nothing is added");
        md_player_stop(P);
    }

    md_player_free(P);
    md_destroy(E);
    /* saving the changes, and loading what was saved */
    {
        size_t n2, n3;
        char *t2, *t3;
        MdSong *S2;
        MdPadInfo qa, qb;
        md_song_swap_pads(S, a, b);
        md_song_pad(S, a, &qa); md_song_pad(S, b, &qb);
        t2 = md_song_save(S, text, len, 90, &n2, err, sizeof err);
        CHECK(t2 != NULL, "saved with changes (%s)", t2 ? "ok" : err);
        if (!t2) goto done;
        S2 = md_song_load(t2, n2, err, sizeof err);
        CHECK(S2 != NULL, "what was saved loads again");
        if (S2) {
            md_song_pad(S2, a, &pi);
            CHECK(pi.catch_index == qa.catch_index && pi.lane == qa.lane && pi.turn == qa.turn, "pad %d is the moved pad after loading", a + 1);
            CHECK(pi.has_fx == qa.has_fx && !memcmp(&pi.fx, &qa.fx, sizeof pi.fx), "with the settings changed on the handheld");
            md_song_pad(S2, b, &pi);
            CHECK(pi.catch_index == qb.catch_index && pi.has_fx == qb.has_fx && !memcmp(&pi.fx, &qb.fx, sizeof pi.fx), "pad %d too", b + 1);
            md_song_catch(S2, 0, &ci);
            CHECK(ci.stars == 5, "the first catch keeps its 5 stars");
            {
                MdSongInfo a2, a1;
                int same = 1;
                md_song_info(S2, &a2); md_song_info(S, &a1);
                for (i = 0; i < 8; i++) if (a1.section_bars[i] != a2.section_bars[i]) same = 0;
                CHECK(same && !strcmp(a1.sections, a2.sections) && !strcmp(a1.order, a2.order) && a2.cur == rec_sec,
                      "the recorded section loads again (%s, song line %s)", a2.sections, a2.order);
            }
            {   /* as the web app writes a take: entries with the pad's settings, and the section's own copies */
                MdJson *r = md_json_parse(t2, n2, NULL, 0), *g = NULL;
                const char *t = md_json_str(md_json_get(md_json_get(r, "data"), "music-director-song2"));
                const MdJson *sec, *x, *cl;
                char key[2] = { rec_sec, 0 };
                int ok = 0;
                if (t) g = md_json_parse(t, strlen(t), NULL, 0);
                sec = md_json_get(md_json_get(g, "sections"), key);
                x = md_json_get(sec, "bars") ? md_json_get(sec, "bars")->child : NULL;
                x = x ? x->child : NULL;
                cl = md_json_get(sec, "clips");
                if (x && cl) {
                    const char *id = md_json_str(md_json_get(x, "clipId"));
                    const MdJson *c = id ? md_json_get(cl, id) : NULL;
                    ok = md_json_is(md_json_get(x, "pad"), MDJ_NUM) && md_json_get(x, "fx") && md_json_get(x, "snd") &&
                         md_json_get(x, "src") && md_json_is(md_json_get(x, "off"), MDJ_NUM) && id && !strncmp(id, "snap", 4) &&
                         c && md_json_truthy(md_json_get(c, "snap")) && md_json_get(c, "layers") && md_json_get(c, "keep") &&
                         md_json_get(sec, "takes") && md_json_get(sec, "takes")->len == 2;
                }
                CHECK(ok, "the take is written as the web app writes one (bars with pads, copies of the catches, 2 takes)");
                md_json_free(g); md_json_free(r);
            }
            md_song_free(S2);
        }
        md_song_saved(S);
        t3 = md_song_save(S, t2, n2, 0, &n3, err, sizeof err);
        CHECK(t3 && n3 == n2 && !memcmp(t3, t2, n2), "saving again with nothing new changes nothing (pads aren't moved twice)");
        free(t3);
        /* Build 3: putting catches on pads, emptying pads, keeping layers, the song line and undoing takes */
        {
            MdSongInfo i0, i1;
            int r, k = -1, lanes = 0, l, first = -1, gone, takes, filled = 0;
            size_t n4;
            char *t4;
            E = md_create(44100, 32, 7);
            P = md_player_new(E, S, 7);
            md_song_info(S, &i0);
            md_song_pad(S, a, &pa);
            md_player_pad_now(P, a);
            play(bar);
            md_song_empty_pad(S, a); md_player_pad_cleared(P, a);
            md_song_info(S, &i1);
            CHECK(!md_song_pad(S, a, &pi) && !((state().pads_playing >> a) & 1) && i1.pads == i0.pads - 1,
                  "emptying a playing pad stops it and leaves it empty (%d pads with catches)", i1.pads);
            play(bar);
            for (i = 0; i < 16 && first < 0; i++) if (!md_song_pad(S, i, &pi)) first = i;
            r = md_song_put_on_pad(S, pa.catch_index);
            md_song_pad(S, r, &pi);
            CHECK(r == first && pi.catch_index == pa.catch_index && pi.lane == -1 && !pi.has_fx && pi.turn == 1,
                  "add to pads puts the catch on the first empty pad (%d), with no settings and a turnaround", r + 1);
            md_player_pad_now(P, r);
            loud = play(2 * bar);
            CHECK(((state().pads_playing >> r) & 1) && loud > 0.001, "and it plays (level %.3f)", loud);
            md_player_stop(P); play(3);
            /* keep and drop layers */
            for (i = 0; i < n && k < 0; i++) {
                md_song_catch(S, i, &ci);
                lanes = 0;
                for (l = 0; l < 16; l++) if ((ci.layers & ci.keep) >> l & 1) lanes++;
                if (lanes >= 1) k = i;
            }
            CHECK(k >= 0, "a catch with a kept layer (%d)", k + 1);
            if (k >= 0) {
                unsigned kept;
                md_song_catch(S, k, &ci); kept = ci.keep;
                md_player_listen(P, k);
                loud = play(2 * bar);
                for (l = 0; l < 16; l++) if (kept >> l & 1) md_song_set_keep(S, k, l, 0);
                md_song_catch(S, k, &ci);
                play(6);   /* notes already sounding ring out (choir pads ring 2.6 s, then the reverb) */
                quiet = play(2 * bar);
                CHECK(ci.keep == 0 && quiet < loud * 0.02, "with every layer dropped it plays nothing (%.5f, was %.3f)", quiet, loud);
                for (l = 0; l < 16; l++) if (kept >> l & 1) { md_song_set_keep(S, k, l, 1); break; }
                quiet = play(2 * bar);
                md_song_catch(S, k, &ci);
                CHECK(ci.keep && (ci.keep & ~kept) == 0 && quiet > 0.0005, "keeping one again plays it (%.4f)", quiet);
                kept = ci.keep;
                md_song_set_keep(S, k, 99, 1);
                for (l = 0; l < 16; l++) if (!(ci.layers >> l & 1)) { md_song_set_keep(S, k, l, 1); break; }
                md_song_catch(S, k, &ci);
                CHECK(ci.keep == kept, "a layer it doesn't have changes nothing");
                md_player_listen(P, -1);
            }
            /* the song line */
            md_song_info(S, &i0);
            CHECK(md_song_line_insert(S, P, 0, i0.sections[0]) == 0, "a block goes in at the start of the song line");
            md_song_info(S, &i1);
            CHECK(strlen(i1.order) == strlen(i0.order) + 1 && i1.order[0] == i0.sections[0] && !strcmp(i1.order + 1, i0.order) &&
                  i1.song_bars == i0.song_bars + i0.section_bars[0], "the line is %s, %d bars (was %s)", i1.order, i1.song_bars, i0.order);
            CHECK(md_song_line_insert(S, P, -1, i0.sections[0]) == 0 && md_song_line_remove(S, 0) == 0, "one goes on the end, the first comes off");
            md_song_info(S, &i1);
            CHECK(!strncmp(i1.order, i0.order, strlen(i0.order)) && i1.order[strlen(i0.order)] == i0.sections[0], "the line is %s", i1.order);
            CHECK(md_song_line_insert(S, P, 0, 'Z') == -1 && md_song_line_remove(S, 70) == -1, "a section that doesn't exist, or a block past the end, says no");
            md_player_song(P, 0);
            loud = play(4 * bar);
            CHECK(state().song_on && state().items >= i1.song_bars && loud > 0.001, "the song plays the new line (%d bars, level %.3f)", state().items, loud);
            /* undoing the last take, while the section plays */
            takes = md_song_takes(S, rec_sec);
            md_song_info(S, &i0);
            for (i = 0; i < 8 && i0.sections[i] != rec_sec; i++) {}
            md_player_section(P, rec_sec, 1);
            play(bar * 1.5);
            gone = md_song_undo_take(S, rec_sec);
            md_song_info(S, &i1);
            CHECK(takes == 2 && gone > 0 && md_song_takes(S, rec_sec) == 1 && i1.section_bars[i] == i0.section_bars[i] - gone,
                  "undo last take takes %d bars off %c (%d left, 1 take)", gone, rec_sec, i1.section_bars[i]);
            loud = play(4 * bar);
            CHECK(state().song_on, "the section carries on playing (level %.3f)", loud);
            CHECK(md_song_undo_take(S, rec_sec) > 0 && md_song_takes(S, rec_sec) == 0 && md_song_undo_take(S, rec_sec) == -1,
                  "the first take comes off too, and then there's nothing to undo");
            md_song_info(S, &i1);
            CHECK(i1.section_bars[i] == 0, "section %c is empty, and stays in the song (%s)", rec_sec, i1.order);
            play(4 * bar);
            md_player_stop(P);
            /* Build 3.2: the cell editor (js/31-song-edit.js), while the section plays */
            {
                MdCellRow rw[64];
                unsigned char g0[64 * 64], g1[64 * 64];
                MdCell pk[128];
                char X = 0;
                int nb = 0, nr = 0, np, x, ok, kk, rr;
                md_song_info(S, &i1);
                for (i = 0; i < 8 && i1.sections[i] && !X; i++) if (i1.section_bars[i] >= 2 && md_song_cell_rows(S, i1.sections[i], rw, 64) >= 2) { X = i1.sections[i]; nb = i1.section_bars[i]; }
                CHECK(X != 0, "a section with 2 bars and 2 rows to edit (%c)", X ? X : '-');
                if (X) {
                    if (nb > 64) nb = 64;
                    nr = md_song_cell_grid(S, X, 0, nb, g0, 64);
                    CHECK(nr >= 2 && nr == md_song_cell_rows(S, X, rw, 64) && rw[0].cells > 0, "%c's grid: %d rows, the first \"%s\" in %d bars", X, nr, rw[0].name, rw[0].cells);
                    md_player_section(P, X, 1);
                    play(bar * 0.5);
                    /* delete everything in bar 1, then undo */
                    for (np = 0, rr = 0; rr < nr && rr < 64; rr++) { pk[np].bar = 0; pk[np].row = rr; np++; }
                    kk = md_song_bar_entries(S, X, 0);
                    ok = md_song_cells_mark(S, X) == 0 && md_song_cells_can_undo(S, X);
                    x = md_song_cells_delete(S, X, pk, np);
                    CHECK(ok && x > 0 && md_song_bar_entries(S, X, 0) == 0, "deleting every cell of bar 1 while it plays (%d of %d)", x, kk);
                    play(2 * bar);
                    CHECK(state().song_on, "it plays on");
                    CHECK(md_song_cells_undo(S, X) == 0 && !md_song_cells_can_undo(S, X) && md_song_bar_entries(S, X, 0) == kk &&
                          md_song_cell_grid(S, X, 0, nb, g1, 64) == nr && !memcmp(g0, g1, (size_t)(nr * nb)), "undo puts the grid back exactly");
                    /* fill the first row's empty bars, then take them out again */
                    for (np = 0, x = 0; x < nb; x++) if (g0[x] == 0) { pk[np].bar = x; pk[np].row = 0; np++; }
                    md_song_cells_mark(S, X);
                    x = md_song_cells_add(S, X, pk, np);
                    md_song_cell_grid(S, X, 0, nb, g1, 64);
                    for (ok = 1, kk = 0; kk < nb; kk++) if (g1[kk] == 0) ok = 0;
                    CHECK(x == np && ok, "the first row's pad added to its %d empty bars", np);
                    CHECK(np == 0 || md_song_cells_delete(S, X, pk, np) == np, "and deleted again");
                    /* turnarounds on the first row, then off */
                    for (np = 0, x = 0; x < nb; x++) if (g0[x]) { pk[np].bar = x; pk[np].row = 0; np++; }
                    md_song_cells_mark(S, X);
                    kk = md_song_cells_turn(S, X, pk, np);
                    md_song_cell_grid(S, X, 0, nb, g1, 64);
                    for (ok = 1, x = 0; x < np; x++) if (g1[pk[x].bar] != 2) ok = 0;
                    if (rw[0].drums) CHECK(kk == -1, "the drum machine's row has no turnarounds");
                    else {
                        CHECK(kk == 1 && ok, "the first row's %d cells play turnarounds", np);
                        loud = play(2 * bar);
                        CHECK(loud > 0.001, "and they play (level %.3f)", loud);
                        CHECK(md_song_cells_turn(S, X, pk, np) == 0, "pressed again, they play as recorded");
                    }
                    /* swap the second row for pad r (a catch with all its kept layers) */
                    {
                        MdCellRow r2[64];
                        int before = md_song_cell_rows(S, X, rw, 64), after;
                        for (np = 0, x = 0; x < nb; x++) { pk[np].bar = x; pk[np].row = 1; np++; }
                        md_song_cells_mark(S, X);
                        kk = md_song_cells_swap(S, X, pk, np, r);
                        after = md_song_cell_rows(S, X, r2, 64);
                        md_song_catch(S, pa.catch_index, &ci);
                        for (x = 0, ok = -1; x < after && x < 64; x++) if (!strcmp(r2[x].name, ci.name) && r2[x].lane == -1 && r2[x].cells == kk) ok = x;
                        CHECK(kk > 0 && after >= before - 1 && ok >= 0, "the second row swapped for pad %d (%d cells): a new row %d, \"%s\", plays its kept layers", r + 1, kk, ok + 1, ci.name);
                        loud = play(2 * bar);
                        CHECK(state().song_on && loud > 0.001, "it plays (level %.3f)", loud);
                        CHECK(md_song_cells_swap(S, X, pk, np, 15) == -1 || md_song_pad(S, 15, &pi), "an empty pad can't be swapped in");
                    }
                    CHECK(md_song_cells_can_undo(S, X) && md_song_bar_repeat(S, P, X, 0) == 0 && !md_song_cells_can_undo(S, X) &&
                          md_song_cells_undo(S, X) == -1 && md_song_bar_delete(S, X, 0) == 0, "repeating a bar forgets the undo");
                    md_player_stop(P);
                    play(2);
                }
                /* recording a pad that plays all its catch's kept layers, after one is dropped on the handheld: the
                   section's copy of the catch has the layers kept now (Build 3 copied the ones the backup listed) */
                {
                    int l, kept = 0, have = 0;
                    md_song_catch(S, pa.catch_index, &ci);
                    for (l = 0; l < 16; l++) if ((ci.layers & ci.keep) >> l & 1) { if (kept) md_song_set_keep(S, pa.catch_index, l, 0); else kept = 1; }
                    md_song_catch(S, pa.catch_index, &ci);
                    for (l = 0; l < 16; l++) kept = 0;
                    for (l = 0; l < 16; l++) if ((ci.layers & ci.keep) >> l & 1) kept++;
                    md_player_record(P, 'H');
                    md_player_pad_now(P, r);
                    play(3.5 * bar);
                    x = md_player_record_stop(P, S);
                    md_player_stop(P);
                    {
                        size_t n5;
                        char *t5 = md_song_save(S, t2, n2, 1, &n5, err, sizeof err);
                        MdJson *r5 = t5 ? md_json_parse(t5, n5, NULL, 0) : NULL, *g5 = NULL;
                        const MdJson *sg = md_json_get(md_json_get(r5, "data"), "music-director-song2"), *cl, *c;
                        if (md_json_str(sg)) g5 = md_json_parse(sg->str, sg->len, NULL, 0);
                        cl = md_json_get(md_json_get(md_json_get(g5, "sections"), "H"), "clips");
                        for (c = cl ? cl->child : NULL; c; c = c->next) if (!strcmp(md_json_str(md_json_get(c, "name")) ? md_json_str(md_json_get(c, "name")) : "", ci.name)) {
                            const MdJson *ly;
                            have = 0;
                            for (ly = md_json_get(c, "layers") ? md_json_get(c, "layers")->child : NULL; ly; ly = ly->next) have++;
                        }
                        CHECK(x > 0 && kept == 1 && have == kept, "a take after dropping layers on the handheld copies just the %d kept (%d bars, copy has %d)", kept, x, have);
                        md_json_free(g5); md_json_free(r5); free(t5);
                    }
                    CHECK(md_song_undo_take(S, 'H') > 0, "(and that take comes off again)");
                }
            }
            /* Build 3.1: turnarounds, repeating and deleting bars, clearing a section, ready-made lines */
            {
                char A = i1.sections[0], nm[2] = { 0, 0 };
                int nb = i1.section_bars[0], e0, ok;
                md_song_pad(S, b, &pi);
                md_song_set_turn(S, b, 2); md_song_set_turn(S, b, 7);
                md_song_pad(S, b, &pb);
                CHECK(pb.turn == 2 && md_song_changes(S) > 0, "pad %d's turnaround goes to every loop (was %d); a value it can't be changes nothing", b + 1, pi.turn);
                takes = md_song_takes(S, A);
                e0 = md_song_bar_entries(S, A, 0);
                md_player_section(P, A, 1);
                play(bar * 0.5);
                ok = md_song_bar_repeat(S, P, A, 0) == 0;
                md_song_info(S, &i1);
                CHECK(ok && i1.section_bars[0] == nb + 1 && md_song_bar_entries(S, A, 1) == e0 && md_song_takes(S, A) == takes,
                      "repeat bar 1 of %c, while it plays: %d bars, the copy has the same %d pads", A, i1.section_bars[0], e0);
                loud = play(3 * bar);
                CHECK(state().song_on && loud > 0.001, "it plays on (level %.3f)", loud);
                CHECK(md_song_bar_delete(S, A, 1) == 0, "and the copy is deleted again");
                md_song_info(S, &i1);
                CHECK(i1.section_bars[0] == nb && md_song_bar_entries(S, A, 0) == e0, "back to %d bars", nb);
                CHECK(md_song_bar_repeat(S, P, A, nb) == -1 && md_song_bar_delete(S, A, -1) == -1 && md_song_bar_entries(S, A, nb) == -1,
                      "a bar past the end says no");
                md_player_section_from(P, A, nb - 1);
                loud = play(0.5 * bar);
                CHECK(state().song_on && state().items == 1, "from bar %d plays just the rest of the section (%d bar)", nb, state().items);
                play(2 * bar);
                CHECK(!state().song_on, "and stops at its end");
                /* a pattern that needs a new section, then cleared, then made again */
                md_song_info(S, &i0);
                ok = md_song_line_pattern(S, P, "ABABCB") == 0;
                md_song_info(S, &i1);
                CHECK(ok && !strcmp(i1.order, "ABABCB") && strchr(i1.sections, 'C') && strlen(i1.sections) >= strlen(i0.sections),
                      "the line made ABABCB (sections %s, were %s)", i1.sections, i0.sections);
                CHECK(md_song_line_clear(S) == 0 && (md_song_info(S, &i1), i1.order[0] == 0 && i1.song_bars == 0), "the line cleared");
                CHECK(md_song_line_pattern(S, P, "AABA") == 0 && (md_song_info(S, &i1), !strcmp(i1.order, "AABA")), "then made AABA");
                md_player_song(P, 0);
                loud = play(4 * bar);
                CHECK(state().song_on && loud > 0.001, "and it plays (level %.3f)", loud);
                /* clear a section that has bars, while the song plays it */
                nm[0] = 'A';
                CHECK(md_song_section_clear(S, nm[0]) == 0 && (md_song_info(S, &i1), i1.section_bars[0] == 0) && md_song_takes(S, nm[0]) == 0,
                      "section A cleared while it plays: no bars, no takes");
                play(4 * bar);
                CHECK(md_song_bar_repeat(S, P, 'A', 0) == -1, "an empty section has no bar to repeat");
                md_player_stop(P);
            }
            /* a full grid */
            while (md_song_put_on_pad(S, 0) >= 0) filled++;
            md_song_info(S, &i1);
            CHECK(i1.pads == 16 && md_song_put_on_pad(S, 0) == -1, "pads fill up (%d more) and then a full grid says no", filled);
            md_song_empty_pad(S, 15);
            md_song_info(S, &i0);
            /* saved and loaded again */
            t4 = md_song_save(S, t2, n2, 30, &n4, err, sizeof err);
            CHECK(t4 != NULL, "Build 3 changes save (%s)", t4 ? "ok" : err);
            if (t4) {
                MdSong *S3 = md_song_load(t4, n4, err, sizeof err);
                if (argc > 2) { FILE *f = fopen(argv[2], "wb"); if (f) { fwrite(t4, 1, n4, f); fclose(f); } }
                CHECK(S3 != NULL, "and load again");
                if (S3) {
                    int same = 1;
                    MdCatchInfo c3;
                    md_song_info(S3, &i1);
                    for (i = 0; i < 16; i++) {
                        MdPadInfo x, y;
                        int hx = md_song_pad(S, i, &x), hy = md_song_pad(S3, i, &y);
                        if (hx != hy || x.catch_index != y.catch_index || x.lane != y.lane || x.turn != y.turn || x.has_fx != y.has_fx) same = 0;
                    }
                    CHECK(same && i1.pads == 15, "every pad as it was on the handheld (%d with catches)", i1.pads);
                    if (k >= 0) { md_song_catch(S, k, &ci); md_song_catch(S3, k, &c3); }
                    CHECK(k < 0 || ci.keep == c3.keep, "the kept layers too");
                    CHECK(!strcmp(i1.order, i0.order) && !strcmp(i1.sections, i0.sections) && !memcmp(i1.section_bars, i0.section_bars, sizeof i0.section_bars) &&
                          md_song_takes(S3, rec_sec) == 0, "and the song line, the sections and their takes (%s)", i1.order);
                    md_song_free(S3);
                }
                free(t4);
            }
            md_player_free(P);
            md_destroy(E);
        }
        free(t2);
    }
done:
    build33(text, len);
    build51(text, len);
    build54(text, len);
    build55(text, len);
    build56(text, len);
    lite_notes(text, len);
    scratch_fx(text, len);
    build63(text, len);
    {   /* the shelf's Delete (Build 5.8; Build 6.1: pads playing it keep it, off the shelf) */
        MdSong *D = md_song_load(text, len, err, sizeof err);
        if (D) {
            int nc = md_song_catches(D), ci0 = -1, ci1 = -1, k, mask, pads0 = 0, keeps = 1;
            MdSongInfo d0, d1;
            MdCatchInfo q;
            MdPadInfo pp;
            char id[64] = "", id1[64] = "";
            md_song_info(D, &d0);
            for (k = 0; k < 16 && ci0 < 0; k++) if (md_song_pad(D, k, &pp)) ci0 = pp.catch_index;
            if (ci0 < 0) ci0 = 0;
            for (k = 0; k < 16; k++) if (md_song_pad(D, k, &pp) && pp.catch_index == ci0) pads0 |= 1 << k;
            for (k = 0; k < nc && ci1 < 0; k++) {   /* a catch no pad plays */
                int j, on = 0;
                for (j = 0; j < 16; j++) if (md_song_pad(D, j, &pp) && pp.catch_index == k) on = 1;
                if (!on && md_song_catch(D, k, &q)) ci1 = k;
            }
            for (k = 0; k < nc && ci1 < 0; k++) if (k != ci0 && md_song_catch(D, k, &q)) {   /* every catch on a pad: free one */
                int j;
                for (j = 0; j < 16; j++) if (md_song_pad(D, j, &pp) && pp.catch_index == k) md_song_empty_pad(D, j);
                ci1 = k;
            }
            md_song_catch(D, ci0, &q); snprintf(id, sizeof id, "%s", q.id ? q.id : "");
            if (ci1 >= 0) { md_song_catch(D, ci1, &q); snprintf(id1, sizeof id1, "%s", q.id ? q.id : ""); }
            mask = md_song_delete_catch(D, ci0);
            for (k = 0; k < 16; k++) if ((pads0 >> k & 1) && !(md_song_pad(D, k, &pp) && pp.catch_index == ci0)) keeps = 0;
            CHECK(pads0 && mask == pads0 && keeps && md_song_catch(D, ci0, &q) && q.off_shelf && md_song_catches(D) == nc,
                  "a catch on pads deleted: off the shelf, its pads keep playing it (%04x), the numbers kept", (unsigned)mask);
            CHECK(md_song_put_on_pad(D, ci0) == -1 && md_song_delete_catch(D, ci0) == -1, "a deleted catch can't go on a pad or be deleted again");
            CHECK(ci1 >= 0 && md_song_delete_catch(D, ci1) == 0 && !md_song_catch(D, ci1, &q), "a catch on no pad deleted: gone");
            md_song_info(D, &d1);
            CHECK(!memcmp(d0.section_bars, d1.section_bars, sizeof d0.section_bars) && !strcmp(d0.order, d1.order), "the song is untouched");
            {
                size_t n5, n6;
                char *t5 = md_song_save(D, text, len, 10, &n5, err, sizeof err), *t6 = NULL;
                MdSong *D2 = t5 ? md_song_load(t5, n5, err, sizeof err) : NULL, *D3 = NULL;
                int found = -1, found1 = 0, same = 1, off = 0, found3 = 0;
                if (D2) {
                    for (k = 0; k < md_song_catches(D2); k++) if (md_song_catch(D2, k, &q) && q.id) {
                        if (!strcmp(q.id, id)) { found = k; off = q.off_shelf; }
                        if (!strcmp(q.id, id1)) found1 = 1;
                    }
                    for (k = 0; k < 16; k++) { MdPadInfo x; if (md_song_pad(D2, k, &x) != (md_song_pad(D, k, &pp) && 1)) same = 0; }
                    md_song_info(D2, &d1);
                }
                CHECK(D2 && md_song_catches(D2) == nc - 1 && found >= 0 && off && !found1 && same && !memcmp(d0.section_bars, d1.section_bars, sizeof d0.section_bars),
                      "saved and loaded: the one on no pad gone, the one on pads still off the shelf, the same pads, the same song");
                if (D2) {   /* its last pads emptied: then it goes at the next save */
                    for (k = 0; k < 16; k++) if (pads0 >> k & 1) md_song_empty_pad(D2, k);
                    t6 = md_song_save(D2, t5, n5, 10, &n6, err, sizeof err);
                    D3 = t6 ? md_song_load(t6, n6, err, sizeof err) : NULL;
                    for (k = 0; D3 && k < md_song_catches(D3); k++) if (md_song_catch(D3, k, &q) && q.id && !strcmp(q.id, id)) found3 = 1;
                }
                CHECK(D3 && !found3 && md_song_catches(D3) == nc - 2, "its pads emptied: gone at the next save (%d catches)", D3 ? md_song_catches(D3) : -1);
                md_song_free(D3); free(t6);
                md_song_free(D2); free(t5);
            }
            md_song_free(D);
        }
    }
    {   /* the tempo (batch, after Build 5.9): set, heard by the song's clock, saved as st.bpm */
        MdSong *T = md_song_load(text, len, err, sizeof err);
        if (T) {
            MdSongInfo a;
            size_t n6;
            char *t6;
            MdSong *T2;
            md_player_set_bpm(NULL, T, 97);
            md_song_info(T, &a);
            CHECK(a.bpm == 97 && md_song_changes(T) > 0 && tempo_set_ok(T), "tempo set to 97: the song and its echo time follow, something to save");
            md_player_set_bpm(NULL, T, 400);
            md_song_info(T, &a);
            CHECK(a.bpm == 240, "and no faster than 240 (%.0f)", a.bpm);
            md_player_set_bpm(NULL, T, 97);
            t6 = md_song_save(T, text, len, 10, &n6, err, sizeof err);
            T2 = t6 ? md_song_load(t6, n6, err, sizeof err) : NULL;
            if (T2) md_song_info(T2, &a);
            CHECK(T2 && a.bpm == 97, "saved and loaded: 97 bpm");
            md_song_free(T2); free(t6);
            {   /* the master stage (st.master): none at first; set, saved, loaded */
                MdMaster m0, m1;
                md_song_master(T, &m0);
                CHECK(m0.low == 0 && m0.glue == 0 && m0.loud == 0 && m0.width == 1, "no master stage at first (flat)");
                m1 = m0; m1.low = 3; m1.high = -2; m1.glue = 0.5f; m1.loud = 0.25f; m1.width = 1.25f;
                md_player_set_master(NULL, T, &m1);
                t6 = md_song_save(T, text, len, 10, &n6, err, sizeof err);
                T2 = t6 ? md_song_load(t6, n6, err, sizeof err) : NULL;
                if (T2) md_song_master(T2, &m0);
                CHECK(T2 && m0.low == 3 && m0.high == -2 && m0.glue == 0.5f && m0.loud == 0.25f && m0.width == 1.25f, "the master stage saved and loaded");
                md_song_free(T2); free(t6);
            }
            {   /* a Chords take into a section where it was played: from a pad, or from its catch when every pad is full */
                MdSongInfo si;
                MdCellRow rows[64];
                char sec = 0;
                int r0, r1, r2 = -1, k, pad = -1, got1, got2;
                MdPadInfo pp;
                md_song_info(T, &si);
                for (k = 0; si.sections[k]; k++) if (si.section_bars[k] >= 4) { sec = si.sections[k]; break; }
                for (k = 0; k < 16 && pad < 0; k++) if (md_song_pad(T, k, &pp)) pad = k;
                if (sec && pad >= 0) {
                    r0 = md_song_cell_rows(T, sec, rows, 64);
                    got1 = md_song_section_put_pad(T, sec, 1, 2, pad);
                    got2 = md_song_section_put_catch(T, sec, 2, 2, 0);
                    r1 = md_song_cell_rows(T, sec, rows, 64);
                    CHECK(got1 == 2 && got2 == 2 && r1 == r0 + 2, "a take into section %c: from pad %d and from catch 1 (no pad), two new rows (%d to %d)", sec, pad + 1, r0, r1);
                    CHECK(md_song_section_put_catch(T, sec, 0, 2, 9999) == -1 && md_song_section_put_catch(T, 'Z', 0, 2, 0) == -1, "no such catch or section: nothing put in");
                    t6 = md_song_save(T, text, len, 10, &n6, err, sizeof err);
                    T2 = t6 ? md_song_load(t6, n6, err, sizeof err) : NULL;
                    if (T2) r2 = md_song_cell_rows(T2, sec, rows, 64);
                    CHECK(T2 && r2 == r1, "saved and loaded: the same rows (%d)", r2);
                    md_song_free(T2); free(t6);
                } else CHECK(0, "a section of 4 bars or more, and a pad");
            }
            md_song_free(T);
        }
    }
    free(text);
    md_song_free(S);
    printf("%d of %d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
