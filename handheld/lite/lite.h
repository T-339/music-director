/* lite.h: Music Director Lite, what main.c and screens.c share.
 * Lite is its own app beside the full one (handheld/app). It uses md-core (../core) and the drawing code
 * (../screentest/ui_draw.c) unchanged. Plain C99. See README.md in this folder. */
#ifndef LITE_H
#define LITE_H

#include "ui_draw.h"

#define LITE_BUILD "M0"
#define W 320
#define H 240

/* The buttons, as the RG280V sends them (keys on a PC: see key_button in main.c) */
enum { B_UP, B_DOWN, B_LEFT, B_RIGHT, B_A, B_B, B_X, B_Y, B_L1, B_R1, B_L2, B_R2, B_START, B_SELECT, B_COUNT };

/* The five tabs, in the strip's order. Lite opens on Band. */
enum { T_CHORDS, T_BAND, T_COMPOSE, T_PADS, T_SONG, T_COUNT };

/* What the screen shows. Anything that changes it sets Lite.dirty, and only then is the screen drawn again. */
typedef struct {
    int tab;
    int help, help_sel;    /* the Help overlay (Select) and its chosen row */
    int quit;
    int dirty;
} LiteState;
extern LiteState Lite;

const char *lite_tab_name(int tab);
void lite_press(int b);                  /* a button pressed (screens.c) */
void lite_draw(UiCanvas *c);             /* the whole picture (screens.c) */
void lite_log(const char *fmt, ...);     /* to md-lite.log in the home folder (main.c) */

#endif
