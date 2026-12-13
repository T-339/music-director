#!/usr/bin/env python3
"""Turn TrueType fonts into bitmap fonts for the handheld, as C source (one file, made at build time).

    python3 make_fonts.py OUT.c PIXEL.ttf SMOOTH.ttf SYMBOL.ttf FONTS_DIR

PIXEL.ttf is the pixel style's font, SMOOTH.ttf the smooth style's (Barlow Semi Condensed Medium), SYMBOL.ttf a font
with the symbols below (DejaVu Sans Bold). FONTS_DIR holds Barlow Semi Condensed in three weights, for the fixed
sizes the restyled screens and the bars use (the "design" fonts, from Terry's mock-up at 320 x 240).

The screens are drawn in software at 320 x 240, so each font is drawn once here at the exact pixel sizes the
screens use, and the C code only copies the glyphs. Each glyph pixel is a coverage from 0 to 255 (the pixel
font is drawn without smoothing, so only 0 or 255).

Characters: printable ASCII, plus a few symbols the screens use, on the codes below 32 (see ui_draw.h):
  1 left-pointing triangle, 2 right-pointing triangle, 3-6 arrows up, down, left, right,
  7 star, 8 hollow star, 9 dot, 11 middle dot, 12 ellipsis, 16 the D-pad, 17-20 triangles, 21 the degree sign.
The symbols come from the smooth font in both styles (the pixel font doesn't have them).

Needs Pillow (pip install pillow).
"""
import sys
from PIL import Image, ImageDraw, ImageFont

SYMBOLS = {1: '◂', 2: '▸', 3: '↑', 4: '↓', 5: '←', 6: '→',
           7: '★', 8: '☆', 9: '●', 11: '·', 12: '…',
           16: '✚', 17: '▲', 18: '▼', 19: '◀', 20: '▶', 21: '°'}

# (C name, style, pixel size). The sizes for each text size setting are chosen in ui_draw.c.
PIXEL_SIZES = [10, 13, 16, 20, 24]
SMOOTH_SIZES = [9, 10, 12, 15, 18, 22]
# the design fonts: (C name, pixel size, weight), in the order of ui_draw.h's F_B8B...
DESIGN = [('b8b', 8, 'Bold'), ('b9m', 9, 'Medium'), ('b9s', 9, 'SemiBold'), ('b9b', 9, 'Bold'), ('b10s', 10, 'SemiBold'),
          ('b10b', 10, 'Bold'), ('b11m', 11, 'Medium'), ('b11s', 11, 'SemiBold'), ('b11b', 11, 'Bold'), ('b13b', 13, 'Bold'),
          ('b15b', 15, 'Bold'), ('b26b', 26, 'Bold')]


def glyph(font, ch, smooth):
    """The glyph's coverage bitmap, cropped to its ink, with its offset from the pen position on the baseline."""
    asc, desc = font.getmetrics()
    w = int(font.getlength(ch)) + font.size + 4
    h = asc + desc + 8
    im = Image.new('L', (w, h), 0)
    d = ImageDraw.Draw(im)
    d.fontmode = 'L' if smooth else '1'
    base = asc + 4
    d.text((2, base), ch, font=font, fill=255, anchor='ls')
    box = im.getbbox()
    adv = int(round(font.getlength(ch)))
    if not box:
        return 0, 0, 0, 0, adv, b''
    x0, y0, x1, y1 = box
    data = im.crop(box).tobytes()
    return x0 - 2, y0 - base, x1 - x0, y1 - y0, adv, data


def build(path_out, pixel_ttf, smooth_ttf, symbol_ttf, fonts_dir):
    fonts = [('pixel', s, pixel_ttf, False, 'f_pixel_%d' % s) for s in PIXEL_SIZES] + \
            [('smooth', s, smooth_ttf, True, 'f_smooth_%d' % s) for s in SMOOTH_SIZES] + \
            [('design', s, '%s/BarlowSemiCondensed-%s.ttf' % (fonts_dir, wt), True, 'f_' + n) for n, s, wt in DESIGN]
    out = ['/* Made by tools/make_fonts.py from %s, %s, %s and Barlow Semi Condensed: do not edit. */' %
           (pixel_ttf.split('/')[-1], smooth_ttf.split('/')[-1], symbol_ttf.split('/')[-1]),
           '#include "ui_draw.h"', '']
    table = []
    for style, size, ttf, smooth, name in fonts:
        f = ImageFont.truetype(ttf, size)
        sym = ImageFont.truetype(symbol_ttf, size)
        asc, desc = f.getmetrics()
        px = bytearray()
        gl = []
        for code in range(128):
            if 32 <= code < 127:
                g = glyph(f, chr(code), smooth)
            elif code in SYMBOLS:
                g = glyph(sym, SYMBOLS[code], smooth)
            else:
                gl.append('{0,0,0,0,0,0}')
                continue
            xo, yo, w, h, adv, data = g
            gl.append('{%d,%d,%d,%d,%d,%d}' % (xo, yo, w, h, adv, len(px)))
            px += data
        out.append('static const unsigned char %s_px[%d] = {' % (name, max(1, len(px))))
        for i in range(0, len(px), 24):
            out.append('  ' + ','.join(str(b) for b in px[i:i + 24]) + ',')
        if not px:
            out.append('  0')
        out.append('};')
        out.append('static const UiGlyph %s_g[128] = {' % name)
        for i in range(0, 128, 8):
            out.append('  ' + ','.join(gl[i:i + 8]) + ',')
        out.append('};')
        out.append('')
        table.append('  { "%s", %d, %d, %d, %s_g, %s_px },' % (style, size, asc, desc, name, name))
    out.append('const UiFont ui_fonts[UI_FONT_COUNT] = {')
    out += table
    out.append('};')
    out.append('')
    with open(path_out, 'w') as fo:
        fo.write('\n'.join(out))
    print('%s: %d fonts' % (path_out, len(fonts)))


if __name__ == '__main__':
    if len(sys.argv) != 6:
        sys.exit(__doc__)
    build(sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5])
