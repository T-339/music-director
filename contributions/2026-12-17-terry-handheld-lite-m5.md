---
title: Music Director Lite, milestone M5 (a newcomer's first run, and polish)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-17
status: trying it
files: handheld/lite/CHECKLIST.md (new), handheld/lite/HOW_IT_WORKS.md (new), handheld/lite/tips.c, handheld/lite/screens.c, handheld/lite/lite.h, handheld/lite/Makefile, handheld/lite/tools/check_first.py, handheld/lite/README.md, handheld/lite/pictures/m5-*.png, handheld/lite/opk/md-lite.opk
idea-board: handheld/lite/planning/05-build-plan.md (M5), 04-brief.md (first run)
---

## What changed
The first-run cards now point the way when you're on another screen ("Your next step is on Band. R2 to go there."),
and the second pad's card says to move to an empty pad first. A one-page newcomer checklist and a one-page
"how it works" for Terry. A rare picture-test fault on Chords fixed.

## Why
M5 of the Lite build plan: a newcomer's scripted first run to a WAV, every screen looked at, and what tripped it fixed.
On Song, the Pads card said "A on an empty pad", where A makes a WAV; on Pads, A on pad 1 (still picked) would start
it rather than make a second pad.

## How to try it
Copy `handheld/lite/opk/md-lite.opk` into Apps on the RG280V, delete `md-lite-settings.txt` from Home, and hand it to
a friend with `handheld/lite/CHECKLIST.md`.

## Technical notes (for people and AIs)
- md-core unchanged. Each step's card has the tabs it belongs on (`HOME` in tips.c); elsewhere the card names the
  nearest of them and L2 or R2.
- The chord bloom and ripple on Chords: when the animation ends, its area is drawn once more, so a slow tick (ASan
  under load) can't leave a picture a frame short of the end (the drawing-only-changed-areas check caught it once).
- The first-run test also goes to Chords first (its card, then the away card), and opens Help on Pads and on Song.
- Motion's calm switch stays at about 75% sound load until the device timing log comes back.

## Checked
- [x] Build 6.5 untouched (`handheld/app`, `handheld/core`): `make test` 75/75 and `make test-api` 193/193 on the PC
      and with the MIPS md_render and md_song_test under QEMU (`-cpu XBurstR2`); the app's desktop and OPK build
- [x] Lite `make test` under ASan and UBSan: 105 pictures, no reports, the WAV valid, the saved song loads
- [x] Lite `make test-first` (the newcomer run): all 9 cards in order, the cancelled WAV left nothing,
      `Music/lite-001.wav` valid (RIFF/WAVE, PCM, 32 kHz, 16-bit stereo, sizes match, not silent)
- [x] Lite `make test-qemu`: the 105 pictures byte for byte the PC's
- [x] Every screen looked at as the device shows it (640 x 480 `-view` copies): Band, Chords, Compose, Pads, Song,
      making and cancelling a WAV, Help on each tab, Help's Open, the cards
- [x] OPK 8.0 MB holds only md-lite, default.gcw0.desktop, icon.png and md-lite.pack: no personal data, no firmware
- [ ] A friend on the RG280V with CHECKLIST.md; Terry's timing log for the calm switch
- [ ] No console errors / `tools/smoke.py` (the web app wasn't changed)

## Open questions
- The cards cover the bottom row of pads while they show.
- Help's Open also offers the song already open.
