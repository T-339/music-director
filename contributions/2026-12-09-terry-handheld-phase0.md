---
title: Handheld Phase 0: sound and load test for the RG280V
who: Terry (T-339)
ai: Claude Code
date: 2026-12-09
status: trying it
files: handheld/phase0/ (md_phase0.c, font5x7.h, Makefile, opk/, README.md), handheld/BRIEFING.md
idea-board:
---

## What changed
A small test program for the RG280V handheld. It plays a tone you control with the D-pad, adds Music Director-style
test voices four at a time, shows how hard the chip is working, and runs a benchmark that saves its results to a log
file. It's the first step of the handheld plan (Phase 0 in `handheld/BRIEFING.md`). The web app is not changed.

## Why
To prove the build tools work for the RG280V and to measure, on the real device, how many voices the chip can play
before it crackles. Every later decision about the sound engine depends on that number.

## How to try it
See `handheld/phase0/README.md`: copy `md-phase0.opk` into **Apps** over the USB cable, start **MD Phase 0**, press
L2 for the benchmark, then copy `md-phase0.log` from **Home** back to the PC.

## Technical notes (for people and AIs)
- Plain C99 with SDL2. One source file for now; md-core starts in Phase 1.
- The firmware's C library is uClibc-ng 1.0.38, so ordinary glibc cross-compilers won't do. The toolchain was built
  from OpenDingux's Buildroot at the firmware's exact commit (`26145a93f2`): gcc 11.1, binutils 2.37, hard float (FPXX, legacy NaN, as the firmware; Buildroot defaults to soft float, which the firmware cannot mix with),
  `--with-mips-plt`. The program links against the firmware's own `libSDL2` (2.0.16).
- The buttons are read as the keys the device tree gives them (A = Left Ctrl, B = Left Alt, X = Space, Y = Left
  Shift, L1 = Tab, R1 = Backspace, L2 = Page Up, R2 = Page Down, Start = Enter, Select = Escape), so the desktop
  build uses the same keys.
- Test voice: polyBLEP saw, trapezoidal state-variable low-pass filter (coefficients once per buffer), exponential
  envelope. The benchmark fits a line to time-per-sample against voice count to get the cost of one voice.
- The bitmap font (`font5x7.h`) was drawn by hand for this project.
- Settings for testing: `MD_TEST_SECONDS`, `MD_BENCH`, `MD_SCREENSHOT` (see the README).

## Checked
- [x] Desktop build runs (dummy video, disk audio): tone measured at 440 Hz, benchmark completes, screen drawn correctly
- [x] RG280V build runs in `qemu-mipsel` with the firmware's own libraries (SDL 2.0.16): tone measured at 440 Hz, benchmark completes and detects gaps when overloaded
- [ ] Runs on the real RG280V (Terry)
- [x] Web app untouched, so no smoke test needed

## Open questions
- How many voices fit under 50% load on the real chip, and does 32 kHz help enough to be worth it?
- Is the screen mode 320 x 240 or 320 x 480? The program logs it.
