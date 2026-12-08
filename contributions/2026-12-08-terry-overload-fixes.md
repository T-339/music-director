---
title: Playing every pad at once no longer breaks it
who: Terry (T-339)
ai: Claude Opus 5.5
date: 2026-12-08
status: merged
files: js/01-audio.js, js/05-capture.js, js/09-pads.js, js/22-mix.js, js/23-guard.js, index.html, HANDOVER.md
idea-board:
---

## What changed
Terry played all 16 pads at once on his phone: it crackled more with each pad, then the sound stopped while the screen carried on.
- **Lighter auto mix on pads.** Auto mix had given every pad a full sound strip (EQ, drive, filter and so on). With 16 pads that was about 940 extra always-running audio nodes, mostly filters. Pads without their own sound settings now get a light route instead: one volume control and one meter per layer.
- **Note budget.** When too much is sounding, background notes from pads and sections (pad chords, arpeggios, strums, quiet notes) are skipped first. Kick, snare, bass and lead keep going. A message says so, at most every 30 seconds.
- **Safety net.** If the audio engine dies anyway, it is rebuilt within about 3 seconds and the band, pads or song come back.

## Why
Phones have limited audio headroom. Past it, sound crackles, and some browsers then stop audio altogether.

## How to try it
Fill the pads and start them all. It should stay smooth; under heavy load a message says background notes are being skipped.

## Technical notes (for people and AIs)
See HANDOVER.md: "Note budget", "Safety net", "Auto mix" (light route).

## Checked
- [x] 16 pads with auto mix on: no full strips built (was 16 rigs, about 88 strips); peak oscillators about 165, was about 210; output healthy
- [x] Safety net: cutting the output mid-chain made it go silent; it rebuilt the engine after 2.7 s, all 16 pads resumed, and auto mix reattached
- [x] All tests pass (mix, fit, export, crackle, persist, brain, flow, pad options, stage 3, keys)

## Open questions
- The budget (140 oscillators with the lighter sound) is a guess for Terry's phone. If it still crackles before the budget kicks in, lower it; if it skips notes too early, raise it.
