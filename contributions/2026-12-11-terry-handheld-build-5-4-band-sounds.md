---
title: Handheld Build 5.4, each band part's sound and the band's effects
who: Terry (T-339)
ai: Claude Code
date: 2026-12-11
status: ready
files: handheld/core/md_song.h, handheld/core/md_song.c, handheld/core/md_engine.c, handheld/core/README.md, handheld/tools/md_song_test.c, handheld/app/screens.c, handheld/app/main.c, handheld/app/README.md, handheld/app/opk/default.gcw0.desktop, handheld/BRIEFING.md
idea-board:
---

## What changed
On the handheld's Band screen, X on a part opens Part sound. It has the part's instrument (the synth sounds, the phone's sampled
picks, then all 128), nine knobs for its shaping (EQ, tone, resonance, drive, reverb, echo, pan), its level, on/off
and alone. Lead and Rising share the voices that take turns. Band effects has the phone's reverb, echo, repeats,
drive, pumping, width, warmth and gated snare, with the phone's defaults and "Put back". Everything is saved where
the phone keeps it. Band's Bass and Pad columns now light, columns light relative to each part's setting, and a part
the arrangement has left out says "resting".

## Why
Terry tried Build 5.3: "there's no option to change the instrument", "I can't go into the lead part and change its
sound", "take off that horrible reverb", and Acoustic, Pad and Bass didn't light on Band though they were on.

## How to try it
Start "MD Build 5.4", go to Band, press Start, pick a part with Left/Right and press X. L2/R2 on the instrument
changes it, A lists them all; L2/R2 turn the knobs. "Band effects" (or R1 then X on Band) has the effects. Save from
the Select menu and load the backup on the phone: the same sounds and effects are there. On a PC, `make shots` in
`handheld/app` writes `pop-band-*.ppm`.

## Technical notes (for people and AIs)
- md-core: `MdSound` in `md_song.h` holds `st.fx`, `st.gate`, `st.layFx`, the instrument names and the lead
  rotation. `md_song_set_sound` keeps a change (flags `sound_changed` and `lay_set[]`), `md_player_sound` gives it
  to the engine and the band, and `save_sound` in `md_song_save` writes only what changed (st.leads: the twelve synth
  voices on or off, sampled ones added or switched off).
- Meters: voices sent to the ducking (bass, pad) or the guitar's input weren't tagged with their layer, so Bass and
  Pad never lit (`md_engine.c`, the voice's `meter`). Sound unchanged.
- The Band screen's meters are read before the part's level (the app divides by it), and the column lights up to
  the setting.
- Screens: `draw_partsound`, `draw_snd_list`, `draw_bandfx` and their `press_` functions in `app/screens.c`
  (pop-ups 12, 14 and 13 on Band). The choices are the phone's `SOUND_OPTS`, `LEADS` and `GM_PICKS`.
- Alone moved from X on Band to Part sound (Y there).

## Checked
- [x] `md_song_test`: new Build 5.4 checks (nothing to save when unchanged; changed, heard, saved in the phone's
  places, loads back the same, saves again byte for byte), on the demo backup and on a copy of Terry's
- [x] A scripted run with AddressSanitizer and UBSan through Part sound, the lists and Band effects, changing
  sounds, then saving: no errors, no sound gaps; only the changed settings differ in the saved backup
- [x] `make shots` on a copy of Terry's backup; `make test` 75/75; Terry's backup unchanged

## Open questions
- Terry says the sound is "tinny and scratchy" through wired headphones. Build 5.3 didn't change the sound (byte
  for byte), and the handheld plays the phone's "lite" sound, as Terry's phone is set. Terry's own settings are
  heavy (pumping 100%, reverb 60%, echo repeats 70%, guitar drive 95%, the guitar with +12 dB bass and full extra
  reverb and echo, gated snare): Band effects can now turn them down. Does the phone sound the same through those
  headphones?
