---
title: Handheld Build 5.7, Compose grows (six parts, 16 bars, your own chords, copy and paste, start from a catch)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-11
status: ready
files: handheld/app/screens.c, handheld/app/main.c, handheld/app/README.md, handheld/BRIEFING.md, handheld/app/opk/default.gcw0.desktop
idea-board:
---

## What changed
Compose on the RG280V writes six parts (bass, lead, drums, pad, arp and guitar) in pieces of up to 16 bars. You can
set each bar's chord yourself, copy bars of one part or every part and paste them elsewhere, and start a composition
from any catch. Copy and paste also work in Edit notes, and the two share what was copied, so bars move between a
pad's catch and a composition.

## Why
Terry, after Build 5.6: "we will want to expand the composition later". Offered longer pieces, more parts, copying
bars, your own chords and working from something the band played, Terry said: "ok, all that and the ability to copy
and paste".

## How to try it
1. Compose, R1: **Part** now goes through Bass, Lead, Drums, Pad, Arp and Guitar. On Pad, B Y X stacks a chord on
   one step. On Drums, ▲ gives the toms and crash.
2. R1, **Length**: 8 or 16 bars. **Go to bar** moves the line a bar at a time.
3. R1, **This bar's chord**: ◀▶ sets the chord of the bar the line is in (the key's chords first). **Chords** shows
   "yours".
4. R1, **Copy from this bar**: ◀▶ for how much (1 to 8 bars, this part or every part), A. Move to another bar, R1,
   **Paste at this bar**, A. L2 undoes it.
5. R1, **Start from a catch**: ◀▶ to pick, A. Its notes, chords and sounds come in, in the song's key.
6. In Edit notes (Pad sound, Edit notes), R1 has **Copy from this bar** (also "the loop") and **Paste at this bar**.
   What you copy there pastes in Compose, and the other way.

## Technical notes (for people and AIs)
- App only; md-core is unchanged. Compose's parts map to band layers through `PLAY[]`; new parts are written as the
  band writes them: `{"lane":"pad","kind":"pad","inst":...}`, `{"lane":"arp","kind":"arp","inst":...}` and
  `{"lane":"guitar","kind":"pc","mute":false,"tone":"gm:N"}` (no `tone` for the synth guitar). Drums in Compose are
  `MD_DRUM_*` with a tom's pitch in `CNote.x`, written as `kind` `tom` with `m`, or `crash`.
- `CMAX` is 4096; undo keeps 24 snapshots, each allocated to its size, holding the notes, the length and the chords.
- Your own chords: `CP.chords == 99`, `CP.own[16]` as root * 2 + minor. The first own chord copies the current chords
  into every bar first.
- The clipboard (`CLIP`) holds notes as heard (MIDI pitch, the tom's pitch for drums) by band layer, from the start of
  what was copied, plus the step within the bar it started on (for Edit notes' "the loop"). A one-part paste into
  another layer moves by whole octaves toward the part's usual place.
- Start from a catch reads `md_song_catch_notes` (kept layers only), moves pitches into the song's key by the
  smaller way round, takes the catch's chords as your own, and the sounds from `md_song_note_json` of each layer's
  first note.

## Checked
- [x] make test 75/75, make test-api 154/154, md_song_test 155/155 on a copy of Terry's backup (the copy unchanged)
- [x] The app under AddressSanitizer, three scripted runs: all six parts, 16 bars, copy and paste every part, your own
      chord, play, save, start from a catch, undo; Edit notes copy, paste, write over the pad; Edit notes' lead pasted
      into Compose's bass (four octaves down) and lead, and refused by drums. No errors; the saved catches had the
      expected layers, notes, chords and sounds
- [x] Pictures at every text size, and new ones of Compose (copy, started from a catch, pad, drums); QEMU pictures of
      the device build match the PC's (all but Media, which shows a home path)
- [ ] On the RG280V itself (Terry)

## Open questions
- Pasted notes in Edit notes take whole-step lengths and the layer's first note's sound and velocity, like new notes.
- A catch longer than 16 bars comes into Compose cut at 16 bars (the toast says how many notes were left out).
