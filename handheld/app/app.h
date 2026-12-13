/* app.h: what the screens (screens.c) need from the app (main.c): your song, the player, the sound thread's
 * lock, and the app's own settings. */
#ifndef APP_H
#define APP_H

#include <stddef.h>
#include "md_core.h"
#include "md_song.h"

typedef struct {
    MdSong *song;              /* NULL when there's no backup in the home folder */
    MdPlayer *player;          /* NULL without a song or without sound */
    char file[96];             /* the backup's file name */
    float bpm;
    /* the app's settings (kept in md-handheld.cfg in the home folder) */
    int style, size, slide_i;  /* text: 0 pixel, 1 smooth; 0 small, 1 medium, 2 large; slide length (app_slide_ms) */
    float pad_vol;             /* the Pads volume, 0..1.5 (st.padVol) */
    int out_mode;              /* where the sound goes: 0 found by itself (the headphone socket), 1 headphones, 2 speaker */
    int out_spk;               /* shaped for the speaker now */
    int jack;                  /* headphones in the socket: 1 yes, 0 no, -1 can't tell */
    /* the sound */
    int rate, buffer, voices;
    int gm;                    /* the sampled sounds' pack (md-gm.pack) is open */
} App;
extern App app;

/* Hold the lock around every md_player and md_song change, and around md_player_state. */
void app_lock(void);
void app_unlock(void);
/* The clock's position as heard now, in 16th-note steps (with a fraction), from a state read under the lock. */
double app_heard_step(const MdPlayerState *ps);
double app_clock(void);
const char *app_home(void);   /* the home folder */         /* seconds since the backup was loaded (md_song_set_clock) */

int app_slide_ms(int i);   /* i 0..5 */
void app_set_text(int style, int size);
void app_set_slides(int i);
void app_set_pad_volume(float v);
void app_set_output(int mode);   /* app.out_mode */
/* Save the handheld's changes as a backup the phone can load (music-director-backup-handheld.json in the home
 * folder). Returns 0 when saved; msg says what happened, for a toast. */
int app_save(char *msg, size_t n);
/* Songs: each is a backup file in the home folder (the handheld's own: Song 1 is music-director-backup-handheld.json,
 * then music-director-song-2.json ...; others, such as a backup from the phone, are opened but never written to). */
typedef struct { char file[96]; long mtime; int own, num; } AppSong;
int app_songs(AppSong *out, int max);                          /* the handheld's songs first, in order */
void app_song_name(const char *file, char *o, size_t n);       /* "Song 2", or the file's name */
int app_song_new(char *msg, size_t n);    /* saves this song, then a new one with the same pads and catches, an empty song line */
int app_song_open(const char *file, char *msg, size_t n);
int app_song_delete(const char *file, char *msg, size_t n);   /* into Home/Deleted; never the open song */
/* The song recorded to a WAV file in the home folder's Music (the Media screen plays it): what's made from start to
 * stop, before the speaker shaping. start: 0 when recording; stop: 0 when saved (msg says where). */
int app_bounce_start(const char *name, char *msg, size_t n);
int app_bounce_stop(char *msg, size_t n);
int app_bouncing(double *secs);
void app_bounce_poll(void);   /* saves this song, then opens that one. 0 when done */
void app_quit(void);
/* Get a sampled sound (MD_GM + n, MD_GMD + n) ready in the background; its stand-in plays until then.
 * Returns 1 if it is ready already. */
int app_gm_want(int code);
void app_log(const char *fmt, ...);
/* For Settings: the battery's charge (-1 unknown), the storage card's free space in GB (-1 unknown). */
int app_battery(void);
double app_free_gb(void);

#endif
