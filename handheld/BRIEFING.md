# Briefing: the Music Director as a standalone handheld (Anbernic RG280V)

For: Claude Code (or anyone picking this up). Owner: Terry (T-339). Written 9 December 2026.
Read `HANDOVER.md` at the repo root first: it describes the web version this is based on.
Section 10 lists requirements Terry added after the first draft (media player with video, USB link to the PC,
two SD cards, planning the screens before building them). They are worked into the plan below.

## 1. The goal

Turn the RG280V into a dedicated music instrument. Switch it on and, within a few seconds, it's the Music Director:
nothing else on it, no menus of emulators, no desktop. One program, one job.

It should also be the first step towards a **portable Music Director engine** that can run on other cheap hardware
later (other handhelds, a Raspberry Pi box, a VR headset plug-in), so build it with that in mind.

## 2. The hardware

Most rows were confirmed on 9 December 2026 from the device tree built into Terry's own kernel (see section 11).
Rows still marked "check" need the real device.

| | RG280V |
|---|---|
| Chip | Ingenic JZ4770 (MIPS32r2 "XBurst", hardware FPU, Ingenic MXU SIMD), one core. Speed steps 444 MHz to **1.2 GHz**; the stock firmware runs it at **996 MHz** (Phase 0) |
| GPU | Vivante GC860. The firmware has a working open driver (etnaviv, OpenGL ES), but plan to draw in software anyway |
| Video decoder | A hardware video unit (VPU); the kernel has a driver for it, but nothing ready-made plays video with it. A possible bonus, not the plan |
| Memory | 512 MB DDR2 |
| Screen | 2.8" IPS, 4:3, panel ABT Y030XX067A. **320 x 480 at 60 Hz with tall pixels** (confirmed in Phase 0): apps draw at 320 x 240 and stretch it to 1 x 2 (`SDL_RenderSetScale`; a logical size of 320 x 240 letterboxes it into the middle half instead, found in MD Screen Test 1). KMSDRM, OpenGL ES renderer |
| Storage | microSD (two slots): card 1 = system (boots from it, fixed), card 2 = storage (has a card-detect switch, so removal is seen). Assume both are ours (section 10) |
| Controls | D-pad, A/B/X/Y, L1/R1/L2/R2, Start/Select, Volume +/-, Power. No touchscreen. **No analogue sticks** (support exists but is switched off). The buttons arrive as keyboard keys: see the table below |
| Sound | Speaker and 3.5 mm headphone jack, each with its own amplifier; headphones plugged in are detected (JZ4770 codec) |
| Wireless | None: no Wi-Fi, no Bluetooth (USB Wi-Fi dongle drivers exist in the firmware, not needed) |
| USB | USB-C: charging, and **device mode works** (MTP file transfer and USB network, see section 11) |
| Other | Rumble, a controllable power light, 13 backlight levels, battery level reading. No video out in the device description |
| Released | November 2020, now discontinued |

Button to key (from the device tree; SDL sees them as keyboard keys, so the desktop build uses the same keys):

| Button | Key | Button | Key |
|---|---|---|---|
| D-pad | Up, Down, Left, Right | Start | Enter |
| A | Left Ctrl | Select | Escape |
| B | Left Alt | L1 / R1 | Tab / Backspace |
| X | Space | L2 / R2 | Page Up / Page Down |
| Y | Left Shift | Volume + / - | Volume Up / Volume Down |
| Power | Power | | |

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
  media/         the media player, kept out of md-core's audio thread (section 10)
    audio.c        music files: dr_mp3, dr_flac, dr_wav, stb_vorbis, decoded ahead on their own thread
    video.c        video: pl_mpeg (MPEG-1 video + MP2 sound), frames drawn into the 320x240 framebuffer
  tools/         render-to-WAV test harness, golden-file comparisons with the web version,
                 convert-video script for the PC (ffmpeg -> 320x240 MPEG-1)
  os/            Buildroot external tree for the bespoke system (phase 5), USB gadget set-up (MTP, network)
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
- Look at Terry's current firmware without changing it: copy `rootfs.squashfs` and the `.dtb` file from the card's
  FAT partition (Windows can see that one) and read them on the PC. Note the kernel and SDL2 versions, the screen
  resolution, where the second card is mounted, and whether USB gadget support (configfs, MTP or network) is built in.
  Don't put these files in this repo: it's public, and they are Anbernic's firmware (section 8).
