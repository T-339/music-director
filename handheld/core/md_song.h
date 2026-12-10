/* md_song.h: md-core's song player (plain C99). Loads a web app backup and plays it on an md-core engine the
 * way the web app does: the 16th-note clock (js/06-scheduler.js), pads and their launch timing (js/09-pads.js),
 * catches looping in key (js/05-capture.js), sections and the song order (js/14-song.js), the song's drum
 * arrangement (js/24-drums.js), sections' recorded drum machine bars (js/25-drum-machine.js), turnarounds
 * (js/30-turnaround.js and js/31-song-edit.js) and the band brain's feel (humanT in js/03-brain.js).
 *
 * Loading allocates memory; playing doesn't. Call the md_player functions on the thread that calls
 * md_render (or hold a lock around both), and call md_player_run before each md_render. */
#ifndef MD_SONG_H
#define MD_SONG_H

#include <stddef.h>
#include "md_core.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MdSong MdSong;

/* Load a backup file's text (Song tab, "Save a backup" in the web app). On failure returns NULL and puts
 * a reason in err. */
MdSong *md_song_load(const char *text, size_t len, char *err, size_t errlen);
void md_song_free(MdSong *s);

typedef struct {
    float bpm;                 /* st.bpm */
    int key;                   /* st.key, 0 = C */
    int clips;                 /* catches on the shelf */
    int pads;                  /* pads with a catch on them */
    char sections[9];          /* section letters that exist, e.g. "ABC" */
    int section_bars[8];       /* bars in each, in that order */
    char order[65];            /* the song line, e.g. "ABAC" (sections may repeat) */
    int song_bars;             /* bars the song plays, with the drum arrangement's intro and ending */
} MdSongInfo;
void md_song_info(const MdSong *s, MdSongInfo *out);
/* The settings the song plays with (st in the web app), ready for md_set_settings. */
void md_song_settings(const MdSong *s, MdSettings *out);
/* Change the band brain's "human" timing wobble (st.feel.human, 0..1): 0 keeps every note on its spot. */
void md_song_set_human(MdSong *s, float human);

/* A pad (0..15) as the Pads screen shows it. Returns 1 if a catch is on it. */
typedef struct {
    int catch_index;           /* the catch on it (for md_song_catch), -1 for an empty pad */
    int lane;                  /* the one layer it plays (MdLayer), or -1 for the catch's kept layers */
    int has_fx; MdPadFx fx;    /* its own sound settings (p.fx); fx holds the defaults when has_fx is 0 */
    int turn;                  /* its turnaround: 0 off, 1 at the end, 2 every time round */
} MdPadInfo;
int md_song_pad(const MdSong *s, int pad, MdPadInfo *out);

/* The catches on the shelf, in the backup's order (newest first, as the web app keeps them). */
typedef struct {
    const char *id, *name;     /* owned by the song */
    int bars, key, stars;      /* stars 0..5 */
    int loop_len;              /* its loop, in 16th notes */
    unsigned layers, keep;     /* bit per MdLayer: layers it has, and the ones kept */
    double made;               /* when it was caught (ms since 1970), 0 if the backup doesn't say */
} MdCatchInfo;
int md_song_catches(const MdSong *s);
int md_song_catch(const MdSong *s, int i, MdCatchInfo *out);

/* Changes made on the handheld. They are saved back into the backup by md_song_save. Hold the same lock as
 * the player while making them. */
void md_song_set_stars(MdSong *s, int catch_index, int stars);
void md_song_set_pad_fx(MdSong *s, int pad, const MdPadFx *fx);   /* applies from the pad's next notes */
void md_song_swap_pads(MdSong *s, int a, int b);                    /* call md_player_swap_pads too */
unsigned md_song_changes(const MdSong *s);                          /* goes up with every change */

/* The backup again, with the handheld's changes, for the web app (or the handheld) to load: every other part
 * is written exactly as it was. text: the backup as it was loaded, or as last saved. Only the pads list and
 * the stars on the shelf are written anew; the backup's "saved" time moves on by `seconds` (the time since that
 * text was loaded or saved), so it doesn't depend on the handheld's clock. Returns text to free(), or NULL
 * (err says why). After writing the file, call md_song_saved and keep the new text for the next save. */
char *md_song_save(const MdSong *s, const char *text, size_t len, double seconds, size_t *outlen, char *err, size_t errlen);
void md_song_saved(MdSong *s);

typedef struct MdPlayer MdPlayer;

/* A player for one engine and one song. It sets the engine's settings from the song. seed: the band brain's
 * timing wobble. */
MdPlayer *md_player_new(MdEngine *e, const MdSong *s, uint32_t seed);
void md_player_free(MdPlayer *p);

void md_player_song(MdPlayer *p, int from_block);       /* "Play the song" (from a block of the song line, 0 = the start) */
void md_player_section(MdPlayer *p, char section, int loop);   /* play a section once, or loop it */
void md_player_pad(MdPlayer *p, int pad);               /* press a pad (0..15): start or stop it, on the launch timing */
void md_player_pad_now(MdPlayer *p, int pad);           /* start or stop a pad straight away */
void md_player_stop_pads(MdPlayer *p);                  /* "Stop all pads": the ones playing stop at the next bar */
void md_player_swap_pads(MdPlayer *p, int a, int b);    /* with md_song_swap_pads: playing pads keep playing */
void md_player_listen(MdPlayer *p, int catch_index);    /* "Play alone" on the shelf; -1 stops it */
void md_player_stop(MdPlayer *p);                       /* stop everything */
/* Jump ahead by whole bars in the song or section playing (for tests: to reach a later part straight away).
 * Notes already sounding carry on; notes that would have started in the skipped bars don't play. */
void md_player_skip(MdPlayer *p, int bars);

/* Schedule every 16th-note step that starts before `until` (seconds on the engine clock). The web app
 * looks 0.25 s ahead on phones: md_player_run(p, md_time(e) + 0.25) before each md_render works. */
void md_player_run(MdPlayer *p, double until);

typedef struct {
    int running;               /* the clock is running */
    int song_on;               /* a song or section is playing */
    int step;                  /* the clock's 16th-note count */
    int item, items;           /* the song's bar being played, and how many there are (with intro and ending) */
    unsigned pads_playing;     /* bit i: pad i is playing */
    unsigned pads_queued;      /* bit i: pad i is waiting to start or stop */
    int listening;             /* the catch playing alone (md_player_listen), or -1 */
    int pad_at[16];            /* a waiting pad: the clock's step it starts or stops on */
    int pad_start[16];         /* a playing pad: the step it started on (its loop counts from there) */
    int block;                 /* the song line's block being played (0 = the first), -1 for the drums' intro or ending */
    double next_time;          /* when (engine seconds) the clock's next step, `step`, is due */
} MdPlayerState;
void md_player_state(const MdPlayer *p, MdPlayerState *out);

#ifdef __cplusplus
}
#endif
#endif
