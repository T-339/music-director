---
title: Music Director Lite, milestone M4 (Song, WAV, Help, first run)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-17
status: trying it
files: handheld/lite/song.c (new), handheld/lite/tips.c (new), handheld/lite/tools/check_first.py (new), handheld/lite/main.c, handheld/lite/screens.c, handheld/lite/pads.c, handheld/lite/compose.c, handheld/lite/lite.h, handheld/lite/Makefile, handheld/lite/tools/check_run.py, handheld/lite/README.md, handheld/lite/pictures/m4-*.png, handheld/lite/opk/md-lite.opk
idea-board: handheld/lite/planning/05-build-plan.md (M4), 04-brief.md (core loop step 5, Help, first run), 06-look-motion-sound.md (Song, WAV)
---

## What changed
A Song tab: the recorded song as rows (A, B...), each with a stripe per pad split into its parts' colours; Start plays
it, A plays from a part, X twice takes a part out. Its last row, Make WAV, makes the song into a 32 kHz 16-bit stereo
WAV in the Music folder, after checking there is room, with the percentage and a waveform drawing in about once a
second; B cancels it and leaves no file; Y plays the WAV back. Help is finished: this screen's buttons and settings,
Save, New song, Open, Motion, First-run tips, Sleep, Quit and the credits. First-run cards slide up for each step of
the brief's path and are shown once.

## Why
M4 of the Lite build plan: the last step of the core loop (a WAV to keep and share), the Help the brief asks for,
and a first run that leads a newcomer from the band to a WAV.

## How to try it
Copy `handheld/lite/opk/md-lite.opk` into Apps on the RG280V. See "Trying M4 on the RG280V" in
`handheld/lite/README.md`.

## Technical notes (for people and AIs)
- md-core unchanged. The WAV is made on its own thread at the lowest priority from a copy of the saved song
  (`md_song_load`, `md_create(32000)`, `md_set_output(e, 1, 0)` for the handheld's own last stage, `md_player_song`,
  `md_render`, `md_output`): the song's bars plus 0.12 s and 2.5 s to die away. It is written to `lite-NNN.wav.part`,
  fsynced and renamed; cancelled or failed, the `.part` is removed. Only the main thread changes its state.
- Song rows come from `md_song_cell_rows` / `md_song_cell_grid`; a row's parts are found from the pad holding that
  catch (`pads_parts_of`, the nth pad of that name for the nth row), as md-core gives a row one colour only.
- Settings (`md-lite-settings.txt` in the home folder): motion, the first-run step and the side cards seen.
- Sleep writes "mem" to /sys/power/state on the RG280V build only (MD_SLEEP_FILE for tests); the song is saved first.
- MD_PRESS: `wav` waits until the WAV is made, `shot` takes a picture while something moves. MD_TIPS=0/1,
  MD_WAV_PACE=n (seconds of sound a second, for the cancel test).
- `make test-first` (in `make test`): the first run as a newcomer, cards on, to a valid WAV, cancelling one first.
- A mismatch between drawing only the changed areas and drawing it whole now logs where it is.

## Checked
- [x] Build 6.5 untouched (`handheld/app`, `handheld/core`): `make test` 75/75 and `make test-api` 193/193 on the PC
      and with the MIPS md_render and md_song_test under QEMU (`-cpu XBurstR2`); the app's desktop and OPK build
- [x] Lite `make test` under ASan and UBSan: 105 pictures, no reports, the WAV valid; the saved song loads with
      `md_song_load` (2 pads, 1 song part)
- [x] Lite `make test-first`: all 9 cards in order, the cancelled WAV left nothing, `Music/lite-001.wav` valid
      (RIFF/WAVE, PCM, 32 kHz, 16-bit stereo, sizes match, not silent)
- [x] Lite `make test-qemu`: the 105 pictures byte for byte the PC's
- [x] OPK 8.0 MB holds only md-lite, default.gcw0.desktop, icon.png and md-lite.pack: no personal data, no firmware
- [ ] Terry on the RG280V: how long a WAV takes, the sound while it's made, Sleep and waking
- [ ] No console errors / `tools/smoke.py` (the web app wasn't changed)

## Open questions
- The WAV's samples differ slightly between the PC and RG280V builds (floating point); the pictures are the same.
- The first-run cards cover the bottom row of pads and the end of the Song panel's text while they show.