- Get the OpenDingux toolchain for JZ4770 (mipsel) into a container.
- Build a tiny SDL2 program: a sine wave you can change with the D-pad, plus the load meter. Test it in `qemu-mipsel`
  (with SDL's dummy drivers), then as an `.opk` app on the stock firmware.
- Also: read and write a test file on the second card, and try whether the USB port works in device mode.
- Done when: it plays clean sound on the RG280V and shows its load.
  *Done (2026-12-09). Results from `md-phase0.log`:*
  - *Sound: ALSA at 44.1 kHz with a 512-frame buffer (11.6 ms), as asked. No crackles (gaps) up to about a third of the
    chip at 44.1 kHz; the first came at about half (48 test voices). At 32 kHz there were none at half.*
  - *One test voice (a saw, a filter and an envelope) costs about 390 CPU cycles a sample at 996 MHz. About 27 fit
    in half the chip at 44.1 kHz, about 42 at 32 kHz.*
  - *The load has occasional brief spikes (up to 80 to 120% for one buffer) even with few voices, from other work on
    the one core. They didn't cause crackles at low load, but they are why the target is half the chip, not all.*
  - *Screen 320 x 480 at 60 Hz, CPU 996 MHz, second card at `/media/<card name>` (see section 10).*
  - *Next: `handheld/bench/` (MD Engine Test) times md-core itself on the device. Its first run found md-core too
    heavy (the band at 64%, crackling), so md-core was reworked for speed. Second run: the band at 32%, no crackles
    with a 1024-frame buffer (23 ms). Plan: 44.1 kHz, 1024 frames, about half the chip for sound, about 32 voices (later raised: see Phase 1)
    with stealing. Details in `handheld/bench/README.md`.*

**Phase 1: md-core on the desktop (several sessions).**
- Port the sounds: the synth voices, drum kits and effects from `js/01-audio.js`, using the light reverb from the start.
  *Done (2026-12-09): `handheld/core/`, with a render-to-WAV tool and a test that compares 55 cases against the web
  app's own code in Chromium. All 55 match; see `handheld/core/README.md`.*
- Port the clock, the scheduler, pads (launch at loop/bar), the turnaround (`js/30-turnaround.js`) and song playback.
- Load the web app's backup JSON.
- A render-to-WAV tool. Done when: a backup made on the phone renders to a WAV that sounds like the web version.
  *Done for a demo backup (2026-12-09): `core/md_song.c` loads a backup and plays its pads, sections and song with
  the drum arrangement; `build/md_play` writes the WAV. `make test-song` plays the song, each section and each pad
  both ways (md-core, and the whole web app in Chromium) and compares them: all 13 cases match, the whole song
  within 0.1 dB. Details in `core/README.md`.*
  *Terry's own backup (9 December 2026) matches as well: his 3 minute 18 second song within 0.7 dB, and all 16 pads.
  But it is about four times as heavy as the band test (up to 101 voices at once, 64 needed to sound the same), so
  on the RG280V it probably won't fit in half the chip at 44.1 kHz. The engine test now times a song from a backup
  on the device.*
  *The device run (9 December): his song's first 30 s take 71% of the chip at 44.1 kHz (52% at 32 kHz); live, the
  busiest parts (1:22 to 2:04, 2:45 to 3:04) take 118 to 153% and crackle; worst single buffers reach 200 to 350%.
  Fewer voices hardly help (48: 71.0%), and few voices are near-silent tails (under 4% of voice time below -60 dB),
  so the engine itself needs to be 2 to 3 times faster. Step one, done: filters in fixed point (`core/README.md`,
  Speed), 1.4 times faster on a PC, all tests still matching; the engine test compares them on the device (button B)
  and tries real-time priority against the spikes. Next, by what that shows: more of the voice in fixed point
  (oscillators, plucked strings, envelopes), and/or 32 kHz.*
  *Terry (10 December): 32 kHz is fine by him. So 32 kHz is an accepted fallback: about 27% less work, kept as the
  plan if 44.1 kHz can't be made to fit.*
  *Test 3 on the device (10 December): the fixed-point filters saved only 3% there (the conversions cost what they
  save); tiny numbers cost nothing extra; real-time priority is refused to apps; the spikes are in making the sound.
  A 2048-frame buffer rides over the spikes: the whole song at 32 kHz with 48 voices played with no gaps, at up to
  90% in the busiest parts. Profiling under QEMU then found the plucked strings making slow 64-bit and double
  conversions every sample; fixed (same sound, about 30% less work under QEMU). Test 4 measures that and profiles
  the device itself.*
  *Test 4 (10 December): the song's first 30 s down to 48% of the chip at 44.1 kHz (was 70%), 35% at 32 kHz. Its
  profile showed the plain mixing loops as the largest cost (25 cycles a sample for `o += x * g`); version 5 mixes
  four samples at a time, runs plucked strings a block at a time, and touches its memory at start-up (64 times real
  time on a PC, was 43). Question for the Phase 2 planning: is 46 to 64 ms of delay between a button and its sound
  acceptable? Pads launch on the beat, scheduled ahead, so only instant sounds would feel it.*
  *Test 5 (10 December): four-at-a-time mixing barely helped (47.7% at 44.1 kHz, 31.9% at 32 kHz): the chip waits on
  memory, not sums. Live at 44.1 kHz with 1024 frames the busiest stretch (1:24 to 1:51) sat at about 100%. Terry's
  answer on composing (step entry) settles the delay question: 2048 frames is fine. Version 6 makes fewer passes over
  memory per note and gives plucked notes a shorter loop, and the engine test now plays live at 32 kHz with 2048
  frames, the running plan unless 44.1 kHz comes within reach.*
  *Test 6 (10 December): **the whole song played live at 32 kHz, 2048 frames, 64 voices, with no gaps**, at up to
  73% of the chip in the busiest stretch. The worst buffers were mostly time taken by something else on the chip,
  not the engine. The chip's float unit takes about 4.5 cycles an operation, so from here savings mean fewer float
  operations (leaving things out), not fewer passes over memory. Performance is now good enough to start Phase 2's
  planning; cuts held in reserve if the UI needs room: a 48-voice cap, cheaper plucked strings, filters that skip
  the fixed-point conversions.*
  - *The tests play with auto mix off on both sides. Terry's phone has it on (it rides each part's level as it
    listens), so the phone sounds a little different from both. Port it, or leave it to the phone?*
  - *Voices: the demo song needs up to 45 at once and Terry's song up to 101; plan on 64, not 32.*
  - *Not yet ported: the live drum machine (its bars recorded into sections do play), the band layers' own sound
    settings, and the band brain (Phase 3).*
  - *Things found in the web app on the way (for Terry to decide; md-core copies the app as it is):*
    - *The song's drum arrangement, and drum machine bars recorded into sections, play through the band's sound path,
      not the pads' path that the comment at the top of `js/29-padbus.js` describes (`songPlayStep` doesn't wrap them
      in `withPad`). So the band's mixer and effects change them.*
    - *The Pads volume, auto mix and the "new turnaround" setting aren't restored when the app reloads: `00-core.js`
      only loads settings that are already in its list, and these three aren't. After a reload the Pads volume is
      back to 100% whatever it was set to, and auto mix to its default (on).*
    - *Each band layer's channel strip has a StereoPanner even when it is flat. With Lighter sound or not, a layer
      with only unpanned notes (a synth lead, the bass, the kick) comes out 3 dB quieter than without the strip, and
      the shared reverb's input is always stereo, which makes the reverb about 6 dB louder than a mono input would.
      That is how the app sounds now (and md-core copies it), but it probably wasn't meant: the strips were added as
      "no change until you change something".*

