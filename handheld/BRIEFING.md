# Briefing: the Music Director as a standalone handheld (Anbernic RG280V)

For: Claude Code (or anyone picking this up). Owner: Terry (T-339). Written 9 December 2026.
Read `HANDOVER.md` at the repo root first: it describes the web version this is based on.

## 1. The goal

Turn the RG280V into a dedicated music instrument. Switch it on and, within a few seconds, it's the Music Director:
nothing else on it, no menus of emulators, no desktop. One program, one job.

It should also be the first step towards a **portable Music Director engine** that can run on other cheap hardware
later (other handhelds, a Raspberry Pi box, a VR headset plug-in), so build it with that in mind.

## 2. The hardware (check these on the real device before relying on them)

| | RG280V |
|---|---|
| Chip | Ingenic JZ4770 (MIPS32r2 "XBurst", with a hardware FPU), about 1 GHz |
| GPU | Vivante GC860 (assume no usable GPU; draw in software) |
| Memory | 512 MB DDR2 |
| Screen | 2.8" IPS, 4:3. Sources disagree on resolution: probably 320 x 240, check on the device |
| Storage | microSD (two slots); boots from the first |
| Controls | D-pad, A/B/X/Y, L1/R1/L2/R2, Start/Select, volume keys, power. No touchscreen. No analogue sticks (check) |
| Sound | Speaker and 3.5 mm headphone jack (built-in JZ4770 codec) |
| Wireless | None: no Wi-Fi, no Bluetooth |
| Other | USB-C (charging, possibly USB gadget mode), video out (check), rumble |
| Released | November 2020, now discontinued |

It's the same chip family as the GCW-Zero, RG350 and RG280M. Those all run **OpenDingux**, whose kernel work
(by Paul Cercueil) moved the JZ47xx support onto upstream Linux with device-tree files, so a normal Buildroot-built
Linux can run on it. That's what makes a bespoke system realistic.

## 3. The verdict

**Feasible, but it's a new program, not a port.** The web version can't run there: no browser engine is usable
in 512 MB on a 1 GHz MIPS chip, and the phone version already crackles at 5 pads on far stronger hardware.

What carries over is the *design*: the rules the band follows (composer, brain, drum programmer, pads, fit, turnaround,
song sections), the sounds' recipes and the data format. What's new is a small, fast native engine and a
button-driven interface for a tiny screen.

Precedent says the chip can do it: picoloop (a synth/drum pattern player) and LittleGPTracker run on OpenDingux
JZ4770 devices.

## 4. Recommended architecture

```
handheld/
  core/        md-core: the portable engine, plain C99, no OS calls
    synth.c      voices: saw/square/pulse/supersaw (fewer partials), FM-ish bell, pluck (Karplus-Strong), noise drums
    fx.c         biquad EQ/filter, waveshaper drive, light reverb (4 feedback delays, like cheapVerb in js/01-audio.js),
                 tempo echo, gated-snare reverb, sidechain duck, limiter
    mixer.c      voice pool with a hard voice budget, per-layer channels, pad channels, master
    seq.c        clock, 16th-note scheduler, pads (launch at loop/bar), turnaround, song sections
    band.c       the composer and "brain" rules, ported from js/02-composer.js and js/03-brain.js
    drums.c      drum styles, fills, intro/ending, ported from js/24-drums.js
    data.c       load/save the web app's backup JSON (clips, pads, song) so things move between phone and handheld
  platform/
    sdl2/        desktop + handheld front end: SDL2 audio callback, input, 320x240 software framebuffer
  ui/            screens: Band, Pads (4x4 grid), Song, Settings; D-pad navigation, A = play/select, B = back
  tools/         render-to-WAV test harness, golden-file comparisons with the web version
  os/            Buildroot external tree for the bespoke system (phase 4)
```

Key choices, and why:

