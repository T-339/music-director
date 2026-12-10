---
title: Handheld MD Build 2 - recording sections on Pads, and the sound's load
who: T-339
ai: Claude Code
date: 2026-12-10
status: trying it
files: handheld/core/md_song.c, handheld/core/md_song.h, handheld/core/md_json.c, handheld/core/md_json.h, handheld/app/screens.c, handheld/app/screens.h, handheld/app/main.c, handheld/tools/md_song_test.c, handheld/tools/save_check.js, handheld/tools/phone_load_check.js, handheld/app/README.md, handheld/core/README.md, handheld/BRIEFING.md
idea-board:
---

## What changed
On the handheld, L2 on the Pads screen now records what you play into a section of the song, as the phone's
Record button does. The recording is saved into the backup, so the phone gets the new or longer section.
The sound now asks the handheld to run it first, and the log says how much of the sound's time is its own work.

## Why
Terry tested Build 1 and found no way to record while playing pads. Build 1's log also showed the sound's load
going over 100% of a buffer at moments (no gaps, nothing heard). The earlier engine test showed about half of
that is the sound waiting for other programs, so priority is the fix to try first, with a log to prove it.

## How to try it
1. Copy `md-app.opk` to Apps on the RG280V and start MD Build 2.
2. On Pads press L2, pick a section (or "New section"), set Length with Left/Right, press A.
3. Start some pads. The top bar shows REC in red with the bars kept. Press L2 to stop (or let the length run out).
4. Go to Song: the section is there and plays. Quit or save, copy `music-director-backup-handheld.json` to the
   phone and load it with Song tab, "Load a backup file…".

## Technical notes (for people and AIs)
- md-core: `md_player_record`, `md_player_record_stop`, and the three steps `md_player_record_take`,
  `md_song_take_prepare`, `md_song_take_commit` (the slow part runs without the sound's lock). `md_song_set_rec_loops`.
  `MdPlayerState` gains `recording`, `rec_section`, `rec_bars`, `rec_limit`, `rec_from`; `MdSongInfo` gains `cur`
  and `rec_loops`. `md_json_copy` and `md_json_append`.
- The song keeps the backup's SONG, shelf and pads JSON (numbers keep their own text). A take is written as
  songRecordStep and snapshotBars write one: entries `{pad, fx, snd, clipId, lane, off, src}`, the section's own
  catch copies (`snap...` ids, `snap: true`), `takes`, the song line and `cur`. `md_song_save` writes
  music-director-song2 only when a section was recorded.
- Recording length on the handheld starts from st.recLoops; changing it there isn't saved.
- The app's sound thread asks for SCHED_FIFO priority 20, or niceness -10; the log line says which.
- The web app itself is unchanged, so HANDOVER.md didn't need changing.

## Checked
- [x] `make test-api` 44 of 44 on the demo backup and Terry's backup, also with the address checker, and under
      the MIPS emulator (its save matches the PC's apart from the time-based copy names)
- [x] `tools/save_check.js`: only pads, stars, saved marks and recorded sections change; old bars, takes and copies
      are kept exactly
- [x] `tools/phone_load_check.js` against the web app on main: SONG loads exactly as in the file, every section plays,
      no page errors (saves from the PC app, the test, and the RG280V build under the emulator)
- [x] The app on the PC and the RG280V build under the emulator: recording into A and a new B, 0 sound gaps
- [ ] On the RG280V itself (Terry)

## Build 2.1 (same day)
Terry's log from the RG280V: recording worked (6 bars into a new B, saved, 0 gaps), but the app crashed on
quitting, after saving. The system refused both priority requests. Build 2.1: quitting on the handheld no longer
frees memory piece by piece (a PC check still does, under the memory checker); a crash writes the step it was on to
the log; a normal quit ends with "quit: closed"; the drawing thread is at niceness 19 (was 10), because the log showed
the sound waiting while the screen drew (its own work peaked at 40-54% of a buffer, its time at 90-117%).

## Build 2.2 (same day)
Terry: it didn't crash, it froze. Build 2.2 writes each quitting step to the log as it starts, and after the save a
6-second timer closes the app if quitting is stuck, writing "stuck for 6 s while: (step)" to the log. Checked: every
place that holds the sound still lets go on every path; on the PC a forced hang closed itself after 6 s with the
right step named; the RG280V build in the emulator recorded 5 bars into B, saved and ended "quit: closed".
- [ ] On the RG280V itself (Terry): record, quit, send md-app.log

## Build 2.3 (same day)
Terry's 2.2 log ended at "quit: closing the sound", with no "stuck" line, so the timer signal never reached the
app (blocked when the app started, or the app stuck inside the system where signals wait). Build 2.3 watches with a
thread instead, and when quitting is stuck it logs every thread's state, kernel wait and system call before ending
the app; pausing the sound is its own step; the log names the sound driver and the blocked signals at the start.
- [x] PC: a copy made to hang while pausing, started with the timer signal blocked, was caught and ended after 6 s
- [x] PC and the RG280V build in the emulator: a normal quit ends "quit: closed"
- [x] On the RG280V (Terry): a quick quit ended "quit: closed". The log shows SDL's sound driver is ALSA, and that
  the launcher starts the app with the timer signal ignored (signal 14 on MIPS), not blocked
- [ ] More quits on the RG280V, after playing and after recording: Build 2 froze after a long session, 2.2 after a
  quick one, so one good quit doesn't prove it's gone

## Build 2.4 (same day)
Terry's next 2.3 log (3.5 minutes of pads, sounded good, closed "after a slight delay"): the delay was the watcher.
Closing the sound got stuck, and the watcher showed the app's main thread already ended (state Z) inside
SDL_CloseAudioDevice, the sound thread gone, and SDL's timer, ALSA hotplug and the graphics driver's disk cache
threads still waiting. So the app could never end by itself. Build 2.4 on the handheld: save, pause the sound, close
the screen (renderer, window, video), then end at once with _exit; the system closes the sound device.
- [x] The RG280V build in the emulator: recorded, saved, ended "quit: closed (the system closes the sound)"
- [x] PC: the long way still ends "quit: closed"
- [x] On the RG280V (Terry): after 10 minutes (pads, then the song), it closed straight away, "quit: closed (the
  system closes the sound)", 0 gaps
- Seen in that log: playing the song filled all 64 voices and cut 1741 notes short over about two minutes (the sound's
  own work peaked at 81% of a buffer). To look at next if it's audible.

## Open questions
- Does the handheld allow real-time priority for the sound? The log's "sound thread:" line will say.
- If the worst moments are still high with "its own work" low, the waiting is the cause; if its own work is high,
  the choir pad sound with many pads is the cost (two voices a note), and we can talk about fewer voices.
