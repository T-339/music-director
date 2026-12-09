---
title: Handheld briefing: media player, USB link, two cards, screen planning
who: Terry (T-339)
ai: Claude Code
date: 2026-12-09
status: ready
files: handheld/BRIEFING.md
idea-board:
---

## What changed
The handheld briefing now includes four things Terry asked for: a media player (music and video), a USB cable link to
the PC instead of swapping SD cards, a plan that uses both SD card slots (system and storage), and a planning session
for the screens and buttons before any UI is built. It also records what Terry's RG280V really has, read from copies
of the files on its SD card: the hardware, the buttons, the firmware's libraries and the USB file link, which
already works.

## Why
So the next sessions build the handheld with these in mind from the start, especially the storage layout and the
media player's low cost to the band.

## How to try it
Read `handheld/BRIEFING.md`, section 10 and phases 0, 2, 4 and 5.

## Technical notes (for people and AIs)
Documentation only, no code. The phases are renumbered: the media player is now Phase 4, the bespoke system Phase 5
and the extras Phase 6. Phase 0 now also looks at the stock firmware (without storing it in this public repo), the
second card and USB device mode.

## Checked
- [x] No code changed, so no console or smoke checks needed
- [x] HANDOVER.md unchanged (the web app works the same)
- [x] Hardware facts read from the device tree in Terry's own kernel; firmware facts from his rootfs and modules images
  (not added to the repo)

## Open questions
- Screen: is the panel 320 x 480 (tall pixels) or 320 x 240? To check on the device in Phase 0.
