# Music Director handheld: md-core and its tools.
#   make            build the tools for this computer (build/md_render)
#   make rg280v CROSS=<toolchain prefix>   cross-compile md_render for the RG280V (to time it there)
#   make test       render the test scores and compare them with the web version's renders
CORE    = core/md_engine.c core/md_inst.c
HDRS    = core/md_core.h core/md_internal.h
CFLAGS  = -std=c99 -O2 -Wall -Wextra -Icore
LDLIBS  = -lm

.PHONY: all rg280v test clean
all: build/md_render

build/md_render: tools/md_render.c $(CORE) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/md_render.c $(CORE) $(LDLIBS)

rg280v: build/md_render.mips
build/md_render.mips: tools/md_render.c $(CORE) $(HDRS)
	@mkdir -p build
	$(CROSS)gcc $(CFLAGS) -march=mips32r2 -o $@ tools/md_render.c $(CORE) $(LDLIBS)

test: build/md_render
	python3 tools/compare.py

clean:
	rm -rf build
