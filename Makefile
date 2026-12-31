# SPDX-License-Identifier: GPL-2.0-or-later
#
# filmstrip - 3D film strip effect for Kdenlive (frei0r plugin)
#
#   make            build the plugin and the Kdenlive XML into build/
#   make check      run the self-test
#   make install    copy everything into your home directory (see install.sh)
#
# The renderer, the file loader and the frei0r header come from the 3D Cube
# sources: the git submodule cube3d/ (git submodule update --init), or
# make CUBE3D=/path/to/kdenlive-cube3d.
# See that project's Makefile for the compiler flags and for why to build on an
# old system.

CUBE3D  ?= cube3d
CC      ?= gcc
CFLAGS  ?= -O3
ALL_CFLAGS = -std=gnu11 -fPIC -fvisibility=hidden -fno-math-errno -pthread -Wall -Wextra -Wshadow \
             -I$(CUBE3D)/include -I$(CUBE3D)/src $(CFLAGS)
SRC = src/filmstrip.c $(CUBE3D)/src/c3d_render.c $(CUBE3D)/src/c3d_media.c
LDLIBS = -lm -ldl -lpthread

all: build/filmstrip.so build/kdenlive/.stamp

build/filmstrip.so: $(SRC)
	mkdir -p build
	$(CC) $(ALL_CFLAGS) -shared -o $@ $(SRC) -Wl,-z,defs -Wl,--as-needed $(LDLIBS)

build/kdenlive/.stamp: tools/gen_kdenlive_xml.py $(CUBE3D)/tools/gen_kdenlive_xml.py
	python3 tools/gen_kdenlive_xml.py build/kdenlive $(CUBE3D)/tools
	touch $@

build/filmstrip_test: tests/filmstrip_test.c $(SRC)
	mkdir -p build
	$(CC) $(ALL_CFLAGS) -O2 -g -o $@ tests/filmstrip_test.c $(SRC) $(LDLIBS)

check: build/filmstrip_test
	mkdir -p build/test-out
	build/filmstrip_test build/test-out

install: all
	sh ./install.sh

# the prebuilt package of a release
V    = $(shell sed -n 's/^## \([0-9.]*\) .*/\1/p' CHANGELOG.md | head -n 1)
DIST = kdenlive-filmstrip-$(V)
dist: all
	rm -rf build/dist && mkdir -p build/dist/$(DIST)/build/kdenlive
	cp build/filmstrip.so build/dist/$(DIST)/build/
	cp -r build/kdenlive/effects build/dist/$(DIST)/build/kdenlive/
	cp install.sh uninstall.sh README.md CHANGELOG.md COPYING build/dist/$(DIST)/
	cd build/dist && tar czf $(DIST)-linux-x86_64.tar.gz $(DIST) && sha256sum $(DIST)-linux-x86_64.tar.gz > SHA256SUMS

clean:
	rm -rf build

.PHONY: all check install dist clean
