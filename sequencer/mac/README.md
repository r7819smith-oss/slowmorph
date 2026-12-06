# Genvolve Live (Mac mini)

Genvolve for a Mac mini performance rig: the same engine as the handheld and
browser editions, its own timing thread, and (coming next) CoreMIDI output,
per-track routing and Launchpad Pro MK3 / Launch Control XL 3 control. The plan is
in [PLAN.md](PLAN.md).

**Status: milestone 1 complete in code (needs the Mac mini test).** It plays
a set in real time to one MIDI device (`--out`) or sends each track to its
own device and channel (`--routing`), and/or writes a capture file.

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

   (Or skip this and use `Play-Genvolve.command`, below.) The `xattr` part tells macOS the downloaded program is allowed to run. It
   prints `genvolve-live 0.1 core <commit>`.

## The easy way: double-click `Play-Genvolve.command`

In the `genvolve-live` folder, double-click **Play-Genvolve.command** (if
macOS won't open it the first time, right-click it and choose Open). A
Terminal window lists the MIDI devices the Mac can see; type the number of
the instrument (Digitone, FM1, ...) and press Return. It plays the demo set,
tracks 1-4 on MIDI channels 1-4. Ctrl-C stops. With nothing plugged in it
says so. It also does the `xattr` step for you.

Double-clicking `genvolve-live` itself plays to no device: it says
"Output: none chosen" and lists what it could play to.

## Launchpad Pro MK3

With `--out` or `--routing` (and so with `Play-Genvolve.command`), a
Launchpad Pro MK3 plugged in by USB is used automatically; it can also be
plugged in while playing. Genvolve switches it to Programmer mode, and back
to its normal mode when it stops.

- Each **column** is a track, 1-8 from the left.
- The **bottom pad** of a column mutes and unmutes that track: bright in the
  track's colour = playing, dim red = muted.
- The **pads above** jump up with each note the track plays (taller =
  louder) and fall back.

`--monitor` prints every pad and button press in Terminal (used to check the
button numbers on your unit). `--no-launchpad` leaves the Launchpad alone;
`--launchpad NAME` picks a different port name.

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

### Several devices: `--routing FILE`

```
./genvolve-live --style AMBIENT --routing routing.txt
```

sends each track to its own device and channel. Start from
[routing-example.txt](routing-example.txt): a `device` line per instrument
(a short ID, clock on/off, Start/Stop on/off, and part of its name from
`--list`), then a `track` line per track (device ID and channel, `-` = not
sent). Two devices may use the same channel (FM1 A and FM1 B both on 1): each
track still reaches only its own device. If two devices have the same name,
each `device` line takes a different one; which physical unit is "A" depends
on the order macOS lists them, so check it once by ear. A device that is
missing is waited for, never swapped for another; when it appears or comes
back, its hanging notes are cleared and it gets Start at the next bar, without
disturbing the others.

Options: `--demo`, `--pattern FILE` (a handheld or browser save; only read,
never written), `--style NAME` (AMBIENT, DRONE, ...), `--bpm N`, `--bars N`
(stop by itself after N bars), `--out NAME`, `--routing FILE`, `--capture
FILE` (`-` = the screen; with `--out` or `--routing` it writes both; when
routed, the capture shows each track on its own channel 1-8 before
routing), `--quiet`, `--version`.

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
unique ID; sends with `MIDISendEventList`), `route.c` (per-track routing,
clock per device, note book), `ump.c` (MIDI 1.0 bytes to
Universal MIDI Packets), `tests/` (`test_coremidi` runs only on macOS,
against a virtual destination it makes). The shared engine comes from `../src` and is never changed
from here.
