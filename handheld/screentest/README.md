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
2. Unplug, find **MD Screen Test 3** in the menu and start it (it replaces Tests 1 and 2, which you can delete).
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
   | R2, on Pads | pick up the pad to move it: the D-pad moves it, **A** puts it down (it swaps places with the pad there, or moves into an empty one), **B** puts it back. Also "Move this pad" in the pad's settings (X) |
   | X, on Catches | one more star (0 to 5, then none again), the same rating as on the phone |
   | Select | the menu |

   The menu (Up/Down pick a row, Left/Right change it, A does it, B closes):

   | Row | Does |
   |---|---|
   | Part | on Compose only: bass, lead or drums |
   | Text | Pixel or Smooth, small, medium or large (six in all) |
   | Slides | off, 0.1, 0.15, 0.2, 0.3 or 0.5 seconds |
   | Drawing | software every frame, software on change, or the graphics chip three ways (below) |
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

Test 2 showed the biggest cost is sending pictures to the graphics chip. The graphics chip (through SDL's OpenGL ES 1
renderer) takes pixels in the order blue, green, red; we drew them red, green, blue, so SDL swapped every pixel of
every picture before sending it. Test 3 runs the graphics-chip way three times, sending pictures differently:

| Part | What |
|---|---|
| 1. Chip, as test 2 | whole pictures, swapped by SDL |
| 2. Chip, in its colour order | whole pictures, drawn in the chip's order, so nothing is swapped |
| 3. Chip, changed rows only | the same, but only the rows that changed since that picture was last sent (on Pads, mostly the progress bars of the pads playing) |

Each runs for 20 seconds, opening the picker and sliding to the next screen every 1.25 seconds, with your song
started again each time at its busiest part (1:20 in). The log gives, for each: frames a second, how much of the
chip the drawing thread used, split into drawing, sending pictures to the graphics chip, stacking them, and
presenting the frame, how many rows were sent a frame, and the sound's load and gaps. Afterwards it stays on part
3, with the drawing thread at a lower priority than the sound (it made no difference to the cost in Test 2, and
the sound should go first); the log notes every 5 seconds what it costs as you use it.

## The three ways of drawing

| Drawing | What happens each frame |
|---|---|
| Software, every frame | the chip draws the whole screen 60 times a second and sends it to the graphics chip to show |
| Software, on change | the same, but only when something on the screen has changed (a button, the beat, the load meter), and every frame during a slide |
| Graphics chip | the chip draws each screen into its own picture only when it changes; the graphics chip stacks the pictures (top bar, screen, menu and messages) and slides them, so a slide costs the chip almost nothing. In the menu three ways: as test 2, in the chip's colour order, and changed rows only |

The software ways draw in the chip's colour order from Test 3 on. Software every frame is still in the menu, for
comparison.

## Building

The fonts are made at build time from TrueType files by `../tools/make_fonts.py` (needs Python 3 with Pillow):
Pixelify Sans and Barlow Semi Condensed from `../fonts` (both SIL Open Font License, the licences beside them), and
DejaVu Sans Bold for the few symbols Barlow doesn't have, such as the arrows and stars (set `SYMBOL_TTF` if it isn't
at `/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf`). They're turned into bitmaps at the exact sizes the
screens use, so the device only copies pixels. The app's smooth text style is Barlow Semi Condensed Medium; the
screens drawn to Terry's mock-up use fixed sizes of it in Medium, SemiBold and Bold (`F_B9M` and so on in
`ui_draw.h`).

```
make desktop        # this computer (SDL2 development files); the RG280V's keys (see the briefing)
make shots          # pictures of every screen at every text size, in shots/
make opk CROSS=... SDL_INCLUDE=... SDL_LIBDIR=...    # the RG280V, as for ../bench
```

For testing: `MD_TEST_SECONDS=n` quits after n seconds, `MD_SPEED_SECONDS=n` makes each part of the speed test n
seconds, `MD_SHOTS=dir` writes pictures of every screen and quits, `MD_FRAMES=dir` saves the first 600 frames
shown, `MD_FORCE_ABGR=1` draws in the RG280V's colour order on a PC too (SDL swaps it back, so the colours should
look the same). Under `qemu-mipsel` with SDL's dummy drivers it runs, but its timings mean nothing.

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
- Most of the cost is SDL, about 6 ms of the chip for each frame shown, even when the graphics chip does the
  stacking (Test 2 found it's sending the pictures, not presenting them). Our own drawing is cheap. So the fewer frames shown the better, and slides cost what
  their frames cost.
- The tearing test wasn't run.

### Test 2 (10 December)

The picture filled the screen (1 x 2). SDL had no OpenGL ES 2 renderer on the device, so it used OpenGL ES 1 again.
All at your song's busiest part, no sound gaps in any:

| Drawing | Frames a second | Drawing thread | Of which sending | Presenting |
|---|---|---|---|---|
| Software, on change | 12.6 | 17.0% | 9.2% | 0.6% |
| Graphics chip | 11.2 | 13.4% | 8.3% | 0.7% |
| Graphics chip, lower priority | 11.3 | 11.6% | 7.4% | 0.6% |

- Test 1 put the cost down to presenting each frame. Split up, it's almost all **sending pictures** to the graphics
  chip; presenting is under 1%. Looking at SDL's code: its OpenGL ES 1 renderer only takes blue-green-red pixels,
  so it was swapping each of ours first. Test 3 measures what that costs.
- Lower priority for drawing changed nothing measurable, so it's kept (the sound goes first).
- Afterwards: on Pads with pads playing, 12-14 frames a second and 14-18% of the chip (each pad's progress bar
  redraws the screen every step); on Catches, 4-5 frames a second and about 4%.

### Test 3 (10 December)

All at your song's busiest part, no sound gaps in any:

| Sending | Frames a second | Drawing thread | Of which sending | Rows sent a frame |
|---|---|---|---|---|
| As test 2 (SDL swaps each pixel) | 15.0 | 15.2% | 8.9% | 128 |
| In the chip's colour order | 15.9 | 11.2% | 4.4% | 124 |
| Changed rows only | 18.1 | 9.6% | 2.5% | 27 |

- Drawing in the chip's order halved the sending; sending only changed rows halved it again. All three together
  cost about 60% of what Test 2 did, with more frames a second.
- Afterwards, with pads playing on Pads: about 8% of the chip, 4-19 rows a frame. Our own drawing (3.5%) is now
  the largest part, because the whole Pads screen is redrawn each step for the progress bars; drawing only the
  tiles that change would cut it, if it's ever needed. On Catches: 1.5%.
- The app started at niceness -5 (higher priority than normal; the launcher seems to start apps that way), then
  went to 10 after the test.
- Decided: **changed rows only, in the chip's colour order**, is how the handheld interface draws.

Terry's choice of text: **smooth, large** (DejaVu Sans, 22/18/15 px for titles, body and hints).
