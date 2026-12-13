---
title: Handheld Build 5.9, Chords (whole chords on eight buttons, a ring of changes, recorded into Compose)
who: Terry (T-339)
ai: Claude Code (Claude Opus 5.5)
date: 2026-12-13
status: trying it
files: handheld/app/screens.c, handheld/app/screens.h, handheld/app/main.c, handheld/app/README.md, handheld/app/opk/default.gcw0.desktop, handheld/app/pictures/build-5-9/, handheld/core/md_core.h, handheld/core/md_internal.h, handheld/core/md_engine.c, handheld/core/md_song.c, handheld/core/md_song.h, handheld/core/README.md, handheld/tools/md_song_test.c, handheld/tools/make_fonts.py, handheld/screentest/ui_draw.h, handheld/BRIEFING.md
idea-board:
---

## What changed
A new **Chords** screen. Eight buttons play whole chords of a key, so you don't need any music theory. The D-pad
(Up, Right, Down, Left) and Y, X, A, B play I, ii, iii, IV, V, vi, vii° and I an octave up. A press plays the chord
at once and holding keeps it sounding. **Hold R1** for a ring of changes, drawn like the screen picker: swap
major/minor, dominant 7th, 7th, 9th, sus4, 6th (sus2 on a minor chord), diminished and augmented. Hold a direction and
let go of R1 to lock a change on; tap R1 to go back to plain chords. **L2** changes the inversion, **R2 + Up/Down**
the octave. **Start** records each chord you play as a bar of Compose's own chords, so a progression you jammed
becomes a song's backing. To get there, hold L1 and press **X**.

A tap of R2 (or Select, then Chord settings) opens the settings:
- **Key** and **Scale**: the song's to start with. The scales are major, minor, harmonic minor, dorian, mixolydian,
  lydian, major and minor pentatonic, blues, and phrygian.
- **Octave**.
- **Sound** and **Instrument**: the band's own pad, strummed guitar, acoustic, lead, bass or arp, and any of their
  instruments.
- **Play mode**: play, strum slow, medium or fast, arp up, down, up-down or random, repeat, or drone.
- **Arp and repeat speed**: 1/8 or 1/16 of the song's BPM.
- **Voice leading**: on or off.

## Why
Terry's idea, after the HiChord pocket synth: an instrument you can just pick up and play chords on. Recording the
chords into Compose closes the loop: jam a progression, then write a bass or a lead over it.

## How to try it
- Hold L1 and press X (the picker shows "X Chords" under its tiles).
- Press and hold the D-pad and the face buttons: each tile shows its chord in this key. The chord playing is lit, and
  its name is shown large with its numeral and inversion.
- Hold R1 and press Right: the ring shows "7th" picked, and A/B/X/Y now play 7ths. Let go of R1: "7th" stays on (shown
  under CHANGE). Tap R1 on its own: plain chords again.
- L2: root position, 1st, 2nd inversion (turn Voice leading off in the settings first). R2 + Up/Down: the octave.
- Tap R2: the settings. Try Play mode "Arp up-down" or "Drone", and Sound "Guitar". Y on the settings plays chord I.
- Press Start, play four chords, press Start. In Compose, the options (R1) show Chords as "your own", with those four
  chords, one a bar. L2 in Compose takes the whole take back.

## Technical notes (for people and AIs)
- md-core gets a note-off: `md_note_tag(e, tag)` marks the next notes, and `md_release_tag(e, tag, tc)` fades them from
  the next sample. Each fades from the level it's at (an attack still rising stops there, so there's no click), with
  time constant tc, and ends after about seven of them. Notes of the tag that haven't started yet (a strum's later
  strings, an arpeggio's next notes) are dropped. The voice keeps the tag (`MdVoice.tag`); nothing else changes, so
  every existing test still matches.
