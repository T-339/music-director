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
#include "md_band.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MdSong MdSong;
typedef struct MdPlayer MdPlayer;
#define MD_SCRATCH (-2)        /* md_player_listen's catch for the composition being written (md_song_scratch) */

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
    char cur;                  /* the section chosen (SONG.cur) */
    int rec_loops;             /* loops a recording takes (st.recLoops), 0 for "until I stop" */
    char scale[16];            /* st.scale: "aeolian", "dorian", "ionian"... */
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
    int order;                 /* its place on the shelf (0 = first): the catches made on the handheld come first, newest first */
    int made_here;             /* made on the handheld (a fitting or a composition) since loading */
    int pending;               /* a fitting being listened to: not on the shelf until it is kept */
    int off_shelf;             /* deleted while pads play it: kept for them, not shown on the shelf (c.shelf = false) */
} MdCatchInfo;
int md_song_catches(const MdSong *s);
int md_song_catch(const MdSong *s, int i, MdCatchInfo *out);

/* Changes made on the handheld. They are saved back into the backup by md_song_save. Hold the same lock as
 * the player while making them. */
void md_song_set_stars(MdSong *s, int catch_index, int stars);
void md_song_set_pad_fx(MdSong *s, int pad, const MdPadFx *fx);   /* applies from the pad's next notes */
/* The handheld's effects on a part (lane, MdLayer) of a catch: its chain (milestone FX of Lite; saved as the catch's
 * hhFx, which the phone leaves out). A pad's catch and the catch listened to in Compose are copies of the catch, so they
 * carry its chain as it was when they were made; a song's sections play the chain of the catch they came from, as it is
 * now, while that catch exists. md_song_catch_fx returns 1 if the part has one. Heard from the part's
 * next notes, once md_fx_reserve has been called on the player's engine (else everything plays as the phone plays it).
 * catch_index MD_SCRATCH: the composition being listened to (md_song_scratch), for a chain not yet saved; never saved. */
int md_song_catch_fx(const MdSong *s, int catch_index, int lane, MdFxChain *out);
int md_song_set_catch_fx(MdSong *s, int catch_index, int lane, const MdFxChain *fx);
void md_song_swap_pads(MdSong *s, int a, int b);                    /* call md_player_swap_pads too */
unsigned md_song_changes(const MdSong *s);                          /* goes up with every change */
/* "Add to pads" on the shelf (assignPad): the catch goes on the first empty pad, with no settings of its own and
 * a turnaround at the end unless st.turnNew is off; the catch is kept on the shelf. Returns the pad, or -1 if
 * every pad has a catch on it. */
int md_song_put_on_pad(MdSong *s, int catch_index);
/* The editor's "Add this layer to pads": the same, with the pad playing just that layer (MdLayer; -1 for its kept layers). */
int md_song_put_layer_on_pad(MdSong *s, int catch_index, int lane);
/* "Empty this pad": the catch stays on the shelf. Call md_player_pad_cleared too. */
void md_song_empty_pad(MdSong *s, int pad);
/* The shelf's Delete: the catch goes from the shelf. Pads playing it keep it (Build 6.1; the phone empties them): it
 * stays in the backup off the shelf (c.shelf = false, MdCatchInfo.off_shelf) until no pad plays it, then it goes at
 * the next save. With no pad playing it, it's gone (md_song_catch says 0). The song's sections keep their own copies.
 * Catch numbers don't move. Returns the pads that keep it, a bit each (0: gone), or -1 (no such catch, off the shelf
 * already, or a fitting is being listened to). */
int md_song_delete_catch(MdSong *s, int catch_index);
/* How many of the song's blocks play this catch from the shelf (old sections without their own copy): deleting it
 * silences them once saved. 0 for most catches. */
int md_song_catch_needed(const MdSong *s, int catch_index);
/* The shelf's layer buttons (c.keep[k]): pads and "play alone" play only the kept layers, from their next notes. */
void md_song_set_keep(MdSong *s, int catch_index, int lane, int keep);
/* The pad's turnaround (p.turn): 0 off, 1 when it ends, 2 every loop (the phone offers 2 only for loops of 2 bars
 * or more). Heard from the pad's next bars. */
