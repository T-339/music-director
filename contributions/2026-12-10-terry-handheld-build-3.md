---
title: Handheld MD Build 3 - catches onto pads, empty pads, kept layers, the song line and undo take
who: T-339
ai: Claude Code
date: 2026-12-10
status: trying it
files: handheld/core/md_song.c, handheld/core/md_song.h, handheld/app/screens.c, handheld/app/main.c, handheld/app/opk/default.gcw0.desktop, handheld/tools/md_song_test.c, handheld/tools/save_check.js, handheld/tools/phone_load_check.js, handheld/app/README.md, handheld/core/README.md, handheld/BRIEFING.md
idea-board:
---

## What changed
The handheld can now put a catch on a pad, empty a pad, keep or leave out a catch's layers, add and take out
blocks of the song line, and undo a section's last take, the same way the phone does. Everything is saved into the
backup the phone loads.

## Why
Terry asked for the next build. These were the phone features listed as missing after Build 1, so the handheld can
look after the pads and the song without going back to the phone.

## How to try it
1. Copy `md-app.opk` into Apps on the RG280V and start **MD Build 3**.
2. Pads: X on a pad, Up to "Empty this pad", A twice. The pad empties; the catch is still in Catches.
3. Catches: A on a catch. A on a layer keeps it or leaves it out. A on "Add to pads" puts it on the first empty pad.
4. Song: X adds a block after the picked one (pick the section, A). Y takes the picked block out. Down to the
   sections, then Y twice undoes that section's last take.
5. Quit (it saves), copy `music-director-backup-handheld.json` to the phone and load it with "Load a backup file…".

## Technical notes (for people and AIs)
- md-core: `md_song_put_on_pad` (assignPad: first pad with no catch; `{clipId, lane: null, fx: null, snd: null,
  turn: st.turnNew === false ? false : 'end'}`; the catch gets `saved: true`), `md_song_empty_pad` and
  `md_player_pad_cleared` (keeps `turn`), `md_song_set_keep` (writes `c.keep[layer]` true or false),
  `md_song_line_insert` / `md_song_line_remove` (rewrite `SONG.order`; the player makes room for a longer song),
  `md_song_takes` / `md_song_undo_take` (pop `sec.takes`, `sec.bars.length = t`; a song or section playing carries
  on, and bars that are gone play nothing).
- Saving writes only what changed: a filled or emptied pad as savePads writes one; `saved` and `keep` on the
  catches changed; `SONG` when the song changed. Everything else stays byte for byte.
- The drum arrangement's per-block edits (`DR.edits`, keyed by block number) aren't moved when blocks are added or
  taken out, as on the phone.

## Checked
- [x] md_song_test: 67 checks (23 new) on the demo backup and Terry's backup, under the memory checker, and on the
  RG280V's C library in the emulator
- [x] save_check: only the expected changes; phone_load_check: the phone loads the saves exactly (pads with their
  turnarounds, kept layers, saved marks, the song line and sections), no page errors
- [x] The desktop app driven through every new feature, including while the song plays, under the memory checker;
  frames reviewed
- [x] The RG280V build in the emulator: the new features, save, and quitting straight away
- [ ] On the RG280V itself (Terry)

## Open questions
- Changing a pad's turnaround, repeating or deleting single bars, clearing a section and the song line's patterns
  are still phone-only. Which of those, if any, are wanted on the handheld?
