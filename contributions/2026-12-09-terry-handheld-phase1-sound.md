---
title: Handheld Phase 1: md-core sound engine in C, matched to the web app
who: Terry (T-339)
ai: Claude Code
date: 2026-12-09
status: trying it
files: handheld/core/ (md_core.h, md_internal.h, md_engine.c, md_inst.c, README.md), handheld/tools/ (md_render.c, web_harness.html, web_render.js, compare.py), handheld/Makefile, handheld/.gitignore
idea-board:
---

## What changed
The first part of Phase 1 of the handheld plan: Music Director's sound engine rewritten in plain C, so the RG280V
can play it without a browser. Every lead instrument, pad, bass, guitar chord and drum kit from **Lighter sound**
is ported, with the reverb, echo, gated reverb, guitar drive, sidechain duck, compressor and limiter. A test tool
plays the same notes through this engine and through the web app's own code, then compares them. The web app is not
changed.

## Why
The handheld needs its own engine (a browser is too heavy for it). Comparing against the web app means a song made on
the phone will sound the same on the handheld.

## How to try it
On a PC with a C compiler, from `handheld/`: `make`, then `build/md_render score.txt out.wav` with a score like the
one in `handheld/core/README.md`, and play `out.wav`. `make test` runs the full comparison (it needs numpy, Node,
Playwright and Chromium).

## Technical notes (for people and AIs)
- C99, no memory allocated after `md_create`, one thread, fixed voice pool with stealing. Builds unchanged for the
  RG280V (`make rg280v CROSS=...`), and the RG280V build gives the same sound under QEMU (at most
  the smallest step of 16-bit audio apart, in a handful of samples).
- All 55 test cases match the web version (level within 1.5 dB, loudness over time within 2.5 dB, each octave of
  tone within 4 dB); most are within a few tenths of a dB.
- Chromium details that had to be copied (more in `handheld/core/README.md`): saw and square waves scaled by about
  0.848; feedback loops one 128-sample block late; fractional echo time; notes start on the next whole sample;
  noise and strings read between samples when a note starts between two; plucked strings fixed per note.
- The test harness snaps the web app's settings instead of letting them fade in over 0.1 s. It starts with half a
  second of silence (Chromium's compressor clamps at the very start of a context) and schedules each note when the
  render reaches it, as the app's scheduler does.

## Checked
- [x] `make test`: 55 of 55 cases match
- [x] Cross-compiled for the RG280V and run under QEMU: same sound (141 of ~940,000 samples off by one step)
- [ ] Timed on the real RG280V (waiting for the Phase 0 log)
- [x] Web app files not touched

## Open questions
- The voice count and effect quality for the device wait on the Phase 0 benchmark numbers from the RG280V.
- Next in Phase 1: the clock and 16th-note scheduler, pads, the turnaround, song playback and loading the web app's
  backup file.
