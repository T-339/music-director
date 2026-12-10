---
title: Handheld: fewer passes over memory per note, a shorter plucked-string loop, and engine test 6
who: Terry (T-339)
ai: Claude Code
date: 2026-12-10
status: trying it
files: handheld/core/ (md_engine.c, README.md), handheld/bench/ (md_bench.c, README.md, opk/default.gcw0.desktop), handheld/BRIEFING.md
idea-board:
---

## What changed
Each note now goes into the mix in one pass instead of four or five. Plucked notes use a shorter loop for nearly all
of their length. The engine test (version 6) now plays live at 32 kHz with a 2048-frame buffer, Terry's choice.

## Why
Test 5 showed the RG280V's chip waits on memory, not on sums: mixing four samples at a time barely helped. So the
way forward is reading and writing memory less. Terry wants every drop from the chip, and accepts 32 kHz and a
longer buffer (composing is step entry, so a quick response isn't needed).

## How to try it
Copy `bench/md-bench.opk` into Apps (it shows as **MD Engine Test 6**) with a backup in Home, run it, let the song
play through once, quit with Select, and send back `md-bench.log` and `md-bench-profile.txt`.

## Technical notes (for people and AIs)
- `voice_out` in `core/md_engine.c`: the envelope ramp, the left and right buses and up to two sends in one pass.
  The same sums in the same order as `ramp_mul`, `mix_in2` and `mix_in`, so the sound is identical. A note with a
  dry lowpass, a shaper after its envelope, or all three sends takes the old way.
- `ks_block` has a fast path for rate 1, past the fade-in, while the string sounds (99.9% of plucked samples in
  Terry's song): one string sample per output, two at a time. Its smoothing is `lp = c * lc + lp * (1 - lc)` (one
  multiply-add on the chain) instead of `lp += (c - lp) * lc`: rounding only.
- Engine test 6: times storing and reading a block on their own; for the six worst offline buffers and the live
  worst buffer, logs how much was the program's own CPU time (`CLOCK_THREAD_CPUTIME_ID`), to tell the engine's own
  spikes from time taken by the system. Live starts at 32 kHz, 2048 frames.

## Checked
- [x] `make test`: 55 of 55; `make test-song`: 13 of 13; Terry's backup 17 of 18 at 6 takes (pad 12, as always)
- [x] Terry's song: the one-pass mix alone identical, bit for bit; with the plucked-string loop within one step of
  16-bit sound (-112 dB), the same voices stolen
- [x] Cross-compiled and run under QEMU: the new timings and the CPU-time split appear in the log
- [x] Run on the real RG280V (test 6): about 5% saved (45.1% at 44.1 kHz, 30.1% at 32 kHz); the whole song played
  live at 32 kHz with a 2048-frame buffer, 64 voices, with no gaps
- [x] Web app files not touched

## Open questions
Whether to cut further now (a 48-voice cap, cheaper plucked strings) or move on to the Phase 2 planning, with
those cuts held in reserve.
