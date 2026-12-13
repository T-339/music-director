/* ui_draw.h: drawing in software into a 32-bit picture (0xAARRGGBB): boxes, dots and text in bitmap fonts.
 * The start of the handheld's drawing code; the screen test uses it first. Plain C99, no SDL. */
#ifndef UI_DRAW_H
#define UI_DRAW_H

#include <stdint.h>

/* Symbols in strings (made by tools/make_fonts.py). Write them as separate string pieces, e.g. "Style " UI_LEFT,
   because a hex escape runs on into any letters after it. */
#define UI_LEFT   "\x01"   /* small left-pointing triangle */
#define UI_RIGHT  "\x02"   /* small right-pointing triangle */
#define UI_UP     "\x03"
#define UI_DOWN   "\x04"
#define UI_ARL    "\x05"   /* arrow left */
#define UI_ARR    "\x06"   /* arrow right */
#define UI_STAR   "\x07"
#define UI_STAR0  "\x08"   /* hollow star */
#define UI_DOT    "\x09"   /* round dot */
#define UI_MID    "\x0b"   /* middle dot */
#define UI_ELL    "\x0c"   /* ellipsis */
#define UI_PAD    "\x10"   /* the D-pad (a cross) */
#define UI_TRU    "\x11"   /* triangles: up, down, left, right */
#define UI_TRD    "\x12"
#define UI_TRL    "\x13"
#define UI_TRR    "\x14"
#define UI_DEG    "\x15"   /* the degree sign (vii°) */
#define UI_EM     "\x0e"   /* the following text in the highlight colour (yellow, for buttons in the hints) */
#define UI_EN     "\x0f"   /* back to the normal colour */

/* Set ui_bgr when the picture goes to a graphics chip that takes 0xAABBGGRR (OpenGL ES 1 on the RG280V), so SDL
   needn't swap every pixel when it sends the picture. Colours are still written 0xAARRGGBB. */
extern int ui_bgr;

typedef struct { int8_t xo, yo; uint8_t w, h, adv; uint32_t off; } UiGlyph;   /* yo: from the baseline, up is negative */
typedef struct { const char *style; int size, ascent, descent; const UiGlyph *g; const uint8_t *px; } UiFont;

enum {   /* the order of ui_fonts[] (tools/make_fonts.py) */
    F_PIX10, F_PIX13, F_PIX16, F_PIX20, F_PIX24,
    F_SM9, F_SM10, F_SM12, F_SM15, F_SM18, F_SM22,
    /* Barlow Semi Condensed at the restyled screens' fixed sizes: size and M(edium), S(emibold) or B(old) */
    F_B8B, F_B9M, F_B9S, F_B9B, F_B10S, F_B10B, F_B11M, F_B11S, F_B11B, F_B13B, F_B15B, F_B26B,
    UI_FONT_COUNT
};
extern const UiFont ui_fonts[UI_FONT_COUNT];

/* A picture to draw into. Drawing is moved by (ox, oy) and kept inside the clip box (picture pixels). */
typedef struct {
    uint32_t *px;
    int w, h, pitch;          /* pitch in pixels */
    int ox, oy;
    int cx0, cy0, cx1, cy1;   /* clip box, x1/y1 not included */
} UiCanvas;

void ui_canvas(UiCanvas *c, uint32_t *px, int w, int h, int pitch);
void ui_clip(UiCanvas *c, int x, int y, int w, int h);   /* in drawing coordinates (moved by ox, oy); within the picture */
void ui_noclip(UiCanvas *c);

uint32_t ui_mix(uint32_t a, uint32_t b, int pct);         /* pct of a, the rest b */

void ui_fill(UiCanvas *c, int x, int y, int w, int h, uint32_t col);   /* alpha below 255 blends */
void ui_frame(UiCanvas *c, int x, int y, int w, int h, int t, uint32_t col);
void ui_round(UiCanvas *c, int x, int y, int w, int h, int r, uint32_t col);   /* r 0-4: small rounded corners */
void ui_dashed(UiCanvas *c, int x, int y, int w, int h, uint32_t col);
void ui_disc(UiCanvas *c, int cx, int cy, int r, uint32_t col);
void ui_blit(UiCanvas *c, int x, int y, int w, int h, const uint32_t *px);   /* a picture with its own alpha */
void ui_rframe(UiCanvas *c, int x, int y, int w, int h, int t, uint32_t col);   /* a frame with 3 px round corners */
void ui_ring(UiCanvas *c, int cx, int cy, int r, uint32_t col);

/* Text. y is the top of the line; a line is ui_lh() high. Returns the width drawn. */
int ui_lh(int font);
int ui_text_w(int font, const char *s);
int ui_text(UiCanvas *c, int x, int y, int font, uint32_t col, const char *s);
int ui_text_em(UiCanvas *c, int x, int y, int font, uint32_t col, uint32_t em, const char *s);
int ui_text_fit(UiCanvas *c, int x, int y, int maxw, int font, uint32_t col, const char *s);   /* cut with an ellipsis */
int ui_text_right(UiCanvas *c, int xr, int y, int font, uint32_t col, const char *s);
int ui_wrap(UiCanvas *c, int x, int y, int w, int maxlines, int font, uint32_t col, const char *s);   /* returns lines */

#endif