- `md_player_play_at` (`md_player_play_now` at a chosen engine time) and `md_player_engine`.
- The app: `S_CHORDS` (screens.h) has no picker direction (`PICK_DX`/`PICK_DY` 0, 0). `go()` slides it in from above.
  The picker skips its tile and draws "X Chords" under the others, and X while L1 is held goes there. On Chords, R1
  reaches the screen (as on Compose and Band), every button's let-go goes to `scr_release`, and the D-pad's key
  repeats are left out (`scr_no_repeat`). The Select menu gets "Chord settings" there (`scr_chords_settings`).
- screens.c, "Chords (Build 5.9)":
  - `ch_make` builds a chord from the scale's seven notes and a change.
  - `ch_voice` voices it. The key's root sits between F3 and E4. Voice leading tries each inversion an octave up, down
    or level, and takes the one with the least movement from the last chord, kept near the chord's own place.
  - `ch_play` sends the notes on the press, as catch events through the band's path, under one tag. The last chord's
    tag is let go of (0.03 s).
  - `ch_tick` (in `scr_poll`, every frame) plans arpeggio and repeat notes 0.15 s ahead on the engine's clock, and lets
    go of a chord tapped for less than 0.1 s once it has sounded that long.
  - The radial (`draw_ch_radial`) is drawn over the screen like the picker: only presses choose, from the D-pad held
    (`ch_pick_dir`).
- Recording takes one `comp_keep()` at Start, so Compose's undo takes the whole take back. Then each chord goes into
  `CP.own[]`, with `CP.chords = OWN_CHORDS` and `CP.bars` the next of 1, 2, 4, 8 or 16; the leftover bars go round
  again. Compose's chords are only major or minor, so Am7 goes in as Am and Csus4 as C. A take with no chords leaves
  no undo step behind.
- The font gets a degree sign (code 21, `UI_DEG`) for vii°.
- `make shots` adds `chords`, `chords-radial`, `chords-settings`, `picker-chords`, `chords-large` and `chords-busy`
  (A# minor, acoustic, arp up-down, 9th locked on). Copies are in `handheld/app/pictures/build-5-9/`.
- `MD_PRESS` (the PC checks) can hold a button: `+Up` presses, `-Up` lets go.
- Built with the official OpenDingux toolchain (`opendingux-gcw0-toolchain.2022-09-22`): gcc 11.1, uClibc-ng 1.0.38
  and SDL 2.0.16, the same versions as Terry's firmware. It is linked against the toolchain's own SDL2. The toolchain's
  own `ld-uClibc` uses Ingenic-only instructions, so under QEMU use `-cpu XBurstR2`. The app's own code has none (it is
  built for plain mips32r2).

## Checked
- [x] `make test` (75/75) and `make test-api` (160/160, with two new checks: a held chord let go of fades and frees
  its voices, and letting go of another chord leaves this one sounding)
- [x] The app's own sound, recorded on a PC with buttons pressed by `MD_PRESS`:
  - chords tapped (they sound, then fade)
  - an arpeggio held for 2 s (it plays on until let go)
  - a drone (it keeps sounding after you let go, a new chord replaces it, and its own button again stops it)
  - recording 3 chords into Compose (4 bars); no sound gaps
- [x] `make shots`: no overlaps on the Chords screen, the radial, the settings or the picker, at every text size, and
  with long names (A#m9, Cm9b5, "Nylon fingerpicking", "Arp up-down")
- [x] The MIPS build's pictures under QEMU are byte for byte the same as the PC's
- [ ] On the RG280V: how quickly a chord starts after a press, the load with arps and 9ths, and how it feels

## Open questions
- The pentatonic scales and the blues use their parent scale's chords (major, or natural minor). Should the blues
  have dominant 7ths on I, IV and V instead?
- Chords plays through the band's part levels (Band's columns), so a part turned right down there is quiet here too.
  Should Chords have a level of its own?
- The settings last until the app closes. Should they be kept in `md-handheld.cfg`?
