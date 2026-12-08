---
title: Real (sampled) instruments
who: Terry (T-339)
ai: Claude Opus 5.5
date: 2026-12-08
status: ready
files: js/26-samples.js, tools/make_soundset.py, sounds/gm/, index.html, js/00-core.js, js/02-composer.js, js/05-capture.js, js/12-sounds-ui.js, js/13-dice.js, js/24-drums.js, js/25-drum-machine.js, tests/samples.py, HANDOVER.md, CREDITS.md, AGENTS.md
idea-board:
---

## What changed
Every layer, pad, lead voice and the drum programmer can now use recordings of real instruments: pianos, organs, guitars, basses, strings, choirs, brass, sax, flutes, synths and 9 drum kits (128 instruments in all). They come from the free GeneralUser GS sound set, and only download when you use one.

## Why
Terry asked whether we could have Zynthian's kind of sounds. Zynthian's engines can't run in a web page, but most of its pianos, strings and so on are SoundFont recordings, and those can. Real instruments make sketches sound much closer to a finished track.

## How to try it
1. Band tab: tap a layer's sound (for example Pad). Under the synth buttons, open **Real instrument (sampled)** and pick one (try Slow Strings). It says when it has downloaded, then plays it.
2. Bass, Arp and Acoustic work the same way. Drums: pick a **Real drum kit** (try Power or 808/909).
3. Rhythm guitar: **Power chords played on** → Distortion Guitar.
4. Lead or Rising melody: **Add a real instrument voice** adds it to the voices that take turns (switch it off with its button).
5. Pads: hold a pad; the sound choices now include the sampled instruments. Song tab: the drum programmer's Kit list includes the real kits.
6. Pick "None" to go back to the synth sounds.

## Technical notes (for people and AIs)
See HANDOVER.md, "Sampled instruments". New: `26-samples.js` (`GM`, `gmPrepare`, `gmNote`, `gmStandIn`, `gmPanel`, `gmAddOptions`), `tools/make_soundset.py`, `sounds/gm/` (index.json and 17 family files, about 10 MB as stored but close to 7.7 MB over the wire as servers compress JSON, fetched per family), setting `st.gtrTone`, and caught power chords store `tone`. `padNote`, `bassNote`, `powerChord` and the drum functions are wrapped, not changed. Rebuild the sound set with `python3 tools/make_soundset.py GeneralUser-GS.sf2 sounds/gm` (needs ffmpeg with libvorbis).

## Checked
- [x] No console errors at phone width (about 390px) and desktop width
- [x] `tools/smoke.py` passes, plus `tests/samples.py` (pitch within a few cents, loops hold, levels within about 2 dB of the synths, only the needed files download, catches remember sampled sounds, synth stand-ins when opened as a file) and all the older tests
- [x] Old saved catches, pads and songs still load
- [x] HANDOVER.md updated

## Open questions
- No vibrato yet, so held strings and flutes are a bit static.
- The sound set's author can't trace every sample's origin. Fine for making music; check again (or swap recordings) before selling anything that contains them, such as the shmup.
