---
title: Turnaround at the end of each pad loop
who: Terry (T-339)
ai: Claude Opus 5.5
date: 2026-12-09
status: ready
files: js/30-turnaround.js, js/05-capture.js, js/09-pads.js, js/13-dice.js, css/style.css, index.html, tests/turnaround.py, HANDOVER.md
idea-board:
---

## What changed
A pad can end each loop with a blues-style turnaround: 4 bars become 3 bars of the recording plus 1 bar that heads to the V chord and walks back to the top (8 bars: 7 + 1). Per pad (hold the pad): **when it ends** (the default: loops as recorded, and the final bar when you stop it is the turnaround; if you stop it in its last bar it plays one more bar for the turnaround), **every loop**, or **off**. Tiles show ↩ (when it ends) or ↻ (every loop).

## Why
Terry: moving from pad to pad, and stopping a pad, can be harsh. A turnaround leads the ear back to the start, so loops join and finish more smoothly.

## Checked
- [x] tests/turnaround.py, smoke and the other tests pass
