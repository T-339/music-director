---
title: Tick boxes to stop a layer
who: Terry (T-339)
ai: Claude Sonnet 5.5
date: 2026-12-09
status: ready
files: js/01-audio.js, js/03-brain.js, js/08-roll.js, index.html, css/style.css, tests/layerticks.py, HANDOVER.md
idea-board:
---

## What changed
Each layer in the Band tab's graph (Lead, Rising, Guitar, Arp, Acoustic, Pad, Bass, Drums) has a tick box beside its name. Untick it to stop that layer, tick it to bring it back.

## Why
Terry wanted to drop a part, such as the drums, for a while without touching the faders.

## How to try it
Band tab, start the band, untick the box beside Drums. The drums go quiet (their notes still scroll, dimmed). Tick it to bring them back.

## Technical notes (for people and AIs)
`LAYER_OFF`, `layerLevel(k)` in 01-audio.js; `#rollTicks` in 08-roll.js. Not saved on purpose. Faders and solo are unchanged. On phones the graph is 320px tall so each box is 40px high.

## Checked
- [x] No console errors at phone width
- [x] tests/layerticks.py passes; smoke test passes
- [x] HANDOVER.md updated

## Open questions
Should a stopped layer be remembered per section, so a song can have drums-free bars? (Bigger change.)
