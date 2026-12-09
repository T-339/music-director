# Phase 0: the sound and load test

A small test program for the RG280V. It proves the tools work and measures what the chip can do, before any real
Music Director code is written (see `../BRIEFING.md`, Phase 0).

What it does:

- plays a tone you control with the D-pad;
- adds **test voices** (a saw wave through a filter, with a plucky envelope: the kind of voice the Music Director
  will use) four at a time;
- shows the **audio load**: how much of each sound buffer's time the chip spends making the sound. Under 50% is the
  target; the grey line on the bar marks 50%. **Gaps** counts moments the sound probably ran dry (a crackle);
- runs a **benchmark** (L2) that steps from 0 to 96 voices and works out what one voice costs;
- checks the second SD card can be written to, shows which button you pressed (and the key it sends), the screen
  mode and the CPU speed;
- writes everything to a log file, `md-phase0.log`, in your home folder.

## Trying it on the RG280V

1. Switch the RG280V on and connect it to the PC with a USB-C cable that carries data (not a charge-only one).
2. In File Explorer it should appear as a device, like a phone does. Open it, then open **Apps**, and copy
   `md-phase0.opk` into it. If it doesn't appear, the USB mode may be set to network: choose the USB mode tool and
   pick **Mass Storage** (despite the name, that's this phone-style link).
3. Unplug, find **MD Phase 0** in the menu (in SimpleMenu's apps section, or gmenu2x's *applications*) and start it.
4. You should hear a tone. Try the buttons (the help is on screen):

   | Button | Does |
   |---|---|
   | Up / Down | tone pitch |
   | Left / Right | tone volume |
   | A | tone on or off |
   | B | mute everything |
   | X / Y | add or remove 4 test voices |
   | L1 / R1 | smaller or bigger sound buffer |
   | Start | switch between 44.1 kHz and 32 kHz |
   | L2 | run the benchmark (about 40 seconds; leave it alone while it runs) |
   | R2 | reset the peak and gaps |
   | Select | quit |

5. Run the benchmark once at the start settings (44.1 kHz, buffer 512). If you have time, run it again at 32 kHz.
6. Quit, plug the cable back in, open **Home**, and copy `md-phase0.log` to the PC. Send its contents back to Claude:
   that's the answer to "can the chip cope?".

Nothing on the cards is changed: the program only writes its log in your home folder and a small test file on the
second card, which it deletes straight away.

## Building it

On a PC with SDL2 development files: `make desktop`, then `./md-phase0-desktop`. The buttons are the same keys as the
RG280V sends: arrows, Left Ctrl (A), Left Alt (B), Space (X), Left Shift (Y), Tab / Backspace (L1 / R1),
Page Up / Page Down (L2 / R2), Enter (Start), Escape (Select).

For the RG280V: `make opk CROSS=<toolchain prefix>`, see the top of the `Makefile`. The official OpenDingux toolchain
works. The one used for this build was built from OpenDingux's own Buildroot at the firmware's exact version
(`26145a93f2`, uClibc-ng 1.0.38, gcc 11.1, binutils 2.37, hard float in FPXX mode, legacy NaN, `--with-mips-plt`), with `SDL_INCLUDE` pointing at the
SDL 2.0.16 headers and `SDL_LIBDIR` at the firmware's own `usr/lib`, because the firmware's C library is uClibc,
not glibc.

Testing without the device: the RG280V build runs in `qemu-mipsel` with the firmware's libraries
(`qemu-mipsel -cpu 24Kf -L <firmware root> ./md-phase0`) and SDL's dummy video and disk audio drivers. Settings for tests:
`MD_TEST_SECONDS=n` quits after n seconds, `MD_BENCH=1` runs the benchmark and quits, `MD_SCREENSHOT=file.bmp` saves
the last screen. QEMU's timings mean nothing; only the real device's numbers count.
