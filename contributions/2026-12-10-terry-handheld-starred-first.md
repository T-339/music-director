---
title: Handheld: starred catches first; smooth large text and the drawing method decided
who: Terry (T-339)
ai: Claude Code
date: 2026-12-10
status: ready
files: handheld/screentest/screens.c, handheld/screentest/README.md, handheld/mockup/index.html, handheld/BRIEFING.md
idea-board:
---

## What changed
On the handheld's Catches screen, starred catches now come first: most stars at the top, then newest first. When
you star a catch it moves up, and it stays picked. The briefing records Terry's choices from Test 3: smooth, large
text, and the cheapest way of drawing (in the graphics chip's colour order, sending only the rows that changed).

## Why
Terry asked for starred ones first, chose smooth large text after trying all six, and Test 3's log showed the new
way of drawing costs about 60% of the old one with no sound gaps.

## How to try it
In the mock-up (`handheld/mockup/index.html#catches`): move down to a catch and press S (the X button) a few times.
It climbs the list as it gets stars. On the device it comes with the next screen test.

## Technical notes (for people and AIs)
- `screens.c`: `Catch` gains `made` (higher is newer); `sort_catches()` is a stable insertion sort by stars, then
  `made`, and keeps `S.cat.sel` on the same catch. Run at start, after a star changes, and after a new catch.
- The mock-up does the same with `sortCatches()`.
- The phone's Capture shelf order is unchanged (asked Terry whether he wants it there too).

## Checked
- [x] Desktop build with no warnings; `make shots`: Catches shows 3, 2, 1, 1, 0, 0 stars in that order
- [x] Mock-up in a headless browser: starring a catch moves it to the top and keeps it picked; a new catch from the
      Band screen goes after the starred ones, before older unstarred ones; no errors

## Open questions
Should the phone's Capture shelf put starred catches first too?
