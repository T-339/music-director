# Brief: Music Director Lite for the RG280V

*Phase 3, agreed by the panel (03-panel.md) and revised with Terry's answer of 17 December: "i still like the process
of capturing band moments, isolating and editing parts then composing a song on pads in real time. the chords screen
is a nice addition but the composition screen is essential." Two pages at most. "Lite" is a working name.*

## The spirit, in one sentence

**Catch the band's best moments, shape them, and play them into a song on the pads, then walk away with a WAV.**

## The core loop

1. **Catch.** The band plays and makes music up as it goes. You steer it (energy, style, each part's level). When you
   hear something you like, **L1 catches the last 4 bars**. Chords is a second source: play the key's chords
   yourself, and L1 records a take.
2. **Shape.** Compose opens the catch as its parts (drums, bass, guitar, pad, lead…). **Y hears one part alone**, **X
   leaves a part out**, and **A edits a part's notes** with the face buttons, as today's Compose does.
3. **Pads.** **A on an empty pad puts the catch there, with just the parts you kept.** Keep only the bass and you have
   a bass pad; the same catch with only the drums makes a drum pad.
4. **Play the song in.** On Pads, **L1 records**: start and stop pads in real time, and each take becomes the next
   part of the song. L1 again stops it.
5. **Export.** The Song screen plays the whole song. Its last row, **Make WAV**, writes it to the SD card with one
   press: an estimate, a progress bar, then "Saved to SD card: Music/lite-001.wav".

## What's kept, cut or hidden

| Kept (from Build 6.5, through md-core) | Cut or hidden |
| --- | --- |
| md-core and its RG280V sound set-up | Fit, Move pads, ready-made song lines |
| The band: a column per part, energy, style, tempo, key | Part sound knobs, band effect knobs, style blending |
| Catching bars; a catch's parts kept or left out | The separate Catches screen (catches live in Compose) |
| **Compose**: notes on the face buttons, held notes, delete, undo, copy and paste, quantise | ~~Edit pad knobs (one volume per pad stays)~~ *Back in, 17 December: a full effects chain per part, shared by Compose and Pads, planned as its own milestone FX in 09-effects.md (not part of M3-M5)* |
| The 4×4 pads, started on the bar or at once | Section's bars and the grid editor |
| Recording pads into song sections | The Master screen (applied for you on export: one "Loudness" choice) |
| Chords (the Build 6.4 layout) as an extra | Media player *(planned for after Terry's approval: 07-media-player.md, not part of M3-M5)*, Drums screen (style and kit sit on Band), most Settings |
| A small, curated set of top-rated instruments (06-look-motion-sound.md) | The full 128-instrument General MIDI list |
| The phone's backup file format | The Songs list (New song and Open in the Help menu) |

The full app stays as it is. A Lite song opens in the full app for deeper work.

## The screens: five tabs and a Help overlay

**Chords · Band · Compose · Pads · Song**, shown as a strip across the top, with the one you're on lit. Lite opens on
**Band**. A hint bar along the bottom always says what each button does here.

| Screen | What's on it |
| --- | --- |
| **Band** (home) | A column per part plus Energy, Style, Tempo, Key and Drums, all worked the same way: Left/Right picks a column, Up/Down changes it |
| **Compose** | The catch's name at the top (Left/Right on it changes catch, newest first); its parts as rows; the picked part's notes. A goes into the notes, B comes back out |
| **Pads** | The 4×4 pads with their names, and which are playing; REC and the bar count while recording |
| **Song** | The song's parts in order with the playhead; Make WAV as the last row |
| **Chords** | The Build 6.4 screen: the four chords on the face buttons with their names, and the D-pad's chord changes |
| **Help** (Select, over any screen) | The button picture for this screen; this screen's settings (Compose's part, length and sound; Chords' key, scale and sound); Save, New song, Open, Sleep, Quit |

## One button map, everywhere

| Button | On every screen |
| --- | --- |
| **L2 / R2** | Previous / next tab |
| **Start** | Play / stop: the band, the catch, the pads (stop all), the song. After a Chords take: keep it |
| **Select** | Help and this screen's settings |
| **L1** | **Catch or record**: the band's last 4 bars, a Chords take, the pads into the song |
| **D-pad** | Up/down moves, left/right changes (on Chords, held: changes the chord) |
| **A** | Do it: choose, start a pad, edit |
| **B** | Back / no / cancel |
| **X** | Take away: leave a part out, clear a pad (asks first) |
| **Y** | Listen: a part alone, a pad straight away, a catch |
| **R1** | Held: the second layer, drawn on screen while held (Chords' upper four chords; in notes, delete a note and undo) |

**The one rule to learn: on Chords, and inside a part's notes, the face buttons are your instrument.** Everywhere else
A is do it and B is back.

## The first run, step by step (planned for 9 minutes)

1. **Open.** The band plays softly. Card: "This is your band. Left/right picks, up/down changes. Try Energy." *(0:00–1:30)*
2. **Catch.** Card: "Like what you hear? L1 catches the last 4 bars." Then "Caught! R2 to shape it." *(1:30–2:30)*
3. **Shape.** Compose. Card: "Y hears one part alone. X leaves a part out." *(2:30–4:00)*
4. **Pads.** R2. Card: "A on an empty pad puts your catch there." Then: "L2 back, keep just the drums, and put that
   on a pad too." A second pad. *(4:00–6:00)*
5. **Play it in.** Card: "L1 records. Start and stop pads with A. L1 again stops." *(6:00–7:30)*
6. **Song and WAV.** R2. Card: "Start plays your song. Down to Make WAV, then A." The WAV is saved and Y plays it.
   *(7:30–9:00)*

Each card stays until its step is done; Help shows them again. Chords and note editing get their own cards the first
time you go there. Nothing needs the manual.

## What "export" means

- **A WAV on the SD card**, in the Music folder the full app uses: 16-bit stereo at the app's 32 kHz, rendered
  **offline** (the chip takes as long as it needs and never glitches). Free space is checked first, progress is
  redrawn once a second, and B cancels.
- **The song is saved automatically** after every catch, take and change, in the phone's backup format, written to a
  temporary file and then renamed so a power cut can't spoil it. **So yes, the phone app opens it**, and so does the
  full handheld app. The WAV comes first.

## How we'll test it

- **Scripted first-run test** (desktop ASan build, driven by MD_PRESS) presses through the six steps. It checks each
  card comes and goes, that the second pad holds only the drums, and that it ends with a WAV that exists, isn't silent
  and has the right length. It runs before every OPK, with the QEMU pictures compared against the PC's.
- **On the device:** milestone 1 writes a timing log that Terry sends back (band + chords + pads together, 32 ms vs
  64 ms buffer, export time for 16 and 64 bars).
- **A friend checklist:** one page with ten tasks, no help given, times noted, and "where did you get stuck?"
- Build 6.5 still builds and passes `make test`, `make test-api` and md_song_test.