void md_song_set_turn(MdSong *s, int pad, int turn);

/* The backup again, with the handheld's changes, for the web app (or the handheld) to load: every other part
 * is written exactly as it was. text: the backup as it was loaded, or as last saved. Only the pads list and
 * the stars on the shelf (and SONG, when sections were recorded) are written anew; the backup's "saved" time moves on by `seconds` (the time since that
 * text was loaded or saved), so it doesn't depend on the handheld's clock. Returns text to free(), or NULL
 * (err says why). After writing the file, call md_song_saved and keep the new text for the next save. */
char *md_song_save(const MdSong *s, const char *text, size_t len, double seconds, size_t *outlen, char *err, size_t errlen);
void md_song_saved(MdSong *s);

/* Catches made on the handheld get times on the backup's own clock: its "saved" time plus `seconds`, the time since the
 * backup was loaded (as md_song_save moves it on). Call it before making one. */
void md_song_set_clock(MdSong *s, double seconds);

/* Making a pad fit another pad (js/21-fit.js): its length folded or trimmed to the other pad's loop, its notes nudged
 * onto the other pad's chords, an octave move, and the other pad's tone, space and instrument. The original catch is
 * never changed: the fitted version is a new catch, and the pad plays it while it is being listened to. Hold the
 * player's lock for all of these; not while recording. */
enum { MD_FIT_LEAVE, MD_FIT_REPEAT, MD_FIT_FOLD, MD_FIT_WIN };        /* len */
enum { MD_FIT_GENTLE, MD_FIT_STRICT, MD_FIT_NOTES_LEAVE };            /* notes */
typedef struct {
    int len, win;              /* the length (MD_FIT_WIN: just part `win` of the longer pad) */
    int notes;                 /* fit its notes to the other pad's chords, gently or strictly, or leave them */
    int oct;                   /* -2..2 octaves */
    int tone;                  /* match the other pad's tone and space */
    int inst;                  /* use the other pad's instrument */
} MdFitOpt;
/* Fit `pad` to `ref` (choosing again starts afresh with the options the web app suggests). The pad plays the fitted
 * version straight away. Returns 0, or -1 (an empty pad, the same pad, or out of memory). */
int md_song_fit(MdSong *s, int pad, int ref);
/* New options, and which version the pad plays (hearing: 1 the fitted one, 0 the original). 0 or -1. */
int md_song_fit_set(MdSong *s, const MdFitOpt *opt, int hearing);
/* "Keep it on pad i" (free 0), "Put it on a free pad" (free 1), or Cancel (keep 0). The pad gets its own catch and
 * settings back, and a kept fitting goes on the shelf as "<name> (fits pad n)": on the pad (playing on if it was), or
 * on the first empty pad (if there is none it goes on the pad itself). Returns the pad it went on, or -1. player: to
 * stop a free pad's leftovers (or NULL). */
int md_song_fit_end(MdSong *s, MdPlayer *p, int keep, int free);
typedef struct {
    int on, pad, ref;          /* a fitting is open */
    int src;                   /* the pad's own catch (md_song_catch index): the pad plays the fitted one meanwhile */
    int src_len, ref_len;      /* the two loops, in 16th notes */
    int melodic;               /* the pad plays more than drums (the notes and octave options apply) */
    int notes, moved;          /* notes fitted, and how many of them moved */
    int npicks, picks[64];     /* folding: the part each bar (or beat) came from */
    int ref_key;               /* the other pad's key and scale ("minor", "dorian"...) and its chords, "Cm D# G#" */
    char ref_scale[20], ref_chords[96];
    char insts[64];            /* the other pad's instruments, "pluck, pulse" ("": no instrument to borrow) */
    MdFitOpt opt;
    int hearing;
} MdFitInfo;
int md_song_fit_info(const MdSong *s, MdFitInfo *out);
/* "Put the original back": a pad playing a fitted catch goes back to the catch it was fitted from, with the settings
 * it had then. md_song_fitted_from gives that catch (md_song_catch index), or -1 if the pad's catch isn't a fitting
 * or its original has gone. md_song_put_original_back returns 0 or -1. */
int md_song_fitted_from(const MdSong *s, int pad);
int md_song_put_original_back(MdSong *s, int pad);

