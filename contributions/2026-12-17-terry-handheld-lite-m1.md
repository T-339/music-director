---
title: Music Director Lite, milestone M1 (Band, Chords and the timing log)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-17
status: trying it
files: handheld/lite/main.c, handheld/lite/screens.c, handheld/lite/lite.h, handheld/lite/Makefile, handheld/lite/tools/check_run.py, handheld/lite/README.md, handheld/lite/pictures/m1-*.png, handheld/lite/opk/md-lite.opk
idea-board: handheld/lite/planning/05-build-plan.md (M1)
---

## What changed
Lite now opens on a working Band tab: the band plays softly, each part has its own colour and a column that rises
and falls with what you hear, and you pick and change Energy, Style, Tempo, Key, Kit and each part's level, with Y
to hear a part alone and X to leave it out. The Chords tab is a pocket chord instrument (Y X A B, R1 for four more,
the D-pad held to change the chord) that the band follows. The tab highlight glides, beat lights pulse in the top
bar, and every run writes a timing log Terry can copy off the handheld.

## Why
M1 of the Lite build plan: the home tab and the chord instrument in the RG280V case style, with the look and motion
rules of 06-look-motion-sound.md, and the measurements (sound load, gaps, drawing time) that decide the buffer and how
much motion the chip can afford.

## How to try it
Copy `handheld/lite/opk/md-lite.opk` into Apps on the RG280V and start Music Director Lite. See "Trying M1 on the
RG280V" in `handheld/lite/README.md`. Afterwards, copy `md-lite-timing.txt` from Home over the USB cable.

## Technical notes (for people and AIs)
- md-core is unchanged. Lite makes the full app's empty song in memory, an `MdPlayer` on it, and drives the band
  with `md_player_band`, `md_band_set`, `md_player_band_levels` and `md_player_set_bpm`; the kit goes through
  `md_song_set_sound` + `md_player_sound`. Chords play through `md_player_play_at` (the pad lane, organ), tagged and
  let go with `md_release_tag`; `md_band_follow_chord` makes the band follow. The sound callback calls
  `md_player_run` before each 512-frame render, as the full app does.
- `LITE_PART` (screens.c, declared in lite.h): one name, tag and colour per part, in md-core's layer order.
- Drawing: screens mark changed areas (`lite_mark`, up to 6, else the whole screen); main.c draws only those, clipped,
  and sends only those to the texture, at most 20 times a second. `lite_tick` (20 a second, and after each button)
  reads the meters and the band and runs the animations; it returns whether anything is still moving.
- Motion: `Lite.motion` (Help) and `Lite.calm_auto` (on above 75% sound load for a second, off after 3 s below 60%).
- Timing log: `md-lite-timing.txt` in $HOME (the run before kept as `md-lite-timing-before.txt`), a line a second and
  a SUMMARY line on quitting; at most 7200 lines.
- Test mode: MD_PRESS now holds (`+Y`), lets go (`-Y`), and lets go of a plain press after 0.6 s. MD_FRAMES saves a
  picture only once nothing moves, and checks it against a whole redraw. MD_STILL=1 holds the live readings steady so
  the QEMU pictures can match the PC's byte for byte.
- A Chords take is left for M2 (it needs the catch-making); Start on Chords plays and stops the band.

## Checked
- [x] Build 6.5: `make test` 75/75 and `make test-api` 193/193 on the PC and under QEMU (`-cpu XBurstR2`, MIPS
      builds of md_render and md_song_test); the full app's desktop build and md-app.opk build
- [x] Lite `make test`: the scripted run under ASan and UBSan, 25 pictures, no reports, visiting Band and Chords
- [x] Lite `make test-qemu`: the 25 pictures byte for byte the PC's
- [x] The OPK holds only md-lite, default.gcw0.desktop and icon.png (no personal data, no firmware)
- [ ] No console errors / `tools/smoke.py` (the web app wasn't changed)
- [x] Old saved catches, pads and songs still load (nothing saved or loaded in Lite yet; md-core unchanged)

## Open questions
- Under QEMU the sound took about 25% of the time; the real figure on the RG280V is what the timing log is for.
- The chords play on the band's pad part, so Pad's level on Band also sets their volume. A separate Chords sound
  and level could come with Help's Chords settings.
