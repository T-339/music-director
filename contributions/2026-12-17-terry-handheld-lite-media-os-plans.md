---
title: Music Director Lite: plans for a media player and for running the RG280V
who: Terry
ai: Claude Code
date: 2026-12-17
status: idea
files: handheld/lite/planning/07-media-player.md, handheld/lite/planning/08-device-os-and-buttons.md
idea-board:
---

## What changed
Two plan pages, nothing built. 07 plans a media player inside Lite (music with visuals, track details, listening
options, MPEG-1 video). 08 plans Music Director becoming what the RG280V starts into, with sleep and quick resume, and
works through whether the volume buttons should do other jobs.

## Why
Terry asked for both on 17 December, to be built only after the Lite build is finished and approved.

## How to try it
Nothing to try yet: read the two pages and answer the open questions at the end of each.

## Technical notes (for people and AIs)
- 07: a sixth tab, Player; WAV first, then MP3, FLAC and Ogg from the decoders already in `handheld/third_party`;
  MPEG-1 video at 320x240 through `pl_mpeg.h`, other video converted on a PC; milestones P1 to P6.
- 08: start as the front-end on the stock system (switch back with one file), an own system image later, built by a
  script and tried on spare cards only. Sleep stays on Select > Sleep (Power alone is held by the system's power
  daemon on Terry's device). Volume keys: recommended to stay master volume; whether a plain Volume press reaches
  the app needs a key test on the device.
- CPU and cost figures in both pages are estimates until measured on the RG280V.

## Checked
- [x] Claims about sleep, the power button and the key table checked against `handheld/BRIEFING.md` and
  `handheld/app/README.md` (Build 5.8.1)
- [x] No model names in the pages
- [ ] Device tests named in 08 (key echo, Select + Volume) not run

## Open questions
Listed at the end of each page: front-end now and own image later; volume keys as master or as the picked slider;
a 2-second wake; setting the clock; a sixth tab or under Song; whether 25 fps video is worth most of the chip.
