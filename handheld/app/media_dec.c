/* media_dec.c: the decoders behind media_dec.h. The libraries are other people's code, kept as they came in
 * ../third_party (see ../third_party/README.md for where from and their licences); their own warnings are hushed
 * here so the app's build stays clean. */
#define _GNU_SOURCE
#include "media_dec.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#pragma GCC diagnostic ignored "-Wtype-limits"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_SIMD           /* plain C: the RG280V's MIPS has none of the SIMD dr_mp3 knows */
#include "../third_party/dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_SIMD
#define DR_FLAC_NO_OGG
#include "../third_party/dr_flac.h"
#define DR_WAV_IMPLEMENTATION
#include "../third_party/dr_wav.h"
#define STB_VORBIS_NO_PUSHDATA_API
#include "../third_party/stb_vorbis.c"
#define PL_MPEG_IMPLEMENTATION
#include "../third_party/pl_mpeg.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

enum { K_MP3, K_FLAC, K_WAV, K_OGG, K_MPG };

int md_dec_gm(const unsigned char *ogg, int bytes, int16_t **pcm)
{
    int ch = 0, rate = 0, n, i;
    short *out = NULL;
    n = stb_vorbis_decode_memory(ogg, bytes, &ch, &rate, &out);
    if (n <= 0 || !out || ch < 1) { free(out); return -1; }
    if (ch > 1)   /* the recordings are mono; mix down anything that isn't */
        for (i = 0; i < n; i++) { int k, s = 0; for (k = 0; k < ch; k++) s += out[i * ch + k]; out[i] = (short)(s / ch); }
    *pcm = (int16_t *)out;
    return n;
}

typedef struct {
    int k, inited;
    drmp3 mp3;
    drflac *flac;
    drwav wav;
    stb_vorbis *ogg;
    plm_t *plm;
    unsigned long long frame;       /* source frames read so far (for the time) */
    float tmp[2 * 4096 * 4];        /* the file's own channels, before they're made stereo */
    double vstep, last_vt;
} Impl;

/* an MP3's length without decoding it all: the Xing/Info or VBRI frame count if there is one, else from the first
   frame's bit rate (right for files made at a constant rate) */
static double mp3_length(const char *path)
{
    static const int BR1[16] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 };
    static const int BR2[16] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0 };
    static const int SR[3] = { 44100, 48000, 32000 };
    unsigned char b[4096];
    FILE *f = fopen(path, "rb");
    long size, off = 0;
    size_t n;
    int i;
    double len = 0;
    if (!f) return 0;
    fseek(f, 0, SEEK_END); size = ftell(f);
    fseek(f, 0, SEEK_SET);
    n = fread(b, 1, 10, f);
    if (n == 10 && !memcmp(b, "ID3", 3)) off = 10 + ((b[6] & 127) << 21 | (b[7] & 127) << 14 | (b[8] & 127) << 7 | (b[9] & 127)) + ((b[5] & 0x10) ? 10 : 0);
    fseek(f, off, SEEK_SET);
    n = fread(b, 1, sizeof b, f);
    fclose(f);
    for (i = 0; i + 4 < (int)n; i++) {
        int ver, lay, bri, sri, mono, br, sr, spf, side;
        if (b[i] != 0xFF || (b[i + 1] & 0xE0) != 0xE0) continue;
        ver = (b[i + 1] >> 3) & 3; lay = (b[i + 1] >> 1) & 3; bri = b[i + 2] >> 4; sri = (b[i + 2] >> 2) & 3; mono = (b[i + 3] >> 6) == 3;
        if (ver == 1 || lay != 1 || bri == 0 || bri == 15 || sri == 3) continue;
        br = ver == 3 ? BR1[bri] : BR2[bri];
        sr = SR[sri] >> (ver == 3 ? 0 : ver == 2 ? 1 : 2);
        spf = ver == 3 ? 1152 : 576;
        side = ver == 3 ? (mono ? 17 : 32) : (mono ? 9 : 17);
        if (i + 4 + side + 12 < (int)n && (!memcmp(b + i + 4 + side, "Xing", 4) || !memcmp(b + i + 4 + side, "Info", 4))) {
            const unsigned char *x = b + i + 4 + side + 4;
            if (x[3] & 1) { unsigned long fr = (unsigned long)x[4] << 24 | x[5] << 16 | x[6] << 8 | x[7]; return (double)fr * spf / sr; }
        }
        if (i + 4 + 32 + 18 < (int)n && !memcmp(b + i + 4 + 32, "VBRI", 4)) {
            const unsigned char *x = b + i + 4 + 32;
            unsigned long fr = (unsigned long)x[14] << 24 | x[15] << 16 | x[16] << 8 | x[17];
            return (double)fr * spf / sr;
        }
        len = (double)(size - off - i) * 8.0 / (br * 1000.0);
        break;
    }
    return len;
}

