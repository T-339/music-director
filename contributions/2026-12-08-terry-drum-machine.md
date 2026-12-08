---
title: Live drum machine on the Pads tab
who: Terry (T-339)
ai: Claude Opus 5.5
date: 2026-12-08
status: merged
files: js/25-drum-machine.js, js/02-composer.js, js/05-capture.js, js/06-scheduler.js, js/09-pads.js, js/14-song.js, js/23-guard.js, js/24-drums.js, index.html, css/style.css, HANDOVER.md, tests/drum_machine.py
idea-board:
---

## What changed
A **Drum machine** card on the Pads tab, played like a Boss drum machine. It uses the drum style picked on the Song tab (or picked here).
- **▶ Start drums**, with the intro if "Start with the intro" is on. It comes in on the bar or loop line like a pad.
- **Verse A / Verse B:** switching plays a fill into the other verse first ("Fill when switching verse"), then a crash.
- **Fill:** pressed in the first half of a bar, that bar becomes the fill; later, it goes on the next bar. Then back to the verse with a crash.
- **Ending:** plays the ending, then the drums stop.
- **■ Stop at bar end** (tap again to stop now). Stop all stops it too.
- While it plays, the band's own drums stay quiet; its other parts carry on. Pads wait for the drum loop.
- **Recording a section records the drums too, fills and all.** The section shows a "Drum machine" row, with F, In and End marked.

## Why
Terry's step 3 after the drum programmer: live control like the drum machines on Boss portastudios.

## How to try it
Pads tab → Drum machine → ▶ Start drums. Bring pads in, tap Fill, switch to Verse B, then Ending. Record into a section while doing it.

## Technical notes (for people and AIs)
See HANDOVER.md, "Live drum machine".

## Checked
- [x] `tests/drum_machine.py`: 4-bar intro then Verse A with a crash; a fill pressed early became that bar's fill; Verse B played a fill then switched; no band drum hits while it played (other band parts carried on); a pad started on the drum loop's bar line; a recorded section held the drums with the fill on bar 2 (roll or toms confirmed) and played back; Ending then stopped by itself; Stop all stops it.
- [x] All other tests pass. Three old tests now centre the pad before long-pressing, since the new card moved the pads down.

## Open questions
- Ideas: tap tempo, or a "Next part" button that steps through Intro, A, B, Ending.
