/* md_song_test.c: checks the song calls the handheld's screens use (pad and catch details, stars, moving pads,
 * a pad's settings, play now, stop all pads, playing a catch alone).
 *
 *   md_song_test backup.json
 * Prints one line per check and exits 1 if any fails. */
#include "md_core.h"
#include "md_song.h"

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
    int i, a = -1, b = -1, n;
    double bar, loud, quiet;
    unsigned ch;
    if (argc < 2) { fprintf(stderr, "usage: md_song_test backup.json\n"); return 2; }
    text = read_file(argv[1], &len);
    if (!text) { perror(argv[1]); return 1; }
    S = md_song_load(text, len, err, sizeof err);
    free(text);
    if (!S) { fprintf(stderr, "%s: %s\n", argv[1], err); return 1; }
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

    md_player_free(P);
    md_destroy(E);
done:
    md_song_free(S);
    printf("%d of %d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
