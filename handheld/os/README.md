# The Music Director system (Phase 5)

The handheld's own system, with the Music Director built in: switch it on and it goes straight into the Music
Director, with no menu first. It is Terry's OpenDingux system with a few changes, not a new system written from
scratch, so everything that works today (the USB link to the PC, the second card, sound, the menu) still works.

**Use it only on a SPARE card.** Never put it on the card with the firmware Terry uses every day. The firmware files
(`rootfs.squashfs`, `uzImage.bin`, `modules.squashfs`, `update_r.bin`) are not in this repository, because it's
public: the build script takes the system from a card you already have.

## What changes

| Where | What |
|---|---|
| `/usr/share/music-director/` | `md-app` (the Music Director), `md-gm.pack` (the phone's sampled instruments, from Build 5.1), `md-keyheld`, `md-start`, `md-stop`, `VERSION` |
| `/usr/sbin/frontend_start` | runs `md-start` just before the usual menu |
| `/etc/inittab` | `md-stop` first at power-off, so the Music Director saves before anything is unmounted |
| `/etc/init.d` | Bluetooth and Avahi (network names) moved to `/etc/init.d/off`, for a quicker start |
| `/usr/share/opendingux/loading.png` | the Music Director's start-up picture (the old one kept as `loading-od.png`) |

Nothing else changes. Owners, permissions and setuid bits are kept (the build runs as root for that).

## Using it

- **Switching on:** the start-up picture, then the Music Director.
- **Safe mode:** hold **Select** while switching on, until the menu shows. You get the usual menu (SimpleMenu or
  gmenu2x) with the USB link, network and SSH, and the other apps. The Music Director isn't started.
- **Quit** in the Music Director (Select opens its menu, then Quit): the usual menu. Leaving the menu starts the
  Music Director again.
- **Switching off:** the Music Director is asked to save and end first, then the system shuts down as usual.
- **Logs**, in the home folder (`/media/data/local/home`, "Home" over the USB link): `md-start.log` (each start,
  safe mode, each end) and `md-app.log` (the Music Director's own log).

## Putting it on a spare card

1. Make a spare card that starts the handheld: a copy of Terry's current card (on a PC, a whole-card copy with
   Win32 Disk Imager or balenaEtcher, from a backup image), or OpenDingux on a fresh card. Check it starts.
2. Put the spare card in the PC. On its first partition (the small one with `rootfs.squashfs` on it), copy
   `update_r.bin` and `update_r.bin.sha1` next to `rootfs.squashfs`. Check that `update_r.bin` is the full size
   (84,570,112 bytes for Build 5.1, 11 December). The start-up program doesn't check it. A card that already has
   the Music Director system is updated the same way.
3. Eject the card, put it in the handheld's system slot, and switch on. The start-up program renames `update_r.bin`
   to `rootfs.squashfs` and keeps the old system as `rootfs.squashfs.bak`. That card now starts the Music Director.

**Going back:** on the PC, delete `rootfs.squashfs` on that card's first partition and rename `rootfs.squashfs.bak`
to `rootfs.squashfs` (and the same for its `.sha1`). Or just put the everyday card back in.

## Building it

```sh
make -C ../app opk CROSS=... SDL_INCLUDE=... SDL_LIBDIR=...    # makes ../app/md-app for the handheld
mipsel-gcw0-linux-uclibc-gcc -O2 -o md-keyheld md_keyheld.c
sudo sh build_card_system.sh --rootfs path/to/rootfs.squashfs --app ../app/md-app --keyheld md-keyheld --out out
# (--gm path/to/md-gm.pack: the sampled instruments; ../build/md-gm.pack, made by make in handheld/, if not given)
```

This needs `unsquashfs` and `mksquashfs` 4.x with zstd, and Python 3 with Pillow for the start-up picture (it's
skipped without them). The output is `out/update_r.bin`, `out/update_r.bin.sha1` and `out/VERSION.txt`.

| File | What it does |
|---|---|
| `build_card_system.sh` | unpacks the system, adds the Music Director, packs it again in the same format |
| `md_keyheld.c` | `md-keyheld select`: is that button held now? (0 yes, 1 no, 2 no buttons could be read) |
| `files/md-start` | runs at start: safe mode if Select is held, otherwise the Music Director |
| `files/md-stop` | runs first at power-off: asks the Music Director to save and end, waits up to 8 seconds |
| `make_splash.py` | draws the start-up picture (640 x 480) |

## Checked

- The changed system unpacked and compared with the original: only the changes above, with owners, permissions
  and setuid bits the same.
- `md-start` and `md-stop` run with the handheld's own shell (busybox, under MIPS emulation): normal start, Select
  held, no buttons readable (starts the Music Director), and stopping a running app.
- The Music Director saves its backup when sent the stop signal (as at power-off).
- Not yet checked on the handheld itself: the time from switching on to sound, and the USB link while the Music
  Director is running (it's set up by the system when the cable goes in, so it should work as today).

## Licences

The system is OpenDingux (GPL and other free licences). Its source is at github.com/OpenDingux. The changes here
are the scripts and the program in this folder.
