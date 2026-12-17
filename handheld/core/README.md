# md-core: the handheld's sound engine

md-core is Music Director's sound engine rewritten in plain C (C99), so it can run on the RG280V without a
browser. It is a line-by-line port of the **Lighter sound** recipes in `js/01-audio.js`, with the light reverb
(`cheapVerb`), the echo, the gated reverb, the drive and cabinet for the guitar, the sidechain duck, the warmth
shelf, the compressor and the limiter. On top of that sits a song player: it reads the web app's backup file and
plays its pads, sections and song the way the app does.

Phase 1 of `handheld/BRIEFING.md`. Nothing here changes the web app.

## Files

| File | What it is |
|---|---|
| `md_core.h` | The public interface: create an engine, change settings, play notes, render audio |
| `md_internal.h` | The engine's inner parts (voices, filters, reverb), shared by the two `.c` files |
| `md_engine.c` | The building blocks: Web Audio-style parameter ramps, oscillators, filters, plucked strings, the mix and effects. Also the level meters for the screens (`md_meters`, `md_player_meters`): each pad's and each band part's loudest level since they were last read, sampled every fourth block so they cost the sound nothing measurable. Build 5.8: Auto mix's ears and hands, `md_lay_loudness` (each band layer's loudness after its level and strip, weighted as the phone's Auto mix hears it) and `md_set_lay_trim` (a ride on each layer after its strip, before its sends). Build 5.9: a note-off for the Chords screen, `md_note_tag` (the next notes carry a number) and `md_release_tag` (those notes fade from their level now and end; ones not started yet never start). Build 6.0: a master stage on the whole mix before the limiter (`MdMaster`, `md_master_default`, `md_set_master`: three-band EQ, glue compressor, loudness, width; skipped when flat) |
| `md_inst.c` | The instruments, drums, pads, bass and guitar chords, each one a port of its JavaScript recipe |
| `md_song.h`, `md_song.c` | The song player: loads a backup, keeps time in 16th notes, plays pads (starting on the loop or bar), turnarounds, sections and the song with its drum arrangement. Also what the handheld's screens use: pad and catch details, moving pads, pad sound settings, stars, play now, stop all pads, a catch played alone, and saving those changes back as a backup the phone loads (`md_song_save`). Recording pads into a section (`md_player_record`, `md_player_record_stop`, or the three steps `md_player_record_take`, `md_song_take_prepare` and `md_song_take_commit` so the sound isn't held up), saved into the backup's song as the web app writes it. Putting a catch on a pad and emptying pads (`md_song_put_on_pad`, `md_song_empty_pad`, `md_player_pad_cleared`), keeping or leaving out a catch's layers (`md_song_set_keep`), the song line (`md_song_line_insert`, `md_song_line_remove`) and undoing a section's last take (`md_song_takes`, `md_song_undo_take`). Build 3.1: a pad's turnaround (`md_song_set_turn`), a section's single bars (`md_song_bar_entries`, `md_song_bar_repeat`, `md_song_bar_delete`, `md_player_section_from`), clearing a section (`md_song_section_clear`), and the ready-made song lines (`md_song_line_pattern`, `md_song_line_clear`). Build 3.2: the grid of single pads in a section's bars (`md_song_cell_rows`, `md_song_cell_grid`, and `md_song_cells_mark`, `_delete`, `_add`, `_swap`, `_turn`, `_undo`). Build 5.4: the band's sounds as one `MdSound` (each part's instrument, the lead voices that take turns, each part's layer strip, the effects): `md_song_sound`, `md_song_set_sound` (kept for the next save, only what changed) and `md_player_sound` (heard now). Build 5.5: the drum machine (`md_player_dm_start`, `_verse`, `_fill`, `_end`, `_stop`, `_options`, `_state`, a port of the web app's `dmDecide`), its bars recorded into sections as the web app writes them (`dm: true` entries), and the song's drum style and kit (`md_song_drums`, `md_song_set_drums`). Build 5.6: a catch's notes to edit (`md_song_catch_notes`, as `MdNote`s with its `MdCatchShape`), heard as a pad plays them (`md_song_notes_scratch`, `md_player_listen_pad`, `md_song_note_json` for one note), and written over a pad as a new catch with the original kept (`md_song_pad_overwrite`; `fitFrom`, `fitOrig` and `edited: true`, so Put the original back works). Build 5.8: deleting a catch (`md_song_delete_catch`, `md_song_catch_needed`; since Build 6.1 pads playing it keep it, off the shelf as `c.shelf = false` until no pad plays it) and the band's Auto mix settings (`st.automix`, in `MdBandSet`). Build 5.9: a note at a chosen time (`md_player_play_at`: a strum's strings, an arpeggio's notes) and the player's engine (`md_player_engine`). Build 6.0: the tempo (`md_player_set_bpm`), one layer of a catch on a pad (`md_song_put_layer_on_pad`), a catch or pad put into a section's bars (`md_song_section_put_pad`, `md_song_section_put_catch`), and the song's master settings (`md_song_master`, `md_player_set_master`, saved as `st.master`). All saved as the web app writes them. Build 6.4: the drum machine's own volume (`md_song_drum_vol`, `md_song_set_drum_vol`, saved as `drums.vol`; every hit `drum_step` plays and the drum machine's recorded bars), and `md_player_band_catch` with no pad puts the catch in Catches only. Build 6.5: `md_song_drums_on`, `md_song_set_drums_on` (the drum arrangement under the song, `drums.on`; off at once, on from the next play). Lite FX.1: a catch's notes rewritten in place (`md_song_set_catch_notes`: the same catch, id, name, sounds and effects, its layers, kept layers and loop saved as the web app has them), so Compose's notes are kept with the song |
| `md_band.h`, `md_band.c` | The band (Phase 3): a port of the web app's composer (`js/02-composer.js`), its band brain (`js/03-brain.js`) and the catch (`js/05-capture.js`). It plays each step through the engine with the song's key, scale, chords, lead list, instruments and mix; it keeps the last notes it played so the last bars can be caught as a catch the phone loads. The song player runs it (`md_player_band`, `md_player_band_get`, `md_player_band_levels`, `md_player_band_catch`; `md_band_info` gives the chord now and the next one); the engine adds the band's layer strips (`md_set_layer_fx`) and a note's pan (`md_note_pan`). Build 6.0, the handheld's own (not in the web app): each melody note has a weight, and with the brain on, Feel sets how often the lead adds a grace note, turn, triplet or passing note, the bass an approach note, the hats a triplet and the snare a flam (`flourish`, `rec_at` keeps them in a catch on the nearest sixteenth). Build 6.3, also the handheld's own (`MdBandSet` style, blend, follow, surprise, memory; saved as `st.bandStyle`): a style blended into the band's settings (`pl`, what it plays with, is `set` with the style mixed in; `blend_draw` picks the guitar's and bass's patterns every 2 bars), following chords played (`md_band_follow_chord`: from the next beat, a chord a bar, looped once you stop; `md_band_follow_clear`) or the pads' (`md_band_follow_pads`, from `pads_pcs` in the player before each bar; the scale bends to fit a chord, `chord_from`), surprise (`sfac` scales how much motifs change; leaps, rests and a borrowed chord above 40-50%) and memory (a bank of the last 4 leading tunes, called back in the lead's third quarter and as the next rising tune) |
| `md_fx.c` | The handheld's effect slots (milestone FX of Music Director Lite, not in the web app): 30 effects for a chain of up to 4 on each part of a catch, run in the pad's channel strip before its EQ, drive, tone and pan. See "Effect slots" below |
| `md_gm.c` | The phone's sampled instruments (Build 5.1): reads `md-gm.pack` (`md_gm_open`), gets an instrument's or kit's recordings ready (`md_gm_prepare`, or later from the program's own thread: `md_gm_later`, `md_gm_prepare_wanted`), and plays a note as the web app's `gmNote` does. Sounds are numbers: `MD_GM + program`, `MD_GMD + kit` (`md_gm_code`, `md_gm_key`, `md_gm_name`). md-core has no decoder: the program passes one in |
| `md_json.h`, `md_json.c` | A small JSON reader for the backup file, and a writer that gives what `JSON.stringify` would |

