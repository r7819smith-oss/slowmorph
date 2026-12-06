#!/bin/sh
# Play-Genvolve.command: valid bash, executable, and with no MIDI device
# connected it says so clearly and exits 1 instead of hanging. On macOS a
# fake genvolve-live checks the picker passes the chosen name to --out.
set -e
cd "$(dirname "$0")/.."
bash -n Play-Genvolve.command
test -x Play-Genvolve.command
rm -rf build/launch && mkdir -p build/launch
cp Play-Genvolve.command build/genvolve-live build/launch/
set +e
printf '\n' | build/launch/Play-Genvolve.command >build/launch/out.txt 2>&1
rc=$?
set -e
cat build/launch/out.txt
test $rc -eq 1
if ! grep -q 'No MIDI device is connected' build/launch/out.txt; then
    # A Mac with real or virtual destinations: test the picker with a stub.
    grep -q 'MIDI devices this Mac can see' build/launch/out.txt
fi
# Picker: a stub genvolve-live that lists two devices and echoes its args.
cat > build/launch/genvolve-live <<'STUB'
#!/bin/sh
if [ "$1" = "--list" ]; then
    printf ' 1  Elektron Digitone                        id 123\n'
    printf ' 2  FM-1 Loom 8                              id -456\n'
    printf ' 3  Launchpad Pro MK3 LPProMK3 DAW           id 77\n'
    printf ' 4  LCXL3 2 DAW In                           id 78\n'
else
    echo "ARGS: $*"
fi
STUB
chmod +x build/launch/genvolve-live
printf '2\n\n' | build/launch/Play-Genvolve.command >build/launch/pick.txt 2>&1
cat build/launch/pick.txt
grep -q 'ARGS: --demo --out FM-1 Loom 8' build/launch/pick.txt
if grep -qE 'Launchpad|LCXL' build/launch/pick.txt; then echo "controllers listed"; exit 1; fi
printf '3\n\n' | build/launch/Play-Genvolve.command >build/launch/bad.txt 2>&1 && exit 1
grep -q 'No device number 3' build/launch/bad.txt
# The bare binary names its output when none is chosen.
./build/genvolve-live --bars 1 --bpm 300 2>build/launch/bare.txt >/dev/null
grep -q 'Output: none chosen' build/launch/bare.txt
echo "launcher_test: OK"
