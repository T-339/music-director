# Music Director Lite: its own app beside the full one (../app), on md-core (../core, used unchanged).
#
#   make desktop     build for this computer (needs SDL2 development files): ./md-lite-desktop
#   make asan        the same with the memory checker (ASan and UBSan): ./md-lite-asan
#   make rg280v      cross-compile for the RG280V (the OpenDingux toolchain: see TOOLCHAIN.md)
#   make opk         package the RG280V build and the sound set (sounds/md-lite.pack) as opk/md-lite.opk
#   make test        the scripted run on the ASan build (pictures and sound in shots/pc), checked
#   make test-qemu   the same run on the RG280V build under qemu-mipsel (shots/mips), its pictures checked against the PC's
#   make pictures    make test, then its pictures of Band, Chords and Help into pictures/ (m1-*, m-ms-*)
#   make clean
#
# The fonts are made at build time by ../tools/make_fonts.py (Python 3 with Pillow), as for the full app.
# CROSS is the toolchain's prefix, with its whole path: /opt/od (tools/setup_toolchain.sh) is used if it's there. Don't
# put the toolchain's usr/bin on PATH: it has its own python3 (without Pillow), which breaks the fonts.

CORE    = ../core/md_engine.c ../core/md_inst.c ../core/md_song.c ../core/md_band.c ../core/md_gm.c ../core/md_json.c
CORE_H  = ../core/md_core.h ../core/md_internal.h ../core/md_song.h ../core/md_band.h ../core/md_json.h
SRC     = main.c screens.c ../screentest/ui_draw.c gen/ui_fonts.c ../tools/gm_decode.c $(CORE)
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

# The scripted run (tools/check_run.py says which picture is which): Band: energy up, down to Bass, its level down,
# Bass alone, Bass left out, Bass back in, A (Bass's next sound: Finger bass); L2 to Chords: Y (i), Right held + A (III with its 7th), R1 held (the upper chords); R2 back
# to Band; Select (Help): Motion to calm; Quit. A name presses and lets go 0.6 s later; +name holds, -name lets go.
SCRIPT  ?= wait:2,Right,wait:0.8,Down,wait:0.4,Down,wait:0.4,Down,wait:0.4,Down,wait:0.4,Down,wait:0.4,Down,wait:0.8,\
           Left,wait:1,Y,wait:2.5,X,wait:2.5,X,wait:1.5,A,wait:2,L2,wait:1,Y,wait:1.2,+Right,wait:0.5,A,wait:1.2,-Right,wait:0.6,+R1,wait:0.5,\
           -R1,wait:0.6,R2,wait:2.5,Select,wait:0.6,Down,wait:0.4,A,wait:0.6,Down,wait:0.4,A
RUN_ENV  = SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=disk MD_STILL=1 MD_SOUND_CHECK=1 MD_PRESS=$(subst $(space),,$(SCRIPT)) MD_TEST_SECONDS=60
space   := $(empty) $(empty)

.PHONY: desktop asan rg280v opk test test-qemu pictures clean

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

opk/md-lite.opk: md-lite opk/default.gcw0.desktop opk/icon.png sounds/md-lite.pack
	rm -rf build-opk && mkdir build-opk
	cp md-lite opk/default.gcw0.desktop opk/icon.png sounds/md-lite.pack build-opk/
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

pictures: test       # the scripted run's pictures that go in pictures/ (m1-*.png, m-ms-*.png, stretched 1 x 2 as on the panel)
	$(PYTHON) tools/check_run.py shots/pc --pictures pictures

clean:
	rm -rf md-lite md-lite.full md-lite-desktop md-lite-asan build-opk gen shots