**Phase 2: the handheld interface (a few sessions).**
- **Start with a planning session, no code.** Terry wants to plan the screen layout and button mapping together:
  draw every screen at the real 320 x 240 size, make a table of what each button does on each screen, and build a
  clickable mock-up he can try on a PC or phone and change. Build only once he is happy with it. The list below is a
  starting point for that session, not a decision.
  *Draft 1 (10 December): `handheld/mockup/index.html`, a clickable mock-up of every screen at 320 x 240 with the
  button table for each and the questions to settle.*
  *Decided (10 December): the screen order stays, opening on Pads. The face buttons play the notes of the chord in
  each bar (not neighbouring scale notes). B is the lowest note, then Y, X, A going round; drums B kick, Y snare,
  X hat, A open hat. Animated slides between screens are wanted. Text size: judged on the device with
  `handheld/screentest` (MD Screen Test 1), which also measures drawing in software against letting the graphics
  chip stack and slide the screens (Terry asked whether the graphics chip could help), and checks for tearing.*
  *Test 1 results (10 December): drawing every frame in software broke up the sound (9 gaps at the song's busiest
  part); drawing only on change, or letting the graphics chip stack the screens, was fine (1 and 0 gaps, 11-17% of
  the chip). Most of the cost is SDL presenting each frame, about 6 ms, so the interface should show frames only
  when something changes. Details in `handheld/screentest/README.md`.*
  *Decided (10 December, Terry's sketch): **getting around is a screen picker on L1.** Hold L1 and the eight screens
  appear around the middle; hold a D-pad direction to choose one and let go of L1 to go there:*

  | | | |
  |---|---|---|
  | Drums | Pads | Song |
  | Band | | Compose |
  | Settings | Catches | Media |

  *This adds Settings and Media (music and video files) as screens. In MD Screen Test 2: a quick tap of L1 goes
  back to the screen before, B closes the picker, and the new screen slides in from its side. R1 is free.*
  *Test 2 results (10 December): full screen works; no sound gaps drawing on change or with the graphics chip. The
  cost is almost all sending pictures to the graphics chip (SDL's OpenGL ES 1 renderer swaps every pixel to
  blue-green-red first), not presenting. Test 3 draws in that order and sends only the rows that changed.*
  *Decided (10 December, Terry): **pads can be moved.** On Pads, R2 picks up the pad, the D-pad moves it, A puts it
  down and it swaps places with the pad there (B puts it back); also "Move this pad" in the pad's settings. So he
  can order them by type or however he needs. When the handheld saves its own data, pad positions must stay in step
  with the phone (anything that refers to a pad by its number moves with it).*
  *Catches' stars are the phone's 0-5 rating (Capture shelf), for marking the good ones; the handheld shows and sets
  the same rating.*
  *Test 3 results (10 December): drawing in the graphics chip's colour order and sending only the rows that changed
  cut the drawing thread from 15% to under 10% of the chip at the song's busiest part (8% on Pads with pads
  playing, 1.5% on Catches), with no sound gaps. That is how the interface draws.*
  *Decided (10 December, Terry): **text is smooth and large** (DejaVu Sans). **Starred catches come first** (most stars
  first, then newest), on the handheld and on the phone's Capture shelf (branch `phone-starred-first`). **Moving pads on the phone too**: done on the branch `phone-move-pads`
  ("Move this pad…" in a pad's sheet, then tap where it goes), so pad positions can match on both.*
  *Decided (10 December, Terry): **every version stays compatible.** The handheld reads the phone's backup file and
  saves its own changes as a backup file in the same format (`{ app: 'music-director', format: 1, saved, data }`),
  which the phone's Load a backup can open and the handheld can read back. It keeps every key it was given, even
  ones it doesn't use, and changes only what was changed on it (pad order and settings, stars), in the phone's own
  units (pad volume 0 to 1.5, EQ in dB, and so on). **Auto mix waits** until after testing on the device. Mixing
  without it: each pad's sound settings (volume, EQ, tone, reverb, echo, pan; already in md-core), the Pads volume
  for all pads (in md-core; the phone forgets it on reload, a web app bug noted above), and the band's mixer and
  effects (Phase 3, with the band).*
  ***MD Build 1 (10 December): `handheld/app`.** The first build of the app itself, from the screen tests' picker
  and drawing. Pads, Catches, Song and Settings play Terry's song with md-core: pads on the loop (A) or straight
  away (Y), Start stops all pads at the next bar, R2 moves a pad (playing pads keep playing), X opens the pad's
  sound settings in the phone's units and steps; catches starred first with stars to change, and "play alone" (Y);
  the song from the top or any block, and section loops; the Pads volume, text and slides in Settings (kept in
  `md-handheld.cfg`). Saving writes `music-director-backup-handheld.json` in Home with the moved pads, pad
  settings and stars; every other part of the backup comes back byte for byte (checked on the PC and under the
  MIPS emulator; uClibc reads some numbers back a hair off, so the writer keeps each number's own text), and the
  phone app loads it through its own restore button (tools/phone_load_check.js). Band, Compose, Drums and Media are
  still the mock-up, marked as such.*
  ***MD Build 2 (10 December): recording sections, and the sound's load.** Terry tested Build 1 (clean, no
  crackles) and asked for recording. L2 on Pads records into a section as the phone's Record button does
  (js/14-song.js): pick a section or a new one and the length (1, 2, 4 loops or until stopped, from st.recLoops);
  the take starts at the first bar a pad plays; each bar keeps the playing pads, their place in their loops and
  their settings; the section keeps its own copies of the catches (snapshotBars), joins the song line if new, and
  is saved into music-director-song2 the way the phone writes it. The phone loads it with SONG exactly as in the
  file, and plays every section (tools/phone_load_check.js). Build 1's log had shown the sound's load over 100% of
  a buffer at times; the engine test had already shown that about half of those moments is the sound waiting for
  the chip, not working. So the sound thread now asks for real-time priority (or a higher ordinary one), the log
  shows the sound's own work beside its time, and finishing a recording keeps the sound waiting only for a quick
  swap (about 1 ms). With Terry's pads, two thirds of the sound's work is the choir pad sound (two voices a note,
  ringing 2.6 s), so eight pads fill the 64 voices. On the RG280V the app froze on quitting after saving (the system
  also refused both priority requests); Builds 2.1 to 2.3 log each quitting step; 2.2's timer signal never fired on
  the device (stuck at closing the sound), so 2.3 uses a watcher thread that, after 6 s, logs the step and every
  thread's state and kernel wait, then ends the app. It showed the main thread had ended inside SDL's close-the-sound call
  with other threads left waiting; 2.4 closes the screen and ends the app without asking SDL to close the sound, and the drawing thread is at niceness 19.*
  ***MD Build 3 (10 December): pads, catches and the song line.** Build 2.4 quit cleanly on the RG280V after a
  10-minute session (Terry: the song sounded fine, though it filled all 64 voices). Build 3 adds the phone features
  Build 1 left out: "Add to pads" on a catch (assignPad: the first empty pad, no settings, turnaround from
  st.turnNew, the catch marked kept) and "Empty this pad"; keeping or leaving out a catch's layers (c.keep); adding
  and taking out blocks of the song line (SONG.order); and undoing a section's last take. All are saved as the
  phone writes them (tools/save_check.js lists them) and the phone loads the result exactly
  (tools/phone_load_check.js now also checks turnarounds, kept layers and saved marks).*
  ***MD Build 3.1 (10 December): the rest of the phone's song editing.** Terry asked for all the features left
  phone-only after Build 3: a pad's turnaround (off, at the end, every loop), a section's single bars (play from,
  repeat, delete), clearing a section, and the ready-made song lines (ABABCB, AABA, ABAB) with Clear the line.
  Saved as the phone writes them; the phone loads the results exactly. Only the phone's cell editor (single pads in a
  bar) is still phone-only.*
  ***MD Build 3.2 (10 December): the grid.** Terry asked for the phone's cell editor (js/31-song-edit.js): a
  section's grid of pads by bars, where picked cells are deleted, filled with their row's pad, swapped for another
  pad or made turnarounds, with undo. md-core does it as the phone does (tools/cell_check.js runs the same edits in
  the phone app and compares the songs). Also fixed: a take copied the layers the backup listed as kept, not the
  ones changed on the handheld since.*
  ***MD Build 3.3 (10 December): Fit and composing.** Terry asked for the phone's Fit on Pads and a start on
  composing. Fit is done in md-core as js/21-fit.js does it (length, notes to the other pad's chords, octave, the
  loop's join, tone and space, instrument), with the pad playing the fitted version while the sheet is open, "Keep it",
  "Put it on a free pad", Cancel and "Put the original back"; tools/fit_check.js runs the same steps in the phone app
  and the catches and pads come out the same. Catches made on the handheld go on the front of the shelf, as on the
  phone, and are saved by id. Compose is real: step entry on the face buttons (the bar's chord, B lowest), bass, lead
  and drums, up to 4 bars, chords ready-made or from a pad, played round alone or with a pad, and saved to a free pad
  as a catch the phone loads.*
- Screens: Pads (4 x 4 grid; D-pad moves, A starts or stops, X opens the pad's settings), Band (start/stop, intensity,
  key, tempo, layer on/off), Song (play, record a section, pick blocks), Drum machine.
- **Composing on the face buttons** (Terry, 10 December): notes assigned to the buttons, each press marks a note on a
  timeline, and the timeline plays back once the notes are set (step entry, not live playing). So nothing needs to
  sound the instant a button is pressed: a short preview of the note is enough, and the 46 to 64 ms of a 2048-frame
  sound buffer is fine.
- Save to the SD card. Load meter in a corner.
- Done when: Terry can play his phone-made pads on the handheld at a steady 0 crackles.

**Phase 3: the band brain (a few sessions).** Port the composer and brain (`js/02-composer.js`, `js/03-brain.js`),
then the drum programmer (`js/24-drums.js`). Done when: "Start the band" works on the handheld.
***MD Build 5 (10 December): the band.** md-core has the composer, the band brain and the catch, ported from
`js/02-composer.js`, `js/03-brain.js` and `js/05-capture.js` (`core/md_band.c`), with the band layers' own channel
strips (EQ, drive, tone, pan, reverb and echo). The app's Band screen is real: start and stop, energy, groove, human
feel, fills, the brain on or off, each part's level, off and alone, and R2 catches the last 1 to 16 bars (on the
first empty pad, as the phone). Checked against the web app in Chromium on Terry's backup: the parts that don't
depend on chance play exactly the same notes, and the rest the same numbers of notes; the sound is within about
1 dB overall and part by part (bass, pad, drums at 0.1 to 0.3 dB). It costs about as much as Terry's song. The
saved catches load on the phone (phone_load_check, save_check); clean under ASan; the MIPS build gives the same
sound under QEMU. Known differences: the phone's General MIDI leads ("gm:") and guitar tone play as the synth lead
(until Build 5.1);
at low energy, with only the kick left, the drums are about 3 dB quieter (the phone's hat panners seem to keep the
drum layer stereo after the hats stop); band settings changed on the handheld last until the app closes (saved
from Build 5.1); game mode
isn't ported. Still to do: the drum programmer (`js/24-drums.js`, the Drums screen), and timing the band on the
RG280V (the sound thread's share is in md-app.log).*
***MD Build 5.1 (11 December): the phone's sampled instruments, and band settings saved.** md-core plays the
phone's General MIDI recordings (`core/md_gm.c`, from `md-gm.pack`, made from `sounds/gm`) as `js/26-samples.js`
does: sampled leads, pad, bass, arp, acoustic, kits and the guitar's tone, in the band, pads, catches and the song.
20 cases match the phone in `compare.py`, and the band's sampled parts are within about 1.5 dB part by part. The app
gets them ready in the background after it starts (stand-ins until then) at its 32 kHz; the OPK and the card system
carry the pack. The Band screen's energy, band brain, feel and levels are saved for the phone (`st.inten`,
`st.brain`, `st.feel`, `st.mix`); the phone loads them (phone_load_check). Fixed on the way for every sound: the
mixer's 10 Hz low cut on each band layer, filters at the top of the range, and silent released notes holding
voices. Still to do: timing the sampled sounds' load on the RG280V (md-app.log says), and Compose's sound lists.*

***MD Build 5.2 (11 December): the sampled sounds in Compose.** Compose's Sound option goes on from the synth
sounds to the phone's short sampled list for the part, then (bass and lead) all 128; X jumps between the lists. A
sound you stop on is got ready in the background (a loader thread that now waits for more), and a saved composition
names it as the phone does.*

***MD Build 5.3 (11 December): the new look.** Terry's mock-up, matched to the RG280V's case, for Pads, Band and Pad
sound, and the same colours, panels, bars and Barlow Semi Condensed font for every other screen and pop-up. Band
shows each part's level as heard and Pads each pad's, from new engine meters (`md_meters`) that cost the sound
nothing measurable; Pad sound replaces the pad settings list with knobs, a fader and a picture of the loop. Band's
buttons changed: Left/Right picks a part, Up/Down sets it, R1 moves to the energy and the strip. To check on the
RG280V: the drawing thread's share in md-app.log while pads and the band play (the meter screens redraw about 21
times a second).*