The tools that test it are in `handheld/tools/`:

| File | What it does |
|---|---|
| `md_render.c` | Plays a little text score through md-core and writes a WAV file |
| `make_gm_pack.py` | Makes `build/md-gm.pack` from the phone's `sounds/gm` (`make` does it) |
| `gm_decode.c` | The Ogg Vorbis decoder the tools give md-core (stb_vorbis), and where they find the pack |
| `web_harness.html`, `web_render.js` | Play the same score through the web app's own code in headless Chromium |
| `compare.py` | Renders every test case both ways and compares loudness, how the loudness moves, and tone |
| `md_play.c` | Plays a backup's song, one section or some pads through md-core and writes a WAV file |
| `web_song.js` | Plays the same through the whole web app in headless Chromium; also makes a demo backup |
| `song_compare.py` | Plays a backup's song, each section and each pad both ways and compares them |
| `md_fx_test.c` | Checks every effect (silence in, silence out; a known input, the output it should give) and the effects in a song: saved, loaded, carried onto a pad, heard dry where they aren't reserved, the slot limit (`make test-fx`) |
| `md_song_test.c` | Checks the calls the handheld's screens use, and saving (`make test-api`) |
| `save_check.js` | Lists what a backup saved on the handheld changed, next to the one it came from |
| `phone_load_check.js` | Loads a backup into the phone app through its own restore button, in headless Chromium |
| `cell_run.c`, `cell_check.js` | Do a list of grid edits (`cell_ops_demo.json`) with md-core and in the phone app, and check both made the same song |
| `fit_run.c`, `fit_check.js` | Do a list of Fit steps (`fit_ops_demo.json`) with md-core and in the phone app, and check both made the same catches and pads |

