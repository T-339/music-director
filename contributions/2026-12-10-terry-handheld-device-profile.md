---
title: Handheld: engine test 4 profiles the RG280V, and the plucked strings stop using 64-bit maths
who: Terry (T-339)
ai: Claude Code
date: 2026-12-10
status: trying it
files: handheld/core/ (md_engine.c, md_internal.h, README.md), handheld/bench/ (md_bench.c, Makefile, .gitignore, README.md, opk/default.gcw0.desktop), handheld/tools/profile_map.py, handheld/BRIEFING.md
idea-board:
---

## What changed
The engine test now records where the RG280V's time goes while it plays Terry's song, and a new tool turns that
record into a list of the engine's functions. The plucked-string sounds no longer use number types that the
handheld's chip can only handle slowly.

## Why
Test 3 showed the fixed-point filters saved only 3% on the device, against 1.4 times on a PC: the PC's profile is no
guide to the chip. Profiling the device build under QEMU found the plucked strings converting 64-bit numbers and
doubles every sample, which are library calls on a 32-bit chip.

## How to try it
Copy `bench/md-bench.opk` into Apps (replacing the old one; the menu shows **MD Engine Test 4**) and a backup into
Home, run it, and send back `md-bench.log` and `md-bench-profile.txt`. From `handheld/`:
`python3 tools/profile_map.py md-bench-profile.txt bench/md-bench.full` lists the time by function and line.

## Technical notes (for people and AIs)
- `MdVoice`: `ks_i`, `ks_len`, `ks_gen` are `int`; the read position is `ks_k` (whole samples) plus `ks_fr` (float
  fraction), replacing the `double ks_pos`. At rate 1 the output is identical, bit for bit.
- Engine test: a SIGPROF sampling profiler (program counter and return address, about every millisecond of CPU)
  during the 44.1 kHz song run; the six worst buffers with their time in the song and voices; new chip timings
  (float to fixed and back, mixing a block, a cache miss). The song is timed twice now (44.1 and 32 kHz): test 3
  settled float filters and real-time priority. Each build shows its version number in the menu, on screen and in
  the log. `make opk` keeps an unstripped `md-bench.full` for the profile (gitignored).
- Nothing in the web app was changed.

## Checked
- [x] `make test`: 55 of 55 cases match the web app
- [x] `make test-song`: 13 of 13 cases match
- [x] Terry's song renders exactly as before (bit for bit)
- [x] Cross-compiled and run under QEMU: the profile is written and maps to functions; the song's first 30 s took
  about 30% less time than with the old plucked strings
- [x] Run on the real RG280V (10 December): the song's first 30 s at 48% of the chip, was 70%
- [x] Web app files not touched

## Open questions
- For the Phase 2 planning: a 2048-frame buffer (46 ms at 44.1 kHz, 64 ms at 32 kHz) rides over the load spikes.
  Pads launch on the beat, scheduled ahead, so would that delay matter anywhere?
