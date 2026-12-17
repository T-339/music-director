# Music Director Lite: its own app beside the full one (../app), on md-core (../core, used unchanged).
#
#   make desktop     build for this computer (needs SDL2 development files): ./md-lite-desktop
#   make asan        the same with the memory checker (ASan and UBSan): ./md-lite-asan
#   make rg280v      cross-compile for the RG280V (the OpenDingux toolchain: see TOOLCHAIN.md)
#   make opk         package the RG280V build as opk/md-lite.opk
#   make test        the scripted run on the ASan build (pictures and sound in shots/pc), checked
#   make test-qemu   the same run on the RG280V build under qemu-mipsel (shots/mips), its pictures checked against the PC's
#   make clean
#
# The fonts are made at build time by ../tools/make_fonts.py (Python 3 with Pillow), as for the full app.
# CROSS is the toolchain's prefix, with its whole path: /opt/od (tools/setup_toolchain.sh) is used if it's there. Don't
# put the toolchain's usr/bin on PATH: it has its own python3 (without Pillow), which breaks the fonts.

CORE    = ../core/md_engine.c ../core/md_inst.c ../core/md_song.c ../core/md_band.c ../core/md_gm.c ../core/md_json.c
CORE_H  = ../core/md_core.h ../core/md_internal.h ../core/md_song.h ../core/md_band.h ../core/md_json.h
SRC     = main.c screens.c ../screentest/ui_draw.c gen/ui_fonts.c $(CORE)
HDR     = lite.h ../screentest/ui_draw.h $(CORE_H)
CFLAGS  = -std=c99 -O2 -Wall -Wextra -Wno-format-nonliteral -I. -I../screentest -I../core
LIBS    = -lpthread -lrt -lm

PIXEL_TTF  ?= ../fonts/PixelifySans.ttf
SMOOTH_TTF ?= ../fonts/BarlowSemiCondensed-Medium.ttf
SYMBOL_TTF ?= /usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf
PYTHON     ?= python3

OD_CROSS = /opt/od/gcw0-toolchain/usr/bin/mipsel-gcw0-linux-uclibc-
CROSS   ?= $(if $(wildcard $(OD_CROSS)gcc),$(OD_CROSS),mipsel-gcw0-linux-uclibc-)
SYSROOT  = $(shell $(CROSS)gcc -print-sysroot)
QEMU    ?= qemu-mipsel -cpu XBurstR2 -L $(SYSROOT)

# The scripted run: open, R2, R2, L2, Select (Help), then Quit (Down to it, A)
SCRIPT  ?= wait:1.5,R2,wait:0.5,R2,wait:0.5,L2,wait:0.5,Select,wait:0.5,Down,wait:0.5,A
RUN_ENV  = SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=disk MD_PRESS=$(SCRIPT) MD_TEST_SECONDS=60

.PHONY: desktop asan rg280v opk test test-qemu clean

desktop: md-lite-desktop
asan: md-lite-asan
rg280v: md-lite
opk: opk/md-lite.opk

gen/ui_fonts.c: ../tools/make_fonts.py $(PIXEL_TTF) $(SMOOTH_TTF)
	mkdir -p gen
	$(PYTHON) ../tools/make_fonts.py $@ $(PIXEL_TTF) $(SMOOTH_TTF) $(SYMBOL_TTF) ../fonts

md-lite-desktop: $(SRC) $(HDR)
	$(CC) $(CFLAGS) $(shell sdl2-config --cflags) -o $@ $(SRC) $(shell sdl2-config --libs) $(LIBS)

md-lite-asan: $(SRC) $(HDR)
	$(CC) $(CFLAGS) -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined $(shell sdl2-config --cflags) -o $@ $(SRC) $(shell sdl2-config --libs) $(LIBS)

md-lite: $(SRC) $(HDR)
	$(CROSS)gcc $(CFLAGS) -g -march=mips32r2 -DMD_HANDHELD -I$(SYSROOT)/usr/include/SDL2 -D_REENTRANT -o md-lite.full $(SRC) -lSDL2 $(LIBS)
	$(CROSS)strip -o $@ md-lite.full

opk/md-lite.opk: md-lite opk/default.gcw0.desktop opk/icon.png
	rm -rf build-opk && mkdir build-opk
	cp md-lite opk/default.gcw0.desktop opk/icon.png build-opk/
	rm -f $@
	mksquashfs build-opk $@ -all-root -noappend -no-exports -no-xattrs -comp gzip
	rm -rf build-opk

test: md-lite-asan
	rm -rf shots/pc && mkdir -p shots/pc/home
	HOME=shots/pc/home SDL_DISKAUDIOFILE=shots/pc/sound.raw MD_FRAMES=shots/pc $(RUN_ENV) ./md-lite-asan
	$(PYTHON) tools/check_run.py shots/pc

test-qemu: md-lite
	rm -rf shots/mips && mkdir -p shots/mips/home
	HOME=shots/mips/home SDL_DISKAUDIOFILE=shots/mips/sound.raw MD_FRAMES=shots/mips $(RUN_ENV) $(QEMU) ./md-lite.full
	$(PYTHON) tools/check_run.py shots/mips shots/pc

clean:
	rm -rf md-lite md-lite.full md-lite-desktop md-lite-asan build-opk gen shots
