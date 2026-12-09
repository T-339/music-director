# md-core: the handheld's sound engine

md-core is Music Director's sound engine rewritten in plain C (C99), so it can run on the RG280V without a
browser. It is a line-by-line port of the **Lighter sound** recipes in `js/01-audio.js`, with the light reverb
(`cheapVerb`), the echo, the gated reverb, the drive and cabinet for the guitar, the sidechain duck, the warmth
shelf, the compressor and the limiter.

Phase 1 of `handheld/BRIEFING.md`. Nothing here changes the web app.

## Files

| File | What it is |
|---|---|
| `md_core.h` | The public interface: create an engine, change settings, play notes, render audio |
| `md_internal.h` | The engine's inner parts (voices, filters, reverb), shared by the two `.c` files |
| `md_engine.c` | The building blocks: Web Audio-style parameter ramps, oscillators, filters, plucked strings, the mix and effects |
| `md_inst.c` | The instruments, drums, pads, bass and guitar chords, each one a port of its JavaScript recipe |

The tools that test it are in `handheld/tools/`:

| File | What it does |
|---|---|
| `md_render.c` | Plays a little text score through md-core and writes a WAV file |
| `web_harness.html`, `web_render.js` | Play the same score through the web app's own code in headless Chromium |
| `compare.py` | Renders every test case both ways and compares loudness, how the loudness moves, and tone |

## Building and testing

From `handheld/`:

```
make            # builds build/md_render for this computer
make test       # renders all the test cases with both engines and compares them (needs numpy, Node, Playwright)
make rg280v CROSS=<toolchain prefix>   # the same renderer for the RG280V, to time it there
```

`build/md_render -speed score.txt out.wav` reports how many times faster than real time it renders.

## Score format

One command per line; `#` starts a comment. Times are in seconds, notes are MIDI numbers, `v` is velocity (0 to 1).

```
length 3                      # seconds to render (default: last note + 3)
seed 7                        # random seed (changes the noise and the plucked strings)
set reverb 0                  # any setting: reverb delay feedback drive sidechain width warmth bpm filter gate,
set mix.lead 0.5              #   mix.<layer>, pad_inst, bass_inst, kit
inst synth lead 0 57 0.6 0.9  # instrument, layer, time, note, length, velocity
pad 0 60 2 0.8                # time, note, length, velocity
bass 0 36 0.4 1
power 0 40 0.5 1 0            # ... and 1 at the end for palm-muted
strum 0 52 0,4,7 1 0.9 nylon acoustic
kick 0 1                      # time, velocity
snare 0 1
hat 0 1 0                     # ... and 1 for an open hat
crash 0 1
tom 0 45 1                    # time, note, velocity
```

## How close is it?

`make test` checks 55 cases: all 12 lead instruments, strums, all 6 pads, all 5 basses, power chords, every drum
in all 5 kits, the reverb, the gated reverb, the echo, and four bars of a full band. All 55 match the web version to within 1.5 dB of
loudness, 2.5 dB of loudness over time and 4 dB in any octave of the tone. Most are within a few tenths of a dB.

Details that had to match Chromium exactly, for anyone porting more:

- **Saw and square waves** are scaled by about 0.848. Chromium scales its band-limited waves so the ripple at each
  jump (the Gibbs overshoot, about 18%) stays inside full scale.
- **Feedback loops** (the echo and the four reverb loops) take one 128-sample block longer to go round than their
  delay time, because Chromium runs a loop one block late. Without this the echo repeats and the reverb drift
  by several dB.
- **The echo time** is a fraction of a sample, read between two samples, as the web's DelayNode does.
- **Notes start on the first sample at or after their time**, as in Web Audio. Rounding to the nearest sample
  could start a voice one sample before its own volume settings, at full volume: a click.
- **Noise and plucked strings read between samples** when a note starts between two samples, as Chromium does for
  buffers. This softens the top of each hi-hat by up to about 4 dB, depending on exactly when it starts.
- **The plucked strings** start from random noise. Like the web app, md-core keeps one string per note (the same
  note sounds the same each time); the seed picks which. The test averages six seeds on each side.
- **Settings in the test** are applied at once. The app fades them in over about 0.1 s, so the harness snaps them,
  or a reverb starting at full leaks into the first notes.
- **Ramps with no start point** (the tom's pitch drop) begin at the note, as in the app, because the app schedules
  each note just before it plays.

## Speed

The RG280V's chip is slow at floating-point maths: about 12 to 15 clock cycles per operation in this kind of code
(Phase 0 and the first engine test). The first version took 64% of the chip for four bars of a full band. So:

- **Each stage works through a block** (64 samples) in its own loop with its values in local variables. One sample
  at a time, writing into float buffers, made the compiler reload every filter setting and state after each write.
- **Settings are worked out once per 64 samples** (Web Audio itself does many once per 128).
- **Filter set-up uses the sine table**, in single precision, and remembers its `pow` results. Double-precision
  `sin`, `cos` and `pow` cost thousands of cycles each, and a sweeping filter is set up every block.
- **The compressor and limiter look up their gain** in a table instead of calling `log10` and `pow` every sample.
- **Nothing runs that has nothing to do:** reverbs and the echo stop once they fall below -100 dB with no input,
  only layers with sound in them are mixed, and the tone shelf is skipped when it's flat (the default).
- **Tiny numbers are flushed to zero** on MIPS (each would otherwise trap to the kernel).


About 300 times real time for one voice, and about 100 times for four bars of a full band (25 voices at once), on a
PC. The RG280V build, run under QEMU, gives the same sound: on the full band, 141 of nearly a million samples differ,
each by the smallest step of 16-bit audio (the two maths libraries round differently).
Real timings on the device come from the Phase 0 benchmark (`md-phase0.log`).

## Rules the engine keeps

- No memory is allocated after `md_create`. The voices, string buffers and delay lines are all made up front.
- One thread. The program calls `md_render` from its audio callback; inside, it works 32 samples at a time.
- A fixed pool of voices. When it runs out, the voice closest to finishing is stolen.
