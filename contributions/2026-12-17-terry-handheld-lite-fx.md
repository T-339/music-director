---
title: Music Director Lite, milestone FX (effect slots)
who: terry
ai: Claude Code
date: 2026-12-17
status: ready
files: handheld/core/md_fx.c, handheld/core/md_core.h, handheld/core/md_internal.h, handheld/core/md_engine.c, handheld/core/md_gm.c, handheld/core/md_inst.c, handheld/core/md_song.c, handheld/core/md_song.h, handheld/core/README.md, handheld/tools/md_fx_test.c, handheld/lite/effects.c, handheld/lite/compose.c, handheld/lite/pads.c, handheld/lite/screens.c, handheld/lite/main.c, handheld/lite/song.c, handheld/lite/lite.h, handheld/lite/tools/, handheld/lite/opk/md-lite.opk, the handheld Makefiles and docs
idea-board:
---

## What changed
Each part of a catch can now have up to four effects (filters, drive, chorus, flanger, phaser, echoes, reverbs, pitch
shift, harmoniser and more, 30 in all) on the handheld. They are saved in the phone backup in an extra field the phone
ignores, so the phone keeps playing the part dry.

## Why
Milestone FX of Music Director Lite (handheld/lite/planning/09-effects.md): sound shaping on the handheld itself.

## How to try it
1. Put `handheld/lite/opk/md-lite.opk` in **Apps** on a spare card and start Music Director Lite.
2. Catch something on Band (L1), R2 to Compose, Down to Bass, **Right**: the Effects page.
3. **A** opens the list; **A** again adds Chorus. Left/Right changes its amount, **Y** hears Bass alone through it.
4. On Pads, put the catch on a pad (A), then **B** on that pad: the same effects. Add a reverb and play the pad.
5. Make a WAV on Song: it has every effect.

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
- [x] A save with effects opens and plays in the full app (`phone_load_check.js`) and in md-core (`load-check`)
- [x] Lite `make test` under ASan: effects added in Compose and on Pads, a WAV made with all 3 working; first run ok
- [x] `make test-qemu`: 139 of 139 pictures the same as the PC's
- [x] Old saved catches, pads and songs still load and play the same
- [ ] HANDOVER.md: not changed (the handheld has its own docs)

## Open questions
The slot limit and each effect's cost come from QEMU; Terry's RG280V should confirm them.
