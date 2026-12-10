---
title: Handheld MD Build 4 - the media player (music and video from the storage card)
who: T-339
ai: Claude Code
date: 2026-12-10
status: trying it
files: handheld/app/media.c, handheld/app/media.h, handheld/app/media_dec.c, handheld/app/media_dec.h, handheld/app/main.c, handheld/app/screens.c, handheld/app/screens.h, handheld/app/app.h, handheld/app/Makefile, handheld/app/opk/default.gcw0.desktop, handheld/third_party/, handheld/tools/to_handheld_video.sh, handheld/tools/to_handheld_video.bat, handheld/app/README.md, handheld/BRIEFING.md
idea-board:
---

## What changed
The handheld's Media screen is real: it plays MP3, FLAC, WAV and Ogg files from the storage card, under the pads and
the song if you like, and MPEG-1 videos full screen. A small script for the PC turns any video into the kind it plays.

## Why
Phase 4 of the handheld plan: music and video at low cost to the rest, decoded on its own thread into a buffer and
streamed from the card.

## How to try it
1. Copy `handheld/app/md-app.opk` into the RG280V's Apps folder and start **MD Build 4**.
2. Copy some music onto the storage card (any folder). For videos, drag them onto `handheld/tools/to_handheld_video.bat`
   on the PC (needs ffmpeg) and copy the `.mpg` files over.
3. L1, then down and right to Media. A plays, Left/Right skip 10 seconds, L2/R2 volume, X "under the band".
   Start some pads with music playing to play along. A video takes the screen; B stops it.

## Technical notes (for people and AIs)
- `media.c`: the file list (the second card found by `/dev/mmcblk1` in `/proc/mounts`; `MD_MEDIA=folder` on a PC), a
  decoder thread, a lock-free ring buffer (4 s) read by the sound callback (`media_mix`), a queue of 4 video pictures.
  Pausing, skipping and starting fade over 256 frames. The video's clock is the sound heard, run on smoothly between
  callbacks.
- `media_dec.c`: one interface over dr_mp3, dr_flac, dr_wav, stb_vorbis and pl_mpeg (in `handheld/third_party`, as
  downloaded; see its README for licences). An MP3's length comes from its Xing/VBRI header or its bit rate.
- The sound now opens even with no backup in Home, so the player works without a song.
- R1 on Media looks on the card again; the log notes the decoder's share of the chip, and pictures skipped per video.

## Checked
- [x] Every format plays at the right pitch on the PC and as a MIPS build under QEMU; stereo kept; 22/44.1/48 kHz converted
- [x] Music under Terry's pads: no sound gaps; clean under ASan/UBSan
- [x] A converted video plays with its sound, skips 10 s, pauses and stops; 0 pictures skipped on the PC
- [ ] On the RG280V itself: the decoder's cost and skipped pictures (in md-app.log)

## Open questions
- Should video be allowed while the pads play, or should starting a video stop them?
- A playlist, shuffle or repeat?