***MD Build 5.4 (11 December): each band part's sound, and the band's effects.** X on a Band column opens Part
sound: the part's instrument (synth, the phone's sampled picks, all 128), its layer strip (EQ, tone, resonance,
drive, reverb, echo, pan), level, on/off and alone; Lead and Rising share the voices that take turns. Band effects
has the phone's reverb, echo, repeats, drive, pumping, width, warmth and gated snare. All saved where the phone keeps
them (`MdSound`, `md_song_set_sound`, `md_player_sound`). Band's Bass and Pad columns lit at last (their sidechained
voices weren't metered), and columns light relative to the setting, with "resting" for a part the arrangement has
left out.*

***MD Build 5.5 (11 December): the drum machine, sound made for the RG280V, and a handheld of its own.** Drums plays:
start (with the intro), verse A and B, fills, the ending, 13 styles and any kit, in time with the pads and the band,
whose own drums rest meanwhile; recorded into sections with L2 (`md_player_dm_*`, `md_song_set_drums`). The handheld
now has its own sound (`md_set_output`, `md_output`): a diffused 8-loop reverb in place of the web app's 4-loop one,
Hermite-read recordings, a soft ceiling and dither in place of the hard clip (the old path clipped 426 samples in 40 s
of Terry's song), and Sound out in Settings (Auto from the headphone socket, Headphones, Speaker: mono, high-pass at
170 Hz, levelled, about 5 dB louder). With no backup it starts a new song; the screens stop talking about the phone.
`make test` still checks the web app's sound, which `md_create` starts with.*

