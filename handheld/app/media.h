/* media.h: the Media screen's player (Phase 4). Music (MP3, FLAC, WAV, Ogg) and video (MPEG-1 .mpg, made on a PC
 * with tools/to_handheld_video.*) from the storage card.
 *
 * The rule from the BRIEFING: decoding happens on its own thread into a buffer, never in the sound callback, and
 * nothing is loaded whole: files stream from the card. The sound callback only mixes the buffer in as one more
 * channel (media_mix), so a track can play under the pads and the song and costs them almost nothing. */
#ifndef MEDIA_H
#define MEDIA_H

typedef struct {
    char path[512];
    const char *name;     /* the file's name, in path */
    char folder[64];      /* the folder it's in, from the card's top */
    int video;
} MediaItem;

typedef struct {
    int on;               /* a track is open */
    int index;            /* the item playing (media_item), or -1 */
    int paused, video, seeking, ended, error;
    double pos, len;      /* seconds; len 0 if not known yet */
    int rate, channels;   /* the file's */
    double cpu;           /* the decoder thread's share of the chip, lately (0 to 1) */
    int underruns;        /* times the buffer ran dry */
    int shown, skipped;   /* video pictures shown, and skipped because the drawing fell behind */
    char msg[96];         /* why it couldn't play, if error */
} MediaState;

/* a video frame, for SDL_UpdateYUVTexture (IYUV: Y, then Cb, then Cr) */
typedef struct {
    int w, h;             /* the picture's size */
    const unsigned char *y, *cb, *cr;
    int ypitch, cpitch;
    double t;
} MediaFrame;

int media_init(int out_rate, int out_buffer);   /* starts the decoder thread; out_buffer: the sound buffer in frames */
void media_shutdown(void);                      /* only on a PC check (the system takes it all back otherwise) */

/* the storage card's music and videos: dir if given (MD_MEDIA on a PC), else the second card (found in
   /proc/mounts), then Music and Videos in home. Returns how many. */
int media_scan(const char *home);
int media_count(void);
const MediaItem *media_item(int i);
const char *media_where(void);                 /* the folder searched, for the screen */

int media_play(int index);                     /* open it and start playing (stops what was playing) */
void media_pause(int paused);
void media_stop(void);
void media_seek(double by_seconds);            /* back or forward from where it is */
void media_set_volume(float v);                /* 0 to 1.5 */
float media_volume(void);
void media_state(MediaState *out);

/* called from the sound callback: add what's due to buf (stereo float, n frames) */
void media_mix(float *buf, int n);

/* video: the frame to show now, or NULL if the one shown is still right. Call media_frame_done after using it. */
const MediaFrame *media_frame_due(void);
void media_frame_done(void);

#endif