/* Editing a pad's notes (Compose's "Edit notes", the phone's note editor on the handheld). A catch's notes, lane by
 * lane, as written in it (pitches in the catch's own key: it plays them moved by the song's key minus its key). */
enum { MD_DRUM_KICK, MD_DRUM_SNARE, MD_DRUM_HAT, MD_DRUM_OPEN, MD_DRUM_TOM, MD_DRUM_CRASH, MD_DRUM_OTHER };
typedef struct {
    int lane;                  /* MdLayer */
    int rel;                   /* its step from the catch's start */
    int m;                     /* the pitch as written (a tom's too); drums otherwise 0 */
    int d;                     /* its length in steps (at least 1) */
    int drum;                  /* drums: MD_DRUM_*; -1 for the other lanes */
    int src;                   /* which of the catch's notes it was (as md_song_catch_notes numbers them), -1 if new */
} MdNote;
typedef struct {
    int bars, key, loop_start, loop_len;   /* the loop the pads play, in steps */
    int nchords; char chords[16][8];       /* each bar's chord as the catch names it ("Cm", "D#"), in the catch's key */
    unsigned keep;                         /* the kept layers (bit per MdLayer) */
} MdCatchShape;
/* The catch's notes into out (up to max); returns how many it has (more than max: some left out), or -1. */
int md_song_catch_notes(const MdSong *s, int catch_index, MdNote *out, int max, MdCatchShape *shape);
/* The catch with these notes and this loop, as the composition being written (md_song_scratch), to listen to. */
int md_song_notes_scratch(MdSong *s, int catch_index, const MdNote *notes, int n, int loop_start, int loop_len);
/* The catch's notes become these, with this loop, in place: the same catch (its id, name, sounds and effects), saved
 * with the song, so what is written in Compose is kept. Pads playing it play on from the new notes. Returns 0, or -1. */
int md_song_set_catch_notes(MdSong *s, int catch_index, const MdNote *notes, int n, int loop_start, int loop_len);
/* Overwrite the pad: the catch with these notes and this loop becomes a new catch, "<name> (edited)", put on the pad
 * in place of the one it had, with the pad's sound settings kept. The catch it came from stays on the shelf and
 * "Put the original back" returns the pad to it (editing an edited catch again still goes back to the first one).
 * catch_index is the catch the notes came from. Returns the new catch (md_song_catch index), or -1. */
int md_song_pad_overwrite(MdSong *s, MdPlayer *p, int pad, int catch_index, const MdNote *notes, int n, int loop_start, int loop_len);
/* Listen to a catch (or MD_SCRATCH) as the pad plays it: the pad's one layer or the kept ones, its sound settings
 * and its channel strip. md_player_listen(p, -1) stops it. */
void md_player_listen_pad(MdPlayer *p, int catch_index, int pad);
/* One note as an event to hear on its own (md_player_play_now), in the sound the catch gives that lane; pitched notes
   moved by shift (the song's key less the catch's). Returns 0, or -1 if it doesn't fit in n. */
int md_song_note_json(const MdSong *s, int catch_index, const MdNote *x, int shift, char *out, size_t n);

/* Composing on the handheld. The screen writes the part as a catch object (the web app's: bars, key, scale, bpm,
 * chords, layers, keep...). Hold the player's lock. scratch: the composition as it stands, for md_player_listen with
 * MD_SCRATCH (a new version plays on from where the old one was); never saved. scratch_drop: gone (stop listening
 * first). add_catch: a new catch on the shelf (its id and time filled in, saved), and on the first empty pad with no
 * settings of its own, as the phone's sketch pad does with what it records (*pad: that pad, or -1 if none is empty).
 * Returns its md_song_catch index, or -1. */
int md_song_scratch(MdSong *s, const char *json, size_t len);
void md_song_scratch_drop(MdSong *s);
int md_song_add_catch(MdSong *s, MdPlayer *p, const char *json, size_t len, int *pad);
/* A pad's chord in a bar (its catch's chord for that bar of its loop), in the song's key: "C#m". 0 if none. */
int md_song_pad_chord(const MdSong *s, int pad, int bar, char *out, size_t n);
/* One note now, on the band's path (a catch event object: {"lane":"bass","kind":"bass","m":40,"d":2,"v":1,...}). */
void md_player_play_now(MdPlayer *p, const char *json, size_t len);
/* The same at t, on the engine's clock (md_time; later notes start exactly on their sample): a strum's strings, an
   arpeggio's notes. md_player_engine: the engine the player plays on (md_note_tag, md_release_tag, md_time). */
