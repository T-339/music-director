# MD Engine Test: md-core on the RG280V

Phase 0 timed simple test voices. This app times **md-core**, the real sound engine (`handheld/core/`), on the
device, then plays four bars of a full band through it so you can hear it from the handheld. The notes are the
same as the `band-demo` test in `tools/compare.py`, which matches the web app.

## Running it

1. Connect the RG280V to the PC with the USB-C data cable. Open it in File Explorer, open **Apps**, and copy
   `md-bench.opk` into it.
2. Unplug, find **MD Engine Test** in the menu and start it.
3. For about half a minute it times the engine. The screen shows a progress bar and **there is no sound yet**:
   leave it alone.
4. Then the band plays, round and round, with the load meter and a summary of the timing on screen.

   | Button | Does |
   |---|---|
   | A | start the band again from the top |
   | Start | switch between 44.1 kHz and 32 kHz |
   | L1 / R1 | smaller or bigger sound buffer (512, 1024, 2048) |
   | R2 | reset the peak and the gap count |
   | Select | quit |

5. Let it play for a minute or so. If it crackles, try R1 for a bigger buffer, and Start for 32 kHz. Then quit with
   Select.
6. Plug the cable back in, open **Home**, copy `md-bench.log` to the PC, and send it to Claude.

Nothing on the cards is changed: the app writes its log in your home folder and a small test file on the second
card, which it deletes straight away.

## What it measures

All times are microseconds of CPU per sample of sound. At 44.1 kHz a sample lasts 22.7 µs, so half the chip is
11.3 µs per sample (half, to leave room for the brief load spikes Phase 0 found).

- **The chip itself** (about 2 seconds): how many clock cycles a floating-point add, a multiply-add, a
  whole-number add, a filter (floating point and fixed point), `powf`, `sinf`, `expf` and a divide take.
- **Silence:** what the engine costs with nothing playing.
- **8 notes at once** of each of the 12 lead instruments, 6 pads, 5 basses and 5 drum kits, with the reverb and
  echo off (the drums are their loud first 0.15 s). From each: what one note costs, and how many such notes at
  once fit in half the chip.
- **The band** (4 bars at 118 bpm, about 25 voices at the busiest moment), at 44.1 kHz and 32 kHz: the average
  load and the worst single buffer. Also without the reverb, echo and gated reverb, which gives what the effects
  cost while music plays.
- **Live:** the load, the peak and the gaps (crackles) while the band plays through the speaker. The screen is
  redrawn 10 times a second, to leave the chip for the sound.

## Results so far

First run (2026-12-09): md-core was too heavy. The band took 64% of the chip at 44.1 kHz and crackled; the effects
alone took 19% with nothing playing. The chip averages roughly 12 to 15 clock cycles per floating-point operation
in this kind of code. md-core was then reworked (see `../core/README.md`, Speed); the second run measures that.

## Building

From `handheld/bench/`, with the same toolchain settings as Phase 0 (see `../phase0/Makefile`):

```
make desktop
make opk CROSS=<toolchain prefix> SDL_INCLUDE=<SDL 2.0.16 include> SDL_LIBDIR=<firmware usr/lib>
```

`MD_TEST_SECONDS=n` makes it quit by itself after n seconds of playing (for testing under QEMU with SDL's dummy
video and disk audio).
