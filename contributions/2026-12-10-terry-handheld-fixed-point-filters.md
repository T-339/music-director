---
title: Handheld: md-core's filters in fixed point, and the engine test compares them on the RG280V
who: Terry (T-339)
ai: Claude Code
date: 2026-12-10
status: trying it
files: handheld/core/ (md_engine.c, md_internal.h, md_core.h, README.md), handheld/tools/md_play.c, handheld/bench/ (md_bench.c, Makefile, README.md), handheld/BRIEFING.md
idea-board:
---

## What changed
The handheld's sound engine now does its filters in whole-number (fixed-point) maths instead of floating point,
which the RG280V's chip does much faster. The engine test can switch between the two on the device and time both.

## Why
The engine test on the RG280V showed Terry's song is too heavy: its busiest parts need 118 to 153% of the chip at
44.1 kHz and crackle. The engine needs to be 2 to 3 times faster there. Filters are the largest single cost, and on
this chip a floating-point filter takes 79 clock cycles a sample against 31 in fixed point.

## How to try it
From `handheld/`: `make`, then `build/md_play backup.json song.wav -speed` (fixed point) and the same with `-float`
(as before). On the RG280V: copy `bench/md-bench.opk` into Apps and a backup into Home, run **MD Engine Test**, and
send back `md-bench.log`. While the song plays, B switches the filters between fixed point and float, and L2 tries
real-time priority for the sound.

## Technical notes (for people and AIs)
- `MdFilter` keeps a fixed-point copy of its coefficients (Q28) and its own state (direct form I, Q24, 64-bit sums,
  with the dropped bits fed into the next sample). A filter whose coefficients don't fit in Q28 stays in float.
  Switching between the two carries the filter's memory across.
- `md_fixed_filters(on)` / `md_fixed_filters_on()` in `md_core.h`: one switch for the whole program, fixed by default.
- Conversions to and from float are separate passes, four samples at a time; filters in a row convert once
  (`filters_series`: a voice's filters, a pad strip's EQ and tone, the guitar cabinet). The reverb's loops now
  filter a block at a time (their delays are far longer than a block, so this is the same sound).
- Removed `md_filter_run` from `md_internal.h` (unused).
- Engine test: times the first 30 s of the song with fixed and float filters, at 32 kHz, and at real-time
  priority; splits the worst buffer into planning notes and making sound; checks that the chip's flush-to-zero
  bit stays on and what a tiny number costs with it off and on; logs the sound thread's priority. It links
  `-lpthread`.
- Nothing in the web app was changed.

## Checked
- [x] `make test`: 55 of 55 cases match the web app
- [x] `make test-song`: 13 of 13 cases match
- [x] Terry's backup: the song and pads match as before (pad 12, the random plucked one, at 20 takes)
- [x] Against double precision, a 30 Hz lowpass is more accurate than the float version (-92 dB against -67 dB)
- [x] On a PC Terry's song renders at about 42 times real time, against 29 with float filters
- [x] Cross-compiled for the RG280V and run under QEMU with Terry's song (all four timings and live playing)
- [x] Timed on the real RG280V (10 December): 70.0% against 71.8% with float filters, only 3% saved; see the device profile entry
- [x] Web app files not touched

## Open questions
- If the device shows the filters weren't enough: more of each voice in fixed point (oscillators, plucked
  strings, envelopes), and/or 32 kHz. Terry says 32 kHz is fine (10 December).
