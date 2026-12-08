---
title: Auto mix and mix presets
who: Terry (T-339)
ai: Claude Opus 5.5
date: 2026-12-08
status: merged
files: js/22-mix.js, js/01-audio.js, js/09-pads.js, index.html, css/style.css, HANDOVER.md, tests/mix.py
idea-board:
---

## What changed
A new **Auto mix** card on the Band tab, with a quick version at the top of the Pads tab. It listens to everything as it plays and rides the levels so the mix stays balanced: nothing overpowering, nothing lost.
- It clears the low end for the bass and kick (low cut on the other parts).
- **Make room for the lead:** busy parts dip a little while the lead melody plays.
- **Spread parts left and right:** guitar, acoustic, arpeggio and the rising melody get their own places.
- Two pads of the same kind (say two leads) are evened out with each other.
- **Presets:** Balanced, Lead out front, Heavy, Club, Wide and cinematic, Warm and lo-fi, Under the game (quieter, with a mid-range gap so game sound effects cut through), Just my faders.
- A **How firmly** slider, and live meters showing each part and how much auto mix is moving it.
- Your mixer faders and pad volumes still count: it balances around them.

## Why
With lots of pads, sections and band layers, some parts overpowered the rest and others got lost.

## How to try it
Band tab → Auto mix. Play the band or some pads and watch the meters. Try the presets. Turn it off to compare.

## Technical notes (for people and AIs)
See HANDOVER.md, "Auto mix". Auto mix is on by default (Balanced, 80%). Off is transparent: gains go to 1, low cuts to 10 Hz, centred, flat bus, original compressor.

## Checked
- [x] `tests/mix.py`: six pads from one busy catch, with the guitar made about 21 dB too loud and the bass too quiet. Spread from target: 10.9 dB off → 3.0 dB on (guitar cut 18 dB; bass, pad, arp, lead brought up). Halving the arp fader left it about 6 dB lower, so it's respected. Two lead pads (supersaw vs bell) evened to within 0.3 dB. Presets set the bus correctly; off is transparent; settings survive a reload.
- [x] No clipping or clicks with 3 pads (crackle test); number of sound sources unchanged
- [x] All earlier tests pass (three old tests needed to scroll the pads into view, as the new Mix card moved them down)

## Open questions
- Presets are a first guess at taste: Terry's ears decide.
- Could save your own preset (the current faders plus settings) as "My mix".