***MD Build 5.6 (11 December): a pad's notes edited in Compose.** Pad sound's Edit notes opens the pad's catch in
Compose (EDIT NOTES): any layer the pad plays, notes in the song's key, chord or scale buttons that toggle the exact
note at the cursor (so chords), drums in six rows, loop start and end markers set from the cursor, undo, Start to hear
it as the pad plays it (`md_song_notes_scratch`, `md_player_listen_pad`), and Write over pad N: a new catch
"<name> (edited)" on the pad, notes it had keeping all their fields, the original kept for Put original back
(`md_song_pad_overwrite`). Checked: md_song_test 154/154 (demo) and 155/155 (Terry's copy) with the save loaded back.*

***MD Build 5.7 (11 December): Compose grows.** Six parts (bass, lead, drums, pad, arp, guitar; `PLAY[]` maps them to
band layers, written as `pad`/`arp`/`pc` events with `inst` or `tone`), pieces of 1 to 16 bars (4096 notes, undo kept
per change and holding the length and chords), drums in six rows, the pad part stacking notes, your own chord per bar
(`CP.chords` 99), copy and paste of bars shared with Edit notes (`CLIP`: notes as heard, by layer; one part's moved by
octaves to the part it lands in; Edit notes can copy the loop), and Start from a catch (`md_song_catch_notes`, moved
into the song's key, its chords and its sounds from `md_song_note_json`). App only; md-core unchanged.*

***MD Build 5.7.1 (11 December): Rising on Band.** The rising melody's level moves from the strip to a column of its
own (eight columns: `NBCOL`), so with every column at zero the band is silent (Terry heard Rising playing on). Checked
by recording the app's sound with every column turned down: silent after the echo; with Rising left up, it plays on.*

***MD Build 5.8 (11 December): the first batch** (`BATCH.md`). Auto mix ported from js/22-mix.js: md-core listens to
each band layer after its level and strip (`md_lay_loudness`, K-style weighting, every fourth block) and rides it
after the strip, before the sends (`md_set_lay_trim`); the app runs the phone's balancing loop ten times a second
(`am_tick`, the presets' offsets and "room for the lead"), with `st.automix` loaded and saved. Acoustic moments
(`acFreq`) in Band's strip. Deleting a catch (`md_song_delete_catch`: a flag, so catch numbers don't move; the shelf
drops it on save). Delete pad, X edit / Edit pad, Reset asks, L1 back to Edit pad. A tap of Power suspends
(`/sys/power/state`), the sound paused around it. Checked: the guitar in Terry's song went from 3 to 5 dB over
everything to under drums, bass and lead; deletion saved and loaded (24 catches to 23).*
***MD Build 5.9 (13 December): Chords.** Terry's idea after the HiChord pocket synth: a new screen (`S_CHORDS`, X while
L1 is held; it has no picker direction, and slides in from above) that plays whole chords of a key on eight buttons:
the D-pad and Y, X, A, B are I, ii, iii, IV, V, vi, vii° and I an octave up of the key and scale chosen in its
settings (the song's to start with; ten scales, the pentatonic ones and the blues using their parent's chords). R1
held opens a ring of changes drawn as the picker (major/minor, dominant 7th, 7th, 9th, sus4, 6th or sus2, diminished,
augmented): a direction then letting go of R1 locks one on, a tap clears it, and A/B/X/Y play with it at once. L2
inverts, R2 + Up/Down moves the octave, a tap of R2 (or Select) opens the settings: key, scale, octave, sound (the
band's pad, strummed guitar, acoustic, lead, bass or arp, any of their instruments), play mode (play, three strums,
four arps, repeat at 1/8 or 1/16 of the BPM, drone) and voice leading (the inversion nearest the last chord). Start
records each chord as a bar of Compose's own chords (`CP.chords` 99, `CP.own[]`), one undo. Sound first: a chord's
notes go to the engine on the press (`md_player_play_at`), tagged, and letting go fades just them (`md_note_tag`,
`md_release_tag`, new in md-core: from the level they're at, notes not started yet dropped); a tap sounds at least
0.1 s. Checked: `make test` 75/75 and `make test-api` 160/160 (two new checks on letting go), the app's own sound
recorded on a PC (chords, an arpeggio held 2 s, a drone), and the MIPS build's pictures under QEMU identical to the
PC's. Built with the official OpenDingux toolchain (2022-09-22: gcc 11.1, uClibc-ng 1.0.38 and SDL 2.0.16, as the
firmware). Still to try on the RG280V: how quickly a chord starts, and the load with arps and 9ths.*
***MD Build 6.0 (13 December): the second batch, and Terry's way of working end to end.** Batch 1 to 4: Chords takes
(`TK` in screens.c: every note's on and off times, bars from the clock, `tk_json` to a catch; Play it round, Keep it,
Its chords into Compose, Record another take, Throw it away); tempo (`md_player_set_bpm`, Drums and Settings, saved as
`st.bpm`); hold for a longer note in Compose and Edit notes (`HOLD`, `hold_tick`); songs (each a backup file in Home,
the handheld's own named Song N; others never written over; `app_song_new`, `app_song_open`, the Songs pop-up). Then,
from going through listen, catch, pick parts, pads, arrangement, record live, master: one layer of a catch on a pad
(`md_song_put_layer_on_pad`); Chords takes played during a section recording go into the section where played
(`TKSEC`, `md_song_section_put_pad`, and `md_song_section_put_catch` when every pad is full; `rec_from` is now the
first recorded bar's step); a master stage in md-core (`MdMaster`, `md_set_master`: low shelf 120 Hz, peak 1 kHz, high
shelf 6 kHz, glue compressor, loudness into the limiter, M/S width; off when flat; `st.master`), the Song screen's
Master pop-up with styles, and recording the song to a WAV in Music (taken after md_render, before the media mix, with
a tanh ceiling from -1 dB). The band's phrasing (md_band.c): each motif note has a weight; with the brain on and Feel
up, the lead sometimes plays a grace note, a turn, a triplet or a passing note (at most one a bar), the bass an
approach note into a chord change, the hats a triplet into a bar, the snare a flam. Catches keep ornaments on the
nearest sixteenth (`rec_at`). Checked: `make test` 75/75, `make test-api` 168/168, md_song_test 169/169 (tempo, master,
a take into a section from a pad and from a catch), the phone's own code loading a section entry with no pad, a whole
scripted session under ASan (band, catch, layer, pads, drums, record, Chords take into the section, Master, Songs,
Compose), a 16 s bounce peaking at -0.08 dBFS, and the MIPS build's pictures under QEMU the same as the PC's (but for
the backup's file name).*
***MD Build 6.1 (13 December): deleting a catch keeps its pads.** Terry wants to clear catches once their parts are
on pads. `md_song_delete_catch` no longer empties pads: a catch a pad plays goes off the shelf (`Clip.off`, saved as
`c.shelf = false`, `MdCatchInfo.off_shelf`) and is dropped at save once no pad plays it (`clip_dropped`); a catch on
no pad is gone as before. The Catches screen leaves off-shelf catches out; Add to pads and Delete refuse them. The phone
app's `renderShelf` hides `shelf: false` catches (its own Delete still empties pads). Also in the phone app: drawing
the Song tab at start-up no longer trips on `DRUM_STYLES` before 24-drums.js has run (a song with drum machine rows
gave a page error). Checked: md_song_test 171/171 (on pads: off the shelf and still playing, saved and loaded; on no
pad: gone; its pads emptied: gone at the next save), the phone's code loading such a backup (pads as in the file,
no page errors), and Delete on the handheld under ASan with the save checked (24 catches kept, one marked off the
shelf, all 16 pads still playing theirs).*
***MD Build 6.2 (13 December): delete any note, hold to turn, a mastered copy.** Terry's three batch items. In
Compose and Edit notes, holding R2 and pressing a face button deletes that button's note at the line (`comp_delete`,
`ed_delete`: one starting there or sounding over it, with wrap; the only note there for any button; drums by the
button's drum on that step), with undo; R2's length step moved to its release (`S.comp.r2`, `r2_used`). main.c repeats
a held L2 or R2 (`RP`, `repeat_tick`: 0.35 s, then 0.09 s, 0.04 s after 1.2 s) where `scr_repeat_ok` allows it: Edit
pad's knobs and volume, Part sound, Band effects, the tempo and Media's volume. The Master's rows now start with Play
the song and **Save a mastered copy** (the old Record to a file), named "<song> mastered <style> <date time>.wav",
counting "m:ss of M:SS" while it plays through, with a 6 s message (`scr_toast_long`). Checked: `make test` 75/75,
`make test-api` 170/170, md_song_test 171/171, under ASan: deleting in Compose (deleted, undone, deleted again) and
Edit notes, a held R2 taking a pad's volume 100% to 150% in 1.5 s and a tap still one step, a mastered copy of an
8-bar song (16.4 s, the master heard in it), and the MIPS build's pictures under QEMU the same as the PC's (but for
the backup's file name and Home).*
***MD Build 6.3 (13 December): Band style.** Terry asked whether Google's Magenta RealTime could be used. It can't run
on the RG280V (230 million parameters at the smallest, on an Apple Silicon Mac) and makes sound, not notes, so catches
and Edit notes couldn't work on what it plays. Four of its ideas were made the band's own way instead, on a new Band
style page (B on Band; `st.bandStyle`): a style blended into the band's settings by any amount (`MdBandSet.style`,
`blend`; `pl` is what the band plays with), following chords played on the Chords screen and looping them once you stop
(`md_band_follow_chord`), or the pads' chord worked out from their notes each bar (`md_band_follow_pads`), Surprise
(how far the motifs change; 35% as before) and Memory (earlier leading tunes come back, changed). Checked: `make test`
75/75, `make test-api` 183/183 (follows D then F#m within a beat, loops "D F#m" a bar each, goes on from the top after
a restart, lets go when Follow is off, follows a pad's chord, Metal blended in gallops the guitar with your own guitar
setting kept, surprise and memory at 100% for 52 bars, saved and loaded), md_song_test 184/184 on Terry's song, the
phone's code loading a save with `st.bandStyle` (no page errors), under ASan: Band style changed and saved, chords
played on Chords followed ("D C Em"), the pads followed, and the MIPS build's pictures under QEMU the same as the PC's
(but for the backup's file name and Home).*
***MD Build 6.4 (13 December): Chords like a pocket chord synth, and the batch.** Terry's four batch items. Chords
has the HiChord's layout: Y, X, A, B play I to IV (R1 held: V to I hi), the D-pad is the joystick, changing the chord
while held (`ch_js_dir`; moved while a chord sounds, it plays again once settled), and R1's ring is gone. L2 tapped
swaps to Notes (`CH.nmode`: the scale's notes one at a time, each held on with its own tag, the D-pad for a sharp,
flat or octave; the band's chord is left alone), L2 held + the D-pad changes the sound and instrument (all 128
sampled ones), R2 + Left/Right the inversion. Band catches go to Catches only (`md_player_band_catch` with no pad).
The drum machine has its own Volume (`md_song_set_drum_vol`, saved as `drums.vol`, on the drum machine's recorded bars
too). Songs can be deleted (X, then A; `app_song_delete` moves the file to Home/Deleted; never the open song, twice
for a phone backup). Checked: `make test` 75/75, `make test-api` 189/189 (a band catch leaves the empty pad alone;
the drum machine's recorded bars quieter at 50% and silent at 0; the volume to the nearest 5% and saved), md_song_test
190/190 on Terry's song, the phone's code loading a save with `drums.vol` and a Notes take kept (no page errors),
under ASan: Chords in both modes with the joystick, R1, L2's sound and R2's inversion, a take recorded and kept, a
band catch, the drums volume, and songs deleted (an own one, then a phone backup asked twice), and the MIPS build's
pictures under QEMU the same as the PC's (but for the backup's file name and Home).*
***MD Build 6.5 (16 December): master without the drums, and quantise.** Terry's two batch items. Master has
"Drums under the song" on or off (`md_song_set_drums_on`, saved as `drums.on`): the song's drum arrangement and its
intro and ending; sections' recorded drum machine bars still play. Compose and Edit notes have Quantise (pop 19, `QZ`,
`q_apply` in screens.c): a range of bars, a grid of 1/8 to a bar, all the way or halfway, lengths, drums in or out;
every part in the range, doubled-up melody notes thinned, L2 undoes. Checked: `make test` 75/75, `make test-api`
193/193 (the song's drums meter 0.612 to 0.000 with the drums off, and the intro and ending bars gone), md_song_test
194/194 on Terry's song (its sections' own drums play on), the phone's code loading a save with `drums.on` false (no
page errors), under ASan: bass notes on steps 0, 3, 5, 7 quantised to beats (0, 4, 8; one doubled up taken out), again
("already in time"), undone, and Edit notes quantised to a bar with lengths; and the MIPS build's pictures under QEMU
the same as the PC's (but for the backup's file name and Home).*

