# Music Director Lite (RG280V)

A streamlined Music Director for the Anbernic RG280V: catch the band's best moments, shape their parts in Compose,
put them on pads, play the pads into a song, and save a WAV. Five screens (**Chords · Band · Compose · Pads · Song**),
reached by holding L1, and one button map. The plan is in `planning/` (`04-brief.md` is the brief, `05-build-plan.md` the milestones).

It is its own app beside the full one (`../app`, Build 6.5), with its own sources, Makefile and OPK. It uses the
shared sound engine md-core (`../core`) and the drawing code (`../screentest/ui_draw.c`, fonts made by
`../tools/make_fonts.py`) unchanged.

## What's new in FX.1: the screens around the middle, and a blank piece

- **Hold L1: the screens.** The tab strip is gone. Hold **L1** and the five screens show around the middle, each
  where its D-pad direction points: **Up** Band, **Right** Compose, **Down** Pads, **Down and Left** Song, **Left**
  Chords. Press the direction, let go of L1: you're there. A quick **tap of L1** goes back to the screen you came
  from. **L2 / R2** still step through the screens in order. The top bar shows the screen you're on, and a catch
  still flies up into it (it lights as "Compose").
- **R1 catches and records.** With L1 taken, catching moved to **R1**: **R1** on Band (or on Compose's part list)
  catches the band's last 4 bars, and **R1** on Pads records the song (R1 again stops it). **R1 held** on Chords
  (the upper chords) and in Compose's notes (the second layer) is as before.
- **Chords takes use Start.** **Start** records a take, **Start** stops it, **Start** keeps it. To throw a take
  away and start again, **R1 + Start**.
- **A blank piece in Compose.** On Compose's name row, **Left** past your newest catch: "New blank piece".
  **Up/Down** sets its length (1, 2, 4, 8 or 16 bars), **A** makes it: a catch called "Blank 1" with every part
  empty, in the song's key and tempo, with simple chords under it (i VI III VII in a minor key, I V vi IV in a major
  one). Then **A** on a part writes its notes with **B Y X A** as usual. It goes on pads, gets effects and goes into
  the song like any catch. With no catches yet, Compose opens on it.
- **Notes written in Compose are saved.** Each note put in, taken out, pasted, quantised or undone goes into the
  catch itself (a new md-core call, `md_song_set_catch_notes`), so it's there after Quit and in the phone's copy.
  Before, edits were kept only once the catch went on a pad.
- **Stronger effects.** The starting points (Subtle, Classic, Wild) are bolder: more echo and reverb, deeper
  tremolo, auto-pan, phaser, chorus and flanger, more bitcrushing. Classic now changes a part clearly (md-core's
  test checks every effect at Classic changes a plucked bass line by more than -8 dB). The auto-wah no longer drops
  the part's level, and drive no longer jumps it up by 10 dB: both follow the part's own loudness. Effects already
  saved keep their settings: turn the main setting up with Right, or take it away and add it again.
- The first-run cards, Help and the hints say the new buttons. The older sections below were written when L1
  caught and recorded and L2 / R2 moved between tabs: read **R1** for catching and recording, and **hold L1** to
  change screen.

![The screens around the middle](pictures/radial-pick-view.png) ![A blank piece](pictures/blank-page-view.png)
![Its first notes](pictures/blank-notes-view.png)

### Trying it on the RG280V

1. Copy `opk/md-lite.opk` into **Apps** and start it. Hold **L1**: the five screens show. Press **Left** and let go:
   Chords. Tap **L1**: back to Band.
2. Let the band play, **R1** to catch. Hold **L1**, **Right**, let go: Compose, with your catch.
3. Up to the name, **Left** until "New blank piece". **Up** for 8 bars, **A**. Down is Drums: **A**, then **B** a
   kick, Right twice, **Y** a snare. **R1 + B** back. **Start** plays it.
4. Hold **L1**, **Down**: Pads. **R1** records, **R1** stops. Hold **L1**, **Down and Left** together: Song.
5. Send back `md-lite-timing.txt`, and say whether holding L1 feels quick enough and whether anything needs L1 that
   now doesn't have it.

