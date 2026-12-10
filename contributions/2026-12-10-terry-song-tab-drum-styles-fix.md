---
title: Song tab no longer stops half drawn at start-up ("DRUM_STYLES is not defined")
who: T-339
ai: Claude Code
date: 2026-12-10
status: ready
files: js/19-start.js, HANDOVER.md
idea-board:
---

## What changed
The screen loop now starts once every part of the app has loaded. Before, the Song tab could be drawn too early,
hit an error, and stay half drawn: no row names under the grid, and no song line, structure or cell editor buttons.

## Why
`19-start.js` started the screen loop "now that every file has loaded", but files 20 to 31 load after it. If the
phone drew a frame while it was still fetching them, the Song tab's grid asked for the drum machine's style names
(`DRUM_STYLES`, in `24-drums.js`) before that file had run. It showed when the app opened on the Song tab with a
section that has drum machine bars, for example straight after loading a backup. Found while checking the
handheld's grid against the phone.

## How to try it
1. On the Song tab, record a section with the drum machine playing (or load a backup that has one).
2. Reload the page, staying on the Song tab.
3. The row names under the grid, the song line and the cell editor's note and buttons all show, and the browser
   console has no "DRUM_STYLES is not defined" error. (On a fast computer the old error was rare; on a phone, or
   with a slow connection, it was likely.)

## Technical notes (for people and AIs)
- `requestAnimationFrame(frame)` now runs on `DOMContentLoaded`, which comes after every classic `<script>` in the
  page has run (or straight away if that has already happened). Nothing else changed.
- When `drawSong` threw, it had already cleared `songDirty`, so the tab wasn't drawn again until something else
  changed it; the rest of that frame was skipped too. The loop itself kept running (it asks for the next frame
  first).
- HANDOVER.md now says the loop waits for every file, so per-frame code can use anything from any file.

## Checked
- [x] Reproduced first: the app served with `24-drums.js` held back 0.4 s, Terry's backup loaded on the Song tab:
  "DRUM_STYLES is not defined", 0 of 14 row names shown, no cell editor controls. With the fix: all 14 row names,
  the controls, no errors
- [x] No console errors at 390px and 1280px wide, on each tab
- [x] `tools/smoke.py` passes
- [x] The handheld's checks (`handheld/tools/phone_load_check.js`, `handheld/tools/cell_check.js`) pass on this
  version with no page errors

## Open questions
- None.