**Phase 4: the media player (two or three sessions).**
- Music first: MP3, FLAC, WAV and Ogg from the storage card. A decoder thread fills a ring buffer a few seconds
  ahead; the audio callback only mixes it in as one more channel, so it can play under the band (play along to a
  track) and costs the band almost nothing. The load meter shows its cost.
- Then video: MPEG-1 at 320 x 240 with pl_mpeg, which is light enough for this chip. A PC script converts any
  video with ffmpeg first, so the handheld never has to decode anything heavier. The video's sound goes through the
  same mixer. Video takes the screen; the band may keep playing if the load meter allows.
- Plan the player's screens and buttons in the Phase 2 planning session.
- Done when: music plays alongside the band with no crackles, and a converted video plays smoothly with its sound.
  ***MD Build 4 (10 December): the media player.** Music (MP3, FLAC, WAV, Ogg with dr_libs and stb_vorbis) and
  MPEG-1 video (pl_mpeg) from the storage card, as planned: one decoder thread fills a 4-second ring buffer at the
  sound's rate; the sound callback adds it in as one more channel; video pictures wait in a small queue and are shown
  when the sound reaches their time (the clock runs on smoothly between the sound's 64 ms buffers, so no pictures
  are skipped on a PC). Checked on the PC (each format at the right pitch, stereo kept, 22/44.1/48 kHz converted, no
  sound gaps with Terry's pads playing, clean under ASan) and as a MIPS build under QEMU (every format decodes the
  same on uClibc). tools/to_handheld_video.bat and .sh convert videos with ffmpeg on the PC. Still to measure on the
  RG280V: the decoder's share of the chip, and pictures skipped (both in md-app.log).*

