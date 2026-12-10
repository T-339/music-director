---
title: No "DRUM_STYLES is not defined" error at start-up
who: Terry (T-339)
ai: Claude Opus 5.5 (Claude Code)
date: 2026-12-10
status: ready
files: js/19-start.js
idea-board:
---

## What changed
Opening the page with a saved song section that has drum machine bars could show the error "DRUM_STYLES is not defined" and leave the Song tab's row names blank. The screen now starts drawing only once every part of the app has loaded.

## Why
The screen loop was started at the end of `19-start.js`, before the add-ons (files 20 to 31) had run. When those files arrive slowly, for example on a phone, the browser can draw a frame between scripts. That frame drew the song, and the song's key ("Drum machine · Rock") looks up `DRUM_STYLES`, which `24-drums.js` defines. The draw stopped halfway, so on the Song tab the row names stayed empty until something else redrew the song.

## How to try it
1. Load a backup whose song has a section recorded with the drum machine on (or record one: Pads tab, start the drum machine, Record into A, then stop).
2. Go to the Song tab and reload the page.
3. The console shows no errors, and the key under the grid says "1. Drum machine · <style>".

## Technical notes (for people and AIs)
`requestAnimationFrame(frame)` at the end of `19-start.js` now waits for `DOMContentLoaded`, which fires after all the page's scripts have run. If the page has already finished loading, the loop starts straight away. `drawSong` and playback in `14-song.js` still use `DRUM_STYLES` unguarded. That's fine now, because they only run from the screen loop and the scheduler, after everything has loaded.

## Checked
- [x] No console errors at phone width (about 390px) and desktop width, with drum machine bars saved, opening on the Song tab and on the Band tab. Tested with the later scripts held back by 0.2 s and 0.5 s (this made the error appear before the fix) and without a delay, and in the single-file copy from `tools/bundle.py`
- [x] `tools/smoke.py` passes; `tests/drum_machine.py`, `tests/drums.py`, `tests/songedit.py` and `tests/turnaround.py` pass
- [x] Old saved catches, pads and songs still load
- [x] HANDOVER.md: no change needed (it already says that start-up code needing later files belongs in `19-start.js`)

## Open questions
None.
