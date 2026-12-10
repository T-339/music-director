---
title: Handheld Phase 2: screen test app (text sizes, slides, and what drawing costs)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-10
status: ready
files: handheld/screentest/*, handheld/tools/make_fonts.py, handheld/fonts/*, handheld/core/md_song.c, handheld/core/md_song.h, handheld/mockup/index.html, handheld/BRIEFING.md
idea-board:
---

## What changed
A test app for the RG280V, "MD Screen Test 1". It draws the six main screens of the Phase 2 mock-up at their real
size, in a pixel and a smooth typeface at three sizes. L1/R1 slide between the screens, and your song plays
underneath. For its first minute it tests itself: it draws the screens three ways (software every frame, software
only when something changes, and the graphics chip stacking and sliding them) and logs what each costs while the
song plays. Terry's decisions on the first mock-up questions are recorded in the mock-up and the briefing.

## Why
Terry settled the screen order and the face-button notes (chord notes, B lowest, then Y, X, A). The text size needs
judging in the hand, not on a PC. He also wanted animated slides between screens, and asked whether the graphics
chip could take some of the drawing. This app answers all three on the device before the real interface is built.

## How to try it
See `handheld/screentest/README.md`: copy `md-screens.opk` into **Apps**, keep the backup `.json` in **Home**,
start **MD Screen Test 1**, leave it alone for the first minute, then try the screens and the menu (Select). Send
`md-screens.log` back, with the text size you liked.

## Technical notes (for people and AIs)
- `handheld/screentest/ui_draw.c` is the start of the handheld's drawing code: boxes, dots and bitmap text into a
  32-bit picture, all in whole numbers. `screens.c` is a C port of the mock-up's screens; layouts follow the text
  size (lists scroll, labels are cut with an ellipsis).
- Fonts are turned into bitmaps at build time by `handheld/tools/make_fonts.py` (Pillow), at the exact sizes used.
  Pixelify Sans is in `handheld/fonts` with its licence (SIL OFL); the smooth font is DejaVu Sans from the system.
  Pixelify's "B" looks a lot like "G" at small sizes: that's how it's drawn, not a bug.
- md-core gained `md_player_skip(p, bars)`: jump ahead by whole bars in the song playing (it moves the point the
  bar is counted from). The speed test uses it to start Terry's song at 1:20, its busiest part (56 voices on
  average there against 24 from the top). Nothing else in the engine changed.

## Checked
- [x] Builds for the PC and the RG280V with no warnings; runs under `qemu-mipsel` with SDL's dummy drivers
- [x] Every screen at all six text settings drawn to pictures and looked at (`make shots`)
- [x] Under a virtual X display with OpenGL, the graphics-chip mode's layers and slides match the software drawing
- [x] Engine tests: `make test` 55 of 55
- [x] On the device (Terry): the speed test ran; results in the README. The picture filled only half the screen, fixed in Test 2 (`2026-12-10-terry-handheld-screen-test-2.md`)

## Open questions
Which text size and typeface. Whether the graphics chip is worth it (the log will say). If the pixel look wins,
whether to draw our own bitmap font (Pixelify's "B" and "G" are close at small sizes).
