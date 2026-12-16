# Brief: Music Director Lite for the RG280V

*Phase 3, agreed by the panel (03-panel.md). Two pages at most. "Lite" is a working name; Terry may rename it.*

## The spirit, in one sentence

**Press a button and a band plays with you; keep the bits you like; walk away with a WAV.**

## The core loop

1. **Play.** The face buttons play the key's chords, so you can't hit a wrong one. Hold the D-pad to turn a chord
   minor, 7th, sus and so on. A small band (drums, bass, and a part that follows your chords) joins on your first
   chord and follows you.
2. **Record.** L1 starts a take after a one-bar count-in you can hear. The border turns red and a bar counter runs.
   L1 again stops it at once, and the take is trimmed to whole bars. It loops back to you: **Start keeps it** as the
   next part of your song, **L1 records it again**. The face buttons are only ever chords.
3. **Arrange.** The Song screen lists your parts in order. Start plays the song. Move a part, repeat it or delete it.
4. **Export.** The Export screen makes a WAV of the whole song with one press. It shows how long it will take and a
   progress bar, then the full path, for example "Saved to SD card: Music/lite-001.wav". Y plays it back.

## What's kept, cut or hidden

| Kept (from Build 6.5, through md-core) | Cut or hidden |
| --- | --- |
| md-core and its RG280V sound set-up (32 kHz, fixed voices, no allocations while playing) | The 4×4 pads, Catches shelf, Fit, Move |
| The Chords layout Terry loved: Y X A B = I ii iii IV, R1 held = V vi vii° I-high, D-pad = chord changes | Compose step entry, Edit notes, quantise ranges |
| The band following your chords; drum machine styles and kits | Part sound knobs, band effect knobs, style blending |
| A short list of chord sounds (synth and sampled) | Media player, button test, most Settings |
| Auto mix and the master stage, applied for you on export | The Master screen (one "Loudness" choice instead) |
| The phone's backup file format | The Songs list (New song and Open in the Help menu) |

The full app stays as it is. A Lite song opens in the full app for deeper work.

## The screens: four tabs and a Help overlay

| Screen | What's on it |
| --- | --- |
| **Play** (home) | The current chord, big; Y X A B drawn as a diamond with each chord's name; the D-pad ring with its chord changes; bar counter; record state |
| **Sound** | Six rows: Style, Key, Tempo, Chord sound, Drums, Band (off, light, full) |
| **Song** | The parts in order (Part 1, 4 bars…), repeat counts, the playhead |
| **Export** | "Make WAV", time estimate, progress, full path, Listen |
| **Help** (Select, over any screen) | The button picture for the screen you're on; Save, New song, Open, Sleep, Quit |

A strip across the top shows **Play · Sound · Song · Export** with the current one lit. A hint bar along the bottom
always says what each button does here.

## One button map, everywhere

| Button | On every screen | On Play |
| --- | --- | --- |
| **L2 / R2** | Previous / next tab | Same |
| **Start** | Play / stop; after a take, **keep it** | Same |
| **Select** | Help and menu | Same |
| **L1** | Record / stop; after a take, **again** | Same |
| **D-pad** | Up/down moves, left/right changes | Held: changes the chord (minor, 7th, sus…) |
| **A** | Yes / do it | Chord iii |
| **B** | Back / no / cancel | Chord IV |
| **X** | Delete (asks: X again to be sure) | Chord ii |
| **Y** | Listen | Chord I |
| **R1** | Not used | Held: the upper four chords (V vi vii° I-high) |

**The one rule to learn: on Play, the face buttons are your instrument.** Everywhere else A is yes and B is back.

## The first run, step by step (planned for 8 minutes, leaving 2 for mistakes)

1. **Open.** A soft chord plays. The Play screen shows the button picture: "Press Y, X, A or B." *(0:00)*
2. **Chords.** A chord sounds at once and the band joins on the next beat. Card: "Hold the D-pad while you press: the
   chord changes (minor, 7th…)". Then: "Hold R1 for four more chords." *(0:30–2:00)*
3. **Record.** Card: "Press L1, wait for four clicks, play some chords, press L1 again." It loops: "Start keeps it,
   L1 tries again." *(2:00–4:00)*
4. **A second part.** Card: "Record another part. R2 goes to the next tab." The Sound card: "Left/right change
   it, Start to hear." *(4:00–6:00)*
5. **Song.** Card: "Start plays your song. R2 when you're happy." *(6:00–7:00)*
6. **Export.** "A makes the WAV" → progress → "Saved to SD card: Music/lite-001.wav. Y to listen." *(7:00–8:00)*

Each card stays until its step is done; Help shows them again. Nothing needs the manual.

## What "export" means

- **A WAV on the SD card**, in the Music folder the full app already uses: 16-bit stereo at the app's 32 kHz, rendered
  **offline** (the chip takes as long as it needs and never glitches). Free space is checked first. Progress is redrawn
  once a second, and B cancels.
- **The song is autosaved after every kept take**, in the phone's backup format, written to a temporary file and
  then renamed so a power cut can't spoil it. **So yes, the phone app opens it**, and so does the full handheld app.
  It costs little because md-core already reads and writes that format. The WAV comes first.

## How we'll test it

- **Scripted first-run test** (desktop ASan build, driven by MD_PRESS) presses through the six steps. It checks each
  card comes and goes, and ends with a WAV that exists, isn't silent and has the right length. It runs before every
  OPK, with the QEMU pictures compared against the PC's.
- **On the device:** milestone 1 carries a CPU and timing log that Terry sends back (record + band + chords together,
  32 ms vs 64 ms buffer, export time for 16 and 64 bars).
- **A friend checklist:** one page with ten tasks, no help given, times noted, and "where did you get stuck?" at the end.
- Build 6.5 still builds and passes `make test`, `make test-api` and md_song_test.
