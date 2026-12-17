/* lite.h: Music Director Lite, what main.c and screens.c share.
 * Lite is its own app beside the full one (handheld/app). It uses md-core (../core) and the drawing code
 * (../screentest/ui_draw.c) unchanged. Plain C99. See README.md in this folder. */
#ifndef LITE_H
#define LITE_H

#include "ui_draw.h"
#include "md_core.h"
#include "md_song.h"
#include "md_band.h"

#define LITE_BUILD "FX.1"
#define W 320
#define H 240

/* The buttons, as the RG280V sends them (keys on a PC: see key_button in main.c) */
enum { B_UP, B_DOWN, B_LEFT, B_RIGHT, B_A, B_B, B_X, B_Y, B_L1, B_R1, B_L2, B_R2, B_START, B_SELECT,
       B_VOLUP, B_VOLDN,   /* the Volume keys, if they reach the app (the Effects page: the part's level) */
       B_COUNT };

/* The five tabs, in the strip's order. Lite opens on Band. */
enum { T_CHORDS, T_BAND, T_COMPOSE, T_PADS, T_SONG, T_COUNT };

/* The band's parts, in md-core's layer order (MD_LAY_DRUMS .. MD_LAY_ACOUSTIC). Each has one colour, used for it on
   every tab (a Band column now; a Compose row, a pad tile and a Song stripe later). */
#define NPART 8
typedef struct { const char *name, *tag; uint32_t col; } LitePart;
extern const LitePart LITE_PART[NPART];

/* Motion (06-look-motion-sound.md): full, or calm (the essentials only: beat lights and playheads). Calm comes on by
   itself while the sound is busy (above about 75% load), and can be chosen in Help. */
enum { MOTION_FULL, MOTION_CALM };

/* Up to this many changed areas are drawn and sent each frame; more become the whole screen */
#define MAX_DIRTY 6
typedef struct { int x, y, w, h; } LiteRect;

/* What the screen shows. Anything that changes it marks the area it changed (lite_mark), and only those areas are
   drawn again, at most 20 times a second. */
typedef struct {
    int tab;
    int help, help_sel;    /* the Help overlay (Select) and its chosen row */
    int quit;
    int motion;            /* the choice in Help (MOTION_) */
    int calm_auto;         /* calm for now, because the sound is busy (main.c sets it from the timing figures) */
    int still;             /* MD_STILL: pictures for the tests, with the live readings (meters, beat, the band's chord)
                              held steady so the PC and the RG280V build draw the same */
    LiteRect dirty[MAX_DIRTY];
    int ndirty;
} LiteState;
extern LiteState Lite;

static inline int lite_calm(void) { return Lite.motion == MOTION_CALM || Lite.calm_auto; }

/* The case style's colours (Build 5.3) and the screen's bands, shared by screens.c and compose.c */
#define C_BG     0xFF140E0Cu   /* background */
#define C_PANEL  0xFF241714u   /* panels */
#define C_PANEL2 0xFF34221Cu   /* a picked row */
#define C_EDGE   0xFF6B5636u   /* their 1 px edge */
#define C_MAROON 0xFF6E2A21u   /* the lit tab, the bottom bar */
#define C_RED    0xFFC2452Fu   /* a beat light as the beat comes; REC */
#define C_GOLD   0xFFD8C390u   /* the tab strip */
#define C_CREAM  0xFFF6ECD2u   /* text, what's picked */
#define C_DARK   0xFF22140Cu   /* text on gold */
#define C_DIM    0xFFB7A483u
#define C_FAINT  0xFF6E604Bu
#define C_BADGE  0xFF0D0A09u   /* the button badges */
#define C_AMBER  0xFFE8A33Cu   /* Compose's line, where the next note goes */
#define TOP_H  19   /* the tab strip */
#define HINT_H 14   /* the hint bar */
#define BODY_Y TOP_H
#define BODY_H (H - TOP_H - HINT_H)

