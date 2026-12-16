---
title: Handheld Build 6.5, master without the drums (Drums under the song on/off), quantise in Compose and Edit notes
who: Terry (T-339)
ai: Claude Code
date: 2026-12-16
status: trying it
files: handheld/app/screens.c, handheld/app/main.c, handheld/app/README.md, handheld/app/opk/default.gcw0.desktop, handheld/core/md_song.c, handheld/core/md_song.h, handheld/core/README.md, handheld/tools/md_song_test.c, handheld/BATCH.md, handheld/BRIEFING.md
idea-board:
---

## What changed
Terry's two batch items, in one build:
- **Master** has a **Drums under the song** row, on or off. Off takes out the drum part the drum machine plays under
  the song (with its intro bar and ending), for playing the song and for a mastered copy. Drums recorded into a
  section from the drum machine still play.
- **Compose** and **Edit notes** have **Quantise** in their options (R1): pick a range of bars, a grid, and a few
  choices, then A. Every note starting in the range is pulled into time. L2 undoes it.

## Why
- Terry wanted to master a song without the drum machine coming in.
- Notes played in by hand land a little early or late; quantise tidies them in one go.

## How to try it
1. **Drums under the song**: Song, L2 for Master, down to "Drums under the song", Left/Right or A to turn it off.
   Play the song: the drum intro bar and ending are gone, and so is the drum part under any section with no drums
   of its own. Save a mastered copy: its name ends "no drums". Turn it back on: it's heard from the next play.
2. **Quantise**: Compose (or a pad, X, Edit notes), R1, down to Quantise, A.
   - From bar and To bar: Compose starts with the whole piece, Edit notes with the loop's bars.
   - Grid: 1/8, 1/4, 1/2 bar or a bar.
   - Strength: all the way, or halfway (keeps some feel).
   - Lengths: as they are, or to the grid.
   - Drums: quantised too, or left as they are (for shuffles and flams).
   - A on **Quantise now**. The message says how many notes moved. L2 undoes it.

## Technical notes (for people and AIs)
- md-core: `md_song_drums_on`, `md_song_set_drums_on` (saved as `drums.on`). The drum part is planned when the song
  starts (`drum_plan` in `play_list`), so off is heard at once and on from the next play.
- screens.c: pop 19 (`QZ`, `q_open`, `q_snap`, `q_apply`, `q_run`, `draw_q_pop`, `press_q_pop`), reached from
  `CO_QUANT` (Compose options) and `EO_QUANT` (Edit notes options). It works on Compose's notes (`CNote`) or a catch's
  notes (`MdNote`). Two notes of one melody part landing on one step keep the one that was nearer; Pad chords and
  drums stack, and a catch's notes only lose a note of the same pitch. Undo goes through `comp_keep` / `ed_keep`.
- Master: `MS_DRUMS` row; a mastered copy's name gets " no drums" when off.
- md_song_test: the drums meter with the drum part on and off, the song's bars without the intro and ending, and the
  setting saved and loaded.

## Checked
- [x] `make test` 75/75, `make test-api` 193/193 (the demo's drums meter 0.612 to 0.000 with the drums off; 28 bars to 24)
- [x] md_song_test on a copy of Terry's song 194/194 (119 bars to 117; its sections' own drums play on), copy unchanged
- [x] The phone's code loads a save with `drums.on` false (no page errors)
- [x] Under ASan, no errors: Master's switch; Compose quantise to 1/4 (bass on steps 0, 3, 5, 7 to beats: 3 moved,
      1 doubled up taken out), again ("Already in time"), undone with L2; Edit notes quantised to a bar with lengths
- [x] The MIPS build's pictures under QEMU match the PC's (but for the backup's file name and Home); the OPK has no
      backup in it
- [x] HANDOVER.md: not changed (the handheld's own README and BRIEFING cover it)

## Open questions
- On Terry's song, sections A and B both have drums recorded from the drum machine, so turning the switch off only
  takes out the intro bar and the ending. Should off also have a choice to mute the sections' recorded drums?
  **Terry (16 December):** no, on/off is fine.
- Is "drums quantised too" the right start, or should drums be left alone unless asked?
  **Terry (16 December):** drums quantised too is right.
