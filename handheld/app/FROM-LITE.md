# Bringing two things from Lite into the full app

Terry tried Music Director Lite and decided to go back to the full app (Build 6.5, this folder). It keeps its own
Compose, Pads (with a pad's notes from Edit pad) and Band screens. From Lite it takes two things:

1. **The effects**: up to four effects on each part, 30 to choose from, each with a small moving picture.
2. **The improved instruments**: a better grand piano, finger bass, strings, brass and marimba, with every sound at
   the same loudness.

This page says what each one is, where it lives now, and how to add it here, step by step. Everything else in Lite
(its screens, the screen picker, the blank piece, R1 for catching) stays behind.

## For Terry, in short

- **Effects.** The sound side is already shared: Lite and the full app use the same engine (md-core), and it can
  already play the effects. The full app only needs switching on and a page to set them. Once switched on, songs you
  made in Lite would play here with their effects, even before the page exists.
- **Instruments.** These are recordings packed into one file. The full app has 141 sounds from GeneralUser GS (the
  phone's set). The plan swaps five of them for the better recordings, keeps the other 136, and brings every sound to
  the same loudness. The phone keeps its own sounds, so a song will sound a little different on the phone.
- **Two things to decide** (below, under "Questions for Terry"): whether a pad's effects belong to that pad or to its
  catch, and where the Effects page opens from.

---

## 1. The effects

### What Lite has

- Up to **4 effects** on each part (lane) of a catch, then the part's own level (0 to 150%).
- **30 effects**: filter (low, band, high-pass), auto-wah, drive (overdrive, distortion, fuzz), bitcrusher, chorus,
  flanger, phaser, tremolo, auto-pan, vibrato, ring mod, widener, compressor, gate, limiter, EQ, pitch shift,
  harmoniser (in the song's key), echo, ping-pong echo, tape echo, room, hall and plate reverbs, spring reverb, rotary
  speaker, stutter, tape stop, reverse swell, sidechain pump.
- Each has **three settings** (the first is the main one, mostly Amount) and **three starting points**: Subtle,
  Classic and Wild. Since 17 December 2026 they are bolder: Classic clearly changes a part. Effects Terry saved
  before then keep their old, gentler settings.
- Pitch shift and the harmoniser move and add notes in the song player, so they cost no sound time. Room, hall and
  plate are three reverbs shared by the whole song (the slots send to them). The rest run in each pad's channel
  strip, **before** its EQ, drive, tone and pan (the full app's Edit pad knobs and Part sound knobs).
- A **live limit of 6** effects working at once across every pad (`MD_FX_LIVE_LIMIT`). Past it, the extra effects play
  dry live, so the sound never breaks. A WAV has them all, because it is made offline. Costs were measured under QEMU
  at about 2% to 7% of the chip each (reverbs the dearest); the busiest demo second goes from 55% to 75% with 6
  working. **Still to be confirmed on the RG280V.**
- **Memory**: about 17 MB, taken once at the start (`md_fx_reserve`) so nothing is allocated while the sound runs.

### Where it lives

| What | Where | Shared? |
|---|---|---|
| The effects themselves, the catalogue, the starting points | `handheld/core/md_fx.c`, `md_core.h` (the "Effect slots" section) | **Already in md-core**: the full app compiles it today |
| Effects on a catch's part, saved | `md_song_catch_fx`, `md_song_set_catch_fx` in `core/md_song.h` | Already in md-core |
| Pitch shift and harmony on the notes, the effects' clock, kick for the pump | `core/md_song.c` (the player) | Already in md-core |
| The Effects page (list, slots, moving pictures, load panel) | `handheld/lite/effects.c` (748 lines) | Lite only: to be ported |
| Switching them on | `lite/main.c` (after the engine is made), `lite/song.c` (the WAV engine) | Lite only: about 5 lines |
| The Volume keys as the part's level | `lite/main.c` (`SDLK_VOLUMEUP` / `SDLK_VOLUMEDOWN`, logged in the timing log) | Lite only. Not known yet whether the RG280V sends them |
| Tests | `handheld/tools/md_fx_test.c` (`make test-fx`, 52 checks) | Already shared |
| The design | `handheld/lite/planning/09-effects.md` | |

### How they are saved

In the phone's backup, as an extra field on each catch, which the phone ignores (it plays the part dry):

```json
"hhFx": { "bass": { "level": 0.95, "fx": [["chorus", 0.5, 0.45, 0.75], ["pingpong", 0.6, 0.4, 0.55]] } }
```

Each entry is the effect's key (`md_fx_key`) and its three settings, 0 to 1. A catch put on a pad, and the copy
listened to in Compose, carry the chain the catch had when they were made. A song's sections play the chain of the
catch they came from, as it is now.

### Steps to add them to the full app

1. **Switch them on** (heard at once in songs saved by Lite). In `app/main.c`, after the live engine is made
   (`g_live.e = md_create(...)`: at start-up, and in the scripted run without a sound device), call
   `md_fx_reserve(g_live.e)`. If it returns 0, call `md_fx_limit(g_live.e, MD_FX_LIVE_LIMIT)`; if it fails, log
   that the parts play dry. The full app's bounce (Master on Song) records the live mix as it plays, so it gets the
   live limit too. Lite's WAV is made offline on an engine of its own with no limit (`lite/song.c`). Either accept
   the limit in a bounce, or lift it while bouncing (`md_fx_limit(e, 0)`) and watch for drop-outs. Check the full
   app's memory with the media player open: 17 MB more.
2. **The Effects page.** Port `lite/effects.c` as a screen of the full app. It is self-contained: it takes a catch,
   an optional pad, the parts to show and the one picked (`fx_open(from, ci, pad, lanes, nl, li, t)`), and talks to
   md-core only through `md_song_catch_fx` / `md_song_set_catch_fx`, `md_fx_*` and `md_song_notes_scratch` +
   `md_player_listen_pad` (Y hears the part alone through its effects). What changes:
   - Lite's helpers (`lite_mark`, `lite_toast`, `lite_lock`, `lite_song`, `lite_player`, `lite_calm`, `LITE_PART`
     for colours and names, `lite_sound_load` for the load meter) map to the full app's own (`app_lock`, its
     toasts, its part colours, its load figure).
   - The layout is 320 x 240, drawn with `screentest/ui_draw.c`, the same as the full app.
   - Buttons on the page: Up/Down a slot, Left/Right the main setting, A add or swap (the list, with Subtle, Classic,
     Wild on Left/Right), X take away, Y hear it, R1 held for the second and third settings, B back. The full app
     turns knobs with L2/R2 held (Build 6.2). Keep Left/Right on this page, or match L2/R2: a choice for the port.
3. **Where it opens from** (see the questions below). The obvious places in the full app:
   - **Edit pad**: a new button, "Effects", beside "Notes". The page shows that pad's parts.
   - **Compose**: on a part, so the catch being written has its effects.
   - **Part sound** on Band is the band's own sound (`st.layFx`, the phone's knobs), not a catch's. Leave it as it is.
4. **A pad's own effects.** In Lite, a catch put on a pad becomes the pad's own copy, so its effects are the pad's.
   In the full app a pad plays the shelf catch itself (`md_song_put_on_pad`), so effects set on a pad would change
   every pad and section using that catch. To give a pad its own: the first time its effects change, make it the
   pad's own catch with `md_song_pad_overwrite` (the same notes and loop: it becomes "<name> (edited)", and Put the
   original back still works), then set the effects on that copy.