## Building and testing

From `handheld/`:

```
make            # builds build/md_render for this computer
make test       # renders all the test cases with both engines and compares them (needs numpy, Node, Playwright)
make test-song  # plays a backup both ways and compares (BACKUP=file.json; default: a demo backup it makes)
make test-api   # checks the song calls the handheld uses, and that saving changes only what it should
make test-fx    # checks every effect slot, and effects saved, loaded and played in a song
make rg280v CROSS=<toolchain prefix>   # md_render and md_play for the RG280V, to time them there
```

`build/md_render -speed score.txt out.wav` reports how many times faster than real time it renders.

Playing a backup (the file the web app's Backup button saves):

```
build/md_play backup.json song.wav                  # the song
build/md_play backup.json a.wav -what section:A     # one section
build/md_play backup.json p.wav -pads 0,3 -bars 8   # pads 1 and 4 (counted from 0), for 8 bars
build/md_play backup.json x.wav -info               # what's in it
build/md_play backup.json b.wav -what band -energy 0.7 -seconds 60   # the band (Build 5)
```

For the band: `-energy X` (0 to 1), `-brain 0` (play steadily at that energy), `-log` (each bar's chord, section,
energy, parts and instruments, then how many notes each part played), `-catch N c.json` (catch the last N bars at
the end and save the backup with the catch in it to `c.json`). `node tools/web_song.js render backup.json out.wav
--what band --energy X` plays the phone's band the same way, in steady mode.

Other options: `-human X` (timing feel, 0 to 1; the backup's own by default), `-seed N`, `-voices N` (default 64, as
the app), `-seconds N`, `-speed`, `-gm pack` (the sampled instruments: `$MD_GM` or `build/md-gm.pack` if not given;
`-gm none` plays their synth stand-ins). `node tools/web_song.js render backup.json out.wav` takes the same choices
(`--what`, `--pads`, `--bars`, `--human`, `--seed`) and plays it through the web app.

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

## The handheld's own sound (Build 5.5)

`md_create` starts with the web app's sound, which `make test` compares against. The handheld app then calls
`md_set_output(e, 1, speaker)`, which changes three things, none of them checked against the web app:

- **The reverb** is a feedback delay network (`room_init`, `room_block`): a pre-delay and four allpass diffusers, then
  eight loops (31.7 to 71.3 ms, a short set for the gated reverb) mixed through an 8-point Hadamard matrix, each with
  a one-pole lowpass in its loop and its own decay for the set time (1.9 s, gated 0.38 s); two loops drift by up to
  six samples at 0.31 Hz. Left and right come from different loops. Its output level matches the web reverb's energy
  to within 1 dB. It works a block at a time and costs less than the web reverb did.
- **Recordings** (`smp_block`) are read with 4-point Hermite interpolation (`MdVoice.smp_hq`, set when the voice starts).
- **`md_output`**, the last stage, takes the rendered float stereo (plus anything mixed in after `md_render`) to 16
  bits: for the speaker, a mono sum, a 4th-order Butterworth high-pass at 170 Hz and a levelling compressor (-22 dB,
  3:1, then x1.5); then a soft ceiling (untouched below 0.82, bending towards full scale, never reaching it) and TPDF
  dither. With `handheld` 0 it is the plain clip-and-truncate the app used before.

`md_render` and `md_play` take `MD_OUTPUT=handheld` or `MD_OUTPUT=speaker` to render the handheld's sound.

## How close is it?

`make test` checks 75 cases: all 12 lead instruments, strums, all 6 pads, all 5 basses, power chords, every drum
in all 5 kits, the reverb, the gated reverb, the echo, four bars of a full band, and 20 of the phone's sampled
instruments and kits (Build 5.1). All 75 match the web version to within 1.5 dB of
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

### The sampled instruments (Build 5.1)

The phone's "Real instruments" and "Real drum kits" are GeneralUser GS recordings in `sounds/gm`.
`tools/make_gm_pack.py` puts them in one file, `md-gm.pack` (8 MB): the recordings as they are (Ogg Vorbis, or plain
16-bit), each instrument's zones (which recording for which notes and velocities, its tuning, loop, volume
envelope, filter and its envelope, reverb send, choke group) and the presets. md-core plays a note the way
`gmNote` and `gmVoice` in `js/26-samples.js` do, with the same trims (`GM_TRIM`) and hooks (melody, pad, bass,
the guitar's power chords, every drum). The 20 cases in `compare.py` match within a few tenths of a dB.

Details that had to match:

- **The browser resamples each Vorbis recording** to the decoding context's rate (48 kHz) with a band-limited
  resampler (`decodeAudioData`). Reading a 22 kHz recording straight, with straight lines between samples, adds
  mirror images up to 9 to 14 dB too loud in the top octave of a kit. md-core resamples the same way as it gets
  them ready. A program with a slower sound says so (`md_gm_rate`; the app: 32 kHz), so nothing above its top folds
  back down.
- **Each band layer ends in the phone mixer's 10 Hz low cut** (`mixAttach` in `22-mix.js`: the first thing in each
  layer's auto mix stage, there even with auto mix off). A distorted layer built up an offset without it.
- **A low-pass at the top of the range passes everything**, as Web Audio does at Nyquist. Just below, a filter
  whose frequency moves block by block rang at the top pitch (a sampled hi-hat's sweeps to 21.9 kHz), so md-core
  passes everything from 98% of Nyquist, which no one can hear the difference of.
- **A released sampled note ends once it is below -80 dB.** The web app keeps it to the end of its release time,
  but a full sampled band then needs 85 voices; the handheld has 64. Now it needs 72 at most, and when the pool is
  full the quietest released note is taken first: with 64 voices the band is within -59 dB of having as many as it
  wants.
- **The band's choices drift apart** from the phone's after a bar or two (with the synth sounds too), so the band
  compares part by part on average: the sampled parts are within about 1.5 dB of the phone's.
- **`web_song.js` turns auto mix off on the phone's side for real.** The app doesn't restore auto mix from the
  save (it starts on), so the band comparisons before Build 5.1 had it on there.

### The song player

`make test-song` plays the song, each section and each pad on its own both ways, six takes each, and compares them
as above (with a little more room for how the loudness moves: 3 dB). The demo backup (`web_song.js demo`) is made by
the web app itself: it catches four band loops with different sounds, puts them on 8 pads (some with their own
sound settings and turnarounds), records four sections with the clock running, and makes a song ABACD with a rock
drum arrangement. All 13 cases match; the whole song is within 0.1 dB, and within about 1 dB second by second.

Terry's own backup (9 December 2026, kept out of the repo: 142 bpm, 24 catches, 16 pads, one 113-bar section, a funk
drum arrangement, his own layer settings and faders) matches too: the 3 minute 18 second song within 0.7 dB (0.3 dB
second by second on average, never more than 2 dB), and all 16 pads. Pads played with plucked strings need 10 to 20
takes to average out their random strings.

What had to match the app, beyond the sounds:

- **Two sound paths.** Pads, sections and the live drum machine play through the pads' own path (`29-padbus.js`):
  their own layer levels (the mixer's defaults), echo, ducks and effect settings, at the Pads volume, then the
  master volume. With Lighter sound on, that path has **no compressor**: it goes straight to the master and
  limiter. The band, and the song's drum arrangement, play through the band's path (see the note to Terry in
  `BRIEFING.md`).
- **Each band layer ends in a channel strip** (`buildLayerStrips`), flat by default but with a StereoPanner at the
  centre. Chromium's panner treats a mono input as one source to place: a layer with only unpanned notes in it
  (a synth lead, the bass, the kick) comes out **3 dB down** on each side. As soon as a panned note (a hat, a pluck, a
  pad) is in the same layer, the layer is stereo and passes through at full level. md-core does the same, block by
  block. The score test now includes these strips (it used to leave them out as "flat").
- **The shared reverb runs in stereo.** The layer strips' reverb sends (at zero) make its input stereo, so a mono
  send arrives on both sides and each of its four panned taps adds the two together: about 6 dB more reverb than a
  mono input would give. md-core uses those gains (no extra work). When a pad's own channel strip sends to it, the
  two sides differ, and md-core runs a second set of reverb loops for the right.
- **A pad's channel strip** (only when its sound settings differ from the default): EQ, drive, tone, volume and pan,
  with its own reverb and echo sends. It must stay in use from when its first note is scheduled, not when it starts.
- **Post-fader sends** (`28-sends.js`): on the band's path, a note's reverb, echo and gated-reverb sends are scaled
  by its layer's fader over the fader's default level (at most 1.5), so a layer turned down takes its reverb with it.
- **Old app quirks kept:** the Pads volume and auto mix aren't restored when the app reloads (they are left out of the
  saved settings), so a backup plays at Pads volume 100%; md-core does the same. Auto mix is off in the tests (it
  rides levels as it listens, which can't be repeated exactly).

Not done yet: auto mix (Terry's phone has it on; the tests turn it off on both sides), the live drum machine (only
the bars recorded into sections), the band layers' own sound settings (`st.layFx`: a song only plays its drums through the band's path, and Terry's backup has no settings for the
drums layer), the pads' echo in stereo (it takes the two sides mixed; the same level, a little narrower), and the
band brain (Phase 3). After a pad stops, its reverb tail fades a little more slowly than the app's (about 8 dB
louder half a second on, some 25 dB below the music).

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
- **Tiny numbers are flushed to zero** on MIPS (each would otherwise trap to the kernel). The engine test checks that
  the chip keeps the setting.


