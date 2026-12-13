---
title: Handheld Build 6.2, delete any note, hold to turn a knob, save a mastered copy
who: Terry (T-339)
ai: Claude Code
date: 2026-12-13
status: trying it
files: handheld/app/screens.c, handheld/app/screens.h, handheld/app/main.c, handheld/app/README.md, handheld/app/opk/default.gcw0.desktop, handheld/BATCH.md, handheld/BRIEFING.md
idea-board:
---

## What changed
Three things from Terry's batch:
- Compose and Edit notes can delete any note, not just the last one put in.
- Holding L2 or R2 keeps turning a knob.
- The Master has a clear "Save a mastered copy".

## Why
- L2 (undo) only took back the last note. To remove an earlier one, Terry had to clear the whole bar.
- Going from no reverb to lots took a press per step.
- The baked-in copy was hidden at the bottom of the Master as "Record to a file", and the name didn't say "master".

## How to try it
- **Delete a note:** in Compose (or Edit notes), move the amber line onto a note. Hold R2 and press that note's
  button (B, Y, X or A).
  - The bottom bar says "R2 held" while R2 is down.
  - The note goes, even a long one that started earlier and is still sounding at the line.
  - If it's the only note there, any button deletes it.
  - For drums, it deletes that drum on that step.
  - L2 brings it back. Tapping R2 alone still changes the length (when you let go).
- **Hold to turn:** on Pads, X on a pad (Edit pad). Pick Reverb and hold R2: it keeps going up, faster after a second.
  A tap is still one step. This works the same on Part sound, Band effects, the tempo (Settings and Drums) and Media's
  volume.
- **A mastered copy:** on Song, press L2 (Master). The second row is "Save a mastered copy": press A.
  - The song plays through once from the top, and the row counts the time.
  - At the end, the message says "Saved to Music (0:16): Song 1 mastered Loud", and the row says when it was saved.
  - Media plays it back.

## Technical notes (for people and AIs)
- **Deleting a note** (screens.c):
  - `comp_delete` and `ed_delete` find the button's note at the line: one starting there, or sounding over it, with
    wrap round the loop. Failing that, the only note there.
  - For drums, they match the button's drum (`EDRUM`, `ETOM`).
  - They keep an undo step first (`comp_keep`, `ed_keep`).
  - `S.comp.r2` and `r2_used` track the hold. R2's length step is now in `scr_release` and is skipped if a note was
    deleted. main.c sends R2's release to Compose even with a pop-up open.
- **Hold repeat** (main.c):
  - `RP` and `repeat_tick` repeat a held L2 or R2: 0.35 s, then every 0.09 s, then every 0.04 s after 1.2 s.
  - It only repeats where `scr_repeat_ok(screen, button)` says so. Everywhere else, L2/R2 are still one press each.
- **Master** (screens.c):
  - The rows are reordered: `MS_PLAY`, `MS_FILE` first.
  - The file is named "<song> mastered <style> <date time>.wav". The time includes seconds, so no copy is written over.
  - `scr_toast_long` shows a message for 6 s.
  - `g_master_last` holds "saved at HH.MM" for the row.
  - Saving still plays the song in real time.
- No saved data changed shape.

## Checked
- [x] `make test` 75/75, `make test-api` 170/170, `md_song_test` 171/171
- [x] Under AddressSanitizer (PC build):
  - Compose: a note deleted, brought back with L2, and deleted again.
  - Edit notes: a note deleted.
  - A held R2 took a pad's volume from 100% to 150% in 1.5 s. A tap moved it one step.
  - A mastered copy of an 8-bar song: a 16.4 s WAV, not silent, named with the style and time.
- [x] The MIPS build's screens under QEMU are the same as the PC's, apart from the backup's file name and the home path.
- [ ] On the RG280V

## Open questions
- Should the note that R2 + a button would delete be marked on the screen?
- Saving a mastered copy faster than real time: worth trying on the RG280V?
