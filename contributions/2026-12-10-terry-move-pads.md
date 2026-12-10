---
title: Move a pad (swap two pads, or move one into an empty pad)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-10
status: ready
files: js/09-pads.js, js/13-dice.js, css/style.css, HANDOVER.md
idea-board:
---

## What changed
You can now put your pads in any order. Press and hold a pad, choose **Move this pad…**, then tap where it should
go: it swaps places with the pad there, or moves into an empty pad. Everything goes with it: what it plays, its
sound settings, its turnaround, and whether it's playing.

## Why
Terry wants to organise his pads by type or in whatever order he needs them, for example swapping pad 8 and pad 1.
The handheld version (the RG280V) gets the same thing, so the two stay alike.

## How to try it
1. Open the **Pads** tab with a few pads filled.
2. Press and hold pad 8 (or right-click it) and tap **Move this pad…**. The sheet closes; pad 8 lifts with a yellow
   outline and every other pad gets a dashed yellow border.
3. Tap pad 1. The message says "Pads 8 and 1 swapped". If pad 8 was playing, it carries on, now as pad 1.
4. To change your mind, tap the lifted pad again, or **Cancel moving** under the pads.
5. Reload the page: the new order is kept.

## Technical notes (for people and AIs)
- `padMove` (09-pads.js) is the pad being moved, -1 for none. `padMoveStart(i)` closes the sheet (ending any fit
  being tried) and leaves clear mode; `padMoveTo(j)` swaps `PADS[i]` and `PADS[j]` whole, moves `SK.pad` with its
  pad, saves both, and calls `applyPadFx` on both places, because the channel strips in `RIGS` belong to a place.
  Auto mix's light routes are per place too; they re-balance on their own within a few seconds.
- Sections don't refer to pads by number for playback: `migrateSections` gives every section entry its own copy of
  the pad's settings, so moving pads changes no song.
- Empty pads get a tap handler only while moving (13-dice.js), so nothing changes for them otherwise.
- Catch names made by Fit, such as "Catch 19:53 (fits pad 7)", keep the pad number they were made with.

## Checked
- [x] Headless Chromium at 390 px with Terry's backup: pad 8 (playing) moved to pad 1; they swapped, it kept
      playing as pad 1, the saved pads match, and the order survives a reload
- [x] Moving into an empty pad, with that pad on the sketch pad: it moves, and the sketch pad follows it
- [x] Cancel moving, and tapping the lifted pad again, leave everything as it was
- [x] The smoke test's steps (start the band, every tab, stop) at 390 px and 1280 px over HTTP: no console errors
- [ ] `python3 tools/smoke.py` itself: Python Playwright isn't installed where this was made; the same steps were
      run with Node Playwright instead
- [x] Old saved catches, pads and songs still load (Terry's backup); no saved format changed
- [x] HANDOVER.md updated (file list, features, a note on moving pads)
- [ ] On Terry's phone

## Open questions
Should Fit's catch names follow when a pad moves? Should the Capture shelf also put starred catches first, as the
handheld will?
