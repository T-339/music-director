---
title: Music Director Lite, milestone M3 (Pads and the song)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-17
status: trying it
files: handheld/lite/pads.c (new), handheld/lite/tools/load_check.c (new), handheld/lite/main.c, handheld/lite/screens.c, handheld/lite/compose.c, handheld/lite/lite.h, handheld/lite/Makefile, handheld/lite/tools/check_run.py, handheld/lite/README.md, handheld/lite/pictures/m3-*.png, handheld/lite/pictures/m2-help-compose*.png, handheld/lite/opk/md-lite.opk
idea-board: handheld/lite/planning/05-build-plan.md (M3), 04-brief.md (core loop steps 3 and 4), 06-look-motion-sound.md (Pads, Recording)
---

## What changed
A new Pads tab: A on an empty pad puts the catch Compose shows there, with only the parts you kept, as the pad's own
copy. A starts and stops a pad on the bar, Y at once, X clears it (twice). Playing pads breathe and show their loop
going round; a waiting pad blinks; a new pad drops in. L1 on Pads records the song: a 4-3-2-1 count-in, a red border
pulsing each bar, and L1 again keeps the take as the song's next part. The song now saves itself, in the phone's
backup format, and opens again next time.

## Why
M3 of the Lite build plan: steps 3 and 4 of the core loop (pads from the kept parts, then playing them into a song),
and the autosave the brief asks for, so the song survives a power cut and opens in the full app.

## How to try it
Copy `handheld/lite/opk/md-lite.opk` into Apps on the RG280V. See "Trying M3 on the RG280V" in
`handheld/lite/README.md`.

## Technical notes (for people and AIs)
- md-core unchanged. A pad: `md_song_put_on_pad`, moved to the pad picked (`md_song_swap_pads`), then
  `md_song_pad_overwrite` with Compose's notes for the kept parts only, so the pad gets a copy ("<name> (edited)"),
  then `md_song_delete_catch` on the copy (it stays in the backup for the pad, off the shelf, so Compose doesn't list
  it). Turnaround off (`md_song_set_turn` 0). Lite's new song has launch timing "bar" and the drum arrangement off,
  and `md_song_set_rec_loops(0)` (record until stopped).
- Recording: `md_player_record(section)` armed during the count-in bar (or at once with nothing playing: it waits for
  a pad), finished with `md_player_record_take` / `md_song_take_prepare` (without the lock) / `md_song_take_commit`.
  Each take goes in the next free section letter, which joins the song line.
- Saving (`main.c`, following the full app's `save_song`): `md_song_set_band`, then `md_song_save` from the text as
  loaded or last saved, written to `<file>.part`, fsync, rename; `md_song_saved`. File:
  `music-director-lite-N.json` in the home folder (the newest is opened at start). Not while recording.
- Pictures: the PC and QEMU builds must record the same take, but QEMU's music clock runs slower than the wall clock.
  So MD_PRESS has `bars:x`: wait until the music is x bars on from the start of the bar playing.
- `load-check` (tools/load_check.c, md-core only) opens the saved song with `md_song_load` as the full app does and
  checks 2 pads and 1 song part; `make test` runs it.
- Timing log: `Pads`, `Pads count-in`, `Pads recording`.

## Checked
- [x] Build 6.5 untouched (`handheld/app`, `handheld/core`): `make test` and `make test-api` on the PC and with the
      MIPS md_render and md_song_test under QEMU (`-cpu XBurstR2`); the app's desktop and OPK builds compile
- [x] Lite `make test` under ASan and UBSan: 90 pictures, no reports; pad 1 has 5 parts, pad 2 only the drums; song
      part A, 2 bars; the saved song loads with `md_song_load` (2 pads, 1 song part)
- [x] Lite `make test-qemu`: the 90 pictures byte for byte the PC's
- [x] OPK 7.9 MB holds only md-lite, default.gcw0.desktop, icon.png and md-lite.pack: no personal data, no firmware
- [ ] Terry on the RG280V: pads and recording by ear, the timing log with pads breathing
- [ ] No console errors / `tools/smoke.py` (the web app wasn't changed)

## Open questions
- Compose edits are saved only once the catch is on a pad (md-core keeps a catch as caught; a copy is made for a pad).
- The count-in picture isn't in the test's pictures (it moves); it shows on the device.
