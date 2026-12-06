# Genvolve Live (Mac mini)

Genvolve for a Mac mini performance rig: the same engine as the handheld and
browser editions, its own timing thread, and (coming next) CoreMIDI output,
per-track routing and Launchpad X / Launch Control XL 3 control. The plan is
in [PLAN.md](PLAN.md).

**Status: milestone 1, step 2.** It plays a set in real time to one MIDI
device (all tracks to it, on their own channels) and/or a capture file.
Per-track routing to several devices is the next step.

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
./genvolve-live --list
```

lists the MIDI devices the Mac can send to, with their CoreMIDI IDs.

```
./genvolve-live --demo --out Digitone
```

plays the demo set on the first device whose name contains "Digitone"
(upper or lower case doesn't matter) until Ctrl-C. Tracks 1-4 play on MIDI
channels 1-4. Ctrl-C stops: notes off, All Notes Off, Stop. Then it prints
timing figures (`mean_us`, `p99_us`, `worst_us`: how late the timing thread
woke, in microseconds).

If the device is unplugged it waits; plugged back in, it silences any
hanging notes and sends Start again at the next bar so the device is back in
time. It finds the same device again by its CoreMIDI ID.

Options: `--demo`, `--pattern FILE` (a handheld or browser save; only read,
never written), `--style NAME` (AMBIENT, DRONE, ...), `--bpm N`, `--bars N`
(stop by itself after N bars), `--out NAME`, `--capture FILE` (`-` = the
screen; with `--out` it writes both), `--quiet`, `--version`.

Digitone (original) settings to check: SETTINGS > MIDI CONFIG > SYNC: clock
receive and transport receive ON; PORT CONFIG: input from USB (or MIDI+USB);
CHANNELS: T1-T4 on 1-4. The on-device test is
[hardware-sheets/m1.md](hardware-sheets/m1.md).

## Build from source

`make` in this folder builds `build/genvolve-live` (on macOS: Intel, macOS
12.0 or later; `make ARCH=arm64` for Apple silicon). `make test` runs the
tests; they also run on Linux. Needs only the Xcode Command Line Tools
(`xcode-select --install`).

Files: `main.c` (options, start/stop, reconnect), `host.c` (Seq + timing
thread), `clock_mac.c` (monotonic clock and absolute sleeps:
`mach_wait_until` on macOS), `midi_core.c` (CoreMIDI output by name, then by
unique ID; sends with `MIDISendEventList`), `ump.c` (MIDI 1.0 bytes to
Universal MIDI Packets), `tests/` (`test_coremidi` runs only on macOS,
against a virtual destination it makes). The shared engine comes from `../src` and is never changed
from here.
