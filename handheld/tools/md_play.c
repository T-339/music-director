/* md_play.c: play a Music Director backup through md-core into a WAV file (16-bit stereo).
 *
 *   md_play backup.json out.wav                 the song (Song tab, "Play the song")
 *   md_play backup.json out.wav -what section:A  one section, once
 *   md_play backup.json out.wav -pads 0,3,5 -bars 8   pads started together, for 8 bars
 *   md_play backup.json out.wav -what band -bars 32 -energy 0.7   the band (with -pads too: the band and the pads)
 * Options: -rate 44100, -seconds N (default: the whole song plus 4 s of tail), -human X (the band brain's
 * timing wobble, 0..1; the backup's own if not given), -seed N, -voices N (default 64, as the app), -speed (report timing),
 * -float (filters in floating point, as before: to compare),
 * -info (say what's in the backup), -log (the band: what it does each bar), -energy X (the band's energy, 0..1),
 * -brain 0|1, -catch N file.json (the band: catch the last N bars at the end, and write the catch). */
#include "md_core.h"
#include "md_song.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void put32(FILE *f, uint32_t v) { unsigned char b[4] = { (unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24) }; fwrite(b, 1, 4, f); }
static void put16(FILE *f, uint16_t v) { unsigned char b[2] = { (unsigned char)v, (unsigned char)(v >> 8) }; fwrite(b, 1, 2, f); }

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

int gm_open_pack(const char *path);   /* gm_decode.c */

