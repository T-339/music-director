# Music Director Lite (RG280V)

A streamlined Music Director for the Anbernic RG280V: catch the band's best moments, shape their parts in Compose,
put them on pads, play the pads into a song, and save a WAV. Five tabs (**Chords · Band · Compose · Pads · Song**)
and one button map. The plan is in `planning/` (`04-brief.md` is the brief, `05-build-plan.md` the milestones).

It is its own app beside the full one (`../app`, Build 6.5), with its own sources, Makefile and OPK. It uses the
shared sound engine md-core (`../core`) and the drawing code (`../screentest/ui_draw.c`, fonts made by
`../tools/make_fonts.py`) unchanged.

## What's in it so far: M0, the skeleton

- Opens the sound as the full app does (32 kHz, a 2048-frame buffer, md-core with 64 voices) and plays a soft
  C major chord.
- Draws 320 x 240, stretched 1 x 2 to the panel, and only when something changes.
- The tab strip with Band lit, a placeholder for each tab, and the hint bar. **L2 / R2** move between the tabs.
- **Select** opens Help (the button map) with **Carry on** and **Quit**. Quitting follows the full app's Build 2.1-2.4
  lessons: a watcher ends the app if quitting is stuck for 6 s, and on the handheld the app never asks SDL to close
  the sound (the system does it as the app ends). Everything goes to `md-lite.log` in the home folder.

![Band](pictures/m0-band.png) ![Pads](pictures/m0-pads.png) ![Help](pictures/m0-help.png)

## Building

Set up the toolchain first (`TOOLCHAIN.md`, one script), then in this folder:

```sh
make desktop      # for this computer (SDL2 development files): ./md-lite-desktop
make asan         # the same with ASan and UBSan: ./md-lite-asan
make opk          # the RG280V build, packaged as opk/md-lite.opk
```

On a PC the RG280V's buttons are keys: arrows, A = Left Ctrl, B = Left Alt, X = Space, Y = Left Shift, L1 = Tab,
R1 = Backspace, L2 = Page Up, R2 = Page Down, Start = Return, Select = Escape.

## The scripted test

```sh
make test         # the ASan build runs the script: pictures, sound and log in shots/pc, then checked
make test-qemu    # the RG280V build runs the same script under qemu-mipsel (shots/mips); pictures compared with the PC's
```

The script (`SCRIPT` in the Makefile) is: open, R2, R2, L2, Select, Down, A (Quit). Both runs use SDL's dummy video
and disk sound drivers. `tools/check_run.py` checks there are the six pictures (Band, Compose, Pads, Compose, Help,
Help with Quit chosen), that the log shows Quit and "quit: closed" with nothing stuck or crashed, that the opening
chord isn't silent, and for the QEMU run that every picture is byte for byte the PC's. ASan reports would end the
run with an error.

Settings for checking by hand: `MD_PRESS="wait:1,R2,Select"` presses buttons by itself, `MD_FRAMES=dir` saves each
new picture shown (PPM), `MD_TEST_SECONDS=n` quits after n seconds, `MD_FORCE_ABGR=1` draws in the RG280V's colour
order, and on the RG280V build `MD_FREE_AT_EXIT=1` quits the long way.

## The OPK

`opk/md-lite.opk` holds only `md-lite`, `default.gcw0.desktop` ("Music Director Lite") and `icon.png`. Connect the
RG280V to the PC, open **Apps**, copy `md-lite.opk` into it, unplug, and start **Music Director Lite** from the menu.
It sits beside the full app (a different file name) and doesn't need its sample pack yet.
