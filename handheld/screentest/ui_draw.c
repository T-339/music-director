/* ui_draw.c: see ui_draw.h. Everything is integer arithmetic: the RG280V's float unit is slow. */
#include "ui_draw.h"
#include <string.h>

void ui_canvas(UiCanvas *c, uint32_t *px, int w, int h, int pitch)
{
    c->px = px; c->w = w; c->h = h; c->pitch = pitch;
    c->ox = c->oy = 0;
    ui_noclip(c);
}

void ui_noclip(UiCanvas *c) { c->cx0 = 0; c->cy0 = 0; c->cx1 = c->w; c->cy1 = c->h; }

void ui_clip(UiCanvas *c, int x, int y, int w, int h)
{
    x += c->ox; y += c->oy;
    c->cx0 = x < 0 ? 0 : x;
    c->cy0 = y < 0 ? 0 : y;
    c->cx1 = x + w > c->w ? c->w : x + w;
    c->cy1 = y + h > c->h ? c->h : y + h;
}

int ui_bgr;

/* colours are written 0xAARRGGBB; with ui_bgr set, red and blue swap places as they go into the picture */
static inline uint32_t order(uint32_t col) { return ui_bgr ? (col & 0xFF00FF00u) | (col >> 16 & 0xFFu) | (col & 0xFFu) << 16 : col; }

uint32_t ui_mix(uint32_t a, uint32_t b, int pct)
{
    uint32_t r = (((a >> 16) & 255) * pct + ((b >> 16) & 255) * (100 - pct)) / 100;
    uint32_t g = (((a >> 8) & 255) * pct + ((b >> 8) & 255) * (100 - pct)) / 100;
    uint32_t bl = ((a & 255) * pct + (b & 255) * (100 - pct)) / 100;
    return 0xFF000000u | r << 16 | g << 8 | bl;
}

/* Paint col at strength a over dst. Most pixels are opaque (a screen); a layer the graphics chip lays on top
   (pop-ups, the picker) starts see-through, so there the result keeps its own see-through amount. */
static inline uint32_t blend(uint32_t dst, uint32_t col, unsigned a)   /* a: 0-256 */
{
    unsigned da = dst >> 24;
    if (da == 255) {
        uint32_t rb = (((col & 0xFF00FF) * a + (dst & 0xFF00FF) * (256 - a)) >> 8) & 0xFF00FF;
        uint32_t g = (((col & 0x00FF00) * a + (dst & 0x00FF00) * (256 - a)) >> 8) & 0x00FF00;
        return 0xFF000000u | rb | g;
    }
    if (da == 0) return (uint32_t)(a >= 256 ? 255 : a) << 24 | (col & 0xFFFFFF);
    {   /* both partly see-through: the usual "over", worked out per channel */
        unsigned sa = a * 255, dw = da * (256 - a), oa = (sa + dw) >> 8, k, out = 0;
        if (!oa) return 0;
        for (k = 0; k < 24; k += 8) {
            unsigned cc = (col >> k) & 255, dc = (dst >> k) & 255;
            unsigned v = (cc * sa + dc * dw) / (oa << 8);
            out |= (v > 255 ? 255 : v) << k;
        }
        return (uint32_t)oa << 24 | out;
    }
}

void ui_fill(UiCanvas *c, int x, int y, int w, int h, uint32_t col)
{
    int x0 = x + c->ox, y0 = y + c->oy, x1 = x0 + w, y1 = y0 + h, i, j;
    unsigned a = col >> 24;
    col = order(col);
    if (x0 < c->cx0) x0 = c->cx0;
    if (y0 < c->cy0) y0 = c->cy0;
    if (x1 > c->cx1) x1 = c->cx1;
    if (y1 > c->cy1) y1 = c->cy1;
    if (x0 >= x1 || y0 >= y1 || a == 0) return;
    for (j = y0; j < y1; j++) {
        uint32_t *p = c->px + (long)j * c->pitch;
        if (a == 255) for (i = x0; i < x1; i++) p[i] = col;
        else for (i = x0; i < x1; i++) p[i] = blend(p[i], col, a + (a >> 7));
    }
}

