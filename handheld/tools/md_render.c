/* md_render.c: render a score of notes through md-core into a WAV file.
 *
 *   md_render score.txt out.wav          render
 *   md_render -speed score.txt out.wav   also report how fast it rendered
 *   MD_OUTPUT=handheld or speaker        the handheld's own sound (md_set_output), for headphones or the speaker
 *
 * Score format, one command per line ('#' starts a comment; times and lengths in seconds):
 *   rate 44100                      sample rate (default 44100)
 *   length 3                        seconds to render (default: last note + 3)
 *   set <name> <value>              a setting: reverb delay feedback drive sidechain width warmth
 *                                   bpm filter gate pad_inst bass_inst kit gtr_tone, or mix.<layer>
 *                                   (sampled sounds by the web app's names: gm:N, and gmd:N for kits;
 *                                   inst gm:N too. The sample pack: $MD_GM or build/md-gm.pack)
 *   inst <name> <layer> t m d v     a melodic instrument note (synth, guitar, square, brass, bell,
 *                                   pluck, supersaw, organ, nylon, twang, lofi, choir)
 *   pad t m d v                     a pad note (sound from pad_inst)
 *   bass t m d v                    a bass note (sound from bass_inst)
 *   power t m d v mute              a power chord (mute 0 or 1)
 *   strum t m i1,i2,.. d v inst layer
 *   kick t v | snare t v | hat t v open | crash t v | tom t m v
 */
#include "md_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAXCMD 4096

typedef struct { char line[300]; double t; } Cmd;

static int set_setting(MdSettings *s, const char *name, const char *val)
{
    float f = (float)atof(val);
    if (strncmp(name, "mix.", 4) == 0) {
        int l = md_layer_from_name(name + 4);
        if (l < 0) return -1;
        s->mix[l] = f; return 0;
    }
    if (!strcmp(name, "reverb")) s->reverb = f;
    else if (!strcmp(name, "delay")) s->delay = f;
    else if (!strcmp(name, "feedback")) s->feedback = f;
    else if (!strcmp(name, "drive")) s->drive = f;
    else if (!strcmp(name, "sidechain")) s->sidechain = f;
    else if (!strcmp(name, "width")) s->width = f;
    else if (!strcmp(name, "warmth")) s->warmth = f;
    else if (!strcmp(name, "bpm")) s->bpm = f;
    else if (!strcmp(name, "filter")) s->filter = f;
    else if (!strcmp(name, "gate")) s->gate = atoi(val);
    else if (!strcmp(name, "pad_inst")) { int k = md_gm_code(val) >= MD_GM && md_gm_code(val) < MD_GMD ? md_gm_code(val) : md_pad_from_name(val); if (k < 0) return -1; s->pad_inst = (MdPadInst)k; }
    else if (!strcmp(name, "bass_inst")) { int k = md_gm_code(val) >= MD_GM && md_gm_code(val) < MD_GMD ? md_gm_code(val) : md_bass_from_name(val); if (k < 0) return -1; s->bass_inst = (MdBassInst)k; }
    else if (!strcmp(name, "kit")) { int k = md_gm_code(val) >= MD_GMD ? md_gm_code(val) : md_kit_from_name(val); if (k < 0) return -1; s->kit = (MdKit)k; }
    else if (!strcmp(name, "gtr_tone")) { int k = md_gm_code(val); s->gtr_tone = k >= MD_GM && k < MD_GMD ? k : -1; }
    else return -1;
    return 0;
}

static void play(MdEngine *e, const char *line)
{
    char w[8][64];
    int n = sscanf(line, "%63s %63s %63s %63s %63s %63s %63s %63s", w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7]);
    if (n < 1) return;
    if (!strcmp(w[0], "inst") && n >= 7) {
        int i = md_inst_from_name(w[1]), l = md_layer_from_name(w[2]);
        if (i < 0 || l < 0) { fprintf(stderr, "unknown instrument or layer: %s", line); return; }
        md_inst(e, (MdInst)i, (MdLayer)l, atof(w[3]), atoi(w[4]), atof(w[5]), (float)atof(w[6]));
    } else if (!strcmp(w[0], "pad") && n >= 5) md_pad_note(e, atof(w[1]), atoi(w[2]), atof(w[3]), (float)atof(w[4]));
    else if (!strcmp(w[0], "bass") && n >= 5) md_bass_note(e, atof(w[1]), atoi(w[2]), atof(w[3]), (float)atof(w[4]));
    else if (!strcmp(w[0], "power") && n >= 6) md_power_chord(e, atof(w[1]), atoi(w[2]), atof(w[3]), (float)atof(w[4]), atoi(w[5]));
    else if (!strcmp(w[0], "strum") && n >= 8) {
        int iv[8], k = 0; char *p = w[3];
        while (*p && k < 8) { iv[k++] = atoi(p); p = strchr(p, ','); if (!p) break; p++; }
        md_strum(e, atof(w[1]), atoi(w[2]), iv, k, atof(w[4]), (float)atof(w[5]),
                 (MdInst)md_inst_from_name(w[6]), (MdLayer)md_layer_from_name(w[7]));
    }
    else if (!strcmp(w[0], "kick") && n >= 3) md_kick(e, atof(w[1]), (float)atof(w[2]));
    else if (!strcmp(w[0], "snare") && n >= 3) md_snare(e, atof(w[1]), (float)atof(w[2]));
    else if (!strcmp(w[0], "hat") && n >= 4) md_hat(e, atof(w[1]), (float)atof(w[2]), atoi(w[3]));
    else if (!strcmp(w[0], "crash") && n >= 3) md_crash(e, atof(w[1]), (float)atof(w[2]));
    else if (!strcmp(w[0], "tom") && n >= 4) md_tom(e, atof(w[1]), atoi(w[2]), (float)atof(w[3]));
    else fprintf(stderr, "skipped: %s", line);
}

