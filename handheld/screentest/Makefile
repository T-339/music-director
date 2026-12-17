# Music Director handheld: screen test (the Phase 2 screens on the RG280V).
#
#   make desktop    build for this computer (needs SDL2 development files)
#   make rg280v     cross-compile for the RG280V (needs the OpenDingux toolchain; see ../phase0/Makefile)
#   make opk        package the RG280V build as md-screens.opk
#   make shots      pictures of every screen at every text size, in shots/ (PPM files)
#   make clean
#
# The fonts are made at build time by ../tools/make_fonts.py (needs Python 3 with Pillow): the pixel font from
# ../fonts, the smooth one from SMOOTH_TTF, the symbols from SYMBOL_TTF (DejaVu Sans Bold) and the fixed sizes of
# the app's restyled screens from ../fonts (all of them, as they share ui_draw.h).
# The same CROSS, SDL_INCLUDE and SDL_LIBDIR settings as ../phase0/Makefile.

SRC     = md_screens.c screens.c ui_draw.c gen/ui_fonts.c ../core/md_engine.c ../core/md_fx.c ../core/md_inst.c ../core/md_song.c ../core/md_band.c ../core/md_gm.c ../core/md_json.c
HDR     = screens.h ui_draw.h ../core/md_core.h ../core/md_internal.h ../core/md_song.h ../core/md_json.h
CFLAGS  = -std=c99 -O2 -Wall -Wextra -Wno-format-nonliteral -I. -I../core

PIXEL_TTF  ?= ../fonts/PixelifySans.ttf
SMOOTH_TTF ?= /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
SYMBOL_TTF ?= /usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf
PYTHON     ?= python3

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

.PHONY: desktop rg280v opk shots clean

desktop: md-screens-desktop

gen/ui_fonts.c: ../tools/make_fonts.py $(PIXEL_TTF)
	mkdir -p gen
	$(PYTHON) ../tools/make_fonts.py $@ $(PIXEL_TTF) $(SMOOTH_TTF) $(SYMBOL_TTF) ../fonts

md-screens-desktop: $(SRC) $(HDR)
	$(CC) $(CFLAGS) $(shell sdl2-config --cflags) -o $@ $(SRC) $(shell sdl2-config --libs) -lpthread -lrt -lm

rg280v: md-screens

md-screens: $(SRC) $(HDR)
	$(CROSS)gcc $(CFLAGS) -g -march=mips32r2 -DMD_HANDHELD $(RG_SDL_CFLAGS) -o md-screens.full $(SRC) $(RG_SDL_LIBS) -lpthread -lrt -lm
	$(CROSS)strip -o $@ md-screens.full

opk: md-screens.opk

md-screens.opk: md-screens opk/default.gcw0.desktop opk/icon.png
	rm -rf build-opk && mkdir build-opk
	cp md-screens opk/default.gcw0.desktop opk/icon.png build-opk/
	rm -f $@
	mksquashfs build-opk $@ -all-root -noappend -no-exports -no-xattrs -comp gzip
	rm -rf build-opk

shots: md-screens-desktop
	mkdir -p shots
	MD_SHOTS=shots ./md-screens-desktop

clean:
	rm -rf md-screens md-screens.full md-screens-desktop md-screens.opk build-opk gen shots