About 300 times real time for one voice, and about 100 times for four bars of a full band (25 voices at once), on a
PC. The RG280V build, run under QEMU, gives the same sound: on the full band, 141 of nearly a million samples differ,
each by the smallest step of 16-bit audio (the two maths libraries round differently).
Real timings on the device come from the Phase 0 benchmark (`md-phase0.log`). The whole demo song (53 s, up to 45
voices, pads with their own channel strips) renders at about 85 times real time on a PC; the RG280V build plays it
the same (under QEMU, a few thousand samples out of 4.7 million differ, by one step of 16-bit audio).

Terry's song is much heavier: about 40 times real time on a PC, against 160 for the four-bar band that took 32% of
the RG280V. On average 42 voices are sounding (25 in the band), and pads with their own sound settings add their
channel strips. About 60% of the time goes on the voices (half of that in their filters), 20% on the pads' strips.
Under QEMU its first 30 seconds take twice the band's time, so on the device it is likely to need more than half the
chip, and its busiest moments more than all of it. The engine test (`../bench/`) times a song from a backup on the
device itself. Its first run with Terry's song: 71% of the chip at 44.1 kHz for the first 30 s, and 118 to 153% in the
busiest parts (1:22 to 2:04, 2:45 to 3:04), so the engine needs to be 2 to 3 times faster there.

