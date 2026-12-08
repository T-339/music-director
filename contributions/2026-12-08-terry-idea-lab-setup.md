---
title: Set up the group idea lab
who: Terry (T-339)
ai: Claude Opus 5.5
date: 2026-12-08
status: merged
files: everything (first version)
idea-board:
---

## What changed
The music director moved from one big file into a shared project with a playable link, a design sheet, instructions for AIs, this change log, and an ideas board. Added a **Join in** button and a "Build this with us" card on the Band tab.

## Why
So friends in the AI Show and Tell group can play it, build their own versions with their own AIs, and send good ideas back into one shared design.

## How to try it
Open the playable link. Press **Join in** (top right) or scroll to the bottom of the Band tab.

## Technical notes (for people and AIs)
- The old single `index.html` was split into `css/style.css` and `js/00-core.js` … `js/19-start.js`. The code is unchanged apart from the screen loop (`requestAnimationFrame(frame)`) now starting in `19-start.js`, so it can't run before every file has loaded.
- `tools/bundle.py` rebuilds a single-file copy at `dist/music-director.html`.
- `tools/smoke.py` is a quick automated check.

## Checked
- [x] No console errors at phone width and desktop width
- [x] `tools/smoke.py` passes
- [x] Old saved catches, pads and songs still load (same storage keys)
- [x] HANDOVER.md written

## Open questions
None.
