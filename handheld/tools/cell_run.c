/* cell_run.c: apply a list of cell edits (the Song tab's grid, js/31-song-edit.js) to a backup with md-core, and save
 * the result, for tools/cell_check.js to compare with the web app doing the same edits.
 *   cell_run backup.json ops.json out.json     apply the edits, write the backup with them
 *   cell_run backup.json A                     show section A's grid (to choose edits)
 * ops.json: [{ "sec": "A", "op": "delete" | "add" | "swap" | "turn" | "undo", "picks": [[bar, row], ...],
 *              "pad": 3 (for swap, 0-based) }, { "op": "keep", "clip": 0, "lane": "bass", "on": false }, ...]
 * Each edit is marked first (md_song_cells_mark), as the handheld does, so "undo" undoes the last one. */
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

static void show(MdSong *s, char k)
{
    MdCellRow r[64];
    unsigned char g[64 * 24];
    int n = md_song_cell_rows(s, k, r, 64), i, j;
    if (n < 0) { printf("no section %c\n", k); return; }
    md_song_cell_grid(s, k, 0, 24, g, 64);
    for (i = 0; i < n && i < 64; i++) {
        printf("%2d ", i);
        for (j = 0; j < 24; j++) putchar(".x^ "[g[i * 24 + j]]);
        printf("  %s%s%s (%d bars)\n", r[i].drums ? "Drum machine: " : "", r[i].name, r[i].lane >= 0 ? " (one layer)" : "", r[i].cells);
    }
}

int main(int argc, char **argv)
{
    size_t n, on;
    char *text, *ops, err[200];
    MdSong *s;
    MdJson *o;
    const MdJson *op;
    int bad = 0;
    if (argc < 3 || !(text = slurp(argv[1], &n))) { fprintf(stderr, "usage: cell_run backup.json ops.json out.json | cell_run backup.json A\n"); return 2; }
    if (!(s = md_song_load(text, n, err, sizeof err))) { fprintf(stderr, "%s\n", err); return 2; }
    if (argc == 3) { show(s, argv[2][0]); md_song_free(s); free(text); return 0; }
    if (argc < 4 || !(ops = slurp(argv[2], &on)) || !(o = md_json_parse(ops, on, err, sizeof err))) { fprintf(stderr, "can't read %s\n", argv[2]); return 2; }
    for (op = o->child; op; op = op->next) {
        const char *what = md_json_str(md_json_get(op, "op")), *sec = md_json_str(md_json_get(op, "sec"));
        const MdJson *pk = md_json_get(op, "picks"), *p;
        MdCell c[256];
        int np = 0, r;
        char k = sec ? sec[0] : 'A';
        for (p = pk ? pk->child : NULL; p && np < 256; p = p->next) { c[np].bar = (int)md_json_num(md_json_at(p, 0), -1); c[np].row = (int)md_json_num(md_json_at(p, 1), -1); np++; }
        if (!what) continue;
        if (!strcmp(what, "keep")) {
            const char *lane = md_json_str(md_json_get(op, "lane"));
            int l;
            for (l = 0; l < MD_LAY_COUNT; l++) if (lane && !strcmp(md_layer_name((MdLayer)l), lane)) break;
            md_song_set_keep(s, (int)md_json_num(md_json_get(op, "clip"), 0), l, md_json_truthy(md_json_get(op, "on")));
            printf("keep %s on catch %d: %s\n", lane, (int)md_json_num(md_json_get(op, "clip"), 0), md_json_truthy(md_json_get(op, "on")) ? "on" : "off");
            continue;
        }
        if (!strcmp(what, "undo")) { r = md_song_cells_undo(s, k); printf("undo %c: %d\n", k, r); continue; }
        if (md_song_cells_mark(s, k)) { printf("mark %c failed\n", k); bad++; continue; }
        if (!strcmp(what, "delete")) r = md_song_cells_delete(s, k, c, np);
        else if (!strcmp(what, "add")) r = md_song_cells_add(s, k, c, np);
        else if (!strcmp(what, "swap")) r = md_song_cells_swap(s, k, c, np, (int)md_json_num(md_json_get(op, "pad"), -1));
        else if (!strcmp(what, "turn")) r = md_song_cells_turn(s, k, c, np);
        else { printf("unknown op %s\n", what); bad++; continue; }
        printf("%s %c (%d picks): %d\n", what, k, np, r);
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
