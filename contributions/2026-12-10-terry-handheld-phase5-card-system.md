---
title: Handheld Phase 5 - the Music Director system for a spare card
who: T-339
ai: Claude Code
date: 2026-12-10
status: trying it
files: handheld/os/build_card_system.sh, handheld/os/md_keyheld.c, handheld/os/files/md-start, handheld/os/files/md-stop, handheld/os/make_splash.py, handheld/os/README.md, handheld/BRIEFING.md
idea-board:
---

## What changed
A way to make the handheld's own system with the Music Director built in, for a spare card: switch on and it goes
straight into the Music Director. Hold Select while switching on for the usual menu.

## Why
Phase 5 of the handheld plan: the handheld as a dedicated instrument, with a quicker start and safe saving at
power-off.

## How to try it
1. On a spare card that already starts the handheld, copy `update_r.bin` and `update_r.bin.sha1` next to
   `rootfs.squashfs` on its first partition. Never on the everyday card.
2. Switch on: it installs itself, then starts the Music Director. Hold Select at start for the menu.
3. To go back, rename `rootfs.squashfs.bak` to `rootfs.squashfs` on that card.

## Technical notes (for people and AIs)
- `build_card_system.sh` unpacks Terry's `rootfs.squashfs` (it isn't in the repo: it's firmware), adds
  `/usr/share/music-director/`, hooks `md-start` into `frontend_start` before `~/.autostart`, puts `md-stop` first
  among inittab's power-off steps, moves Bluetooth and Avahi out of the start, swaps the start-up picture, and packs
  it again (squashfs, zstd, 128 KB blocks). OpenDingux's mininit installs `update_r.bin` by renaming; it doesn't
  check the `.sha1`.
- `md-keyheld` reads which buttons are held with the `EVIOCGKEY` request on each input device.

## Checked
- [x] The new system compared with the old one: only the intended changes; owners, permissions and setuid kept
- [x] `md-start` and `md-stop` run with the handheld's own busybox shell under MIPS emulation (start, Select held,
      no buttons readable, stopping a running app)
- [x] The app saves when sent the stop signal
- [ ] On the handheld: time to sound, the USB link while the Music Director runs

## Open questions
Is Select the right safe-mode button? The bootloader may use a button of its own for the backup system.
