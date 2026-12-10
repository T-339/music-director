/* fit_run.c: make pads fit other pads (js/21-fit.js) in a backup with md-core, and save the result, for
 * tools/fit_check.js to compare with the web app doing the same.
 *   fit_run backup.json ops.json out.json
 * ops.json: a list of
 *   { "op": "fit", "pad": 2, "ref": 5 }                      choose the pad to fit to (0-based), with the suggested options
 *   { "op": "set", "len": "fold" | "leave" | "repeat" | "win1", "notes": "gentle" | "strict" | "leave", "oct": -1,
 *     "tone": true, "inst": false, "hearing": "fitted" | "original" }      change some options (the rest stay)
 *   { "op": "end", "keep": true, "where": "here" | "free" }   keep it (or cancel with keep false)
 *   { "op": "original", "pad": 2 }                           put the original back
 * Each step prints what the fitting reports (notes moved, the folded parts), as the web app's sheet says it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "md_song.h"
#include "md_json.h"

static char *slurp(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    char *b;
    long len;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
    b = (char *)malloc((size_t)len + 1);
    if (b && fread(b, 1, (size_t)len, f) != (size_t)len) { free(b); b = NULL; }
    fclose(f);
    if (b) { b[len] = 0; *n = (size_t)len; }
    return b;
}

static void report(const MdSong *s)
{
    MdFitInfo fi;
    int i;
    if (!md_song_fit_info(s, &fi)) { printf("      (no fitting open)\n"); return; }
    printf("      pad %d to pad %d: %d of %d notes moved; picks", fi.pad + 1, fi.ref + 1, fi.moved, fi.notes);
    for (i = 0; i < fi.npicks; i++) printf(" %d", fi.picks[i]);
    printf("; lengths %d/%d; %s; key %d %s, chords %s; instruments \"%s\"\n", fi.src_len, fi.ref_len, fi.melodic ? "melodic" : "drums only",
           fi.ref_key, fi.ref_scale, fi.ref_chords, fi.insts);
}

int main(int argc, char **argv)
{
    size_t n, on;
    char *text, *ops, err[200];
    MdSong *s;
    MdJson *o;
    const MdJson *op;
    int bad = 0;
    if (argc < 4 || !(text = slurp(argv[1], &n))) { fprintf(stderr, "usage: fit_run backup.json ops.json out.json\n"); return 2; }
    if (!(s = md_song_load(text, n, err, sizeof err))) { fprintf(stderr, "%s\n", err); return 2; }
    if (!(ops = slurp(argv[2], &on)) || !(o = md_json_parse(ops, on, err, sizeof err))) { fprintf(stderr, "can't read %s\n", argv[2]); return 2; }
    md_song_set_clock(s, 1.0);
    for (op = o->child; op; op = op->next) {
        const char *what = md_json_str(md_json_get(op, "op"));
        int r;
        if (!what) continue;
        if (!strcmp(what, "fit")) {
            r = md_song_fit(s, (int)md_json_num(md_json_get(op, "pad"), -1), (int)md_json_num(md_json_get(op, "ref"), -1));
            printf("fit pad %d to pad %d: %d\n", (int)md_json_num(md_json_get(op, "pad"), -1) + 1, (int)md_json_num(md_json_get(op, "ref"), -1) + 1, r);
            report(s);
        } else if (!strcmp(what, "set")) {
            MdFitInfo fi;
            MdFitOpt x;
            const char *len = md_json_str(md_json_get(op, "len")), *notes = md_json_str(md_json_get(op, "notes")), *h = md_json_str(md_json_get(op, "hearing"));
            int hearing;
            md_song_fit_info(s, &fi);
            x = fi.opt; hearing = fi.hearing;
            if (len) { if (!strncmp(len, "win", 3)) { x.len = MD_FIT_WIN; x.win = atoi(len + 3); } else x.len = !strcmp(len, "fold") ? MD_FIT_FOLD : !strcmp(len, "repeat") ? MD_FIT_REPEAT : MD_FIT_LEAVE; }
            if (notes) x.notes = !strcmp(notes, "strict") ? MD_FIT_STRICT : !strcmp(notes, "leave") ? MD_FIT_NOTES_LEAVE : MD_FIT_GENTLE;
            if (md_json_get(op, "oct")) x.oct = (int)md_json_num(md_json_get(op, "oct"), 0);
            if (md_json_get(op, "tone")) x.tone = md_json_truthy(md_json_get(op, "tone"));
            if (md_json_get(op, "inst")) x.inst = md_json_truthy(md_json_get(op, "inst"));
            if (h) hearing = !strcmp(h, "fitted");
            r = md_song_fit_set(s, &x, hearing);
            printf("set: %d\n", r);
            report(s);
        } else if (!strcmp(what, "end")) {
            const char *w = md_json_str(md_json_get(op, "where"));
            r = md_song_fit_end(s, NULL, md_json_truthy(md_json_get(op, "keep")), w && !strcmp(w, "free"));
            printf("end (%s): on pad %d\n", md_json_truthy(md_json_get(op, "keep")) ? (w ? w : "here") : "cancel", r + 1);
        } else if (!strcmp(what, "original")) {
            int pad = (int)md_json_num(md_json_get(op, "pad"), -1);
            int from = md_song_fitted_from(s, pad);   /* before it goes back (two calls in one printf run in either order) */
            r = md_song_put_original_back(s, pad);
            printf("original back on pad %d (from catch %d): %d\n", pad + 1, from, r);
        } else { printf("unknown op %s\n", what); bad++; }
    }
    {
        size_t outn;
        char *out = md_song_save(s, text, n, 1.0, &outn, err, sizeof err);
        FILE *f = out ? fopen(argv[3], "wb") : NULL;
        if (!f || fwrite(out, 1, outn, f) != outn) { fprintf(stderr, "save failed: %s\n", err); return 1; }
        fclose(f); free(out);
    }
    md_json_free(o); free(ops); md_song_free(s); free(text);
    return bad;
}
