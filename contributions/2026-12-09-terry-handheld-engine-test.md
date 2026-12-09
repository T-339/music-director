---
title: Handheld: Phase 0 results, and an engine test app for the RG280V
who: Terry (T-339)
ai: Claude Code
date: 2026-12-09
status: trying it
files: handheld/bench/ (md_bench.c, Makefile, opk/, README.md), handheld/BRIEFING.md
idea-board:
---

## What changed
Terry ran the Phase 0 test on the RG280V; its results are now in `handheld/BRIEFING.md`. A second test app, **MD
Engine Test**, times the real sound engine (md-core) on the device, then plays four bars of a full band through
it so it can be heard from the handheld. The web app is not changed.

## Why
Phase 0 timed simple test voices. The real engine's voices do more (more filters, sends to the reverb and echo)
and run with the full effects chain, so its own numbers are needed before choosing how many notes the handheld
can play at once.

## How to try it
See `handheld/bench/README.md`: copy `md-bench.opk` into **Apps** over the USB cable, start **MD Engine Test**,
wait about half a minute while it times the engine (no sound yet), listen to the band, quit with Select, then copy
`md-bench.log` from **Home**.

## Technical notes (for people and AIs)
- Phase 0 results: 996 MHz, screen 320 x 480 at 60 Hz, ALSA at 44.1 kHz / 512 frames. A test voice costs about 390
  cycles a sample. No crackles up to about a third of the chip at 44.1 kHz; the first at about half. Brief load spikes
  of 80 to 120% happen even at low load.
- The firmware mounts the second card at `/media/<card name>`, not `/media/sdcard`. The engine test finds it by its
  device (`/dev/mmcblk1`) and writes and deletes a test file there.
- The engine test links md-core unchanged. A small scheduler plays the band's notes 0.1 s ahead from the audio
  callback, as the web app's scheduler does.

## Checked
- [x] Builds for the desktop and the RG280V without warnings
- [x] Runs under QEMU (RG280V build): times everything, writes the log, plays the band
- [x] Run on the real RG280V: twice (before and after the speed work)
- [x] Web app files not touched

## Second round (same day)
The first engine test showed md-core too heavy (the band at 64% of the chip, crackling; effects 19% with nothing
playing). md-core was reworked for speed without changing its sound (all 55 comparison cases still match; under QEMU
the band takes about half the time): block-by-block stages, 64-sample blocks, cheaper filter set-up, a lookup table
in the compressor, idle effects skipped, denormals flushed. The test app now also times the chip's basic operations
(floating point against fixed point), times the effects while the band plays, offers bigger buffers (L1/R1) and
redraws the screen 10 times a second.

Result on the device: the band went from 64% of the chip to 32% at 44.1 kHz; one note costs 330 to 870 cycles a
sample (was 630 to 1600); the effects cost about 5% while music plays. With a 1024-frame buffer (23 ms) it played
with no crackles. Details and the decisions that follow are in `handheld/bench/README.md`.

## Open questions
- How many notes at once to allow, and whether to run at 44.1 or 32 kHz, wait for `md-bench.log`.
