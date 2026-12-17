/* effects.h: the Effects page (Build 6.6, brought over from Music Director Lite): up to 4 effects on each part, each
 * with a small moving picture, and a panel with the sound's load and the live limit. It opens over Pads (Edit pad's
 * "Effects") and over Compose (its options' "Effects", in Compose and in Edit notes). The page draws and takes the
 * buttons; screens.c says what it works on (the scr_fx_ functions below): a pad's own catch, or the parts being
 * written in Compose or Edit notes, saved with them. Plain C99. */
#ifndef EFFECTS_H
#define EFFECTS_H
#include <stddef.h>
#include "ui_draw.h"
#include "md_core.h"

typedef struct {
    int pad;                   /* the pad (Edit pad, Edit notes), or -1 (Compose) */
    int written;               /* 1: the parts being written (Compose, Edit notes): the panel counts them too */
    int lanes[8], nl, li;      /* the parts it can show (MdLayer), and the one shown first */
    char name[48];             /* "Pad 3", "Composing", "Editing pad 3" */
} FxTarget;

void fxp_open(const FxTarget *tg, double t);
int fxp_is_open(void);
void fxp_close(void);                      /* stops hearing the part alone */
int fxp_press(int b, double t);            /* 1: B pressed, go back (the page has closed) */
int fxp_repeat_ok(int b);                  /* L2/R2 held go on turning here */
int fxp_anim(double t);                    /* a number that changes while the pictures move; -1 when still */
void fxp_draw(UiCanvas *c, double t, int bh, char *hint, size_t n);   /* the body (bh high); the hints into hint */

/* screens.c: what the page works on */
int scr_fx_get(int lane, MdFxChain *out);                 /* the part's chain as it is now */
int scr_fx_set(int lane, const MdFxChain *c, double t);   /* 0 done (heard from its next notes) */
int scr_fx_hear(int lane, int start);      /* hear the part alone through its effects (start), or again as it is now;
                                              1 hearing, 0 not (start: no notes, a toast said so) */
void scr_fx_hear_stop(void);
int scr_fx_hearing(void);                  /* still hearing it (something else may have stopped it) */
int scr_fx_in_use(void);                   /* effects taking the sound's time: every pad's, and the parts written */
int scr_fx_load(void);                     /* the sound's load, as the top bar shows it */
void scr_fx_toast(const char *msg, double t);
void scr_fx_log(const char *fmt, ...);
#endif