5. **The load panel and the limit.** Show how many effects the playing pads use against the limit, as Lite's panel
   does (`in_use` and `busy_slots` in `effects.c`), and say plainly when it's passed.
6. **Tests.** Add an effects step to the full app's scripted run if it has one (Lite's `SCRIPT` in
   `lite/Makefile` shows one: add chorus, change it, add ping-pong from the list, hear it, a pad's phaser). Keep
   `make test-fx` (52) and `make test-api` (205) passing, on the PC and under QEMU, and check a saved song with
   effects still opens on the phone (`tools/phone_load_check.js`).

---

## 2. The improved instruments

### What Lite has

A pack of 14 sounds, `handheld/lite/sounds/md-lite.pack` (8.7 MB; 59.2 MB of memory with every sound ready):

| Sound (General MIDI number) | Recording | Licence |
|---|---|---|
| Grand piano (0) | **Salamander Grand Piano V3**, Alexander Holm: 4 velocity layers | CC BY 3.0: **credit needed** |
| Finger bass (33) | **Karoryfer Black And Blue Basses** (darkblack, fingers): 2 layers | CC0 |
| String ensemble (48) | **VSCO 2 CE**, Versilian Studios (violin, viola, cello sections) | CC0 (asks for credit, not to sell the samples alone) |
| Brass (61) | **VSCO 2 CE** (trumpet and tenor trombone): 2 layers | CC0 (as above) |
| Marimba (12) | **VSCO 2 CE** | CC0 (as above) |
| Electric piano (4), organ (16), nylon (24), steel (25) and clean (27) guitars, upright bass (32), choir (52), drum kit, brush kit | GeneralUser GS, as before | GeneralUser GS licence |

