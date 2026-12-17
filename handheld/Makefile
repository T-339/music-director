# Music Director handheld: md-core and its tools.
#   make            build the tools for this computer (build/md_render, build/md_play)
#   make rg280v CROSS=<toolchain prefix>   cross-compile md_render and md_play for the RG280V (to time it there)
#   make test       render the test scores and compare them with the web version's renders
#   make test-api   check the song calls the handheld's screens use (md_song_test, on the demo backup)
#   make test-fx    check every effect slot (silence in, silence out; a known input, the output it should give) and
#                   their saving and playing in a song (md_fx_test, on the demo backup)
#   make test-song  play a backup's song, sections and pads both ways and compare them (BACKUP=file.json, optional)
CORE    = core/md_engine.c core/md_fx.c core/md_inst.c core/md_song.c core/md_band.c core/md_gm.c core/md_json.c
HDRS    = core/md_core.h core/md_internal.h core/md_song.h core/md_band.h core/md_json.h
CFLAGS  = -std=c99 -O2 -Wall -Wextra -Icore
LDLIBS  = -lm
GMDEC   = tools/gm_decode.c
# the phone's sampled instruments (sounds/gm) as the handheld's sample pack
GMPACK  = build/md-gm.pack

.PHONY: all rg280v test test-api test-fx test-song clean
all: build/md_render build/md_play build/md_song_test build/md_fx_test $(GMPACK)

build/md_render: tools/md_render.c $(GMDEC) $(CORE) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/md_render.c $(GMDEC) $(CORE) $(LDLIBS)

build/md_play: tools/md_play.c $(GMDEC) $(CORE) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/md_play.c $(GMDEC) $(CORE) $(LDLIBS)

build/md_fx_test: tools/md_fx_test.c $(GMDEC) $(CORE) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/md_fx_test.c $(GMDEC) $(CORE) $(LDLIBS)

build/md_song_test: tools/md_song_test.c $(GMDEC) $(CORE) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/md_song_test.c $(GMDEC) $(CORE) $(LDLIBS)

$(GMPACK): tools/make_gm_pack.py ../sounds/gm/index.json
	@mkdir -p build
	python3 tools/make_gm_pack.py ../sounds/gm $@

rg280v: build/md_render.mips build/md_play.mips build/md_song_test.mips build/md_fx_test.mips
build/%.mips: tools/%.c $(CORE) $(HDRS)
	@mkdir -p build
	$(CROSS)gcc $(CFLAGS) -march=mips32r2 -o $@ $< $(GMDEC) $(CORE) $(LDLIBS)

test: build/md_render
	python3 tools/compare.py

test-api: build/md_song_test build/md_play
	@mkdir -p build/song
	@test -f build/song/demo-backup.json || node tools/web_song.js demo build/song/demo-backup.json
	build/md_song_test build/song/demo-backup.json

test-fx: build/md_fx_test
	@mkdir -p build/song
	@test -f build/song/demo-backup.json || node tools/web_song.js demo build/song/demo-backup.json
	build/md_fx_test build/song/demo-backup.json build/song/fx-saved.json

test-song: build/md_play
	python3 tools/song_compare.py $(BACKUP)

clean:
	rm -rf build
