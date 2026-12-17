# Music Director handheld: MD Build 1, the app (your song on the RG280V).
#
#   make desktop    build for this computer (needs SDL2 development files)
#   make rg280v     cross-compile for the RG280V (needs the OpenDingux toolchain; see ../phase0/Makefile)
#   make opk        package the RG280V build as md-app.opk
#   make shots      pictures of every screen at every text size, in shots/ (PPM files; BACKUP=file.json for the song)
#   make clean
#
# The fonts are made at build time by ../tools/make_fonts.py (needs Python 3 with Pillow): the pixel font and
# Barlow Semi Condensed (the smooth font, and the restyled screens' own sizes) from ../fonts, and the symbols
# (arrows, stars) from SYMBOL_TTF (DejaVu Sans Bold, which most Linux systems have).
# The same CROSS, SDL_INCLUDE and SDL_LIBDIR settings as ../phase0/Makefile.

SRC     = main.c screens.c effects.c media.c media_dec.c ../screentest/ui_draw.c gen/ui_fonts.c ../core/md_engine.c ../core/md_fx.c ../core/md_inst.c ../core/md_song.c ../core/md_band.c ../core/md_gm.c ../core/md_json.c
HDR     = app.h screens.h effects.h media.h media_dec.h ../screentest/ui_draw.h ../core/md_core.h ../core/md_internal.h ../core/md_song.h ../core/md_band.h ../core/md_json.h
CFLAGS  = -std=c99 -O2 -Wall -Wextra -Wno-format-nonliteral -I. -I../screentest -I../core

PIXEL_TTF  ?= ../fonts/PixelifySans.ttf
SMOOTH_TTF ?= ../fonts/BarlowSemiCondensed-Medium.ttf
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

.PHONY: desktop rg280v opk shots clean full-pack levels

desktop: md-app-desktop

gen/ui_fonts.c: ../tools/make_fonts.py $(PIXEL_TTF) $(SMOOTH_TTF)
	mkdir -p gen
	$(PYTHON) ../tools/make_fonts.py $@ $(PIXEL_TTF) $(SMOOTH_TTF) $(SYMBOL_TTF) ../fonts

md-app-desktop: $(SRC) $(HDR)
	$(CC) $(CFLAGS) $(shell sdl2-config --cflags) -o $@ $(SRC) $(shell sdl2-config --libs) -lpthread -lrt -lm

rg280v: md-app

md-app: $(SRC) $(HDR)
	$(CROSS)gcc $(CFLAGS) -g -march=mips32r2 -DMD_HANDHELD $(RG_SDL_CFLAGS) -o md-app.full $(SRC) $(RG_SDL_LIBS) -lpthread -lrt -lm
	$(CROSS)strip -o $@ md-app.full

opk: md-app.opk

# the sampled instruments go next to the program (main.c's open_gm finds them there): md-full.pack, the phone's
# GeneralUser GS set (md-gm.pack) with Lite's five new recordings (piano, marimba, finger bass, strings, brass) and
# every sound levelled to -20 LUFS by sounds/levels.json (tools/make_lite_pack.py full). The tests keep md-gm.pack.
GMPACK = ../build/md-gm.pack
LITEPACK = ../lite/sounds/md-lite.pack
FULLPACK = ../build/md-full.pack
$(GMPACK):
	$(MAKE) -C .. build/md-gm.pack
$(FULLPACK): $(GMPACK) $(LITEPACK) sounds/levels.json ../tools/make_lite_pack.py
	python3 ../tools/make_lite_pack.py full $(GMPACK) $(LITEPACK) sounds/levels.json $@
full-pack: $(FULLPACK)

# measure every sound again and write sounds/levels.json (then make full-pack again; repeat until each is within 0.5)
levels: $(FULLPACK)
	$(MAKE) -C .. build/md_render
	python3 ../tools/make_lite_pack.py levels-all $(FULLPACK) ../build/md_render sounds/levels.json

md-app.opk: md-app opk/default.gcw0.desktop opk/icon.png $(FULLPACK)
	rm -rf build-opk && mkdir build-opk
	cp md-app opk/default.gcw0.desktop opk/icon.png $(FULLPACK) build-opk/
	rm -f $@
	mksquashfs build-opk $@ -all-root -noappend -no-exports -no-xattrs -comp gzip
	rm -rf build-opk

BACKUP ?= ../build/song/demo-backup.json
shots: md-app-desktop
	rm -rf shots && mkdir -p shots/home
	cp $(BACKUP) shots/home/
	HOME=shots/home MD_SHOTS=shots ./md-app-desktop

clean:
	rm -rf md-app md-app.full md-app-desktop md-app.opk build-opk gen shots
