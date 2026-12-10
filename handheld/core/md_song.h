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

typedef struct MdPlayer MdPlayer;

/* A player for one engine and one song. It sets the engine's settings from the song. seed: the band brain's
 * timing wobble. */
MdPlayer *md_player_new(MdEngine *e, const MdSong *s, uint32_t seed);
void md_player_free(MdPlayer *p);

void md_player_song(MdPlayer *p, int from_block);       /* "Play the song" (from a block of the song line, 0 = the start) */
void md_player_section(MdPlayer *p, char section, int loop);   /* play a section once, or loop it */
void md_player_pad(MdPlayer *p, int pad);               /* press a pad (0..15): start or stop it, on the launch timing */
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
} MdPlayerState;
void md_player_state(const MdPlayer *p, MdPlayerState *out);

#ifdef __cplusplus
}
#endif
#endif
