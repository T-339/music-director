---
title: Handheld Phase 2: first draft of the screens and buttons (clickable mock-up)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-10
status: idea
files: handheld/mockup/index.html, handheld/BRIEFING.md
idea-board:
---

## What changed
A clickable mock-up of the handheld's screens at the RG280V's real size (320 × 240), with a table beside it of
what each button does on each screen, and the questions to settle before building. No handheld code yet.

## Why
Phase 2 starts with a planning session, no code: Terry wants to plan the screens and buttons together, try them on
a PC or phone, and change them before anything is built.

## How to try it
Open `handheld/mockup/index.html` in a browser (PC or phone). Press the drawn buttons, or use the keys listed on the
page (arrows, X = A, Z = B, S = X, A = Y, Q/W = L1/R1, 1/2 = L2/R2, Enter = Start, Esc = Select; the device's own
keys work too). The pills along the top jump to any screen.

## Technical notes (for people and AIs)
- One plain HTML file, no build step, no sound. The screen is a 320 × 240 box scaled to fit; Pixelify Sans stands
  in for the bitmap font the handheld will use.
- Screens: Pads (home), Band, Catches, Song, Compose (step entry), Drums on L1/R1; Load a backup, Music and video,
  Settings from the menu (Select). Pad settings and a catch's options open over their screen.
- The rules across every screen: L1/R1 screens, Start plays or stops, Select the menu, A does, B goes back
  (except on Compose and Drums, where the face buttons play), D-pad moves, the load meter top right.
- Lane colours are the web app's (`LANES` in `js/08-roll.js`). Pads, catches and songs are made-up examples.

## Checked
- [x] No errors in Chromium at 1280 and 390 pixels wide; no sideways scroll on the phone
- [x] Every screen drawn and pressable
- [x] Web app files not touched

## Open questions
Listed on the page: the order of the screens, chord notes or scale notes on the face buttons, which button is which
note, the text size on the 2.8-inch screen, and the band screen before Phase 3.