/* a picture drawn ahead of time (0xAARRGGBB, each pixel's own see-through amount): the restyle's knobs */
void ui_blit(UiCanvas *c, int x, int y, int w, int h, const uint32_t *px)
{
    int x0 = x + c->ox, y0 = y + c->oy, i, j;
    for (j = 0; j < h; j++) {
        int yy = y0 + j;
        uint32_t *p;
        if (yy < c->cy0 || yy >= c->cy1) continue;
        p = c->px + (long)yy * c->pitch;
        for (i = 0; i < w; i++) {
            int xx = x0 + i;
            uint32_t s = px[j * w + i];
            unsigned a = s >> 24;
            if (!a || xx < c->cx0 || xx >= c->cx1) continue;
            p[xx] = a == 255 ? order(s) : blend(p[xx], order(s), a + (a >> 7));
        }
    }
}

/* a frame t thick with corners cut 3 pixels round (the restyle's 3 px corners) */
void ui_rframe(UiCanvas *c, int x, int y, int w, int h, int t, uint32_t col)
{
    ui_fill(c, x + 2, y, w - 4, t, col);
    ui_fill(c, x + 2, y + h - t, w - 4, t, col);
    ui_fill(c, x, y + 2, t, h - 4, col);
    ui_fill(c, x + w - t, y + 2, t, h - 4, col);
    ui_fill(c, x + 1, y + 1, 1, 1, col); ui_fill(c, x + w - 2, y + 1, 1, 1, col);
    ui_fill(c, x + 1, y + h - 2, 1, 1, col); ui_fill(c, x + w - 2, y + h - 2, 1, 1, col);
    if (t > 1) {
        ui_fill(c, x + 2, y + 2, 1, 1, col); ui_fill(c, x + w - 3, y + 2, 1, 1, col);
        ui_fill(c, x + 2, y + h - 3, 1, 1, col); ui_fill(c, x + w - 3, y + h - 3, 1, 1, col);
    }
}

void ui_frame(UiCanvas *c, int x, int y, int w, int h, int t, uint32_t col)
{
    ui_fill(c, x, y, w, t, col);
    ui_fill(c, x, y + h - t, w, t, col);
    ui_fill(c, x, y + t, t, h - 2 * t, col);
    ui_fill(c, x + w - t, y + t, t, h - 2 * t, col);
}

void ui_round(UiCanvas *c, int x, int y, int w, int h, int r, uint32_t col)
{
    static const int cut[5][4] = { { 0, 0, 0, 0 }, { 1, 0, 0, 0 }, { 1, 1, 0, 0 }, { 2, 1, 1, 0 }, { 3, 2, 1, 1 } };
    int j;
    if (r > 4) r = 4;
    if (r < 0) r = 0;
    if (2 * r > h) r = h / 2;
    for (j = 0; j < r; j++) {
        int k = cut[r][j];
        ui_fill(c, x + k, y + j, w - 2 * k, 1, col);
        ui_fill(c, x + k, y + h - 1 - j, w - 2 * k, 1, col);
    }
    ui_fill(c, x, y + r, w, h - 2 * r, col);
}

void ui_dashed(UiCanvas *c, int x, int y, int w, int h, uint32_t col)
{
    int i;
    for (i = 0; i < w; i += 4) { ui_fill(c, x + i, y, i + 2 > w ? 1 : 2, 1, col); ui_fill(c, x + i, y + h - 1, i + 2 > w ? 1 : 2, 1, col); }
    for (i = 0; i < h; i += 4) { ui_fill(c, x, y + i, 1, i + 2 > h ? 1 : 2, col); ui_fill(c, x + w - 1, y + i, 1, i + 2 > h ? 1 : 2, col); }
}

void ui_disc(UiCanvas *c, int cx, int cy, int r, uint32_t col)
{
    int dy;
    for (dy = -r; dy <= r; dy++) {
        int dx = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= r * r + r) dx++;
        ui_fill(c, cx - dx, cy + dy, 2 * dx + 1, 1, col);
    }
}

void ui_ring(UiCanvas *c, int cx, int cy, int r, uint32_t col)
{
    int dy;
    for (dy = -r; dy <= r; dy++) {
        int dx = 0, din = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= r * r + r) dx++;
        while ((din + 1) * (din + 1) + dy * dy <= (r - 1) * (r - 1) + (r - 1)) din++;
        if (dy == -r || dy == r || din == 0) ui_fill(c, cx - dx, cy + dy, 2 * dx + 1, 1, col);
        else { ui_fill(c, cx - dx, cy + dy, dx - din + 1, 1, col); ui_fill(c, cx + din, cy + dy, dx - din + 1, 1, col); }
    }
}

/* ---- text ---- */

int ui_lh(int font) { return ui_fonts[font].ascent + ui_fonts[font].descent; }

static int glyph_adv(const UiFont *f, unsigned ch)
{
    if (ch >= 128) ch = '?';
    return f->g[ch].adv;
}

