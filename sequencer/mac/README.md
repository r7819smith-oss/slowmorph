# Genvolve Live (Mac mini)

Genvolve for a Mac mini performance rig: the same engine as the handheld and
browser editions, its own timing thread, and (coming next) CoreMIDI output,
per-track routing and Launchpad X / Launch Control XL 3 control. The plan is
in [PLAN.md](PLAN.md).

**Status: milestone 1, step 1.** It plays a set in real time and writes the
MIDI to a capture file. It does not send to real MIDI devices yet.

## Install on the Mac mini (no Terminal skills needed beyond copy and paste)

1. On GitHub, open the latest *Genvolve Live Mac build* run and download the
   artifact `genvolve-live-mac-intel`. Copy it to the Mac mini (USB stick,
   AirDrop or shared folder) and double-click it, then double-click
   `genvolve-live-mac-intel.zip` inside. You now have a `genvolve-live`
   folder; move it to your home folder.
2. Open Terminal and paste:

   ```
   cd ~/genvolve-live && xattr -dr com.apple.quarantine . && ./genvolve-live --version
   ```

   The `xattr` part tells macOS the downloaded program is allowed to run. It
   prints `genvolve-live 0.1 core <commit>`.

## Run

```
./genvolve-live --demo --bars 4 --capture demo.cap
```

plays four bars of the demo set and writes every MIDI message to `demo.cap`,
then prints timing figures (`mean_us`, `p99_us`, `worst_us`: how late the
timing thread woke, in microseconds). Without `--bars` it plays until Ctrl-C.

Options: `--demo`, `--pattern FILE` (a handheld or browser save; only read,
never written), `--style NAME` (AMBIENT, DRONE, ...), `--bpm N`, `--bars N`,
`--capture FILE` (`-` = the screen), `--quiet`, `--version`.

## Build from source

`make` in this folder builds `build/genvolve-live` (on macOS: Intel, macOS
12.0 or later; `make ARCH=arm64` for Apple silicon). `make test` runs the
tests; they also run on Linux. Needs only the Xcode Command Line Tools
(`xcode-select --install`).

Files: `main.c` (options, start/stop), `host.c` (Seq + timing thread),
`clock_mac.c` (monotonic clock and absolute sleeps: `mach_wait_until` on
macOS), `tests/`. The shared engine comes from `../src` and is never changed
from here.
