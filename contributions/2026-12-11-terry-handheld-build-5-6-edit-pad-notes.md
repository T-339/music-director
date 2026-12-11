---
title: Handheld Build 5.6, a pad's notes edited in Compose
who: Terry (T-339)
ai: Claude Code
date: 2026-12-11
status: ready
files: handheld/core/md_song.c, handheld/core/md_song.h, handheld/tools/md_song_test.c, handheld/app/screens.c, handheld/app/screens.h, handheld/app/main.c, handheld/app/README.md, handheld/core/README.md, handheld/BRIEFING.md, handheld/app/opk/default.gcw0.desktop
idea-board:
---

## What changed
On the RG280V, a pad's sound screen has a new **Edit notes** button. It opens the pad's catch in Compose, where you
set where its loop starts and ends, change the notes in between, hear it as the pad plays it, and write it back over
the pad. The original catch is kept, and "Put original back" returns to it.

## Why
Terry's workflow from the Build 5.3 feedback: separate out the bit you like, put it on a pad, open it from the pad's
sound into Compose, set the loop and edit the notes, write over the pad, then go back to Pads to play.

## How to try it
1. On Pads, pick a pad with a catch and press X (Pad sound).
2. Go down to the buttons, pick **Edit notes** (or **Notes**) and press A. The top bar says EDIT NOTES.
3. Move the cursor with ◀▶; B, Y, X or A puts a note (or drum) in at the cursor, the same button again takes it out.
4. R1: **Loop starts** and **Loop ends** (A puts the marker at the cursor, ◀▶ moves it a beat), **Layer**, **Clear this
   step**. L2 undoes. Start hears the loop as the pad plays it.
5. R1, **Write over pad N**, A twice. The pad now has "<name> (edited)". **Back to Pads**, then play it.
6. On Pad sound, **Put original back** returns the pad to the catch it had.

## Technical notes (for people and AIs)
- md-core: `MdNote`, `MdCatchShape`, `md_song_catch_notes`, `md_song_notes_scratch`, `md_song_note_json`,
  `md_song_pad_overwrite`, `md_player_listen_pad` (the player's `live_pad`: a catch heard alone through a pad's layer
  filter, sound and strip).
- The edited catch is a copy of the source with its `layers` rewritten: notes that were there keep their JSON and only
  changed `rel`, `d` or `m` are rewritten; a drum whose kind changed, and new notes, follow the phone editor's TEMPLATE
  plus the lane's first note's fields. A lane that had no notes is added to `keep` once it has some. `loopStart` and
  `loopLen` are written (at least 4 steps). New fields: `edited: true`, plus `fitFrom` and `fitOrig` as a fitting
  writes them (an edited catch edited again keeps pointing at the first original).
- App: the editor works on its own copy (up to 4096 notes, 24 undo steps) and leaves the composition in Compose alone.
  `scr_goto` lets a screen ask the app to change screens.

## Checked
- [x] md_song_test: 154/154 on the demo backup and 155/155 on a copy of Terry's backup (the copy unchanged); the new
      checks write over a pad unchanged and edited, listen through the pad, save, load back and put the original back
- [x] make test 75/75
- [x] The app under AddressSanitizer: open, edit, undo, loop markers, clear a step, write over, leave and save, with no
      errors and no sound gaps; the saved backup has the edited catch on pad 1 pointing at its original
- [x] Pictures at every text size; QEMU pictures of the device build
- [ ] On the RG280V itself (Terry)

## Open questions
- There is no "Keep only the loop" (cut the catch down to the loop) yet: the loop markers decide what the pad plays,
  and the notes outside stay in the catch. Worth adding if Terry wants shorter catches on the shelf.
- A note's preview uses the layer's first note's sound, without the pad's own sound settings; Start hears it with them.
