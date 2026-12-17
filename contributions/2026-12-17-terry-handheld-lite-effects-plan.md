---
title: Music Director Lite: plan for a full effects chain on parts and pads
who: Terry
ai: Claude Code
date: 2026-12-17
status: idea
files: handheld/lite/planning/09-effects.md, handheld/lite/planning/04-brief.md, handheld/lite/planning/07-media-player.md, handheld/lite/planning/08-device-os-and-buttons.md
idea-board:
---

## What changed
A plan page (09) for a full effects chain per part, reached from Compose and from Pads: chorus, flanger, phaser,
reverb types, drive types, EQ, filters, modulation, echo types, dynamics, pitch shifter and harmoniser (on the
notes), and performance effects. The brief's cut "Edit pad knobs" is marked as back in, as milestone FX. Terry's
answers on the media player and the device plans (07, 08) are recorded in those pages.

## Why
Terry asked for the full effect chain on 17 December, on a line saved to a pad and in Compose.

## How to try it
Nothing to try yet: read 09-effects.md and answer its open questions.

## Technical notes (for people and AIs)
- Builds on md-core's existing channel strip (`MdPadFx`: EQ, tone, drive, pan, sends) and shared reverb and echo.
- Up to 4 slots per part, the same chain in Compose and on Pads; pitch and harmony work on notes, not audio.
- New effects are saved in an extra field the phone ignores; the phone plays those pads dry.
- A live slot limit measured on the device keeps the sound safe; the WAV export renders every effect offline.

## Checked
- [x] md-core's existing effects read from `md_core.h` and `handheld/core/README.md`
- [x] Brief rows marked "not part of M3-M5" so the running build sessions don't pick them up
- [x] No model names

## Open questions
Build FX straight after M5 or after the check-in; should the phone learn the new effects; anything missing.
