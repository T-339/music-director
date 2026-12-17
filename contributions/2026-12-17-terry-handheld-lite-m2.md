---
title: Music Director Lite, milestone M2 (catch and Compose)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-17
status: trying it
files: handheld/lite/compose.c (new), handheld/lite/screens.c, handheld/lite/main.c, handheld/lite/lite.h, handheld/lite/Makefile, handheld/lite/tools/check_run.py, handheld/lite/README.md, handheld/lite/pictures/m2-*.png, handheld/lite/pictures/*-view.png, handheld/lite/opk/md-lite.opk
idea-board: handheld/lite/planning/05-build-plan.md (M2), 04-brief.md (core loop, Compose, button map)
---

## What changed
L1 catches the band's last 4 bars: the band's columns flash, a block of the playing parts' colours flies into the
Compose tab and "Caught!" shows. On Chords, L1 records a take and Start keeps it as a catch. The Compose tab shows a
catch's name (Left/Right for the others, newest first) and a row per part in the part colours: Y hears a part alone,
X leaves it out, Start plays the catch with a playhead. A goes into a part's notes, where B Y X A put notes in (held
for longer ones) and R1 held gives delete, undo, copy, paste, quantise and back. Each picture now also has a `-view`
copy that looks like the device's landscape screen.

## Why
M2 of the Lite build plan: the "catch" and "shape" steps of the core loop (04-brief.md). Terry called Compose
essential. The `-view` pictures answer Terry's note that the pictures looked the wrong way round on a PC: the raw
ones are the panel's 320 x 480 with tall pixels.

## How to try it
Copy `handheld/lite/opk/md-lite.opk` into Apps on the RG280V and start Music Director Lite. See "Trying M2 on the
RG280V" in `handheld/lite/README.md`.

## Technical notes (for people and AIs)
- md-core unchanged. Band catch: `md_band_catch` (the band's last 4 bars before the player's bar). Catches go on the
  shelf with `md_song_add_catch`, and the pad it puts them on is emptied again (`md_song_empty_pad`,
  `md_player_pad_cleared`): pads are M3's. A catch's "key" is written as the song's key, because Lite's band Key
  doesn't change the song's key and md-core plays a catch moved by song key minus catch key.
- Compose (`compose.c`): notes from `md_song_catch_notes`, kept and edited in Lite per catch (up to 1024 notes,
  32 undo steps); listening is `md_song_notes_scratch` + `md_player_listen(MD_SCRATCH)` with only the kept parts (or
  the one alone) passed in; leaving a part out is `md_song_set_keep`. **For M3:** a pad gets an edited catch with
  `md_song_put_on_pad` then `md_song_pad_overwrite` with the notes Compose holds; the kept parts are md-core's.
- Chords take (`screens.c`): chords timed from the first one, set onto 8ths (the beat under MD_STILL), 1, 2, 4 or 8
  bars, written as a catch with a Pad layer, as the full app's take writes it.
- MD_STILL: a band catch comes from a second `MdBand` with the same settings, run off the clock for 5 bars, so the PC
  and QEMU builds catch the same notes.
- The timing log's last column names the new screens: Compose, Compose notes, Chords take, Help.
- Help has a Note length row on Compose (1/16 to a bar), also the quantise grid (an 8th at least).

## Checked
- [x] Build 6.5 (`handheld/app`, `handheld/core`) untouched; its desktop and RG280V builds compile. In `handheld/`:
      `make test` 75/75 and `make test-api` 193/193 on the PC and under QEMU (`-cpu XBurstR2`, MIPS md_render and
      md_song_test). A fresh container needs plain `make` (the sample pack) before `make test`, and
      `mkdir -p build/song` before `make test-api`.
- [x] Lite `make test` under ASan and UBSan: 63 pictures, no reports, catch, Compose, solo, leave out, a note, undo
- [x] Lite `make test-qemu`: the 63 pictures byte for byte the PC's (4 of 5 runs at first; the one extra picture came from a
      held note; fixed, then 2 of 2)
- [x] OPK 7.9 MB holds only md-lite, default.gcw0.desktop, icon.png and md-lite.pack: no personal data, no firmware
- [ ] Terry on the RG280V: the fly-in, the note editing, the timing log with Compose playing
- [ ] No console errors / `tools/smoke.py` (the web app wasn't changed)

## Open questions
- Leaving the notes is R1 + B, because inside the notes B is a note (the brief's "face buttons are your instrument").
  If that feels hidden, B could leave the notes and the notes be on Y X A plus R1 + B.
- Edits aren't saved yet (M3 brings the autosave). Copy and paste are one bar of one part at a time.
