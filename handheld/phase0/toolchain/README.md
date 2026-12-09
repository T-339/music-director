# Building the RG280V toolchain

The RG280V's firmware (OpenDingux beta, built from OpenDingux Buildroot commit `26145a93f2`) uses the uClibc-ng C
library, so programs for it need a matching cross-compiler. If the official OpenDingux toolchain download works for
you, use that. Otherwise build one with this Buildroot config (toolchain only: no system image), about 25 minutes on
4 cores:

```sh
git clone https://github.com/OpenDingux/buildroot
cd buildroot
git checkout 26145a93f2e17d0df86ae20b7af455ea155e169c
cp /path/to/md_gcw0_toolchain_defconfig configs/
make O=$PWD/../od-out md_gcw0_toolchain_defconfig
make O=$PWD/../od-out toolchain
```

The compiler is then `../od-out/host/bin/mipsel-gcw0-linux-uclibc-gcc`. Pass
`CROSS=../od-out/host/bin/mipsel-gcw0-linux-uclibc-` to the Phase 0 `Makefile`.

What matters in the config (all copied from OpenDingux's own `od_gcw0_defconfig`):

- MIPS32r2, little-endian, **hard float** (`# BR2_MIPS_SOFT_FLOAT is not set`). Buildroot's default is soft float,
  which can't be mixed with the firmware's libraries.
- uClibc-ng with OpenDingux's `board/opendingux/gcw0/uclibc.config`, gcc 11, binutils 2.37, `--with-mips-plt`.
- `BR2_BACKUP_SITE` points at `https://sources.buildroot.net`, the one place every source archive can be fetched from.

The toolchain has no SDL2 of its own: build against the SDL 2.0.16 headers (from the SDL repository, tag
`release-2.0.16`) and link against `libSDL2` copied from the device's own firmware.
