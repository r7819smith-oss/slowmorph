#!/bin/sh
# Builds Genvolve for the browser: the handheld's C core plus web/genvolve_web.c,
# compiled to WebAssembly with clang and wasi-libc, into web/dist/ with the page.
#
# Needs clang, lld and wasi-libc. On Ubuntu/Debian:
#     sudo apt-get install clang lld wasi-libc libclang-rt-18-dev-wasm32
# (use the libclang-rt-N-dev-wasm32 that matches `clang --version`).
# On a Mac: brew install llvm wasi-libc wasi-runtimes, then CC=$(brew --prefix llvm)/bin/clang sh web/build.sh
set -e
cd "$(dirname "$0")/.."
CC=${CC:-clang}
SYSROOT=${WASI_SYSROOT:-}
[ -z "$SYSROOT" ] && [ -d /usr/share/wasi-sysroot ] && SYSROOT=/usr/share/wasi-sysroot
mkdir -p web/dist
$CC --target=wasm32-wasi ${SYSROOT:+--sysroot=$SYSROOT} -O2 -std=gnu11 -Wall -Wextra -Werror \
    -mexec-model=reactor -fvisibility=hidden -Wl,--export-dynamic -Wl,--strip-debug \
    -o web/dist/genvolve.wasm \
    web/genvolve_web.c src/engine.c src/gen.c src/drum.c src/mod.c src/live.c src/history.c
# Version stamp in the header: commit time (London) and short hash.
BUILD=$(TZ=Europe/London git log -1 --format='%cd %h' --date=format-local:'%d %b %Y %H:%M' 2>/dev/null || true)
[ -n "$BUILD" ] || BUILD=LOCAL
sed "s/__BUILD__/$BUILD/" web/index.html > web/dist/index.html
cp web/app.js web/core.js web/midifile.js web/clock.js web/tick-worker.js web/style.css web/dist/
echo "built web/dist ($(wc -c < web/dist/genvolve.wasm) byte wasm)"
