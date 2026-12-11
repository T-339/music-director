---
title: Handheld Build 5.1, the phone's sampled instruments and saved band settings
who: Terry (T-339)
ai: Claude Code
date: 2026-12-11
status: ready
files: handheld/core/md_gm.c, handheld/core/md_engine.c, handheld/core/md_inst.c, handheld/core/md_song.c, handheld/core/md_band.c, handheld/tools/make_gm_pack.py, handheld/tools/gm_decode.c, handheld/tools/md_play.c, handheld/tools/md_render.c, handheld/tools/web_song.js, handheld/tools/web_render.js, handheld/tools/web_harness.html, handheld/tools/compare.py, handheld/core/md_song.h, handheld/core/md_core.h, handheld/tools/md_song_test.c, handheld/tools/save_check.js, handheld/tools/phone_load_check.js, handheld/app/main.c, handheld/app/screens.c, handheld/app/media_dec.c, handheld/app/Makefile, handheld/app/README.md, handheld/os/build_card_system.sh, handheld/os/README.md, handheld/core/README.md, handheld/BRIEFING.md
idea-board:
---

## What changed
The handheld's sound engine (md-core) now plays the phone's sampled instruments, the "Real instruments" and
"Real drum kits" (GeneralUser GS), the same way the phone does. They come from one file, `md-gm.pack`, made from
the phone's `sounds/gm` folder.

## Why
Terry picks sampled sounds on the phone (pads, bass, kits, leads, the guitar's tone). Until now the handheld
played a synth stand-in for each one, so a backup sounded different on the RG280V.

On the RG280V (Build 5.1) the app gets the sounds a song uses ready in the background after it starts; until
then the stand-ins play. The Band screen's energy, band brain, feel and levels are now saved into the backup for
the phone.

## How to try it
On the handheld: copy `md-app.opk` (it carries the pack) to a spare card's apps folder, or flash the Build 5.1
card system to a spare card. md-app.log says when the sampled sounds are ready and how long it took.
On a PC: `make` in `handheld/` builds `build/md-gm.pack`, then
`build/md_play backup.json out.wav -what band -energy 0.8` plays the band with the backup's sampled sounds.
`-gm none` plays the stand-ins instead.

## Technical notes (for people and AIs)
- `tools/make_gm_pack.py` writes the pack: the recordings (Ogg Vorbis kept as it is, plain ones as 16-bit), the
  presets and the zones, read from `sounds/gm/index.json` and the family files.
- `core/md_gm.c` reads the pack (`md_gm_open`), decodes and gets ready only the instruments a backup uses
  (`md_gm_prepare`), and plays a note the way `gmNote` in `js/26-samples.js` does: the zone for the note and
  velocity, its pitch, loop, volume envelope, filter (with its own envelope), reverb send and choke groups.
  Vorbis recordings are resampled to 48 kHz when they are got ready, as the browser's `decodeAudioData` does.
  md-core has no decoder of its own: the program passes one in (the tools use stb_vorbis).
- Sounds are carried as numbers: `MD_GM + program` for instruments, `MD_GMD + kit` for kits, in the lead list,
  the pad, bass and kit settings, catches and the guitar's tone (`gtr_tone`). Until a sound is ready its
  stand-in plays, like the phone.
- Found on the way, and fixed in md-core for every sound:
  - Each band layer now ends in the phone mixer's 10 Hz low cut (`mixAttach` in `22-mix.js`, there even with
    auto mix off). Without it a distorted guitar layer had a large offset.
  - A low-pass filter at or very near the top of the range now passes everything, as Web Audio does at the top.
    A sampled hi-hat's filter sweeps to 21.9 kHz, and there the old filter rang at the top pitch.
  - A sampled note that has let go and faded below -80 dB now ends, and when all voices are busy the quietest
    such note is taken first. A full sampled band needed 85 voices and the app has 64: about 1,700 notes
    in 44 seconds were cut off, which clicked. Now it needs 72 at most, and with 64 the result is within -59 dB of
    having as many as it wants.
- `tools/web_song.js` now really turns auto mix off on the phone side (the app doesn't restore it from a save, so
  earlier band comparisons had it on), and serves the repo over a local web server so the sampled sounds load.
- `tools/compare.py` has 20 sampled cases; all 75 cases match the phone.
- The app (`app/main.c`) runs sound at 32 kHz, so `md_gm_rate(32000)` resamples the recordings to that (9.9 MB
  instead of 14.8 MB). It looks for the pack in `$MD_GM`, next to the app, then in
  `/usr/share/music-director/`; `MD_GM=none` turns the sounds off. `md_gm_later(1)` lets the first notes ask for
  sounds without waiting; a low-priority thread then calls `md_gm_prepare_wanted()`.
- Band settings: `md_song_set_band` records a change and `md_song_save` writes only `st.inten`, `st.brain`,
  `st.feel` and `st.mix`, leaving the rest of the phone's settings as they were. The part switches are not saved,
  as on the phone. `save_check.js` lists band changes; `phone_load_check.js` checks the phone loads them.
- Compose doesn't offer the sampled sounds yet (it keeps one a song already has).

## Checked
- [x] `tools/compare.py`: 75 of 75 cases match the phone (level within 1.5 dB, envelope 2.5 dB, spectrum 4 dB)
- [x] `md_song_test` on a copy of Terry's backup: 124 of 124 (9 new band-saving checks), also on the RG280V's
  processor under QEMU; `make test-api`: 123 of 123
- [x] AddressSanitizer and UBSan: the sampled band, Terry's song and pads, no errors or leaks
- [x] Terry's backup file unchanged
- [x] The desktop app finds the pack and plays the band with no gaps under AddressSanitizer, no errors or leaks
- [x] A band change saved from the app on a copy of Terry's backup: `save_check.js` shows only the band settings
  changed, and `phone_load_check.js` shows the phone loads them
- [x] The device build starts under QEMU and gets 9 sampled sounds ready (11 s there, emulated; the real time is
  in md-app.log); the OPK and the card system (`update_r.bin`) carry the pack

## Open questions
- The band's random choices drift apart between the phone and the handheld after a bar or two (with the synth
  kit too), so band-level comparisons are only close on average, part by part.
