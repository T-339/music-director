---
title: Handheld Build 5.2, the sampled sounds in Compose
who: Terry (T-339)
ai: Claude Code
date: 2026-12-11
status: ready
files: handheld/app/screens.c, handheld/app/main.c, handheld/app/app.h, handheld/core/md_gm.c, handheld/app/README.md, handheld/app/opk/default.gcw0.desktop, handheld/BRIEFING.md
idea-board:
---

## What changed
Compose on the handheld offers the phone's sampled instruments and kits for its bass, lead and drums.

## Why
Terry asked for it after Build 5.1 brought the sampled sounds to the rest of the app.

## How to try it
In Compose, press R1, pick Sound, and press Right past the synth sounds (or X to jump to the sampled list, X again
for all 128). The sound says "(loading)" until it is ready. Save to a free pad and load the backup on the phone.

## Technical notes (for people and AIs)
- `comp_sounds()` in `app/screens.c` lists a part's sounds: its synth ones, then GM_PICKS from
  `js/26-samples.js` for that part, then (bass and lead) the rest of the 128. `CP.snd[]` holds a synth index or an
  `MD_GM`/`MD_GMD` code; catches name them `gm:N`/`gmd:N`.
- A chosen sound is asked for once it has stayed chosen 0.6 s (one pending sound a part), through
  `app_gm_want()`, which wakes the loader thread in `app/main.c`. The loader now stays and waits for more.
- `core/md_gm.c`: the wanted flags and each sound's ready flag are atomic, as another thread now asks for sounds
  while the loader works (ThreadSanitizer is clean for them).

## Checked
- [x] Desktop app with scripted presses on a copy of Terry's backup: sampled bass, lead and kit chosen, notes
  written, played, saved; the catch names gm:35, gm:4, gmd:8; sound gaps 0
- [x] `save_check.js`: only the new catch; `phone_load_check.js`: the phone loads it, 25 catches, no page errors
- [x] AddressSanitizer and UBSan: no errors or leaks; ThreadSanitizer: nothing in the new code (four older
  reports in the media player and watchdog remain)
- [x] `make test-api` 123/123, `md_song_test` 124/124; Terry's backup unchanged

## Open questions
- None.
