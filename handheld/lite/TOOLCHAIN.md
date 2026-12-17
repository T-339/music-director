# Toolchain for Music Director Lite (and the full handheld app)

One script does it, in about 30 seconds on a cloud container (Ubuntu 24.04), run as root:

```sh
handheld/lite/tools/setup_toolchain.sh          # installs to /opt/od
```

Lite's Makefile finds `/opt/od` by itself. For the full app (or another place) pass the whole prefix:

```sh
make -C handheld/app opk CROSS=/opt/od/gcw0-toolchain/usr/bin/mipsel-gcw0-linux-uclibc-
```

**Don't put the toolchain's `usr/bin` on PATH**: it holds its own `python3` (and autoconf, cmake...), and that
python3 has no Pillow, so the font step (`make_fonts.py`) fails with "No module named 'PIL'".

What it sets up:

- **The official OpenDingux toolchain**, the 2022-09-22 release for gcw0 (the RG280V's target): gcc 11.1, uClibc-ng
  1.0.38, with SDL 2.0.16 headers and libraries in its sysroot. Downloaded from the OpenDingux buildroot releases on
  GitHub (160 MB, checked against its SHA-256), unpacked and relocated with its own `relocate-sdk.sh`. The prefix is
  `mipsel-gcw0-linux-uclibc-`, which both Makefiles use by default.
- From Ubuntu: `qemu-user` (qemu-mipsel 8.2), `squashfs-tools` (mksquashfs, for OPKs), `libsdl2-dev` (desktop and
  ASan builds) and `fonts-dejavu-core` (the symbols `../tools/make_fonts.py` draws).

Two things worth knowing (both handled by the script):

1. **QEMU needs `-cpu XBurstR2`.** The toolchain's uClibc is built with Ingenic XBurst instructions (`lxw`), so a
   MIPS program dies at once with "Illegal instruction" under the generic `-cpu 24Kf` that older notes in
   `../BRIEFING.md` use (those ran against the firmware's own libraries). The run is
   `qemu-mipsel -cpu XBurstR2 -L $(mipsel-gcw0-linux-uclibc-gcc -print-sysroot) ./program`.
2. An empty uClibc library cache is written into the sysroot (`etc/ld.so.cache`), or every MIPS program prints
   "cache '/etc/ld.so.cache' is corrupt" under QEMU (it reads the PC's own cache otherwise).

No host was blocked on 17 December 2026: GitHub's release download and Ubuntu's packages both came through the
container's proxy. If the download is ever blocked, `../phase0/toolchain/README.md` builds the same compiler from
OpenDingux's Buildroot (about 25 minutes), with SDL 2.0.16 from its own repository.
