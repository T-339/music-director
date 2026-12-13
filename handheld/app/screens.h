/* screens.h: the screens of MD Build 2, drawn with ui_draw. Pads, Catches, Song and Settings play your song;
 * Band, Compose, Drums and Media are still the mock-up (handheld/mockup/index.html) and play nothing yet. */
#ifndef SCREENS_H
#define SCREENS_H

#include <stddef.h>
#include "ui_draw.h"

enum { B_UP, B_DOWN, B_LEFT, B_RIGHT, B_A, B_B, B_X, B_Y, B_L1, B_R1, B_L2, B_R2, B_START, B_SELECT, B_COUNT };
enum { S_PADS, S_BAND, S_CATCHES, S_SONG, S_COMPOSE, S_DRUMS, S_SETTINGS, S_MEDIA, S_CHORDS, S_COUNT };   /* Chords (Build 5.9) has no
                                                                                                    place in the picker: X there */
const char *scr_title(int s);   /* "Pads", "Band", ... */

/* The text size setting: style 0 pixel, 1 smooth; size 0 small, 1 medium, 2 large */
typedef struct { int hint, body, title, big; } UiTheme;
void scr_theme(int style, int size);
extern UiTheme th;
int scr_top_h(void);    /* the top bar (screen names and the load meter): 19 pixels, its gold and the maroon line */
int scr_hint_h(void);   /* the bar of button hints at the bottom of each screen: 14 pixels */

/* Colours: the device's case (Terry's restyle, December 2026) */
#define C_BG     0xFF140E0Cu   /* background */
#define C_PANEL  0xFF241714u   /* panels and tiles */
#define C_EDGE   0xFF6B5636u   /* their 1 px edge */
#define C_ACTIVE 0xFF4A211Au   /* a tile that's playing, or chosen */
#define C_MAROON 0xFF6E2A21u   /* the name chip, the line under the top bar, the bottom bar */
#define C_GOLD   0xFFD8C390u   /* the top bar */
#define C_CREAM  0xFFF6ECD2u   /* text, and the outline of what's chosen */
#define C_DARK   0xFF22140Cu   /* text on gold */
#define C_AMBER  0xFFF2A33Au
#define C_SEGOFF 0xFF4A3A2Cu   /* a meter segment that's off */
#define C_DASH   0xFF5A4833u   /* empty pads' dashes, unlit rings */
#define C_FAINT  0xFF9A886Au   /* empty pads' words */
#define C_BADGE  0xFF0D0A09u   /* the button badges, knob caps */
#define C_INK    C_CREAM
#define C_DIM    0xFFB7A483u
#define C_BAR    C_MAROON
#define C_HINT   C_CREAM
#define C_YEL    C_GOLD        /* highlights (the old yellow) */
#define C_TRACK  C_SEGOFF
#define C_TILE   C_PANEL
#define C_BOX    C_PANEL
#define C_BOXLN  C_EDGE
#define C_BLACK  C_DARK
#define C_RED    0xFFE4553Fu
#define C_GREEN  0xFFA9C45Cu

extern int scr_ver;     /* goes up whenever anything on the screens changes because of a button */

/* t is seconds on the app's clock. Call scr_poll once a frame before drawing: it reads the player's state. */
void scr_poll(double t);
/* recording into a section: finish it (msg says what happened; NULL for none), and what the top bar shows of it */
int scr_rec_finish(char *msg, size_t n);
long scr_top_key(void);
int scr_is_mockup(int s);                                            /* Band, Compose, Drums, Media: not playing yet */
void scr_release(int s, int b, double t);                             /* a button let go of (for the button test) */
int scr_buttons_test(void);                                          /* the button test is open: every button goes to scr_press */
void scr_init(void);
void scr_draw_top(UiCanvas *c, int cur, int load_pct);                 /* at y = 0: the screen's name and the load meter */
void scr_draw(UiCanvas *c, int s, double t);                          /* the screen below the top bar: body and hints, at y = 0 */
int scr_anim(int s, double t);                                       /* changes when something moves on screen s (-1: nothing moving) */
void scr_draw_popups(UiCanvas *c, int s, double t);                  /* a screen's own pop-up (pad settings, a catch), and the toast */
int scr_popup_open(void);
int scr_toast_on(double t);
void scr_close_popup(void);
void scr_fit_cancel(void);
void scr_song_leaving(void);    /* before another song is opened: a take, a held note and Edit notes end */
void scr_song_switched(void);   /* after: the screens start again with the new song (Compose keeps what's written) */
/* the Media screen (media.c plays): a video takes the whole screen, with a bar shown for a moment after a button */
int scr_video_on(void);
long scr_video_osd_key(double t);   /* -1: no bar */
void scr_draw_video_osd(UiCanvas *c, double t);
void scr_media_leaving(void);      /* a fitting being listened to ends, unkept (before saving) */
void scr_press(int s, int b, double t);                              /* every button but L1, R1 and Select */
void scr_toast(const char *msg, double t);

/* A list of rows (also for the test menu) */
typedef struct {
    const char *l;      /* label */
    const char *sub;    /* dim text after the label, or NULL */
    const char *v;      /* value on the right, or NULL */
    int lvl;            /* -1, or a level 0-10 drawn as a bar on the right */
    uint32_t col;       /* the level bar's colour, or the lane dot's (0: none) */
    int dot;            /* 1: a filled lane dot before the label, 2: a hollow one */
    int ndots;          /* lane dots on the right */
    uint32_t dots[8];
    int stars;          /* 0, or 1 + a catch's stars (0-5), drawn gold before the label */
    int vstars;         /* the same, drawn as the value on the right */
} Row;
void scr_rows(UiCanvas *c, const Row *r, int n, int sel, int x, int y, int w, int h);
void scr_box(UiCanvas *c, int x, int y, int w, int h, const char *title);   /* returns nothing: rows go at y + title */
int scr_box_title_h(void);
int scr_row_h(void);

/* Compose's part (bass, lead, drums) is changed from the menu, as in the mock-up */
int scr_comp_part(void);
void scr_comp_set_part(int p);
void scr_arrived(int from, int to);   /* the app changed screens (Edit notes back to Edit pad) */
int scr_comp_editing(void);   /* Compose has a pad's notes open (Edit notes on Pad sound) */
void scr_edit_end(void);      /* ... and stops, unwritten (the pictures for checking) */
extern int scr_goto;          /* a screen a button asked to go to (-1: none); the app goes there and sets it back */
const char *scr_part_name(int p);
/* Chords (Build 5.9): its settings panel (the Select menu's "Chord settings"); 1 when the D-pad's key repeats should be
   left out (each press plays a chord); R1's radial is open */
void scr_chords_settings(void);
int scr_no_repeat(int s);
/* L2/R2 held go on turning the picked knob, fader, tempo or volume (Build 6.2) */
int scr_repeat_ok(int s, int b);
int scr_chords_radial(void);

#endif
