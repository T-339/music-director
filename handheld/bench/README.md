# MD Engine Test: md-core on the RG280V

Phase 0 timed simple test voices. This app times **md-core**, the real sound engine (`handheld/core/`), on the
device, then plays four bars of a full band through it so you can hear it from the handheld. The notes are the
same as the `band-demo` test in `tools/compare.py`, which matches the web app.

## Running it

**To time one of your own songs as well** (optional): in the web app, press Backup, and copy the backup file (it
ends in `.json`) into the handheld's **Home** folder over the cable, beside where `md-bench.log` appears. The test
uses the newest backup there that loads, and plays its song instead of the band (see below). With no backup it
works as before.

1. Connect the RG280V to the PC with the USB-C data cable. Open it in File Explorer, open **Apps**, and copy
   `md-bench.opk` into it.
2. Unplug, find **MD Engine Test** in the menu and start it.
3. For about half a minute it times the engine. The screen shows a progress bar and **there is no sound yet**:
   leave it alone.
4. Then the band plays, round and round, with the load meter and a summary of the timing on screen.

   | Button | Does |
   |---|---|
   | A | start the band (or the song) again from the top |
   | B | the filters in fixed point (the engine's default) or floating point, to hear and time both |
   | Y | switch between your song and the band (with a backup) |
   | X | the song's voices: 64, 48 or 32 |
   | Start | switch between 44.1 kHz and 32 kHz |
   | L1 / R1 | smaller or bigger sound buffer (512, 1024, 2048) |
   | L2 | ask for real-time priority for the sound (the system refuses it to apps, test 3 found; the log says so) |
   | R2 | reset the peak and the gap count |
   | Select | quit |

   With a backup, the timing takes a little longer (it also times the first 30 seconds of your song twice),
   and then your song plays from the top, starting again 3 seconds after it ends. From version 6 it starts at
   32 kHz with a 2048-frame buffer (64 ms), the plan now.
5. Let it play for a minute or so (with a song, let it play right through once: the log notes the load every
   5 seconds, so it shows which parts are heaviest). If it crackles, try X for fewer voices. Then quit with
   Select.
6. Plug the cable back in, open **Home**, copy `md-bench.log` and `md-bench-profile.txt` to the PC, and send both to
   Claude.

Nothing on the cards is changed: the app writes its log in your home folder and a small test file on the second
card, which it deletes straight away.

## What it measures

All times are microseconds of CPU per sample of sound. At 44.1 kHz a sample lasts 22.7 µs, so half the chip is
11.3 µs per sample (half, to leave room for the brief load spikes Phase 0 found).

- **The chip itself** (about 2 seconds): how many clock cycles a floating-point add, a multiply-add, a
  whole-number add, a filter (floating point and fixed point), `powf`, `sinf`, `expf` and a divide take; from
  version 4 also converting float to fixed point and back, mixing one block into another, and a read that misses the
  cache; from version 6 storing and reading memory on their own. Also a
  multiply on a tiny number (a denormal) with the chip's flush-to-zero bit off and on, and whether the bit stays on
  when set: if it doesn't, each tiny number traps to the kernel, one suspect for the load spikes.
- **Silence:** what the engine costs with nothing playing.
- **8 notes at once** of each of the 12 lead instruments, 6 pads, 5 basses and 5 drum kits, with the reverb and
  echo off (the drums are their loud first 0.15 s). From each: what one note costs, and how many such notes at
  once fit in half the chip.
- **The band** (4 bars at 118 bpm, about 25 voices at the busiest moment), at 44.1 kHz and 32 kHz: the average
  load and the worst single buffer. Also without the reverb, echo and gated reverb, which gives what the effects
  cost while music plays.
- **Your song** (with a backup), 64 voices: the first 30 seconds at 44.1 kHz and at 32 kHz. Each gives the average
  load and the worst buffer of 1024 frames, split into planning the notes (setting up voices) and making the sound;
  the 44.1 kHz run also lists its six worst buffers, with when in the song they came and how many voices sounded
  (from version 6 also how much of each was this program's own time: the rest was taken by something else).
- **Where the time goes** (version 4 on): during the 44.1 kHz run a sampling profiler notes where the program is
  about every millisecond, into `md-bench-profile.txt`. `python3 tools/profile_map.py md-bench-profile.txt
  bench/md-bench.full` (from `handheld/`) turns that into a list of the engine's functions and source lines by share
  of the time. `md-bench.full` is the same build with its symbols kept, made by `make opk`; keep it with the OPK. The
build is reproducible: the same commit and toolchain give the identical binary, so it can be rebuilt to read an old
profile.
- **Live:** the load, the peak and the gaps (crackles) while the band plays through the speaker. With a song, every
  5 seconds: where it is in the song, the load over those 5 seconds, the worst buffer (from version 6 with how much of
  it was the sound thread's own time) and the voices sounding, with
  which filters and priority. Once, at the start: the sound thread's priority and whether its flush bit is on. The
  screen is redrawn 10 times a second, to leave the chip for the sound.

## Results so far

First run (2026-12-09): md-core was too heavy. The band took 64% of the chip at 44.1 kHz and crackled; the effects
alone took 19% with nothing playing. The chip averages roughly 12 to 15 clock cycles per floating-point operation
in this kind of code. md-core was then reworked (see `../core/README.md`, Speed).

Second run (2026-12-09), after the rework:

- **The band: 32% of the chip at 44.1 kHz** (was 64%), 24% at 32 kHz. Without the reverb, echo and gated reverb,
  27%: the effects cost about 5% while music plays (they cost 19% before, with nothing playing). Silence costs 2%.
- **One note: 330 to 870 cycles a sample** (was 630 to 1600). The cheapest are the square and synth leads, saw and
  strings pads, and the pulse and sub basses (about 330 to 440); the dearest are the upright bass, twang, industrial
  drums, choir pad and pluck (680 to 870): plucked strings and two-voice notes. 12 to 31 notes fit in half the chip
  beside the effects.
- **Live:** with a 512-frame buffer (11.6 ms) it still crackled now and then (25 gaps in about 40 s) although the
  average load was about 30%: single buffers spiked to over 400% (something else on the chip). With **1024 frames
  (23 ms) there were no gaps** (peak 79%), and none at 2048 either. 32 kHz with 1024 frames: no gaps, 28%.
- **The chip:** a floating-point add takes 7 cycles before the next can use it; independent multiply-adds 4.5 cycles
  each; a whole-number add under 2. A float biquad filter costs 79 cycles a sample, the same in fixed point 36
  (2.2 times faster). `powf` 1372 cycles, `sinf` 463, `expf` 417, a divide 45: never per sample.

**Decisions from it:** run at 44.1 kHz with a 1024-frame buffer (23 ms) for now; aim for at most about half the chip
for the sound; a voice pool of about 32 with stealing. If a busy song needs more, the next speed-ups are fixed-point
filters (2.2 times faster on the device) and the plucked strings, and trying a real-time priority for the audio
thread to get back to 512 frames.

Third run (2026-12-09), with Terry's song (142 bpm, up to 101 notes at once; see `../core/README.md`):

- **The song is about four times the band.** Its first 30 s took 71% of the chip at 44.1 kHz (64 voices; 48 voices
  saved almost nothing, 71.0%), 52% at 32 kHz. The cost per sample is the same at either rate.
- **Live, at 44.1 kHz:** 70 to 78% in the lighter parts, but 118 to 153% from 1:22 to 2:04 and 2:45 to 3:04, where it
  can't keep up (363 gaps). At 32 kHz: 50 to 109%, only the busiest stretch (1:49 to 2:02) over, 12 gaps.
- **Worst buffers** of 200 to 350% even where the average was moderate, offline too.
- **The chip:** the same as the second run (float biquad 79 cycles a sample, fixed point 31).

A repeat of the same build (10 December, the old copy was still in Apps) agreed: 71.4% offline at 44.1 kHz. Live at
44.1 kHz, 0:14 to 0:28 ran at 88 to 99% with 64 or 48 voices. The whole song at 32 kHz with 48 voices: 49 to 56% in the
lighter parts, 87 to 90% from 1:52 to 2:02 and 2:47 to 3:02, 16 gaps; worst buffers near 200% all through.

So the song needs the engine about 2 to 3 times faster for its busiest parts to sit at half the chip at 44.1 kHz.
The first step is fixed-point filters (the largest single cost), with B to compare them on the device.

Each build now shows its number on screen, in the menu name and on the log's first line (version 3: fixed-point
filters; 4: where the time goes; 5: four samples at a time; 6: fewer passes, and 32 kHz), so an old copy left in Apps is easy to spot.

Fourth run (10 December), test 3 with fixed-point filters:

- **Fixed-point filters saved only 3% on the device** (the song's first 30 s: 70.0% against 71.8%), though 1.4 times
  on a PC. Getting into and out of fixed point costs about what the filter saves (profiled under QEMU, the
  conversions take five times as long as the filters themselves). So the PC's profile is no guide to the device.
- **Tiny numbers (denormals) cost nothing extra** on this chip: 35 cycles with the flush bit off or on, and the bit
  stays on. Not the cause of the spikes.
- **Real-time priority is refused** to apps (not permitted), so that's out.
- **The spikes are in making the sound**, not in planning the notes (at most 1.3%).
- **A 2048-frame buffer (46 ms at 44.1 kHz, 64 ms at 32 kHz) rides over them:** the whole song at 32 kHz, 48 voices,
  2048 frames played with **no gaps**, at 50 to 57% in the lighter parts and 88 to 90% in the busiest (1:53 to
  2:03, 2:48 to 3:03). With 32 voices and 1024 frames the load was lower (48 to 69%) but the spikes made 16 gaps.

Then, profiling under QEMU found the plucked strings converting 64-bit numbers and doubles every sample: library
calls on this 32-bit chip. Fixed in version 4 (the same sound, bit for bit; under QEMU the song's first 30 s took
30% less time). Version 4 measures what that does on the device, and profiles the device itself.

Fifth run (10 December), test 4:

- **The plucked strings fix landed:** the song's first 30 s took **48% of the chip at 44.1 kHz** (was 70%) and 35% at
  32 kHz. Plucked notes cost half what they did (pluck 344 cycles a sample, was 697; nylon 334, was 679).
- **Live at 44.1 kHz with a 1024-frame buffer:** 58 to 75% through to 1:20 (it was over 90% at 0:15 to 0:28), but
  still a few gaps from spikes of about 250%.
- **The chip:** converting float to fixed point and back costs 31 cycles a sample, which is why fixed-point
  filters barely helped; mixing one block into another (`o += x * g`) costs 25 cycles a sample, a read that misses
  the cache 63.
- **The profile** had only 343 samples (setitimer ticks every 40 ms or so there), but clear: the plain mixing loops
  were the largest cost, then the plucked strings (17%), then the filters (15% with their conversions).

So version 5 mixes four samples at a time, runs the plucked strings a block at a time, and touches the engine's
memory at start-up (see `../core/README.md`, Speed). It adds a timing of the four-at-a-time mix and profiles with a
POSIX timer (1 ms).

Sixth run (10 December), test 5:

- **Mixing four at a time barely helped:** the song's first 30 s took 47.7% of the chip at 44.1 kHz (was 47.9%), and
  31.9% at 32 kHz (was 34.8%). The chip mixes four at a time in 21 cycles a sample against 26 one at a time: the
  waiting is in reading and writing memory, not in the sums.
- **Live at 44.1 kHz, 1024 frames:** 53 to 73% up to 1:20, then about 100% from 1:24 to 1:51 (57 to 64 voices), and
  4 gaps from single buffers of 215 to 275%.
- **The profile** (14,331 samples, enough to trust): plucked strings 21%, sending notes to the left and right
  buses 11%, the filters 10% plus 7% getting into and out of fixed point, the other sources 9%, the reverb 8%, the
  sends 5%, the envelope 4%.
- **The worst buffer moves** (6.1 s in test 4, 7.8 s in test 5), so it isn't a particular moment in the song.

So version 6 writes each note into its buses in one pass (envelope, left, right and sends together), and runs the
usual stretch of a plucked note (rate 1, after its first few samples) in a shorter loop, two samples side by side.
It also times storing and reading memory on their own, and, for the worst buffers and live, how much of the time was
the sound thread's own (the rest was taken by something else on the chip). Live now starts at **32 kHz with a
2048-frame buffer**, Terry's choice: step entry doesn't need a quick response.

Seventh run (10 December), test 6:

- **The whole song played live at 32 kHz with a 2048-frame buffer, 64 voices, with no gaps.** Load over each 5
  seconds: 23 to 52% up to 1:20, 68 to 73% in the busiest stretch (1:25 to 2:00, 64 voices), 53 to 66% after.
- **The worst buffers aren't the engine.** Offline, the 240% buffer was only 59% of the program's own time, and the
  124% one 59%: the rest was taken by something else on the chip. Live, the worst buffers reached 144%, but the
  sound itself never took more than 78% of one.
- **Fewer passes saved about 5%:** the song's first 30 s took 45.1% of the chip at 44.1 kHz (was 47.7%), 30.1% at
  32 kHz (was 31.9%).
- **Why so little:** storing a block costs 1.7 cycles a sample and reading one 6.9, so memory is cheap. The limit
  is the float unit, which takes about 4.5 cycles for each operation even when they don't wait on each other. So
  speed now comes from doing fewer float operations, not from moving memory less.
- **The profile:** plucked strings 21%, a note's last step (envelope, buses, sends) 16%, filters 17% with their
  conversions, reverb 9%, the other sources 7%.

## Building

From `handheld/bench/`, with the same toolchain settings as Phase 0 (see `../phase0/Makefile`):

```
make desktop
make opk CROSS=<toolchain prefix> SDL_INCLUDE=<SDL 2.0.16 include> SDL_LIBDIR=<firmware usr/lib>
```

`MD_TEST_SECONDS=n` makes it quit by itself after n seconds of playing (for testing under QEMU with SDL's dummy
video and disk audio).
