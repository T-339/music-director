---
title: Handheld MD Build 3.2 - the grid for editing single pads in a section's bars
who: T-339
ai: Claude Code
date: 2026-12-10
status: trying it
files: handheld/core/md_song.c, handheld/core/md_song.h, handheld/app/screens.c, handheld/app/main.c, handheld/app/opk/default.gcw0.desktop, handheld/tools/md_song_test.c, handheld/tools/cell_run.c, handheld/tools/cell_check.js, handheld/tools/cell_ops_demo.json, handheld/tools/save_check.js, handheld/app/README.md, handheld/core/README.md, handheld/BRIEFING.md
idea-board:
---

## What changed
The handheld now has the phone's grid for a section: a row for each pad that played and a column for each bar.
Cells can be picked one at a time or a row at a time, then deleted, filled with their row's pad, swapped for
another pad, or made turnarounds, and the last change undone. It's saved into the backup the phone loads.

Also fixed: a take recorded with a pad playing all its catch's kept layers copied the layers the backup listed as
kept, not the ones changed on the handheld since.

## Why
Terry asked for the phone's cell editor after Build 3.1. It was the last part of the phone's Song tab the handheld
didn't have.

## How to try it
1. Copy `md-app.opk` into Apps on the RG280V and start **MD Build 3.2**.
2. Song: Down to a section, X, Down to "Edit pads bar by bar", A.
3. Move with the D-pad (L2/R2 jump 8 bars). A picks a cell, Y picks the whole row.
4. X: Delete them, Add the pad to empty bars, Swap for a pad…, Make a turnaround, Clear the picks, Undo the last
   change. Start plays the section from the picked bar.
5. Quit (it saves), copy `music-director-backup-handheld.json` to the phone and load it with "Load a backup file…".

## Technical notes (for people and AIs)
- md-core mirrors `js/31-song-edit.js`: rows are `songRows` (the drum machine, or catch id and lane, in the order the
  bars first use them); a cell is the first entry in the bar with that row's key. `md_song_cells_delete` filters it
  out; `_add` copies the row's first entry anywhere in the section, drops `turn`, and sets `off` by `carryOff`;
  `_swap` makes one `snapClip` of the pad's catch (its lane, or its kept layers now) in `sec.clips` and writes
  `{pad, fx, snd, clipId, src, lane, off, turn?}`; `_turn` sets `turn: true` on all, or deletes it if all had it.
- Undo (`SONG_UNDO`): `md_song_cells_mark` copies the section's `bars` and `clips` (and md-core's own bars) without the
  sound lock, before each edit; `md_song_cells_undo` puts them back. Unlike the phone, recording into the section or
  changing its bars another way forgets the undo, so it can't bring back bars that have gone with their takes.
- A swap adds a catch copy to md-core's list of catches (under the lock); an undone swap's copy stays in memory
  unused but leaves the backup.
- `kept_lanes` (the catch's kept layers as the handheld has them) is now used for takes too (`add_take`).
- `tools/cell_check.js` does a list of edits in the phone app itself (picking cells in `CELLSEL` and pressing its
  buttons) and compares the songs with what `tools/cell_run.c` made with md-core, the new copies' random ids numbered
  in order.

## Checked
- [x] cell_check: the phone app and md-core make the same sections from 17 edits on the demo backup and 11 on Terry's
  (delete, add, turnarounds on and off, swaps with and without a pad's own sounds and after a layer is dropped, the
  drum machine's row, undo)
- [x] md_song_test: 97 checks on the demo backup and 95 on Terry's (edits while the section plays, undo putting the
  grid back exactly, undo forgotten after repeating a bar, a take after dropping a layer), under the memory checker,
  and on the RG280V's C library in the emulator; cell_run there makes the same song
- [x] The desktop app under the memory checker: delete, add, swap, turnaround, undo and delete-a-row while the
  section loops; save_check and phone_load_check on the save; frames reviewed
- [x] The RG280V build in the emulator: the grid's edits, save, the short quit path
- [ ] On the RG280V itself (Terry)

## Open questions
- None yet.