/* screens.c */
const char *lite_tab_name(int tab);
const char *lite_tab_dir(int tab);       /* where it is in the screen picker (L1 held): "Up", "Down and Left"... */
const char *lite_screen_name(void);      /* the tab, or the part of it (Compose's notes, a Chords take), for the timing log */
int lite_dy(int font, int lh);           /* the y offset that centres a line of this font in lh */
int lite_vis(const UiCanvas *c, int x, int y, int w, int h);   /* any of this area inside the canvas's clip box */
int lite_hint_item(UiCanvas *c, int x, int y, const char *s, int draw);   /* button badges and words; returns the width */
void lite_hints(UiCanvas *c, const char *h);   /* the hint bar: items separated by '|' */
void lite_toast(const char *msg, double t);    /* a short message under the tab strip, for 1.6 s */
/* A catch was made: the area it came from flashes and a block of the part colours (bit per part) flies into the
   Compose tab, then "Caught!". Calm motion: only the message. */
void lite_fly(int x, int y, int w, int h, unsigned parts, double t);
void lite_band_off(void);                /* the band stopped (listening to a catch stops it) */
void lite_band_stop(void);               /* stop the band (a pad starting) */

/* compose.c: the catches and the Compose tab */
void comp_init(void);
int comp_catch_band(double t);           /* L1: the band's last 4 bars as a new catch; its md_song_catch index, or -1 */
int comp_add_take(const char *json, size_t len, const char *name);   /* a Chords take kept as a catch; index or -1 */
void comp_press(int b, double t);
void comp_release(int b, double t);
int comp_tick(double t);                 /* 1 while something moves */
void comp_draw(UiCanvas *c);
const char *comp_hints(char *buf, size_t n);
void comp_stop(void);                    /* stop listening to the catch */
int comp_in_notes(void);
int comp_catches(void);                  /* catches made so far */
const char *comp_len_name(void);         /* Help: the length of a tapped note */
void comp_len_change(int d);
void comp_free(void);
int comp_current(void);                  /* the catch Compose shows (md_song_catch index), -1 none */
/* catch ci's notes as Compose has them (with its edits), only the kept parts; its loop. Returns how many. */
int comp_kept_notes(int ci, MdNote *out, int max, int *loop_start, int *loop_len);
void comp_reload(void);                  /* the song changed under it (another song opened): the catches again */
/* catch ci's notes of one part, as Compose has them (with its edits); its loop. Returns how many. */
int comp_part_notes(int ci, int lane, MdNote *out, int max, int *loop_start, int *loop_len);

/* effects.c: the Effects page (milestone FX), over Compose or Pads (from: T_COMPOSE or T_PADS; pad -1 from Compose).
   lanes: the parts it can show (MdLayer), li the one first shown. */
void fx_open(int from, int ci, int pad, const int *lanes, int nl, int li, double t);
int fx_is_open(void);
int fx_from(void);                       /* the tab it's over, -1 when closed */
void fx_close(void);
void fx_reset(void);                     /* another song: closed without touching the old one */
void fx_press(int b, double t);
void fx_release(int b, double t);
int fx_tick(double t);
void fx_draw(UiCanvas *c);
const char *fx_hints(char *buf, size_t n);
int fx_count(int ci, int lane);          /* effects on that part of catch ci */

/* pads.c: the Pads tab and recording the song */
void pads_init(void);
void pads_refresh(void);                 /* the pads as the song has them now */
void pads_press(int b, double t);
void pads_start(double t);               /* Start: stop all, or start the picked pad */
void pads_l1(double t);                  /* L1: record the song (count-in), or stop and keep the take */
int pads_tick(double t);
void pads_draw(UiCanvas *c);
const char *pads_hints(char *buf, size_t n);
int pads_recording(void);
unsigned pads_parts_of(const char *name, int nth);                /* 0 no, 1 counting in, 2 recording */
int pads_playing(void);
unsigned pads_parts(int pad);            /* the parts a pad plays (bit per MdLayer), 0 for an empty pad */
int pads_catch(int pad);                 /* its catch (md_song_catch index), -1 for an empty pad */
void lite_init(double t);                /* after the sound has started */
void lite_press(int b, double t);        /* a button pressed */
void lite_release(int b, double t);      /* and let go of */
int lite_tick(double t);                 /* about 20 times a second: readings and animation; 1 while something moves */
void lite_draw(UiCanvas *c);             /* the picture, inside the canvas's clip box */
void lite_mark(int x, int y, int w, int h);   /* an area to draw again */
void lite_mark_all(void);
void lite_free(void);                    /* at the end (the long way, for ASan's leak check) */

