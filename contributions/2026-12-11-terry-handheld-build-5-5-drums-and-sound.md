---
title: Handheld Build 5.5, the drum machine, sound made for the RG280V, and a handheld of its own
who: Terry (T-339)
ai: Claude Code
date: 2026-12-11
status: ready
files: handheld/core/md_engine.c, handheld/core/md_internal.h, handheld/core/md_core.h, handheld/core/md_song.h, handheld/core/md_song.c, handheld/core/md_band.h, handheld/core/md_band.c, handheld/core/README.md, handheld/tools/md_song_test.c, handheld/tools/md_play.c, handheld/tools/md_render.c, handheld/app/app.h, handheld/app/main.c, handheld/app/screens.c, handheld/app/README.md, handheld/app/opk/default.gcw0.desktop, handheld/BRIEFING.md
idea-board:
---

## What changed
The handheld's Drums screen is a working drum machine: start, two verses, fills and an ending, in 13 styles and any
kit, in time with the pads and the band, and recorded into sections. The handheld has its own sound now: a smoother
reverb, cleaner sampled instruments, no hard clipping, and a Sound out setting that shapes the sound for the
built-in speaker. With no backup it starts a new song, and the screens no longer talk about the phone.

## Why
Terry asked for the drum machine to work, for the handheld to be stand-alone ("the ability to share files is all it
really needs"), and for the best sound the RG280V can make, through headphones and through its one speaker, which
may be miked up and recorded, "not trying to stay true to the phone build".

## How to try it
1. Copy `md-app.opk` into Apps and start **MD Build 5.5**.
2. **Drums** (L1 picker): Start begins with the intro; A and Y switch verse A and B at the next bar; X plays a fill;
   B plays the ending and stops. Left and right change the style and kit. Start the band or a pad too: they share
   the beat, and the band's own drums rest while the machine plays.
3. Pads, L2: record a section while the drums play; the drums are in the recording.
4. **Settings → Sound out**: Auto (follows the headphone socket), Headphones or Speaker. Take the headphones out with
   Auto chosen: the sound moves to one channel, loses the deep bass and gets louder.
5. Start the app with no backup in Home: a new song (A minor, 100 bpm). Band, Start, R2 catches onto pad 1.

## Technical notes (for people and AIs)
- Drum machine in md-core: `md_player_dm_start`, `_verse`, `_fill`, `_end`, `_stop`, `_options`, `_state` (a port
  of the web app's `dmDecide`), `md_band_drum_machine` (the band's drums rest), recorded bars as `dm: true` entries
  in the section as the web app writes them, `md_song_drums` and `md_song_set_drums` (`SONG.drums.style` and `kit`).
- The handheld's sound: `md_set_output(e, handheld, speaker)` and `md_output` (float stereo to 16 bits). `md_create`
  starts with the web app's sound, so `make test` still compares against the web app. With it on: an 8-loop
  feedback delay network reverb (`room_init`, `room_block`) in place of the 4-loop one, Hermite-read recordings
  (`MdVoice.smp_hq`), and in `md_output` a soft ceiling and TPDF dither, plus for the speaker a mono sum, a 4th-order
  high-pass at 170 Hz and a levelling compressor. The app sends its sound and the Media track through `md_output`.
- Headphone socket: the sound card's jack input device (`EVIOCGSW`, `SW_HEADPHONE_INSERT`), looked at once a second.
  Sound out is saved in `md-handheld.cfg` as `sound_out` (0 auto, 1 headphones, 2 speaker).
- `md_play` and `md_render` take `MD_OUTPUT=handheld` or `MD_OUTPUT=speaker`.
- Fixed: a pad written as `null` in a backup's pads list was skipped when a catch was put on it, so the pad didn't
  save. It's written afresh now.

## Checked
- [x] `make test` 75/75 (the web app's sound unchanged); `md_song_test` 142/142 on the demo, 143/143 on a copy of
  Terry's backup, which is unchanged
- [x] New drum machine checks: intro, verse A, a fill into verse B, the ending stopping the clock, four bars recorded
  into a section and played back, style and kit saved and loaded back
- [x] Sound measured on 40 s of a copy of Terry's song: the old path clipped 426 samples, the new none; the new reverb
  within 1 dB of the old one's level with its ringing peaks 14 dB over the tail (old 22 dB); sampled-sound grit on
  a test tone 60 dB down (old 43 dB); the speaker setting about 5 dB louder from 300 Hz to 3 kHz
- [x] Instruction counts (callgrind): the new reverb costs less than the old; the output stage adds about 1%
  (headphones) or 6% (speaker) to the sound's work
- [x] AddressSanitizer and UBSan: the app through Drums (all buttons, style and kit), Sound out and a new song with
  a catch and a save; song renders in both new modes. No errors, no sound gaps
- [x] Screen pictures at every text size; the device build's pictures under QEMU match the PC's (only the Media
  screen's folder path differs)

## Open questions
- Does Auto find the RG280V's headphone socket? The log says (`sound out:` lines in `md-app.log`). If it says "no
  headphone socket found", choose Speaker by hand when using the speaker.
- How does the speaker setting sound miked up? The low cut (170 Hz) and the loudness can be moved if Terry wants more
  body or less level.
