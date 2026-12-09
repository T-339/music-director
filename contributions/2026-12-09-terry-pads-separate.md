---
title: Pads, sections and the drum machine are separate from the band
who: Terry (T-339)
ai: Claude Opus 5.5
date: 2026-12-09
status: ready
files: js/29-padbus.js, js/09-pads.js, js/01-audio.js, js/26-samples.js, js/28-sends.js, js/02-composer.js, index.html, tests/padsep.py, tests/faders.py, HANDOVER.md
idea-board:
---

## What changed
Pads, recorded sections and the drum machine now have their own sound path: their own channels, reverb, echo, gated
reverb, guitar drive and compressor, and a Pads volume. Nothing in the band's mixer or sound settings changes them.
Also: every band layer's reverb and echo now follow its fader and tick box, so unticking a layer silences it fully.

## Why
Terry: "since I spent a bit of time messing with the band options my pads have been ruined".

## Checked
- [x] tests/padsep.py: every band setting changed to an extreme, the pad's level and tone stay within a fraction of a dB
- [x] tests/faders.py, smoke and all older tests pass