void md_player_play_at(MdPlayer *p, const char *json, size_t len, double t);
MdEngine *md_player_engine(MdPlayer *p);

/* A player for one engine and one song. It sets the engine's settings from the song. seed: the band brain's
 * timing wobble. */
MdPlayer *md_player_new(MdEngine *e, const MdSong *s, uint32_t seed);
void md_player_free(MdPlayer *p);

void md_player_song(MdPlayer *p, int from_block);       /* "Play the song" (from a block of the song line, 0 = the start) */
void md_player_section(MdPlayer *p, char section, int loop);   /* play a section once, or loop it */
void md_player_section_from(MdPlayer *p, char section, int bar);   /* "From bar n": the section from bar n (0 = the first), once */
void md_player_pad(MdPlayer *p, int pad);               /* press a pad (0..15): start or stop it, on the launch timing */
void md_player_pad_now(MdPlayer *p, int pad);           /* start or stop a pad straight away */
void md_player_stop_pads(MdPlayer *p);                  /* "Stop all pads": the ones playing stop at the next bar */
void md_player_swap_pads(MdPlayer *p, int a, int b);    /* with md_song_swap_pads: playing pads keep playing */
void md_player_pad_cleared(MdPlayer *p, int pad);       /* with md_song_empty_pad: it stops (notes sounding ring on) */
void md_player_listen(MdPlayer *p, int catch_index);    /* "Play alone" on the shelf; -1 stops it */
void md_player_stop(MdPlayer *p);                       /* stop everything */
/* Jump ahead by whole bars in the song or section playing (for tests: to reach a later part straight away).
 * Notes already sounding carry on; notes that would have started in the skipped bars don't play. */
void md_player_skip(MdPlayer *p, int bars);

/* Schedule every 16th-note step that starts before `until` (seconds on the engine clock). The web app
 * looks 0.25 s ahead on phones: md_player_run(p, md_time(e) + 0.25) before each md_render works. */
void md_player_run(MdPlayer *p, double until);

/* Recording pads into a section (the Record button on the web app's Pads and Song tabs). Recording starts at
 * the next bar line; the take begins at the first bar a pad plays, and every bar after that keeps what each
 * playing pad is doing. It finishes after the song's number of loops (md_song_set_rec_loops), or when
 * stopped. section: 'A'..'H', one that exists or a new one. Stops the song if it is playing. */
int md_player_record(MdPlayer *p, char section);
/* Finish recording (call it when the state says recording is 3 too, or after playing the song or section,
 * which stops recording): the bars go on the end of the section, which joins the song line if it isn't in
 * it, and md_song_save writes them into the backup as the web app does. Returns the bars added (0: no pad
 * played), or -1 if out of memory. Allocates: call it from the screen's thread, holding the lock. */
int md_player_record_stop(MdPlayer *p, MdSong *s);
/* The same in three steps, so the slow part doesn't hold up the sound: md_player_record_take (holding the lock:
 * it stops recording and hands over what was kept; NULL if no pad played), md_song_take_prepare (without the
 * lock: writes the take into the song's part of the backup and makes the section again beside the one playing),
 * then md_song_take_commit (holding the lock: swaps it in; nothing else may change the song in between), and
 * md_take_free (without the lock). prepare and commit return 0, or -1 if out of memory. */
typedef struct MdTake MdTake;
MdTake *md_player_record_take(MdPlayer *p);
int md_song_take_prepare(MdSong *s, MdTake *take);
int md_song_take_commit(MdSong *s, MdPlayer *p, MdTake *take);
void md_take_free(MdTake *take);
int md_take_bars(const MdTake *take);
char md_take_section(const MdTake *take);
void md_song_set_rec_loops(MdSong *s, int loops);   /* 0: until stopped; just on the handheld, not saved */
/* The song line (SONG.order) and takes, as the web app's Song tab changes them; md_song_save writes them. Hold the
 * player's lock. insert: section `name` goes in at block `at` (0..blocks; -1 for the end), and the player (or NULL)
 * makes room. Both return 0, or -1 (no such section or block, 64 blocks already, or out of memory). A song
 * playing carries on as it started; the new line plays from the next start. */
