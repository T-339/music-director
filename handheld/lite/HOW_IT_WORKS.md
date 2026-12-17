# How Music Director Lite works (for Terry)

## The loop

Lite does one thing, start to finish: **catch** the band's best four bars, **shape** them, put them on **pads**,
play the pads into a **song**, and save it as a **WAV**. The first time it runs, cream cards above the hint bar lead
through this, a step at a time (1/6 to 6/6), and slide away as each is done.

## The five screens

Hold **L1**: the five screens show around the middle. Press the direction and let go: **Up** Band, **Right**
Compose, **Down** Pads, **Down and Left** Song, **Left** Chords. A quick tap of **L1** goes back to the screen you
came from. **L2 / R2** also step through them in order.

- **Chords**: Y X A B play the key's chords; hold the D-pad to change them, R1 for four more. The band follows your
  chords. Start records a take, Start stops it, Start keeps it as a catch (R1 + Start: a new take instead).
- **Band**: the band plays by itself. Up/Down picks a row (Energy, Style, Tempo, Key, Kit, or a part), Left/Right
  changes it. Y hears a part alone, X leaves it out. **R1 catches the last 4 bars.**
- **Compose**: your catch, a row per part. Y alone, X leave out, A opens a part's notes (B Y X A put notes in), and
  every note is kept with the song. Left past your newest catch: **a blank piece** (Up/Down 1 to 16 bars, A makes it,
  every part empty, to write in from nothing).
- **Pads**: 16 pads. A on an empty pad puts the catch there with the parts you kept. A starts or stops a pad on the
  bar, Y at once, X twice clears it. **R1 records the song** (4-3-2-1, then a red border); R1 again keeps it as the
  next part (A, B, C...).
- **Effects** (Compose: Right on a part; Pads: B on a pad): up to 4 effects on that part, the same in both places
  (a catch takes them onto its pad). A adds or swaps one (from a list of 30, each with its cost; Left/Right there:
  Subtle, Classic, Wild), X takes it away, Left/Right its main setting, R1 held the others, Y hears the part alone
  through them, Volume +/- the part's level. The right side shows the sound's load and how many effects are in use
  against the live limit (6).
- **Song**: the parts in order. Start plays it, A plays from a part, X twice takes one out. **Make WAV** (the last
  row): A makes it, B cancels, Y plays it back.

**Select** is Help on every screen: that screen's buttons, its settings, Save, New song, Open, Motion (full or calm),
First-run tips (skip, or show again), Sleep (the power button wakes it) and Quit.

## Where things go (Home on the SD card, `/media/data/local/home` on the device)

- **Songs**: `music-director-lite-1.json`, `-2`... saved by themselves a moment after each change, and on Quit and
  Sleep. The newest opens when Lite starts. The full app can open them too.
- **WAVs**: `Music/lite-001.wav`, `lite-002.wav`... (32 kHz, 16-bit stereo).
- **Timing log**: `md-lite-timing.txt`, one line a second (how busy the sound is, clicks, drawing, which screen).
  The run before is kept as `md-lite-timing-before.txt`. Please send this back after trying it.
- **Log**: `md-lite.log` (what happened, for finding faults). **Settings**: `md-lite-settings.txt` (Motion, and how
  far the first-run cards got: delete it to see them again).

## Known not to work yet, or not checked

- Nothing has been tried on a real RG280V yet: only on a PC and the RG280V's processor under QEMU. How long a WAV
  takes to make there, and Sleep and waking, are unknown.
- Motion goes calm by itself above about 75% sound load. That is a guess: your device timing log hasn't come back
  yet, so it may need moving.
- While a first-run card shows, it covers the bottom row of pads (13 to 16).
- Song parts can be taken out but not moved; up to 8 parts (A to H). Y plays back WAVs up to about 8 minutes.
- Help's Open lists Lite's own songs only (not the full app's).
- Effects: each one's cost and the live limit of 6 were measured under QEMU, not on the device. Whether the Volume
  keys reach the app is unknown: each press is written in the timing log ("Volume + pressed"), so the log will say.
  If they don't, R1 + Left/Right on the Effects page's top row sets the part's level. The phone and the full app play
  a song's parts without Lite's effects (dry).
- A WAV made on the PC and one made on the RG280V differ very slightly in their numbers (the pictures are the same).