## What's new in FX: effects on every part (milestone FX, `planning/09-effects.md`)

- **The Effects page**: in Compose, Down to a part and **Right**; on Pads, **B** on a pad. Both show the **same
  chain**: up to 4 effects on that part, then the part's own EQ and pan. A catch put on a pad takes its effects with
  it; from then on the pad's are its own.
- **Buttons**: Up/Down picks the part (top row: Left/Right to another part) or a slot. **Left/Right** the slot's main
  setting. **A** adds an effect or swaps it: a list of all 30, commonest first, each with its cost, and three
  starting points (Left/Right: Subtle, Classic, Wild). **X** takes it away. **Y** (or Start) hears the part alone
  through its effects. **R1 held**: Left/Right the second setting, Up/Down the third (on the top row, the part's
  level). **Volume +/-**: the part's level, if those keys reach the app (each press is written in the timing log, so
  your log will tell). **B** back.
- **The effects**: chorus, flanger, phaser, drive (overdrive, distortion, fuzz), filter (low, band, high-pass), echo,
  ping-pong echo, tape echo, hall, room, plate and spring reverbs, EQ, pitch shift, harmoniser (in the song's key),
  auto-wah, bitcrusher, tremolo, auto-pan, vibrato (these three follow the tempo or run free), ring mod, rotary
  speaker, widener, compressor, gate, limiter, sidechain pump, stutter, tape stop, reverse swell. Pitch shift and the
  harmoniser move and add the notes, so they cost no sound time. Room, hall and plate are three reverbs shared by the
  whole song (the slots send to them).
- **Each slot** is a tile in the part's colour with a small live picture of its effect, redrawn at most 20 times a
  second and still when the motion is calm.
- **Safety**: on the right, the sound's load (the cream mark at 75% is where the motion calms), what this part's
  effects cost, and how many effects the pads use against the **live limit of 6**. Past it the page says so: the
  extra effects play dry while pads play (the sound doesn't break), and a WAV still has them all, because it's made
  offline. Each effect's cost and the limit come from timing under QEMU (the RG280V's processor on a PC): about 2% to
  7% of the chip each, reverbs dearest; the demo song's busiest second goes from 55% to 75% with 6 working.
  **To be confirmed on the device.**
- **Saving**: in the phone's backup format, as an extra field on each catch (`hhFx`). The phone and the full app
  (Build 6.5) open such a song and play it dry; their own settings are unchanged.

![Effects](pictures/fx-two-view.png) ![The list](pictures/fx-list-view.png) ![A pad's effects](pictures/fx-pads-phaser-view.png)

## What's new in M5: a newcomer's first run, and polish

- **`CHECKLIST.md`**: a one-page checklist for a friend trying Lite for the first time (what they managed alone and
  how long it took). **`HOW_IT_WORKS.md`**: one page on the loop, the screens, the buttons, where songs, WAVs and the
  timing log go, and what is known not to work yet.
- The first-run cards now say where to go when you're on another screen: "Your next step is on Band. R2 to go
  there." (before, the card for Pads showed on Song, where A makes a WAV). The second pad's card says to move to an
  empty pad first (A on pad 1 would only start it).
- The first-run test also visits Chords (its own card), Help on Pads and Help on Song on the way to the WAV.
- The calm-motion switch stays at about 75% sound load: Terry's device timing log hasn't come back yet.

![Away from its tab](pictures/m5-card-away-view.png) ![The second pad's card](pictures/m5-card-pad2-view.png)
![Help on Song](pictures/m5-help-song-view.png)

## What's new in M4: the song, the WAV, Help and the first run

- **Song** (R2 from Pads): a row for each part of the song (A, B...) in the order it plays, its bars, and a stripe
  for each pad that played in it, bar by bar, split into the colours of that pad's parts (the same colours as
  everywhere else). **Start** plays the song from the top or stops it; **A** plays from the part picked, with a
  cream playhead; **X** (twice) takes a part out of the song.
- **Make WAV**, the last row: **A** makes the whole song into a WAV (32 kHz, 16-bit stereo), with the handheld's own
  sound, in the **Music** folder of the home folder, as `lite-001.wav`, `lite-002.wav`... (the full app's Music
  folder). It checks the card has room first (the WAV and 2 MB to spare). While it's made, the percentage and a
  waveform drawing in are redrawn about once a second; **B** cancels it and leaves no file (it writes to a `.part`
  file and renames it only when it's whole). Then: "Saved to SD card: Music/lite-001.wav", its waveform and length;
  **Y** plays the WAV back, **A** makes another, **B** goes back to the song.
- **Help** (Select) on every tab: the buttons of this screen on the left, and on the right this screen's settings
  (Note length on Compose; Key, Scale and Chords' sound on Chords), then **Save**, **New song**, **Open** (Left/Right
  picks one of your songs, newest first), **Motion** full or calm, **First-run tips** (skip them, or show them
  again), **Sleep** (saves, then the RG280V sleeps; the power button wakes it) and **Quit**. The sound credits are
  at the bottom.
- **The first run**: a card slides up above the hint bar for each step of the brief's path (1/6 to 6/6): change the
  band, catch, Compose (a part alone, a part left out), a pad, a drums-only pad, record the song, Song, Make WAV, play
  it. Each slides away when its step is done. Chords and a part's notes get a card of their own the first time.
  They are shown once: `md-lite-settings.txt` in the home folder remembers how far you got (and Motion).
- **Timing log:** `Song` and `Song WAV` (while it's made) in its last column.
- **The first-run test** (`make test-first`, part of `make test`): a fresh home folder, the cards on, and the
  buttons a newcomer following them would press, from the band to a WAV: it cancels the first WAV part-way (`MD_WAV_PACE=2`
  slows the making to 2 s of sound a second so it can), makes it again and plays it. `tools/check_first.py` checks
  all 9 cards came and went in order, the cancelled one left nothing, and `Music/lite-001.wav` is a valid WAV (RIFF,
  PCM, 32 kHz, 16-bit stereo, the size its header says, not silent).

![Song](pictures/m4-song-view.png) ![Making the WAV](pictures/m4-wav-making-view.png) ![Saved](pictures/m4-wav-saved-view.png)
![Help](pictures/m4-help-compose-view.png) ![The first card](pictures/m4-first-card-band-view.png) ![The last card](pictures/m4-first-card-saved-view.png)

## Trying M4 on the RG280V

1. Copy `opk/md-lite.opk` into **Apps**. To see the first-run cards from the start, delete `md-lite-settings.txt`
   from **Home** first (or pick **First-run tips: show again** in Help).
2. Follow the cards from the band to the WAV. On **Song**, Down to **Make WAV**, **A**: note how long it takes for a
   song of a few bars, and try **B** part-way once (no file should be left in Music).
3. **Y** plays the WAV. Copy `Music/lite-001.wav` to a PC and listen: it should sound like the song on the handheld.
4. **Select**: try **Sleep** (power button wakes it; the song is saved first), **New song**, **Open**.
5. Send back `md-lite-timing.txt`, especially the `Song WAV` lines (is the sound clean while the WAV is made?).

## What's new in M3: Pads and the song

- **Pads** (R2 from Compose): the 4 x 4 pads, with a panel on the right for the picked pad and the song so far. The
  **D-pad** picks a pad. **A on an empty pad** puts the catch Compose shows there, **with only the parts kept in
  Compose** (and its note edits): keep only the drums and you get a drum pad. The pad gets **its own copy**, so
  changing what the catch keeps afterwards doesn't change a pad already made. A pad shows a stripe in each of its
  parts' colours, the catch's name and how many parts it has (or the part's name, if just one).
- **A** on a pad starts or stops it **on the bar**; **Y** straight away; **X** clears it (**X again** to be sure).
  **Start** stops all the pads at the bar (with none playing, it starts the picked one). Starting a pad stops the band,
  so what you hear is what the song records (Start on Band brings the band back).
- **Motion:** a playing pad breathes on the beat and a cream line runs round its edge as its loop plays; a pad
  waiting for the bar blinks "waits" on the beat; a new pad drops in. Calm keeps only the loop lines.
- **L1 on Pads records the song.** With pads playing: a big **4-3-2-1 count-in** over the bar before, then recording
  from the next bar, with a **red border that pulses on each bar**, REC and the bar count in the panel. With nothing
  playing, it waits for the first pad you start. **L1 again** stops it, and the take becomes the song's next part
  (A, then B, C... up to H): "Song part A: 2 bars". Starting and stopping pads while it records is what gets kept.
- **The song saves itself** about 1.5 s after every catch, take and change (and on Quit), as
  **`music-director-lite-1.json`** in the handheld's home folder, in the phone's backup format, written to a `.part`
  file first and then renamed, so a flat battery can't spoil it. Lite opens the newest one when it starts. The full
  app (Build 6.5) lists it in its Songs and opens it (checked by `load-check`, which loads it with md-core's
  `md_song_load` as the full app does). Edits in Compose are saved once that catch is put on a pad.
- **Timing log:** `Pads`, `Pads count-in` and `Pads recording` in its last column.
- The scripted test waits on the music's own clock for the pad presses (`bars:x` in MD_PRESS: QEMU's clock runs a
  little slower than the wall's), so the PC and RG280V builds record the same take and draw the same pictures.

![Catch 2 on pad 1](pictures/m3-pads-placed-view.png) ![Only the drums kept](pictures/m3-compose-drums-kept-view.png)
![A drums pad](pictures/m3-pads-drums-view.png) ![Recording](pictures/m3-pads-recording-view.png) ![The take kept](pictures/m3-pads-take-kept-view.png)

## Trying M3 on the RG280V

1. Copy `opk/md-lite.opk` into **Apps** and start it. Let the band play, **L1** to catch, **R2** to Compose.
2. **R2** to Pads, **A** on pad 1: your catch drops in. **A** again starts it (the band stops).
3. **L2** back to Compose: Down to each part except Drums and press **X** (left out). **R2**, **Right**, **A**: pad 2
   is just the drums. Press **A** on it: it waits for the bar (blinking), then plays with pad 1.
4. **L1**: count-in 4-3-2-1, then the red border pulses each bar. Stop pad 1 with **A**, wait a bar, **L1** again:
   "Song part A". Quit through Help, start Lite again: your pads and catches are back.
5. Copy `music-director-lite-1.json` from **Home** next to the full app's songs and open it there (Songs). Send back
   `md-lite-timing.txt`, listening for clicks while pads breathe and while recording.

## What's new in M2: catch and Compose

- **L1 catches.** On Band (or on Compose's part list), **L1** takes the band's last 4 bars as a new catch, named
  "Catch 1", "Catch 2"... The band's columns flash, a block in the colours of the parts that were playing flies up
  into the **Compose** tab, the tab lights, and "Caught!" shows under it. The band plays on. If the band is stopped,
  it says "Start plays the band first".
- **A Chords take.** On Chords, **L1** starts a take (a red REC badge, and how many chords so far), you play chords
  as usual, and **L1** again stops it. **Start** then keeps it as a catch ("Chords 1", the Pad part playing your
  chords, at the band's tempo, from the first chord you played, set onto 8th notes); it flies into Compose too. Without a take,
  Start plays and stops the band as before.
- **Compose** shows one catch at a time. At the top, its name: **Left/Right** on it changes catch (newest first), and
  it says which one of how many, how long, and "playing". Below, **a row per part** in the part's colour, with its
  notes drawn small across the bars. **Start** plays the catch round (it stops the band; Start on Band brings the
  band back) and a cream playhead sweeps the rows. On a part's row: **Y** hears that part alone (Y again: all the kept
  parts), **X** leaves it out (greyed, "OUT"; X again brings it back). What's left out is stored with the catch in
  md-core (`md_song_set_keep`), so M3's pads will play only the kept parts.
- **A** on a part goes into its notes: a grid across the catch's bars (pitches up the side, or Kick to Crash for the
  drums), the part's notes in its colour, an amber line where the next note goes, and the playhead.
  **The face buttons are the instrument**: **B Y X A**, low to high, play the bar's chord (root, third, fifth, octave)
  in the part's range, or kick, snare, hat and open hat; the strip under the grid names what each will play here.
  A tap puts a note of the length set in Help (**Note length**: 1/16 to a bar, 1/8 to start); held, the note grows at
  the tempo until you let go. The line then moves on by its length (on the Pad part it stays, so notes stack into
  chords). The same note again at the line comes out. **Left/Right** move the line a step; **Up/Down** an octave (for
  drums: toms and crash, or back to the kit). A new note pops in; a deleted one fades.
- **R1 held is the second layer**, drawn lit on the strip while held: **Y** delete the note at the line, **X** undo,
  **Up** copy this bar of the part, **A** paste it at the line's bar, **Down** quantise the part onto the note length
  (an 8th at least), **B** back out to the part rows.
- Edits are kept with each catch while Lite runs; md-core's catch stays as it was caught. M3 puts an edited catch on
  a pad with its edits (`md_song_pad_overwrite`). Nothing is saved to the SD card yet (M3's autosave).
- **Timing log:** the new screens have their own names in its last column: `Compose`, `Compose notes`, `Chords take`
  (and `Help`).
- **Pictures:** the ones without `-view` are the raw panel pictures (320 x 480, tall pixels) that the QEMU check
  compares byte for byte; each `-view.png` (640 x 480) is how it looks on the RG280V's 4:3 landscape screen.

![Chords take](pictures/m2-chords-take-view.png) ![Caught!](pictures/m2-band-caught-view.png)
![Compose](pictures/m2-compose-view.png) ![Bass alone](pictures/m2-compose-alone-view.png) ![Pad left out](pictures/m2-compose-out-view.png)
![Bass's notes](pictures/m2-notes-view.png) ![A note placed](pictures/m2-notes-placed-view.png) ![R1 held](pictures/m2-notes-r1-view.png)

## What's new in MS: the sound set (a candidate: Terry's ears decide)

- **A smaller set of instruments** in Lite's own pack, `sounds/md-lite.pack` (made by `../tools/make_lite_pack.py`;
  where each sound comes from and its licence: `sounds/SOURCES.md`). New: grand piano (Salamander Grand Piano V3, 4
  velocity layers), strings, brass and marimba (VSCO 2 CE), finger bass (Karoryfer Black And Blue Basses). Kept from
  GeneralUser GS: electric piano, organ, nylon, steel and clean electric guitars, upright bass, choir, and the drum
  and brush kits. Every sound is set to the same loudness (-20 LUFS over its test phrase), so switching doesn't jump.
- **This is a candidate set.** Listen to `audition/` first (each new sound beside today's). Which ones stay is
  Terry's choice, and anything turned down comes out of the pack.
- **Each Band part offers only the sounds that suit it**, plus the synth voices it had. Pick a part's row, then
  **A** for its next sound and **B** for the one before. The hint bar names the sound. Bass: synth bass, finger bass,
  upright bass, sub bass. Pad: warm pad, drawbar organ, grand piano, electric piano, organ, strings, choir. Arp:
  synth arp, pluck, marimba. Guitar: synth guitar, clean guitar, nylon guitar. Lead: the band's mix, synth lead, grand
  piano, brass, marimba. Rising: the band's mix, synth lead, strings, brass. Acoustic: pluck, nylon guitar, steel
  guitar. Drums: the Kit row (A/B on Drums changes it too), now with the sampled drum kit and brush kit as well.
  Lead and Rising take turns (a rising melody takes over as the lead), so their two sounds swap as the melodies pass.
  The Chords tab plays on the Pad's sound.
- A sampled sound is got ready the first time it's chosen, by a thread of its own: its synth stand-in plays for the
  few seconds that takes.
- **Help** carries the sounds' credits (Salamander's CC BY 3.0 credit among them; all of them in `../../CREDITS.md`).
- **Size and memory:** the pack is 8.7 MB. With every sound ready it takes **59.2 MB** of memory (measured by the
  test's sound check: md-core's `md_gm_bytes`). Only the sounds chosen are got ready, so it is usually much less.

![A part's sound](pictures/m-ms-band-sound-view.png) ![Help with the credits](pictures/m-ms-help-credits-view.png)

## What's new in M1: Band, Chords and the timing log

- **Band** (the home tab) plays as soon as the app opens, softly (energy 35%), on md-core's band. On the left are
  Energy, Style, Tempo, Key, Kit and a row for each of the eight parts; **Up/Down** picks a row and **Left/Right**
  changes it (a part's row: its level). On a part's row **Y** plays it alone (Y again: everyone back) and **X** leaves
  it out (X again: back in). **Start** plays and stops the band, on any tab. On the right: the band's chord now and
  next with what it's doing, the energy lights (they fill like a level as the band's energy moves to your setting;
  the cream mark is the setting), and a column for each part that rises and falls with what you hear, with a cream
  peak that waits a moment and drifts down. A faint line in each column is its level setting.
- **One colour per part**, defined once (`LITE_PART` in `screens.c`), for every tab to use: drums orange, bass blue,
  pad violet, arp teal, guitar amber, lead rose, rising green, acoustic tan.
- **Chords**: **Y X A B** play the key's chords I, ii, iii, IV (in A minor: Am, Bdim, C, Dm); with **R1** held, the
  next four (V, vi, vii and I an octave up). Hold the **D-pad** to change the chord (up maj/min, up-right dom 7, right
  7th, down-right 9th, down sus4, down-left 6th, left dim, up-left aug); moving it while a chord sounds plays the
  chord again changed. The chord's name is big and blooms as it sounds, the D-pad's tile lights, a ripple spreads from
  the button, and the notes are listed under the name. Letting go of the button lets the chord go. **The band follows
  the chords you play** (from its next beat), and keeps looping the last ones you played. The chords play on the
  band's pad sound (organ), so the Pad part's level on Band sets their volume too.
- **Everywhere**: the tab highlight glides to the new tab (120 ms), and four **beat lights** at the right of the top
  bar pulse on each beat as you hear it (the first one bigger).
- **Motion rules**: the screen is drawn at most 20 times a second, only the areas that changed, and only when
  something changed; drawing runs below the sound. If the sound load passes 75% for a second, motion calms by
  itself (no glide, bloom or ripple; columns twice a second; the beat lights carry on) and comes back after 3 s
  below 60%. **Help** (Select) has **Motion: full / calm** to choose calm for good.
- **Not yet (in M1):** a Chords take (L1, then Start keeps it) came in M2. Nothing is saved yet; Pads and Song are
  still placeholders.

![Band](pictures/m1-band-view.png) ![Bass alone](pictures/m1-band-alone-view.png) ![Help](pictures/m1-help-view.png)
![Chords](pictures/m1-chords-view.png) ![Chords, right held](pictures/m1-chords-change-view.png) ![Chords, R1 held](pictures/m1-chords-upper-view.png)

## The timing log

Every run writes **`md-lite-timing.txt`** in the handheld's home folder, beside `md-lite.log` (never in the OPK).
To get it: connect the RG280V to the PC with its cable, open the device in Windows, then **Home**, and copy
`md-lite-timing.txt` (on the device it's `/media/data/local/home/md-lite-timing.txt`). The run before stays as
`md-lite-timing-before.txt`, so quitting and starting again doesn't lose it.

One line a second: **sound** (the share of time spent making sound), **worst** (the slowest buffer against one
buffer's time, 64 ms: above 100% it can't keep up), **buffers**, **gaps** (buffers that came more than 1.5 buffers
late: heard as clicks or drop-outs), **fps** (pictures drawn), **draw** (time to draw and show one, and the worst),
**area** (the share of the screen drawn), **motion** (full or calm) and the tab. The last line, **SUMMARY**, has the
averages and worsts for the whole run. Quit through Help so the summary is written.

## M0, the skeleton

The sound opened as the full app does (32 kHz, a 2048-frame buffer, md-core with 64 voices); 320 x 240 drawn and
stretched 1 x 2 to the panel; the tab strip and hint bar; **L2 / R2** between the tabs; **Select** opens Help with
Quit, which follows the full app's Build 2.1-2.4 lessons (a watcher ends the app if quitting is stuck for 6 s, and on
the handheld the app never asks SDL to close the sound). Everything goes to `md-lite.log` in the home folder.

## Building

Set up the toolchain first (`TOOLCHAIN.md`, one script), then in this folder:

```sh
make desktop      # for this computer (SDL2 development files): ./md-lite-desktop
make asan         # the same with ASan and UBSan: ./md-lite-asan
make opk          # the RG280V build, packaged as opk/md-lite.opk
```

On a PC the RG280V's buttons are keys: arrows, A = Left Ctrl, B = Left Alt, X = Space, Y = Left Shift, L1 = Tab,
R1 = Backspace, L2 = Page Up, R2 = Page Down, Start = Return, Select = Escape; Volume + and - are + and -.
`load-check` (run by `make test`) also lists each pad's effects and wants 3.

## The scripted test

```sh
make test         # the ASan build runs the script: pictures, sound and logs in shots/pc, then checked
make test-qemu    # the RG280V build runs the same script under qemu-mipsel (shots/mips); pictures compared with the PC's
make test-first  # the first run as a newcomer, cards on, to a WAV (shots/first); make test runs it too
make pictures     # make test, then its M2, M3, M4, FX and FX.1 pictures into pictures/ (m2-*, m3-*, m4-*, fx-*, radial-*, blank-*), and a -view copy of every picture there
```

The script (`SCRIPT` in the Makefile) goes through Band (energy up, down to Bass, its level down, Bass alone, Bass
left out, back in, A: its next sound, Finger bass), Chords (picked by holding L1 and pressing Left; Y; Right held and A; R1 held; then a take: Start, Y, X, Start,
Start keeps it), back to Band (a tap of L1; R1 catches), then Compose (Bass alone, all back, Pad left out, Bass's notes, a note put
in, R1 + X undoes it, R1 + B back out, the older catch, Start), then Catch 2's Bass effects (Right: chorus added,
its amount and rate changed, ping-pong echo added from the list, Y heard alone through them, Volume - to 95%, B), then Pads (Catch 2 on pad 1; back in Compose
every part but the drums left out; pad 2 just the drums, B: a phaser on its drums; both started; R1 records song part A; pad 1 stopped; R1 keeps
it, 2 bars), then Song (Start plays and stops it, Make WAV, `wav` in MD_PRESS waits until it's made, Y plays it and
stops it), then Compose's blank page (8 bars, made, a kick and a snare on Drums), then Help on Compose (Note length, down through Save, New song, Open, Motion to calm, First-run tips, Sleep)
and Quit. The first-run cards are off in this run (`MD_TIPS=0`). Both runs use
SDL's dummy video and disk sound drivers. A picture is saved each time the screen settles (nothing moving), and the
test runs with `MD_STILL=1`, which holds the live readings (meters, beat, the band's chord) steady so the PC and the
RG280V build draw the same. In the same way a catch made with `MD_STILL` comes from a band of its own, with the same settings, run off the clock for
5 bars, and a Chords take is set onto the beat, so both builds catch the same notes. With `MD_SOUND_CHECK=1` the app first gets every sampled sound in the
set ready and plays a note of each (a kick and snare for the kits), logging each one's peak and the memory they all
take. `tools/check_run.py` checks the 153 pictures, that all 14 sampled sounds played, that the log shows each step (the band on,
Bass alone and left out, the chords Am and Cmaj7, the take kept, the catch, Compose's solo, leave-out, note and undo,
Motion calm, Quit and "quit: closed") the pads, the recording and the saves, with nothing stuck or
crashed, that drawing only the changed areas gave the same picture as drawing it whole, that the timing log has its
lines (Compose, Compose notes, Chords take, Pads, Song and Effects among them, and the Volume key's line) and
summary, the effects added (and that the WAV was made with all 3 working, none left out), that Blank 1's two drum notes are in the saved song, that the WAV made is valid, that the band isn't silent, and for the QEMU run that every picture is byte for byte the PC's.
ASan reports would end the run with an error.

Settings for checking by hand: `MD_PRESS="wait:1,L2,+Right,Y,-Right"` presses buttons by itself (a name presses and
lets go 0.6 s later, `+name` holds, `-name` lets go, `wait:s` waits, `bars:x` waits on the music's clock, `wav` until
the WAV is made, `shot` saves a picture even while something moves), `MD_FRAMES=dir` saves each settled picture (PPM),
`MD_STILL=1` holds the live readings steady, `MD_TEST_SECONDS=n` quits after n seconds, `MD_TIPS=0` turns the
first-run cards off (`MD_TIPS=1` starts them afresh), `MD_WAV_PACE=n` makes the WAV at n seconds of sound a second at
most, `MD_SLEEP_FILE=file` writes Sleep's "mem" there instead (a PC build doesn't sleep without it), `MD_FORCE_ABGR=1` draws in
the RG280V's colour order, and on the RG280V build `MD_FREE_AT_EXIT=1` quits the long way.

## Trying M2 on the RG280V

1. Copy `opk/md-lite.opk` into **Apps** (as below) and start **Music Director Lite**. Let the band play a few bars
   (Right on Energy for more), then press **L1**: the columns should flash, a coloured block fly up into the Compose
   tab, and "Caught!" show under it.
2. **R2** to Compose: your catch's name on top and a row per part. **Start** plays it round, with a playhead
   sweeping the rows. Down to a part: **Y** to hear it alone, Y again for all; **X** on another part to leave it out.
3. **A** on a part (Bass is a good first one): the grid of its notes. Tap **B Y X A** to put notes in at the amber
   line; hold one for a longer note. **Left/Right** moves the line, **Up/Down** an octave. Hold **R1**: the strip
   lights up; **R1 + X** undoes, **R1 + Y** deletes the note at the line, **R1 + Up** then **R1 + A** copies a bar
   and pastes it, **R1 + Down** quantises, **R1 + B** goes back to the rows. On Drums, B Y X A are kick, snare, hat
   and open hat (Up: toms and crash).
4. **L2 L2** to Chords: **L1**, play a few chords, **L1**, then **Start**: it flies into Compose as "Chords 1".
   In Compose, Up to the name and **Left/Right** between your catches.
5. **Select** on Compose: **Note length**. Quit through Help and send back `md-lite-timing.txt`: listen especially
   for clicks while the playhead moves and while notes are put in, and whether the fly-in feels quick enough.

## Trying M1 on the RG280V

1. Copy `opk/md-lite.opk` into **Apps** (as below) and start **Music Director Lite**. The band should start at once,
   softly, with the columns moving and the beat lights stepping along in time.
2. On Band: Up/Down to **Energy**, Right a few times; the energy lights should climb towards the cream mark over a
   few bars and the band get busier. Try **Style** and **Tempo**.
3. Down to a part (say **Bass**): Y plays it alone, Y again brings everyone back; X leaves it out.
4. L2 to **Chords**: press Y, X, A, B; then hold Right and press Y (a 7th chord); hold R1 for the upper four. After
   a few chords the band's chord (Band tab, top right) should follow yours.
5. Select: Help, Motion. Quit through Help, then copy `md-lite-timing.txt` off **Home** and send it back. Listen
   especially for clicks or drop-outs while the columns move and while switching tabs.

## The OPK

`opk/md-lite.opk` holds only `md-lite`, `default.gcw0.desktop` ("Music Director Lite"), `icon.png` and the sound set
`md-lite.pack`. Connect the
RG280V to the PC, open **Apps**, copy `md-lite.opk` into it, unplug, and start **Music Director Lite** from the menu.
It sits beside the full app (a different file name) and doesn't use the full app's sample pack.
In FX it is 8.0 MB (8,003,584 bytes), nearly all of it the sound set.
