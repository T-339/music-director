/* lite.h: Music Director Lite, what main.c and screens.c share.
 * Lite is its own app beside the full one (handheld/app). It uses md-core (../core) and the drawing code
 * (../screentest/ui_draw.c) unchanged. Plain C99. See README.md in this folder. */
#ifndef LITE_H
#define LITE_H

#include "ui_draw.h"
#include "md_core.h"
#include "md_song.h"
#include "md_band.h"

#define LITE_BUILD "MS"
#define W 320
#define H 240

/* The buttons, as the RG280V sends them (keys on a PC: see key_button in main.c) */
enum { B_UP, B_DOWN, B_LEFT, B_RIGHT, B_A, B_B, B_X, B_Y, B_L1, B_R1, B_L2, B_R2, B_START, B_SELECT, B_COUNT };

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

/* screens.c */
const char *lite_tab_name(int tab);
void lite_init(double t);                /* after the sound has started */
void lite_press(int b, double t);        /* a button pressed */
void lite_release(int b, double t);      /* and let go of */
int lite_tick(double t);                 /* about 20 times a second: readings and animation; 1 while something moves */
void lite_draw(UiCanvas *c);             /* the picture, inside the canvas's clip box */
void lite_mark(int x, int y, int w, int h);   /* an area to draw again */
void lite_mark_all(void);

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

#endif
