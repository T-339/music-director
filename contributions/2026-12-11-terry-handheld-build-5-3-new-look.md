---
title: Handheld Build 5.3, the new look
who: Terry (T-339)
ai: Claude Code
date: 2026-12-11
status: ready
files: handheld/app/screens.c, handheld/app/screens.h, handheld/app/main.c, handheld/app/Makefile, handheld/app/README.md, handheld/app/opk/default.gcw0.desktop, handheld/screentest/ui_draw.c, handheld/screentest/ui_draw.h, handheld/screentest/Makefile, handheld/screentest/README.md, handheld/tools/make_fonts.py, handheld/fonts/BarlowSemiCondensed-*.ttf, handheld/fonts/BarlowSemiCondensed-OFL.txt, handheld/core/md_core.h, handheld/core/md_internal.h, handheld/core/md_engine.c, handheld/core/md_song.c, handheld/core/md_song.h, handheld/core/md_band.c, handheld/core/md_band.h, handheld/core/README.md, handheld/BRIEFING.md, CREDITS.md
idea-board:
---

## What changed
The handheld app has a new look, from Terry's mock-up matched to the RG280V's case: Pads, Band and Pad sound as
drawn, and every other screen, pop-up, the menu and the screen picker in the same colours, panels, top and bottom
bars and font (Barlow Semi Condensed). Band and Pads show live level meters; Pad sound has knobs, a fader and a
picture of the pad's loop.

## Why
Terry had the screens designed and asked for them, then for the whole app to match.

## How to try it
Copy `md-app.opk` to the RG280V and start "MD Build 5.3". Play some pads: their meters move. X on a pad opens Pad
sound (D-pad picks, L2/R2 turn, A acts, Y hears, B closes). On Band, Start, then Left/Right and Up/Down set the
parts; R1 moves to the energy and the strip. On a PC, `make shots` in `handheld/app` writes every screen and pop-up
to `shots/`, including `playing-*.ppm` and `pop-*.ppm`.

## Technical notes (for people and AIs)
- Colours are in `app/screens.h` (the old names are kept as aliases). The bars, panels, rows and badges are drawn
  by helpers at the top of `app/screens.c` (`panel`, `chosen`, `seg`, `hints`, `scr_box`, `scr_rows`, `list_panel`).
- Fonts: `tools/make_fonts.py` now takes a symbol font (DejaVu Sans Bold) for the arrows and stars Barlow lacks, and
  bakes fixed Barlow sizes for the mock-up screens (`F_B8B` to `F_B26B` in `screentest/ui_draw.h`). The smooth text
  style is Barlow Semi Condensed Medium.
- Meters: the engine keeps each voice's level (every fourth 64-sample block, the loudest of 4 points, times its
  envelope and level) against its pad (`md_route_pads`) or band layer, and `md_meters` / `md_player_meters` give
  and reset them. The screen reads them 20 times a second (`meters_take` in `scr_poll`), mapped from -30 to -3 dB.
- Pad sound's knobs are drawn once into small pictures (41 turns, smoothed) and copied with `ui_blit`.
- `md_band_info` gives the next bar's chord (`next`) for Band's chord panel.
- Band's Rising level moved from its own row to the strip under the columns.
- R1 now reaches the Band screen (`main.c`).

## Checked
- [x] `make shots` on a copy of Terry's backup, every screen at every text size and both styles, plus pads, band and
  Pad sound playing and nine pop-ups; overlaps fixed
- [x] Sound cost: band and three pads for 37 s under the MIPS emulator, 25.35 s before and 25.25 s after (noise), and
  the same WAV byte for byte; on a PC the sound load was unchanged (0.8%, 1.4%, 1.7%) and no gaps
- [x] AddressSanitizer and UBSan, with scripted presses through every restyled screen: no errors
- [x] `make test` 75/75, `make test-api` 123/123, `md_song_test` 124/124 on Terry's copy; Terry's backup unchanged

## Open questions
- The meter screens redraw about 21 times a second while playing (8 to 15 before). The drawing thread runs below
  the sound, but its share on the RG280V should be checked in md-app.log; if it's high, the meters can drop to 10 a
  second.