**Phase 5: the bespoke system (two or three sessions).**
*Decided (10 December, Terry): **Phase 5 is wanted.** The goal is the handheld as the Music Director in its own
package, flashed onto its own card, for the start-up, safer saving and quicker button response. Until then the
app (`md-app.opk`) on the current firmware carries on as planned. Memory isn't a limit (512 MB; the app uses a small
part), so the gains are steadiness and response, not playing more at once.*
- A Buildroot external tree based on the OpenDingux kernel and device tree for the RG280V.
- No launcher: init starts the Music Director straight away. Read-only system partition, saves on a separate
  partition. Clean power-off (save first). Aim for under 5 seconds from power-on to sound.
- A "safe mode" (hold a button while switching on) that opens a USB file share or a recovery shell.
- Test the boot flow in `qemu-system-mipsel -M malta` first, then on a spare microSD card.
- The two cards and the USB link to the PC, as in section 10.
- Done when: switching it on goes straight into the Music Director, and plugging the USB cable into the PC shows the
  storage card in Windows Explorer. Never overwrite the card that has Terry's current firmware on it: use a spare card.

*First version made (10 December): the Music Director system, in `handheld/os` (see its README). Rather than a new
Buildroot system, it takes Terry's own OpenDingux system and adds the Music Director to it, so the USB link, the
second card and sound all stay as they are: switching on goes straight into the Music Director, holding Select at
start gives the usual menu (safe mode), quitting gives the menu too, and power-off asks the Music Director to save
first. Bluetooth and Avahi are off for a quicker start. It goes on a spare card as the firmware's own update file
(`update_r.bin`), which the start-up program installs, keeping the old system as `rootfs.squashfs.bak`. Still to
measure on the handheld: the time to sound. A read-only system partition comes free (OpenDingux's is already).*

**Phase 6 (optional): extras.** A few sampled instruments (pre-decoded 16-bit, chosen and trimmed to fit), the
handheld as a USB MIDI device on the same cable, and recording to WAV on the storage card.

## 7. Rules for this work

- Same house rules as the web version (see `AGENTS.md`): British English, plain wording in anything Terry sees, log
  each change in `contributions/`.
- Keep `md-core` free of platform code, so it can move to other hardware.
- Every sound recipe ported from JavaScript gets a test that renders it and compares level and spectrum with the web
  version. A guide, not a rule (section 10): a deliberate simplification is fine if it still sounds good; note it.
- Measure on the device before adding anything heavy. Keep the load meter.
- Don't touch Terry's existing SD cards or firmware: work on spare cards, and say clearly before anything is written.

## 8. Rights and licences (before anything is shared or sold)

- The Linux kernel, OpenDingux and Buildroot packages are GPL: if a bespoke system image is ever given out, its source
  (and changes) must be offered too. Our own Music Director code can stay ours: it's a separate program.
- SDL2 is zlib-licensed (fine to bundle). Check each other library's licence when it's added.
- Media player libraries: dr_libs (public domain or MIT-0), stb_vorbis (public domain or MIT), pl_mpeg (MIT): all fine
  to bundle. Avoid ffmpeg and libmad on the handheld (heavy, and LGPL/GPL). ffmpeg on Terry's PC for converting is fine.
- uMTP-Responder (for the USB file link) is GPL-3: fine as a separate program, but its source must be offered if a
  system image is given out.
- Don't redistribute Anbernic's stock firmware or any part of it.
- Sampled instruments: the GeneralUser GS licence allows use in software; the earlier caveat stands (its author can't
  trace every sample's origin). Swap in fully traceable samples before selling anything that contains them.

## 9. Why it's worth it (and the honest effort)

- **Effort:** this is a real project: roughly 10 to 15 Claude Code sessions to a usable instrument (plus 2 or 3 for the media player), done in evenings
  over weeks. Phase 0 is a single evening and tells us early whether the chip copes.
- **What it opens up:** a portable C engine is the key piece. The same core could run on the RG40XX V (much stronger,
  millions of H700 handhelds sold), a Raspberry Pi music box, a VR plug-in for the music room idea, or a small
  microcontroller instrument.
- **Money angle (to test later, not a market rate):** a "Music Director for retro handhelds" image or app, offered
  pay-what-you-want on itch.io, aimed at the handheld chip-music crowd. The RG280V itself is a small market now it's
  discontinued; the H700 family is where the audience is. Decide this after phase 2, when there's something to show.

## 10. Requirements Terry added (9 December 2026)

**Sound good and run smoothly, before matching the phone exactly** (10 December). Terry wants every drop of
performance from the RG280V, and expects something good to come from its limits. So: don't sweat the tiny details.
It must sound good and play without crackles; if leaving something out (or doing it more simply) keeps it clear and
smooth, leave it out. The web comparison tests stay as a guide to the sound, not a rule that it match: where md-core
simplifies something on purpose, the test's limit for that case is loosened and the reason written down. Settled
with this: 32 kHz is fine, a 2048-frame buffer is fine (step entry, above), and the voice count is whatever sounds
good within the chip.

**Plan the screens and buttons first.** Before any UI code, a session to plan the screen layout and button mapping
with Terry (see Phase 2). Phases 0 and 1 use only a basic test screen, so nothing is fixed early.

**A media player, music and video, at low cost to the rest.** See Phase 4. The rule: decoding happens on its own
thread into a buffer, never in the audio callback, and nothing is loaded whole into memory: it streams from the
storage card. Video is MPEG-1 converted on the PC, so the handheld only ever decodes the cheap format.

**Two SD cards, both ours.** The finished system owns both slots:

| | Card 1: system | Card 2: storage |
|---|---|---|
| Holds | boot files, kernel, read-only system, the Music Director, a small settings partition | saves, backups, pads and songs, samples, music, videos, recordings |
| Format | Linux (squashfs + a small ext4 or FAT settings partition) | FAT32 or exFAT, so Windows reads it directly |
| Written to | almost never (settings only) | all the time |
| Shown on the PC over USB | never (protects the system) | yes |

- The Music Director must still start if card 2 is missing or unreadable (settings on card 1, a message on screen,
  saving disabled until a card is in).
- Memory: with 512 MB, anything large (long samples, music, video) streams from card 2 through small buffers
  instead of being loaded. The sample library can then be bigger than the memory. No swap file on the SD cards
  (slow, and wears them out).
- Safe saving: write a new file, flush it, then rename it over the old one, so a power cut or a pulled card can't
  leave a half-written save. Notice when card 2 is removed and stop writing to it.
- On the stock firmware (phases 0 to 4) the firmware mounts the second card at `/media/<the card's name>`, not
  `/media/sdcard` (Phase 0 found Terry's exFAT card at `/media/Basic data partition`). Find it by its device,
  `/dev/mmcblk1`, in `/proc/mounts`.

**A USB cable link to the PC instead of swapping cards.** Plug the RG280V's USB-C port into the PC and see card 2 in
Windows Explorer, to copy, rename, delete or edit files.

| Option | On Windows | Catch | Use |
|---|---|---|---|
| MTP (like an Android phone), with uMTP-Responder | appears in Explorer, drag and drop, no drivers | a small program runs on the handheld; the Music Director must reload a file changed from the PC | everyday |
| USB mass storage | appears as a USB stick | the Music Director must let go of card 2 while it's plugged in | fallback if MTP is troublesome |
| USB network (RNDIS/ECM) + file share and SSH | a network drive, plus a shell for development | Windows drivers can be fiddly | safe mode and development |

Recommendation: MTP in normal use, USB network in safe mode. **Both already work on Terry's current firmware**
(section 11), so Phase 5 reuses OpenDingux's set-up rather than writing it. USB mass storage is not built into that
kernel, which is another reason to use MTP. The same cable could later add a USB MIDI device (Phase 6) as part of
one combined USB gadget (it would need the kernel's MIDI gadget option turned on).

## 11. What Terry's current firmware has (checked 9 December 2026)

From copies of the card's `uzImage.bin`, `mininit-syspart`, `modules.squashfs`, `rootfs.squashfs` and the home folder.
These files stay off this repo (it's public).

- **System:** OpenDingux "beta" (kernel 5.15.0-rc6-opendingux, built 13 February 2022; Buildroot 2021.08). Its source is
  public, which makes it the natural base for Phase 5.
- **Start-up:** `mininit` mounts `rootfs.squashfs` and `modules.squashfs`, and keeps `.bak` copies to fall back on.
  Then `~/.autostart` (from a community set-up by MashTec / FGL82) starts SimpleMenu, or gmenu2x if it's missing.
- **Shortcut for phases 0 to 4:** pointing `~/.autostart` at the Music Director's `.opk` makes the handheld start
  straight into it on the current firmware. Keep a copy of the original file so it's a one-file change back.
- **Places:** home is `/media/data/local/home` (also `/usr/local/home`), apps go in `/media/data/apps`, the second card is
  `/media/<the card's name>` (look for `/dev/mmcblk1` in `/proc/mounts`). Apps are `.opk` files run with `opkrun` (the `gcw0` target).
- **Libraries:** SDL2 2.0.16 with SDL2_mixer, SDL2_ttf, SDL2_image, SDL2_gfx and SDL2_net; SDL 1.2; ALSA; FLAC;
  OpenGL ES; Python 3.9. No ffmpeg and no video player.
- **USB link (works today):** when the cable goes in, the `usb` script sets up the port. In MTP mode (the default)
  Windows sees a device with "Home", "Apps" and each card under `/media` (the second card by its own name), with
  read and write. The other modes are USB network (ECM for Windows 10 and later, RNDIS for older Windows) at
  10.1.1.2 with an SSH server (dropbear). The mode is chosen with `usb-chooser` and saved in `/usr/local/etc/usb.conf`.
  So Phase 0 can install test builds over the cable instead of moving cards.

## Sources

- RG280V specifications: https://retrocatalog.com/retro-handhelds/rg-280v
- OpenDingux on JZ4770 (upstream kernel, device trees): https://pcercuei.gitlab.io/opendingux/2020/06/09/update-on-gcw-zero-20200531.html
- OpenDingux ports on JZ4770 devices: https://gameblabla.github.io/gcw0.html
- picoloop on OpenDingux: https://github.com/yoyz/audio
- LittleGPTracker GCW-Zero port discussion: https://chipmusic.org/forums/post/244883
- A bespoke single-purpose system on an Anbernic handheld (RG40XX V, Nerves): https://github.com/kek/nerves_system_rg40xxv
- pl_mpeg (MPEG-1 video and MP2 audio decoder, one file, MIT): https://github.com/phoboslab/pl_mpeg
- dr_libs (MP3, FLAC, WAV decoders, one file each): https://github.com/mackron/dr_libs
- stb_vorbis (Ogg Vorbis decoder): https://github.com/nothings/stb
- uMTP-Responder (MTP on Linux USB gadget): https://github.com/viveris/uMTP-Responder
