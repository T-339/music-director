/* load_check.c: does a song Lite saved open as the full app opens it? The full app (../app, Build 6.5) loads a song
 * with md-core's md_song_load and plays its pads and song from that, so this does the same and prints what it finds:
 * the catches, the pads (each one's catch and the parts it plays) and the song's parts.
 *
 *   load_check <song.json> [<pads wanted> [<song parts wanted> [<effects wanted on the pads' parts>]]]
 *
 * Exits 1 if it doesn't load, or if the counts given aren't what it holds. Plain C99, md-core unchanged. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "md_core.h"
#include "md_song.h"

int main(int argc, char **argv)
{
    FILE *f;
    char *text, err[200];
    long n;
    MdSong *s;
    MdSongInfo inf;
    int i, pads = 0, bad = 0, nfx = 0;
    if (argc < 2) { fprintf(stderr, "load_check <song.json> [pads [parts]]\n"); return 2; }
    if (!(f = fopen(argv[1], "rb"))) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    text = (char *)malloc((size_t)n + 1);
    if (!text || fread(text, 1, (size_t)n, f) != (size_t)n) { fprintf(stderr, "couldn't read %s\n", argv[1]); return 1; }
    fclose(f);
    text[n] = 0;
    if (!(s = md_song_load(text, (size_t)n, err, sizeof err))) { printf("load_check: %s does NOT load: %s\n", argv[1], err); return 1; }
    md_song_info(s, &inf);
    printf("load_check: %s loads (%ld bytes): %.0f bpm, %d catches on the shelf\n", argv[1], n, inf.bpm, inf.clips);
    for (i = 0; i < 16; i++) {
        MdPadInfo pi;
        MdCatchInfo ci;
        MdNote ev[1024];
        MdCatchShape sh;
        unsigned lanes = 0;
        int k, m;
        if (!md_song_pad(s, i, &pi) || pi.catch_index < 0 || !md_song_catch(s, pi.catch_index, &ci)) continue;
        m = md_song_catch_notes(s, pi.catch_index, ev, 1024, &sh);
        for (k = 0; k < (m > 1024 ? 1024 : m); k++) if (ci.keep >> ev[k].lane & 1) lanes |= 1u << ev[k].lane;
        printf("  pad %d: %s, %d bars, parts", i + 1, ci.name ? ci.name : "?", ci.bars);
        for (k = 0; k < 8; k++) if (lanes >> k & 1) printf(" %s", md_layer_name((MdLayer)k));
        printf("\n");
        for (k = 0; k < 8; k++) if (lanes >> k & 1) {   /* the handheld's effects (milestone FX: the catch's hhFx) */
            MdFxChain fc;
            int q;
            if (!md_song_catch_fx(s, pi.catch_index, k, &fc)) continue;
            printf("    %s effects, level %.2f:", md_layer_name((MdLayer)k), fc.level);
            for (q = 0; q < fc.n; q++) printf(" %s (%.2f %.2f %.2f)", md_fx_key(fc.slot[q].type), fc.slot[q].p[0], fc.slot[q].p[1], fc.slot[q].p[2]);
            printf("\n");
            nfx += fc.n;
        }
        pads++;
    }
    printf("  song: \"%s\"", inf.order);
    for (i = 0; inf.sections[i]; i++) printf(" %c=%d bars", inf.sections[i], inf.section_bars[i]);
    printf(", %d bars to play\n", inf.song_bars);
    if (argc > 2 && pads != atoi(argv[2])) { printf("load_check: %d pads, wanted %s\n", pads, argv[2]); bad = 1; }
    if (argc > 3 && (int)strlen(inf.order) != atoi(argv[3])) { printf("load_check: %d song parts, wanted %s\n", (int)strlen(inf.order), argv[3]); bad = 1; }
    if (argc > 4 && nfx != atoi(argv[4])) { printf("load_check: %d effects on the pads' parts, wanted %s\n", nfx, argv[4]); bad = 1; }
    md_song_free(s);
    free(text);
    return bad;
}