- **C99 for the core.** It cross-compiles to MIPS cleanly, has no runtime, and the same code can later go to WebAssembly
  (so the web app could use it too), a Raspberry Pi, or a microcontroller board. Rust is also possible, but its MIPS
  support is now a low "tier 3" target, so C is the safer bet here.
- **SDL2** for audio, input and the screen. OpenDingux ships it and it runs on a desktop too, so most work happens
  on a PC.
- **Audio in a callback with a fixed voice pool** (start with 24 voices, 32 kHz or 44.1 kHz stereo, buffers of 512 to
  1024 frames). Every voice stolen or skipped is counted. Nothing allocates memory in the audio thread.
- **Software rendering** at 320 x 240 into an SDL surface: simple shapes and a bitmap font, so the GPU doesn't matter.
- **Same data format as the web app** (`music-director-*` backup JSON). Make something on the phone, save a backup,
  copy it onto the SD card, play it on the handheld, and back again. There's no Wi-Fi, so the SD card (or USB) is
  the bridge.

## 5. "Can we simulate the chip?" What works and what doesn't

| Need | Tool | Good for | Not good for |
|---|---|---|---|
| Run our MIPS program without the device | `qemu-mipsel` (user mode) with the OpenDingux toolchain's sysroot | unit tests, render-to-WAV tests, catching MIPS-only bugs (alignment, endianness is the same as a PC: little-endian) | speed: it isn't cycle-accurate |
| Boot a whole MIPS Linux | `qemu-system-mipsel -M malta` with a Buildroot image | testing the bespoke system's boot, init, start-up script, save/restore, read-only root | the RG280V's own screen, buttons, sound chip and power chip (QEMU doesn't model the JZ4770) |
| Feel the UI | the desktop SDL2 build in a 320 x 240 window (scaled up), keyboard mapped to the device buttons | almost all UI work | |
| Judge performance | a **built-in load meter** (time spent in the audio callback vs the time it has, and voices in use), shown on screen and logged; plus a **cycle budget** worked out on the PC | deciding voice counts and effect quality | |

So: yes for building and testing, no for timing. Performance has to be measured on the real device, but cheaply:
copy one file to the SD card and run it from the stock firmware's app list (phase 0), no reflashing needed.

Budget to aim for: the audio callback should use under 50% of its time at the worst moment. One cheap voice
(oscillator, filter, envelope) is roughly 60 to 150 cycles per sample on this class of chip. 24 voices at 32 kHz is then
around 50 to 115 million cycles a second, 5 to 12% of one core, leaving room for the reverb, the mixer and the
sequencer. Measure early and adjust.

## 6. The plan, in phases (each ends with something Terry can hold)

**Phase 0: prove the tools (one session).**
- Get the OpenDingux toolchain for JZ4770 (mipsel) into a container.
- Build a tiny SDL2 program: a sine wave you can change with the D-pad, plus the load meter. Test it in `qemu-mipsel`
  (with SDL's dummy drivers), then as an `.opk` app on the stock firmware.
- Done when: it plays clean sound on the RG280V and shows its load.

**Phase 1: md-core on the desktop (several sessions).**
- Port the sounds: the synth voices, drum kits and effects from `js/01-audio.js`, using the light reverb from the start.
- Port the clock, the scheduler, pads (launch at loop/bar), the turnaround (`js/30-turnaround.js`) and song playback.
- Load the web app's backup JSON.
- A render-to-WAV tool. Done when: a backup made on the phone renders to a WAV that sounds like the web version.

**Phase 2: the handheld interface (a few sessions).**
- Screens: Pads (4 x 4 grid; D-pad moves, A starts or stops, X opens the pad's settings), Band (start/stop, intensity,
  key, tempo, layer on/off), Song (play, record a section, pick blocks), Drum machine.
- Save to the SD card. Load meter in a corner.
- Done when: Terry can play his phone-made pads on the handheld at a steady 0 crackles.

**Phase 3: the band brain (a few sessions).** Port the composer and brain (`js/02-composer.js`, `js/03-brain.js`),
then the drum programmer (`js/24-drums.js`). Done when: "Start the band" works on the handheld.

**Phase 4: the bespoke system (two or three sessions).**
- A Buildroot external tree based on the OpenDingux kernel and device tree for the RG280V.
- No launcher: init starts the Music Director straight away. Read-only system partition, saves on a separate
  partition. Clean power-off (save first). Aim for under 5 seconds from power-on to sound.
- A "safe mode" (hold a button while switching on) that opens a USB file share or a recovery shell.
- Test the boot flow in `qemu-system-mipsel -M malta` first, then on a spare microSD card.
- Done when: switching it on goes straight into the Music Director. Never overwrite the card that has Terry's
  current firmware on it: use a spare card.

**Phase 5 (optional): extras.** A few sampled instruments (pre-decoded 16-bit, chosen and trimmed to fit), MIDI over
USB if the hardware allows, and recording to WAV on the SD card.

## 7. Rules for this work

- Same house rules as the web version (see `AGENTS.md`): British English, plain wording in anything Terry sees, log
  each change in `contributions/`.
- Keep `md-core` free of platform code, so it can move to other hardware.
- Every sound recipe ported from JavaScript gets a test that renders it and compares level and spectrum with the web
  version.
- Measure on the device before adding anything heavy. Keep the load meter.
- Don't touch Terry's existing SD cards or firmware: work on spare cards, and say clearly before anything is written.
- **Terry's backups are test data, never commit them.** The repo is public, and a backup holds his pads, catches and
  songs. Put any backup he gives you (`music-director-backup-*.json`) in `handheld/test-data/`, which Git ignores.
  Tests that need a backup look there and skip politely if it's missing. For tests that must run anywhere (CI), make
  a small made-up backup with `tools/` instead.

## 8. Rights and licences (before anything is shared or sold)

- The Linux kernel, OpenDingux and Buildroot packages are GPL: if a bespoke system image is ever given out, its source
  (and changes) must be offered too. Our own Music Director code can stay ours: it's a separate program.
- SDL2 is zlib-licensed (fine to bundle). Check each other library's licence when it's added.
- Don't redistribute Anbernic's stock firmware or any part of it.
- Sampled instruments: the GeneralUser GS licence allows use in software; the earlier caveat stands (its author can't
  trace every sample's origin). Swap in fully traceable samples before selling anything that contains them.

## 9. Why it's worth it (and the honest effort)

- **Effort:** this is a real project: roughly 10 to 15 Claude Code sessions to a usable instrument, done in evenings
  over weeks. Phase 0 is a single evening and tells us early whether the chip copes.
- **What it opens up:** a portable C engine is the key piece. The same core could run on the RG40XX V (much stronger,
  millions of H700 handhelds sold), a Raspberry Pi music box, a VR plug-in for the music room idea, or a small
  microcontroller instrument.
- **Money angle (to test later, not a market rate):** a "Music Director for retro handhelds" image or app, offered
  pay-what-you-want on itch.io, aimed at the handheld chip-music crowd. The RG280V itself is a small market now it's
  discontinued; the H700 family is where the audience is. Decide this after phase 2, when there's something to show.

## Sources

- RG280V specifications: https://retrocatalog.com/retro-handhelds/rg-280v
- OpenDingux on JZ4770 (upstream kernel, device trees): https://pcercuei.gitlab.io/opendingux/2020/06/09/update-on-gcw-zero-20200531.html
- OpenDingux ports on JZ4770 devices: https://gameblabla.github.io/gcw0.html
- picoloop on OpenDingux: https://github.com/yoyz/audio
- LittleGPTracker GCW-Zero port discussion: https://chipmusic.org/forums/post/244883
- A bespoke single-purpose system on an Anbernic handheld (RG40XX V, Nerves): https://github.com/kek/nerves_system_rg40xxv
