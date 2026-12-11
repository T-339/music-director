---
title: Handheld Build 5.7.1, Rising gets its own column on the Band screen
who: Terry (T-339)
ai: Claude Code
date: 2026-12-11
status: ready
files: handheld/app/screens.c, handheld/app/main.c, handheld/app/README.md, handheld/BRIEFING.md, handheld/app/opk/default.gcw0.desktop
idea-board:
---

## What changed
The Band screen has eight columns: Rising (the emerging melody) sits next to Lead with its own level, on/off and
sound. It used to be a cell in the strip under the columns. The strip is now Groove, Feel, Fills and Brain.

## Why
Terry's video: every slider at zero, yet a part still playing. It was Rising, whose level (60%) was in the strip,
not on a slider. All parts at zero should mean silence.

## How to try it
1. Band, Start.
2. Turn every column down to 0% (Rising is the second one). The band goes quiet.

## Technical notes (for people and AIs)
- `BCOL[NBCOL]` lists the columns; `BC_RISE` is gone from the strip, so R1's cells are Energy, Groove, Feel, Fills
  and Brain. The columns are 38 pixels apart instead of 44.
- No change to md-core or to what's saved: Rising's level was always `st.mix.rise`.

## Checked
- [x] The app's sound recorded (SDL's disk driver) with every column turned to zero: silent after the echo dies. The
      same with Rising left up: the band plays on at about -20 dBFS, which is what Terry heard
- [x] Pictures of the Band screen and its pop-ups; QEMU pictures of the device build
- [ ] On the RG280V itself (Terry)