static const char *ext(const char *p) { const char *x = strrchr(p, '.'); return x ? x : ""; }

MdDec *md_dec_open(const char *path, char *err, size_t n)
{
    MdDec *d = (MdDec *)calloc(1, sizeof *d);
    Impl *m = (Impl *)calloc(1, sizeof *m);
    const char *x = ext(path);
    if (!d || !m) { free(d); free(m); snprintf(err, n, "out of memory"); return NULL; }
    d->impl = m; d->has_audio = 1;
    if (!strcasecmp(x, ".mp3")) {
        m->k = K_MP3; d->kind = "MP3";
        if (!drmp3_init_file(&m->mp3, path, NULL)) { snprintf(err, n, "not an MP3 it can read"); goto fail; }
        m->inited = 1;
        d->rate = (int)m->mp3.sampleRate; d->channels = (int)m->mp3.channels;
        d->len = mp3_length(path);
    } else if (!strcasecmp(x, ".flac")) {
        m->k = K_FLAC; d->kind = "FLAC";
        if (!(m->flac = drflac_open_file(path, NULL))) { snprintf(err, n, "not a FLAC file it can read"); goto fail; }
        d->rate = (int)m->flac->sampleRate; d->channels = m->flac->channels;
        d->len = m->flac->totalPCMFrameCount ? (double)m->flac->totalPCMFrameCount / d->rate : 0;
    } else if (!strcasecmp(x, ".wav")) {
        drwav_uint64 fr = 0;
        m->k = K_WAV; d->kind = "WAV";
        if (!drwav_init_file(&m->wav, path, NULL)) { snprintf(err, n, "not a WAV file it can read"); goto fail; }
        m->inited = 1;
        d->rate = (int)m->wav.sampleRate; d->channels = m->wav.channels;
        if (drwav_get_length_in_pcm_frames(&m->wav, &fr) == DRWAV_SUCCESS) d->len = (double)fr / d->rate;
    } else if (!strcasecmp(x, ".ogg")) {
        int e = 0;
        stb_vorbis_info vi;
        m->k = K_OGG; d->kind = "Ogg";
        if (!(m->ogg = stb_vorbis_open_filename(path, &e, NULL))) { snprintf(err, n, "not an Ogg Vorbis file it can read"); goto fail; }
        vi = stb_vorbis_get_info(m->ogg);
        d->rate = (int)vi.sample_rate; d->channels = vi.channels;
        d->len = stb_vorbis_stream_length_in_seconds(m->ogg);
    } else if (!strcasecmp(x, ".mpg") || !strcasecmp(x, ".mpeg")) {
        m->k = K_MPG; d->kind = "MPEG-1";
        if (!(m->plm = plm_create_with_filename(path))) { snprintf(err, n, "can't open it"); goto fail; }
        if (!plm_probe(m->plm, 5000 * 1024) || plm_get_num_video_streams(m->plm) < 1) {
            snprintf(err, n, "not an MPEG-1 video (convert it with tools/to_handheld_video)"); goto fail;
        }
        d->video = 1;
        d->has_audio = plm_get_num_audio_streams(m->plm) > 0;
        plm_set_audio_enabled(m->plm, d->has_audio);
        d->rate = d->has_audio ? plm_get_samplerate(m->plm) : 0; d->channels = d->has_audio ? 2 : 0;
        d->len = plm_get_duration(m->plm);
        m->vstep = plm_get_framerate(m->plm) > 0 ? 1.0 / plm_get_framerate(m->plm) : 0.04;
        d->next_vt = 0;
    } else { snprintf(err, n, "not a kind of file it plays"); goto fail; }
    if (!d->video && (d->rate <= 0 || d->channels <= 0)) { snprintf(err, n, "no sound in it"); goto fail; }
    return d;
fail:
    md_dec_close(d);
    return NULL;
}

