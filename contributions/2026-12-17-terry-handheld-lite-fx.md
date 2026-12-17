---
title: Music Director Lite, milestone FX (effect slots)
who: terry
ai: Claude Code
date: 2026-12-17
status: trying it
files: handheld/core/md_fx.c, handheld/core/md_core.h, handheld/core/md_internal.h, handheld/core/md_engine.c, handheld/core/md_gm.c, handheld/core/md_inst.c, handheld/core/md_song.c, handheld/core/md_song.h, handheld/core/README.md, handheld/tools/md_fx_test.c, handheld/Makefile and the other handheld Makefiles
idea-board:
---

## What changed
Each part of a catch can now have up to four effects (filters, drive, chorus, flanger, phaser, echoes, reverbs, pitch
shift, harmoniser and more, 30 in all) on the handheld. They are saved in the phone backup in an extra field the phone
ignores, so the phone keeps playing the part dry.

## Why
Milestone FX of Music Director Lite (handheld/lite/planning/09-effects.md): sound shaping on the handheld itself.

## How to try it
Step 1 and 2 are in md-core only: `cd handheld && make test-fx`. The Effects page on the handheld comes in step 3.

## Technical notes (for people and AIs)
- New `hhFx` field on a catch in the backup: `{ "lane": { "level": 1, "fx": [["chorus", 0.5, 0.35, 0.5], ...] } }`.
  The phone ignores it; existing channel strip fields are unchanged.
- `md_fx_reserve` takes all the effects' memory once (about 17 MB) before the sound starts; nothing is allocated in the
  sound thread. Engines that don't reserve play exactly as before.
- A live limit (`MD_FX_LIVE_LIMIT`, 6 slots) from QEMU timing, to be confirmed on the RG280V. A WAV renders every
  effect (no limit).
- Song sections play the chain of the catch they came from (`Entry.src1`).

## Checked
- [x] `make test` 75 of 75, `make test-api` 193 of 193 (PC and QEMU), `make test-fx` 49 of 49 (PC and QEMU)
- [x] A save with effects opens and plays in the full app (`phone_load_check.js`)
- [x] Old saved catches, pads and songs still load and play the same
- [ ] HANDOVER.md: not changed (the handheld has its own docs)

## Open questions
The slot limit and each effect's cost come from QEMU; Terry's RG280V should confirm them.