**Filters in fixed point** (the first step). A biquad is a chain of floating-point operations, each waiting about 7
cycles for the one before on the RG280V: 79 cycles a sample, against 31 for the same filter in whole numbers. So
filters now run in fixed point: signals in Q24 (-128 to 128), coefficients in Q28 (-8 to 8; a filter whose
coefficients don't fit, such as a very steep shelf boost, stays in float), 64-bit sums. The bits each shift drops
are added into the next sample, which keeps the rounding noise out of earshot even for low cutoffs. Against double
precision a 30 Hz lowpass is 25 dB *more* accurate than the float version was (-92 dB against -67 dB). The
conversions to and from float are separate passes, four samples at a time so the chip's waits overlap, and filters
in a row (a voice's filters, a strip's EQ and tone, the guitar cabinet) convert once. All the tests still match the
web app as before. On a PC, Terry's song now renders at 42 times real time against 29 with float filters.
`md_fixed_filters(0)` switches back to float for the whole program (`md_play -float`, and B in the engine test) to
compare. **On the device it saved only 3%** (the song's first 30 s: 70.0% of the chip against 71.8%): the conversions
in and out cost about what the filter saves. The PC's profile is no guide to the device's.

**No 64-bit numbers or doubles per sample.** The chip is 32-bit: converting a 64-bit whole number or a double to
or from float is a library call (`__floatdisf`, `__fixdfdi` and so on), and the plucked strings did several every
sample (a double read position, 64-bit counters). They now count in 32 bits, with the read position as whole
samples plus a float fraction; at the usual rate of exactly 1 the sound is the same, bit for bit. Under QEMU the
song's first 30 s took 30% less time. Doubles remain only once per block (note times), where they cost little.
`make opk` in `../bench/` keeps the symbols in `md-bench.full`, and the engine test (version 4 on) writes a
profile from the device itself; `tools/profile_map.py` turns it into time by function and source line.
On the device (test 4) this took the song's first 30 s from 70% of the chip to 48% at 44.1 kHz (35% at 32 kHz); a
plucked note now costs about 340 cycles a sample, was 700.

**Mixing four samples at a time.** The device's profile then showed the plain mixing loops (a voice into its layer,
its envelope, its reverb send) as the largest cost, and the chip test agreed: `o += x * g` took 25 cycles a sample,
each step waiting for the one before, because the compiler can't tell the buffers apart. The kernels at the top of
the mixing code (`mix_in`, `mix_in2`, `ramp_mul` and the rest) load four samples, work them and store them together,
with `restrict` buffers; the hot loops in the voices, strips, layers and reverb use them. The same sums in the same
order, except the envelope ramp, whose four steps run side by side (at most one step of 16-bit sound different).
The plucked strings run a block at a time with their state in local variables. On a PC Terry's song went from 43
to 64 times real time.

**Memory is touched at start-up.** Memory from `calloc` only becomes real on its first write, and each first write
to a page stops the program while the system finds one: mid-song, when a part first uses more voices, that is a
burst in one buffer (test 4's worst live buffer came as the voices first reached 57). `md_create` now writes to
every page of its buffers, putting back what is there.

On the device (test 5) the four-at-a-time mixing barely helped (47.7% against 47.9%; 31.9% at 32 kHz, was 34.8%):
four at a time takes 21 cycles a sample against 26. The waiting is in reading and writing memory, not in the sums,
so the next step is fewer passes over it.

**Fewer passes.** A note's last step used to be four or five passes over its block: the envelope (read and write the
note), then into the left and right buses, then into each send, each reading the note again. `voice_out` does it in
one: the envelope, both buses and up to two sends together, so the note is read once and nothing is written back.
The same sums in the same order, so the sound is the same, bit for bit. (A note with a dry lowpass, a shaper after
its envelope, or all three sends takes the old way; Terry's song has none of the first, and 1% of the second.)
**Plucked strings in a shorter loop.** For nearly all of a plucked note (playing at rate 1, past its first 30 to 40
samples, still sounding: 99.9% of the samples in Terry's song), each sample out makes exactly one new sample of the
string, so a short loop does it with none of the general loop's tests, two samples side by side. Its smoothing is
written as one multiply-add on the last value rather than two steps, so the chip waits one step instead of two; that
changes the rounding only (Terry's song within one step of 16-bit sound of before, -112 dB).
On the device (test 6) these saved about 5% (45.1% at 44.1 kHz, 30.1% at 32 kHz). The chip test then showed why:
storing costs under 2 cycles a sample, but the float unit takes about 4.5 cycles for every operation. So what sets
the speed is the number of float operations per sample, and the next savings must leave some out. At 32 kHz with a
2048-frame buffer the whole of Terry's song now plays live with no gaps, at most 73% of the chip over 5 seconds.

## Rules the engine keeps

- No memory is allocated after `md_create`. The voices, string buffers and delay lines are all made up front.
- One thread. The program calls `md_render` from its audio callback; inside, it works 32 samples at a time.
- A fixed pool of voices. When it runs out, the voice closest to finishing is stolen. The demo song needs up to 45 at
  once; Terry's song up to 101 (most of them fading tails). With 64 his song sounds the same as with no limit (0.1 dB
  in the tone), with 48 nearly (0.6 dB), with 32 the difference shows (1 dB quieter, 2.5 dB in the tone). Plan on 64.

## Effect slots (milestone FX of Music Director Lite)

Not in the web app, and nothing changes until a program calls `md_fx_reserve(e)` (about 17 MB: each slot's delay line,
one second a side, and three shared reverbs). Lite calls it, and so does the full app from Build 6.6 (with the live
limit); the phone plays a song with effects without them.

- **Where they live.** Each part (lane) of a catch can have an `MdFxChain`: up to 4 `MdFxSlot`s (a type and three
  settings, 0..1, the first the main one) and the part's own level. md_song keeps it as the catch's `hhFx` field
  (`{ "bass": { "level": 1, "fx": [["chorus", 0.5, 0.35, 0.5], ...] } }`), which the phone ignores and keeps. A pad's
  catch is a copy, so a catch put on a pad takes its chain along (and then has its own). The song's sections play the
  chain of the catch they came from, as it is now, while that catch exists (their own copy if it was deleted).
  `md_song_catch_fx` and `md_song_set_catch_fx` read and change it. With `MD_SCRATCH` for the catch (Build 6.6) they
  read and change the composition being listened to (`md_song_scratch`): heard, never saved, and gone when it's made again.
- **How they play.** A part with a chain plays through a channel strip (the pad's own, or one of its own when it has no
  pad settings, at the level the pads' path would give it), with `md_note_chain` naming the chain for its notes. The
  strip runs the slots in stereo, in order, then its EQ, drive, tone, the level, the pan and its sends. A strip with an
  echo or reverb keeps running 4 s after its last note, so tails ring out.
- **The effects** (`md_fx_name`, `md_fx_param_name`, `md_fx_param_text`, three starting points each from
  `md_fx_preset`: Subtle, Classic, Wild). Tone: filter (low, band, high-pass, with resonance), auto-wah, EQ (a
  sweepable middle and a tilt). Drive: overdrive, distortion, fuzz (one effect, three characters), bitcrusher.
  Modulation: chorus, flanger, phaser (4 stages), tremolo, auto-pan, vibrato (these three lock to the tempo or run
  free), ring mod, rotary speaker. Time and space: echo, ping-pong echo, tape echo (times in notes of the tempo), room,
  hall and plate reverbs (three shared reverbs, the handheld's own diffused one in three sizes: the slots send to
  them), spring reverb (its own), widener (keeps the mono sum). Dynamics: compressor, gate, limiter (ceiling 0.89),
  sidechain pump (follows any kick, or the beat). Performance: stutter, tape stop, reverse swell (on the bar and beat).
  Notes: pitch shift (semitones, octaves, fine) and harmoniser (3rds, 5ths, 6ths, octaves in the song's key and scale):
  the song player moves and adds the notes, so they cost no sound processing; Fine retunes the note itself
  (`md_note_tune`).
- **Tempo.** The song player tells the effects where each bar starts (`md_fx_clock`), so tremolo, echo times, stutter,
  tape stop and reverse swell follow the music.
- **Safety.** Nothing is allocated or cleared while the sound runs: a slot that starts afresh only forgets what it had
  written. `md_fx_limit(e, n)`: at most n slots work at once, the rest pass the sound through (counted in
  `MdStats.fx_skipped`; `fx_live` is how many worked). `md_fx_cost` gives each slot's share of the sound's time on the
  RG280V, measured under QEMU `-cpu XBurstR2` (`md_fx_test -time backup.json n`: about 2% to 7% a slot, the reverbs
  dearest); the busiest second of the demo song goes from 55% to 75% with `MD_FX_LIVE_LIMIT` (6) slots working. To be
  confirmed on the device.
- **Tested** by `make test-fx` (`tools/md_fx_test.c`): every effect at its three starting points gives silence for
  silence, and each gives the output it should for a known input (for example the echo's click exactly a beat later at
  its Amount, the limiter never above its ceiling, the widener's mono sum unchanged to 1e-5, the reverse swell's click
  mirrored to the sample); then in a song, the pitch shifter an octave up, the harmoniser's added notes, the chain saved,
  loaded and carried onto a pad, and a save with effects playing sample for sample as without them where they aren't
  reserved.
