# Genvolve developer guide

How Genvolve is built, how the pieces fit together, and how to add to it
without breaking the handheld, the browser version or anyone's saved files.

New here? Start with [HANDOVER.md](HANDOVER.md). For how to *use* Genvolve see [USER_GUIDE.md](USER_GUIDE.md); for every page
and button see [README.md](../README.md); for decisions, test results and
the hardware checklists see [NOTES.md](../NOTES.md). Keep NOTES.md up to date
with every change (it is the project's running record).

*Genvolve was called seq4h until November 2026. The source, the make targets,
header guards, the desktop binary (`./seq4h`) and the saved files
(`seq4h.pat`, `seq4h.midi`, `seq4h-songN.pat`, `seq4h.input`) still use that
name on purpose. Only the user-facing name, the Knulli package
(`GENVOLVE.sh`, `genvolve/genvolve`, `genvolve.log`) and the CI artifact
changed. Don't rename the files: old saves and older builds depend on them.*

---

## Contents

1. [The big picture](#1-the-big-picture)
2. [Repository map](#2-repository-map)
3. [The engine](#3-the-engine)
4. [Generators, styles and evolution](#4-generators-styles-and-evolution)
5. [The pattern file](#5-the-pattern-file)
6. [The handheld app](#6-the-handheld-app)
7. [The browser app](#7-the-browser-app)
8. [Building](#8-building)
9. [Testing](#9-testing)
10. [Recipes: adding things](#10-recipes-adding-things)
11. [Rules and conventions](#11-rules-and-conventions)
12. [Gotchas](#12-gotchas)

---

## 1. The big picture

```
 Core (pure C, no I/O, unit tested)
   engine.c  gen.c  drum.c  mod.c  live.c  history.c
   one Seq struct, seq_tick() once per tick, MIDI out via a SeqSend callback
        |
        +-- Handheld (Knulli, SDL2, ALSA)
        |     main.c       options, files, start-up, autosave
        |     player.c     timing thread, 96 PPQN, mutex
        |     ui.c         pages, rows, drawing, buttons (ui_live.c: LIVE pages)
        |     input.c      button mapping (seq4h.input)
        |     song.c device.c help.c battery.c usbinfo.c
        |     midi_alsa.c / midi_null.c / midi_capture.c
        |
        +-- Browser (WebAssembly, Web MIDI)
              web/genvolve_web.c   gv_* glue, P_* settings table
              web/core.js          loads the wasm, drains the MIDI queue
              web/clock.js         Ableton clock (PLL) or its own clock
              web/tick-worker.js   keeps time in a background tab
              web/app.js           the page: grid, roll, cards, tabs
              web/midifile.js  share.js  library.js
```

The core never touches a file descriptor, a clock or a screen. It owns one
`Seq` struct, advances it one tick at a time with `seq_tick()`, and sends MIDI
bytes through a callback (`SeqSend`). Everything else is a front end:

- **Handheld:** `player.c` runs a real-time thread that calls `seq_tick()`
  96 times per beat and hands the bytes to an ALSA backend. `ui.c` draws with
  SDL2 and edits the same `Seq` under the player's mutex.
- **Browser:** the same C files are compiled to WebAssembly. The page calls
  exported `gv_*` functions; MIDI bytes collect in a queue that `core.js`
  drains and sends with Web MIDI timestamps.

So a generator, a style, a save-file line or an engine behaviour is written
once and works in both. Only the *controls* differ (Roy's rule: the browser
does not copy the handheld's buttons; it uses menus, number boxes and faders).

---

## 2. Repository map

Everything lives in `sequencer/` of the `slowmorph` repo (the rest of the
repo is the SlowMorph browser app, which shares the GitHub Pages site).

| Path | What it is |
|---|---|
| `src/engine.c/.h` | tracks, steps, ticks, playback, slots, chains, save/load |
| `src/gen.c/.h` | scales, generators, evolution, transforms, styles, instrument recipes, harmony |
| `src/drum.c/.h` | drum tracks: lanes, DRUM MAP and presets, kits, drum evolution/morph/transforms |
| `src/mod.c/.h` | modulation: LFOs, CC destinations, MIDI input parser, monitor, learn |
| `src/live.c/.h` | PERFORM / ARRANGE / RECORD engine side: scenes, density, fills, sections, count-in, song length, start mark, scene launch |
| `src/history.c/.h` | undo history (pattern snapshots, 32 deep, merging) |
| `src/song.c/.h` | song files (`seq4h-songN.pat`): save, read, apply |
| `src/device.c/.h` | device presets and the per-output `seq4h.midi` file |
| `src/player.c/.h` | timing thread and lock (handheld) |
| `src/ui.c/.h`, `src/ui_live.c` | SDL2 interface and built-in 5x7 font; `ui_live.c` is `#include`d by `ui.c` |
| `src/help.c/.h` | text of the on-device HELP page, per page |
| `src/input.c/.h` | button mapping and `seq4h.input` |
| `src/battery.c`, `src/usbinfo.c` | sysfs readers for the header and the MIDI page |
| `src/midi.h`, `midi_alsa.c`, `midi_null.c`, `midi_capture.c` | MIDI backends: ALSA (sequencer or raw), none/logging, capture-to-file and tee |
| `src/main.c` | command line, file paths, start-up, autosave |
| `tests/test_*.c` | unit tests (one binary each) |
| `tests/harness.sh`, `tests/fixtures/` | hardware-free harness (`make check`) |
| `tests/hardware-sheet-*.md` | on-device test sheets for Roy |
| `tools/render.c` | offline renderer `seq4h-render` (soak tests) |
| `tools/midicheck.py`, `tools/shotcheck.py` | check MIDI captures and screenshots |
| `tools/testsheet/` | generator of the combined test sheet and its phone page |
| `tools/starterpack/` | generator of the Ableton starter pack doc |
| `knulli/` | `build.sh` + `Dockerfile` (aarch64 cross build), launchers `GENVOLVE.sh`, `SHOW-BUTTONS.sh`, `USB-MIDI-CHECK.sh`, button map `seq4h.input` |
| `web/` | browser version: `genvolve_web.c`, `app.js`, `core.js`, `clock.js`, `tick-worker.js`, `midifile.js`, `share.js`, `library.js`, `index.html`, `style.css`, `build.sh`, `tests/` |
| `docs/` | these guides and the Ableton starter pack |

CI workflows (in the repo's `.github/workflows/`):

| Workflow | What it runs |
|---|---|
| `sequencer-harness.yml` (*seq4h harness*) | `make test`, `make test-asan`, the harness, screenshots |
| `seq4h.yml` (*Genvolve aarch64 build*) | `knulli/build.sh`; uploads `genvolve-knulli-aarch64` |
| `genvolve-web.yml` (*Genvolve browser build*) | `web/build.sh` with clang-18, `test_web.mjs`, browser, startup and soak tests |
| `pages.yml` (*Publish browser app*) | publishes SlowMorph and `genvolve/` to GitHub Pages from `main` |

---

## 3. The engine

### Time

- `SEQ_PPQN` = 96 ticks per quarter note; `SEQ_TICKS_PER_STEP` = 24 (a step
  is a 1/16 at the default STEP RATE). A bar is 384 ticks.
- `seq_tick(Seq*)` processes one tick: clock out (every 4 ticks = 24 PPQN),
  bar-line work (evolve, chains, morph, harmony, rests, scenes, arrange,
  realign, key moves), then each track's steps, ratchets, note-offs, CC lane,
  and the modulation tick.
- Swing follows the shared 1/16 grid, not each track's own step number, so
  odd-length tracks swing correctly.
- Each track has a STEP RATE (`seq_rate_ticks`, 1/32 to a bar) and an
  `origin` tick, so tracks of different lengths and rates drift (polymeter)
  until REALIGN.
- `seq_rand()` is a deterministic xorshift in the `Seq`. Every random choice
  goes through it, which is what makes seeds, the start mark and the offline
  renderer repeatable. Don't call `rand()`.

### Data model (`engine.h`)

```
Seq
 ├─ bpm, swing, scale, root, style, clock_out, transport_out, harm, realign ...
 ├─ lane_note[8]               DRUM MAP, shared by all drum tracks
 ├─ track[8]: SeqTrack
 │    ├─ step[32]: SeqStep      on note vel gate prob lock hold nudge more[3] ratchet cond
 │    ├─ len, channel, mute, solo, rate, poly, type (NOTES/DRUMS), style, part, locked
 │    ├─ gen: GenSettings       type, p[4], base, span, state
 │    ├─ evo: EvolveSettings    every, amount, kinds, pull, min/max hits
 │    ├─ anchor[32], has_anchor
 │    ├─ slot[8]: SeqSlot       steps + drums + name (pattern slots, scenes use them)
 │    ├─ chain[], chain_len, chain_bars, chain_morph
 │    ├─ chord, swell, rest, shuffle, offgrid, harm_mode, cc lane
 │    ├─ drum: SeqDrums         vel/prob/rat/cond [8 lanes][32 steps]
 │    └─ running state (sounding notes, voices, ratchets, jitter ... not saved)
 ├─ mod: Mod                   4 LFOs, 16 destinations (mod.h)
 ├─ arr: Arrange               16 sections, scene table, sweep CC (song data)
 └─ live: Live                 count-in, song length, density, fills, queued scene/song (session data)
```

Comments in `engine.h` say which fields are saved and which are running
state; keep that up to date when you add one.

Rules the engine keeps:

- A drum track keeps its note steps and a note track keeps its lanes, so
  switching TYPE loses nothing.
- Chord notes (`SeqStep.more`) are stored as **scale degrees** relative to
  the step's note, so they follow transposes and evolution and stay in key.
- Locks: step `lock`, `drum_step_lock` (bit per step), `drum_lock` (bit per
  lane) and track `locked`. Every generator, evolution kind and transform
  must respect all of them; hand edits ignore them.
- MONO tracks cut the previous note; POLY tracks keep up to
  `SEQ_POLY_VOICES` notes ringing.
- `seq_panic()` and `seq_track_release()` must be able to silence anything
  the engine started. If you add a new way of sounding notes, make sure both
  release it.

### Threading (handheld)

`Player` owns the `Seq` and a `pthread_mutex_t`. The timing thread locks,
calls `seq_tick()`, unlocks, and sleeps to the next tick with
`clock_nanosleep(TIMER_ABSTIME)`; if it falls more than 50 ms behind it
skips rather than bursts. The UI must hold `player_lock()` whenever it reads
or changes the `Seq`. Keep work inside the lock short; never do file I/O or
drawing while holding it.

The browser has no threads: the page calls `gv_tick()` from its clock pump
(driven by `tick-worker.js`) and edits in between.

---

## 4. Generators, styles and evolution

All in `src/gen.c` (drums in `src/drum.c`).

- **Generators** (`GenType` in `gen.h`): `GENS[]` describes each one's name and
  up to 4 parameters (name, min, max, default). `gen_param_text()` turns a
  value into display text. `gen_apply()` holds the `switch` that writes a
  pattern; `gen_roll()` is what A/roll calls (it remembers state such as the
  TURING register and the CELLULAR generation in `GenSettings.state`).
- **Evolution:** `gen_evolve_bar()` runs once per bar per track when due;
  kinds are the `EVO_*` bits. Anchor pull, density limits and probability
  drift live here too. Drum evolution is in `drum.c`.
- **Transforms:** `gen_transform(s, t, op, amount)`; names in
  `gen_xform_name()`.
- **Styles** (`Style` enum): `STYLE_NAMES`, `STYLE_DEF` (generator defaults per
  style), `STYLE_SET` (tempo, scale, root, swing and four `TrackPreset` parts
  per style), `PART_NAMES`. Styles from `STYLE_FIRST_PROFILE` (DEEP HOUSE) on
  are built from a `PROFILE` row plus rhythm templates (`LEAD_TPL`,
  `SYNTH_TPL`, `SH_TEMPLATE`) by `ensure_styles()`.
- **Rhythm templates** (`apply_template`): one character per step: `r` root,
  `o` octave, `f` fifth, `t` third, `s` seventh, `n` ninth, `a` approach, `x`
  generator note, `g` ghost, `?` half the time, `-` tie, `.` rest, upper case
  accent, `|` alternatives.
- **Instruments** (browser INSTRUMENT, `ROLE_*`): `style_role_apply()` builds a
  track from (genre, instrument). `style_extra_role()` and `style_band()`
  decide what NEW SET puts on T5-T8 and where drums go (browser: drums on T1,
  perc on T5; the handheld still puts style drums on T4).
  `tools/starterpack/band.py` mirrors that table; change both together.
- **Drum kits:** `KIT[]` in `drum.c`, one `LanePart` per lane per kit, plus
  the DRUM MAP presets (FELUCCA, GM, BLACKBOX) and the Felucca sound table.
- **Harmony:** `HPROG[]` progressions, `gen_harm_bar()`, `gen_harm_note()`
  (applied as notes are sent; the pattern itself is unchanged).

---

## 5. The pattern file

`seq_save()` / `seq_load()` in `engine.c` (plus `mod_save/mod_load_line`,
`live_save/live_load_line`, `live_arr_save`). Plain text, one record per line,
first line `seq4h 1`. The same format is used for `seq4h.pat`, song files
(plus a `name` line), the browser's SAVE/OPEN, its localStorage autosave,
share links (deflated + base64url after `#set=z`) and library entries.

Compatibility rules (please keep them):

1. **Never change what an existing line means.** Add a new tag, or add a
   field at the end of a line that older readers ignore (as `ty` got lane
   mutes and `as` got repeats).
2. **Older builds must skip what they don't know.** `seq_load` ignores unknown
   lines, so a new feature costs nothing for old builds.
3. **Write optional lines only when not default** (`if (tr->poly) fprintf(...)`),
   so files stay small and diff-able.
4. **Loading must survive bad input:** range-check every index and clamp every
   value (see `clampi` everywhere in `seq_load`).
5. Keep the version line `seq4h 1`; bumping it would make old builds refuse
   the file.

Main tags (see `seq_save` for the full list):

| Tag | Holds |
|---|---|
| `bpm swing clock transport scale style` | song settings |
| `harm`, `realign` | HARMONY, REALIGN |
| `dmv`, `dm` | DRUM MAP version and lanes |
| `t` | track: channel, length, mute |
| `ts`, `ty`, `pc`, `sf`, `vo`, `hf`, `rt`, `tl` | style/part, type + drum lock/busy/lane mutes, chord/swell/rest, shuffle, POLY, FOLLOW, STEP RATE, track lock |
| `g`, `gs`, `e`, `ev` | generator, its state, evolve |
| `s`, `h`, `o`, `x`, `r` | step, hold, offset, chord notes, ratchet/cond |
| `a`, `ah`, `ao`, `ax`, `atr` | anchor steps |
| `sl`, `ss`, `sh`, `so`, `sx`, `sr`, `sn` | slots and slot names |
| `ch` | chain |
| `dh`, `dhr`, `dah`, `dsh`, ... , `dl`, `eu` | drum hits (live, anchor, slot), step locks, Euclid lanes |
| `ccl`, `ccv` | CC lane |
| `mo`, `lf`, `md` | modulation |
| `lv`, `lq`, `ld`, `lfa`, `lsl` | LIVE settings (live.c): record settings, switch bars, density, auto fill, scene launch |
| `as`, `ar`, `sm`, `aw` | arrange sections, arrange settings, scene table, sweep CC |
| `wr` | browser INSTRUMENT + style + own-generator flag (the handheld ignores it) |

`seq4h.midi` (device.c) is separate: line 1 the chosen port, then
`out CLOCK START/STOP DEVICE PORT` per output. `seq4h.input` is the button
map (input.c).

---

## 6. The handheld app

### Start-up and files (`main.c`)

Parses options, opens the MIDI backend, loads `seq4h.pat` (or the ambient set
on first run, or `--demo`), starts the player and the UI, autosaves (2 s after
an edit, every minute while playing, at quit) with tmp + fsync + rename so a
killed process never leaves a half file.

Useful options: `--midi NAME|list|none|capture:FILE`, `--capture FILE`,
`--midi-test`, `--demo`, `--autoplay`, `--headless SECS`, `--screenshot FILE`,
`--keys "Down,c,Right"`, `--show-input`, `--dump-input`, `--input FILE`,
`--pattern FILE`, `--songs DIR`, `--channel N`, `--no-clock`, `--bpm N`,
`--fullscreen`, `--verbose`.

### UI structure (`ui.c`)

- **Pages** are the `P_*` enum (`P_GRID, P_STEP, P_TRACK, P_GEN`, then the menu
  pages, the roll, drum grid, ALL STEPS, PERFORM/ARRANGE/RECORD) with display
  names in `PAGE_NAMES`.
- **List pages** follow one pattern: a `*_row_text(s, u, row, label, val)`
  function that fills the label and value of row N, and a
  `*_row_adjust(s, u, row, d, big)` that changes it by `d` (big = Y held).
  The GENERATE rows are the `GR_*` enum with `gen_row_text` / `gen_row_adjust`
  / `gen_action`; the main menu is `MENU_*` with `menu_row_text` /
  `menu_row_select`.
- **Other pages** have a `*_press(s, u, btn, dx, dy)` handler
  (`roll_press`, `drums_press`, `slots_press`, ...). `press()` routes buttons
  to the page and handles the global ones (Select combos, M tap/hold, jump
  panel, stick).
- **Undo:** wrap a pattern edit in `hist_begin(u)` ... `hist_end(u, label,
  key)`; repeated changes with the same key merge into one undo step.
- **Help:** every page's buttons are in `help.c` as `"BUTTON|WHAT IT DOES"`
  lines, looked up by page name. Update it when you change a control.
- **Drawing:** SDL2 rectangles and the built-in 5x7 font (`text()`), screen
  640x480. No other libraries.

### Input (`input.c`)

Raw SDL events become logical buttons (`up down left right a b x y l r l2 r2
select start menu` plus shortcuts like `roll`, `undo`, `prev`, `next`, `vup`,
`vdown`). Defaults are the Knulli codes (A = joy 3 ... R2 = joy 14, d-pad hat
0, stick axes 0/1) and a keyboard map for the desktop. `seq4h.input` overrides
single lines. Knulli runs in `mode joystick` because SDL's game-controller
layer can mistake the H700 pad for another controller.

### MIDI (`midi.h`)

A `Midi` has `send`, plus optional input for MODULATION's MIDI IN/LEARN.
`midi_alsa.c` prefers the ALSA sequencer and falls back to raw `hw:C,D,S`
devices; it reconnects when the device comes back (`seq_reconnected` keeps
playing in place). `midi_capture.c` writes timestamped bytes to a file (and
can tee alongside a real port).

---

## 7. The browser app

### Build

`web/build.sh` compiles `web/genvolve_web.c` plus `src/engine.c gen.c drum.c
mod.c live.c history.c` with `clang --target=wasm32-wasi`, **`-Werror`**, into
`web/dist/genvolve.wasm`, copies the page, and stamps every file as
`name?v=<commit>` plus a BUILD date/commit in the header, so a browser never
mixes old and new files.

### The glue (`genvolve_web.c`)

- One static `Seq S` and `History H`. The page calls exported `gv_*`
  functions (`EXPORT` = visibility default).
- **MIDI out:** `send_cb` appends `[len, bytes]` to `OUT[]`; `core.js` drains
  it after each tick (`gv_out`, `gv_outn`, `gv_out_reset`).
- **Settings table:** every editable value has an id `P_*` (grouped SONG,
  TRACK, GEN, EVOLVE, STEP, MOD). Four functions serve all of them: `meta(id)`
  (kind NUM/CHOICE/TOGGLE, range, label, whether it applies now), a getter, a
  setter and a text function. The STEP/TRACK/GENERATE rows deliberately
  mirror `ui.c`'s row functions; **if you change a row in ui.c, change it
  here too.**
- Browser-only state lives here too: `ROLE`, `RSTYLE`, `GOWN` (instrument,
  its style, own generator), saved as `wr` lines.

### The page (`web/*.js`)

| File | Job |
|---|---|
| `core.js` | loads the wasm, wraps `gv_*`, drains MIDI, `seedOf()` |
| `clock.js` | two modes: *ableton* (each 0xF8 = 4 ticks, PLL on arrival times, 50 ms lookahead, at most 2 clocks ahead, lost-clock stop after 1 s, SPP/Continue) and *internal* (own tempo, optional clock out) |
| `tick-worker.js` | a worker timer so timing keeps going in a background tab |
| `app.js` | everything on screen: grid, roll, drum lanes, `CARDS` (which `P_*` items each card shows and on which tab), `HELP` hover texts, tabs (`VIEWS`), menus, ports, keyboard, A/B, scenes, arrange |
| `midifile.js` | EXPORT MIDI: renders on a spare core from bar 1, writes type-1 .mid and zips |
| `share.js` | share links (`#set=z...`) |
| `library.js` | saved sets in localStorage |

Storage keys: `genvolve.pat` (autosave), `genvolve.prefs`, `genvolve.ab`,
`genvolve.library`, `genvolve.booting` / `genvolve.lastError` (safe start).

### Rules for the page

- Every new control gets a **hover help text** (`HELP` / `BUTTON_HELP` in
  `app.js`); Roy asked for this on every control.
- No handheld-style button emulation: menus, number boxes, faders, clicks.
- Edits go through `edit(fn)` so undo, autosave and redraw happen.
- Wrap event handlers in `guard()` so an exception is recorded, not fatal.
- Check the phone/tablet layout (`(pointer: coarse)` and narrow widths) still
  works.

---

## 8. Building

### Desktop (Linux)

```sh
cd sequencer
sudo apt install build-essential libsdl2-dev libasound2-dev
make            # ./seq4h
make test       # unit tests
make test-asan  # the main tests under ASan/UBSan
make check      # unit tests + the whole hardware-free harness, results in out/
./seq4h --midi none --demo --autoplay --verbose   # no hardware: print the MIDI
```

### Knulli (aarch64)

```sh
sequencer/knulli/build.sh     # needs only Docker
```

Cross-compiles in Ubuntu 20.04 (glibc 2.31 floor; only `GLIBC_2.17` symbols
are used), links the device's own SDL2 and ALSA dynamically, `-mcpu=cortex-a53`,
runs the unit tests natively and under qemu, draws a frame of the aarch64
binary, and writes `dist/genvolve` and `dist/genvolve-knulli-aarch64.zip`
(byte-for-byte reproducible). Only use SDL functions from 2.0.5 or older.

### Browser

```sh
sh web/build.sh                  # needs clang, lld, wasi-libc (+ libclang-rt-N-dev-wasm32)
cd web/dist && python3 -m http.server 8000   # open http://localhost:8000 in Chrome
```

On a Mac: `brew install llvm wasi-libc wasi-runtimes`, then
`CC=$(brew --prefix llvm)/bin/clang sh web/build.sh`.

---

## 9. Testing

| Level | Command | What it proves |
|---|---|---|
| Unit | `make test` | engine, generators, drums, harmony, rhythm, poly, locks, mod, live, songs, device, input, battery, usbinfo, history |
| Sanitizers | `make test-asan` | no memory errors or UB in the main paths |
| Harness | `make check` | the real binary: MIDI captured and checked by `tools/midicheck.py` (channels, hung notes, timing, clock rate), persistence after SIGKILL, ~two dozen screenshots via `--keys` + `SDL_VIDEODRIVER=dummy` |
| Soak | `seq4h-render` on `tests/fixtures/evolve.pat` | 256 bars of generators + evolution, exact and repeatable |
| Browser | `node web/tests/test_web.mjs` | core + clock with a fake Ableton clock, settings ranges, file round trip |
| Browser page | `web/tests/browser_test.cjs`, `startup_test.cjs`, `soak_test.cjs` | the page in headless Chromium with fake IAC ports |
| Hardware | `tests/hardware-sheet-*.md` | Roy's on-device tests (PASS/FAIL), results into NOTES.md |

Write a unit test for every engine change (one `tests/test_*.c` per area; add
new binaries to the `test:` and `clean:` targets in the Makefile). For UI
changes, add a screenshot case to the harness and look at the PNG. For
anything that needs the handheld or the FM1, add numbered steps to the NOTES
checklist and, when there are several, a test sheet (the combined sheet is
generated from `tools/testsheet/tests.py` by `make_sheet.py`).

Roy has no SSH on the handheld. Hardware steps must be things he can do on
the device or by copying files to the SD card. Ask for `genvolve.log` when
you need evidence.

---

## 10. Recipes: adding things

### A new generator

1. `gen.h`: add `GEN_NAME` before `GEN_COUNT` (at the end, so saved numbers
   don't shift).
2. `gen.c`: a `GENS[]` entry (name, parameter names/ranges/defaults), text
   for its parameters in `gen_param_text()`, a `case` in `gen_apply()` that
   writes `on/note/vel/gate/prob/hold` arrays (respect locks: the shared code
   after the switch only writes unlocked steps), a short name in
   `gen_short_name()`, and defaults per style in `STYLE_DEF` if they differ.
3. Tests in `tests/test_gen.c`: range, scale, locks, determinism with a seed.
4. It appears on the handheld GENERATE page and the browser GENERATE card by
   itself (both read the table). Add a hover text in `app.js` if the
   parameter names need explaining.
5. README generator table, USER_GUIDE table, NOTES entry and checklist.

### A new music style / genre

Add it to the `Style` enum (at the end), `STYLE_NAMES`, `STYLE_DEF`, and
either a `STYLE_SET` row with four parts or a `PROFILE` row (genres from
`STYLE_FIRST_PROFILE` on), `PART_NAMES`, a drum kit in `drum.c` (`KIT_*`,
`KIT[]`), `EXTRA[]` for the browser's T5-T8, and `LEAD_TPL` / `SYNTH_TPL`.
Update `tools/starterpack` (band.py, pack.py, presets.py) so the Ableton
sheet matches what NEW SET makes, then regenerate it. Test in
`tests/test_ambient.c` / `test_rhythm.c` style.

### A new saved setting (for example a per-track option)

1. Field in `SeqTrack` (or `Seq`) with a comment saying it is saved.
2. Default in `seq_init` / track reset; copy it where a track is copied
   (slots only hold patterns, songs hold everything).
3. Save line in `seq_save` (new tag, written only when not default), parse it
   in `seq_load` with range checks. Remember songs (`song.c`) use the same.
4. Use it in `seq_tick` or wherever it acts.
5. Handheld: a row in the right `*_row_text` / `*_row_adjust`, a line in
   `help.c` if it adds a button.
6. Browser: a `P_*` id with `meta`, get, set and text cases in
   `genvolve_web.c`, the item in the right `CARDS` entry, a `HELP` text.
7. Tests: round trip through save/load, behaviour, and an old file without
   the line still loads.
8. README, NOTES (decision + checklist step), user guide if it is something
   Roy will use.

### A new handheld page

Add a `P_*` page and its `PAGE_NAMES` entry, a draw function and a
`*_press` handler, route it in `press()`, give it a jump-panel tile
(`page_jump`) and/or a menu row (`MENU_*`), write its help lines in
`help.c`, and add a harness screenshot.

### A new browser feature

Prefer putting the logic in the shared core (a `gv_*` function calling
engine code) so the handheld gets it too, even if the handheld has no page
for it yet (several features work this way: CC lane, scene table, auto fill,
scene launch). Then the page control in `app.js`, its hover help, and a
check in `web/tests/test_web.mjs` or `browser_test.cjs`.

---

## 11. Rules and conventions

- **Scope:** Genvolve generates, edits and evolves note patterns. Sound
  design and effects belong to the instrument (the FM1). MIDI goes to Felucca
  on channels 1-4 (T1-T4) and 5-8 for a second instrument.
- **The handheld is the clock master** on hardware; in the browser Ableton is
  the clock by default, with GENVOLVE IS THE CLOCK as the other choice.
- **Controls are for navigation and editing**, not finger drumming. M opens
  the main menu.
- **On-screen text is upper case** and short; numbers shown to people start
  at 1 (T1, CH 1, SLOT 1).
- **Keep NOTES.md current:** what changed and why under the right section, a
  numbered hardware checklist step (D*n* for the handheld, W*n* for the
  browser), and update the README reference. Update these guides when a
  user-visible feature changes.
- **PRs:** one feature per PR, CI green before merging (Roy's standing policy
  is that Claude merges finished PRs once CI is green). Say in the PR which
  build/run Roy should install and which checklist step tests it.
- Comments in the code explain *why* and the units (ticks, steps, percent,
  scale degrees). Keep that style.

---

## 12. Gotchas

- `STYLE_PARTS` is 4 and fixed: T5-T8 pick parts of any style rather than
  having their own.
- Drum placement differs: handheld styles put drums on **T4**; the browser's
  NEW SET puts drums on **T1** and percussion on **T5**.
- Instrument numbers in `wr` lines are fixed (DRUMS 1, BASS 2, PADS 3, SYNTH
  4, LEAD 5, KEYS 6, ARP 7, STAB 8, PERC 9, TEXTURE 10). Only append.
- `ar` is ARRANGE's tag, so ratchet lines use `r`, `sr`, `atr` and `dhr`,
  `dshr`, `dahr`. Check a tag is unused before taking it.
- The browser build is `-Werror` under clang, the desktop build is gcc
  `-Wall -Wextra`: a warning that gcc lets through can break the web CI.
  Missing fields in table rows (for example a style row without its shape
  fields) are the usual cause.
- Drum hits have no per-hit offset; groove and offset features only change
  their velocity (swing still moves them).
- With `--channel N` (Felucca SEL mode) tracks share a channel, so two tracks
  playing the same note at once end each other's note.
- GitHub artifacts drop the execute bit, which is why the Knulli zip is
  shipped inside the artifact.
- GitHub Pages can cache for about 10 minutes; the BUILD stamp in the header
  tells you which version is loaded.
- Ableton Link cannot work from a web page (no UDP in browsers); MIDI clock
  on IAC Bus 2 does the job.
