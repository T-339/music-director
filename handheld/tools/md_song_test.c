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
    free(text);
    md_song_free(S);
    printf("%d of %d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
