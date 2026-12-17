---
title: Full app Build 6.6 step 1, Lite's effects switched on (songs from Lite play with their effects)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-17
status: trying it
files: handheld/app/main.c, handheld/app/README.md, handheld/app/opk/default.gcw0.desktop, handheld/tools/md_song_test.c
idea-board:
---

## What changed
The full app now plays the effects that Music Director Lite puts on a catch's parts (up to four on each part). A song
made in Lite plays here with its effects. The page to set them comes in step 2.

## Why
Terry is going back to the full app and wants Lite's effects and instruments in it (handheld/app/FROM-LITE.md).

## How to try it
Copy a song saved by Lite into Home as the backup, start MD Build 6.6, play its pads and the song: the parts have
their effects.

## Technical notes (for people and AIs)
- `fx_on` in app/main.c: `md_fx_reserve` (about 17 MB, once) and `md_fx_limit(MD_FX_LIVE_LIMIT)` on the live engine,
  at start-up and in the scripted pictures run. If the memory can't be had, the log says the parts play dry.
- The mastered copy (Master) records the live mix, so it keeps the live limit of 6; its message says when effects
  past the limit played dry (`MdStats.fx_skipped` counted over the bounce). The 30-second log line gives the effects
  working and left out.
- md_song_test: the Lite check that rewrites catch 1's notes expected its drums to be left out; a catch with no drums
  (Terry's catch 1) can't have them left out, so the check now allows for that. Both checks passed on the demo before
  and still do.

## Checked
- [x] In handheld/: `make test` 75/75, `make test-api` 205/205, `make test-fx` 52/52, on the PC and under QEMU
- [x] md_song_test on a copy of Terry's song 206/206, PC and QEMU; the copy unchanged
- [x] The full app builds for the PC and the RG280V; its pictures under QEMU match the PC's (the usual differences only)
- [x] A copy of Terry's song with effects on every catch: 6 effects working, the rest left out live, as expected;
      saved by the app with all 24 catches' effects kept, and it opens on the phone with no page errors
- [x] Memory: about 45 MB in all with the effects, the media player and the pads playing (the RG280V has 512 MB)
- [x] The OPK holds only the app, the desktop file, the icon and the sound pack

## Open questions
- The live limit of 6 is from QEMU timing; it still needs confirming on the RG280V.
