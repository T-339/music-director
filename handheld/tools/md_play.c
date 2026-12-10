/* md_play.c: play a Music Director backup through md-core into a WAV file (16-bit stereo).
 *
 *   md_play backup.json out.wav                 the song (Song tab, "Play the song")
 *   md_play backup.json out.wav -what section:A  one section, once
 *   md_play backup.json out.wav -pads 0,3,5 -bars 8   pads started together, for 8 bars
 * Options: -rate 44100, -seconds N (default: the whole song plus 4 s of tail), -human X (the band brain's
 * timing wobble, 0..1; the backup's own if not given), -seed N, -voices N (default 32), -speed (report timing),
 * -float (filters in floating point, as before: to compare),
 * -info (say what's in the backup). */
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

int main(int argc, char **argv)
{
    const char *what = "song", *pads = NULL;
    int rate = 44100, voices = 32, speed = 0, info = 0, i, bars = 0;
    double seconds = 0, human = -1, pad_end = 0;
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
    if (argc < 3) { fprintf(stderr, "usage: md_play backup.json out.wav [-what song|section:A] [-pads 0,3 -bars N] [-seconds N] [-human X] [-rate N] [-seed N] [-voices N] [-speed] [-float] [-info]\n"); return 2; }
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
        else { fprintf(stderr, "md_play: don't know %s\n", argv[i]); return 2; }
    }
    text = read_file(argv[1], &len);
    if (!text) { perror(argv[1]); return 1; }
    song = md_song_load(text, len, err, sizeof err);
    free(text);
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
    p = md_player_new(e, song, seed);
    if (!p) { fprintf(stderr, "md_player_new failed\n"); return 1; }
    {
        double step = 60.0 / inf.bpm / 4;
        int nb = 0;
        if (pads) {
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
        md_render(e, buf, n);
        for (i = 0; i < 2 * n; i++) {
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
    md_player_free(p);
    md_song_free(song);
    md_destroy(e);
    return 0;
}
