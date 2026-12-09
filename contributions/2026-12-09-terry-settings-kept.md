---
title: Pads volume and auto mix kept after a reload
who: Terry (T-339)
ai: Claude Opus 5.5
date: 2026-12-09
status: ready
files: js/00-core.js, js/22-mix.js, HANDOVER.md
idea-board:
---

## What changed
The Pads volume, the auto mix settings (on or off, preset, how firmly, make room for the lead, spread) and the "new pads get a turnaround" setting are now kept when the app reloads. Before, they were saved but put back to their defaults (Pads volume 100%, auto mix on and Balanced) every time the page opened.

## Why
Settings you choose should stay chosen. Turning auto mix off or turning the pads down, then finding them back on and loud the next day, is confusing and changes how your saved work sounds.

## How to try it
1. Pads tab: set **Pads volume** to 50% and tap **Auto mix: on** so it reads **Auto mix: off**.
2. Reload the page.
3. The Pads volume still reads 50% and auto mix is still off.

## Technical notes (for people and AIs)
- The settings loader in `00-core.js` only reads back names that are already in the `st` list. `padVol`, `automix` and `turnNew` weren't in it, so they were dropped. They are now in the list with today's defaults: `padVol: 1`, `turnNew: true` (only `false` turns it off, as before), and `automix: { on: true, preset: 'balanced', strength: 0.8, room: true, wide: true }`.
- A saved `automix` is merged into those defaults, so a partial one still comes out whole. `22-mix.js` still fills in defaults and checks the preset name (an unknown preset becomes Balanced), and keeps the loaded values.
- No saved data changes shape. Saves made before this fix (without these names) load with the defaults, as before.
- Backups already held these settings, so loading an older backup now brings back its Pads volume and auto mix too.
- The handheld engine (`handheld/core/md_song.c`, on the handheld branches) copied the old behaviour on purpose (Pads volume 100% from a backup). It needs the matching change: see Open questions.

## Checked
- [x] No console errors at phone width (about 390px) and desktop width
- [x] `tools/smoke.py` passes (if you could run it); `tests/mix.py`, `tests/padsep.py` and `tests/turnaround.py` also run cleanly
- [x] Old saved catches, pads and songs still load (a save without the three settings loads with the defaults; one with a partial auto mix or an unknown preset loads too)
- [x] HANDOVER.md updated if how something works has changed

## Open questions
- The handheld engine lives on the `handheld-phase1` branch, not on main, so its matching change (read `padVol` and the auto mix setting from a backup) is a separate change on that branch.
