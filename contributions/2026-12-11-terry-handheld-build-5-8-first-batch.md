---
title: Handheld Build 5.8, the first batch (Auto mix, acoustic moments, delete a catch, power button sleep and more)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-11
status: ready
files: handheld/core/md_engine.c, handheld/core/md_core.h, handheld/core/md_internal.h, handheld/core/md_band.c, handheld/core/md_band.h, handheld/core/md_song.c, handheld/core/md_song.h, handheld/core/README.md, handheld/tools/md_song_test.c, handheld/app/screens.c, handheld/app/screens.h, handheld/app/main.c, handheld/app/README.md, handheld/app/opk/default.gcw0.desktop, handheld/BATCH.md, handheld/BRIEFING.md
idea-board:
---

## What changed
Eight things Terry found while using the handheld, done in one build. The guitar no longer drowns the band, because
the phone's Auto mix now runs on the handheld. The band's acoustic moments can be set. Catches can be deleted. "Empty
pad" is now "Delete pad", and Pads says "X edit". Reset sound asks first. L1 goes back from Edit notes to Edit pad. A
tap of the power button puts the handheld to sleep.

## Why
Terry's song had Auto mix on (set on the phone), and the handheld played the raw levels: the guitar's drive comes
after its slider, so even at 5% it was the loudest part. Acoustic said "resting" because the song's acoustic moments
were set to never. The rest make the handheld quicker to use day to day.

## How to try it
- Band: start the band with a song that has a guitar. Band effects (R1, then X): "Auto mix: Balanced"; A goes through
  the styles to Off, so you can hear the difference.
- Band: R1, then pick Acoustic in the strip; Up/Down.
- Catches: A on a catch, down to "Delete this catch", A twice.
- Power: tap it once (the screen goes off), press again to wake.

## Technical notes (for people and AIs)
- md-core: `md_lay_loudness` measures each band layer after its level and strip. It is K-style weighted, every
  fourth block. `md_set_lay_trim` rides each layer after its strip, before its sends.
- `MdBandSet` gains `am_on`, `am_preset`, `am_room` and `am_strength`, loaded from and saved to `st.automix`.
- `md_song_delete_catch` and `md_song_catch_needed`. A deleted catch is flagged, so the catch numbers don't move.
  `md_song_catch` returns 0 for it, and the shelf drops it at the next save.
- App: `am_tick` is the phone's `mixTick`, ten times a second. The power key (`SDLK_POWER`) suspends through
  `/sys/power/state` after saving, with the sound paused around it.

## Checked
- [x] `make test` (75/75), `make test-api` (158/158), md_song_test on Terry's backup copy (159/159, the copy unchanged)
- [x] Old saved catches, pads and songs still load
- [x] Terry's song played with Auto mix off and on, levels logged per part
- [x] Deleting a catch, saved and loaded again: 24 catches to 23, pads and song as they were

## Open questions
- Does the power button reach the app on Terry's firmware? The log says "power button: seen" the first time. If a tap
  does nothing, Power + X (OpenDingux's own) still sleeps.
