# Music Director handheld, Phase 0 test program.
#
#   make desktop    build for this computer (needs SDL2 development files)
#   make rg280v     cross-compile for the RG280V (needs the OpenDingux toolchain)
#   make opk        package the RG280V build as md-phase0.opk
#   make clean
#
# For the RG280V, set CROSS to the toolchain's compiler prefix, for example
#   make rg280v CROSS=/opt/gcw0-toolchain/usr/bin/mipsel-gcw0-linux-uclibc-
# If the toolchain's sysroot has no SDL2 (a toolchain-only build), also set
#   SDL_INCLUDE=/path/to/SDL-2.0.16/include  SDL_LIBDIR=/path/to/firmware/usr/lib
# where SDL_LIBDIR holds libSDL2.so from the device's own firmware.

SRC     = md_phase0.c
HDR     = font5x7.h
CFLAGS  = -std=c99 -O2 -Wall -Wextra -Wno-format-nonliteral

CROSS      ?= mipsel-gcw0-linux-uclibc-
SDL_INCLUDE ?=
SDL_LIBDIR  ?=

ifneq ($(SDL_INCLUDE),)
RG_SDL_CFLAGS = -I$(SDL_INCLUDE) -D_REENTRANT
else
RG_SDL_CFLAGS = $(shell $(CROSS)gcc -print-sysroot)/usr/include/SDL2
RG_SDL_CFLAGS := -I$(RG_SDL_CFLAGS) -D_REENTRANT
endif
ifneq ($(SDL_LIBDIR),)
RG_SDL_LIBS = -L$(SDL_LIBDIR) -Wl,-rpath-link,$(SDL_LIBDIR) -lSDL2
else
RG_SDL_LIBS = -lSDL2
endif

.PHONY: desktop rg280v opk clean

desktop: md-phase0-desktop

md-phase0-desktop: $(SRC) $(HDR)
	$(CC) $(CFLAGS) $(shell sdl2-config --cflags) -o $@ $(SRC) $(shell sdl2-config --libs) -lm

rg280v: md-phase0

md-phase0: $(SRC) $(HDR)
	$(CROSS)gcc $(CFLAGS) -march=mips32r2 -DMD_HANDHELD $(RG_SDL_CFLAGS) -o $@ $(SRC) $(RG_SDL_LIBS) -lm
	$(CROSS)strip $@

opk: md-phase0.opk

md-phase0.opk: md-phase0 opk/default.gcw0.desktop opk/icon.png
	rm -rf build-opk && mkdir build-opk
	cp md-phase0 opk/default.gcw0.desktop opk/icon.png build-opk/
	rm -f $@
	mksquashfs build-opk $@ -all-root -noappend -no-exports -no-xattrs -comp gzip
	rm -rf build-opk

clean:
	rm -rf md-phase0 md-phase0-desktop md-phase0.opk build-opk
