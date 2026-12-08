---
title: Save your work (audio files and backups)
who: Terry (T-339)
ai: Claude Opus 5.5
date: 2026-12-08
status: merged
files: js/20-export.js, index.html, css/style.css, HANDOVER.md, tests/export.py
idea-board:
---

## What changed
A new **Save your work** card at the bottom of the Song tab:
- **Save the song as audio** or **Save section A as audio**: plays it through once and makes a WAV file.
- **● Record what I hear**: records anything (a jam with the band, pads, the sketch pad) until you press ■ Stop and save. It's also on the Band tab, next to the other band buttons.
- The finished recording shows with **Download WAV (best quality)**, **Small file** (Opus in WebM, or AAC .m4a on Apple devices, about a tenth of the size, good for Telegram), **Share…** (phones with a share sheet) and a player to listen back.
- **Save a backup file** / **Load a backup file…**: one file holding every catch, pad, section, the song and settings. Loading shows what's in the file first, needs two taps, and can be undone.

Also: buttons that can't be pressed yet are now dimmed everywhere in the app.

## Why
Everything lived only in one browser, so clearing it or changing phone would lose it all. And there was no way to get a finished song out to listen to or share.

## How to try it
1. Record a section from pads (Pads tab), then go to the Song tab and scroll to **Save your work**.
2. Press **Save the song as audio**. Wait for it to play through, then press **Download** or **Share…**.
3. Press **Save a backup file**. On another device (or after clearing), press **Load a backup file…**, pick the file, check the summary and tap **Replace everything** twice.

## Technical notes (for people and AIs)
- `G.lim` (the final limiter) feeds an AudioWorklet loaded from a Blob URL, falling back to ScriptProcessor. Samples are turned into Int16 in the worklet to save memory, then wrapped in a WAV header.
- Recording is real time, so it includes the band brain's feel exactly as heard. A song export stops 2.5s after the last bar (for the reverb tail), or when you stop the song.
- A MediaRecorder on a MediaStreamDestination (also fed from `G.lim`) makes the small file at the same time. Its leading silence isn't trimmed, and WebM files from browsers carry no duration, so some players show no seek bar.
- Inside claude.ai the page can't download directly. It uses the `downloads` capability (`window.claude.use('downloads')`), which allows json, webm and m4a but not wav. There the WAV button is hidden, with a note pointing to the web version.
- Backups copy every `music-director*` key as text. Old state goes into `md-undo-restore` before a load.
- New files after `19-start.js` are self-contained add-ons; HANDOVER.md now says so.

## Checked
- [x] No console errors at phone width and desktop width
- [x] `tools/smoke.py` and `tests/export.py` pass. Song (2 bars at 118 bpm) gave a 4.5s stereo 16-bit WAV with real sound; the section and jam files were right too; stopping early saved what had played
- [x] Backup round trip: wiped catches, pads and song, loaded the backup (catches, section and pad volume came back), then Undo put the wiped state back. A non-backup file is refused.
- [x] Earlier tests (flow, pad options, persistence, band brain, keyboard, stage 3) still pass
- [x] HANDOVER.md updated

## Open questions
- WAV is big. Worth adding MP3/Opus for sharing?
- Inside claude.ai only the backup and the small audio file can be saved; the WAV needs the web version.