int md_song_line_insert(MdSong *s, MdPlayer *p, int at, char name);
int md_song_line_remove(MdSong *s, int at);
/* "Undo last take": the section goes back to the bars it had before its last take. Returns the bars taken off,
 * or -1 if it has no takes. Not while recording into that section. */
int md_song_takes(const MdSong *s, char name);
int md_song_undo_take(MdSong *s, char name);
/* A section's bars, as the Song tab changes them (hold the player's lock; not while recording into it). A song or
 * section playing carries on, reading the bars as they are now. Each returns 0, or -1 (no such section or bar, or
 * out of memory). entries: the pads (and drum machine) playing in bar b, or -1. repeat: a copy goes in after bar b
 * (the player, or NULL, makes room). delete: bar b goes. clear: no bars and no takes. */
int md_song_bar_entries(const MdSong *s, char name, int b);
int md_song_bar_repeat(MdSong *s, MdPlayer *p, char name, int b);
int md_song_bar_delete(MdSong *s, char name, int b);
int md_song_section_clear(MdSong *s, char name);
/* The song line made a ready-made pattern ("ABABCB", "AABA", "ABAB"), making the sections it needs (empty), or
 * cleared. Return 0, or -1 (more than 8 sections, or out of memory). */
int md_song_line_pattern(MdSong *s, MdPlayer *p, const char *pattern);
int md_song_line_clear(MdSong *s);

/* The cell editor (the Song tab's grid, js/31-song-edit.js): a section has a row for each pad (catch and layer)
 * that played in it, and the drum machine, in the order the bars first use them, and a column for each bar. */
typedef struct {
    int drums;                 /* the drum machine's row */
    const char *name;          /* the catch's name ("deleted catch"), or the drum style; owned by the song */
    int lane;                  /* the one layer it plays (MdLayer), or -1 for the catch's kept layers */
    int colour;                /* the layer whose colour it has (padLane) */
    int cells;                 /* the bars it plays in */
} MdCellRow;
/* The rows (up to max), returning how many there are, or -1 for no such section. */
int md_song_cell_rows(const MdSong *s, char name, MdCellRow *out, int max);
/* The grid from bar0, nbars wide: out[row * nbars + i] is 0 empty, 1 the pad plays, 2 it plays a turnaround, 3 past
 * the last bar. Returns the rows (only maxrows are filled), or -1. */
int md_song_cell_grid(const MdSong *s, char name, int bar0, int nbars, unsigned char *out, int maxrows);
/* Picked cells, by bar and row as the grid is when they are passed. The edits clear nothing: pick again after one,
 * as the rows can change. Hold the player's lock for the edits and undo; not while recording. Each returns the
 * cells changed, or -1 (no such section, or out of memory).
 * Call md_song_cells_mark (without the lock: it copies the section) before each edit, so it can be undone.
 * delete: the picked cells that have a pad in go.
 * add: each picked empty cell gets its row's pad, its loop carrying on from the row's nearest bar, no turnaround.
 * swap: the picked cells with a pad in (not the drum machine) play `pad` instead, with its settings, at the same
 *   point in its loop; the section keeps a copy of its catch. 0 if there are none, -1 if the pad is empty.
 * turn: the picked cells with a pad in play a turnaround, or, if they all do already, play as recorded again;
 *   returns 1 or 0, or -1 if none has a pad in.
 * undo: the section goes back to how it was at the last mark ("Undo the last change"). Recording into the section,
 *   or changing its bars any other way, forgets it. */
typedef struct { int bar, row; } MdCell;
int md_song_cells_mark(MdSong *s, char name);
int md_song_cells_delete(MdSong *s, char name, const MdCell *cells, int n);
int md_song_cells_add(MdSong *s, char name, const MdCell *cells, int n);
int md_song_cells_swap(MdSong *s, char name, const MdCell *cells, int n, int pad);
int md_song_cells_turn(MdSong *s, char name, const MdCell *cells, int n);
/* A pad put into nbars of a section's bars from bar0, its loop starting there (the section keeps a copy of its catch):
 * a take played live on Chords while the section was recorded. Hold the lock; not while recording into it. Returns
 * the bars it went into, or -1 (no such section or pad, or out of memory). */
