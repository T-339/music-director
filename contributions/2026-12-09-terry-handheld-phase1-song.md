---
title: Handheld Phase 1: the song player (backup file to WAV), matched to the web app
who: Terry (T-339)
ai: Claude Code
date: 2026-12-09
status: trying it
files: handheld/core/ (md_song.h, md_song.c, md_json.h, md_json.c, md_core.h, md_internal.h, md_engine.c, md_inst.c, README.md), handheld/tools/ (md_play.c, web_song.js, song_compare.py, web_harness.html), handheld/bench/ (md_bench.c, Makefile, README.md), handheld/Makefile, handheld/BRIEFING.md
idea-board:
---

## What changed
The rest of Phase 1 of the handheld plan: md-core can now read a backup file from the web app and play its pads,
sections and song (with the drum arrangement, turnarounds and timing feel) into a WAV file. A test plays the same
backup through the whole web app and compares the two: they match.

## Why
Phase 1 is done when "a backup made on the phone renders to a WAV that sounds like the web version". This is the
part of the handheld that turns Terry's phone-made pads and songs into sound without a browser.

## How to try it
From `handheld/`: `make`, then `build/md_play backup.json song.wav` (or `-what section:A`, or `-pads 0,3 -bars 8`).
`make test-song` makes a demo backup with the web app (four catches, 8 pads, four sections, a song ABACD) and plays
its song, sections and pads both ways: all 13 cases match, the whole song within 0.1 dB. `make test-song
BACKUP=file.json` does the same for any backup.

## Technical notes (for people and AIs)
- `core/md_song.c`: the backup loader and player (clock in 16th notes, pad launch on the loop or bar, `turnFor`,
  sections, `songPlayStep`, `drumStep`/`drumPlan` with intro, fills and ending, `humanT`). `core/md_json.c`: a small
  JSON reader.
- The engine now has the app's two sound paths (band, and pads with `29-padbus.js`'s settings) and pad channel strips.
- Found while matching (all now copied in md-core, and the score test harness now includes the layer strips):
  - With Lighter sound on, the pads' path has no compressor (straight to the master volume and limiter).
  - Each band layer's flat channel strip ends in a centred StereoPanner: a layer with only unpanned notes is 3 dB
    quieter than it would be without it, and the shared reverb's input is always stereo (about 6 dB more reverb).
  - A pad channel strip must stay in use from when its first note is scheduled, or the first chord is lost.
- `tools/web_song.js` runs the whole app (`index.html`) in an offline audio context with a seeded `Math.random`, so
  renders repeat exactly. `--eval` runs a line in the page after the sound is set up (for experiments).
- Post-fader sends (`28-sends.js`) on the band's path: `md_note_sends`, set per note by the song player.
- Terry's own backup matches too (song within 0.7 dB, all 16 pads), but it is about four times as heavy as the band
  test. The engine test (`handheld/bench/`) now finds a backup in the handheld's home folder, times the first 30
  seconds of its song, and plays it live with the load logged every 5 seconds (Y: song or band, X: 64/48/32 voices).
  It starts with a 1024-frame buffer.
- Nothing in the web app was changed.

## Checked
- [x] `make test`: 55 of 55 cases match (with the layer strips now in the harness)
- [x] `make test-song`: 13 of 13 cases match (6 takes each)
- [x] Cross-compiled for the RG280V and run under QEMU: the demo song plays the same (5,734 of 4.7 million samples
  off by one step)
- [x] Tried on Terry's own backup from the phone (9 December 2026): the song and all 16 pads match
- [x] Engine test with a song: runs on the desktop and, as the RG280V build, under QEMU
- [x] Timed on the real RG280V (9 December): the song is too heavy for its busiest parts; see the fixed-point filters entry (2026-12-10)
- [x] Web app files not touched

## Open questions
- For Terry (details in `handheld/BRIEFING.md`, Phase 1): the song's drum arrangement plays through the band's
  path, not the pads' path; the Pads volume, auto mix and "new turnaround" settings are lost on reload; and the flat
  layer strips change the sound (3 dB on unpanned layers, a louder reverb). Fix them in the app, or keep them?
- Not yet ported: auto mix (on in Terry's phone; off in the tests), the live drum machine, the band layers' own
  sound settings, stereo echo for pads.
- Terry's song may be too heavy for the RG280V at 44.1 kHz: wait for the engine test's numbers before choosing a fix.
