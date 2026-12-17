---
title: Full app Build 6.6 step 2, the Effects page (from Edit pad, Compose and Edit notes)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-17
status: trying it
files: handheld/app/effects.c, handheld/app/effects.h, handheld/app/screens.c, handheld/app/main.c, handheld/app/Makefile, handheld/app/README.md, handheld/core/md_song.c, handheld/core/md_song.h, handheld/core/README.md, handheld/tools/md_song_test.c
idea-board:
---

## What changed
The full app has Lite's Effects page: up to 4 effects on each part, 30 to choose from (Subtle, Classic or Wild to
start), each with a small moving picture, and a panel with the sound's load and the live limit. It opens from Edit pad
("Effects", beside "Notes") and from the options in Compose and Edit notes ("Effects", under "Sound" / "Layer").

## Why
Terry is going back to the full app and wants Lite's effects in it. Terry chose: a pad's effects are that pad's own,
and the page opens from both Edit pad and Compose.

## How to try it
1. Pads, pick a pad, X (Edit pad), down to the buttons, right to "Effects", A.
2. A on slot 1: the list. Up/Down to an effect, Left/Right for Subtle, Classic or Wild, A.
3. L2/R2 turn the effect's main setting; Left/Right picks its second or third setting first. Y hears the part alone
   through its effects (Y again stops). X takes an effect away. Up to the top row: Left/Right changes part, L2/R2 its
   level. B goes back.
4. The first change on a pad that shares its catch gives the pad its own copy ("... (edited)"): the other pads keep
   theirs. "Put original back" on Edit pad still returns the pad to the original.
5. Compose: R1, "Effects", A: the same page for the part being written. "Save to a free pad" keeps the effects with it.
6. Edit notes: R1, "Effects": changed there, written with the notes by "Write over pad N".

## Technical notes (for people and AIs)
- effects.c is lite/effects.c ported: the pictures are the same code; the buttons follow the full app's knob pages
  (the D-pad picks, L2/R2 turn, held to keep turning) instead of Lite's R1-held settings; no Volume keys. What it works
  on comes from screens.c (`scr_fx_get`, `scr_fx_set`, `scr_fx_hear`... in effects.h), as pop 20 over Pads or Compose.
- A pad's own: `fx_pad_own` uses `md_song_pad_overwrite` with the catch's own notes and loop, unless the pad already
  plays a copy no other pad plays (`md_song_fitted_from` >= 0). Not while recording, nor while Edit notes has unsaved
  changes on that pad.
- Compose (`CP.fx`) and Edit notes (`ED.fx`) keep each part's chain until saved; they're heard by putting them on the
  composition being listened to: md-core's `md_song_set_catch_fx` / `md_song_catch_fx` now take `MD_SCRATCH` (never
  saved; md_song_test checks it). "Start from a catch" brings the catch's effects in; "Start again" clears them.
- Edit pad has seven buttons now (the short names when the long ones don't fit). Compose's options gain a row (CO_FX)
  and Edit notes' (EO_FX): the pictures' key lists in main.c moved to match, and 7 new pictures cover the page.

## Checked
- [x] In handheld/: `make test` 75/75, `make test-api` 210/210, `make test-fx` 52/52, on the PC and under QEMU;
      md_song_test on a copy of Terry's song 211/211 (PC and QEMU), the copy unchanged
- [x] The full app builds for the PC and the RG280V; its 141 pictures under QEMU match the PC's (the usual differences only)
- [x] Under the memory checker, no errors: pad 2's arp given a chorus (pad 2 got its own copy; pads 3 and 4, with the
      same catch, kept theirs), a setting turned, heard alone, an echo added and taken away, the level changed; a
      composition's arp given a drive, heard alone, saved (its catch has the drive); Edit notes on pad 1 given a hall,
      written over the pad (its new catch has the hall), opened again (the hall still there), L1 away with the page open
- [x] Those three saves open on the phone with no page errors
- [x] The OPK holds only the app, the desktop file, the icon and the sound pack

## Open questions
- Lite let the Volume keys set the part's level; it isn't known whether the RG280V sends them, so they're left out here.
