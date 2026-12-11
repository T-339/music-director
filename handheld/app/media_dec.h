/* media_dec.h: one way to read every kind of file the Media screen plays, over the single-file decoders in
 * ../third_party (dr_mp3, dr_flac, dr_wav, stb_vorbis, pl_mpeg). Each reads from the file as it goes. */
#ifndef MEDIA_DEC_H
#define MEDIA_DEC_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const unsigned char *y, *cb, *cr;   /* the planes (Cb and Cr at half size) */
    int w, h;                           /* the picture's size */
    int yp, cp, ph;                     /* the planes' widths (pitches) and the Y plane's height */
    double t;
} MdDecFrame;

typedef struct {
    const char *kind;                   /* "MP3", "FLAC", "WAV", "Ogg", "MPEG-1" */
    int rate, channels, video, has_audio, audio_done;
    double len;                         /* seconds, 0 if not known */
    double next_vt;                     /* video: about when the next picture is due */
    void *impl;
} MdDec;

MdDec *md_dec_open(const char *path, char *err, size_t n);
void md_dec_close(MdDec *d);
int md_dec_seek(MdDec *d, double t);                        /* 0, or -1 */
int md_dec_audio(MdDec *d, float *stereo, int max, double *t);   /* frames read (stereo), 0 at the end */
int md_dec_video(MdDec *d, MdDecFrame *out);                /* 0, or -1 at the end */

/* the sample pack's Ogg Vorbis recordings, whole, as mono 16-bit (md-core's MdGmDecode, for md_gm_open):
   frames, or -1 */
int md_dec_gm(const unsigned char *ogg, int bytes, int16_t **pcm);

#endif
