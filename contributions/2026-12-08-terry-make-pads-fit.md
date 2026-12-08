---
title: Make a pad fit another pad
who: Terry (T-339)
ai: Claude Opus 5.5
date: 2026-12-08
status: merged
files: js/21-fit.js, js/09-pads.js, index.html, css/style.css, HANDOVER.md, tests/fit.py
idea-board:
---

## What changed
Hold a pad, then **⇄ Make it fit another pad…**, and pick the pad it should sit with. Then choose what changes, each with a "leave it" option:
- **Length:** fold a longer pad into the other pad's loop (it keeps, bar by bar, whichever part sits best on the other pad's chords), use one part (bars 1–4, 5–8…), or leave it. A shorter pad that doesn't divide evenly can be repeated and trimmed to match.
- **Notes:** gently or strictly fit the other pad's chords and scale, or leave them.
- **Octave:** up or down.
- **Sound:** match its tone and space (EQ, tone filter, resonance, reverb, echo), and optionally use its instrument.

**▶ Play both together** and flip **Hearing: fitted / original** before deciding. Then **Keep it on this pad**, **Put it on a free pad**, or **Cancel**.

## Why
Terry had pad 16 (8 bars, tone off) that didn't gel with pad 2 (4 bars). He wanted it reshaped to fit, with the choice to leave any part alone.

## How to try it
Pads tab → hold a pad → ⇄ Make it fit another pad… → pick a pad → try the options while both play → Keep it. Afterwards, the pad's options have **↶ Put the original back**.

## Technical notes (for people and AIs)
- The original catch is never edited. A temporary catch (`fit…` id, unsaved) plays on the pad while you try it. `PADS[i].fitPreview` holds the original pad settings, and `savePads` writes those, so a reload mid-fit keeps the original. Leftover temporary catches are cleared on load.
- The kept catch has `fitFrom` (original catch id), `fitTo` (reference catch id) and `fitOrig` (the pad's old fx/snd).
- Fitting notes moves the catch into the reference's key frame (`m += ref.key - src.key`, which sounds the same), then nudges notes. The fold score is +2 for chord notes on strong beats, −2 for a clash, +0.3 for an in-key weak note, −1 for out of key, with a +1.5 bias to keep using the same part.
- `closePadSheet` cancels an open fitting.

## Checked
- [x] No console errors at phone width
- [x] `tests/fit.py`: on an 8-bar lead in D# major against a 4-bar lead in G# minor, the original's first 4 bars had 11 semitone clashes in 16 strong notes; gentle fit gave 0 clashes (13 on chord notes), strict gave all 16 on chord notes, none out of key
- [x] Fold, bars 5–8, leave length, leave notes (identical notes), octave, tone on/off, instrument, play both (started together), A/B, keep, reload, put back, free pad, cancel, reload mid-fit
- [x] Earlier tests still pass
- [x] HANDOVER.md updated

## Open questions
- Only chords are matched, not rhythm. A "match its groove" option (quantise to the other pad's rhythm feel) could come next.
- The fold picks by chord fit. Terry's ears may prefer a different pick; a "try another fold" button could shuffle between good options.
