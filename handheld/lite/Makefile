# Music Director Lite: its own app beside the full one (../app), on md-core (../core, used unchanged).
#
#   make desktop     build for this computer (needs SDL2 development files): ./md-lite-desktop
#   make asan        the same with the memory checker (ASan and UBSan): ./md-lite-asan
#   make rg280v      cross-compile for the RG280V (the OpenDingux toolchain: see TOOLCHAIN.md)
#   make opk         package the RG280V build and the sound set (sounds/md-lite.pack) as opk/md-lite.opk
#   make test        the scripted run on the ASan build (pictures and sound in shots/pc), checked; its saved song
#                    opened as the full app opens it (load-check: md_song_load)
#   make test-qemu   the same run on the RG280V build under qemu-mipsel (shots/mips), its pictures checked against the PC's
#   make pictures    make test, then its pictures into pictures/ (m1-*, m-ms-*, m2-*, m3-*), each with a -view copy
#   make clean
#
# The fonts are made at build time by ../tools/make_fonts.py (Python 3 with Pillow), as for the full app.
# CROSS is the toolchain's prefix, with its whole path: /opt/od (tools/setup_toolchain.sh) is used if it's there. Don't
# put the toolchain's usr/bin on PATH: it has its own python3 (without Pillow), which breaks the fonts.

