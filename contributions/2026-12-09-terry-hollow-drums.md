---
title: Fix: hollow drum machine and pads (faders moved by scrolling, sends before the fader)
who: Terry (T-339)
ai: Claude Opus 5.5
date: 2026-12-09
status: ready
files: js/28-sends.js, js/27-soundcheck.js, js/23-guard.js, js/06-scheduler.js, js/19-start.js, js/08-roll.js, index.html, css/style.css, tests/faders.py, HANDOVER.md
idea-board:
---

## What changed
- A layer turned to zero (or unticked) is now silent. Before, its reverb, echo and gated-snare tails still came through, so drums at zero sounded hollow.
- Swiping up or down the page over a slider no longer moves it. Drag sideways to move a slider.
- Faders at zero show "fader 0" in the Band graph; the drum machine says when the drums fader is down.
- Sound health (speed and late notes) in the header, and a Sound check readout on the Pads tab.

## Why
In the Claude app copy the drum machine and pads sounded hollow and awful, while the browser copy on the same phone was fine. The Sound check showed the app copy's Drums fader at 0 and Pad and Guitar at 0.1: moved by accident while scrolling. What was left was only the reverb tails.

## Checked
- [x] tests/faders.py, smoke and all older tests pass
- [x] Faders at their usual level sound exactly as before