int ui_text_w(int font, const char *s)
{
    const UiFont *f = &ui_fonts[font];
    int w = 0;
    for (; *s; s++) if ((unsigned char)*s != 0x0e && (unsigned char)*s != 0x0f) w += glyph_adv(f, (unsigned char)*s);
    return w;
}

static void draw_glyph(UiCanvas *c, int x, int base, const UiFont *f, unsigned ch, uint32_t col)
{
    const UiGlyph *g;
    const uint8_t *src;
    int gx, gy, i, j, i0 = 0, j0 = 0, i1, j1;
    if (ch >= 128) ch = '?';
    g = &f->g[ch];
    if (!g->w) return;
    src = f->px + g->off;
    col = order(col);
    gx = x + g->xo + c->ox;
    gy = base + g->yo + c->oy;
    i1 = g->w; j1 = g->h;
    if (gx < c->cx0) i0 = c->cx0 - gx;
    if (gy < c->cy0) j0 = c->cy0 - gy;
    if (gx + i1 > c->cx1) i1 = c->cx1 - gx;
    if (gy + j1 > c->cy1) j1 = c->cy1 - gy;
    for (j = j0; j < j1; j++) {
        uint32_t *p = c->px + (long)(gy + j) * c->pitch + gx;
        const uint8_t *s = src + j * g->w;
        for (i = i0; i < i1; i++) {
            unsigned a = s[i];
            if (a == 255) p[i] = col;
            else if (a) p[i] = blend(p[i], col, a + (a >> 7));
        }
    }
}

int ui_text_em(UiCanvas *c, int x, int y, int font, uint32_t col, uint32_t em, const char *s)
{
    const UiFont *f = &ui_fonts[font];
    int x0 = x, base = y + f->ascent;
    uint32_t cur = col;
    for (; *s; s++) {
        unsigned ch = (unsigned char)*s;
        if (ch == 0x0e) { cur = em; continue; }
        if (ch == 0x0f) { cur = col; continue; }
        draw_glyph(c, x, base, f, ch, cur);
        x += glyph_adv(f, ch);
    }
    return x - x0;
}

int ui_text(UiCanvas *c, int x, int y, int font, uint32_t col, const char *s) { return ui_text_em(c, x, y, font, col, col, s); }

int ui_text_right(UiCanvas *c, int xr, int y, int font, uint32_t col, const char *s)
{
    int w = ui_text_w(font, s);
    ui_text(c, xr - w, y, font, col, s);
    return w;
}

int ui_text_fit(UiCanvas *c, int x, int y, int maxw, int font, uint32_t col, const char *s)
{
    const UiFont *f = &ui_fonts[font];
    char buf[256];
    int n = 0, w = 0, ell = glyph_adv(f, 0x0c);
    if (ui_text_w(font, s) <= maxw) return ui_text(c, x, y, font, col, s);
    while (s[n] && n < (int)sizeof buf - 2 && w + glyph_adv(f, (unsigned char)s[n]) + ell <= maxw) { w += glyph_adv(f, (unsigned char)s[n]); n++; }
    while (n > 0 && s[n - 1] == ' ') n--;
    memcpy(buf, s, (size_t)n);
    buf[n] = 0x0c; buf[n + 1] = 0;
    return ui_text(c, x, y, font, col, buf);
}

int ui_wrap(UiCanvas *c, int x, int y, int w, int maxlines, int font, uint32_t col, const char *s)
{
    const UiFont *f = &ui_fonts[font];
    int lines = 0, lh = ui_lh(font);
    while (*s && lines < maxlines) {
        char buf[256];
        int n = 0, lw = 0, brk = -1;
        while (*s == ' ') s++;
        while (s[n] && n < (int)sizeof buf - 1) {
            int a = glyph_adv(f, (unsigned char)s[n]);
            if (lw + a > w) break;
            if (s[n] == ' ') brk = n;
            lw += a; n++;
        }
        if (s[n] && brk > 0 && lines < maxlines - 1) n = brk;   /* break at the last space, unless this is the last line */
        if (s[n] && lines == maxlines - 1) {   /* the last line: cut it with an ellipsis */
            ui_text_fit(c, x, y + lines * lh, w, font, col, s);
            return lines + 1;
        }
        memcpy(buf, s, (size_t)n); buf[n] = 0;
        ui_text(c, x, y + lines * lh, font, col, buf);
        s += n;
        lines++;
        if (n == 0) break;
    }
    return lines;
}
