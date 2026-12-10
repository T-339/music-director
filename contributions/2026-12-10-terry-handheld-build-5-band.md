---
title: Handheld Build 5 - the band (Phase 3)
who: T-339
ai: Claude Code
date: 2026-12-10
status: trying it
files: handheld/core/md_band.c, handheld/core/md_band.h, handheld/core/md_engine.c, handheld/core/md_core.h, handheld/core/md_internal.h, handheld/core/md_song.c, handheld/core/md_song.h, handheld/app/screens.c, handheld/app/main.c, handheld/tools/md_play.c, handheld/tools/web_song.js, handheld/app/README.md, handheld/core/README.md, handheld/BRIEFING.md
idea-board:
---

## What changed
The handheld's Band screen now plays the phone's band. It follows your song's key, tempo and instruments, and the
band brain arranges it as it plays. You set the energy, groove, feel, fills and each part's level, and R2 catches
the last bars it played, as the phone's Catch button does.

## Why
Phase 3 of the handheld plan: "Start the band" on the handheld, so it can jam and catch ideas without the phone.

## How to try it
1. Copy `md-app.opk` into Apps and start **MD Build 5**.
2. Hold L1, pick **Band**, press **Start**. Change the energy with Left/Right (or Y for the next step).
3. Press **R2** to catch the last 4 bars (L2 changes the length). It goes on the shelf, and on the first empty pad.
4. Save (Select) and load the backup on the phone: the catch is there.

## Technical notes (for people and AIs)
- `core/md_band.c` ports `js/02-composer.js`, `js/03-brain.js` and the catch from `js/05-capture.js`, step by
  step, with the same random choices and the same lead order (by name, then the song's own lead list).
- The engine gained the band layers' channel strips (`md_set_layer_fx`, from the backup's `layFx`) and a note's pan
  (`md_note_pan`, for the arpeggio's left and right).
- `md_play -what band -energy X [-brain 0] [-log] [-catch N file.json]` and `web_song.js --what band --energy X`
  play the band on each side, for comparing.
- Catches made on the handheld are saved as the phone's own catches (`saved: true`) and the backup's band settings
  are not changed.

## Checked
- [x] Note counts and sound against the web app in Chromium on Terry's backup: the same notes where chance isn't
      involved, the sound within about 1 dB overall and part by part
- [x] `md_song_test` on Terry's backup (115 of 115) and the demo (114 of 114)
- [x] The app on a PC: band started, caught, part alone, parts off, energy changes; no sound gaps; saved
- [x] The saved backup loads on the phone (`phone_load_check.js`) and changes only what it should (`save_check.js`)
- [x] Clean under ASan and UBSan (md_play, md_song_test and the app); the MIPS build gives the same sound under QEMU
- [ ] On the handheld: the band's share of the chip, and how it sounds

## Open questions
- The phone's General MIDI leads and guitar tone play as the synth lead here. Worth adding a few of those sounds?
- At low energy (only the kick left) the drums are about 3 dB quieter than on the phone. The phone seems to keep
  the drum layer stereo after the hats stop; worth matching, or leave it?
- Should band settings changed on the handheld be saved into the backup for the phone?
