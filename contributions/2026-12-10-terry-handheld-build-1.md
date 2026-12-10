---
title: Handheld MD Build 1: your song on Pads, Catches and Song, saved back for the phone
who: Terry (T-339)
ai: Claude Code
date: 2026-12-10
status: ready
files: handheld/app/*, handheld/core/md_song.c, handheld/core/md_song.h, handheld/core/md_json.c, handheld/core/md_json.h, handheld/tools/md_song_test.c, handheld/tools/save_check.js, handheld/tools/phone_load_check.js, handheld/Makefile, handheld/BRIEFING.md
idea-board:
---

## What changed
The first build of the handheld app (`md-app.opk`, "MD Build 1"). It plays your song from the phone's backup:

- **Pads** play your pads on the loop, or straight away.
- **Catches** lists your catches, starred first. You can change the stars and play a catch on its own.
- **Song** plays the song from the top or from any block, or loops a section.

You can move pads and change each pad's sound (the phone's eight settings, in the phone's steps). Saving writes a
backup file the phone loads with its own "Load a backup file…". Band, Compose, Drums and Media are still the
mock-up.

## Why
Terry: "lets get on with the handheld build", and "all versions can be compatable with eachother". This is Phase 2's
first real build. Changes made on the handheld go back to the phone, and nothing else in the backup is touched.

## How to try it
1. Your backup should already be in the handheld's Home folder (the newest `.json` there is loaded).
2. Copy `md-app.opk` to **Apps**, then start **MD Build 1**.
3. On Pads, press A on a pad and it comes in on the loop; Y starts one straight away.
4. Press R2 on a playing pad, move it with the D-pad and press A: it swaps places and keeps playing.
5. Press X on a pad to change its sound, and press Y in there to hear it.
6. On Catches, X adds a star and Y plays the catch alone.
7. Settings → Save changes writes `music-director-backup-handheld.json` in Home.
8. Copy that file to the phone and use Song tab → "Load a backup file…": the moved pads, pad sounds and stars
   are there.

## Technical notes (for people and AIs)
- md-core (`md_song.h`) gains what the screens need:
  - pad and catch details: `md_song_pad`, `md_song_catch`, `md_song_catches`. Catches now keep their name, stars
    and `made`.
  - changes: `md_song_set_stars`, `md_song_set_pad_fx`, `md_song_swap_pads`, and `md_song_changes` to count them.
  - on the player: `md_player_pad_now`; `md_player_stop_pads` (the phone's "Stop all pads": playing pads stop at
    the next bar); `md_player_swap_pads`; `md_player_listen` (the shelf's "Play alone": kept layers, on the band's
    path, joining the loop as `launchClip` does).
  - `MdPlayerState` adds when waiting pads come in, when playing pads started, the song block playing, and the
    clock's next step time.
- `md_song_save` writes the backup again:
  - It re-reads the text it was loaded from and writes `music-director-pads` (reordered, each entry kept whole, the
    settings changed only for the keys that changed) and `music-director-clips` (stars, and `saved: true` as the
    phone does when starring).
  - Every other key is written back as it was.
  - The writer matches `JSON.stringify`: no spaces, the same escapes, numbers in JavaScript's form (checked against
    Node on 200,000 numbers).
  - Each number keeps its own text when read for saving (`md_json_parse_ex`). uClibc on the RG280V reads some
    numbers back a hair off (2.8499999999999996 came back as 2.85), and keeping the text means numbers the handheld
    didn't change can't change.
  - New numbers (stars, settings on the phone's slider steps) are written in their shortest form, e.g. 1.05.
  - `saved` moves on by the time since loading, independent of the handheld's clock.
  - `md_song_saved` resets the change marks, so the next save starts from the new text.
- The app (`handheld/app`):
  - `main.c` is the screen test's main without the speed and tearing tests: the same picker, slides and layered
    drawing (the chip's colour order, changed rows only), the drawing thread at niceness 10.
  - It adds saving (written whole to a `.part` file, then renamed), `md-handheld.cfg`, a Select menu (save, quit),
    and `MD_PRESS` for scripted button presses on a PC.
  - `screens.c` keeps the mock-up screens as they were and adds the real Pads, Catches, Song and Settings.
  - Catch names are shown in the fonts' letters: the ellipsis and quote marks are mapped, anything else becomes `?`.
- Tests:
  - `make test-api` in `handheld/` runs 30 checks, including the byte-for-byte save of an unchanged backup and
    loading a changed one again.
  - `tools/save_check.js` lists what a save changed.
  - `tools/phone_load_check.js` loads a backup into the phone app through its restore button in headless
    Chromium.

## Checked
- [x] `make test` 55 of 55, `make test-song` 13 of 13, `make test-api` 30 of 30 (also 30 of 30 built for MIPS under
      the emulator, with the same saved file byte for byte)
- [x] Terry's own backup: saved unchanged it comes back byte for byte. Saved after moving pads, changing a pad's
      volume and bass and starring catches, only those parts differ (`save_check.js`), and the phone app (main) loads
      it with the right pads, settings and stars and no page errors
- [x] The app on a PC (virtual screen) with scripted presses: pads come in on the loop, a moved pad keeps playing,
      stars re-sort the shelf, the song starts and stops, save works; sound file has music where expected, 0 gaps
- [x] RG280V build with no warnings; under the MIPS emulator it runs, saves and quits with 0 sound gaps
- [ ] On the device itself: Terry's test

## Open questions
- Song line editing, putting catches on pads, keeping or leaving out layers, and recording sections aren't in Build 1
  (the app says which comes later). Which does Terry want next?
- The phone shows "DRUM_STYLES is not defined" once when loading Terry's backup (with or without the handheld's
  changes). That's an existing phone bug, already suggested as a separate task.