int md_song_section_put_pad(MdSong *s, char name, int bar0, int nbars, int pad);
/* The same for catch ci (an md_song_catch number; its kept layers) with no pad, for when every pad is full. The
 * entries have no pad, so the section's copy plays with a pad's plain sound. */
int md_song_section_put_catch(MdSong *s, char name, int bar0, int nbars, int ci);
int md_song_cells_can_undo(const MdSong *s, char name);
int md_song_cells_undo(MdSong *s, char name);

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
    int recording;             /* 0 no, 1 waiting for a pad, 2 recording, 3 finished (call md_player_record_stop) */
    char rec_section;          /* the section being recorded into */
    int rec_bars, rec_limit;   /* bars recorded so far, and how many it will take (0: until stopped) */
    int rec_from;              /* the clock step recording starts on (once started: its first bar's) */
    int listen_from;           /* the catch playing alone: the clock step its loop counts from */
    int band_on;               /* the band is playing (md_player_band) */
} MdPlayerState;

/* The drum machine (js/25-drum-machine.js): the song's drum style played live, like a Boss drum machine. Start (with
 * an intro if wanted), Verse A or B (switching plays a fill into the other, if wanted), Fill (this bar if pressed in
 * its first half, else the next), Ending (then it stops) and Stop. It keeps time with the pads and the band, takes
 * over the band's drums while it plays, and is recorded into a section with the pads. */
enum { MD_DM_INTRO, MD_DM_A, MD_DM_B, MD_DM_FILL_A, MD_DM_FILL_B, MD_DM_END };
enum { MD_DMQ_NONE, MD_DMQ_FILL, MD_DMQ_SWITCH, MD_DMQ_END, MD_DMQ_STOP };
typedef struct {
    int on;                    /* started (it may be waiting for its first bar) */
    int verse;                 /* MD_DM_A or MD_DM_B: the verse it plays, or goes to */
    int intro, autofill;       /* start with the intro; play a fill when the verse changes */
    int part, bar, bars;       /* the part playing (MD_DM_, -1 none yet), its bar (0..) and how many bars it has */
    int queued;                /* MD_DMQ_: what happens at the next bar */
    int starts_in;             /* steps until it starts (0: playing) */
} MdDrumState;
void md_player_dm_start(MdPlayer *p, int verse);   /* verse: MD_DM_A, MD_DM_B, or -1 the last one */
void md_player_dm_verse(MdPlayer *p, int verse);   /* starts it if it isn't playing */
void md_player_dm_fill(MdPlayer *p);
void md_player_dm_end(MdPlayer *p);
void md_player_dm_stop(MdPlayer *p, int now);      /* now 0: at the end of the bar */
void md_player_dm_options(MdPlayer *p, int intro, int autofill);
void md_player_dm_state(const MdPlayer *p, MdDrumState *out);
/* The song's drum style and kit (SONG.drums.style, .kit), shared by the drum machine and the song's drum arrangement.
 * kit: an MdKit, MD_GMD + N for a sampled kit, or -1 for the style's own. Changing them is saved with the song. */
int md_drum_styles(void);
const char *md_drum_style_name(int style);
int md_drum_style_bpm(int style);
int md_drum_style_kit(int style);
void md_song_drums(const MdSong *s, int *style, int *kit);
int md_song_set_drums(MdSong *s, int style, int kit);   /* 1 if it changed, -1 out of memory */
int md_song_drums_on(const MdSong *s);    /* the drum arrangement under the song (SONG.drums.on) */
int md_song_set_drums_on(MdSong *s, int on);   /* off at once, on from the next play; 1 if it changed, -1 out of memory */
float md_song_drum_vol(const MdSong *s);   /* the drum machine's own volume, 0-1.5 (1 = as made) */
int md_song_set_drum_vol(MdSong *s, float v);   /* to the nearest 5%; 1 if it changed, -1 out of memory */
void md_player_state(const MdPlayer *p, MdPlayerState *out);
/* The tempo (st.bpm), 40 to 240: the song's clock, the band, the drum machine and the echo time follow it at once
 * (the step playing finishes first), and md_song_save writes it. p may be NULL. Hold the player's lock. */
