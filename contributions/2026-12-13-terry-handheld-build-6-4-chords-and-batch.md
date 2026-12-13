---
title: Handheld Build 6.4, Chords like a pocket chord synth (with Notes mode), band catches to Catches, drum machine volume, delete songs
who: Terry (T-339)
ai: Claude Code
date: 2026-12-13
status: trying it
files: handheld/app/screens.c, handheld/app/screens.h, handheld/app/main.c, handheld/app/app.h, handheld/app/README.md, handheld/app/opk/default.gcw0.desktop, handheld/core/md_song.c, handheld/core/md_song.h, handheld/core/README.md, handheld/tools/md_song_test.c, handheld/BATCH.md, handheld/BRIEFING.md
idea-board:
---

## What changed
Terry's four batch items, in one build:
- **Chords** has new controls, like the HiChord. Y, X, A and B play chords I, ii, iii and IV, and with R1 held V, vi,
  vii° and I an octave up. The D-pad is the joystick: hold a direction to change the chord (7th, sus4, diminished and
  so on). **L2 tapped** swaps to **Notes**, where the same buttons play the scale's notes one at a time. **L2 held +
  the D-pad** changes the sound, from all 128 sampled instruments and the synths.
- **Band catches** (R2 on Band) go to Catches, not onto a pad.
- **Drums** has a **Volume** row for the drum machine, apart from the band's drums.
- **Songs** (R2 on Song) can delete a song: X, then A. The file moves into a Deleted folder in Home.

## Why
- Chords is quicker to play with the chord changes under the left thumb and the chords under the right, and Notes
  mode plays tunes as well as chords.
- A band catch is worth listening to and trimming before it takes up a pad.
- The drum machine needed its own level to sit with the band.
- Old songs piled up on the Songs list with no way to clear them.

## How to try it
1. **Chords**:
   - Hold Y: chord I. Hold Up as well: the chord swaps major and minor while Up is held. Try Up-right for a
     dominant 7th. Hold R1 and press A: chord vii°.
   - Tap L2: the buttons now play single notes. Hold two buttons and they ring together. Hold Right as you press a
     button for a sharp.
   - Hold L2 and press Left or Right to step through the instruments. Up or Down changes the sound (Pad, Guitar and so
     on).
   - R2 + Up/Down changes the octave. R2 + Left/Right changes the inversion (with voice leading off). Tap R2 for Chord
     settings.
2. **Band**: Start, then R2. The toast says the catch is in Catches. No pad changes.
3. **Drums**: go down to Volume, then hold L2 or R2. The level moves from 0% to 150%.
4. **Song**: R2 opens Songs. Pick a song that isn't open and press X, then A. A phone backup asks twice. The file is
   in Home/Deleted.

## Technical notes (for people and AIs)
- **md-core:**
  - `md_song_drum_vol` and `md_song_set_drum_vol` (to the nearest 5%) read and set the drum machine's volume. It is
    saved as `drums.vol` in the song (`music-director-song2`), and the phone keeps the value.
  - `play_dm` scales every hit `drum_step` plays, and the drum machine's recorded `dm` bars too.
  - `md_player_band_catch` with `pad` NULL puts the catch in Catches only (`add_catch(..., to_pad)`). The tool
    `md_play` still asks for a pad.
- **app:**
  - `app_song_delete` (main.c) moves a song's file to `Home/Deleted`, adding " (2)" if a file with that name is
    already there. It refuses the open song.
  - Chords state:
    - `CH.nmode` is set in Notes mode.
    - `CH.r1` now means R1 is held (the shift), not the ring.
    - `CH.l2` is set while L2 is held.
    - `CH.js_ok` records which D-pad presses count for the joystick (not ones made with L2 or R2).
    - `CH.ntag` holds each face button's note tag in Notes mode.
  - The joystick replays a sounding chord 60 ms after it last moved (`CH.js_pend`, in `ch_tick`).
  - `scr_chords_radial` is gone. Holding L2 lets the D-pad repeat on Chords (`scr_no_repeat`).
- **Shots:** chords, chords-joystick, chords-shift, chords-sound and chords-notes (chords-radial is gone).

## Checked
- [x] `make test` 75/75, `make test-api` 189/189, `md_song_test` 190/190 on Terry's song. The new checks cover:
  - A band catch leaves an empty pad alone.
  - The drum machine's recorded bars play quieter at 50% and silently at 0.
  - The volume rounds to the nearest 5% and is saved.
- [x] The phone's own code loads a save with `drums.vol` and a Notes take kept as a catch, with no page errors.
- [x] Under AddressSanitizer (PC build):
  - Chords in both modes, with the joystick, R1, L2's sound and R2's inversion.
  - A take recorded and kept.
  - A band catch.
  - The drums volume.
  - Songs deleted: an own one, then a phone backup, which asked twice.
- [x] The MIPS build's screens under QEMU are the same as the PC's, apart from the backup's file name and the home
  path.
- [ ] On the RG280V, and listened to

## Open questions
- Select can't be the sound button, because it opens the app's menu everywhere, so L2 held does it. Is that
  comfortable?
- Notes start from the key's root between C4 and B4. Is that the right register?
- Should the band follow single notes (working out a chord from them, as with the pads), or leave its chord alone as
  now?
