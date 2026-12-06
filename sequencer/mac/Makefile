# Genvolve Live (Mac mini). Builds from the shared core in ../src, read-only.
# On macOS it targets an Intel Mac on Monterey by default:
#   make                     -> build/genvolve-live (x86_64, macOS 12.0+)
#   make ARCH=arm64          -> for an Apple silicon Mac
#   make test                -> unit and capture tests (also runs on Linux)
CC ?= cc
CFLAGS ?= -O2 -g
CFLAGS += -std=gnu11 -Wall -Wextra -Werror
UNAME := $(shell uname -s)
ifeq ($(UNAME),Darwin)
  ARCH ?= x86_64
  MACOS_MIN ?= 12.0
  CFLAGS += -arch $(ARCH) -mmacosx-version-min=$(MACOS_MIN)
endif
LDLIBS += -lpthread
COMMIT := $(shell git rev-parse --short=7 HEAD 2>/dev/null || echo unknown)

CORE := ../src/engine.c ../src/gen.c ../src/drum.c ../src/mod.c ../src/live.c ../src/midi_capture.c
HOST := host.c clock_mac.c
HDRS := $(wildcard *.h) $(wildcard ../src/*.h)

all: build/genvolve-live

build/genvolve-live: main.c $(HOST) $(CORE) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -DGV_COMMIT=\"$(COMMIT)\" -o $@ main.c $(HOST) $(CORE) $(LDLIBS)

# The handheld's offline renderer, built here from ../tools/render.c, so the
# capture test can compare the live host note-for-note with it.
build/seq4h-render: ../tools/render.c $(CORE) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ ../tools/render.c $(CORE)

build/test_host: tests/test_host.c $(HOST) $(CORE) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/test_host.c $(HOST) $(CORE) $(LDLIBS)

test: build/genvolve-live build/seq4h-render build/test_host
	./build/test_host
	sh tests/capture_test.sh

clean:
	rm -rf build

.PHONY: all test clean
