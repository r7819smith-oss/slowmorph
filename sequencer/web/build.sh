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
# Every file is fetched as name?v=<commit>, so after an update the browser
# cannot mix a new page with an old cached app.js or genvolve.wasm.
V=$(git log -1 --format=%h 2>/dev/null || date +%s)
sed -e "s/__BUILD__/$BUILD/" -e "s/href=\"style.css\"/href=\"style.css?v=$V\"/" -e "s/src=\"app.js\"/src=\"app.js?v=$V\"/" \
    web/index.html > web/dist/index.html
for f in app.js core.js midifile.js clock.js share.js library.js; do
    sed -e "s#from '\./\([a-z]*\.js\)'#from './\1?v=$V'#" -e "s#'genvolve\.wasm'#'genvolve.wasm?v=$V'#" \
        -e "s#'tick-worker\.js'#'tick-worker.js?v=$V'#" web/$f > web/dist/$f
done
cp web/tick-worker.js web/style.css web/dist/
grep -q "app.js?v=$V" web/dist/index.html && grep -q "core.js?v=$V" web/dist/app.js || { echo "build.sh: version stamping failed" >&2; exit 1; }
echo "built web/dist ($(wc -c < web/dist/genvolve.wasm) byte wasm)"