- **Every sound at the same loudness**: each plays its own 4-bar test phrase, measured at -20 LUFS (EBU R128), with
  the changes kept in `lite/sounds/levels.json`.
- The new recordings are made at 32 kHz (the handheld's rate, so nothing is resampled), mono, trimmed, with held
  sounds (strings, brass) looped where the waveform matches best, each note's pitch checked from the recording.
- **The pack format is unchanged** (the 'MDGM' pack that `md_gm.c` reads), and the sounds keep their General MIDI
  numbers, so md-core and the full app read it with no code change.
- Lite also limits each Band part to the sounds that suit it (`SND` in `lite/screens.c`), A/B to step through. The
  full app keeps its own Part sound list.

### Where it lives

| What | Where |
|---|---|
| The tool that makes the pack | `handheld/tools/make_lite_pack.py` (`build`, `levels`, `audition`, `phrase`) |
| The pack, levels, sources | `handheld/lite/sounds/` (`md-lite.pack`, `levels.json`, `SOURCES.md`, `sources-sha256.txt`) |
| Before/after WAVs | `handheld/lite/audition/` |
| Credits | `CREDITS.md`, and Lite's Help |
| The start-up sound check | `MD_SOUND_CHECK=1` in `lite/main.c`: every sampled sound gets ready and plays a note, its peak logged |

The downloaded recordings are **not** in the repository. `SOURCES.md` gives each one's GitHub repository and commit,
and `sources-sha256.txt` the hash of every file used, so the pack can be made again.

### Steps to add them to the full app

The full app reads `md-gm.pack` (`app/main.c`, `sampled sounds`), made by `tools/make_gm_pack.py` from `sounds/gm`:
141 presets, 8.4 MB. Swapping it for Lite's 14-sound pack would lose 127 sounds, so:

1. **A merged pack.** Add a mode to `make_lite_pack.py` (say `full`): every preset from GeneralUser GS, as
   `make_gm_pack.py` copies them, with presets 0, 12, 33, 48 and 61 made from the new recordings instead. Write it
   as `build/md-gm.pack` (or a new name, with `app/main.c` and `app/Makefile` changed to match).
2. **Levels for all of them.** Run `levels` over the merged pack so all 141 sounds come to -20 LUFS, not only Lite's
   14, then build again. Check the drum kits' levels against the band's other parts by ear.
3. **Size and memory.** Measure the pack (it should stay well under the OPK's comfort, around 15 MB) and the memory
   with the full app's usual sounds ready. The full app gets sounds ready in the background as they're chosen, so
   it's what a song uses at once that counts.
4. **Credits.** The Salamander piano needs its credit where people can see it: add the sound credits to the full
   app's Help or About (Lite's Help text, in `lite/screens.c`, has the wording), and keep `CREDITS.md`.
5. **The sound check.** Port `MD_SOUND_CHECK` (or reuse it) so the full app's scripted test plays every sampled
   sound once and fails on a silent one.
6. **Check.** `make test` (75 comparisons with the web app) uses the phone's sounds and must stay as it is: build the
   merged pack for the handheld only, never into `sounds/gm`. Audition the five new sounds in the full app's Compose
   and on Band (Part sound), on the PC and on the RG280V.

### Note on the phone

The phone app keeps playing GeneralUser GS. A song made on the handheld with the new piano, strings, brass, marimba or
finger bass will sound a little different on the phone (the same notes and parts; other recordings). That was already
true of Lite.

---

## Questions for Terry

1. **A pad's effects**: should they belong to that pad (as in Lite: changing them on one pad leaves other pads with
   the same catch alone), or to the catch (every pad and section with that catch changes together)? The steps above
   assume the pad's own.
2. **Where the Effects page opens**: from Edit pad ("Effects" beside "Notes"), from Compose on a part, or both?
3. **The samples**: AGENTS.md asks for Terry's agreement before samples beyond `sounds/gm/`. Terry agreed for Lite on
   17 December 2026 (logged in `contributions/2026-12-17-terry-handheld-lite-ms.md`) and has now asked for the same
   instruments in the full app. Confirm when the port starts.

## Lite as it stands

Lite stays on the `handheld-lite` branch as it is (build FX.1), with its OPK at `handheld/lite/opk/md-lite.opk`.
The md-core changes it made (the effects, and saving Compose's notes into a catch with `md_song_set_catch_notes`)
are shared and already compile into the full app; the full app's own screens are untouched.
