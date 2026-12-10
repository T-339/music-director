# MD Screen Test: the Phase 2 screens on the RG280V

The main screens of the Phase 2 mock-up (`handheld/mockup/index.html`) drawn at their real size on the device,
with your song playing underneath, plus Settings and Media from Terry's screen-picker sketch. It's for three things:

- **Text size.** Two typefaces (pixel and smooth) at three sizes, so you can judge them in your hand.
- **Getting around, and slides.** Hold L1 for the screen picker (below). The new screen slides in from the side
  it sits on in the picker; the menu changes how long a slide takes (or turns slides off).
- **What drawing costs.** The screens can be drawn three ways, and the app measures each while the song plays.

The screens look and respond as in the mock-up (the same made-up pads, catches and song), but they don't play
anything yet: the sound is just your song, round and round.

## Running it

Your backup should still be in the handheld's **Home** folder from the engine test. If not, copy it there again
(the web app's Backup button, a file ending in `.json`). Without one it works, silently.

1. Connect the RG280V to the PC with the USB-C data cable, open it in File Explorer, open **Apps**, and copy
   `md-screens.opk` into it.
2. Unplug, find **MD Screen Test 2** in the menu and start it (it replaces Test 1, which you can delete).
3. **For the first minute it tests itself**: it opens the picker and slides to the next screen on its own, drawn
   three ways in turn, with a purple banner saying which. Leave it alone (B skips the test). It ends with a box of results: any button
   carries on.
4. Then try it:

   | Button | Does |
   |---|---|
   | Hold L1 | the screen picker: the eight screens around the middle, as in Terry's sketch |
   | D-pad, while holding L1 | choose the screen in that direction (diagonals: press both); it stays chosen if you let go of the D-pad |
   | Let go of L1 | go to the chosen screen. A quick tap of L1 with nothing chosen goes back to the screen before |
   | B, while holding L1 | close the picker and stay where you are |
   | R1 | free for now |
   | D-pad, A, B, X, Y, L2, R2, Start | as in the mock-up on each screen (pads start and stop, lists move, notes go on the Compose timeline). On Media, A plays or pauses, Left/Right skip 10 s, X sets it to play under the band |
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

   The picker:

   | | | |
   |---|---|---|
   | Drums | Pads | Song |
   | Band | | Compose |
   | Settings | Catches | Media |

   Settings and Media are drawn so the picker is complete, with made-up rows; they don't change anything yet.

   The menu also shows the **last button pressed and its key**, to check the button table in the briefing
   (X should be Space, Y Left Shift).
5. Plug the cable back in, open **Home**, copy `md-screens.log` to the PC and send it to Claude, with which text
   size you liked.

## The speed test

Test 1 showed that drawing every frame in software starves the sound, so Test 2 drops it and compares:

| Part | What |
|---|---|
| 1. Software, on change | the chip draws the whole screen only when something has changed, and every frame during a slide |
| 2. Graphics chip | the chip draws each screen into its own picture only when it changes; the graphics chip stacks the pictures (top bar, screen, pop-ups and the picker) and slides them |
| 3. Graphics chip, lower priority | the same, with the drawing thread at a lower priority than the sound, so the sound always goes first |

Each runs for 20 seconds, opening the picker and sliding to the next screen every 1.25 seconds, with your song
started again each time at its busiest part (1:20 in). The log gives, for each: frames a second, how much of the
chip the drawing thread used, split into drawing, sending pictures to the graphics chip, stacking them, and
presenting the frame, and the sound's load and gaps. After the test it stays on the graphics chip at the lower
priority (a program can lower its own priority but can't raise it again); the log notes every 5 seconds what it
costs as you use it.

Test 2 also asks SDL for its OpenGL ES 2 renderer (Test 1 got OpenGL ES 1) and says in the log which it got.

## The three ways of drawing

| Drawing | What happens each frame |
|---|---|
| Software, every frame | the chip draws the whole screen 60 times a second and sends it to the graphics chip to show |
| Software, on change | the same, but only when something on the screen has changed (a button, the beat, the load meter), and every frame during a slide |
| Graphics chip | the chip draws each screen into its own picture only when it changes; the graphics chip stacks the pictures (top bar, screen, menu and messages) and slides them, so a slide costs the chip almost nothing |

Software every frame is still in the menu, for comparison.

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
eight screens and their buttons, ported from the mock-up), `md_screens.c` (the app: sound, the three ways of drawing,
the picker, slides, the menu, the speed test).

## Results

### Test 1 (10 December)

The picture filled only the middle half of the screen. The panel is 320 x 480 with tall pixels, and SDL kept the
320 x 240 picture's shape (letterboxing it) instead of doubling each line. Test 2 stretches it to fill the screen
(scale 1 x 2 on the device), and logs the size it got.

SDL picked its OpenGL ES 1 renderer, waiting for the screen's refresh (17.8 ms a frame). With your song at its
busiest part (1:20):

| Drawing | Frames a second | Drawing thread | Sound (share of real time) | Gaps |
|---|---|---|---|---|
| Software, every frame | 38 | 47% (drawing 15%, SDL 32%) | 132%, worst buffer 235% | 9 |
| Software, on change | 13 | 17% (drawing 4%, SDL 11%) | 89% | 1 |
| Graphics chip | 14 | 11% (drawing 1%, SDL 8%) | 83%, worst buffer 130% | 0 |

- Drawing every frame takes too much: the sound broke up. On change, or the graphics chip, is fine.
- Most of the cost is SDL presenting the frame, about 6 ms of the chip for each frame shown, even when the graphics
  chip does the stacking. Our own drawing is cheap. So the fewer frames shown the better, and slides cost what
  their frames cost.
- The tearing test wasn't run.

### Test 2

*Waiting for the run on the device.*
