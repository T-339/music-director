---
title: Handheld Build 6.0, the second batch and the way of working end to end (Chords takes, tempo, hold for length, songs, band phrasing, master and record to a file)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-13
status: trying it
files: handheld/app/main.c, handheld/app/app.h, handheld/app/screens.c, handheld/app/screens.h, handheld/app/README.md, handheld/app/opk/default.gcw0.desktop, handheld/core/md_core.h, handheld/core/md_internal.h, handheld/core/md_engine.c, handheld/core/md_band.c, handheld/core/md_song.c, handheld/core/md_song.h, handheld/core/README.md, handheld/tools/md_song_test.c, handheld/tools/md_play.c, handheld/app/pictures/build-6-0/, handheld/BATCH.md, handheld/BRIEFING.md
idea-board:
---

## What changed
The four batch items, then what was missing for Terry's way of working from start to finish:
- **Chords records takes** you can loop, keep as a catch, put on a pad or send to Compose.
- **Tempo** can be set on Drums and in Settings.
- In Compose, **holding a button makes a longer note**.
- **Songs**: open another song, or start a new one.

Going through the way of working added these:
- The band's phrasing has **more life**: accents, grace notes, turns, triplets and passing notes.
- **One part of a catch** can go onto a pad on its own.
- **Chords played while a section records** goes into the section.
- A **Master** for the whole song.
- **Record the song to a WAV file.**

## Why
Terry works like this: listen to the band, then catch what it plays. Pick out the parts he likes and edit them or put
them on pads. Play the pads into an arrangement with the drums, and play Chords over the top. Record all of that live,
then master the song as a whole, as on the BOSS BR-80. Each step should lead to the next without a dead end.

## How to try it
- **Band**: listen with Feel at 60 to 80%. The lead now leans on some notes and plays others lighter. Now and then it
  adds a grace note, a turn, a triplet or a passing note. The bass sometimes walks into a new chord, and the hats
  sometimes play a triplet into a new bar. Turn Feel to 0% and the ornaments stop.
- **Catches**: open a catch (A), pick a layer such as Lead, and press **R2**. You'll see "Just the lead on pad N".
- **Pads**: start some pads and the drums (Drums, Start), then press **L2** to record into a section. Go to Chords
  (hold L1, press X), press **Start**, play, and press **Start** again. Go back to Pads and press **L2** to stop. The
  toast says "Added N bars to section X, with your Chords", and the take plays in the section where you played it.
- **Song**: **L2** opens the Master. Try the Style presets (Punchy, Warm, Wide…), then the Low, Middle, High, Glue,
  Loudness and Width rows. "Record to a file" plays the song from the top and writes it to **Music** on the card.
  The Media screen plays it back.
- **Song**: **R2** opens Songs. Use "New song" to start a new song, or open one from the list.
- **Drums** or **Settings**: the Tempo row. Left/Right changes it by 1, L2/R2 by 5.
- **Compose**: hold B, Y, X or A. The note grows while you hold it.

## Technical notes (for people and AIs)
**md_band.c**
- Each motif note has a weight, `w`. With the brain on, `flourish()` (Feel × 1.25, up to 1) sets how often each
  ornament comes.
- The lead's ornaments (at most one a bar):
  - a grace note (not kept in a catch: it's shorter than a sixteenth)
  - a turn (a triplet of the notes above, on and below)
  - a quarter-note triplet
  - a passing note on the step before the next motif note
- The bass plays an approach note on step 15 when the next bar's chord changes.
- The hats play a triplet across steps 14 and 15 of every fourth bar, and the snare flams on beat 4.
- `rec_at` records an ornament on the nearest sixteenth.
- This is the handheld's own: the web app's band doesn't do it. Every existing test still matches.

**md_song**
- `md_song_section_put_catch` covers every pad being full. Its section entry has no `pad` key, with `fx` and `snd`
  null, and the section keeps its own copy of the catch. The phone's code plays it with a pad's plain sound (checked
  with `tools/phone_load_check.js`).
- `md_song_section_put_pad` now goes through the same `sec_put`.
- `MdMaster` is saved as `st.master`. The phone ignores it.

**md_engine.c**
- `master_block` runs before the limiter.
- It is skipped when the settings are flat, so songs without a master sound exactly as before.

**The app**
- `TKSEC` holds Chords takes until the section recording stops. `scr_rec_finish` then puts each one at
  `before + (step - rec_from) / 16`.
- The bounce is a ring taken from the mix after `md_render`, so the media player isn't in it. A soft tanh ceiling from
  -1 dB keeps the file from clipping. `app_bounce_poll` writes a 16-bit stereo WAV.
- `make shots` adds `pop-master`, `pop-songs` and `pop-catch-layer`. The Settings "buttons" shot is one row lower now
  that Tempo is there.

**Tools**
- `tools/md_play.c`: `-human` now sets the band's Feel too.

## Checked
- [x] `make test` 75/75, `make test-api` 168/168, `md_song_test` 169/169. New checks: tempo set, capped and saved;
  the master flat at first, then saved and loaded; a take into a section from a pad and from a catch, saved and loaded.
- [x] The band rendered at Feel 0, 76% and 100% with Terry's song. The overall level is unchanged (RMS within 0.3 dB).
  Over 16 bars the lead had 70, 75 and 80 notes, and catches keep the ornaments.
- [x] The phone's own code loads a backup with a no-pad section entry: section A plays, with no page errors.
- [x] A whole scripted session under AddressSanitizer, with no errors:
  - band, catch, a layer to a pad, pads and drums
  - a section recording with a Chords take going into it (from its catch, since Terry's pads are full)
  - Master, Songs and Compose
- [x] Record to a file: a 16.4 s song came out as a WAV, stopped by itself, peak -0.08 dBFS, RMS -9.8 dBFS.
- [x] The MIPS build's pictures under QEMU are the same as the PC's, apart from the backup's file name.
- [ ] On the RG280V: the load with the master on, a bounce of a whole song, and how the band's new phrasing sounds.

## Open questions
- Is one ornament every two bars at Feel 76% the right amount, or should it have its own setting?
- Triplets are kept in a catch on the nearest sixteenth (catches are in sixteenths, on the phone too). Should catches
  gain a finer timing, for the handheld at least?
- The BR-80 also mixes each track. Should the Master get per-section or per-pad levels next?
