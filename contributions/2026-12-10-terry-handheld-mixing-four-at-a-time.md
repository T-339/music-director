---
title: Handheld: md-core mixes four samples at a time, and engine test 5
who: Terry (T-339)
ai: Claude Code
date: 2026-12-10
status: trying it
files: handheld/core/ (md_engine.c, README.md), handheld/bench/ (md_bench.c, Makefile, README.md, opk/default.gcw0.desktop), handheld/BRIEFING.md
idea-board:
---

## What changed
The handheld's sound engine now does its mixing four samples at a time, which the RG280V's chip handles much
faster, and its plucked strings work a block at a time. It also claims all its memory when it starts, to avoid
stalls mid-song. Engine test 5 measures all three on the device.

## Why
The device's own profile (test 4) showed the simplest loops, adding one sound into another, as the largest cost:
25 cycles a sample on this chip because each step waited for the last. Terry wants every drop of performance from
the RG280V.

## How to try it
Copy `bench/md-bench.opk` into Apps (it shows as **MD Engine Test 5**) with a backup in Home, run it, and send back
`md-bench.log` and `md-bench-profile.txt`. On a PC: `build/md_play backup.json song.wav -speed`.

## Technical notes (for people and AIs)
- New kernels in `core/md_engine.c`: `mix_in`, `mix_in2`, `mix_in_st`, `scale_into`, `add_in`, `ramp_mul`,
  `ramp_mix_st` (four at a time, `restrict` buffers). Used in `voice_render`, `strip_block`, `graph_block`,
  `verb_block` and `render_block`. The same sums in the same order, except the envelope ramp's four lanes (at most
  one step of 16-bit sound different).
- `ks_block` replaces `ks_next`/`ks_gen`: the same sums, with the state in local variables for the block.
- `prefault_all` at the end of `md_create` writes to every page of the engine's buffers (putting back what is there).
- Engine test 5: times the four-at-a-time mix; the profiler uses a POSIX timer (1 ms) with setitimer as a fallback;
  links `-lrt` (static on the device).

## Checked
- [x] `make test`: 55 of 55; `make test-song`: 13 of 13; Terry's backup as before (pad 12 needs 20 takes, as always)
- [x] Terry's song: the same voices stolen, the sound within one step of 16-bit audio of before; 64 times real time
  on a PC, was 43
- [x] Cross-compiled and run under QEMU: the profiler takes a sample a millisecond
- [x] Run on the real RG280V (test 5): barely helped, 47.7% of the chip against 47.9% (31.9% at 32 kHz, was 34.8%);
  the chip waits on memory, not on the sums
- [x] Web app files not touched

## Open questions
None. The next step, fewer passes over memory, is in `2026-12-10-terry-handheld-fewer-passes.md`.
