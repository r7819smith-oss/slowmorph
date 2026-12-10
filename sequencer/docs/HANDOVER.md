# Genvolve handover (for Codex)

Written 10 December 2026, when development moved from Claude to Codex.
`main` was at `8aa5601` (PR 85) with no pull requests open.

This is the "start here" document. It sums up what Genvolve is, where
everything lives, how to build, test and ship it, what is known about the
hardware, and what is still open. The deeper documents are:

| Document | Read it for |
|---|---|
| [DEVELOPER_GUIDE.md](DEVELOPER_GUIDE.md) | architecture, data model, file format tags, recipes for adding things, gotchas |
| [USER_GUIDE.md](USER_GUIDE.md) | how Roy uses it, page by page |
| [../README.md](../README.md) | every page, row and button on the handheld |
| [../NOTES.md](../NOTES.md) | the running record: every decision, hardware result and the D*n* / W*n* checklists (about 2,900 lines; search it, don't read it top to bottom) |
| [../mac/README.md](../mac/README.md), [../mac/PLAN.md](../mac/PLAN.md) | the Mac mini edition |
| [ableton-starter-pack.md](ableton-starter-pack.md) | Ableton instruments per genre for the browser edition |

---

## 1. What Genvolve is

A generative **MIDI note-pattern sequencer**. It writes, edits and slowly
evolves note patterns, and sends them as MIDI. It makes **no sound** itself:
the instrument (an M-VAVE **FM1** synth running **Felucca** firmware, or
Ableton, a Digitone, a Blackbox 2) does all sound design and effects. Keep
it that way; Roy's rule is that the sequencer only generates and edits notes.

- **8 tracks**, one MIDI channel each: T1-T4 on channels 1-4 (the FM1's four
  Felucca tracks), T5-T8 on channels 5-8 (a second instrument). The project
  started at 4 tracks; old 4-track saves load unchanged.
- Up to 32 steps per track, 8 pattern slots per track with chaining, songs,
  scenes, an arranger, modulation (LFOs to CCs), harmony, ratchets,
  conditions, polymeter, Euclidean drums, piano roll and drum grid.
- Focus is **ambient** music (slow, sparse, polyrhythmic, small changes over
  time), but there are many other styles (techno, house, DnB, hip hop, ...).

It was called **seq4h** until 21 November 2026. The source, make targets,
header guards, desktop binary (`./seq4h`) and saved files (`seq4h.pat`,
`seq4h.midi`, `seq4h-songN.pat`, `seq4h.input`) **still use the old name on
purpose**: old saves and older builds depend on them. Only the user-facing
name, the Knulli package (`GENVOLVE.sh`, `genvolve/genvolve`,
`genvolve.log`) and the CI artifact changed. Don't rename the files.

### Three editions, one core

| Edition | Where | State |
|---|---|---|
| **Handheld** (main one) | Anbernic **RG40XX-V** running **Knulli**, SDL2 + ALSA, `sequencer/src` | Daily use. Much of it hardware-tested by Roy; later features wait on the combined test sheet (section 7) |
| **Browser** | `sequencer/web`, the C core compiled to WebAssembly + Web MIDI, live at https://r7819smith-oss.github.io/slowmorph/genvolve/ | Built for driving **Ableton** on Roy's Mac (Chrome/Edge only). Many features (PRs 45-78) |
| **Mac Live** | `sequencer/mac`, native C + CoreMIDI for a 2014 Intel **Mac mini** (macOS 12) | Early: milestone 1 (playback + routing) and M2.1 (Launchpad Pro MK3 track view) built |

The core (`src/engine.c gen.c drum.c mod.c live.c history.c`) is pure C with
no I/O. All three editions compile it, so a generator or save-file change
lands everywhere. See DEVELOPER_GUIDE section 1 for the diagram.

### The rest of the repo

The repo is called `slowmorph` because it started as **SlowMorph**, a
separate sample-morphing web instrument (`browser/`, TypeScript, Vite) that
shares the GitHub Pages site. `firmware/` is only a feasibility note for an
FM1 port of SlowMorph. Neither is part of Genvolve; leave them alone unless
Roy asks.

---

## 2. Roy's rules and preferences

These are standing instructions. Follow them unless Roy says otherwise.

1. **Scope:** Genvolve only generates, edits and evolves note patterns. The
   FM1 (or other instrument) handles sound and effects.
2. **MIDI:** to Felucca on channels 1-4, one per track (5-8 for T5-T8).
3. **Connection:** direct USB-C from the handheld to the FM1 first; a hub or
   splitter is the fallback.
4. **Clock:** the handheld is the MIDI clock master. (Browser: Ableton is the
   clock by default; "GENVOLVE IS THE CLOCK" is the other choice.)
5. **Keep `sequencer/NOTES.md` up to date** with every change: what and why,
   plus a numbered hardware checklist step (D*n* handheld, W*n* browser, Mac
   sheets in `mac/hardware-sheets/`), and add results to its results table.
6. **Update the user and developer guides** when a user-visible feature
   changes, and rebuild the PDFs (`python3 tools/docs/make_pdf.py OUTDIR`).
7. **Plain language.** Roy is a musician, not a developer. Give short,
   numbered, on-device steps. He finds GitHub confusing: give the **direct
   link** to a build's run or artifact rather than "go to Actions".
8. **Roy has no SSH** on the handheld. Every test must be doable on the
   device or by copying files to/from the SD card (or the Knulli SHARE). Ask
   for `genvolve.log` when you need evidence.
9. **Controls are for navigation and editing**, not finger drumming. The M
   button opens the main menu (style choice etc.). On-screen text is upper
   case and short; numbers start at 1 (T1, CH 1, SLOT 1).
10. **Browser UI:** do not copy the handheld's buttons; use mouse/keyboard,
    menus, number boxes and faders. **Every control needs hover help.**
11. **One feature per PR**, CI green before merge. Under Claude, Roy's policy
    was "merge finished PRs yourself once CI is green" because he can't merge
    from his phone; confirm with Roy whether that still applies to Codex.
    Each PR should say which build Roy should install and which checklist
    step tests it.
12. Roy tests on hardware in the evening (London time) and approves things
    during the day. His Mac folder for the project is
    `/Users/roysmith/Desktop/GENSEQUENCER`.
13. Saved files must stay compatible (section 5).

---

## 3. Repository layout

```
slowmorph/
├── AGENTS.md                  short pointer for Codex (repo root)
├── .github/workflows/         CI (section 4)
├── browser/  firmware/        SlowMorph, not Genvolve
└── sequencer/
    ├── NOTES.md               running record, checklists, results
    ├── README.md              handheld reference (every control)
    ├── Makefile               desktop build + tests (gcc)
    ├── src/                   core + handheld app (C)
    ├── tests/                 unit tests, harness, hardware sheets
    ├── tools/                 render.c (offline renderer), midicheck.py,
    │                          shotcheck.py, testsheet/, starterpack/, docs/make_pdf.py
    ├── knulli/                aarch64 Docker build, Ports launchers, seq4h.input
    ├── web/                   browser edition (wasm glue + JS page + tests)
    ├── mac/                   Mac Live edition (CoreMIDI host, Launchpad)
    └── docs/                  guides, this handover, Ableton starter pack
```

The file-by-file map is DEVELOPER_GUIDE section 2.

---

## 4. Build, CI and shipping

### Local commands

```sh
cd sequencer
sudo apt install build-essential libsdl2-dev libasound2-dev
make               # desktop ./seq4h
make test          # unit tests
make test-asan     # main tests under ASan/UBSan
make check         # unit tests + hardware-free harness (results in out/)
./seq4h --midi none --demo --autoplay --verbose   # no hardware: prints MIDI

sequencer/knulli/build.sh      # aarch64 Knulli build, needs Docker only
sh web/build.sh                # browser build: clang + lld + wasi-libc, -Werror
node web/tests/test_web.mjs    # browser core tests
make -C mac test               # Mac host tests (also run on Linux)
```

### CI workflows (`.github/workflows/`)

| File | Name in Actions | Runs | Artifact |
|---|---|---|---|
| `sequencer-harness.yml` | seq4h harness | gcc+clang `-Werror` build, `make test`, `test-asan`, harness, screenshots | `seq4h-harness` |
| `seq4h.yml` | Genvolve aarch64 build | `knulli/build.sh` (Ubuntu 20.04 cross build, glibc 2.31 floor, qemu smoke test) | **`genvolve-knulli-aarch64`** (what Roy installs) |
| `genvolve-web.yml` | Genvolve browser build | `web/build.sh` (clang-18), node + headless Chromium tests | - |
| `pages.yml` | Publish browser app | publishes SlowMorph and `genvolve/` to GitHub Pages from `main` | - |
| `genvolve-mac.yml` | Genvolve Live Mac build | isolation guard, Linux tests, `macos-15-intel` build | `genvolve-live-mac-intel` |

Gotchas:

- The browser build is clang **`-Werror`**; the desktop is gcc. A missing
  field in a table row (e.g. a style row without its shape fields) passes gcc
  but breaks the web build. Run both.
- The Mac workflow's **isolation guard** fails any PR that touches
  `sequencer/mac/` *and* `src/`, `web/`, `knulli/` or the other workflows.
  Shared-core changes need their own PR.
- macOS CI timing is report-only (`LATENESS=report`): the runner VM's sleeps
  stall up to 200 ms, so don't treat its lateness numbers as real.
- GitHub artifacts drop the execute bit, so the Knulli zip is shipped
  *inside* the artifact zip.
- Pages can cache about 10 minutes; the browser header shows a BUILD
  date/commit stamp so you can tell which version is loaded.

### How Roy installs a handheld build (no SSH)

Give him the direct run link, e.g.
`https://github.com/r7819smith-oss/slowmorph/actions/runs/<RUN_ID>`, then:

1. On the Mac, open the link, scroll to **Artifacts**, download
   **genvolve-knulli-aarch64**.
2. Unzip it, then unzip the `genvolve-knulli-aarch64.zip` inside. You get
   `GENVOLVE.sh`, `SHOW-BUTTONS.sh`, `USB-MIDI-CHECK.sh` and a `genvolve`
   folder.
3. Switch the handheld off and put its SD card in the Mac (or open the
   handheld's **SHARE** over the network).
4. Copy all four into `roms/ports/`, choosing **Replace**. Saved work
   (`seq4h.pat`, songs, `seq4h.midi`) is not in the zip, so it is kept. If
   he ever edited `genvolve/seq4h.input`, replace it too: an old one
   overrides new button codes.
5. Put the card back, switch on, Start > **Game settings > Update game
   lists**. GENVOLVE, SHOW-BUTTONS and USB-MIDI-CHECK are under **Ports**.

Logs: `roms/ports/genvolve/genvolve.log` and `usb-midi-check.log`, read on
the Mac in TextEdit after quitting (Select + Start). Full text: NOTES.md
"Test checklist".

### Mac mini install

The Mac mini (Intel, Monterey) can't run the Claude/Codex desktop app, so CI
builds the app and Roy copies it across. Steps are in `mac/README.md`:
download `genvolve-live-mac-intel`, unzip, double-click
`Play-Genvolve.command` (lists MIDI devices, clears quarantine, plays the demo).

---

## 5. Architecture and file formats (summary)

Full detail: DEVELOPER_GUIDE sections 3-7.

- One `Seq` struct (`src/engine.h`), advanced by `seq_tick()` at **96 PPQN**
  (24 ticks per 1/16 step, 384 per bar). MIDI out goes through a `SeqSend`
  callback. Clock out every 4 ticks (24 PPQN).
- All randomness goes through `seq_rand()` (deterministic xorshift in the
  `Seq`), which makes seeds and the offline renderer repeatable. Never call
  `rand()`.
- Handheld: `player.c` real-time thread (`clock_nanosleep`, skips rather
  than bursts if >50 ms late) holds a mutex; `ui.c` must hold
  `player_lock()` to touch the `Seq`, and never do file I/O while holding it.
- Generators, styles, evolution, transforms, harmony: `src/gen.c`. Drums,
  kits and DRUM MAP presets: `src/drum.c`. Modulation/MIDI in: `src/mod.c`.
  PERFORM/ARRANGE/RECORD: `src/live.c` (UI in `src/ui_live.c`, which is
  `#include`d by `ui.c`).
- Every generator/evolution/transform must respect all locks (step, drum
  step, drum lane, track).

### Files on the device (next to the binary in `roms/ports/genvolve/`)

| File | What |
|---|---|
| `seq4h.pat` | the current set. Plain text, first line `seq4h 1`, one tagged record per line (tag table in DEVELOPER_GUIDE section 5). Autosaved 2 s after an edit, every minute while playing and on quit, via tmp + fsync + rename |
| `seq4h-songN.pat` | saved songs (same format + `name` line) |
| `seq4h.midi` | chosen MIDI port, then `out CLOCK START/STOP DEVICE PORT` per output |
| `seq4h.input` | button map overrides (`SOURCE CODE BUTTON` lines) |
| `genvolve.log` | log: start, battery, USB devices, MIDI status |

The browser uses the same pattern format for SAVE/OPEN, its localStorage
autosave (`genvolve.pat`), share links (`#set=z` + deflate + base64url) and
its library.

**Compatibility rules (do not break):** never change what an existing line
means; add a new tag or a trailing field; `seq_load` ignores unknown lines;
write optional lines only when not default; range-check and clamp
everything on load; keep the version line `seq4h 1`. Check a tag is unused
before taking it (`ar` is ARRANGE's, so ratchets use `r`, `sr`, `atr`,
`dhr`...). Enum values that are saved (generators, styles, `wr` instrument
numbers DRUMS 1 ... TEXTURE 10) are append-only.

---

## 6. Testing approach

| Level | How |
|---|---|
| Unit | `make test` (one `tests/test_*.c` per area; add new binaries to the Makefile `test:` and `clean:` targets) |
| Sanitizers | `make test-asan` |
| Harness | `make check`: runs the real binary headless (`SDL_VIDEODRIVER=dummy`), captures MIDI (`--midi capture:FILE`), checks it with `tools/midicheck.py` (channels, hung notes, timing, clock rate; `--offset`/`--min-offset` for off-grid work), SIGKILL persistence, ~two dozen screenshots via `--keys` |
| Soak | `seq4h-render` (`tools/render.c`) renders 256 bars of `tests/fixtures/evolve.pat`, exact and repeatable |
| Browser | `web/tests/test_web.mjs`, `browser_test.cjs`, `startup_test.cjs`, `soak_test.cjs` (headless Chromium with fake IAC ports) |
| Mac | `make -C mac test` (live host must send exactly what `seq4h-render` sends) |
| **Hardware** | Roy runs Markdown test sheets on the device: `tests/hardware-sheet-*.md`, `mac/hardware-sheets/*.md`. Results go into the NOTES.md results table |

The combined handheld sheet `tests/hardware-sheet-all.md` (94 tests in 12
parts, everything from PR 29 to PR 43) is generated by
`tools/testsheet/make_sheet.py` from `tools/testsheet/tests.py`; edit
`tests.py`, not the Markdown. Roy ticked it on his phone in a Claude
artifact page ("Genvolve test sheet"), which Codex can't read: ask Roy to
paste his results (the page has a **Copy results** button).

---

## 7. Status and open items (as of 10 December 2026)

### Hardware-tested and working (handheld)

Builds #68, #124 and #133 passed Roy's sheets in full (#133: 20/20).
Working on hardware: USB MIDI to the FM1, clock and start/stop, button
codes, M menu, styles, generators, evolution, 32 steps, slots and chaining,
autosave, mute/solo, hold bars, offsets, shuffle/spread, battery %, piano
roll, drum grid with the Felucca drum map, MIDI OUTPUT page, device presets
(incl. his Blackbox 2 909 map), a 30-minute run.

### Built but not yet confirmed on hardware

Everything in `tests/hardware-sheet-all.md` that Roy hasn't reported:
per-track styles (PR 29), drum lane mute/solo (D4), song save (D5), track box
and shortcuts (D6, including the unverified **stick axis numbers**),
polyphony, clock options (D7), **the rename to Genvolve (D8)**, modulation
and MIDI IN/learn (D9), polymeter/Euclid (D10), tracks 5-8 (D11),
ratchets/conditions (D12), harmony (D13), navigation/undo (D14), and the
LIVE pages (PERFORM/ARRANGE/RECORD). Also never tested: a powered hub.
Check the NOTES.md results table first; ask Roy for any newer results.

### Browser edition

Live on Pages. PRs 45-78 added Ableton clock follow (PLL), piano roll,
instruments per track, EXPORT MIDI, genres, a tidied tab layout
(EDIT/TRACK/VARY/PERFORM/ARRANGE/SONG/MOD under an always-on grid, SETUP and
FILE menus), scene table, section repeats and transitions, CAPTURE. Roy's
Mac checklist is NOTES.md W1-W40; ports are IAC Driver Bus 1 (notes,
T1-T8 = ch 1-8) and Bus 2 (clock in). Ableton Link is impossible from a web
page (no UDP). Roy has Ableton Live 12 Suite.

### Mac Live edition

Brief: hardware-first Genvolve on a 2014 Intel Mac mini (macOS 12) with a
**Launchpad Pro MK3** (not a Launchpad X, despite the original brief) and a
**Launch Control XL mk3**, driving a Digitone (original, not II), then
Blackbox 2 and two FM1s. It must not change the handheld or browser
editions or their saves, must not depend on BIOME/SuperCollider, and must
run with no screen, network or phone.

- Done: M1.1 host + timing thread, M1.2 CoreMIDI out with hot-plug, M1.3
  per-track routing (`--routing FILE`, two FM1s on one channel kept apart),
  double-click launcher, M2.1 Launchpad Pro MK3 track view (column per
  track, bottom pad mutes, pads above meter notes).
- Roy's first Mac mini results (build a69ed63): sheet m1 tests 1-8 pass with
  an FM1 on **Loom-8** firmware (port name `LOOM-8 FM-1`). Test 9 (30 min)
  and timing lines still to come. He has no Digitone set up yet.
- Next: Roy runs `mac/hardware-sheets/m2-launchpad.md` (L8 collects the
  edge-button CC numbers, still unverified), then M2.2 Launch Control XL 3,
  then Generate/Evolve/Scenes pages. Routing is not saved by the app yet.
- Gotcha: never include CoreMIDI in a header `main.c` sees: MacTypes'
  `Style` clashes with `gen.h`'s `Style`.
- Port names on the Mac mini: `Launchpad Pro MK3 LPProMK3 MIDI/DIN/DAW`,
  `LCXL3 2 MIDI In/DAW In/To DIN Out/To DIN Out 2`.

### Ideas discussed, not built

Painting per-note chances for WEIGHTED; Program Change on pattern load; a
JANGADA drum-map preset (needs Roy to check Jangada's drum notes); device
presets for FM1 Open V14 / stock V16; Bluetooth MIDI (Felucca has none, and
the Knulli kernel lacks snd-seq, so unlikely). NOTES.md "Next steps" has the
list.

---

## 8. Hardware facts and gotchas

### Handheld (Anbernic RG40XX-V, Knulli)

- Roy's unit: Knulli on Batocera 42, kernel 4.9.170, one USB-C port.
  `/sys/devices/platform/soc/usbc0/otg_role` = `usb_host`. **Never read
  `usbc0/usb_host`: it blocks forever.**
- **Button codes are stock + 3** under Knulli (SDL joystick mode): vol- 1,
  vol+ 2, A 3, B 4, Y 5, X 6, L1 7, R1 8, Select 9, Start 10, M 11, stick
  press 12, L2 13, R2 14, D-pad = hat 0, stick = axes 0/1 (axes
  unverified). Check on the device with M > BUTTON CODES or the
  SHOW-BUTTONS Ports entry. An old `seq4h.input` overrides new defaults.
- Kernel may lack snd-seq, so the ALSA backend falls back to raw `hw:C,D,S`
  MIDI. USB MIDI driver works on Roy's unit.
- Battery % comes from Knulli's own `/tmp/battery.percent` (kernel capacity
  was badly wrong: 8% vs 38%), falling back to the kernel value.
- Build target: glibc 2.31 floor, only SDL functions from 2.0.5 or older,
  `-mcpu=cortex-a53`.

### FM1 / Felucca

- Felucca is class-compliant USB MIDI; MIDI IN default channels 1-4, one per
  FM1 track. **Set the FM1's clock source to USB** on its CLOCK page (tap
  HOME: HOME > MIXER > CLOCK); then its BPM follows Genvolve.
- The FM1's own sequencer also plays on Start; clear it with REC > CLEAR.
- Felucca's drum lane notes (from its firmware): 36 38 39 42 46 45 37 56
  (KICK SNARE CLAP HATCL HATOP TOM RIM BELL). Genvolve's drum track is T4 on
  channel 4 on the handheld, so **FM1 track 4 must be set to DRUM**. Felucca
  has no MIDI monitor.
- TRS MIDI into the FM1 needs a **Type A** adapter; Type B fails.
- A USB MIDI host box can never take the handheld directly (host to host).
  What works: generic USB MIDI cable (DIN OUT) > powered USB MIDI host box >
  USB > FM1 (the box powers the FM1).
- **Power:** the handheld charges the FM1 over USB and drains itself. There
  is no safe VBUS-off control on Knulli H700. Advice: charge the FM1 first,
  or use a powered hub/splitter.
- **Fluttering noise** on the FM1 audio with sparse tracks was a power
  problem: **gone with a USB splitter** (2026-11-21). Roy finds the direct
  USB link with a splitter much better than the MIDI hub chain.
- Unplugging while playing hangs a note until replug, then it clears
  (expected; `seq_reconnected` handles it).
- Alternative firmware: Jangada (Felucca fork) likely works unchanged (clock
  in GLO > GLOBAL CLK USB). Roy also uses Loom-8 on the Mac rig.

### Other devices

- **Blackbox 2** (preset BLACKBOX, Roy's 909 kit): KICK 36, SNARE 47, CL HAT
  39, OP HAT 44, CLAP 41, RIM 46, TOM 51, CRASH 42 (pads: bottom row 36-43,
  top row 44-51).
- Device presets on the handheld: FELUCCA, JANGADA, DIGITONE, BLACKBOX 2
  (M > DEVICE + CLOCK, per-output clock and start/stop on/off).

---

## 9. Working notes for Codex

- Before changing the engine or save format, read DEVELOPER_GUIDE sections 5
  and 10 (recipes for a new generator, style, saved setting, page, browser
  feature). The browser settings table (`web/genvolve_web.c`) mirrors the
  handheld row functions in `ui.c`: change both.
- Drum placement differs by edition: handheld styles put drums on **T4**;
  the browser NEW SET puts drums on **T1** and percussion on **T5**.
  `tools/starterpack/band.py` mirrors `gen.c`'s `style_band()`; change both.
- Links in NOTES.md and older PRs to `claude.ai/artifact/...` pages (test
  sheet, planning docs) are Claude artifacts Codex can't open; the repo
  copies (`tests/hardware-sheet-all.md`, `mac/PLAN.md`) hold the same content.
- PRs 1-85 on GitHub are the history: each PR body says what was built,
  why, and which checklist step tests it.
