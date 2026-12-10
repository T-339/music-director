/* screens.h: the screens of MD Build 2, drawn with ui_draw. Pads, Catches, Song and Settings play your song;
 * Band, Compose, Drums and Media are still the mock-up (handheld/mockup/index.html) and play nothing yet. */
#ifndef SCREENS_H
#define SCREENS_H

#include <stddef.h>
#include "ui_draw.h"

enum { B_UP, B_DOWN, B_LEFT, B_RIGHT, B_A, B_B, B_X, B_Y, B_L1, B_R1, B_L2, B_R2, B_START, B_SELECT, B_COUNT };
enum { S_PADS, S_BAND, S_CATCHES, S_SONG, S_COMPOSE, S_DRUMS, S_SETTINGS, S_MEDIA, S_COUNT };
const char *scr_title(int s);   /* "Pads", "Band", ... */

/* The text size setting: style 0 pixel, 1 smooth; size 0 small, 1 medium, 2 large */
typedef struct { int hint, body, title, big; } UiTheme;
void scr_theme(int style, int size);
extern UiTheme th;
int scr_top_h(void);    /* the top bar (screen names and the load meter) */
int scr_hint_h(void);   /* the bar of button hints at the bottom of each screen */

/* Colours */
#define C_BG     0xFF11131Au
#define C_INK    0xFFE6E7EAu
#define C_DIM    0xFF8C93A6u
#define C_BAR    0xFF1C2030u
#define C_HINT   0xFFAEB4C4u
#define C_YEL    0xFFFFD400u
#define C_TRACK  0xFF30364Au
#define C_TILE   0xFF1D2232u
#define C_BOX    0xFF262C40u
#define C_BOXLN  0xFF4A536Fu
#define C_BLACK  0xFF000000u
#define C_RED    0xFFFF5D5Du
#define C_GREEN  0xFF7DD9A8u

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
} Row;
void scr_rows(UiCanvas *c, const Row *r, int n, int sel, int x, int y, int w, int h);
void scr_box(UiCanvas *c, int x, int y, int w, int h, const char *title);   /* returns nothing: rows go at y + title */
int scr_box_title_h(void);
int scr_row_h(void);

/* Compose's part (bass, lead, drums) is changed from the menu, as in the mock-up */
int scr_comp_part(void);
void scr_comp_set_part(int p);
const char *scr_part_name(int p);

#endif
