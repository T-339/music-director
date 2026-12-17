---
title: Music Director Lite, stronger effects
who: terry
ai: Claude Code
date: 2026-12-17
status: ready
files: handheld/core/md_fx.c, handheld/tools/md_fx_test.c, handheld/lite/README.md, handheld/lite/pictures/, handheld/lite/opk/md-lite.opk
idea-board:
---

## What changed
The effects' starting points (Subtle, Classic, Wild) are bolder, so an effect added in Lite is clearly heard. The
auto-wah no longer makes a part quieter, and drive no longer makes it much louder.

## Why
Terry: "the effects aren't very pronounced". Measured on a plucked bass line, most effects at Classic changed the
sound by only 7 to 11 dB under the sound itself (echoes, reverbs, tremolo, bitcrusher, EQ), Subtle by 10 to 16 dB;
in a full band they were easy to miss. The auto-wah also took the part down 11 dB, and drive put it up 11 dB.

## How to try it
1. Put `handheld/lite/opk/md-lite.opk` in **Apps** on a spare card and start Music Director Lite.
2. In Compose, Down to Bass, **Right**, **A**, pick Echo or Phaser (Classic), **A**. **Y** hears the part alone.
3. Effects saved before this keep their settings: Right on the main setting turns them up.

## Technical notes (for people and AIs)
- New Subtle, Classic and Wild values in `md_fx.c`'s catalogue for filter, bitcrusher, chorus, flanger, phaser,
  tremolo, auto-pan, vibrato, ring mod, widener, EQ, the three echoes, the four reverbs, reverse swell and the
  sidechain pump. The processing of each effect is unchanged.
- `level_match` in `md_fx.c`: the wet sound of the auto-wah and the drive follows the dry sound's loudness (a slow
  follower, per 64-frame block; drive about 2 dB louder).
- `md_fx_test`: 3 new checks (every effect at Classic changes a plucked bass line by more than -8 dB; the wah and
  drive within 4 dB of the level they went in at).

## Checked
- [x] `make test` 75 of 75, `make test-api` 205 of 205, `make test-fx` 52 of 52 (PC and QEMU)
- [x] Lite `make test` under ASan and the first run; `make test-qemu` 153 of 153 pictures the same as the PC's
- [x] Old saved catches, pads and songs still load (saved effect settings are unchanged)
- [ ] HANDOVER.md: not changed (the handheld has its own docs)

## Open questions
- How the new levels sound on the RG280V's speaker and on headphones: Terry's ears decide whether Classic is now
  right, or Wild too much.
