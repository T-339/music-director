# Music Director handheld: engine test (md-core on the RG280V).
#
#   make desktop    build for this computer (needs SDL2 development files)
#   make rg280v     cross-compile for the RG280V (needs the OpenDingux toolchain; see ../phase0/Makefile)
#   make opk        package the RG280V build as md-bench.opk
#   make clean
#
# The same CROSS, SDL_INCLUDE and SDL_LIBDIR settings as ../phase0/Makefile.

SRC     = md_bench.c ../core/md_engine.c ../core/md_fx.c ../core/md_inst.c ../core/md_song.c ../core/md_band.c ../core/md_gm.c ../core/md_json.c
HDR     = ../core/md_core.h ../core/md_internal.h ../core/md_song.h ../core/md_json.h ../phase0/font5x7.h
CFLAGS  = -std=c99 -O2 -Wall -Wextra -Wno-format-nonliteral -I../core

CROSS      ?= mipsel-gcw0-linux-uclibc-
SDL_INCLUDE ?=
SDL_LIBDIR  ?=

ifneq ($(SDL_INCLUDE),)
RG_SDL_CFLAGS = -I$(SDL_INCLUDE) -D_REENTRANT
else
RG_SDL_CFLAGS = -I$(shell $(CROSS)gcc -print-sysroot)/usr/include/SDL2 -D_REENTRANT
endif
ifneq ($(SDL_LIBDIR),)
RG_SDL_LIBS = -L$(SDL_LIBDIR) -Wl,-rpath-link,$(SDL_LIBDIR) -lSDL2
else
RG_SDL_LIBS = -lSDL2
endif

.PHONY: desktop rg280v opk clean

desktop: md-bench-desktop

md-bench-desktop: $(SRC) $(HDR)
	$(CC) $(CFLAGS) $(shell sdl2-config --cflags) -o $@ $(SRC) $(shell sdl2-config --libs) -lpthread -lrt -lm

rg280v: md-bench

# md-bench.full keeps the symbols, to match the device's profile (md-bench-profile.txt) to the engine's functions
md-bench: $(SRC) $(HDR)
	$(CROSS)gcc $(CFLAGS) -g -march=mips32r2 -DMD_HANDHELD $(RG_SDL_CFLAGS) -o md-bench.full $(SRC) $(RG_SDL_LIBS) -lpthread -lrt -lm
	$(CROSS)strip -o $@ md-bench.full

opk: md-bench.opk

md-bench.opk: md-bench opk/default.gcw0.desktop opk/icon.png
	rm -rf build-opk && mkdir build-opk
	cp md-bench opk/default.gcw0.desktop opk/icon.png build-opk/
	rm -f $@
	mksquashfs build-opk $@ -all-root -noappend -no-exports -no-xattrs -comp gzip
	rm -rf build-opk

clean:
	rm -rf md-bench md-bench-desktop md-bench.opk build-opk
