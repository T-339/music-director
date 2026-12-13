---
title: Handheld Build 6.1, deleting a catch keeps its pads
who: Terry (T-339)
ai: Claude Code
date: 2026-12-13
status: trying it
files: handheld/core/md_song.c, handheld/core/md_song.h, handheld/core/README.md, handheld/app/screens.c, handheld/app/main.c, handheld/app/README.md, handheld/app/opk/default.gcw0.desktop, handheld/tools/md_song_test.c, handheld/BRIEFING.md, js/17-shelf.js, js/14-song.js
idea-board:
---

## What changed
Deleting a catch no longer empties the pads that play it. The catch leaves the Catches list, but its pads keep
playing it. It goes for good once no pad plays it.

## Why
Terry's way of working: pick a part out of a catch, put it on a pad, then clear the catch to keep Catches tidy. Before,
deleting the catch emptied those pads too.

## How to try it
- Catches: open a catch that's on a pad (its "Add to pads" row says which). Pick "Delete this catch" and press A twice.
  The "Sure?" row now says "Pad N keeps it".
- The catch leaves the list. On Pads, that pad still plays it, and still does after the app is closed and opened again.
- Delete the pad (X on it, Delete pad): the catch then goes for good at the next save.

## Technical notes (for people and AIs)
- `md_song_delete_catch` no longer empties pads. A catch that pads play becomes "off the shelf": `Clip.off`, saved as
  `"shelf": false` on the catch, and shown by `MdCatchInfo.off_shelf`. A catch on no pad is gone as before.
- At each save, `clip_dropped()` leaves out deleted catches and off-shelf ones no pad plays any more.
- The return value is now the pads that keep the catch (before, it was the pads emptied).
- Add to pads, putting one layer on a pad, and Delete all refuse a catch that's off the shelf.
- The app's Catches list (`sort_catches`) leaves off-shelf catches out. A pad still names its catch.
- Phone app:
  - `renderShelf` (js/17-shelf.js) hides `shelf: false` catches. Its pads play them as usual. The phone's own Delete
    still empties pads.
  - js/14-song.js: drawing the Song tab at start-up no longer gives a page error ("DRUM_STYLES is not defined") for a
    song with drum machine rows, before 24-drums.js has run.

## Checked
- [x] `md_song_test` 171/171:
  - a catch on pads deleted goes off the shelf and its pads still play it; saved and loaded, it is still off the shelf
  - a catch on no pad is gone
  - once its pads are emptied, the catch is gone at the next save
- [x] `make test` 75/75
- [x] The phone's own code loads a backup with off-shelf catches: pads as in the file, the song plays, no page errors
- [x] On the handheld (PC build, AddressSanitizer), a catch on pad 1 was deleted. In the save, 24 catches were kept, one
  marked off the shelf, and all 16 pads still played theirs.
- [ ] On the RG280V

## Open questions
- Should the phone's own Delete work the same way?