void md_player_set_bpm(MdPlayer *p, MdSong *s, float bpm);
/* The song's master stage (md_set_master), saved as st.master: heard at once, and md_song_save writes it. p may be NULL.
 * Hold the player's lock. md_song_master: as the song has it (md_master_default when it has none). */
void md_song_master(const MdSong *s, MdMaster *out);
void md_player_set_master(MdPlayer *p, MdSong *s, const MdMaster *m);

/* The band (md_band.h: the composer and band brain), on the player's clock, so it plays in time with the pads. Start or
 * stop it (the clock starts with it; it stops with the band if nothing else plays). Playing the song or a section, a
 * catch alone, or md_player_stop stop the band, as in the web app. md_player_band_get: its settings (md_band_set) and
 * what it is doing (md_band_info, md_band_notes); hold the player's lock. md_song_band: the settings the backup has. */
void md_player_band(MdPlayer *p, int on);
int md_player_band_on(const MdPlayer *p);
/* The band's layer levels as heard (the mixer: st.mix, or 0 for a layer switched off or not soloed), drums to acoustic. The
 * band's own st.mix (md_band_set) decides which parts play at all, as in the web app. */
void md_player_band_levels(MdPlayer *p, const float *mix);
/* the level meters since the last call (md_meters: each pad, then each band layer), under the same lock as the sound */
void md_player_meters(MdPlayer *p, float *out);
void md_player_lay_loudness(MdPlayer *p, float *out);   /* md_lay_loudness, for Auto mix */
void md_player_lay_trim(MdPlayer *p, const float *trim);    /* md_set_lay_trim, for Auto mix */
MdBand *md_player_band_get(MdPlayer *p);
const MdBandSet *md_song_band(const MdSong *s);
/* The band's settings as the Band screen leaves them (md_band_get): its energy, band brain, feel and mixer levels go
   into the next save, where the phone keeps them (st.inten, st.brain, st.feel, st.mix). 1 if anything changed. */
int md_song_set_band(MdSong *s, const MdBandSet *b);

/* The band's sounds, as the phone's sound panels and effects set them (js/12-sounds-ui.js, js/13-dice.js,
   js/18-controls.js): each part's instrument, its shaping (EQ, tone, drive, reverb, echo, pan), and the effects. */
typedef struct {
    float reverb, delay, feedback, drive, sidechain, width, warmth;   /* st.fx, 0..1 */
    int gate;                                                         /* st.gate: the gated reverb on the snare */
    MdPadFx lay[8];                                                   /* st.layFx, by MdLayer (vol unused: the mix has it) */
    char kit[16], bass[16], pad[16], arp[16], ac[16], rhythm[16];     /* st.drumKit, bassInst, padInst, arpInst, acInst, rhythmInst */
    char tone[32];                                                    /* st.gtrTone: "gm:N", or "" for the synth guitar */
    int nleads;                                                       /* the lead voices taking turns (st.leads that are on), */
    char leads[MD_BAND_LEADS][16];                                    /* by name: "synth", "brass", "gm:40" */
} MdSound;
void md_song_sound(const MdSong *s, MdSound *out);
/* Keeps a changed sound for the next save (only what changed is written, in the phone's places). 1 if it changed. */
int md_song_set_sound(MdSong *s, const MdSound *in);
/* The engine and the band take the song's sound now (after md_song_set_sound); the mixer levels stay as they are. */
void md_player_sound(MdPlayer *p, const MdSong *s);
/* "Catch the last n bars" of the band: a new catch on the shelf, and with pad given, on the first empty pad (*pad, or
 * -1), as composing does. The handheld passes NULL (Build 6.4): a band catch goes to Catches, to be worked on first. Returns its md_song_catch index, or -1 (err says why: nothing played, not a whole bar yet...). Allocates: hold
 * the lock, on the screen's thread. */
int md_player_band_catch(MdPlayer *p, MdSong *s, int bars, const char *name, int *pad, char *err, size_t errlen);

#ifdef __cplusplus
}
#endif
#endif
