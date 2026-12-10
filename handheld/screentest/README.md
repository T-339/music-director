# MD Screen Test: the Phase 2 screens on the RG280V

The six main screens of the Phase 2 mock-up (`handheld/mockup/index.html`) drawn at their real size on the
device, with your song playing underneath. It's for three things:

- **Text size.** Two typefaces (pixel and smooth) at three sizes, so you can judge them in your hand.
- **Slides.** L1/R1 slide between the screens, and the menu changes how long a slide takes (or turns slides off).
- **What drawing costs.** The screens can be drawn three ways, and the app measures each while the song plays.

The screens look and respond as in the mock-up (the same made-up pads, catches and song), but they don't play
anything yet: the sound is just your song, round and round.

## Running it

Your backup should still be in the handheld's **Home** folder from the engine test. If not, copy it there again
(the web app's Backup button, a file ending in `.json`). Without one it works, silently.

1. Connect the RG280V to the PC with the USB-C data cable, open it in File Explorer, open **Apps**, and copy
   `md-screens.opk` into it.
2. Unplug, find **MD Screen Test 1** in the menu and start it.
3. **For the first minute it tests itself**: the screens slide past on their own, drawn three ways in turn, with a
   purple banner saying which. Leave it alone (B skips the test). It ends with a box of results: any button
   carries on.
4. Then try it:

   | Button | Does |
   |---|---|
   | L1 / R1 | slide to the screen before or after |
   | D-pad, A, B, X, Y, L2, R2, Start | as in the mock-up on each screen (pads start and stop, lists move, notes go on the Compose timeline) |
   | Select | the menu |

   The menu (Up/Down pick a row, Left/Right change it, A does it, B closes):

   | Row | Does |
   |---|---|
   | Part | on Compose only: bass, lead or drums |
   | Text | Pixel or Smooth, small, medium or large (six in all) |
   | Slides | off, 0.1, 0.15, 0.2, 0.3 or 0.5 seconds |
   | Drawing | software every frame, software on change, or the graphics chip (below) |
   | Speed test again | the one-minute test from the start |
   | Tearing test | white bars moving across: if one looks broken or bent part way down, the screen tears |
   | Quit | |

   The menu also shows the **last button pressed and its key**, to check the button table in the briefing
   (X should be Space, Y Left Shift).
5. Plug the cable back in, open **Home**, copy `md-screens.log` to the PC and send it to Claude, with which text
   size you liked.

## The three ways of drawing

| Drawing | What happens each frame |
|---|---|
| Software, every frame | the chip draws the whole screen 60 times a second and sends it to the graphics chip to show |
| Software, on change | the same, but only when something on the screen has changed (a button, the beat, the load meter), and every frame during a slide |
| Graphics chip | the chip draws each screen into its own picture only when it changes; the graphics chip stacks the pictures (top bar, screen, menu and messages) and slides them, so a slide costs the chip almost nothing |

The speed test runs each for 20 seconds, sliding to the next screen every 1.25 seconds, with your song started
again each time at its busiest part (1:20 in). The log gives, for each: frames a second, how much of the chip the
drawing thread used (split into drawing, and SDL with the graphics driver), and the sound's load and gaps. After
the test it uses software on change; the log notes every 5 seconds what it costs as you use it.

## Building

The fonts are made at build time from TrueType files by `../tools/make_fonts.py` (needs Python 3 with Pillow):
Pixelify Sans from `../fonts` (SIL Open Font License, beside it) and DejaVu Sans (set `SMOOTH_TTF` if it isn't at
`/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf`). They're turned into bitmaps at the exact sizes the screens use,
so the device only copies pixels.

```
make desktop        # this computer (SDL2 development files); the RG280V's keys (see the briefing)
make shots          # pictures of every screen at every text size, in shots/
make opk CROSS=... SDL_INCLUDE=... SDL_LIBDIR=...    # the RG280V, as for ../bench
```

For testing: `MD_TEST_SECONDS=n` quits after n seconds, `MD_SPEED_SECONDS=n` makes each part of the speed test n
seconds, `MD_SHOTS=dir` writes pictures of every screen and quits, `MD_FRAMES=dir` saves the first 600 frames
shown. Under `qemu-mipsel` with SDL's dummy drivers it runs, but its timings mean nothing.

Files: `ui_draw.c` (boxes, dots and text, all in whole numbers: the RG280V's float unit is slow), `screens.c` (the
six screens and their buttons, ported from the mock-up), `md_screens.c` (the app: sound, the three ways of drawing,
slides, the menu, the speed test).

## Results

*Waiting for the first run on the device.*
