# Genvolve Live (Mac mini): phase 0 architecture audit

6 December 2026. Working copy, with diagram and comments:
https://claude.ai/artifact/AKUYS6NFDY4oS7iNsPS2A2 . Source brief: Roy's
*Genvolve Live development plan* (6 Dec 2026). Nothing is built yet; this is
the phase 0 deliverable the brief asks for.

Target: 2014 Intel Mac mini, macOS 12 Monterey, Launchpad Pro MK3 (the brief
said Launchpad X), Launch Control
XL 3, external instruments (Digitone first, then Blackbox 2, FM1 A and FM1 B).

## Summary

The shared C core runs on the Mac unchanged. Milestone 1 needs no edit to
`sequencer/src/`, so the handheld and browser editions stay exactly as they
are. A new native host in `sequencer/mac/` adds CoreMIDI output, a timing
thread and per-track routing. Baseline: `main` at `35145ce` (PR 79).

Open decisions for Roy: where the Mac code lives (recommended: this folder,
small PRs, CI isolation guard), Digitone model (original or II), which Mac
builds it (recommended: Intel macOS 12 binary from GitHub CI), and that the
controller is the Launch Control XL 3 (2025, with screen).

## Audit of the existing code

All eight core files (`engine gen drum mod live history song device`)
compile cleanly under clang with `-Wall -Wextra -Werror` (checked
2026-12-06).

| Part | Files | Reuse on the Mac |
|---|---|---|
| Engine: tracks, steps, 96 PPQN tick, slots, chains, save/load | `src/engine.c/.h` | As is; MIDI out through one `SeqSend(ctx, bytes, len)` callback |
| Generators, evolution, styles, harmony, morph | `src/gen.c/.h` | As is; `gen_roll`, `gen_apply`, `gen_evolve_bar`, `gen_set_anchor`, `gen_morph` |
| Drum lanes, maps, kits | `src/drum.c/.h` | As is; basis for Blackbox percussion |
| LFOs, CC destinations, MIDI learn | `src/mod.c/.h` | As is |
| Scenes, density, fills, arrange, queued launch | `src/live.c/.h` | As is; `live_queue_scene`, `live_density`, `live_fill`, `live_set_quant` |
| Undo | `src/history.c/.h` | As is |
| Song files, device presets | `src/song.c`, `src/device.c` | Song reader for import; presets replaced by Mac profiles |
| Timing thread | `src/player.c` | Pattern reused, rewritten for macOS (`mach_absolute_time`) |
| ALSA, SDL UI, buttons, battery, USB info | `midi_alsa.c`, `ui.c`, `input.c`, `battery.c`, `usbinfo.c` | Not used |
| Browser glue and clock | `web/` | Not used; per-track routing is the design reference |

Gaps the Mac host fills, all outside the core:

- **Routing by track, not channel.** The core does not say which track sent
  a message, and the browser routes by channel, which breaks when FM1 A and
  FM1 B share channel 1. The Mac host gives track N internal channel N and
  rewrites it to the track's real endpoint and channel on the way out.
- **Clock per destination**: 0xF8/Start/Stop copied only to endpoints whose
  profile wants them.
- **Note book per endpoint and channel** for stop, panic and unplug.
- **Sound landscapes and macros** (CC interpolation) live in the Mac layer.
- **Save files**: Mac state in its own folder; handheld files imported by
  copy, never written.

## Reuse and isolation

- Core compiled read-only from `sequencer/src/`; every Mac file in
  `sequencer/mac/`. No core edits in milestones 1-3.
- CI guard: the Mac workflow fails a Mac PR that changes `sequencer/src/`,
  `sequencer/web/`, `sequencer/knulli/` or the existing workflows; those
  workflows keep running on every PR.
- A core change, if ever needed, is its own PR, runs every regression test
  and waits for Roy's approval; until then a patched copy can live in
  `sequencer/mac/core-patches/`.
- Each build prints its core commit; a frozen performance build is tagged
  (e.g. `live-v1.0`).
- Native, not the browser build: timing must not depend on a page, and it
  must start at boot with no screen.
- No BIOME or SuperCollider dependency; the launcher (phase 5) is separate.

## Proposed file layout

One C process, `genvolve-live` (Objective-C only where a system API needs
it), Xcode 14.2 Command Line Tools (newest on Monterey), `x86_64`,
`-mmacosx-version-min=12.0`.