CORE    = ../core/md_engine.c ../core/md_fx.c ../core/md_inst.c ../core/md_song.c ../core/md_band.c ../core/md_gm.c ../core/md_json.c
CORE_H  = ../core/md_core.h ../core/md_internal.h ../core/md_song.h ../core/md_band.h ../core/md_json.h
SRC     = main.c screens.c compose.c pads.c song.c tips.c effects.c ../screentest/ui_draw.c gen/ui_fonts.c ../tools/gm_decode.c $(CORE)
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
# Bass alone, Bass left out, Bass back in, A (Bass's next sound: Finger bass); L1 held + Left to Chords (the screens around the middle): Y (i), Right held + A (III with
# its 7th), R1 held (the upper chords); Start (a take), Y, X, Start (stop), Start (kept: it flies into Compose); L1 tapped (back to
# Band), R1 (the band's last 4 bars, caught); R2 to Compose: Down to Drums, Bass, Y (Bass alone), Y (all), Down to Pad, X (Pad
# left out), Up, A (Bass's notes), Right twice, B (a note), R1 held + X (undo), R1 held + B (back to the parts), Up to
# the name, Right (the older catch: Chords 1), Start (it plays), Start (it stops); M3: Left (Catch 2), R2 to Pads, A (Catch 2
# on pad 1, its kept parts), L2 to Compose, Bass, Arp, Lead and Rising left out (only the drums kept), R2, Right, A (pad 2:
# just the drums), Left, A (pad 1 starts at once: nothing was playing), Right, A (pad 2 waits for the bar), R1 (count-in,
# then recording part A), Left, A (pad 1 stops at the bar), R1 (the take kept). M4: R2 to Song, Start plays it and stops it,
# Down to Make WAV, A (wav: wait until it is made), Y plays the WAV, Y stops it; L2 L2 to Compose; B, Left (the blank page),
# Up (8 bars), A (Blank 1 made), A (Drums' notes), B (a kick), Right twice, Y (a snare), R1 + B (back); Select (Help): Note
# length 1/4, Motion to calm; Quit. Pads: bars:x waits on the music's clock (x bars on from the start of the bar playing), so each press is mid-bar
# in both builds and they record the same.
# A name presses and lets go 0.6 s later; +name holds, -name lets go.
SCRIPT  ?= wait:2,Right,wait:0.8,Down,wait:0.4,Down,wait:0.4,Down,wait:0.4,Down,wait:0.4,Down,wait:0.4,Down,wait:0.8,\
           Left,wait:1,Y,wait:2.5,X,wait:2.5,X,wait:1.5,A,wait:2,+L1,wait:0.5,+Left,wait:0.5,-Left,wait:0.1,-L1,wait:1,Y,wait:1.2,+Right,wait:0.5,A,wait:1.2,-Right,wait:0.6,+R1,wait:0.5,\
           -R1,wait:0.6,Start,wait:2.2,Y,wait:1.2,X,wait:1.2,Start,wait:2.4,Start,wait:3,+L1,wait:0.05,-L1,wait:2.5,R1,wait:3,R2,wait:1.5,\
           Down,wait:0.6,Down,wait:0.6,Y,wait:1,Y,wait:1,Down,wait:0.6,X,wait:1,Up,wait:0.6,A,wait:1,Right,wait:0.4,Right,wait:0.4,\
           B,wait:1,+R1,wait:0.5,X,wait:2.2,-R1,wait:0.6,+R1,wait:0.4,B,wait:0.6,-R1,wait:0.6,Up,wait:0.4,Up,wait:0.4,Right,wait:1,Start,wait:1,\
           Start,wait:1,Left,wait:1,\
           Down,wait:0.5,Down,wait:0.5,Right,wait:1,A,wait:0.8,A,wait:2,Right,wait:0.6,+R1,wait:0.6,Right,wait:0.6,-R1,wait:0.6,\
           Down,wait:0.5,A,wait:0.8,Down,wait:0.4,Down,wait:0.4,Down,wait:0.4,Down,wait:0.4,Down,wait:0.4,Down,wait:0.4,A,wait:2,\
           Y,wait:2,Y,wait:1,VolDown,wait:2,B,wait:1,Up,wait:0.5,Up,wait:0.5,\
           R2,wait:1.5,A,wait:2.5,L2,wait:1.5,Down,wait:0.5,Down,wait:0.5,X,wait:0.8,Down,wait:0.5,Down,wait:0.5,X,wait:0.8,\
           Down,wait:0.5,X,wait:0.8,Down,wait:0.5,X,wait:0.8,R2,wait:1.5,Right,wait:0.6,A,wait:2.5,\
           B,wait:1,A,wait:0.8,Down,wait:0.4,Down,wait:0.4,A,wait:2,B,wait:1,\
           Left,wait:1,A,bars:0.4,Right,bars:0.6,A,bars:1.5,\
           R1,bars:2.5,Left,wait:0.4,A,bars:1.5,R1,wait:3,\
           R2,wait:1.5,Start,wait:2.5,Start,wait:1,Down,wait:0.6,A,wav,wait:2.5,Y,wait:2,Y,wait:1,L2,wait:1,L2,wait:1.5,\
           B,wait:0.6,Left,wait:0.8,Up,wait:0.6,A,wait:2,A,wait:1,B,wait:0.8,Right,wait:0.4,Right,wait:0.4,Y,wait:0.8,+R1,wait:0.4,B,wait:0.6,-R1,wait:1,\
           Select,wait:0.6,Down,wait:0.4,Right,wait:0.6,Down,wait:0.4,Down,wait:0.4,Down,wait:0.4,Down,wait:0.4,A,wait:0.6,\
           Down,wait:0.4,Down,wait:0.4,Down,wait:0.4,A
