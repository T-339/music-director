---
title: Music Director Lite, milestone M0 (toolchain, baseline and the skeleton)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-17
status: ready
files: handheld/lite/ (Makefile, main.c, screens.c, lite.h, tools/, opk/, README.md, TOOLCHAIN.md, .gitignore, pictures/)
idea-board: handheld/lite/planning/05-build-plan.md (M0)
---

## What changed
A new handheld app, Music Director Lite, now exists as an empty frame: it opens on the RG280V with the five tabs
(Chords · Band · Compose · Pads · Song), plays a soft chord, moves between tabs with L2/R2, and quits from Help (Select).
It comes as its own OPK, `handheld/lite/opk/md-lite.opk`, beside the full app.

## Why
M0 of the Lite build plan: the tools set up, the full app's tests passing as a baseline, and a skeleton the next
milestones (Band and Chords first) fill in.

## How to try it
Copy `handheld/lite/opk/md-lite.opk` into the RG280V's Apps folder and start "Music Director Lite". You should hear a
soft chord and see Band lit. L2/R2 change tab; Select opens Help; Down then A quits.

## Technical notes (for people and AIs)
- Own folder and Makefile; links md-core (`handheld/core`) and `handheld/screentest/ui_draw.c` unchanged. Nothing in
  `handheld/app` or `handheld/core` changed.
- Sound as the full app: 32 kHz, 2048-frame buffer, 64 voices, md_set_output(handheld). Draws only on change.
- Quitting follows Build 2.1-2.4: a 6 s watcher thread, and on the handheld no SDL_CloseAudioDevice (pause, close the
  screen, _exit). The PC/ASan build frees everything.
- `make test` (ASan, MD_PRESS script, MD_FRAMES pictures, disk sound) and `make test-qemu` (the MIPS build under
  qemu-mipsel, pictures compared byte for byte). `tools/setup_toolchain.sh` and `TOOLCHAIN.md` set the tools up.
- QEMU must run with `-cpu XBurstR2`: the official toolchain's uClibc uses Ingenic instructions.

## Checked
- [x] Build 6.5 baseline: `make test` 75/75, `make test-api` (md_song_test) 193/193 on the PC and under QEMU, the
      app's desktop build and md-app.opk build
- [x] Lite's scripted run clean under ASan; the MIPS build's 6 pictures under QEMU identical to the PC's
- [x] The OPK holds only md-lite, default.gcw0.desktop and icon.png (no personal data, no firmware)
- [ ] No console errors / `tools/smoke.py` (the web app wasn't changed)

## Open questions
- The opening chord is deliberately quiet (peak about -24 dBFS); Terry may want it louder on the speaker.
