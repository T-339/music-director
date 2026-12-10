---
title: Handheld Phase 2: screen test 2 (full screen, the L1 screen picker, drawing at lower priority)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-10
status: ready
files: handheld/screentest/*, handheld/mockup/index.html, handheld/BRIEFING.md
idea-board:
---

## What changed
"MD Screen Test 2" for the RG280V. The picture now fills the whole screen (Test 1 used only the middle half).
Getting around is Terry's screen picker: hold L1, hold a D-pad direction to choose one of eight screens, let go of
L1 to go there. Settings and Media are added as screens so the picker is complete. The speed test now compares
drawing on change, the graphics chip, and the graphics chip at a lower priority than the sound.

## Why
Terry's Test 1 photos showed the half-screen picture, and he sketched the hold-L1 picker as the way to move between
screens. Test 1's log showed that drawing every frame breaks up the sound, so Test 2 looks at the cheaper ways.

## How to try it
See `handheld/screentest/README.md`: copy `md-screens.opk` into **Apps** (Test 1 can be deleted), start
**MD Screen Test 2**, leave it alone for the first minute, then hold L1 and try the picker. Send `md-screens.log`
back, with the text size you liked.

## Technical notes (for people and AIs)
- Full screen: `SDL_RenderSetScale(output w / 320, output h / 240)` with no logical size (1 x 2 on the device's
  320 x 480 panel). `SDL_RenderSetLogicalSize` letterboxes, which kept the 4:3 shape in the middle half. The briefing's
  screen line is corrected.
- The picker: only presses choose a direction (a diagonal is both halves held), so letting go of the D-pad doesn't
  change the choice. A tap of L1 under 0.3 s with nothing chosen goes back to the previous screen. Slides come from
  the target's side in the picker, diagonals included; the top bar is drawn last so screens pass under it.
- The speed test measures SDL's share in parts: sending pictures, stacking and presenting. It asks for OpenGL ES 2
  first. Part 3 raises the drawing thread's niceness to 10 (it can't be lowered again, so the app stays there).
- `ui_draw.c`: blending onto a see-through layer now keeps it see-through. Before, the picker's dimming turned the
  graphics chip's top layer solid black.

## Checked
- [x] Builds for the PC and the RG280V with no warnings; all three speed-test parts run under `qemu-mipsel`
- [x] Every screen, the picker, Settings and Media drawn to pictures and looked at (`make shots`)
- [x] Under a virtual X display with OpenGL ES 2: the picker over the dimmed screen, and slides across, up and down
      and diagonally, saved frame by frame and looked at
- [x] On the device (Terry): full screen and the picker work, no sound gaps; results in the README. Followed by Test 3 (`2026-12-10-terry-handheld-screen-test-3.md`)

## Open questions
Which text size and typeface. What Settings and Media should really hold. Whether R1 gets a job.