void md_dec_close(MdDec *d)
{
    Impl *m;
    if (!d) return;
    if ((m = (Impl *)d->impl) != NULL) {
        if (m->k == K_MP3 && m->inited) drmp3_uninit(&m->mp3);
        if (m->flac) drflac_close(m->flac);
        if (m->k == K_WAV && m->inited) drwav_uninit(&m->wav);
        if (m->ogg) stb_vorbis_close(m->ogg);
        if (m->plm) plm_destroy(m->plm);
        free(m);
    }
    free(d);
}

int md_dec_seek(MdDec *d, double t)
{
    Impl *m = (Impl *)d->impl;
    unsigned long long fr = (unsigned long long)(t * (d->rate > 0 ? d->rate : 1));
    int ok = 0;
    switch (m->k) {
    case K_MP3: ok = drmp3_seek_to_pcm_frame(&m->mp3, fr); break;
    case K_FLAC: ok = drflac_seek_to_pcm_frame(m->flac, fr); break;
    case K_WAV: ok = drwav_seek_to_pcm_frame(&m->wav, fr); break;
    case K_OGG: ok = stb_vorbis_seek(m->ogg, (unsigned)fr); break;
    case K_MPG:
        ok = plm_seek(m->plm, t, 0);
        d->audio_done = 0; d->next_vt = t; m->last_vt = t;
        break;
    }
    if (!ok) return -1;
    m->frame = fr;
    return 0;
}

int md_dec_audio(MdDec *d, float *out, int max, double *t)
{
    Impl *m = (Impl *)d->impl;
    int ch = d->channels, got = 0, i;
    if (max > 4096) max = 4096;
    if (t) *t = d->rate > 0 ? (double)m->frame / d->rate : 0;
    if (m->k == K_MPG) {
        plm_samples_t *s;
        if (!d->has_audio || d->audio_done) return 0;
        if (!(s = plm_decode_audio(m->plm))) { d->audio_done = 1; return 0; }
        got = (int)s->count < max ? (int)s->count : max;
        memcpy(out, s->interleaved, sizeof(float) * 2 * (size_t)got);
        if (t) *t = s->time;
        m->frame += (unsigned long long)got;
        return got;
    }
    switch (m->k) {
    case K_MP3: got = (int)drmp3_read_pcm_frames_f32(&m->mp3, (drmp3_uint64)max, m->tmp); break;
    case K_FLAC: got = (int)drflac_read_pcm_frames_f32(m->flac, (drflac_uint64)max, m->tmp); break;
    case K_WAV: got = (int)drwav_read_pcm_frames_f32(&m->wav, (drwav_uint64)max, m->tmp); break;
    case K_OGG: got = stb_vorbis_get_samples_float_interleaved(m->ogg, ch, m->tmp, max * ch); break;
    }
    if (got <= 0) return 0;
    for (i = 0; i < got; i++) {   /* to stereo: one channel to both sides, or the first two of several */
        out[2 * i] = m->tmp[i * ch];
        out[2 * i + 1] = m->tmp[i * ch + (ch > 1 ? 1 : 0)];
    }
    m->frame += (unsigned long long)got;
    return got;
}

int md_dec_video(MdDec *d, MdDecFrame *o)
{
    Impl *m = (Impl *)d->impl;
    plm_frame_t *f;
    if (m->k != K_MPG || !(f = plm_decode_video(m->plm))) return -1;
    o->y = f->y.data; o->cb = f->cb.data; o->cr = f->cr.data;
    o->w = (int)f->width; o->h = (int)f->height;
    o->yp = (int)f->y.width; o->cp = (int)f->cb.width; o->ph = (int)f->y.height;
    o->t = f->time;
    m->last_vt = f->time;
    d->next_vt = f->time + m->vstep;
    return 0;
}