```
sequencer/mac/
  Makefile              builds genvolve-live from ../src core + these files
  README.md             build, install, run on the Mac mini
  main.c                start-up, folders, signal handling, autosave
  clock_mac.c/.h        timing thread: mach_absolute_time, 96 PPQN, drift-free
  midi_core.c/.h        CoreMIDI client: endpoints by unique ID, hot-plug, send
  route.c/.h            track -> endpoint + channel, clock fan-out, note book
  profile.c/.h          device profiles (versioned text), validation
  lpp.c/.h lpview.c/.h  Launchpad Pro MK3: programmer mode, pads, LEDs, views
  ctl_lcxl3.c/.h        Launch Control XL 3: DAW mode, faders, encoders, screen
  perform.c/.h          musical actions: regenerate, lock, mute, evolve, scenes
  store.c/.h            Mac state folder, import of handheld files by copy
  log.c/.h              timing jitter, missed ticks, MIDI errors
  profiles/             digitone.prof blackbox2.prof fm1-felucca.prof generic.prof
  tests/                unit tests (Linux and macOS), MIDI capture checks
  hardware-sheets/      on-device checklists, one per milestone
.github/workflows/genvolve-mac.yml   macOS Intel build + tests + isolation guard
```

State: `~/Library/Application Support/Genvolve Live/`.

## Controllers (from Novation programmer references; unverified on hardware)

**Correction (6 Dec 2026, from Roy's `--list`): the pad controller is a
Launchpad Pro MK3, not a Launchpad X.** Launchpad Pro MK3 (programmer
reference LPP3_prog_ref_guide_200415): ports "LPProMK3 MIDI", "LPProMK3
DIN", "LPProMK3 DAW"; Programmer mode `F0 00 20 29 02 0E 0E 01 F7` (`...0E
00 F7` back to Live; it always boots in Live); grid notes 11-88; buttons
send CCs (top 91-98, left 10-80, right 19-89, under the grid 101-108 and
1-8, Shift 90; to confirm with `--monitor`); LED = note/CC on ch 1 static /
ch 2 flash / ch 3 pulse with a palette colour, or RGB SysEx `03` (type 03,
index, R, G, B 0-127, up to 106 per message). Pads are velocity sensitive
with aftertouch. Being bigger than the X, it has a full ring of buttons
(left column, two rows under the grid), so the page and shift functions
below have room.

Launch Control XL 3: ports MIDI, DAW, To DIN Out, To DIN Out 2; DAW mode
`9F 0C 7F`; faders CC 5-12 and encoders CC 13-36 on ch 16, buttons ch 1;
relative encoders per row; built-in fader pickup; palette LEDs `B0 <ctl>
<colour>` or RGB SysEx; screen text SysEx `...02 15 06`.

First prototype (candidate; columns = tracks 1-8):

| Control | Generate | Evolve | Scenes |
|---|---|---|---|
| Grid column | activity, mute, lock, regenerate, reset to recipe, density -, density +, fill (hold) | pad height = evolve amount | queue that slot on that track |
| Right column | select track for LCXL 3 layer | evolve rate of selected track | launch scene 1-8 (quantised) |
| Top row | page select, arrows = shift functions | same | hold left arrow + pad = store |
| LCXL 3 faders | density per track | same | same |
| LCXL 3 encoders | evolve amount / generator param / one profile CC | same | same |
| LCXL 3 buttons | mute / lock | same | same |

Panic = hold Capture MIDI 1 s. Exit to launcher = hold up + down 2 s
(inactive until phase 5). States: selected white, active green, muted dim
red, locked amber, queued flashing, playing pulsing; brightness differs too.

## Unresolved questions

MIDI: Digitone model/firmware, USB port name, Overbridge and receive
settings; Blackbox 2 firmware, port name, pad/channel map; whether two FM1s
show distinct CoreMIDI unique IDs; powered hub (Mac mini has 4 USB-A, six
devices); whether LCXL 3 To DIN Out works in DAW mode; Launchpad Pro MK3 button
CCs; is any device ever clock master; soak thresholds (start: jitter < 1 ms,
zero missed ticks).

Network (phases 5 and 7): hotspot join on cold boot and `mini.local`;
travel router fallback; ports (BIOME 8765, launcher 8766); automatic login
and FileVault need Roy's approval.

## Milestone 1 test plan

Done when `genvolve-live` plays an imported set on the Digitone from the Mac
mini for 30 minutes with no stuck notes and jitter logged, with the handheld
and browser builds untouched. No controllers yet. Three PRs: (1) skeleton,
timing thread, capture to file; (2) CoreMIDI output by unique ID with
hot-plug; (3) per-track routing and per-endpoint clock.

CI on every PR: macOS Intel build, warnings as errors; isolation guard;
capture of 64 bars compared note-for-note with `seq4h-render` for the same
seed; 2-minute timing run (mean/worst/p99, fail > 5 ms late); routing test
(two tracks, same real channel, two endpoints); every Note On gets its Note
Off after stop, panic or simulated unplug.

On Roy's hardware (`mac/hardware-sheets/m1.md`): runs on Monterey; `--list`
shows the Digitone; demo set plays with BPM and Start/Stop; import a
`seq4h.pat` by copy and the original is unchanged; unplug/replug with no
stuck notes; Ctrl-C silences; 30-minute run with jitter and CPU noted;
handheld and browser still work.
