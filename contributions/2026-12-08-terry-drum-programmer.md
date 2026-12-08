---
title: Drum programmer and drum arrangement
who: Terry (T-339)
ai: Claude Opus 5.5
date: 2026-12-08
status: merged
files: js/24-drums.js, js/14-song.js, index.html, css/style.css, HANDOVER.md, tests/drums.py
idea-board:
---

## What changed
A **Drums** card on the Song tab, modelled on the drum programmers of Boss portastudios (BR-80, BR-1180 and others).
- **13 styles:** Rock, Hard rock, Metal, Synthwave, Pop, Four on the floor, Industrial, Hip hop, Funk, Bossa nova, Country train, Blues shuffle, Half-time ballad. Each has its own kit and suggested tempo ("Use its tempo").
- **Six parts per style:** Intro, Verse A, Verse B, Fill A, Fill B, Ending. **▶ Hear a part** plays any one of them.
- **The drum arrangement** plays under the song and under a looping section:
  - each section plays Verse A, Verse B or no drums (tap the section's button to change it)
  - a fill goes on the last bar before each change, with a crash on the next downbeat
  - an intro before the song and an ending after it
  - an optional small fill every 8 bars
- **Edit any bar:** the lane shows every bar of the song (In, A, B, F, F2, End). Tap a bar to set Verse A, Verse B, Fill A, Fill B or No drums, or **Automatic** to undo. Hand-edited bars have a yellow border.
- **Sections with their own drums:** keep them and add fills (the default; their drums are muted on the fill bar), use the arrangement instead, or play both.
- **Use your own drums:** any part can be swapped for the drum loop of a catch you caught or edited.

## Why
Terry asked for the drum programmer he remembered from a Boss portastudio (sections, fills, intros and outros) after we looked through his BR-80 together.

## How to try it
Song tab → put sections in the song line → scroll to Drums → ▶ Play the song. Try another style, tap a bar to change it, and press ▶ Fill A to hear a fill.

## Technical notes (for people and AIs)
See HANDOVER.md, "Drum programmer". Patterns are our own, written as 16-step strings. Only the structure idea comes from Boss; no Roland patterns were copied.

## Checked
- [x] `tests/drums.py`: an A B A B song played a 2-bar intro, verse parts, fills at bars 6, 10, 14 and 18 (each with a roll or tom run in the second half), a crash after each fill, and a 2-bar ending. A bar edit was saved and undone. A section with its own drums kept them in verses and was muted on its fill. Hear a part, own drums from a catch, every part of all 13 styles, style tempo and reload all worked.
- [x] Earlier tests pass (export, fit, mix, flow, persist, brain, pad options)

## Open questions
- Looping a section now plays drums under it, with a fill on its last bar. "Drums: off" turns that off. Should looping a section be drum-free by default?
- Live buttons on the Pads tab (Fill, Intro, Ending, Next part) are the planned next step.