int main(int argc, char **argv)
{
    const char *what = "song", *pads = NULL;
    int rate = 44100, voices = 64, speed = 0, info = 0, i, bars = 0;
    double seconds = 0, human = -1, pad_end = 0, energy = -1;
    int log = 0, brain = -1, catch_bars = 0, last_bar = -1;
    const char *catch_out = NULL, *gm = NULL;
    unsigned seed = 12345;
    char err[200], *text;
    size_t len;
    MdSong *song;
    MdEngine *e;
    MdPlayer *p;
    MdSongInfo inf;
    FILE *out;
    long frames, done = 0;
    float buf[2 * 1024];
    clock_t c0;
    if (argc < 3) { fprintf(stderr, "usage: md_play backup.json out.wav [-what song|section:A] [-pads 0,3 -bars N] [-seconds N] [-human X] [-rate N] [-seed N] [-voices N] [-speed] [-float] [-info] [-gm pack|none]\n"); return 2; }
    for (i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "-what") && i + 1 < argc) what = argv[++i];
        else if (!strcmp(argv[i], "-pads") && i + 1 < argc) pads = argv[++i];
        else if (!strcmp(argv[i], "-bars") && i + 1 < argc) bars = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-seconds") && i + 1 < argc) seconds = atof(argv[++i]);
        else if (!strcmp(argv[i], "-human") && i + 1 < argc) human = atof(argv[++i]);
        else if (!strcmp(argv[i], "-rate") && i + 1 < argc) rate = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-seed") && i + 1 < argc) seed = (unsigned)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "-voices") && i + 1 < argc) voices = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-speed")) speed = 1;
        else if (!strcmp(argv[i], "-float")) md_fixed_filters(0);
        else if (!strcmp(argv[i], "-info")) info = 1;
        else if (!strcmp(argv[i], "-log")) log = 1;
        else if (!strcmp(argv[i], "-energy") && i + 1 < argc) energy = atof(argv[++i]);
        else if (!strcmp(argv[i], "-brain") && i + 1 < argc) brain = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-catch") && i + 2 < argc) { catch_bars = atoi(argv[++i]); catch_out = argv[++i]; }
        else if (!strcmp(argv[i], "-gm") && i + 1 < argc) gm = argv[++i];
        else { fprintf(stderr, "md_play: don't know %s\n", argv[i]); return 2; }
    }
    {
        clock_t g0 = clock();
        int ok = gm_open_pack(gm);
        text = read_file(argv[1], &len);
        if (!text) { perror(argv[1]); return 1; }
        song = md_song_load(text, len, err, sizeof err);
        if (info || log) {
            if (ok) fprintf(stderr, "sampled sounds: %.1f MB ready in %.2f s\n", md_gm_bytes() / 1048576.0, (double)(clock() - g0) / CLOCKS_PER_SEC);
            else fprintf(stderr, "sampled sounds: no sample pack (their stand-ins play)\n");
        }
        free(text);
    }
    if (!song) { fprintf(stderr, "%s: %s\n", argv[1], err); return 1; }
    if (human >= 0) md_song_set_human(song, (float)human);
    md_song_info(song, &inf);
    if (info) {
        printf("tempo %.0f bpm, key %d, %d catches, %d pads, sections:", inf.bpm, inf.key, inf.clips, inf.pads);
        for (i = 0; inf.sections[i]; i++) printf(" %c (%d bars)", inf.sections[i], inf.section_bars[i]);
        printf(", song %s (%d bars with the drums' intro and ending)\n", inf.order[0] ? inf.order : "(empty)", inf.song_bars);
    }

    e = md_create(rate, voices, seed);
    if (!e) { fprintf(stderr, "md_create failed\n"); return 1; }
    {   /* MD_OUTPUT=handheld or speaker: the handheld's own sound (md_set_output) */
        const char *o = getenv("MD_OUTPUT");
        if (o && (!strcmp(o, "handheld") || !strcmp(o, "speaker"))) md_set_output(e, 1, !strcmp(o, "speaker"));
    }
    p = md_player_new(e, song, seed);
    if (!p) { fprintf(stderr, "md_player_new failed\n"); return 1; }
    {
        double step = 60.0 / inf.bpm / 4;
        int nb = 0;
        if (!strcmp(what, "band")) {
            MdBandSet bs = *md_song_band(song);
            if (energy >= 0) bs.inten = (float)energy;
            if (brain >= 0) bs.brain = brain;
            if (human >= 0) bs.human = (float)human;   /* the band's Feel too */
            md_band_set(md_player_band_get(p), &bs);
            md_player_band(p, 1);
            nb = bars > 0 ? bars : 16;
            if (pads) { const char *s = pads; while (*s) { md_player_pad(p, atoi(s)); while (*s && *s != ',') s++; if (*s) s++; } }
            pads = "band";   /* play nb bars, then let it ring out */
        } else if (pads) {
            const char *s = pads;
            while (*s) { md_player_pad(p, atoi(s)); while (*s && *s != ',') s++; if (*s) s++; }
            nb = bars > 0 ? bars : 4;
        } else if (!strncmp(what, "section:", 8)) {
            md_player_section(p, what[8], 0);
            for (i = 0; inf.sections[i]; i++) if (inf.sections[i] == what[8]) nb = inf.section_bars[i];
        } else {
            md_player_song(p, 0);
            nb = inf.song_bars;
        }
        if (seconds <= 0) seconds = 0.12 + nb * 16 * step + 4;
        pad_end = 0.12 + nb * 16 * step - 1e-6;
    }

    out = fopen(argv[2], "wb");
    if (!out) { perror(argv[2]); return 1; }
    frames = (long)(seconds * rate);
    fwrite("RIFF", 1, 4, out); put32(out, 36 + (uint32_t)frames * 4); fwrite("WAVEfmt ", 1, 8, out);
    put32(out, 16); put16(out, 1); put16(out, 2); put32(out, (uint32_t)rate); put32(out, (uint32_t)rate * 4);
    put16(out, 4); put16(out, 16); fwrite("data", 1, 4, out); put32(out, (uint32_t)frames * 4);
    c0 = clock();
    while (done < frames) {
        int n = frames - done > 1024 ? 1024 : (int)(frames - done);
        double until = md_time(e) + 0.25;   /* the web app plans 0.25 s ahead on phones */
        if (pads && until > pad_end) until = pad_end;   /* the pads play for that many bars, then ring out */
        md_player_run(p, until);
        if (log) {
            MdPlayerState ps; MdBandInfo bi;
            md_player_state(p, &ps);
            md_band_info(md_player_band_get(p), &bi);
            if (ps.step / 16 != last_bar) {
                last_bar = ps.step / 16;
                printf("bar %3d  %-4s %-15s energy %.2f arranged %.2f  layers %03x  fill %d  lead %s  rise %s %.2f%s%s\n", last_bar, bi.chord, bi.section,
                       bi.energy, bi.arranged, bi.layers, bi.fill, bi.lead, bi.rise, bi.rise_level,
                       bi.msgs ? "  | " : "", bi.msgs ? bi.msg : "");
            }
        }
        md_render(e, buf, n);
        if (getenv("MD_OUTPUT")) {
            int16_t s16[2 * 4096];
            int k;
            for (k = 0; k < n; k += 4096) {
                int m = n - k > 4096 ? 4096 : n - k;
                md_output(e, buf + 2 * k, s16, m);
                for (i = 0; i < 2 * m; i++) put16(out, (uint16_t)s16[i]);
            }
        } else for (i = 0; i < 2 * n; i++) {
            float x = buf[i] * 32767.0f;
            if (x > 32767) x = 32767;
            if (x < -32768) x = -32768;
            put16(out, (uint16_t)(int16_t)(x < 0 ? x - 0.5f : x + 0.5f));
        }
        done += n;
    }
    fclose(out);
    if (speed) {
        double secs = (double)(clock() - c0) / CLOCKS_PER_SEC;
        MdStats s; md_stats(e, &s);
        printf("rendered %.2f s of audio in %.3f s (%.1fx real time), peak voices %d, stolen %u, dropped %u\n",
               seconds, secs, secs > 0 ? seconds / secs : 0, s.voices_peak, s.voices_stolen, s.notes_dropped);
    }
    if (log && !strcmp(what, "band")) {   /* notes per layer and kind, in the bars played (as web_song.js counts them) */
        static MdBandNote nt[16384];
        int n = md_band_notes(md_player_band_get(p), 0, nt, 16384), k, j, cnt[8][16] = { { 0 } };
        for (k = 0; k < n; k++) if (nt[k].abs < bars * 16) cnt[nt[k].lane][nt[k].kind]++;
        printf("notes:");
        for (k = 0; k < 8; k++) for (j = 0; j < 16; j++) if (cnt[k][j]) printf(" %s/%s=%d", md_layer_name((MdLayer)k), md_band_kind_name(j), cnt[k][j]);
        printf("\n");
    }
    if (catch_out) {
        int pad, ci;
        MdCatchInfo ci_info;
        ci = md_player_band_catch(p, song, catch_bars, "Catch", &pad, err, sizeof err);
        if (ci < 0) { fprintf(stderr, "catch: %s\n", err); return 1; }
        md_song_catch(song, ci, &ci_info);
        printf("caught %d bars (catch %d, %s), on pad %d, layers %03x\n", ci_info.bars, ci, ci_info.name, pad, ci_info.layers);
        {   /* the backup with it, for the phone */
            char *t2; size_t l2, l1;
            char *t1 = read_file(argv[1], &l1);
            t2 = t1 ? md_song_save(song, t1, l1, 60, &l2, err, sizeof err) : NULL;
            if (!t2) { fprintf(stderr, "save: %s\n", err); return 1; }
            { FILE *f = fopen(catch_out, "wb"); if (!f) { perror(catch_out); return 1; } fwrite(t2, 1, l2, f); fclose(f); }
            free(t1); free(t2);
        }
    }
    md_player_free(p);
    md_song_free(song);
    md_destroy(e);
    return 0;
}