static void put32(FILE *f, uint32_t v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); fputc((v >> 16) & 255, f); fputc((v >> 24) & 255, f); }
static void put16(FILE *f, uint16_t v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); }

int gm_open_pack(const char *path);   /* gm_decode.c */

int main(int argc, char **argv)
{
    static Cmd cmds[MAXCMD];
    int ncmd = 0, rate = 44100, seed = 12345, speed = 0, ai = 1, i, next = 0;
    double length = -1, last = 0;
    MdSettings st;
    MdEngine *e;
    FILE *in, *out;
    char line[256];
    long frames, done = 0;
    float buf[2 * 512];
    clock_t c0;

    if (argc > 1 && !strcmp(argv[1], "-speed")) { speed = 1; ai = 2; }
    if (argc - ai < 2) { fprintf(stderr, "usage: md_render [-speed] score.txt out.wav\n"); return 2; }
    in = fopen(argv[ai], "r");
    if (!in) { perror(argv[ai]); return 1; }
    md_default_settings(&st);
    gm_open_pack(NULL);
    while (fgets(line, sizeof line, in)) {
        char a[64], b[64];
        char *h = strchr(line, '#'), *g;
        if (h) *h = 0;
        for (g = strstr(line, "gm"); g; g = strstr(g + 2, "gm")) { int c = md_gm_code(g); if (c >= 0) md_gm_prepare(c); }   /* sampled sounds ready */
        if (sscanf(line, "%63s", a) != 1) continue;
        if (!strcmp(a, "rate")) rate = atoi(line + 5);
        else if (!strcmp(a, "length")) length = atof(line + 7);
        else if (!strcmp(a, "seed")) seed = atoi(line + 5);
        else if (!strcmp(a, "set")) {
            if (sscanf(line, "set %63s %63s", a, b) != 2 || set_setting(&st, a, b)) fprintf(stderr, "bad setting: %s", line);
        } else if (ncmd < MAXCMD) {
            double t = 0;
            char tw[64];
            /* the time is the first number after the command (after inst's name and layer) */
            if (!strcmp(a, "inst")) sscanf(line, "%*s %*s %*s %63s", tw); else sscanf(line, "%*s %63s", tw);
            t = atof(tw);
            snprintf(cmds[ncmd].line, sizeof cmds[ncmd].line, "%s\n", line);
            cmds[ncmd].t = t;
            if (t > last) last = t;
            ncmd++;
        }
    }
    fclose(in);
    if (length < 0) length = last + 3.0;

    e = md_create(rate, 64, (unsigned)seed);
    if (!e) { fprintf(stderr, "md_create failed\n"); return 1; }
    md_set_settings(e, &st);
    {
        const char *o = getenv("MD_OUTPUT");
        if (o && (!strcmp(o, "handheld") || !strcmp(o, "speaker"))) md_set_output(e, 1, !strcmp(o, "speaker"));
    }

    out = fopen(argv[ai + 1], "wb");
    if (!out) { perror(argv[ai + 1]); return 1; }
    frames = (long)(length * rate);
    fwrite("RIFF", 1, 4, out); put32(out, 36 + (uint32_t)frames * 4); fwrite("WAVEfmt ", 1, 8, out);
    put32(out, 16); put16(out, 1); put16(out, 2); put32(out, (uint32_t)rate); put32(out, (uint32_t)rate * 4);
    put16(out, 4); put16(out, 16); fwrite("data", 1, 4, out); put32(out, (uint32_t)frames * 4);

    c0 = clock();
    while (done < frames) {
        int n = frames - done > 512 ? 512 : (int)(frames - done);
        double tend = (double)(done + n) / rate + 0.2;   /* schedule a little ahead, like the web app */
        while (next < ncmd) {
            int j, best = -1;
            for (j = 0; j < ncmd; j++) if (cmds[j].t >= 0 && cmds[j].t < tend && (best < 0 || cmds[j].t < cmds[best].t)) best = j;
            if (best < 0) break;
            play(e, cmds[best].line);
            cmds[best].t = -1;
            next++;
        }
        md_render(e, buf, n);
        if (getenv("MD_OUTPUT")) {
            int16_t s16[2 * 512];
            md_output(e, buf, s16, n);
            for (i = 0; i < 2 * n; i++) put16(out, (uint16_t)s16[i]);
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
        printf("rendered %.2f s of audio in %.3f s (%.1fx real time), peak voices %d, stolen %u\n",
               length, secs, secs > 0 ? length / secs : 0, s.voices_peak, s.voices_stolen);
    }
    md_destroy(e);
    return 0;
}