/* song.c: the Song tab and the WAV */
void song_init(void);
void song_refresh(void);                 /* the song as it is now (after a take, or another song opened) */
void song_press(int b, double t);
void song_start(double t);               /* Start: play the song, or stop it */
int song_tick(double t);
void song_draw(UiCanvas *c);
const char *song_hints(char *buf, size_t n);
const char *song_screen_name(void);      /* "Song", or "Song WAV" while one is made */
int song_exporting(void);
int song_blocks(void);
void song_free(void);

/* tips.c: the first-run cards, the brief's six steps (some steps have two cards) */
enum { TIP_BAND, TIP_CATCH, TIP_CAUGHT, TIP_SHAPE, TIP_PAD1, TIP_PAD2, TIP_REC, TIP_SONG, TIP_WAV, TIP_COUNT };
#define TIP_CHORDS 100                   /* the side cards: the first time on Chords, and in a part's notes */
#define TIP_NOTES 101
void lite_tip_done(int step);            /* a step was done: its card goes, the next comes */
void tips_load(int step, unsigned seen); /* from md-lite-settings.txt */
int tips_step(void);
unsigned tips_seen(void);
int tips_active(void);
void tips_skip(int on);                  /* Help: 0 skip them, 1 show them again */
int tips_tick(double t);
void tips_draw(UiCanvas *c);

/* The sampled sounds Lite offers (screens.c), from the sound set md-lite.pack (sounds/SOURCES.md) */
#define LITE_NPACK 14
extern const char *const LITE_PACK_SOUNDS[LITE_NPACK];

/* main.c */
void lite_log(const char *fmt, ...);     /* to md-lite.log in the home folder */
void lite_lock(void);                    /* around anything that touches the player or the engine */
void lite_unlock(void);
MdPlayer *lite_player(void);             /* NULL if there's no sound */
MdSong *lite_song(void);
/* where the music is as heard now: the clock's 16th-note count with its fraction, -1 if the clock isn't running */
double lite_heard_step(void);
/* A sampled sound (MD_GM + n, MD_GMD + n) is wanted: got ready by a thread of its own, its synth stand-in playing
   until then. 1 if it's ready now. */
int lite_gm_want(int code);
/* The song is saved by itself (in the phone's backup format, a temporary file then renamed) a moment after a catch, a
   take or a change: lite_save_soon. lite_save_now saves at once if anything changed; 0 saved or nothing to save. */
void lite_save_soon(double t);
int lite_save_now(const char *why);
const char *lite_song_file(void);        /* the file it's saved in (its name, in the home folder) */
const char *lite_song_text(size_t *len); /* the song as last saved (the backup's text), NULL if none */
const char *lite_home(void);
double lite_sound_load(void);            /* the sound's share of the chip in the last second, % (the timing log's) */
/* Help's songs: Lite's songs in the home folder (newest first), opening one, or a new one. 0 done. */
int lite_song_list(char names[][64], int max);
int lite_open_song(const char *file);    /* NULL: a new song */
void lite_settings_save(void);           /* md-lite-settings.txt: Motion and how far the first-run cards got */
void lite_sleep(void);                   /* Help's Sleep: saved, then the handheld sleeps; Power wakes it */
/* Playing a WAV back (Song's Y): the file into memory, played instead of the engine while it lasts. 1 playing. */
int lite_wav_play(const char *path);
void lite_wav_stop(void);
int lite_wav_playing(void);
double lite_wav_pos(void);               /* 0..1 */
/* screens.c: another song was opened: the band, the catches, the pads and the song read again */
void lite_song_reset(void);

#endif
