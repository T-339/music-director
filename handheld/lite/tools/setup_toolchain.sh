#!/bin/sh
# Sets up everything Music Director Lite (and the full handheld app) needs to build and test on a Linux PC or a cloud
# container (Ubuntu 24.04): the official OpenDingux toolchain for the RG280V (2022-09-22 release for gcw0: gcc 11.1,
# uClibc-ng 1.0.38, SDL 2.0.16), qemu-user (qemu-mipsel), mksquashfs, SDL2's development files and the symbol font.
# About 2 minutes. Run as root (or with sudo). See ../TOOLCHAIN.md.
#
#   handheld/lite/tools/setup_toolchain.sh [install dir, default /opt/od]
#
# Afterwards build with CROSS=<install dir>/gcw0-toolchain/usr/bin/mipsel-gcw0-linux-uclibc- (Lite's Makefile finds
# /opt/od by itself). Don't put that usr/bin on PATH: its own python3 (no Pillow) then breaks the font step.
set -e

DIR=${1:-/opt/od}
URL=https://github.com/OpenDingux/buildroot/releases/download/od-2022.09.22/opendingux-gcw0-toolchain.2022-09-22.tar.xz
SHA256=25eb241e7088d93656d2aa42f57ba288849aa57415e0067428e8260283209c26

# 1. The PC's tools: SDL2 for the desktop builds, qemu-mipsel, mksquashfs (OPKs), DejaVu (make_fonts.py's symbols)
if command -v apt-get >/dev/null 2>&1; then
    apt-get update -q >/dev/null
    apt-get install -y -q libsdl2-dev qemu-user squashfs-tools fonts-dejavu-core python3-pil python3-numpy >/dev/null
fi

# 2. The toolchain (160 MB), checked, unpacked and moved to where it now lives
mkdir -p "$DIR"
cd "$DIR"
if [ ! -x gcw0-toolchain/usr/bin/mipsel-gcw0-linux-uclibc-gcc ]; then
    [ -f toolchain.tar.xz ] || curl -fsSL -o toolchain.tar.xz "$URL"
    echo "$SHA256  toolchain.tar.xz" | sha256sum -c -
    tar xf toolchain.tar.xz
    rm -f toolchain.tar.xz
    (cd gcw0-toolchain && ./relocate-sdk.sh)
fi
SYSROOT=$("$DIR"/gcw0-toolchain/usr/bin/mipsel-gcw0-linux-uclibc-gcc -print-sysroot)

# 3. An empty uClibc library cache in the toolchain's system folder: without it the MIPS programs read the PC's own
#    /etc/ld.so.cache under qemu-mipsel and say "cache '/etc/ld.so.cache' is corrupt" (harmless, but noise)
printf 'ld.so-1.7.0\0\0\0\0\0' > "$SYSROOT/etc/ld.so.cache"

# 4. Check: a MIPS program runs under QEMU. The toolchain's uClibc uses Ingenic XBurst instructions (lxw), so QEMU
#    must be told the chip is an XBurst (-cpu XBurstR2); the generic 24Kf stops with "Illegal instruction".
T=$(mktemp -d)
printf '#include <stdio.h>\nint main(void){printf("toolchain ok: %%.1f\\n", 1.5);return 0;}\n' > "$T/hi.c"
"$DIR"/gcw0-toolchain/usr/bin/mipsel-gcw0-linux-uclibc-gcc -o "$T/hi" "$T/hi.c"
qemu-mipsel -cpu XBurstR2 -L "$SYSROOT" "$T/hi"
rm -rf "$T"
"$DIR"/gcw0-toolchain/usr/bin/mipsel-gcw0-linux-uclibc-gcc --version | head -1
grep -E 'define SDL_(MAJOR_VERSION|MINOR_VERSION|PATCHLEVEL)' "$SYSROOT/usr/include/SDL2/SDL_version.h" | awk '{v = v (v ? "." : "") $3} END {print "SDL " v " in the toolchain"}'
echo "Build with CROSS=$DIR/gcw0-toolchain/usr/bin/mipsel-gcw0-linux-uclibc- (not on PATH: it has its own python3)"