# The first run as a newcomer, with the first-run cards on (make test-first, part of make test), following the cards
# from a fresh home folder: L1 held + Left to Chords first (its own card; Y plays a chord), L1 tapped (back), Right (Energy),
# R1 (catch), L1 + Right (Compose), Bass alone and left out, L1 + Down (Pads), Select and B (Help on Pads), A (pad 1),
# L1 + Right and only the drums kept (Bass is still out: X on Pad, Arp, Lead, Rising), L1 + Down, Right, A (pad 2), record the
# song with both pads (as above), L1 + Down and Left (Song), Start, Start,
# Down to Make WAV, A, B (cancelled while it's made: MD_WAV_PACE slows it to 2 s of sound a second), A again (wav: until
# it's made), Y plays it, Y stops it; Select, down to Quit, A.
FIRST   ?= wait:2.5,+L1,wait:0.5,+Left,wait:0.5,-Left,wait:0.1,-L1,wait:1.5,Y,wait:1.5,+L1,wait:0.05,-L1,wait:1.5,Right,wait:9,R1,wait:2.5,+L1,wait:0.5,+Right,wait:0.5,-Right,wait:0.1,-L1,wait:2,Down,wait:0.5,Down,wait:0.5,Y,wait:1.5,Y,wait:1,X,wait:1.5,+L1,wait:0.5,+Down,wait:0.5,-Down,wait:0.1,-L1,wait:2,\
           Select,wait:1,B,wait:1,A,wait:2.5,+L1,wait:0.5,+Right,wait:0.5,-Right,wait:0.1,-L1,wait:2,Down,wait:0.5,X,wait:0.8,Down,wait:0.5,X,wait:0.8,Down,wait:0.5,X,wait:0.8,\
           Down,wait:0.5,X,wait:0.8,+L1,wait:0.5,+Down,wait:0.5,-Down,wait:0.1,-L1,wait:2,Right,wait:0.6,A,wait:2.5,Left,wait:1,A,bars:0.4,Right,bars:0.6,A,bars:1.5,\
           R1,bars:2.5,Left,wait:0.4,A,bars:1.5,R1,wait:3,+L1,wait:0.5,+Down,wait:0.2,+Left,wait:0.5,-Left,wait:0.1,-Down,wait:0.1,-L1,wait:2,Start,wait:2.5,Start,wait:1,Down,wait:0.8,A,wait:1.3,shot,wait:0.3,B,wait:1.5,\
           A,wav,wait:2.5,Y,wait:2,Y,wait:1.5,Select,wait:0.6,Down,wait:0.3,Down,wait:0.3,Down,wait:0.3,Down,wait:0.3,Down,wait:0.3,\
           Down,wait:0.3,Down,wait:0.6,A
FIRST_ENV = SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=disk MD_STILL=1 MD_WAV_PACE=2 MD_PRESS=$(subst $(space),,$(FIRST)) MD_TEST_SECONDS=160
RUN_ENV  = SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=disk MD_STILL=1 MD_TIPS=0 MD_SOUND_CHECK=1 MD_PRESS=$(subst $(space),,$(SCRIPT)) MD_TEST_SECONDS=220
space   := $(empty) $(empty)

.PHONY: desktop asan rg280v opk test test-first test-qemu pictures clean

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

load-check: tools/load_check.c $(CORE) $(CORE_H)
	$(CC) $(CFLAGS) -o $@ tools/load_check.c ../tools/gm_decode.c $(CORE) -lm

test: md-lite-asan load-check
	rm -rf shots/pc && mkdir -p shots/pc/home
	HOME=shots/pc/home SDL_DISKAUDIOFILE=shots/pc/sound.raw MD_FRAMES=shots/pc $(RUN_ENV) ./md-lite-asan
	./load-check shots/pc/home/music-director-lite-1.json 2 1 3
	$(PYTHON) tools/check_run.py shots/pc
	$(MAKE) test-first

test-first: md-lite-asan
	rm -rf shots/first && mkdir -p shots/first/home
	HOME=shots/first/home SDL_DISKAUDIOFILE=shots/first/sound.raw MD_FRAMES=shots/first $(FIRST_ENV) ./md-lite-asan
	$(PYTHON) tools/check_first.py shots/first

test-qemu: md-lite
	rm -rf shots/mips && mkdir -p shots/mips/home
	HOME=shots/mips/home SDL_DISKAUDIOFILE=shots/mips/sound.raw MD_FRAMES=shots/mips $(RUN_ENV) $(QEMU) ./md-lite.full
	$(PYTHON) tools/check_run.py shots/mips shots/pc

pictures: test       # the scripted run's pictures that go in pictures/: as the panel takes them (320 x 480), and -view (640 x 480, as seen)
	$(PYTHON) tools/check_run.py shots/pc --pictures pictures
	$(PYTHON) tools/check_first.py shots/first --pictures pictures

clean:
	rm -rf md-lite md-lite.full md-lite-desktop md-lite-asan load-check build-opk gen shots
