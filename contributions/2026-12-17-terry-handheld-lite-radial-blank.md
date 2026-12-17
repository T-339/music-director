---
title: Music Director Lite FX.1, the screens around the middle and a blank piece
who: terry
ai: Claude Code
date: 2026-12-17
status: ready
files: handheld/lite/screens.c, handheld/lite/compose.c, handheld/lite/pads.c, handheld/lite/song.c, handheld/lite/tips.c, handheld/lite/lite.h, handheld/lite/Makefile, handheld/lite/tools/check_run.py, handheld/lite/tools/check_first.py, handheld/lite/README.md, handheld/lite/HOW_IT_WORKS.md, handheld/lite/CHECKLIST.md, handheld/lite/pictures/, handheld/lite/opk/md-lite.opk, handheld/core/md_song.c, handheld/core/md_song.h, handheld/core/README.md, handheld/tools/md_song_test.c
idea-board:
---

## What changed
In Lite, holding L1 now shows the five screens around the middle of the screen; press a direction and let go to
go there, or tap L1 to go back. Catching and recording moved to R1, and a Chords take uses Start. Compose has a
blank piece again (Left past the newest catch): pick 1 to 16 bars, A makes it, then write every part from nothing.
Notes written in Compose are now saved with the song.

## Why
Terry missed the full app's blank compose page and its screen picker. The tab strip is gone and the picker works
like the full app's, each screen where its D-pad direction points.

## How to try it
1. Put `handheld/lite/opk/md-lite.opk` in **Apps** on a spare card and start Music Director Lite.
2. Hold **L1**: the screens show. Press **Left**, let go: Chords. Tap **L1**: back to Band.
3. **R1** catches. Hold **L1**, **Right**: Compose. Up to the name, **Left** until "New blank piece", **Up** for
   8 bars, **A**. On Drums, **A**, then **B** (kick), Right twice, **Y** (snare). **R1 + B** back.
4. Quit through Help and start Lite again: Blank 1 still has its notes.

## Technical notes (for people and AIs)
- Radial picker in `lite/screens.c` (`rad_press`, `rad_release`, `rad_draw`): shown 0.15 s after L1 goes down or
  at once on a direction; a release under 0.3 s with no direction goes back to the last screen. L2/R2 still step.
- R1: catch on Band and Compose's rows, record on Pads (or stop recording from other screens). R1 held on Chords
  and in Compose's notes is as before. Chords: Start records, stops and keeps a take; R1 + Start starts a new one.
- Blank piece: `make_blank` in `lite/compose.c` writes a catch object (bars, key, scale, bpm, a chord a bar,
  empty layers, all kept) and adds it with `md_song_add_catch`.
- New md-core call `md_song_set_catch_notes`: the catch's layers, kept layers and loop are rewritten in place
  (same id, name, sounds and effects) and saved through `patch_clip` (`notes_set`). Compose calls it after each
  edit, reads the notes back and remaps the undo copies' note places (`keep_edits`).
- Scripted test: 153 pictures (was 139), first run 70 (was 57), and `check_run.py` checks Blank 1's notes are in
  the saved song.

## Checked
- [x] `make test` 75 of 75, `make test-api` 205 of 205 (PC and QEMU, 12 new checks for rewritten notes), `make test-fx` 49 of 49 (PC and QEMU)
- [x] Lite `make test` under ASan (153 pictures) and the first run (70 pictures, every card done, to a WAV)
- [x] `make test-qemu`: 153 of 153 pictures the same as the PC's
- [x] The saved song (with the blank piece and its notes) loads in the phone app (`phone_load_check.js`) and in md-core (`load-check`); the full app builds (PC and RG280V)
- [x] Old saved catches, pads and songs still load
- [ ] HANDOVER.md: not changed (the handheld has its own docs)

## Open questions
- Is holding L1 quick enough on the device, and does anything miss L1 now that it changes screen?
- The Help page on Compose doesn't mention the blank piece (its button list is full).
