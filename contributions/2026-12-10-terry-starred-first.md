---
title: Starred catches first on the Capture shelf
who: Terry (T-339)
ai: Claude Code
date: 2026-12-10
status: ready
files: js/17-shelf.js, HANDOVER.md
idea-board:
---

## What changed
On the Capture tab, catches with stars now come first on the shelf, most stars first. Catches with the same number
of stars stay in the order they had (newest first). When you give a catch stars it moves along the shelf, and the
shelf scrolls to keep it in view.

## Why
Terry asked for starred catches first, on the phone as on the handheld (the RG280V's Catches screen does the same),
so the good ones are easy to find.

## How to try it
1. Open the **Capture** tab with a few catches on the shelf.
2. Give one near the end three stars. It moves to the front, and the shelf follows it there.
3. Give another five stars: it goes in front of the three-star one. Tap its fifth star again to clear it, and it
   goes back among the unstarred ones.

## Technical notes (for people and AIs)
- `renderShelf()` draws a sorted copy (`clips.slice().sort` by `stars`, highest first; the sort is stable, so ties
  keep the saved order). `clips` itself stays newest first, because keeping the newest 12 unsaved catches
  (05-capture.js) relies on that order. No saved data changed.
- Each card gets `data-id`; `shelfShow(c)` scrolls the shelf to a catch after its stars change.
- A new catch has no stars, so it now lands after the starred ones rather than at the very front.

## Checked
- [x] Headless Chromium with Terry's backup, at 390 px and 1280 px: four stars on the last catch moves it to the
      front, the shelf is in star order, `clips` keeps its order, the catch is in view, and the star is still there
      after a reload (12 of 12 runs over HTTP)
- [x] The smoke test's steps (start the band, every tab, stop) at 390 px and 1280 px over HTTP: no console errors
- [x] Old saved catches load (Terry's backup); no saved format changed
- [x] HANDOVER.md updated (file list, and the note on catches)
- [ ] `python3 tools/smoke.py` itself: Python Playwright isn't installed where this was made; the same steps were
      run with Node Playwright instead
- [ ] On Terry's phone

## Open questions
Opened as a file (`file://`) in headless Chromium, a reload occasionally lost the last change to saved data,
whatever had been changed; over HTTP it never did, and the app doesn't write the catches again after a star. Worth
watching for on a real phone, but almost certainly the test browser.
