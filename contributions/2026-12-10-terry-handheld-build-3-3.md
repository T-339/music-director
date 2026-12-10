---
title: Handheld MD Build 3.3 - Fit on Pads, and composing on the face buttons
who: T-339
ai: Claude Code
date: 2026-12-10
status: trying it
files: handheld/core/md_song.c, handheld/core/md_song.h, handheld/app/screens.c, handheld/app/screens.h, handheld/app/main.c, handheld/app/app.h, handheld/app/opk/default.gcw0.desktop, handheld/tools/md_song_test.c, handheld/tools/fit_run.c, handheld/tools/fit_check.js, handheld/tools/fit_ops_demo.json, handheld/tools/save_check.js, handheld/app/README.md, handheld/core/README.md, handheld/BRIEFING.md
idea-board:
---

## What changed
On the handheld's Pads, a pad's settings now have "Make it fit another pad" and "Put the original back", as on the
phone. The Compose screen is real: notes go in a step at a time on the face buttons (bass, lead and drums), it plays
round, and "Save to a free pad" makes it a catch the phone can load.

## Why
Terry asked for Fit on the handheld's pads and a start on composing (the BRIEFING's step entry on the face buttons).

## How to try it
1. Copy `handheld/app/md-app.opk` into the RG280V's Apps folder and start **MD Build 3.3**.
2. Pads: X on a pad, then "Make it fit another pad". Left/Right picks the pad to fit to; the pad plays the fitted
   version straight away. Change the options with Left/Right, then "Keep it on pad n" or "Put it on a free pad".
3. Compose (L1, then Right): B, Y, X, A put the notes of the bar's chord on the timeline, lowest first. R1 for the
   part (bass, lead, drums), chords, length and "Save to a free pad". Start plays it.
4. Save (Select, "Save changes") and load the backup on the phone: the fitted and composed catches are on the shelf.

## Technical notes (for people and AIs)
- md-core does Fit as `js/21-fit.js` (buildFit, fitSound with fitSpace, the per-kind nudging and the loop's join).
  `md_song_fit`, `md_song_fit_set`, `md_song_fit_end`, `md_song_fit_info`, `md_song_fitted_from`,
  `md_song_put_original_back`. The fitted catch carries `fitFrom` and `fitOrig` as on the phone.
- Catches made on the handheld are kept after the backup's own (catch numbers stay stable while the app runs) and
  are saved on the front of the shelf, newest first, as the phone unshifts them. The shelf is now saved by id.
- Composing: `md_song_scratch` (a catch to listen to, `md_player_listen(p, MD_SCRATCH)`), `md_song_add_catch`,
  `md_song_pad_chord`, `md_player_play_now`. A composed catch is written in the phone's sketch shapes (bass `style`,
  lead `inst`, drums `kit`).
- `tools/fit_check.js` runs Fit steps in the phone app and compares with `tools/fit_run.c`; `save_check.js` now
  matches catches by id and accepts new catches on the front of the shelf.
- R1 is no longer swallowed by the app on the Compose screen (it opens Compose's options).

## Checked
- [x] md_song_test: all checks pass on the demo backups and Terry's backup, on the PC, under ASan/UBSan, and as a
      MIPS build under QEMU
- [x] Fit: the phone app and md-core make the same catches and pads (demo and Terry's backup); PC and MIPS builds the same
- [x] The app driven on the PC and under QEMU (MIPS, Terry's backup): composing, Fit, saving; no sound gaps; ASan clean
- [x] The phone app loads the saved backups (phone_load_check.js); save_check.js finds only allowed changes
- [ ] On the RG280V itself (Terry)

## Open questions
- The phone's Fit sheet stops with an error if a pad plays a layer its catch doesn't have (a demo-only case); the
  handheld doesn't. Worth a small fix on the phone.
- Composing is a first step: say what else it needs (more bars, ties, velocity, more instruments, copying a bar).
