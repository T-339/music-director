---
title: Handheld Phase 2: screen test 3 (moving pads, cheaper sending to the graphics chip, 5-star catches)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-10
status: ready
files: handheld/screentest/*, handheld/mockup/index.html, handheld/BRIEFING.md
idea-board:
---

## What changed
"MD Screen Test 3" for the RG280V. On Pads you can now move a pad: R2 picks it up, the D-pad moves it, A puts it
down and it swaps places with the pad there (B puts it back). It's also in the pad's settings ("Move this pad").
The catches' stars now go from 0 to 5, as on the phone. The speed test looks at the biggest cost Test 2 found:
sending pictures to the graphics chip.

## Why
Terry wants to put his pads in any order (by type, or however he needs them), for example swapping pad 8 and pad
1. He asked what the stars on the Catches screen are for: they're the phone's rating, which goes to 5, but the
mock-up only showed 3. Test 2's log showed most of the drawing cost is sending pictures, not presenting them.

## How to try it
See `handheld/screentest/README.md`: copy `md-screens.opk` into **Apps** (Tests 1 and 2 can be deleted), start
**MD Screen Test 3**, leave it alone for the first minute, then on Pads press R2, move with the D-pad, A to put it
down. Send `md-screens.log` back. The mock-up (`handheld/mockup/index.html`) does the same with its R2 key (2).

## Technical notes (for people and AIs)
- SDL 2.0.16's OpenGL ES 1 renderer takes only `SDL_PIXELFORMAT_ABGR8888`. Our ARGB textures got a hidden native
  texture, and every `SDL_UpdateTexture` converted the pixels first. The app now picks the renderer's own format,
  and `ui_draw.c` swaps red and blue as it writes (`ui_bgr`, in `ui_fill` and `draw_glyph` only, the two places
  pixels are written). Colours are still written 0xAARRGGBB in the code.
- Each graphics-chip layer has two pictures: the one last sent and the next. The next is drawn whole, compared row
  by row, and only runs of changed rows are sent (runs closer than 8 rows are joined). A new texture is sent whole.
- Speed test parts: as test 2 (ARGB, whole), in the chip's order (whole), changed rows only. The log adds rows sent
  a frame. Afterwards: changed rows only, drawing thread at niceness 10.
- Moving pads: while a pad is lifted the grid shows the swap (the lifted pad over its new place, drawn last with a
  shadow; the pad there shown in the old place). Changing screen puts it back. The phone got the same on the branch
  `phone-move-pads`; the briefing notes that positions must stay in step with the phone once the handheld saves its own data.
- `MD_FORCE_ABGR=1` checks the swapped colours on a PC.

## Checked
- [x] Builds for the PC and the RG280V with no warnings; all three speed-test parts run under `qemu-mipsel`
- [x] `make shots`, including pad 8 lifted over pad 1, and 5 stars on Catches, looked at
- [x] Under a virtual X display with `MD_FORCE_ABGR=1`: colours right in the swapped parts, no stale rows in slides
      with changed rows only (frames saved and looked at); rows sent a frame fell from about 120-150 to 45
- [x] Mock-up in a headless browser: pad 8 picked up, moved to pad 1 and put down ("Pads 8 and 1 swapped"), no errors
- [x] On the device (Terry): no sound gaps; changed rows only cut the drawing thread to under 10% (results in the
      README). Terry chose smooth, large text, wants moving pads on the phone too, and starred catches first

## Open questions
What the stars should do beyond marking (sort the best first, or show only starred catches?). Whether the phone
app should get moving pads too. At the pixel font's smallest size, filled and hollow stars look alike.
