---
title: Full app Build 6.6 step 3, the better instruments (one sound pack, every sound levelled)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-17
status: trying it
files: handheld/tools/make_lite_pack.py, handheld/app/sounds/levels.json, handheld/app/Makefile, handheld/app/main.c, handheld/app/screens.c, handheld/app/README.md, CREDITS.md
idea-board:
---

## What changed
The full app's sound pack is now `md-full.pack`: all 141 GeneralUser GS sounds it had, with Lite's five new
recordings in place of the old grand piano, finger bass, strings, brass and marimba, and every sound brought to the
same loudness (-20 LUFS). Settings has a new row, "Sound credits", with the recordings' credits (the Salamander
piano's CC BY 3.0 among them).

## Why
Terry is going back to the full app and wants Lite's better instruments in it, with every sound levelled. The full
app has no Help page, so the credits went on Settings.

## How to try it
1. Open a song with a piano part, or put "Grand Piano" on a part on Band, and play: the synth stand-in plays for the
   first few seconds while the piano gets ready, then the new piano.
2. Try "Fast Strings", "Brass Section", "Finger Bass" and "Marimba" the same way, and switch between sounds: their
   loudness should stay about the same.
3. Settings, down to "Sound credits", A. A or B closes it.

## Technical notes (for people and AIs)
- `make_lite_pack.py full GM_PACK LITE_PACK LEVELS OUT` reads both MDGM packs and copies the recordings as they are
  (nothing decoded again): every preset from `build/md-gm.pack`, programs 0, 12, 33, 48 and 61 (bank 0) from
  `lite/sounds/md-lite.pack`, then each sound's level from LEVELS added to its zones' attenuation. A sample's offset
  in an MDGM pack counts from the file's start.
- `levels-all PACK MD_RENDER LEVELS` measures every sound with Lite's test phrase (md_render, ffmpeg's EBU R128
  meter). Four rounds of build and measure brought all 141 within 0.5 dB of -20 LUFS (`app/sounds/levels.json`,
  kept in the repository; `make levels` in handheld/app measures again).
- Six zones in GeneralUser GS (applause; the SFX kit's and kit 127's effects) carry a key tracking of 65546 cents a
  key, a misread 10: their high notes played thousands of times too fast, as full-scale noise. `full` puts them
  right. The phone's sounds and `md-gm.pack` are unchanged, so `make test` still compares with the phone's sounds.
- `app/Makefile` builds `../build/md-full.pack` and puts it in the OPK; `open_gm` looks for md-full.pack next to the
  program, then md-gm.pack. `MD_SOUND_CHECK=1` (ported from Lite, over all 141) plays each sound once at the start
  and quits with 3 if one is silent or missing.
- Size: the pack is 15.4 MB (8.4 before). Memory with every sound ready: 84.7 MB (31.7 before); a song gets ready
  only what it uses. The new piano is 40 MB once ready (120 recordings, as in Lite): Terry's song now takes 42 MB of
  sounds against 4 MB, got ready in 19 s under the MIPS emulator (6 s before).

## Checked
- [x] In handheld/: `make test` 75/75, `make test-api` 210/210, `make test-fx` 52/52, on the PC and under QEMU;
      md_song_test on a copy of Terry's song 211/211 (PC and QEMU), the copy unchanged
- [x] The sound check: 141 of 141 sounds play; the loudest phrases peak under 0 dBFS after levelling
- [x] The full app builds for the PC and the RG280V; its 142 pictures under QEMU match the PC's (the usual differences only)
- [x] Under the memory checker, no errors: the sound check over the new pack, the credits opened and closed, pads
      and the song played while the piano got ready
- [x] Songs saved with effects (step 2's) still open on the phone; old songs still load
- [x] The OPK holds only the app, the desktop file, the icon and the sound pack

## Open questions
- How long the new piano takes to get ready on the RG280V itself: `md-app.log` says ("sampled sounds: N ready, ...").
