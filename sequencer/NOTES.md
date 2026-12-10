# Genvolve (was seq4h) handoff notes

**10 December 2026: development moved from Claude to OpenAI Codex.** Start
with [docs/HANDOVER.md](docs/HANDOVER.md) (status, hardware facts, Roy's
rules, open items); `AGENTS.md` at the repo root points there. State at
handover: `main` at `8aa5601` (PR 85), no open PRs.

Use this to resume work in a new chat or a Claude Project. For usage start with
[docs/USER_GUIDE.md](docs/USER_GUIDE.md); for how the code is built and
extended, [docs/DEVELOPER_GUIDE.md](docs/DEVELOPER_GUIDE.md); for every control
see [README.md](README.md). The sequencer is on `main`. USB MIDI
work continues on `claude/project-thread-pro3ph`; generator/evolution work on
`claude/project-thread-rg0c0f` (PR #4).

## Goal

An eight-track MIDI note-pattern sequencer for an **Anbernic RG40XX-V** running
**Knulli**, driving an **M-VAVE FM1** running **Felucca** firmware (T1-T4 on
channels 1-4) and, on T5-T8 (channels 5-8), a second instrument. It is
inspired by [SEQ-4](https://github.com/devrvega/SEQ-4) but shares no code with
it. The focus is *generating and evolving note patterns*: writing and editing
by hand, generating in several ways, and letting patterns drift through
probability and chance. Effects, CCs and sound design are left to the FM1.

## Decisions made

- **Eight tracks, two GRID pages of four (Roy, 2026-11-21, option 2 of *Is 8
  tracks a good idea?*).** `SEQ_TRACKS` is 8, `SEQ_BANK` 4. The GRID shows
  T1-T4 or T5-T8: the cursor's track picks the page (Down past T4, R2 past
  T4, Up from T1 wraps to T8). Top right `T1-4 / T5-8` marks the page, with a
  dot per track of the hidden page that has notes. T5-T8 colours: pink,
  teal, lime, purple. Decisions made without asking:
  - T5-T8 start **empty, MANUAL, on channels 5-8**; every device preset puts
    them on 5-8 too, so device matching and FM1-only setups are unchanged.
  - Styles keep **4 parts** (`STYLE_PARTS` 4). `style_apply` (first run,
    tests) touches T1-T4 only. On M, MUSIC STYLE sets the T1-T4 rows, and a
    T5-T8 row only if that track is in use (notes, hits or a generator);
    empty T5-T8 rows default to KEEP. Any T row can take any part. An empty
    kept T5-T8 doesn't count as "kept" for the tempo/key rule. A style's
    FOLLOW source is moved into the track's own page (T7 TECHNO BASS
    follows T5); FOLLOW SOURCE goes 1-8; MELODIC ANSWER reads the track above.
  - **Save files**: no format change, lines just carry track numbers 4-7.
    Old 4-track files load with T5-T8 at their defaults; old builds drop
    T5-T8. **Modulation SEND TO** gained T5-T8, T5-T8 ALL and T1-T8 ALL; the
    file keeps the old numbers (0-3, 4 = T1-T4 ALL, 5-20 = CH 1-16) and adds
    21-24, 25, 26, so old files and old builds read T1-T4/CH destinations
    right. A group of more channels than the 4-CCs-a-tick budget (T1-T8)
    still goes out, in one burst at the start of a tick.
  - M menu now has 19 rows (T1-T8); everything below the T rows moved down 4.
    Harness key sequences were updated to match.
  - Panic/Stop send CC 120/123 on all 8 channels (one each).

- **Renamed to Genvolve** (Roy, 2026-11-21, from the build after main
  f2f57f2). What changed: the header and window title read GENVOLVE, the
  Ports launcher is `knulli/GENVOLVE.sh` with a `genvolve/` folder and a
  `genvolve` binary, the log is `genvolve/genvolve.log`, the ALSA client is
  `Genvolve`, the CI workflow is *Genvolve aarch64 build* and the artifact
  and zip are `genvolve-knulli-aarch64`. `GENVOLVE_MIDI` and
  `GENVOLVE_SHOW_INPUT` replace `SEQ4H_MIDI` / `SEQ4H_SHOW_INPUT` (the old
  names still work). What kept the old name, on purpose: the saved files
  (`seq4h.pat`, `seq4h.midi`, `seq4h-song1..8.pat`, `seq4h.input`) and the
  `seq4h 1` file header, so no saved work needs converting and older builds
  still read them; and the source, make targets (`make seq4h`,
  `seq4h-render`), header guards, `SEQ4H_*` test variables and the `seq4h:`
  log prefix, so parallel branches don't conflict. The GitHub repo stays
  `slowmorph`. On its first start `GENVOLVE.sh` copies `seq4h.pat`,
  `seq4h.midi` and `seq4h-song*.pat` from an old `seq4h/` folder next to it
  into `genvolve/`, never overwriting a file already there and leaving the
  old folder untouched. Roy's steps: README *Moving from seq4h* and
  checklist D8.
- **C, SDL2, ALSA sequencer.** The engine (`src/engine.c`, `src/gen.c`) is pure
  C with a send callback, so it is unit-tested on a normal machine. The ALSA
  sequencer backend was chosen because USB MIDI and BlueZ BLE-MIDI both show up
  as ALSA ports.
- **Timing:** a dedicated thread ticks at 96 PPQN using absolute
  `clock_nanosleep`. Measured 0.1 ms deviation on desktop Linux.
- **Controls are for navigation and editing only** (Roy, 2026-11-19: no
  finger drumming / live performance shortcuts). Four pages: GRID, STEP,
  TRACK, GENERATE. L1/R1 = page, L2/R2 = track, B = back to grid; list pages
  use up/down = row, left/right = value, hold Y = big step.
- **Mute and solo from the grid** (Roy, 2026-11-19, after testing build #68):
  pressing left from step 1 puts the grid cursor on the track label column
  (T1-T4). There A toggles mute, B toggles solo, up/down change track and
  right goes back to step 1. Only on the label does B mean solo; everywhere
  else B is still "back to grid". Several tracks can be soloed; while any
  track is soloed only soloed, unmuted tracks play, and notes held by tracks
  that go silent get a note-off at once (`seq_track_audible`,
  `release_silenced` in `src/engine.c`). Labels show an M badge (white) and
  an S badge (yellow); muted tracks are grey, tracks silenced by someone
  else's solo are dimmed. The TRACK page MUTE row shows the same state
  (`MUTED`, `OFF, SOLO`, `OFF, NOT SOLO`). **Mute is saved, solo is not**
  (decision made without asking): solo is a temporary listen, and a saved
  solo would make tracks seem broken the next time seq4h starts.
- **Track box X / Y / Select, track locks, ALL STEPS** (Roy, 2026-11-21:
  "a missed opportunity to assign something to X and Y" on the track label;
  he also wanted to lock steps or a whole track from generating, and a
  select-all to change velocity, gate, probability across a track). On the
  GRID's track label: **X** rolls that track when released; held for 500 ms
  it undoes the last roll instead (`label_x_*` in `src/ui.c`). **Y** toggles
  the track lock `SeqTrack.locked` (orange L badge, saved as `tl T 1`).
  `gen_roll`, `gen_apply`, `gen_evolve_bar`, `gen_transform` and the drum
  versions return early for a locked track, and `style_apply` keeps a locked
  track (NEW FROM STYLE and BLANK). Slot loads, chains and hand edits still
  work on it (decision made without asking: those are your own patterns,
  not generation). **Select** opens the ALL STEPS page (`P_ALLSTEPS`): VELOCITY,
  GATE, HOLD, OFFSET, PROBABILITY, STEP LOCKS (drums: VELOCITY, PROBABILITY,
  STEP LOCKS over every hit). Left/right is relative (`seq_all_adjust`,
  clamped), A sets every step to the average (`seq_all_set`), STEP LOCKS A
  locks all or clears all (`seq_all_lock_toggle`). It acts on locked steps
  too. **Drum step locks**: Y on the GRID on a drum track now locks the step
  for every lane (`SeqTrack.drum_step_lock`, a bit per step, saved as
  `dl T MASK`); drum roll, evolve, morph and transforms skip those steps, and
  REVERSE/SHIFT/ROTATE move hits only round the unlocked steps. Rotate and
  transpose on the track box were offered but not built (Roy can ask).
  Tests: `tests/test_lock.c`. Checklist D6.
- **Stick up/down, stick press and Select shortcuts** (Roy, 2026-11-21:
  "Up down for velocity, click for quick roll", Select shortcuts, "Select up
  and down on joystick could nudge tempo"). New buttons `vup` / `vdown`
  (`B_VUP`, `B_VDOWN`, default `axis 1-` / `axis 1+`, axis number unverified
  on the RG40XX-V) and `joy 12 roll`. `stick_vertical` in `src/ui.c`: ±4
  velocity on the GRID step, piano roll note or drum hit; on the track box
  every step; on a drum step or lane name every hit on it; on list pages
  the selected row as right/left. Stick press = `B_ROLL` on every page
  except while naming. `select_combo`: Select held + A roll, X undo, Y track
  lock, stick up/down BPM ±1. Select still opens the roll/drum grid only
  when released on its own (`sel_used`), Select+Start still quits. Menu
  pages (SLOTS, DRUM MAP, MIDI) keep their own Select. Hold-a-button + stick
  combos: not built, Roy worried they would get messy, and every face button
  already has a job on the GRID.
- **M opens a main menu** for session-wide settings (Roy, 2026-11-19; a
  music-style choice will go there, added by the pattern engine work). Under
  Knulli M is joy 11. Knulli also uses M for its hotkeys (M + another
  button). Add rows in `menu_row_*` in `src/ui.c`.
- **Button codes are shown on the device, no SSH** (2026-11-19): M > BUTTON
  CODES toggles a top-right readout (`JOY 10 = START`: raw code, then the
  seq4h button). The Ports entry `SHOW-BUTTONS.sh` starts seq4h with it on,
  for when M itself is wrong. Each press is also logged to `seq4h.log`.
- **Input** goes through `src/input.c`: a table from keyboard keys, raw
  joystick buttons/hats/axes and SDL game-controller buttons/axes to seq4h
  buttons and actions, overridable from `seq4h.input`. On Knulli the shipped
  file sets `mode joystick`, because H700 pads can carry a GUID that SDL
  matches to the wrong controller mapping (reported for the RG35XX SP).
- **Generators write into the step grid** (not a separate live mode), so every
  result is editable and the save file stays simple. Locked steps are never
  touched.
- **Evolution** runs at bar boundaries (every 1, 2, 4 or 8 bars). It can mutate
  pitch, rhythm and velocity, rotate the pattern, or re-run the generator.
- **Generators:** EUCLID, WALK, MARKOV (learns from the current phrase), CHAOS
  (logistic map), CELLULAR (advances a generation per roll), WEIGHTED,
  FOLLOW (another track's rhythm, plus interval/harmony), ARP (scale chords),
  TURING (looping shift register; state kept in `GenSettings.state`, advanced
  one loop per roll), MOTIF (short phrase developed by transpose/invert/retro).
  New generator types are appended to `GenType` so saved type numbers stay valid.
- **Evolution extras:** anchor + `pull` (drifted steps return to the anchor),
  `EVO_PROB` (probability drift, 10-100%), `min_hits`/`max_hits` (0 = no max).
  Order each bar: pull, then regen, then mutations, then rotate, then density.
  Rotate now rotates around locked steps instead of refusing when any is locked.
- **Transforms** (`gen_transform`): reverse, invert, transpose, shift, thin,
  fill, humanize. All skip locked steps and stay within the track length.
- **Scale snap:** `seq_set_scale(s, scale, root, snap)` moves notes into the
  new scale. The UI still sets `s->scale` directly; wiring it is pending.
- **32 steps, hold, slots, chains, styles:** `SEQ_STEPS` 32 (tracks start at
  16), `SeqStep.hold` ties a note over extra steps, 8 slots per track with a
  jump or morph chain advanced at bar boundaries (before evolution), and
  `Style` (AMBIENT default, TECHNO, MELODIC) which sets `gen_set_type`
  defaults; `style_apply` builds a full starting set and is used on first run.
  UI: GENERATE page rows (list scrolls; A does the row's action), HOLD on the
  STEP page, grid shows 16 steps at a time, MUSIC STYLE and NEW FROM STYLE in
  the M menu.
- **Techno and Melodic sets** (2026-11-19, tuned to match the ambient set):
  `TrackPreset` gained `shape` (a finishing pass, `style_shape()` in
  `src/gen.c`) and per-track generator parameters (`setp`/`p`). Shapes write
  accents, gates and chord-aware notes into every step, so a roll (which only
  changes on/off and notes) or evolution keeps the feel, and use locks to pin
  the core: techno's offbeat hats; melodic's bass roots on each chord change
  and the resting halves of the call (T3) and answer (T4). Techno: 128 BPM, A
  phrygian, kick EUCLID 4 (no evolution), hats EUCLID 4 rotate 2 plus ghosts
  (rhythm/chance/level drift), bass FOLLOW T1 GAPS with root/octave cells and a
  turnaround, stab TURING 16 (slow REGEN). Melodic: 100 BPM, D dorian, 32
  steps, a progression picked from `PROGS` (from a fresh start: Dm for a bar, then C;
  NEW FROM STYLE picks again), bass and arp are EUCLID with PITCH KEEP so rolls keep chord tones,
  call/answer are MOTIF. Ambient is untouched (a test pins its first-run
  pattern hash). The engine has no ratchets, so techno has none; adding them
  would be an engine change (step field, player, save format). Tests:
  `test_style_presets` in `tests/test_gen.c` (deterministic, in key, kick and
  hat positions, bass avoids the kick, arp and strong call notes on chord
  tones, answer copies the call's rhythm, all still true after 32 bars).
- **Per-track approach and manual tracks** (Roy, 2026-11-19): each track has its
  own generator; MANUAL (`GEN_NONE`) is the blank, write-it-yourself mode.
  Decisions made without asking: a manual track's evolution stays off unless
  turned on (evolving a hand-written pattern is allowed, just opt-in);
  `style_apply(..., keep_manual=1)` from the menu keeps MANUAL tracks that have
  notes and then also keeps scale/root; `XF_CLEAR` blanks a track; the grid
  shows `gen_short_name()` per track.
- **Save format** (still `seq4h 1`): new `gs` (generator state), `ev` (pull,
  min, max), `a`/`ah` (anchor step/hold), `h` (hold), `sl`/`ss`/`sh` (slots),
  `ch` (chain) and `style` lines. Old files load with neutral defaults;
  old binaries ignore the new lines.
  Deliberately not copied from SEQ-4: its matriceal multi-lane editor and its
  effects/CC features.
- **BLANK style** (Roy, 2026-11-19, after testing build #84): a fourth
  `Style`, `STYLE_BLANK` (appended, so saved style numbers stay valid).
  NEW FROM STYLE with BLANK clears all four tracks to MANUAL, 16 steps, every
  step off (notes preset to C2/C3/C4/C5 snapped into the scale, vel 100, gate
  50, prob 100), evolution off, no anchor, chain off, mute and solo off.
  Decisions made without asking: BLANK **keeps the current BPM, swing, scale,
  root and MIDI channels** (so a blank page fits whatever key you were in;
  set them on the TRACK/GENERATE pages), and **keeps stored slots** (they are
  your saved work; overwrite them with SAVE TO SLOT). keep_manual is ignored:
  BLANK is a full start-over. As a style for picking a generator, BLANK uses
  the table defaults like MELODIC.
- **Saving survives a kill** (Roy, 2026-11-19: after quit and relaunch the
  current pattern came back but the stored slots did not). The save format
  already held every slot, the chains, per-track generator and mute; the
  file was only written when `ui_run` returned normally. Most likely the
  process was being killed (Knulli/Batocera's exit hotkey on Ports kills the
  process; SDL turns SIGTERM into a normal quit, SIGKILL leaves no chance),
  so nothing was written, and because `seq_init` seeds the RNG with a fixed
  value the first-run ambient set looked like "the last pattern". Now: the
  UI autosaves two seconds after any button press and once a minute
  (`autosave()` in `src/ui.c`), only writing when the file contents changed,
  copying the state under the player lock and writing outside it so MIDI
  timing is untouched. Every write goes through `seq_save_file()`: write
  `seq4h.pat.tmp`, `fsync`, rename, so a power cut leaves the old or the new
  file, never half. `seq4h.log` gets `loaded ... (N stored slots)` at start,
  `autosaved ...` on the first autosave and `saved ...` at quit, so a log
  shows whether a save happened. Format unchanged (`seq4h 1`); old saves
  load as before. Tests: `test_save_all_slots` (all 32 slots, chains,
  generators, evolution, mutes; save-load-save is byte-identical; old file
  loads) and the harness `persist` section (real binary, slots stored by
  replayed keys, SIGKILL, then relaunch and quit gives the same file).
- **More ambient variety** (Roy, 2026-11-19, overnight list item 3). The
  AMBIENT style and its starting set are unchanged and stay the first-run
  default; everything new is opt-in or in the new DRONE style.
  - Generators `GEN_DRONE`, `GEN_DRIFT`, `GEN_BELL`, appended after MOTIF so
    saved type numbers stay valid (see README for what they do). They carry
    ambient-leaning defaults in the `GENS` table, and `style_defaults` only
    applies `STYLE_DEF` to EUCLID..MOTIF, so the other style threads never
    need rows for them. DRONE and DRIFT read their starting pitch from the
    track's current first note (like WALK), so no extra generator state is
    saved. `gen_apply` can now also set hold, gate and probability per step.
  - Playback colour on `SeqTrack`: `chord`, `swell`, `swell_depth`, `rest`
    (GENERATE rows CHORD, SWELL, SWELL DEPTH, RESTS, at the bottom of the
    list so earlier row positions and the harness key sequences stay put).
    They change what is sent, never the step grid. Chords are the only
    polyphony: the engine keeps the chord notes of the sounding note
    (`voice[]`) and of the last note (`last_voice[]`), so retrigger, stop,
    mute/solo and `seq_panic` release them all. Chord notes are sent at 80%
    velocity on the track's own channel. Decisions made without asking:
    chord intervals fall back to the other third/seventh or the nearest scale
    note when not in the scale; swell is a triangle offset a quarter period
    per track; a rest lasts 1-4 bars and is always followed by at least one
    played bar; rests let held notes ring out; the running rest is not saved
    and `seq_start` clears it.
  - Whether a Felucca track plays several notes at once: yes, when that FM1
    track's voice mode is POLY (EDIT > VOICE, `VCE`); see *Polyphonic
    tracks* below. Not yet checked by ear.
  - Evolution every 16, 32 or 64 bars (`SEQ_MAX_EVERY`), and AMOUNT moves
    in 1% steps below 10%.
  - `STYLE_DRONE` (appended after BLANK): A dorian, 66 BPM, DRONE bass with
    FIFTH (32 steps, regen every 32 bars), DRONE pad with TRIAD (28 steps,
    every 16), DRIFT (20 steps, every 16, rests 10%), BELL (27 steps, pitch
    and velocity drift every 4 bars, rests 15%), slow swells on the first
    three. It uses AMBIENT's generator defaults. Tune by ear.
  - Save format still `seq4h 1`: new `pc t chord swell depth rest` line per
    track. Old files load with all of it off; old binaries ignore the line
    and clamp an EVERY above 8 to 8.
  - Tests: `tests/test_ambient.c` (generators, chord notes in every scale,
    chord playback and release, swell curve, rests, 64-bar evolution, save
    and load, AMBIENT unchanged, DRONE style for 1000 bars with no hung
    notes). Harness: 256-bar renders of the AMBIENT and DRONE starting sets
    (`seq4h-render --style NAME`; per-style colour in `STYLE_COLOUR`, so the TrackPreset rows are untouched; `midicheck.py --max-hold N` allows held
    notes, `--poly` for chords) and four DRONE screenshots.
- **Slot names and the SLOTS page** (Roy, 2026-11-19: "a simple way to name
  and pick saved slots from the M menu"). M > SLOTS lists the **current
  track's** 8 slots (slots and chains are per track, so a per-track list
  matches what CHAIN plays; L2/R2 switches track on the page). A load (undo
  with X on GENERATE), X save here, Y rename, Select opens a COPY TO /
  CLEAR SLOT / BACK panel. Decisions made without asking: a second press
  confirms only what loses work (X onto a full slot, copying onto a full
  slot, clearing); loading is immediate because it can be undone. Copy takes
  the name along; clear resets the name. Select was free (only Select+Start
  quits), so it opens the panel. Name editor: 8 characters from
  ` A-Z 0-9 -`, up/down letter, left/right move, X space, A keep, B cancel;
  Start still plays/stops and M cancels and closes the menu. Names live in
  `SeqSlot.name` ("" = default "SLOT n") and are saved as `sn T K NAME`
  lines (space as `_`), only for named slots, so the format stays
  `seq4h 1`: older builds skip the line, older files load with default
  names. The GENERATE page's SLOT row shows the name too. Tests:
  `test_slot_names` (names, trimming, copy, clear, save/load, old file),
  harness screenshots `slots-*` and a persist check that a rename made on
  the page is autosaved. Not yet tried on hardware.
- **Note-length bars and offsets** (Roy, 2026-11-20; items 1 and 2 of
  *Piano roll, drum grid, note lengths and offsets* below).
  - Grid: a held note is drawn as a bar through the steps it lasts for (in a
    dimmer track colour), ending part-way through the last step at its gate,
    or at the next note on the track, which cuts it off. It wraps round the
    pattern end as playback does. The "+N" label stays. The help line under
    the grid shows hold as `GATE 50 +2`.
  - Offset: `SeqStep.nudge`, -11..+11 engine ticks (24 ticks per step), set
    with the STEP page OFFSET row (shown as EARLY/LATE n% of a step; hold Y
    for 4 ticks at a time). A step plays at grid time + swing + offset, so a
    step is due either in its own 1/16 or, when early, in the one before
    (`seq_tick` checks the current and the next step each tick, and plays
    both if both are due). An early step 1 plays at Start the first time.
    Gate and hold count from where the note really starts. MIDI clock is
    unchanged. On the grid the block moves left or right inside its box.
  - Save: `o T STEP N`, `so T SLOT STEP N`, `ao T STEP N` after the step's
    line, written only for non-zero offsets; older builds skip them, older
    files load with no offsets; still `seq4h 1`.
  - Rolls reset offsets on unlocked steps (generators write whole steps);
    evolution, slots, undo and the anchor keep them.
  - Known limit: an early step 1 in a new bar is read just before the bar
    line, so on the bar where a chain moves to the next slot (or evolution
    changes step 1) it plays the old bar's step 1.
  - Tests: `test_nudge` (late, early, early first step, swing + offset, two
    steps due on one tick, gate from the real start, unchanged playback
    without offsets, save/load with slots and anchor, clamping); harness
    screenshots `step-offset` and `grid-hold-offset`.
- **Shuffle, never on grid, spread, EVO OFFSET** (Roy, 2026-11-20: "hihats
  on every 16th, none of them on the grid or in the same place").
  - Live shuffle: TRACK page `SHUFFLE` (0..11 ticks, `SeqTrack.shuffle`) and
    `NEVER ON GRID` (`SeqTrack.offgrid`, keeps notes >= `SEQ_OFFGRID_MIN` = 2
    ticks off the grid). Each step plays at a pre-drawn offset `jit[step]`
    (its OFFSET plus random +/-shuffle, clamped to +/-11); right after it
    plays, the offset for its next pass is drawn, so the early look-ahead
    always knows when a step is due. `played[step]` (1 + the 1/16 number it
    last played on) stops a step playing twice in one pass when the redraw
    moves it. Draws only use the RNG when shuffle or NEVER ON GRID is on, so
    patterns without them play exactly as before (ambient hash unchanged).
    Saved as `sf T SHUFFLE OFFGRID`, written only when set.
  - `XF_SPREAD` transform: deals every unlocked note an offset from a
    shuffled deck of -A..-2 and 2..A (BY = A ticks; below 2 means 11, the
    most), so no two notes share an offset until all are used (22 offsets
    at the most). `XF_GRID` ("ON GRID") sets unlocked offsets back to 0.
  - `EVO_OFFSET` (bit 64, `EVO_ALL` now 127; GENERATE row `EVO OFFSET`):
    moves a step's offset 1-3 ticks either way; with NEVER ON GRID it hops
    over the grid instead of landing on it. The GENERATE page has one more
    row, so the harness key sequences that walk past it gained a Down.
  - `tools/midicheck.py --offset N [--min-offset M]` accepts notes up to N
    ticks off the grid (still on an engine tick) and at least M off it; the
    harness renders `tests/fixtures/shuffle.pat` (shuffled never-on-grid
    hats and spread notes with EVO OFFSET) for 128 bars with it. Tests:
    `test_shuffle`; screenshots `track-shuffle`, `generate-spread`,
    `grid-after-spread`.
- **Piano roll and drum grid** (Roy, 2026-11-21: "lets sort the piano roll
  an drumpad"; items 3 and 4 of *Piano roll, drum grid, note lengths and
  offsets*).
  - Opening: Select on the GRID, acted on when Select is let go and only if
    no other button was pressed while it was held (`Ui.sel_used`), so
    Select+Start still quits. Opens `P_ROLL` on a note track and `P_DRUMS`
    on a drum track; B or Select goes back; L2/R2 switch track and pick the
    view that fits it; L1/R1 count from GRID. The GRID tab stays lit.
  - Piano roll: rows are the scale's notes (`gen_note_degree` /
    `gen_degree_note`), 14 at a time, scrolling to follow the cursor; root
    rows lighter. Bars are gate + hold long, cut at the next note on the
    track (no wrap drawn), shifted by OFFSET; off-scale notes outlined; chord
    notes faint. Controls as the roadmap: A note on/off, hold Y left/right
    length (quarters up to a step, then whole steps of HOLD), hold Y up/down
    moves the note a degree, hold X left/right offset, hold X up/down
    velocity. Y and X alone do nothing there. No save-file change.
  - Drum track: `SeqTrack.type` (TRACK page TYPE, row 1; the rows below
    moved down one, so harness key sequences for TRACK rows gained a Down)
    and `SeqDrums` (velocity 0 = no hit, and chance, per lane and step) in
    the track, its anchor and every slot. The note steps are kept while a
    track is a drum track and the other way round. The engine plays every
    lane hitting on a due step as a one-shot of `SEQ_DRUM_GATE` (12 ticks)
    on the lane's note, several at once on the channel; two lanes on the same
    note retrigger it. Drum steps use swing and live shuffle but no OFFSET
    (`draw_offset` uses 0 as the step's own offset). Per-lane lock
    (`drum_lock`), not per step.
  - DRUM MAP: `Seq.lane_note` / `lane_name`, one map for all drum tracks,
    GM defaults at first (36 38 42 46 39 37 45 49); now the FELUCCA preset
    (see the next entry). M > DRUM MAP: left/right changes a note and plays
    it, A plays it. `seq_audition` plays a note now and sends its
    note-off half a beat later from `seq_tick`, playing or stopped; the roll
    and drum grid also use it when a note or hit is placed while stopped.
  - Generator: DRUM KIT (`gen_drum_roll`, `src/drum.c`): per-style lane
    parts (hits per 16 steps from a start step, velocity and chance ranges,
    ghosts), scaled to the track length and BUSY (`drum_busy`, 0-100, 50 =
    as written). Three kits: ambient (also DRONE and BLANK), techno, melodic.
    `gen_roll`, `gen_evolve_bar`, `gen_transform`, `gen_set_anchor`, chain
    morph and `style_apply` hand drum tracks to `src/drum.c`. Evolution:
    RHYTHM moves one hit to a free neighbour (hit count kept), VELOCITY /
    PROB nudge hits, ROTATE, REGEN, anchor pull; min/max hits are not used
    on drums. Transforms INVERT, TRANSPOSE, SPREAD and ON GRID say "NOT FOR
    DRUM TRACKS". NEW FROM STYLE keeps the type and rolls a kit; BLANK
    empties the lanes. No style makes a drum track by itself, so the ambient
    set Roy likes plays exactly as before (ambient hash unchanged).
  - Save: `dm LANE NOTE NAME` (map), `ty T TYPE LOCKS BUSY`, and one line
    per hit: `dh T LANE STEP VEL PROB`, `dsh T SLOT ...`, `dah T ...`.
    Older builds skip them; older files load as note tracks with the GM map.
    Still `seq4h 1`.
  - Known limits: FOLLOW reads another track's note steps, not its drum
    lanes; on a drum track the main grid's A/X open the drum grid rather
    than editing in place.
  - Tests: `tests/test_drum.c` (two lanes at once, gates, chance 0, the map
    read live, stop and type switch release notes, shuffle never on grid,
    mute, save/load of type, lanes, locks, busy, slots, anchor and map, old
    files, lane names, techno kit, locked lanes, BUSY, RHYTHM keeps counts,
    anchor pull, REVERSE twice, styles, audition), also under ASan/UBSan;
    harness render `render-drums-128-bars` (`tests/fixtures/drums.pat`,
    `--poly`) and screenshots `roll-page`, `roll-edited`, `roll-track2`,
    `track-type-drums`, `grid-drums`, `step-drums`, `drums-page`,
    `drums-edited`, `drums-label`, `drum-map`, `drum-map-rename`.
- **Fixes from Roy's test of build #127** (2026-11-21: stepping between
  steps while editing, the length of new notes, and drums "mapping to the
  wrong sounds and limited in the midi notes").
  - Step navigation: new buttons `prev` / `next` (`B_PREV`, `B_NEXT`),
    default on the analog stick's x axis (`axis 0-` / `axis 0+`, pad LEFTX,
    keyboard `,` / `.`). They move the step on every editing page (grid,
    STEP, TRACK, GENERATE, piano roll, drum grid), wrapping at the track
    length. On the STEP page holding X + left/right does the same from any
    row, so it works even if the stick's axis number turns out different
    (BUTTON CODES shows it). R1 from the piano roll or drum grid goes to
    STEP, and B there goes back to where you came from (`Ui.step_back`).
  - Piano roll: Y + left/right also sets `Ui.roll_len` (start 1.00 step),
    and A on an empty step writes a note that long (gate, then HOLD). Shown
    as NEW NOTES: LEN on the info line. Not saved.
  - Felucca's drum map, from its firmware source
    (github.com/hugelton/Felucca, `eng_drum.c`): the DRUM engine designs its
    8 lanes on KICK 36, SNARE 38, CLAP 39, HAT CL 42, HAT OP 46, TOM 45,
    RIM 37, BELL 56 (`DRUM_LANE_NOTE`), and plays every note 35..81 as one
    of 11 sounds, pitched by some semitones (`DRUM_GM`); notes outside play
    as their octave of 36..47. seq4h's default had 7 of the 8 already, with
    CRASH 49 (a cymbal) instead of BELL 56. The new default is the FELUCCA
    preset; GM stays as a second preset. `DRUM_GM` is copied into
    `src/drum.c` (`seq_felucca_sound`, `seq_felucca_next_sound`).
  - So "wrong sounds" with the right notes most likely means the FM1 track
    on that channel is not on the DRUM engine (Felucca's MIDI IN CH1-4:
    channel n plays FM1 track n). DRUM MAP now says which channel the drums
    play on and that this FM1 track must use DRUM.
  - DRUM MAP page: rows show note, Felucca sound and semitones; hold Y +
    left/right jumps to the next Felucca sound; last row PRESET
    (FELUCCA/GM, A twice applies, "(IN USE)" when it matches); rename moved
    from Y to X (Y is now the hold modifier).
  - Save: a `dmv 2` line before the `dm` lines. A file with `dm` lines, no
    `dmv` and the untouched old GM map (saved by build #127) is moved to
    FELUCCA on load; a changed map is kept. Older builds skip `dmv`.
  - Tests: `test_drum` (`test_map`, `test_map_next`, `test_map_migrate`);
    screenshots `drum-map-next-sound`, `drum-map-preset`, `step-next-x`,
    `step-next-stick`, `roll-new-length`.
- **NEW FROM STYLE track by track, more styles, sparse ambient drums, roll
  locks** (Roy's feedback on build #133, 2026-11-21, PR 29):
  - The old NEW FROM STYLE silently kept MANUAL tracks with notes (that is
    the "one track stays, three are new" Roy saw). Now M has four rows T1-T4
    under MUSIC STYLE, each KEEP AS IT IS, BLANK, or a style's part; MUSIC
    STYLE sets all four. Parts are the style's own track presets
    (`STYLE_SET[style].t[part]`), so part 2 of TECHNO can go on track 3.
    `style_apply_tracks` (`src/gen.c`) does it; `style_apply(keep_manual)`
    still exists for the first run and the renderer.
  - Tempo rule (decision made without asking): when every track is replaced,
    MUSIC STYLE sets tempo, swing, scale and root; if any track is KEPT all
    four stay, so new parts fit what is kept and a BPM you set isn't lost.
  - Each track remembers its style and part (`SeqTrack.style`, `.part`,
    saved as `ts T STYLE PART`; files without it take the `style` line for
    every track). The track's style picks its generator defaults on GENERATE
    and its drum kit. Older builds skip the `ts` line.
  - New styles HIP HOP (88, G minor, swing 6), DRUM N BASS (172, A minor),
    HOUSE (124, F dorian, swing 2), TRIP HOP (80, D minor, swing 3), each
    with a drum part on T4 and its own kit. Kits now take written 16-step
    patterns with up to 3 variants per lane (`LanePart.pat` in `src/drum.c`),
    so boom bap and two-step are possible; BUSY below 50% drops off-beat
    hits. A DRUMS part on a note track (`SH_DRUM_NOTES`, `gen_drum_notes`)
    plays the kit's main hit per step as DRUM MAP notes; a roll there rolls
    a new kit pattern. New shape `SH_CHORD_ROOTS` puts notes on the chord
    roots of the progression (hip hop keys, house chords, with CHORD 7TH).
    Generator defaults: TRIP HOP as AMBIENT, DNB and HOUSE as TECHNO,
    HIP HOP as MELODIC.
  - Ambient "busier than at first": checked against build #68's code
    (commit 743e820). The four ambient note tracks are unchanged: same
    presets and generators, the first-run hash `AMBIENT_HASH` still matches,
    and over 50 seeds x 64 bars the note counts per bar are identical
    (2.2, 3.9, 5.3, 1.7). The difference is the drum track: with T4 a DRUM
    track, NEW FROM STYLE rolled the ambient kit, 5.3 hits a bar against
    1.7 notes for the old T4. The ambient kit is now about 1.8 a bar
    (kick most bars on the one, two soft closed hats, open hat, rim, tom
    and bell all at 10-45% chance, spread over the track's 23 steps so it
    drifts against the others); `test_ambient_kit_sparse` keeps it under 3.
    The other part of "busier" was the kept MANUAL track. FM1 sounds may
    still play a part.
  - Piano roll: Y pressed and let go on its own locks / unlocks the step
    under the cursor (Y with a direction is still length / move note).
    A locked note keeps its yellow corner; a locked step's column gets a
    dim yellow frame.
  - Tests: `test_style_tracks`, `test_new_styles`, `test_ambient_kit_sparse`
    (`tests/test_gen.c`); renders `render-hip-hop` etc.; screenshots
    `menu-mixed`, `grid-mixed`, `menu-hiphop`, `grid-hiphop`,
    `drums-hiphop`, `grid-dnb`, `roll-locked`.
- **Mute and solo on the drum grid** (2026-11-21, Roy: "a missed
  opportunity to be able to mute and solo on the drum grid as well as the
  grid"). Per drum lane, the same as the grid's track mute/solo (PR 10):
  left of step 1 puts the cursor on the lane name, **A mute, B solo**. The
  lane's audition moved from A to **X**; **Y** still locks. B on the lane
  name is solo, so Select (or right, then B) goes back to the grid.
  - Engine: `SeqTrack.drum_mute` and `drum_solo` (a bit per lane),
    `seq_lane_mute_toggle`, `seq_lane_solo_toggle`, `seq_lane_audible`.
    `play_drums` skips silent lanes; a toggle sends note-off for a lane
    that just went silent. Track mute/solo still apply on top. Generators,
    evolution and slots ignore mute/solo (a muted lane still evolves).
    BLANK clears both.
  - Save: `ty T TYPE LOCKS BUSY MUTES` (5th field; a track with lane mutes
    always writes the line). Lane solos are not saved, like track solos.
    Older files without the field load unmuted; older builds read the first
    four fields and ignore it.
  - Screen: grey M and yellow S badges under the lane name, silent lanes
    dim on the drum grid and in the drum track's row on the main grid.
  - Tests: `test_drum` `test_lane_mute_solo` (mute, solo, solo on a muted
    lane, hit released on mute, saved mutes, unsaved solos, old `ty` line);
    screenshots `drums-lane-mute`, `drums-lane-solo`.
- **Polyphonic tracks** (Roy, 2026-11-21: "the midi is set up for
  monophonic, tracks should also be able to be polyphonic").
  - **What Felucca accepts** (from its firmware source, github
    hugelton/Felucca at ca1db43, `firmware/src/core.h`, `voice.c`,
    `params.c`): each FM1 track has a voice mode `VCE` on EDIT > VOICE
    (knob 1): POLY, MONO, LEG (legato) or UNI (unison). Only POLY plays
    chords; MONO/LEG/UNI play one note. Presets marked mono load as LEG, so
    check it per sound. In POLY a track has up to 8 voices (`NVOICE`), fewer
    on some engines (FM6 6, VOICE 4, GRAIN 3, PHYS 3), and **all four tracks
    share one budget of 8 sounding voices**. When it is full, Felucca takes
    the oldest released voice, then extra UNISON voices, then the oldest held
    note of a POLY track that is not its lowest note (the bass is kept). The
    DRUM engine is always POLY (its lanes). MIDI IN plays every note it gets
    on a track's channel through the same allocator. So two 4-note chord
    tracks already fill the FM1; keep chords to 3 notes, or let pads ring on
    one track only, when other tracks play too.
  - **seq4h:** `SeqTrack.poly` (TRACK page, last row **VOICES**, so the
    other rows and the harness key sequences stay put). MONO is the default
    and plays exactly as before (one note at a time, the next cuts the last;
    the CHORD row's colour chord still stacks, as before). POLY plays a
    step's chord notes and lets every note ring for its own gate + hold over
    later notes, in a per-track voice table (`pv_note`/`pv_off`, 8 =
    `SEQ_POLY_VOICES`, matching Felucca): the same note again is
    note-off then note-on, and when 8 are sounding the one due to end first
    is released. Every release path (stop, mute/solo, VOICES change, channel
    change, TYPE change, panic on replug, rests let notes ring) empties the
    table, and a stop also sends CC123.
  - **Chord notes per step:** `SeqStep.more[3]` = up to 3 notes besides the
    step's own (4 in all, `SEQ_POLY`), stored as **scale degrees from the
    step's note** (not MIDI notes). Decided without asking: this way a chord
    moves with its note (NOTE row, piano roll Y + up/down, TRANSPOSE,
    evolution pitch, scale snap, a new scale) and always stays in the scale;
    INVERT turns chords over (offsets negated); CLEAR empties them; morph and
    the anchor pull carry them. All chord notes play at the step's velocity
    (CHORD-row notes stay at 80%). MONO keeps a step's chord notes but does
    not send them. Taking a step's own note out in the piano roll hands that
    role to its lowest chord note.
  - **Editing:** piano roll on a POLY track: A adds the cursor's pitch to the
    step's chord or takes it out (4 at most, "4 NOTES A STEP AT MOST"); MONO
    keeps the old A (move the note). STEP page: new last row **CHORD** sets
    a shape on the step (OFF/FIFTH/TRIAD/SUS2/SUS4/SEVENTH/OPEN, from
    `gen_chord_notes`), shows "n NOTES" for a hand-made chord, and lists the
    notes on the right. A chord edit on a MONO track switches it to POLY
    (and says so). Grid and roll: POLY notes are drawn ringing past the next
    note; white dots on a grid step = its chord notes; the info line shows
    "C3+2".
  - **Generators:** new `GEN_CHORDS` (appended after BELL): one chord every
    4/8/16/32 steps, root moving by a fourth/fifth/third/step with chance
    MOVE (smaller moves in 5-note scales), the inversion nearest the last
    chord (voice leading, kept in the track's range), RHYTHM
    HOLD/PULSE/STABS/SWAY; choosing it sets POLY. The other generators now
    write single notes (they clear unlocked steps' chord notes; lock a step
    to keep its chord). New transform **WRITE CHORD** (`XF_CHORD`, appended):
    the CHORD row's chord becomes each sounding step's own chord notes and
    the track goes POLY; with CHORD OFF it clears them. The CHORD row itself
    is unchanged, so the AMBIENT and DRONE sets sound as before.
  - **Save format** still `seq4h 1`: `vo T 1` for a POLY track, and
    `x T I a b c` / `ax T I a b c` / `sx T K I a b c` (chord degrees of a
    step, anchor step and slot step), written only when used, after their
    step line. Older builds skip these lines (the track plays MONO single
    notes); older files load as MONO with no chords.
  - Tests: `tests/test_poly.c` (chord helpers, MONO vs POLY playback and
    overlap, retrigger, the 8-voice cap, every release path, save/load
    round trip and old files, CHORDS generator and voice leading, WRITE
    CHORD/INVERT/CLEAR/morph, 1500 bars of the DRONE set all POLY with no
    note-on twice and nothing left sounding). Harness: a 256-bar render of
    `tests/fixtures/poly.pat` (`midicheck --poly`) and six screenshots
    (`track-voices-poly`, `step-chord`, `roll-chord`, `grid-chord`,
    `generate-chords`, `roll-chords-gen`).
- **Song save** (Roy, 2026-11-21: "a song save mode as well as the
  pattern/track save ... from the M menu but separate to the Slots, perhaps
  rename that pattern save and song save"). M > SLOTS is now **PATTERN
  SAVE** (same page, same keys) and **M > SONG SAVE** is new, right under
  it. A song is the **whole session**: all four tracks with their 8 pattern
  slots, names and chains, generator/evolve/colour settings, BPM, swing,
  scale, root, style, channels, mutes, track types and the DRUM MAP.
  8 songs, each its own file next to `seq4h.pat`: `seq4h-song1.pat` ...
  `seq4h-song8.pat`, in the same `seq4h 1` format plus a `name NAME` line
  (older builds skip it), so a song file can be copied over `seq4h.pat` on
  the Mac and the other way round. Written like the autosave: `.tmp`,
  fsync, rename. Installing a new zip does not touch them (not in the zip).
  Keys mirror PATTERN SAVE: A load, X save here, Y rename, Select opens COPY
  TO / CLEAR SONG / UNDO LOAD / BACK. Decisions made without asking:
  **loading takes a second A** (it replaces all four tracks); UNDO LOAD in
  the Select panel puts back the session from before the last load (once;
  pressing it again goes back to the song), kept in memory until quit.
  Loading while playing keeps playing in time: notes are released first,
  the tick position, play state and the MIDI clock setting stay (the FM1's
  clock does not restart); the new BPM applies at once. Solo is cleared.
  The live session (`seq4h.pat`) then autosaves as the loaded song, and the
  song file itself is only written by X, rename or copy. File work runs
  after the button press with the player unlocked, so the SD card never
  holds up MIDI. Code: `src/song.c` / `song.h`, page in `ui.c`
  (`songs_press`, `song_do`, `draw_songs_side`); tests in
  `tests/test_song.c` and the harness (`song-*` screenshots, persist
  checks). `--songs DIR` moves the song folder (screenshot mode has songs
  off unless it is given).
- **Channels:** tracks default to MIDI channels 1-4, which matches Felucca's
  default `MIDI IN: CH1-4` (channels 1-4 play tracks 1-4). `--channel N` puts
  all tracks on one channel (Felucca's SEL mode).
- **Device presets and clock options (2026-11-21, Roy approved).** M > DEVICE
  + CLOCK has a preset per instrument (FELUCCA, JANGADA, DIGITONE, BLACKBOX 2)
  that sets the four channels, the DRUM MAP, MIDI clock and Start/Stop, plus
  MIDI CLOCK and START/STOP rows. Clock and Start/Stop belong to the output:
  `seq4h.midi` keeps them, with the device, per port (`out CLOCK TRANSPORT
  DEVICE PORT` lines after the chosen-port line), so going back to a port
  brings its device back. See *Device presets and clock options* below.
  - Engine: `Seq.transport_out` split off `clock_out` (clock = 0xF8,
    transport = 0xFA/0xFC and the reconnect re-Start). `seq_set_sync`
    turns them on/off; Start/Stop turned on while playing sends Start at
    the next bar line. Pattern file: new `transport` line after `clock`;
    an old `clock 0` turns both off, as before.
  - `src/device.c`: preset table, `device_apply` / `device_match` /
    `device_guess` (from the port name), and the `seq4h.midi` reader and
    writer (`MidiConf`, up to 16 outputs, the oldest is dropped).
  - DRUM MAP gained a third preset, BLACKBOX: Roy's 909 kit on the Blackbox 2,
    lanes 36 47 39 44 41 46 51 42 named after its pads (BD 909, SD 909,
    CH 909, OH 909, CLAP 909, RIM 909, TOM MID, CRASH). Checked on the unit
    2026-11-21: its pads are 36-43 on the bottom row and 44-51 on the top row.
  - Mono/poly per device was left out: polyphony is being built in a
    parallel thread. Add a per-device voice default there if wanted.
  - Tests: `tests/test_device.c`; harness persist checks for a device kept
    per output and brought back at the next start; screenshots `device-*`.
- **Modulation (M > MODULATION, 2026-11-21, Roy's spec).** 4 LFOs and 16 CC
  destinations, a MIDI IN monitor and CC learn; three pages (LFO, CC DEST,
  MIDI IN) on one menu row, L1/R1 between them. See *Modulation and MIDI
  input* below for the model, the Felucca findings and the limits.
  Decisions made without asking:
  - **LOW and HIGH only** (no separate base/depth knobs): the CC moves
    between them; HIGH - LOW is the depth, MOVE RANGE shifts both. Every
    wave starts at LOW. OFF (destination or ALL MOD) just stops sending, so
    the parameter stays where it was (no jump back to a base value).
  - **Start/stop:** LFOs keep moving while stopped (the clock does too);
    WHEN STOPPED > PAUSES per LFO. Start restarts **synced** LFOs at their
    START PHASE so they line up with bar 1; FREE ones carry on. Synced
    phase is counted in engine ticks, so it never drifts from the bars.
  - **Traffic:** a CC only goes out when its value changes, at most every
    20 ms per destination (rounded up to whole ticks), at most 4 CCs per
    tick in all, round robin. CC 120-127 can't be chosen; 0/32/6/38/96-101
    show AVOID.
  - **Input** opens only while MIDI IN listens or a LEARN waits, and is
    closed otherwise; nothing received is ever sent on. LEARN ignores a CC
    that an ON destination sends itself (a device echoing MIDI back) and
    CC 120-127. A learned channel becomes that track (T1-T4) when a track
    uses it, else a fixed channel.
  - **SEND ONCE** for Felucca's own MIDI LEARN (the FM1 can't tell us a
    knob's CC, so we tell it ours).
  - New defaults: ALL MOD on, every destination off (so existing sessions
    sound the same), destinations 1-4 pre-set to CUTOFF on T1 (40-90), PAN
    on T2, DELAY on T3, REVERB on T4.
  - Velocity is not a destination (it is a note value); SWELL already does
    slow velocity changes.
  - Fixed on the way: M from M > DEVICE + CLOCK now closes the menu (it
    used to reopen the menu over the DEVICE page).
- **Live playing and recording (M > LIVE + RECORD, 2026-11-22 overnight,
  Roy's list items 2-5 and 10).** Engine in `src/live.c` (state in
  `Seq.live`), pages in `src/ui_live.c` (included by `ui.c`). Built in
  steps; on-device tests in `tests/hardware-sheet-live.md`.
  - **RECORD page:** COUNT-IN 0/1/2/4 bars sends MIDI clock but **no MIDI
    Start until the count-in ends**, so a DAW, the Blackbox or the FM1
    starts on bar 1 with us; the clock keeps its even spacing across the end
    of the count-in. CLICK plays a short note each beat (louder on beat 1)
    on the first drum track's closed hat (a lane named HAT with CL or CH, or CH 909,
    else lane 3), or C7 on T1 with no drum track. SONG LENGTH 1-999 bars
    stops on that bar line, counted from Start (after the count-in). STOP AT
    BAR END makes Start-while-playing wait for the bar line (header ENDING);
    a second press stops at once. SONG POSITION sends SPP 0 just before
    Start (off by default, in case a device misreads it). START FROM MARK
    puts a marked state back on every Start (every track's steps, drum
    lanes, length, slot, chain position, generator state and the random
    state), so evolving takes repeat exactly.
  - These settings belong to the **session**, not the song: one `lv` line
    in `seq4h.pat`; loading a song keeps them (`song_apply`). The mark
    itself is not saved.
  - Header: **IN n** (count-in beats to go), **ENDING**, and **BAR b.b**
    (/ length) under the play state. The grid playhead hides during the
    count-in.
  - **PERFORM page** (M > LIVE + RECORD opens it; L1/R1 to RECORD): one
    row per track (all 8), then ALL TRACKS, SCENE, SONG, SWITCH AT. A mute,
    B solo, left/right **DENSITY** (-100..+100), hold Y + left/right or the
    stick up/down the track's **EVOLVE** amount (raising it from OFF turns
    evolution on every 4 bars). ALL TRACKS: A mutes all (or unmutes all if
    any is muted), B clears solos.
  - **DENSITY** changes what plays, not the pattern: below 0 notes and hits
    drop out by chance (steps 1, 9, 17, 25 and kick lanes at half the
    chance); above 0, empty steps play a softer ghost of the track's last
    note before them (chance = DENSITY/2 %), and drum lanes that already
    play (not the kick) get soft ghost hits (DENSITY/3 %). Session setting,
    saved as `ld T N`; 0 leaves playback exactly as before.
  - **FILL** (hold X on a track row, or on ALL TRACKS for every track):
    lasts while X is held, nothing is saved, the pattern is not changed.
    A drum track keeps its hits, adds closed hats on every step and a snare
    roll over the second half of each bar rising from velocity 50 to 120
    (lanes found by name: SNARE / SD / SN, then CLAP; hats HAT+CL/CH or CH;
    else lanes 2 and 3); the kick stays as written. A note track plays every
    step (empty ones as a softer ghost of its last note) and lifts the last
    beat of each bar an octave: the "busier version" from Roy's list.
  - **Scenes** = slot k of every track (PATTERN SAVE slots), so no new data:
    X on the SCENE row stores every track into slot k (X twice if used), A
    switches. Tracks with an empty slot k, or a chain of 2+ slots, keep
    playing. **Queued switches** happen on the next bar line that is a
    multiple of SWITCH AT (1/2/4/8 bars from Start; saved as `lq`); stopped,
    they happen at once. The countdown shows on the row and in the header
    on every page (SCENE 3 IN 2 BARS ... IN 1). B cancels.
  - **ARRANGE page** (L1/R1 from PERFORM; Roy's item 5): up to 16
    sections, each a scene played for 1-64 bars (1 2 3 4 6 8 12 16 24 32 48
    64), with an optional fill in its last bar (DRUM FILL = drum tracks, or
    FILL ALL). ARRANGE ON makes Start begin at section 1 (its scene recalled
    before the first note); after the last section it LOOPs or STOPs on the
    bar line. Left/right bars, Y + left/right scene, X fill, A adds a copy
    below, Select removes, + ADD SECTION appends (next scene). The side
    shows a timeline coloured by scene with the playhead. It belongs to the
    **song** (`ar ON END N` + `as I SCENE BARS FILL` lines, saved with SONG
    SAVE); a queued song brings its own arrangement, from its section 1.
    Scene queue and SONG LENGTH still work on top (SONG LENGTH can cut an
    arrangement short). Turning ARRANGE on with no sections adds one (the
    current scene, 8 bars).
  - **Song queue:** A on the SONG row reads the song file (player unlocked)
    and hands it to the engine, which swaps it in at the switch bar with
    `song_apply` (in time, clock not restarted; the LIVE settings stay).
    Stopped, it loads at once. No UNDO LOAD for this path (SONG SAVE's own
    load still has it).
- **Polymeter and Euclidean rhythms (2026-11-21, Roy's list item 8).**
  Per-track LENGTH already gave polymeter at 1/16; this adds the rest:
  - **STEP RATE** (TRACK page, second-last row): how long the track's steps
    are: 1/32, 1/16T, 1/16 (default), 1/8T, 1/8, 1/4, 1/2, 1 BAR. Gate,
    hold and the playhead follow it; OFFSET stays in ticks.
    Swing applies to 1/32, 1/16 and 1/8 (scaled), not to triplets or slower.
    Evolve, chains, rests and swells still count whole bars. Saved as an
    `rt T RATE` line. It is a track setting, like the channel, so slots and
    chains don't change it.
  - **REALIGN ALL** (TRACK page, last row; one setting for all tracks): every
    1-64 bars, on the bar line, each track that is not on its step 1 jumps
    back to it, so odd lengths and rates meet again (a track already there is
    left alone, so a 16-step track never notices). **A** on the row does it
    now. Saved as `realign N`.
  - **Euclidean drum lanes** (GENERATE on a drum track, under BUSY: EUCLID
    LANE, HITS, ROTATE): a lane with HITS gets that many hits spread evenly
    over the track, written straight away and kept on every kit roll; the
    velocities and chances come from the style's kit for that lane, so the
    ambient kit stays soft and chancy. HITS OFF hands the lane back to the
    kit at the next roll. Lane locks and step locks are respected. Saved as
    `eu T LANE HITS ROT`.
  - **EUCLID transform** (GENERATE > TRANSFORM): the same notes in the same
    order spread evenly over the unlocked steps; BY turns the result. On a
    drum track each lane separately. The EUCLID generator (HITS, ROTATE) was
    already there for note tracks.
  - Not built: a per-track clock *multiplier* beyond 1/32, and odd rates
    such as 1/16 dotted (5/4 of a step does not divide a bar evenly).
- **Ratchets and trig conditions (2026-11-22, Roy's list item 7).**
  - **RATCHET** (STEP page, 2 up from STEP): x2 to x8 repeats inside the
    step, evenly spread over the step's length at the track's STEP RATE.
    Each repeat sounds for GATE % of its share; the last also gets the
    HOLD. Chance and condition are decided once for the whole step. A POLY
    step repeats its whole chord. A new note on the track, Stop, mute or a
    rest ends the repeats.
  - **CONDITION** (STEP page, 1 up from STEP): ALWAYS; A:B for B = 2..8
    (plays on pass A of every B passes of the track's own pattern, counted
    from Start or the REALIGN that last moved the track); FIRST; NOT FIRST;
    PRE / NOT PRE (whether the track's last A:B or FIRST step played).
    Probability still applies after the condition. Hold Y jumps 4.
  - **Drum hits** have their own ratchet and condition: on a drum track's
    STEP page, below the 8 lanes, `<LANE> RATCHET` and `<LANE> COND` edit
    the last lane row the cursor was on. Hits keep them when they move
    (shift, reverse, Euclid, evolve, morph); a hand-made new hit starts
    with none; a kit roll clears them only where a step loses its hit.
  - **Shown** as thin lines splitting the block (one per repeat) and a
    small cyan square (condition), on the GRID and the drum grid; the info
    lines read e.g. `X3 1:2`.
  - **Transforms RATCHET and VARY** (GENERATE > TRANSFORM): BY +n gives n
    notes (or hits) a ratchet (x2-x4, mostly x2) or a condition (mostly 1:2
    or 2:2, sometimes 1:3, 1:4, 3:4, NOT FIRST; never PRE, which needs a
    partner); -n takes n away; 0 clears them all.
  - **EVO RATCHET+COND** (new last EVO row, bit 128 of the `e` line's
    kinds): with the track's evolve amount as the chance each evolve bar,
    one note gains or loses a ratchet or condition (drums: per lane, at a
    quarter of the amount). Off by default; EVO_ALL now includes it.
  - Saved as `r T STEP RAT COND` (`sr`, `atr` for slots and anchor) and
    `dhr` / `dshr` / `dahr` after the drum hit lines. Older versions skip
    them; older files load with no ratchets or conditions.
  - Generators keep a step's ratchet and condition where they are, as they
    do its OFFSET: they belong to the step position.
- **Harmony and key changes (2026-11-22, Roy's list item 6).**
  - **HARMONY** (GENERATE, after RESTS; one setting for all tracks): OFF,
    I-IV, I-V, I-VI-IV-V, I-V-VI-IV, VI-IV-I-V, II-V-I-I, I-VII-VI-VII,
    I-III-IV-I, DRIFT. Chords are scale degrees of the current scale (so in
    a pentatonic scale they are built from its 5 notes). **BARS EACH**: 1,
    2 (default), 4 or 8 bars per chord, counted from Start. DRIFT picks a
    nearby chord at random at each change (I most, then IV, V, VI; never
    the same twice running). The current chord shows in the header.
  - **FOLLOWS** (per track, the row under BARS EACH): OFF, MOVE (the line
    moves up the scale by the chord's degree), CHORD TONES (each note to
    the nearest note of the chord's triad), ROOT (BASS) (each note becomes
    the chord's root, at or below where it was written). Applied as notes
    are sent, like CHORD and SWELL: the grid, slots and generators are
    unchanged, so turning HARMONY off gives the pattern back. A step's
    chord notes and the CHORD row follow the moved note. Drum tracks and
    note tracks that play a style's drum part never follow.
  - Defaults: every track MOVE (only heard once HARMONY is on); NEW FROM
    STYLE sets parts named BASS or SUB to ROOT and drum parts to OFF.
  - **KEY CHANGE** (was SNAP NOTES): KEEP NOTES, SNAP INTO KEY (as before),
    or **MOVE ALL (BAR)**: changing ROOT moves every note track's notes
    (live, anchor, slots, LOWEST NOTE) by the interval, the shorter way
    round; while playing it waits for the next bar line (the ROOT row reads
    `C TO D AT BAR`), stopped it is at once. A SCALE change in MOVE mode
    snaps, as SNAP does.
  - Saved as `harm PRESET BARS` and `hf T MODE` (only when not MOVE).
  - Not built: chord-aware *generation* (the generators still write in the
    scale; the progression is applied on playback), and a progression
    editor (presets only).
- **Quicker navigation, HELP and a multi-step undo (2026-11-22, Roy's list
  item 9).**
  - **M acts on release.** A tap opens / closes the main menu as before.
    Held for 300 ms (or with the d-pad pressed while held) it shows the
    **jump panel**: 18 tiles (GRID, STEP, TRACK, GENERATE, PIANO ROLL / DRUM
    GRID, ALL STEPS, MAIN MENU, PATTERNS, SONGS, DRUM MAP, MIDI OUT, DEVICE,
    MODULATION, PERFORM, ARRANGE, RECORD, HISTORY, HELP), 4 columns. D-pad
    picks, letting go of M goes there, A goes at once, B cancels, L2/R2
    changes the track. It starts on the page before this one, so a hold and
    let go flips between two pages. Decisions made without asking: hold
    time 300 ms; a page opened from the panel returns (B / M) like one
    opened from the menu; Start still plays/stops while M is held.
  - **HELP** (new menu row and tile): the controls of the page you came
    from, then EVERYWHERE. Text lives in `src/help.c`, keyed by page name;
    add a page there when you add one to the UI.
  - **Undo history** (`src/history.c`): before each button press the UI
    snapshots every track's pattern (steps incl. ratchet/condition, drum
    lanes incl. their ratchets/conditions, drum step locks, length, CHORD
    row, MONO/POLY); if the press changed it, the old snapshot goes on a
    32-deep history. Select + X undo, Select + B redo (new), and every old
    undo button (GENERATE X, hold X on the track box) now uses it.
    Repeats of the same change (same page, track, row/step and button kind
    within 1.5 s) merge into one entry; grid A toggles and rolls never
    merge. Entries are labelled (`ROLL T2`, `REVERSE T3`, `STEP S5 T1`,
    `VELOCITY S3 T1`). **M > UNDO HISTORY** lists them with NOW and the
    redo lines above it; A on a line goes back or forward to it.
    Decisions made without asking: settings (channel, mute, tempo,
    generator rows, harmony, modulation) are not in the history; evolution
    and chain changes made while playing are dropped by an undo (undo goes
    back to the pattern as it was before the edit); loading a song, or a
    song switch from PERFORM, clears the history; the history is not saved.
    Memory: about 7 KB per entry with 8 tracks, 0.5 MB in all.
  - Tests: `tests/test_history.c` (undo/redo, merging, depth, fields);
    harness screenshots `jump-*`, `help-*`, `undo-history*`, `grid-undo-*`.
    On-device: `tests/hardware-sheet-nav.md` (checklist D14).
- **Shrub was dropped** as the target firmware (it is single-channel and has no
  Bluetooth MIDI). Felucca is the target.

## State

Works and tested on desktop Linux:

- engine, generators, evolution, save/load (`make test`; `tests/test_engine.c`
  and `tests/test_gen.c`, also clean under ASan/UBSan)
- timing thread
- SDL2 UI, checked through headless screenshots (`--screenshot`, `--keys`)

**Not verified:**

- **USB host mode on the RG40XX-V's USB-C port**, and whether it powers the
  FM1. See *USB MIDI on the RG40XX-V* below for what is known and the test
  checklist.
- **The ALSA output against real hardware.** The build container had no
  sound devices, so the code compiles and falls back cleanly, nothing more.
- **Button codes on a Knulli unit, partly confirmed.** First hardware run
  (2026-11-19, Knulli on Batocera 42, kernel 4.9.170): seq4h ran from Ports
  and drove the FM1 over USB MIDI. The first defaults came from a stock
  firmware log (A=0 ... Start=7, L2/R2=10/11) and were wrong: L1 started
  playback and Start acted like L2. Knulli numbers the pad ("Deeplay-keys")
  3 higher: vol-=1 vol+=2 A=3 B=4 Y=5 X=6 L1=7 R1=8 Select=9 Start=10 M=11
  stick=12 L2=13 R2=14, D-pad hat 0 (the SDL mapping other Knulli ports such
  as m8c use for this pad). Those are now the defaults. Roy's press-by-press
  report on the old build fits this table for every button (A acted as X,
  B/Y as L1/R1, X as Select, L1 as Start, Start as L2, M as R2, L2 as M;
  R1, R2, Select and the stick did nothing). Confirm on the new build with
  M > BUTTON CODES.
- **Felucca's clock-source labels.** The wiki puts the clock source on the
  CLOCK page (tap HOME: HOME > MIXER > CLOCK) but does not name the options.
  Whether Felucca follows MIDI Start/Stop is not documented.
- Bluetooth: the Felucca wiki text lists only USB and TRS, so don't plan on it.
- **TRS MIDI into the FM1 not working yet** (2026-11-21): USB cable → DIN → host box → FM1 works; DIN → TRS adapter → FM1 doesn't, most likely a Type B adapter. See *USB MIDI cable to the FM1's TRS in*.
- `knulli/SEQ4H.sh` launcher works on Roy's RG40XX-V (2026-11-19). It is now
  `knulli/GENVOLVE.sh` (2026-11-21), not yet run on the device: checklist D8.

## Next steps (suggested order)

0. **Run the one combined sheet first (2026-11-26):** `tests/hardware-sheet-all.md`,
   94 tests in 12 parts covering everything built since build #133 (PR 29
   to PR 43) with the repeats taken out: install/rename (D8), per-track
   styles (PR 29), track box and shortcuts (D6), polyphony, song save (D5),
   clock (D7), modulation (D9), 8 tracks (D11), rhythm (D10, D12, D13),
   live (PERFORM/ARRANGE/RECORD), navigation (D14) and one restart check at
   the end. Roy ticks it on his phone in the artifact page **Genvolve test
   sheet** (https://claude.ai/artifact/WLukinfa4btXjXjGbyndCM): PASS / FAIL /
   SKIP and a comment per test, saved into the page as he goes (read it back
   with read_artifact), plus a Copy results button. Build to install: run 240,
   https://github.com/r7819smith-oss/slowmorph/actions/runs/44986135069
   (artifact genvolve-knulli-aarch64). The sheet and page are generated by
   `tools/testsheet/make_sheet.py` from `tools/testsheet/tests.py`. The older
   sheets below are kept for their longer explanations.
0. (Replaced by the sheet above.) Combined overnight sheet: `tests/hardware-sheet-overnight.md`
   (59 tests in four parts: A tracks 5-8, B polymeter / ratchets / harmony,
   C live and recording, D navigation and undo). It holds the four sheets
   below in one file.
0. Run `tests/hardware-sheet-8tracks.md` (checklist D11, 10 tests: page 2
   of tracks, T5-T8 on a second instrument, saves and songs).
0. Run `tests/hardware-sheet-live.md` (live playing and recording,
   M > LIVE + RECORD).
0. Run `tests/hardware-sheet-mod.md` (10 tests: modulation, MIDI IN, learn,
   teaching Felucca with SEND ONCE). Tests 6-8 settle what Felucca really
   sends back over USB.
1. Run the short sheet for PR 29 (`tests/hardware-sheet-pr29.md`: per-track
   NEW FROM STYLE, the new styles, the sparser ambient kit, roll locks), then
   add to the results table.
   Still open: a hub, the FM1 audio fluttering, checklist D3 (piano roll,
   drum grid, Felucca's drum notes) and D6 (polyphonic tracks).
2. If the Knulli kernel has no USB MIDI driver, build the modules (see below).
3. Check button codes (M > BUTTON CODES, or SHOW-BUTTONS in Ports) and
   fullscreen on the device; adjust `seq4h.input`.
4. Try the ambient starting set on the FM1 and tune `STYLE_SET` /
   `STYLE_DEF` in `src/gen.c` by ear (Roy's main style is ambient).
5. Features discussed but not built:
   - painting per-note chances for WEIGHTED, closer to SEQ-4's stochastic mode
   - Program Change on pattern load (Felucca loads a track's sound by preset
     number)
   - a song arrangement mode on top of slot chains (SONG SAVE keeps whole
     sessions, built 2026-11-21; playing songs one after another is not built)
   - a JANGADA preset on M > DRUM MAP (FELUCCA, GM and BLACKBOX are built),
     once Roy has checked Jangada's drum notes (D7 step 5)
   - device presets for FM1 Open V14 and stock V16, once their channels
     are known

## USB MIDI on the RG40XX-V

### What is known (researched 2026-11-19, not tested)

- **One USB-C port.** Reviews and Anbernic's spec page describe a single
  USB-C port for charging (5V/1.5A) and data; Anbernic lists "wired controller
  connection", which implies USB host on that port. The
  [m8c-rg35xx-knulli](https://github.com/jamesMcMeex/m8c-rg35xx-knulli) author
  reports driving a Dirtywave M8 (a USB device) from an RG40XXV under Knulli,
  so host mode on the port very likely works. Nobody reports whether the port
  supplies enough power for another device.
- **Charging and the FM1 share the port.** While the FM1 is plugged in, the
  handheld runs on battery unless a USB-C hub with power pass-through works
  on it (hit and miss on handhelds; test before relying on it).
- **The kernel may lack the USB MIDI driver.** In the 2024 Knulli H700 SDK
  (kernel 4.9.170, `linux-sunxi64-legacy.config`) `CONFIG_SND_USB_AUDIO` was
  not set, and the m8c port ships its own `snd-usb-audio.ko`,
  `snd-usbmidi-lib.ko` and `snd-hwdep.ko`. Newer Knulli builds may include
  them; the check script answers this. The ALSA sequencer (`snd-seq`) may be
  missing too.
- **Felucca** ([wiki](https://github.com/hugelton/Felucca/wiki)): USB is
  class-compliant MIDI in and out plus a USB audio input. `MENU > MIDI >
  MIDI IN` defaults to **CH1-4**, so channels 1-4 play tracks 1-4 (seq4h's
  default). The clock source is on the **CLOCK** page (tap HOME to cycle HOME,
  MIXER, CLOCK); the wiki says "clock from internal, USB or TRS". `MENU >
  SYSTEM > USB SERIAL` OFF makes it a plain audio + MIDI device. Program
  Change loads a track's sound (since 1.5.1). Response to Start/Stop is not
  documented. Stable line is 1.8.x (1.9.0 is a beta).

### Hardware results (Roy's RG40XX-V, 2026-11-19)

- Knulli on Batocera 42, kernel **4.9.170** (`#14 SMP PREEMPT Thu Dec 25
  12:29:54 CST 2025`), aarch64. Same kernel line as the 2024 H700 SDK, so
  `snd-usb-audio` may still be missing; the next check log answers it.
- `/sys/devices/platform/soc/usbc0/otg_role` reads **`usb_host`**: the USB-C
  port is already in host mode with nothing plugged in.
- The first `USB-MIDI-CHECK.sh` stopped right after that line. Its next read
  was `usbc0/usb_host`, a sunxi control attribute, which blocked (or the
  launcher killed the script) and nothing after it reached the log. v2 of the
  script (`script: USB-MIDI-CHECK v2` at the top of the log) no longer reads
  that file, puts every command under a time limit, has fallbacks for
  missing tools (`lsusb`, `zcat`, `aconnect`, `amidi`, `modprobe`), reads USB
  devices and interfaces from `/sys/bus/usb/devices`, and syncs the log after
  every section.

### Stopping the handheld charging the FM1 (researched 2026-11-19, not tested)

Roy doesn't want the RG40XX-V's battery spent charging the FM1 (the M-VAVE
FM-1 has its own 2000 mAh battery and takes power and data over one USB-C
port). Findings:

- **No supported switch.** The H700 Knulli kernel (4.9, sunxi USB) exposes no
  documented sysfs control to turn off the 5 V it puts out in host mode or to
  cap host current. `axp2202-usb/input_current_limit` is the *input* (charger)
  limit, not output. `otg_role` can't usefully be changed: writing it is
  blocked, and leaving host mode would stop MIDI anyway.
- **The only known hack is unsafe.** On the RG35XX SP (same SoC and PMIC), a
  Knulli user cut VBUS by clearing GPIO PI16 (`usb_drv_vbus`) through
  `/dev/mem` ([knulli-linux#112](https://github.com/knulli-cfw/knulli-linux/issues/112)).
  That is a raw register write, device-specific, unconfirmed on the
  RG40XX-V, and the OTG manager may switch it back. Not built, and no menu
  option: it could also stop the FM1 connecting at all, since many USB
  devices only enumerate when they see VBUS.
- **Practical options, safest first:**
  1. Charge the FM1 fully before a session. A full battery draws little, so
     the drain on the handheld is mostly the FM1 running, not charging.
  2. Use a **powered USB hub** (already the fallback): the hub's own supply
     feeds the FM1, and the handheld only talks data. Pick one that doesn't
     back-feed the host.
  3. A USB-C "data only"/power-blocker adapter would stop the charging, but
     the FM1 may then not connect; try only as an experiment.
- **Measuring it:** run `USB-MIDI-CHECK.sh` (v3 has a read-only *power*
  section: each power supply's status, current and voltage, any VBUS
  regulator, and what each USB device asks for in `bMaxPower`) with and
  without the FM1 plugged in. seq4h's battery lines in `seq4h.log` give the
  drain over a session; compare a run with the FM1 freshly charged against
  one where it was low.

### USB MIDI cable to the FM1's TRS in (Roy, 2026-11-21)

Goal: the FM1 runs on its own battery or charger, so the handheld stops
charging it. Roy has a generic USB MIDI cable (USB on one end, 5-pin DIN
plugs marked IN and OUT on the other) and a DIN to 3.5 mm TRS adapter.

**What happened (2026-11-21):**

- Handheld → powered "USB MIDI host" box: the box's host light stayed off and
  seq4h showed `MIDI: WAITING`. That can never work. The box is a USB *host*
  and so is the handheld, and two hosts can't talk to each other. A host box
  is for plugging USB MIDI *devices* (like the FM1) into DIN gear.
- Handheld → USB MIDI cable → DIN → TRS adapter → FM1 TRS MIDI in: no sound
  with either DIN plug.
- **Works:** handheld → USB MIDI cable → its DIN OUT plug → the host box's
  DIN in → host box USB → FM1. So seq4h does find the cable and sends through
  it, and the cable's OUT plug is the one that carries seq4h's MIDI. The host
  box powers the FM1, so the handheld no longer charges it. In this chain the
  FM1 gets MIDI over USB from the box, so **set Felucca's clock source back
  to USB** (HOME > MIXER > CLOCK).
- So the part that fails is DIN → TRS adapter → FM1. The FM-1's TRS in is
  **Type A** (the Roland/Arturia/Make Noise wiring). Users who tried both
  types report that Type B adapters (Korg/Akai/Novation) don't work
  ([Elektronauts](https://www.elektronauts.com/t/m-vave-fm-1/252170?page=7),
  [matrixsynth](https://www.matrixsynth.com/2026/10/how-to-hook-up-your-m-vave-fm-1-to.html)).
  Felucca's MIDI menu has no input-port setting (MIDI IN only picks channels:
  CH1-4 by default, or TRACK), so there is nothing in Felucca to switch on
  for TRS. **The most likely cause is a Type B adapter, or one that isn't
  for this direction.**

**Checks for the TRS route (no SSH):**

1. **The adapter must be Type A.** Look for "TRS-A", "Type A" or "Roland" on
   the adapter or its listing. "Type B", "Korg", "Akai" or "Novation" means
   it won't work with the FM1. If it's unmarked, assume it's the wrong type.
   An adapter that comes with Korg, Novation or Akai gear is Type B. With a
   multimeter: Type A has DIN pin 5 to the tip, pin 4 to the ring and pin 2
   to the sleeve. Type B has pins 4 and 5 swapped.
2. **The adapter must have a female DIN socket and a male 3.5 mm plug.** The
   cable's DIN plugs are male. A TRS-to-DIN adapter made for a synth's
   *output* (male DIN plug) won't fit without a DIN coupler.
3. **Use the cable's DIN plug marked OUT** (proven by the host-box chain). On
   some cheap cables the labels are swapped, so if OUT does nothing with a
   known Type A adapter, try IN.
4. **Use a 3-pole stereo 3.5 mm plug.** A 2-pole mono plug won't carry MIDI.
5. **On the FM1:** MENU > MIDI > MIDI IN = CH1-4 (seq4h's channels 1-4).
   Clock source = TRS when MIDI comes in on TRS, USB when it comes from the
   host box.
6. **In seq4h:** M > MIDI OUTPUT should list the cable (often
   `USB2.0-MIDI` or `USB MIDI Interface`), show it with `*`, and say
   `USB MIDI, DRIVER SND-USB-AUDIO` under USB DEVICES SEEN. The header then
   says `MIDI: OK`. If the FM1 and the cable are both plugged in (through a
   hub), pick the cable here with A. The choice is kept for the next start.
7. **In the log** (`/userdata/roms/ports/seq4h/seq4h.log`, readable from the
   SD card or Knulli's network share): `seq4h: USB devices seen` lists each
   device with its ID, name, `MIDI` or `not MIDI`, and the driver. It's
   written at start and whenever something is plugged in or out. The next
   line is `seq4h: MIDI connected to ...` or `MIDI WAITING FOR ...`.

If a known Type A adapter still gives nothing, a ready-made DIN-to-TRS-A
cable or a USB MIDI interface with a 3.5 mm TRS-A out removes the adapter
from the chain. The host-box chain works now and can stay the setup.

### M > MIDI OUTPUT page (2026-11-21)

Lists the MIDI output ports (ALSA sequencer ports, or raw MIDI devices when
the kernel has no sequencer, the same order seq4h connects in) with
**AUTO (first found)** at the top. A picks one: it sends all notes off to the
old port, connects to the new one, and saves the name to `seq4h.midi` next
to `seq4h.pat`. The next start uses that port unless `SEQ4H_MIDI` / `--midi`
names another. AUTO stores an empty line. `*` marks the port in use. The
right side shows the connection, the chosen port, every USB device from
`/sys/bus/usb/devices` (hub, USB MIDI and driver, or "not a USB MIDI
device"), and a hint: nothing detected, not MIDI class, no driver, no port
yet, or OK (then swap DIN plugs / Type A / channels). seq4h has never
filtered by device name, so `WAITING` always means Knulli shows no MIDI
output port at all. Screenshots
come from `tests/harness.sh screenshots` (`midi-*`, which uses fake USB and
`SEQ4H_TEST_PORTS`).

### Device presets and clock options (researched 2026-11-21, not tested on hardware yet)

What each preset sets, and why. Only Felucca has been tested with seq4h.

| Preset | Channels | DRUM MAP | Clock | Start/Stop | Source |
|---|---|---|---|---|---|
| FELUCCA | 1-4 | FELUCCA (36 38 42 46 39 37 45 56) | on | on | hardware-tested; firmware `eng_drum.c` |
| JANGADA | 1-4 | GM | on | on | Jangada README: GLO > GLOBAL CLK USB follows tempo, start, stop; track 4 SYNTH = ch 4. Its drum notes and drum channel are not published (Felucca's old README says drums on 10) |
| DIGITONE | 1-4 | GM | on | off | Digitone manual: MIDI CONFIG > CHANNELS has TRACK 1-4 CHANNEL and AUTO CHANNEL; SYNC has CLOCK RECEIVE; PORT CONFIG has INPUT FROM (DISABLED/MIDI/USB/MIDI+USB) and RECEIVE NOTES. The manual text read gives no default values, so channels 1-4 is the usual Elektron setting, to check on the unit |
| BLACKBOX 2 | 1-4 | BLACKBOX (909 kit: 36 47 39 44 41 46 51 42, from Roy's unit) | on | on | Blackbox 2 guide v1.1 (2026-10): four tracks, its included projects map track n to channel n, per-track MIDI In Chan; USB MIDI in on the PWR/DATA port (it does not send MIDI over USB). Pad notes 36-51 and following Start/Stop/Clock come from the original Blackbox manual (TOOLS > MIDI In, ClockSource) |

Choices:

- **Digitone Start/Stop off by default.** With it on, Start also plays the
  Digitone's own pattern, so notes would double up. Clock stays on so its
  LFOs and delays follow seq4h. Turn START/STOP on to run both.
- **Blackbox pad recording.** With Pad Rec on, notes 68 and up on a
  track's channel start a recording (guide p.46-47). Melodic seq4h tracks
  often go that high, so keep Pad Rec off.
- **Blackbox USB.** It receives MIDI on its PWR/DATA port as a USB device,
  so the handheld (host) should drive it directly like the FM1. Its MIDI
  HOST port is for controllers and cannot take the handheld (host to host).
- **Per output, not per pattern.** The device is a fact about the cable, so
  it lives in `seq4h.midi`; channels and the DRUM MAP stay in `seq4h.pat`
  as before. Choosing a port that has settings applies its device preset
  (channels and DRUM MAP too); a port with none keeps everything and, if
  its name looks like a known device (FM-1, Jangada, Digitone, Blackbox),
  shows a hint.
- Not built: mono/poly per device (the polyphony thread), FM1 Open V14 and
  stock V16 presets (their channels are not published; set channels by
  hand and save as CUSTOM), Program Change.

Sources: Blackbox 2 User Guide v1.1, 1010music.com (2026-10-10); 1010music
Blackbox User Manual 1.7 (manualslib, pp. 86-96); Elektron Digitone user
manual (manualslib pp. 60-62); Jangada README (github.com/zednaked/jangada).

### Code changes for this

- `src/midi_alsa.c` now **falls back to raw MIDI** (`/dev/snd/midiC*D*`) when
  the ALSA sequencer is missing, so only `snd-usb-audio` is needed.
  `--midi list` shows both kinds (`seq` and `raw` lines); `--midi` matches
  either name, e.g. `--midi FM` or `--midi hw:1,0,0`.
- **Hot-plug:** if the FM1 is not there at start, or is unplugged, seq4h keeps
  running, shows `MIDI: WAITING` in the header, and reconnects within about a
  second when it appears. On reconnect it sends a note-off for every held and
  last-played note, then All Sound Off (CC120) and All Notes Off (CC123) on
  each channel, so a note left hanging while unplugged stops. If playing, it
  keeps its position and re-sends Stop + Start at the next bar line, so the
  FM1's clock is back in phase without the pattern jumping back to step 1.
  (Roy's test, 2026-11-19: Start/Play/Stop worked; unplugging mid-play left
  the current note hanging, and replugging glitched before resyncing. The old
  code restarted from step 1 on reconnect and sent no CC120. Both fixed.)
- **Header status:** top right shows `MIDI: OK` (green) with the port name,
  `MIDI: WAITING` (yellow) with the name it looks for, or `MIDI: NONE`. Each
  connect and disconnect is written to `seq4h/seq4h.log` as
  `seq4h: MIDI connected to ...` / `seq4h: MIDI WAITING FOR ...`. (Roy's
  2026-11-19 photo showed no status; the header had stopped drawing it.)
- **Battery (2026-11-19, Roy asked):** the header shows `BAT 78%` between
  SWING and the play state, with `+` while the charger is in (status
  Charging or Full). Dim normally, amber below 20%, red below 10%; nothing is
  drawn if no battery is found (desktop). `src/battery.c` scans
  `/sys/class/power_supply/*/type` for `Battery` and reads `capacity` and
  `status` every 10 s on the UI thread, outside the player lock, with
  non-blocking opens, so a missing or slow file can't touch MIDI timing.
  `seq4h.log` gets a line at start, every hour, when the charger goes in or
  out, and at quit, e.g. `seq4h: 2026-11-19 21:00:05 battery 78%
  Discharging, 1h00m since start`; start and quit lines bracket the 30-minute
  test. `SEQ4H_POWER_SUPPLY_DIR` points it at a fake tree for tests
  (`tests/test_battery.c`, harness shot `bat17-grid`). Not yet checked on the
  RG40XX-V: the supply's name and whether Knulli reports `status`.
  **Fix (2026-11-19, Roy's report):** the first build showed `BAT 8%` while
  Knulli showed 38%. Knulli's number is not the kernel's `capacity`: its
  batteryplus daemon estimates it (by default from voltage) and writes it to
  `/tmp/battery.percent`. seq4h now shows that file's number when it exists,
  so it matches Knulli, and falls back to the kernel gauge. Both go in the
  log (`battery 38% Discharging (kernel gauge 8%)`), and at start seq4h logs
  every power supply (type, status, capacity, voltage_now, online) and the
  Knulli file. Caution: Knulli's voltage mode is reported to read high on
  other axp2202 devices ([knulli-linux#124](https://github.com/knulli-cfw/knulli-linux/issues/124)),
  so near empty trust the kernel gauge; `knulli-settings-set
  system.batteryplus.mode pmic` makes Knulli use the gauge too.
- **Clock master:** MIDI clock now runs continuously, also while stopped, so
  the FM1 follows seq4h's tempo before Start. Start/Stop as before.
- **`--midi-test`** plays C4, E4, G4, C5 on channels 1-4 in turn, then all four
  together, then sends All Notes Off and exits.
- `knulli/USB-MIDI-CHECK.sh`: a Ports-menu diagnostic that logs USB role,
  devices (with interface class and bound driver), kernel sound config,
  modules, ALSA cards, raw MIDI and sequencer ports to
  `seq4h/usb-midi-check.log`. Every section runs even if one fails, and the
  last line of a complete log is `--- end`.
- `knulli/SEQ4H.sh` logs to `seq4h/seq4h.log`, runs `modprobe` for the USB
  MIDI modules, and loads `.ko` files from `seq4h/modules/` if you add them.
- CI (`.github/workflows/seq4h.yml`) runs `knulli/build.sh` and uploads
  `seq4h-knulli-aarch64` (see *aarch64 build*).

### Test checklist

**For everything since build #133, use `tests/hardware-sheet-all.md`** (the
phone page *Genvolve test sheet* has the same tests with Pass/Fail buttons).
The D sections below are the per-feature lists it was built from.

Plain steps, no SSH needed. Everything is done on the handheld, the FM1 and
a Mac. Tick each box or write what happened. Steps that need SSH are in
*Appendix: advanced checks (SSH)* at the end, and are optional.

**How to install a new build**

1. On the Mac, open the repo on GitHub and click **Actions**.
2. On the left, click **Genvolve aarch64 build** (called **seq4h aarch64
   build** before 2026-11-21). Click the newest run with a green tick whose
   branch is **main**.
3. Scroll to **Artifacts** at the bottom and click
   **genvolve-knulli-aarch64** to download it.
4. Unzip it. Inside is another zip, `genvolve-knulli-aarch64.zip`. Unzip that
   one too. (Safari may already have done the first unzip for you.) You now
   have `GENVOLVE.sh`, `SHOW-BUTTONS.sh`, `USB-MIDI-CHECK.sh` and a
   `genvolve` folder. (Builds before the rename: `SEQ4H.sh` and `seq4h`.)
5. Switch the handheld off and put its SD card in the Mac, or open the
   handheld's **SHARE** over the network.
6. Copy all of those into `roms/ports/`. When the Mac asks, choose
   **Replace** for every file. Replacing the `genvolve` folder's files is
   fine: your saved patterns (`seq4h.pat`) are not in the zip, so they stay.
   If you once edited `genvolve/seq4h.input` yourself, replace it anyway: an
   old one overrides the new button codes.
   **First Genvolve build only:** also delete the old `SEQ4H.sh` from
   `roms/ports/`, and keep the old `seq4h` folder until checklist D8 passes:
   Genvolve copies your saved work out of it on its first start.
7. Eject the card, put it back and switch the handheld on.
8. On the handheld, press Start for the main menu, then **Game settings >
   Update game lists**. **GENVOLVE**, **SHOW-BUTTONS** and **USB-MIDI-CHECK**
   appear under **Ports**.

**How to read the logs on the Mac**

Genvolve writes `roms/ports/genvolve/genvolve.log`, and USB-MIDI-CHECK writes
`roms/ports/genvolve/usb-midi-check.log` (before the rename: the same files in
`roms/ports/seq4h/`, the log called `seq4h.log`). Quit Genvolve first (Select + Start),
then open the SD card or SHARE on the Mac and open the file in TextEdit.
The newest run is at the bottom; each seq4h run starts with a
`=== ... seq4h start` line.

**Before you start**

1. Charge the FM1 fully first. The handheld powers the FM1 over USB and
   will otherwise spend its own battery charging it (see *Stopping the
   handheld charging the FM1*).
2. On the FM1, clear its own pattern: **REC > CLEAR**. Otherwise the FM1's
   built-in sequencer plays along with seq4h when Start is sent.
3. On the FM1, set **MENU > MIDI > MIDI IN** to **CH1-4**.
4. On the FM1, tap **HOME** until the **CLOCK** page shows, and set the
   clock source to **USB**. From then on the FM1's BPM follows seq4h.
5. Connect the FM1 to the handheld with a USB-C to USB-C data cable.

**A. Connection**

1. [ ] Start **SEQ4H** from Ports. Top right shows **MIDI: OK** in green
   with the FM1's name.
2. [ ] The FM1's BPM shows seq4h's tempo before you press Start.
3. [ ] Unplug the FM1: the header shows **MIDI: WAITING** in yellow. Plug it
   back in: **MIDI: OK** again within about 2 seconds.

**B. Playing**

1. [ ] Press **Start**: the four tracks play on FM1 tracks 1-4.
2. [ ] Press **Start** again: everything stops, no note hangs.
3. [ ] On the **TRACK** page change BPM (hold Y for steps of 10): the FM1's
   BPM follows within a second.
4. [ ] Try 200 BPM or more with busy tracks: steps sound even.
5. [ ] On the grid, press left from step 1 to reach the track label. **A**
   mutes the track, **B** solos it. The FM1 track goes silent or alone.
6. [ ] Unplug the FM1 while playing, then plug it back in. A note may hang
   while it is unplugged; it stops when you plug back in, and playing
   carries on in time.

**C. Buttons and screen**

1. [ ] Press **M**, choose **BUTTON CODES**, press **A**. Press every
   button: the top right shows the code and what it does, e.g.
   `JOY 10 = START`. Compare with the table in README *Button mapping*.
   (If M itself does nothing, start **SHOW-BUTTONS** from Ports instead.)
2. [ ] Fullscreen fills the screen and text is readable.
3. [ ] L1/R1 change page, L2/R2 change track, B goes back to the grid.
4. [ ] A short press of M opens the main menu without a Knulli hotkey
   firing; M or B closes it.

**D. Patterns**

1. [ ] M > **MUSIC STYLE** and **NEW FROM STYLE** give a new set for that
   style. Try AMBIENT, TECHNO, MELODIC and BLANK.
2. [ ] On the **GENERATE** page each track can have its own generator,
   including **MANUAL**.
3. [ ] Steps 17-32 are reachable on the grid (it shows 16 at a time).
4. [ ] Save a pattern to a slot, load it again, and set a chain.
5. [ ] Quit with **Select + Start**, start SEQ4H again: the pattern and
   slots are still there. Also make an edit, wait 5 seconds and switch the
   handheld off without quitting: after restart the edit is still there
   (autosave).

**D2. Note lengths, offsets and shuffle (2026-11-20 builds)**

1. [ ] On the grid, put the cursor on a note, press X, go to HOLD and set
   +2. Back on the grid (B), a bar runs from that note across the next two
   steps. Add a note inside the bar: the bar now stops there.
2. [ ] On the STEP page set OFFSET to LATE 25% on one note and EARLY 25% on
   another. The blocks on the grid move right and left. Play: the late note
   lands just after the beat, the early one just before. The FM1's tempo
   doesn't change.
3. [ ] Quit and restart: the offsets and holds are still there.
4. [ ] Shuffle: put hats on every step of a track. On the TRACK page set
   SHUFFLE to UP TO 25% and NEVER ON GRID to ON. Play: the hats sound loose
   and never quite repeat. Set SHUFFLE back to OFF: still never on the beat,
   but steady.
5. [ ] Spread: on GENERATE pick TRANSFORM SPREAD and press A. The blocks on
   the grid move to different places. Turn on EVO OFFSET (and EVOLVE every
   2 bars): the groove drifts slowly. TRANSFORM ON GRID puts it back.

**D3. Piano roll, drum grid and drum notes (build after PR 25, 2026-11-21)**

1. [ ] **Drums on the right FM1 track.** On the FM1, pick the track you want
   for drums and set it to Felucca's **DRUM** engine. Remember its number:
   FM1 track 1 listens on MIDI channel 1, track 2 on channel 2, and so on.
   In seq4h go to the **TRACK** page, pick a track, set **TYPE** to
   **DRUMS** and **MIDI CHANNEL** to that FM1 track's number.
2. [ ] **Drum map.** Press **M**, go down to **DRUM MAP**, press **A**. The
   right side says "PLAYS ON Tn, MIDI CHANNEL c" and "FM1 TRACK c MUST USE
   THE DRUM ENGINE": check c is your FM1 drum track. Go down to the last
   row, **PRESET**: it should read FELUCCA (IN USE). If not, press **A**
   twice. Now press **A** on each lane: KICK, SNARE, HAT CL, HAT OP, CLAP,
   RIM, TOM, BELL should each play that sound.
3. [ ] **Choosing other sounds.** On a lane, hold **Y** and press right a
   few times: it jumps to the next Felucca sound each time (rim, snare,
   clap, hats, tom, cymbal, bell, clave, conga) and plays it. Plain
   left/right moves one note (the same sound higher or lower, shown as +2,
   -4 ...). **X** renames the lane.
4. [ ] **Piano roll, new note length.** On the grid, put the cursor on a
   note track and press **Select** on its own. Hold **Y** and press right
   until the yellow **NEW NOTES: LEN** reads 2.00. Press **A** on a few empty
   spots: each new note is 2 steps long. Select goes back to the grid.
5. [ ] **Moving between steps while editing.** On the grid press **X** to
   open the STEP page. Push the **analog stick** left/right: the step number
   changes and the row you were on stays picked. Then hold **X** and press
   left/right on the d-pad: the same. (If the stick does nothing, open M >
   BUTTON CODES, move the stick, and tell me what it shows.) From the piano
   roll, **R1** goes to STEP and **B** comes back to the piano roll.
6. [ ] Select + Start still quits.
7. [ ] On the drum track press **Select**: the drum grid opens. Go to
   **GENERATE**, press **A** on the TRACK row to roll a kit, then Play:
   kick, hats and the rest sound together on the FM1. In the drum grid A
   adds and removes hits, hold X + up/down changes loudness, Y locks a lane.
8. [ ] Quit and restart: the drum track, its hits and the DRUM MAP are kept.

If a sound is still wrong after step 2, write down the lane and what you
hear instead, and send `seq4h.log`.

**D4. Mute and solo on the drum grid (2026-11-21)**

1. [ ] On the drum track press **Select** to open the drum grid and press
   **Start** to play. Press left until the cursor is on the lane names
   (yellow box on KICK).
2. [ ] Press **A**: KICK shows a grey **M**, its hits go dim and the kick
   stops on the FM1. Press **A** again: it comes back.
3. [ ] Press **down** to HAT CL and press **B**: a yellow **S**, every other
   lane goes dim and only the closed hat plays. Go to SNARE and press **B**
   too: snare and hat play together. Press **B** on both again: all lanes
   play.
4. [ ] **X** on a lane name plays its note once (this used to be A).
   **Y** still locks the lane.
5. [ ] Mute a lane, press **Select** to go back to the grid: that lane's
   thin bars are dim in the drum track's row. Quit and restart: the lane
   is still muted. A lane solo is not kept (like track solo).
**D5. Song save (build after the song save PR, 2026-11-21)**

1. [ ] Press **M**. The menu reads PATTERN SAVE (the old SLOTS, works the
   same) and, under it, **SONG SAVE**. Open SONG SAVE: 8 rows, SONG 1 to
   SONG 8, all EMPTY on the first go.
2. [ ] On SONG 1 press **X**: "SAVED AS SONG 1", the row shows the BPM and
   `<`, and the right side shows BPM, scale, style, stored patterns and the
   four tracks.
3. [ ] **Y** renames it (up/down letter, left/right move, A keeps). The new
   name shows on the row.
4. [ ] Go back to editing (M), change something big: MUSIC STYLE + NEW FROM
   STYLE, or the BPM, or a track's TYPE.
5. [ ] M > SONG SAVE, SONG 1, press **A**: it asks "A AGAIN". Press **A**
   again while playing: the old session is back (BPM, all 4 tracks, their
   pattern slots and the drum map), the FM1 keeps playing in time and no
   note hangs.
6. [ ] **Select** > **UNDO LOAD** > A: the session from step 4 is back.
   Select > COPY TO (left/right picks SONG 2) > A copies it; CLEAR SONG > A,
   A empties a song.
7. [ ] Quit and restart: the songs are still listed. On the Mac they are
   `roms/ports/seq4h/seq4h-song1.pat` and so on, next to `seq4h.pat`.

**D6. Polyphonic tracks (build after PR 31, 2026-11-21)**

1. [ ] **FM1 track to POLY.** On the FM1 pick the track seq4h track 2 plays
   (FM1 track 2), open EDIT, turn to the **VOICE** page and set the first
   knob, **VCE**, to **POLY**. Use a pad-like sound (ANALOG is fine).
2. [ ] **A chord by hand.** In seq4h go to the **TRACK** page, track 2, last
   row **VOICES**: press right, it reads POLY. B to the grid, put the cursor
   on a T2 note, press **Select** (piano roll). Move up two rows and press
   **A**, up two more and **A** again: the column now has three notes, and
   you hear each one. Press Start: the FM1 plays the three notes together.
3. [ ] **A chord from the STEP page.** On the grid press **X** on another T2
   note, go to the last row **CHORD** and press right until it reads TRIAD
   (then SEVENTH). The right side lists the notes; on play they sound
   together. White dots on that grid step show its chord notes.
4. [ ] **Notes ring on.** On a POLY step set **HOLD** to +4: it keeps
   sounding while the next notes play (on MONO it would be cut off).
5. [ ] **CHORDS generator.** GENERATE page, track 2, GENERATOR: press left
   from MANUAL to reach **CHORDS**, then **A** to roll. You get held chords
   that change every bar; try RHYTHM PULSE and STABS. The piano roll shows
   the chords and you can change single notes.
6. [ ] **MONO again.** TRACK page, VOICES back to MONO: only one note per
   step plays and nothing is left hanging.
7. [ ] **No hung notes.** While chords are ringing: Stop, mute T2 from the
   grid label, and unplug/replug the FM1. Every time the sound stops (the
   replug may leave one note until it is back, as before).
8. [ ] Quit and restart: VOICES and the chords are kept.

If the FM1 plays only one note of a chord, check step 1 (VCE) on that FM1
track. If notes drop out when several tracks play chords, that is Felucca's
shared 8 voices: use fewer chord notes or POLY on fewer tracks.

**D7. Device presets, clock and Start/Stop (2026-11-21)**

On every device: M > DEVICE + CLOCK, pick the device with left/right, press
**A** twice. The right side lists what to set on the device itself.

FM1 on Felucca:

1. [ ] DEVICE shows **FELUCCA \*** on a fresh start (it matches the
   defaults). Play: everything as before.
2. [ ] MIDI CLOCK **OFF** while playing: notes still play; the FM1's tempo
   no longer follows the BPM row (change BPM to hear it). Back to SEND:
   it follows again.
3. [ ] START/STOP **OFF**, then Start: seq4h plays, the FM1's own sequencer
   stays stopped (if it has a pattern). Turn START/STOP back on while
   playing: the FM1 starts at the next bar.
4. [ ] Quit and restart: DEVICE still shows FELUCCA, and the clock and
   Start/Stop are as you left them (`seq4h.log`: `output settings: ...`).

FM1 on Jangada (if you flash it):

5. [ ] Pick **JANGADA**. On the FM1: GLO > GLOBAL CLK USB. Tracks 1-3 play;
   track 4 as SYNTH plays from channel 4. If track 4 on DRUM is silent, set
   seq4h T4's MIDI CHANNEL to 10 on TRACK. Note which notes the drums
   answer to (DRUM MAP, A plays each lane).

Elektron Digitone (USB into the Digitone):

6. [ ] On the Digitone: SETTINGS > MIDI CONFIG > PORT CONFIG > INPUT FROM
   USB (or MIDI+USB), RECEIVE NOTES on; CHANNELS: TRACK 1-4 on 1-4;
   SYNC > CLOCK RECEIVE on. Pick the Digitone on M > MIDI OUTPUT, then
   **DIGITONE** here.
7. [ ] Play: the four tracks play Digitone tracks 1-4; its tempo follows
   seq4h; its own pattern does not start. Turn START/STOP on: it starts at
   the next bar.
8. [ ] Switch M > MIDI OUTPUT back to the FM1: the message says its
   settings are back (FELUCCA), and the FM1 plays as before. Switch to the
   Digitone again: DIGITONE comes back.

1010music Blackbox 2 (USB into its PWR/DATA port):

9. [ ] M > MIDI OUTPUT lists it (note the name it shows). Pick it, then
   **BLACKBOX 2** here. On the Blackbox: each track's MIDI In Chan = its
   number; Glob Settings clock source USB; Pad Rec off.
10. [ ] Play: does it follow tempo and Start/Stop? Set a seq4h track to
    DRUMS on the channel of the 909 kit track: each lane hits the pad it is
    named after (BD 909, SD 909, CH 909 ...).

**Full 20-test sheet for build #133** (2026-11-21, Roy asked for one sheet
that checks everything): `tests/hardware-sheet-133.md`. Tests 1-7 are the
PR 25 features (D3 above, with expected results), tests 8-20 recheck A-E
plus MIDI OUTPUT, BLANK, DRONE, generators, evolve, slots and autosave. Each
test has a PASS/FAIL box. Use it in place of A-E for this build, and copy
the results into the table below.

**D6. Track box, track lock, ALL STEPS, stick and Select shortcuts (2026-11-21 build)**

1. [ ] On the GRID press left from step 1 so the cursor is on **T2**. The
   bottom lines now list X ROLL, Y LOCK TRACK and SELECT ALL STEPS.
2. [ ] Tap **X**: T2 gets a new pattern (header says T2 ROLLED). Tap X
   again for another. Now **hold X** for a second: it goes back to the one
   before. (A MANUAL track says NO GENERATOR instead.)
3. [ ] Press **Y**: an orange **L** appears on T2 and the line says LOCK ON.
   Tap X: the header says T2 IS LOCKED and nothing changes. Play for a few
   bars with evolve on: T2 never changes while the other tracks evolve.
4. [ ] With T2 locked, press M: the T2 row reads LOCKED: KEPT. NEW FROM
   STYLE (A twice) changes the other tracks but not T2. Press Y on T2's
   track box again to unlock it.
5. [ ] On the T1 label press **Select**: the ALL STEPS page opens. On
   VELOCITY press left a few times: every note on T1 gets quieter (the range
   moves down). Press **A**: every step is set to the average. Try GATE and
   PROBABILITY the same way and listen on the FM1. **B** goes back to the T1 label.
6. [ ] On ALL STEPS go to STEP LOCKS and press A: every step on the grid
   shows a yellow lock square. Press A again: they all go.
7. [ ] On the drum track, on the GRID press **Y** on a step with hits: a
   yellow square appears on it and in the drum grid a yellow bar shows above
   that step. Roll the drum track (X on its label): that step's hits stay.
8. [ ] Quit and restart: the track lock and the drum step lock are still there.
9. [ ] Copy the new `seq4h/seq4h.input` too (it adds the stick lines). On
   the GRID push the **stick up/down** on a note: the header shows STEP n
   VELOCITY going up/down. If nothing happens, open M > BUTTON CODES, push
   the stick up and tell me the AXIS number.
10. [ ] **Press the stick in**: the current track rolls (T1 MANUAL says NO
   GENERATOR; pick a track with a generator).
11. [ ] Hold **Select** and press **A** (roll), **X** (undo), **Y** (lock: L
   badge). Hold Select and push the stick up/down: BPM changes by 1. Let go
   of Select: the piano roll must NOT open. Select alone still opens it, and
   Select + Start still quits.

**D9. Modulation (2026-11-21)**

The full sheet with expected results is `tests/hardware-sheet-mod.md`.
Short form:

1. [ ] M > MODULATION opens LFO; R1 goes to CC DEST and MIDI IN.
2. [ ] CC DEST 1 ON (CUTOFF on T1, 40-90): T1's filter sweeps slowly and
   never fully closes or opens.
3. [ ] LOW, HIGH and MOVE RANGE change how far and where it sweeps.
4. [ ] PAUSED, WHEN STOPPED and ALL MOD OFF stop the movement; synced
   LFOs follow BPM changes, FREE ones don't.
5. [ ] MIDI IN: what the FM1 sends for keys, SELECT in MODW mode, and its
   knobs (expected: notes, CC 1, nothing).
6. [ ] LEARN CC takes CC 1 from the SELECT encoder.
7. [ ] SEND ONCE teaches Felucca's own LEARN (GLO + D4) a free CC.
8. [ ] Settings survive a restart and come back with a song.

**D10. Polymeter and Euclidean rhythms (2026-11-21)**

Full sheet with expected results: `tests/hardware-sheet-rhythm.md` (part 1).

1. [ ] TRACK > STEP RATE 1/8 and 1/2 on T1: slower steps, longer holds, in time.
2. [ ] T2 at 1/16T, length 12: triplets against the others, not swung.
3. [ ] REALIGN ALL every 4 bars brings drifting tracks back to step 1; A does it now.
4. [ ] GENERATE on a drum track: EUCLID LANE KICK, HITS 5, ROTATE: heard at
   once and kept through kit rolls.
5. [ ] TRANSFORM EUCLID spreads notes (and drum hits) evenly; BY turns them.
6. [ ] All of it survives a restart.

**D11. Tracks 5 to 8 (2026-11-21)**

The full sheet is `tests/hardware-sheet-8tracks.md`. Short form:

1. [ ] Old pattern plays as before; top right shows `T1-4` bright.
2. [ ] Down from T4 shows T5-T8 (empty, C5-C8); Up goes back; R2/L2 step 1-8.
3. [ ] Notes on T5: pink steps, a dot top right on page 1, FM1 unaffected.
4. [ ] STEP/TRACK/GENERATE, mute and solo work on T5-T8.
5. [ ] NEW FROM STYLE leaves empty T5-T8 alone.
6. [ ] T5-T8 rows can take any style's parts; only they change.
7. [ ] A second instrument (Blackbox 2 / Digitone) plays T5-T8 in time.
8. [ ] A drum track on T5 works; DRUM MAP says T5, channel 5.
9. [ ] T5-T8 survive a restart and a song save/load.
10. [ ] Modulation SEND TO lists T1-T8 and the three groups.

**D12. Ratchets and trig conditions (2026-11-22)**

Full sheet: `tests/hardware-sheet-rhythm.md` part 2 (tests 7-12).

1. [ ] STEP > RATCHET x3 on a note: three quick hits inside the step, in time.
2. [ ] STEP > CONDITION 1:2 / 2:2 / FIRST / NOT FIRST play on the right passes.
3. [ ] PRE / NOT PRE make two notes take turns after a 1:2 note.
4. [ ] Drum STEP page: KICK RATCHET / KICK COND, shown on the drum grid.
5. [ ] TRANSFORM RATCHET and VARY; BY 0 clears; EVO RATCHET+COND drifts them.
6. [ ] Saved with slots, anchor and restart.

**D13. Harmony and key changes (2026-11-22)**

Full sheet: `tests/hardware-sheet-rhythm.md` part 3 (tests 13-17).

1. [ ] GENERATE > HARMONY I-VI-IV-V: the set moves through the chords every 2 bars; header shows the chord.
2. [ ] FOLLOWS: OFF / MOVE / CHORD TONES / ROOT (BASS) each do what they say; drums never move.
3. [ ] DRIFT wanders between nearby chords.
4. [ ] KEY CHANGE > MOVE ALL: ROOT C to D moves every note track at the next bar.
5. [ ] Saved after a restart.

**D14. Quick navigation, HELP and undo history (2026-11-22)**

Full sheet: `tests/hardware-sheet-nav.md`, also part D of the combined
overnight sheet `tests/hardware-sheet-overnight.md`.

1. [ ] A tap of M opens and closes the menu as before.
2. [ ] Holding M shows the jump panel; letting go goes to the picked page.
3. [ ] Hold-and-let-go flips back to the last page; B cancels; L2/R2 changes track.
4. [ ] HELP shows the current page's buttons, then EVERYWHERE.
5. [ ] Select + X undoes several edits in turn; Select + B redoes.
6. [ ] M > UNDO HISTORY: A on a line goes back (or forward) to it.
7. [ ] Loading a song clears the history.

**E. Long run and power**

1. [ ] Note the battery % on both devices. Play 30 minutes at 120 BPM with
   evolution on. No drift, no stuck notes, no crash.
2. [ ] Quit, then on the Mac open `seq4h.log`. The `battery ...` lines at
   start and quit give the handheld's drain. Look for any `raw MIDI
   messages dropped` line.
3. [ ] Header `BAT nn%` matches Knulli's own battery reading.
4. [ ] Optional: a hub with power. Does the handheld charge and still see
   the FM1?

**D8. Rename to Genvolve: first install (first build after 2026-11-21)**

Do this once, on the Mac, with the handheld's SD card (or SHARE):

1. [ ] Copy `GENVOLVE.sh`, `SHOW-BUTTONS.sh`, `USB-MIDI-CHECK.sh` and the
   `genvolve` folder into `roms/ports/`, choosing **Replace** for the two
   old `.sh` files.
2. [ ] Delete `roms/ports/SEQ4H.sh`. Leave the `seq4h` folder where it is.
3. [ ] On the handheld: **Game settings > Update game lists**. Ports shows
   **GENVOLVE**, **SHOW-BUTTONS** and **USB-MIDI-CHECK**, and no SEQ4H.
4. [ ] Start GENVOLVE. The header top left reads **GENVOLVE**, and the
   pattern you had in seq4h is playing (same BPM, slots, mutes).
5. [ ] M > SONG SAVE lists your saved songs. M > MIDI OUTPUT has the same
   port picked as before. M > DEVICE + CLOCK keeps your device and clock.
6. [ ] SHOW-BUTTONS from Ports starts Genvolve with the button codes showing.
7. [ ] Quit. On the Mac, `roms/ports/genvolve/genvolve.log` has
   `copied old .../seq4h/seq4h.pat to genvolve/seq4h.pat` lines (one per
   file) on the first start only.
8. [ ] Once all is well, delete the old `seq4h` folder (or keep it as a
   backup; Genvolve no longer reads it once its own copies exist).

**F. Problem reports**

If something goes wrong, note what you pressed and what happened, then quit
and send `genvolve.log` (`seq4h.log` on builds before the rename) (and `usb-midi-check.log` if MIDI never connects: run
**USB-MIDI-CHECK** from Ports first).

**Results so far (Roy's RG40XX-V and FM1, 2026-11-19 to 2026-11-21)**

| Item | Result |
|---|---|
| System | Knulli on Batocera 42, kernel 4.9.170 |
| USB-C role | `otg_role` = `usb_host` with nothing plugged in |
| Connection | direct USB-C to USB-C cable to the FM1 works; no hub needed |
| MIDI status | header shows MIDI: OK |
| Clock | works once the FM1's CLOCK page source is set to USB; then the FM1's BPM follows seq4h |
| Start / stop | works |
| Tempo changes | FM1 follows |
| 200+ BPM | steps even |
| Mute | works |
| Buttons | Knulli codes are 3 higher than stock; fixed (PR 8) and checked against the help on build #68 |
| FM1's own sequencer | also plays along on Start; clear it with REC > CLEAR |
| Unplug while playing | a note hangs until you plug back in, then it clears (expected) |
| Power | the handheld charges the FM1 over USB and drains its own battery; charge the FM1 first or use a powered hub |
| Audio | quiet fluttering noise on the FM1 output with sparse tracks: gone with a USB splitter (2026-11-21), so it was power |
| USB splitter vs MIDI hub | both work; Roy finds the direct USB link with a splitter much better than the MIDI hub chain (2026-11-21) |
| Styles, per-track generators, MANUAL, 32 steps, slots, chaining | work |
| Slots after quit | were lost: seq4h only saved on a clean quit; fixed by autosave (PR 14); slots name/load/copy/clear/restart all good on build #124 |
| Hold bars, offset, shuffle, spread, EVO OFFSET, BLANK, DRONE, battery % | good on build #124 (2026-11-21) |
| 30-minute run | good on build #124 (2026-11-21) |
| Piano roll (build #127) | works; needed moving between steps while editing and a length for new notes (fixed in PR 25) |
| Drum grid (build #127) | plays, but wrong sounds and the note list was hard to remap; PR 25 uses Felucca's own map (from its firmware), shows each note's Felucca sound, and says which FM1 track must be on DRUM |
| Build #133 (20-test sheet `tests/hardware-sheet-133.md`, 2026-11-21) | 20 of 20 PASS. Test 10 (buttons vs help, short M) was run afterwards and passed. Test 3 was ticked both ways; Roy confirmed PASS. D3 is done: DRUM MAP, Felucca lane sounds, presets, drum grid, roll length, stick and X+L/R stepping all good |
| Roy's feedback on #133 | NEW FROM STYLE kept one track and redid the other three (it kept MANUAL tracks with notes); he wants to choose all / one / several tracks and mix styles. Wants hip hop and drum n bass (more drum styles). AMBIENT felt busier than the first version. Wants step locks in the piano roll. All four done in PR 29 (sheet `tests/hardware-sheet-pr29.md`) |
| PR 29 build | not tested yet: `tests/hardware-sheet-pr29.md` |
| Drum lane mute/solo (D4) | not tested yet |
| Song save (D5) | not tested yet |
| Track box X/Y/Select, locks, ALL STEPS, stick and Select shortcuts (D6) | not tested yet |
| Device presets, clock and Start/Stop (D7) | Roy, 2026-11-21: the presets work; on the Blackbox 2 he had to build his own map for its 909 kit, which is now the BLACKBOX preset |
| Rename to Genvolve (D8) | not tested yet |
| Modulation, MIDI IN and learn (D9, `tests/hardware-sheet-mod.md`) | not tested yet |
| Polymeter and Euclidean rhythms (D10, `tests/hardware-sheet-rhythm.md` part 1) | not tested yet |
| Tracks 5-8 (D11, `tests/hardware-sheet-8tracks.md`) | not tested yet |
| Ratchets and trig conditions (D12, `tests/hardware-sheet-rhythm.md` part 2) | not tested yet |
| Harmony and key changes (D13, `tests/hardware-sheet-rhythm.md` part 3) | not tested yet |
| Quick navigation, HELP, undo history (D14, `tests/hardware-sheet-nav.md`) | not tested yet |
| Hub | not tested yet |
| Polyphonic tracks (PR 31) | not tested yet; checklist D6 |
| Combined sheet `tests/hardware-sheet-all.md` (run 240, 94 tests, 2026-11-26) | not run yet; results come from the phone page *Genvolve test sheet* |

### Appendix: advanced checks (SSH)

Optional. These need SSH into the handheld (`ssh root@<handheld-ip>`,
Knulli's default password is `linux`). The plain checklist above covers
everything else.

- **Port list:** `cd /userdata/roms/ports/seq4h && ./seq4h --midi list`
  shows the `seq` and/or `raw` lines for the FM1.
- **One note per channel:** `./seq4h --midi FM --midi-test` plays track 1
  C4, track 2 E4, track 3 G4, track 4 C5, then all four, and exits.
- **Raw MIDI fallback:** if the sequencer is a module, `rmmod snd-seq-midi`
  and run `--midi-test` again.
- **SEL mode:** `./seq4h --channel 1` with the FM1's MIDI IN set to SEL
  plays everything on the FM1's selected track.
- **Execute bits:** if files were copied without the zip, `chmod +x` both
  scripts and `seq4h/seq4h`.
- **Timing captures:** see *Harness add-ons for the hardware checklist*
  below (`--capture` files checked with `tools/midicheck.py`).

### If the driver is missing

Build `snd-usb-audio.ko`, `snd-usbmidi-lib.ko` and `snd-hwdep.ko` (and
`snd-seq*.ko` if wanted) against the exact Knulli kernel, the way the m8c port
does: Knulli's `rg35xx-plush-sdk` aarch64 toolchain, the kernel source and
`linux-sunxi64-legacy.config`, set `CONFIG_SND_USB_AUDIO=m`, build modules.
Put the `.ko` files in `/userdata/roms/ports/seq4h/modules/`; `SEQ4H.sh` loads
them. The `vermagic` must match `uname -r` on the device. This is not
automated yet; it is the next job if check B shows the driver is absent.
## Modulation and MIDI input (built 2026-11-21, not tested on hardware)

### How MIDI went before this

Output only. `src/midi_alsa.c` opened one output: an ALSA sequencer port
(`snd_seq`, when the kernel has it) or, on Knulli's H700 kernel, a raw MIDI
device `hw:C,D,S` opened non-blocking for output only. The timing thread
sends everything (notes, clock, Start/Stop) through `Seq.send` under the
player lock. Nothing was ever read back.

### What was added

- `Midi.listen` / `Midi.recv` (`src/midi.h`): open the **input of the same
  device** the output is connected to: the raw MIDI input subdevice on the
  same card (same `hw:C,D,S` first), or a sequencer input port connected
  from the device's readable port. Non-blocking, read by the UI thread each
  frame under the player lock, only while wanted; closed on unplug, port
  change and quit. `genvolve --midi list` now also lists inputs.
- `src/mod.c`: the LFO engine, run from `seq_tick` on every tick (playing
  or not), a byte parser (running status, real time inside messages,
  SysEx skipped), the monitor and learn. Pattern lines `mo`, `lf`, `md`.
- Testing without hardware: `SEQ4H_TEST_IN="90 3C 64 ..."` gives the null
  output a pretend input (screenshots `mod-in-*`); `tools/midicheck.py
  --cc-gap-ms 20 --cc-range CC:LO-HI` checks modulation CCs in a capture
  (harness `render-modulation-64-bars`).

### Can the USB link carry MIDI back?

- **Handheld side: probably yes.** The kernel's USB MIDI driver
  (snd-usb-audio) creates an input substream for every IN jack the device
  describes, on the same card as the output. Whether Roy's Knulli build
  shows one is untested: `genvolve --midi list` (SSH) or the MIDI IN page's
  top line tell. A splitter that separates power from data passes the data
  lines through, so it should not matter.
- **FM1 side: yes in Felucca's descriptor.** Felucca's USB descriptor
  (`tests/usb_desc_v10.h`) has a bulk IN endpoint (0x81) for MIDI, and its
  console counts `midi_tx_pkts`, so the FM1 does send USB MIDI.

### What Felucca sends (from github.com/hugelton/Felucca source, not tested)

- **Notes** from its own keys (`seq.c`, `midi_out_event` 0x90/0x80 on the
  selected track's channel), **channel pressure** from key touch
  (`seq.c` 0xD0), and **CC 1** when the SELECT encoder is in **MODW** mode
  (MENU > SELECT MODW, `ui_input.c` `sel_play`).
- **Nothing for its sound knobs.** No other `midi_out_event` call exists:
  turning a parameter knob changes the sound but sends no CC. So "turn an
  FM1 knob and let the handheld find its CC" **cannot work on Felucca**.
  LEARN on CC DEST learns an *incoming controller message* only (CC 1 from
  the SELECT encoder, or another controller's knob routed in).
- **Felucca's own MIDI LEARN** (1.5, `midi_learn.c`): hold GLO + D4, turn
  an FM1 knob (that picks its parameter on the selected track), and the
  **next CC that arrives** on any channel MIDI IN hears is mapped to it,
  up to 16 CCs, kept in its settings. CC 0, 32, 11, 96, 97 and 120-127 are
  never learned. So the working route is the other way round: pick a free
  CC on CC DEST and **SEND ONCE** while Felucca waits. Turn ALL MOD off
  first, or Felucca learns whichever modulation CC comes first.
- **Felucca's fixed CC map** (`midi_control.c` `MIDI_CC_MAP`, always on,
  0-127 over the parameter's range, 64 = middle of a bipolar one): 5
  GLIDE, 7 LEVEL, 10 PAN, 71 RESONANCE, 72 RELEASE, 73 ATTACK, 74 CUTOFF,
  75 DECAY, 91 REVERB, 93 CHORUS, 94 DELAY; CC 74/71 are the engine's own
  brightness/resonance and some engines ignore them. CCs go to the track the
  channel plays (MIDI IN CH1-4: channel n = track n). A learned CC no longer
  reaches this map. If Felucca's AUTOMATION is armed and playing, incoming
  CCs are recorded as knob moves.
- Other FM-1 firmware (stock, FM1 Open, Jangada) may send knob moves as
  CCs, but they may be generic or relative encoder messages rather than the
  parameter's CC: check on MIDI IN before relying on LEARN.
- Feedback: Genvolve never echoes input. Felucca has no MIDI thru that we
  know of. A device set to pass MIDI through would send our
  own CCs back: MIDI IN marks those `(OUR OWN CC: ECHO?)` and LEARN ignores
  them.

### Not built

- Velocity modulation (not a CC; SWELL covers slow velocity changes).
- Per-destination smoothing/slew, LFO-to-LFO modulation, 14-bit CCs, NRPN.
- Blackbox 2 and Digitone CC names (only Felucca's map and General MIDI are
  shown; their CC numbers come from their manuals, entered by hand or learned
  from their own MIDI out once checked on MIDI IN).

## Bluetooth MIDI and power (researched 2026-11-19, not tested)

Problem: over direct USB-C the handheld powers the FM1, which also charges
the FM1's 2000 mAh battery, so the handheld drains fast. Roy has no powered
hub. USB stays the primary route; this section is about options.

What is known (from web sources, not checked on the devices):

- Stock FM-1 firmware lists Bluetooth MIDI, and USB, TRS MIDI and BLE can
  run at once (Synthtopia, Synth Anatomy reviews). It has a 3.5 mm TRS MIDI
  input (TRS type A, adapter not included) and no TRS MIDI output.
- Felucca's wiki (Features page, 1.6) names only USB and TRS MIDI in, with
  clock from internal, USB or TRS. It never mentions Bluetooth, so assume
  Felucca has no BLE MIDI until a test shows otherwise. Quick test: with
  Felucca running, scan for Bluetooth MIDI on a phone; if "FM-1" shows up,
  BLE MIDI may still be there.
- Knulli on the H700 kernel 4.9.170 has no snd-seq, and BlueZ's ALSA MIDI
  bridge (`--enable-midi`) needs ALSA sequencer, so it is very unlikely to
  work out of the box. seq4h could speak BLE MIDI itself through BlueZ D-Bus
  (GATT client on the standard MIDI service 03B80E5A-...) if the Knulli
  bluetoothd allows LE GATT clients. Unchecked, and a few days of work.
- BLE MIDI timing: about 7.5 to 15 ms connection interval, so notes land in
  bursts with a few ms of jitter. The packet timestamps can fix note timing
  but Felucca's handling of them is unknown. Clock (24 ppqn) over BLE usually
  wobbles by a few ms; fine for ambient, noticeable at high BPM.

Options, cheapest first (prices rough, UK, 2026):

1. Recommended: a bus-powered USB MIDI interface with TRS or DIN out on the
   handheld (about 10 to 25 GBP) plus a TRS-A cable or DIN to TRS-A adapter
   (about 5 GBP) into the FM1's TRS MIDI in. The FM1 then runs from its own
   charger, Felucca clock source set to TRS. The handheld still uses its
   only USB-C port, so it cannot charge, but it only powers a small
   interface instead of the FM1 and its battery. seq4h needs no change if
   the interface is class compliant (it shows up as a raw MIDI port).
2. Wireless cable: a CME WIDI Bud Pro style USB BLE dongle on the handheld
   (shows up as USB MIDI) paired to a WIDI Jack or Master on the FM1's TRS
   in (about 90 to 110 GBP for both). Same handheld-charging limit as 1.
3. Fully wireless, both on chargers: seq4h speaks BLE MIDI over BlueZ to a
   WIDI Jack or Master on the FM1's TRS in (about 45 to 70 GBP). Needs the
   Knulli BlueZ check and new code; most effort, most timing risk.
4. A USB-C OTG Y adapter with a charge input. Behaviour with the RG40XX-V's
   single port in host mode is unknown; some hosts refuse or back-feed
   power. Not recommended without testing.

## Other FM-1 firmware and 8 tracks (researched 2026-11-20, not tested)

Sources: the Jangada README (github.com/zednaked/jangada, including its
README.felucca.md), the Felucca wiki Features and Controls pages, the
fm1.jesvs.com firmware list, and news posts on FM1 Open V14 and stock V16
(matrixsynth.com, synthtopia.com, neoteo.com). None of it was tried on
hardware. seq4h opens the first USB MIDI output it finds, so a firmware that
renames its USB device (Jangada shows up as "Jangada") is still found.

### Will seq4h work with other firmware?

| Firmware | Parts seq4h can play | Channels | Follows USB clock + Start/Stop | Verdict |
|---|---|---|---|---|
| Felucca (current) | 4 tracks, 8 voices shared | MENU > MIDI > MIDI IN: CH1-4 (also CH5-8, CH9-12, CH13-16, SEL, or TRACK with T1-T4 CHANNEL set to 1-16/OMNI/OFF) | Yes, on Roy's FM1 (HOME > MIXER > CLOCK, source USB) | Works (tested) |
| Jangada (Felucca fork) | 4 tracks; track 4 is DRUM or SYNTH | Not documented beyond "track 4 SYNTH = channel 4". Felucca's older README, which Jangada carries, says parts on 1-3 and drums on 10 | Yes: GLO > GLOBAL CLK USB "follows the computer's clock (tempo, start, stop)" | Very likely works with no code change |
| FM1 Open V14 (M-VAVE's open firmware) | 8-track internal sequencer; "NORMAL, PLAY and OFF track roles" | "Configurable MIDI input channels"; defaults not published | Not documented | Unknown; needs a hardware test |
| Stock V16 (M-VAVE) | 8 parts, 20 voices shared | "Separate MIDI channels" per part; which ones not published | Not documented | Unknown; the only one with 8 real parts |

What to do for each:

- **Jangada:** set GLO > GLOBAL CLK USB. Tracks 1-3 should play on channels
  1-3. If track 4 is silent, either switch Jangada's track 4 to SYNTH
  (channel 4), or keep it as DRUM and set seq4h's track 4 MIDI CHANNEL to 10
  on the TRACK page. If Jangada has Felucca's MIDI IN menu, set it to CH1-4.
- **FM1 Open V14 and stock V16:** try it, then use the TRACK page MIDI CHANNEL row to
  match whatever channels the firmware listens on. If the firmware ignores
  USB clock, leave it on its own clock and set its BPM to match: notes still
  play on time because seq4h does the note timing, only the FM1's own
  arpeggiator and synced delay would drift. (seq4h's clock can only be turned
  off with `--no-clock` or a `clock 0` line in seq4h.pat; there is no on-screen
  switch yet.)
- No new code is needed to try any of these: the per-track MIDI CHANNEL setting already
  covers different channel maps. If Roy switches firmware often, a small
  "FM1 firmware" preset in the M menu (Felucca 1/2/3/4, Jangada 1/2/3/10,
  Same channel for all) could set all four MIDI CHANNEL values at once. Optional.

### Is 8 tracks a good idea?

**Built 2026-11-21 as option 2** (two pages of four), because Roy now also
uses a Blackbox 2 and a Digitone. See *Decisions made*. The analysis below is
from 2026-11-20.

What it would take in seq4h:

- **Screen:** the grid is 4 rows of 64 pixels (y 70 to 326) with the step
  editor line under it. Eight full-size rows need 512 pixels, which does not
  fit in 480. Options: eight half-height rows (about 28 pixels, readable but
  cramped, and the step colours and lock marks get small), or keep four rows
  and show tracks 1-4 or 5-8 (a "bank" switch).
- **Navigation:** L2/R2 already step through tracks, so with 8 tracks they
  would step 1 to 8 and the grid would flip bank when you pass track 4. The
  mute/solo label column works the same.
- **CPU and timing:** no problem. The timing thread does a few hundred tiny
  operations per tick; doubling the tracks is still far below 1% of one H700
  core. USB MIDI has plenty of room for 8 tracks of notes plus clock.
- **Save file:** each line already carries its track number and older files
  load fine (missing tracks get defaults). A file saved with 8 tracks loaded
  into an old build would just drop tracks 5-8.
- **Work:** moderate. Mostly the screen, the generators and styles (each
  style sets up 4 tracks today), the SLOTS page and the tests.

What the synth can use:

- **Felucca and Jangada have 4 parts and 8 voices in total.** Tracks 5-8 would
  have nothing new to play: they could only double up on parts 1-4 (two
  patterns into the same sound, sharing the same 8 voices), or drive a second
  FM-1 set to MIDI IN CH5-8 on a hub.
- **Stock V16** is the only firmware found with 8 real parts (20 voices).
  FM1 Open V14 has 8 tracks in its own sequencer, but whether all 8 can be
  played from outside is not documented.

Options:

1. **Stay at 4 tracks (recommended for now).** It matches Felucca and Jangada
   exactly, keeps the big readable grid, and costs nothing.
2. **8 tracks as two banks of 4** (grid shows 1-4 or 5-8; L2/R2 run through
   all 8). Best layout if it is ever needed. Worth doing only once there is a
   target with more than 4 parts: stock V16, or a second FM-1.
3. **8 half-height rows on one screen.** Shows everything at once but every
   cell is half the size on a 4-inch screen. Not recommended.

Recommendation: keep 4 tracks while Felucca or Jangada is the firmware. If
Roy moves to stock V16 or adds a second FM-1, build option 2. A cheaper win
in the meantime is the optional firmware channel preset above.

## Piano roll, drum grid, note lengths and offsets (evaluated 2026-11-20; all four built)

Roy asked (2026-11-20) whether seq4h could open a piano roll from the grid for
fine editing, have a drum grid for a track marked as the drum track (with a
way to match drum notes to the right sounds), show how long notes are held,
and let notes sit off the grid. The current grid stays as the main view.

### How it works today

- Each track plays **one note per step** (plus optional chord notes stacked by
  the track's CHORD setting). A step has note, velocity, gate (5-100% of a
  step), hold (0-31 extra steps, a tie), probability and lock.
- The engine runs at 96 ticks per quarter note, so one 1/16 step is 24 ticks
  (about 5 ms per tick at 120 BPM). Notes start exactly on the step, apart
  from the global swing, which delays every other 1/16 by up to 12 ticks.
- The grid draws each step in its own box. A held note shows a small "+3"
  label, but the box is the same size as a one-step note.
- On the GRID page, Select on its own does nothing yet (Select+Start quits),
  and the stick press (code 12) is unused.

### 1. Note length on the grid (built 2026-11-20, see Decisions)

Draw a held note as a bar that runs through the following boxes until the
note ends (or the next note cuts it off), in a dimmer shade of the track
colour. Keep the "+3" label on the first box. This is a drawing change only:
no new data and no save-file change. About half a day with tests and
screenshots. The piano roll would draw lengths the same way.

### 2. Offsets ("nudge") (built 2026-11-20, see Decisions; HUMANIZE became SHUFFLE, SPREAD and EVO OFFSET)

Add an OFFSET row on the STEP page: -11 to +11 ticks, shown as a percentage
of a step (about -45% to +45%), with 0 meaning on the grid. Hold Y for big
jumps as on other rows.

- Engine: a note plays at its step time plus swing plus offset. A negative
  offset means the note is sent before the step starts, so the engine checks
  the next step one tick ahead. Gate and hold still count from where the note
  actually starts. MIDI clock is unchanged, so the FM1 stays in time.
- Grid: the coloured block inside the box shifts left or right a little, so
  you can see a step is early or late.
- Save file: a new optional `o T STEP TICKS` line (and the same in slots and
  the anchor), written only for steps with an offset. Older builds skip it;
  older files load with every offset 0. The format stays `seq4h 1`.
- Nice extra for ambient: a HUMANIZE amount on the GENERATE page that gives
  rolled notes small random offsets, and an evolution kind that drifts them.
- About a day with tests.

### 3. Piano roll view (larger) (built 2026-11-21, see Decisions)

A full-screen view of one track, opened from the GRID with Select (on release,
so Select+Start still quits) and closed with B or Select.

- Layout (640x480): steps across (16 at a time, 35 pixels each as on the
  grid, scrolling for 32), pitches down the left side. Show only the notes in
  the current scale, two octaves at a time (14 rows of about 24 pixels), with
  the note names in the left column and the root note rows highlighted.
  Up/down past the edge scrolls the octave. Notes are bars as long as gate +
  hold, offsets drawn as a small shift, velocity as brightness.
- Controls: d-pad moves the cursor (step and pitch). A puts the step's note on
  that pitch (or turns the step off if the note is already there). Hold Y +
  left/right makes the note longer or shorter (hold first, then gate). Hold X
  + left/right nudges the offset. Hold X + up/down changes velocity. L2/R2
  switch track, so you stay in the roll.
- Because a track plays one note per step, the roll shows at most one note in
  each column (plus chord notes in a faint colour, which follow the CHORD
  setting and are not edited here). That keeps it simple and matches how
  seq4h and Felucca's parts work.
- No save-file change. About two days with tests and screenshots.

### 4. Drum track and drum grid (largest) (built 2026-11-21, see Decisions; presets still wait for D3)

**Is there a standard?** Yes: the General MIDI (GM) drum map. Felucca's DRUM
engine is "an 8-lane kit ... on the General MIDI key map" (Felucca wiki,
Engines), and Jangada's DRUM track uses a GM kit too. The common GM notes are:

| Sound | GM note |
|---|---|
| Kick | 36 (C1) |
| Rim / side stick | 37 |
| Snare | 38 |
| Clap | 39 |
| Closed hi-hat | 42 |
| Low tom | 45 |
| Open hi-hat | 46 |
| Crash | 49 |

Felucca does not publish which 8 GM notes its lanes use, so seq4h needs a
calibration screen (below) anyway.

**What has to change:** a drum grid needs several hits on the same step (kick
and hat together), but a seq4h track can only play one note per step. So a
drum track needs its own data: 8 lanes, each with its own on/off, velocity
and probability per step, and one MIDI note per lane.

- **TRACK page:** a new TYPE row, NOTES or DRUMS. Any track can be the drum
  track; the ambient style would default track 4 to DRUMS, matching Felucca's
  and Jangada's track 4. Switching keeps both kinds of data, so nothing is
  lost by flipping back.
- **Drum grid:** opened from the GRID with Select on a drum track (the same
  key as the piano roll). 8 lane rows of about 36 pixels with the lane names
  on the left (KICK, SNARE ...), 16 steps across. A toggles a hit, hold X +
  up/down changes its velocity, Y locks. The main GRID still shows the drum
  track as one row, with a box lit wherever any lane hits.
- **Calibrating the notes (M > DRUM MAP):** a list of the 8 lanes, each with a
  name and a MIDI note. Left/right changes the note, A plays it once so you can
  hear which sound it is, Y renames the lane. Presets: GM (above), FELUCCA and
  JANGADA once Roy has checked on hardware which notes their lanes respond to.
  The map is saved in the pattern file (and could also be a small
  `seq4h.drums` file shared by every pattern).
- **Generators:** the drum generators (sparse ambient drums, Techno, etc.)
  write to lanes instead of picking notes, which is cleaner than today. They
  have to be updated for this. Evolution works per lane.
- **Save file:** new optional lines for the track type, lane notes, names and
  lane hits. Older builds skip them.
- About four to five days with tests, and a hardware session to fill in the
  Felucca and Jangada presets.

### Recommended order

1. Note length bars on the grid (quick, no format change).
2. Offsets, with HUMANIZE as an optional extra.
3. Piano roll for note tracks.
4. Drum track type, drum grid and DRUM MAP calibration.

Each step is useful on its own, and 1 and 2 also improve the piano roll and
drum grid when they arrive.

## Genvolve in the browser, for Ableton (built 2026-11-29, not tested with Ableton yet)

Roy asked (2026-11-29) for a browser version that plays MIDI into Ableton on
his Mac. **Ableton is the clock by default; GENVOLVE IS THE CLOCK is the
other choice** (Roy: "Ableton is the clock or it should be a choice").
**Controls are mouse and keyboard, not the handheld's** (Roy, 2026-11-29: menus,
number boxes, faders), so the page has its own layout.

- **Where:** `web/`. The handheld's C core (`engine.c gen.c drum.c mod.c
  live.c history.c`) is compiled unchanged to WebAssembly with clang +
  wasi-libc (`web/build.sh`), plus `web/genvolve_web.c` (the glue: `gv_*`
  functions, the settings table `P_*`, slots, undo, the pattern file).
  `core.js` loads it, `clock.js` keeps time, `app.js` is the page.
  Generators, evolve, harmony, drums, ratchets, conditions, slots and chains
  all behave exactly as on the handheld.
- **Page:** published by `.github/workflows/pages.yml` at
  `https://r7819smith-oss.github.io/slowmorph/genvolve/` (next to SlowMorph).
  Chrome or Edge only (Safari and Firefox on the Mac have no Web MIDI). The
  tab must stay open; it may be in the background (timing runs in a worker).
- **MIDI:** notes out on IAC Driver Bus 1 (T1-T8 on channels 1-8), Ableton's
  clock in on IAC Driver Bus 2. Both are picked automatically by name.
- **Ableton is the clock:** each 0xF8 runs 4 engine ticks (24 vs 96 PPQN),
  spread over the gap to the next clock with Web MIDI timestamps. Start (FA)
  starts from step 1, Song Position (F2) + Continue (FB) start mid-song,
  Stop (FC) stops with all notes off. No clock or Start/Stop goes back to
  Ableton. If the clock stops for 1 s while playing, Genvolve stops (no hung
  notes). Tempo is read from the clock and shown.
- **Genvolve is the clock:** its own tempo (TEMPO fader), notes worked out
  40 ms ahead; SEND CLOCK sends clock + Start/Stop on the MIDI OUT port so
  Ableton can follow (Sync on for In: IAC Bus 1, EXT on).
- **Drum map:** starts as GM (matches an Ableton Drum Rack: kick 36 = C1 in
  Ableton). DRUM MAP menu switches to FELUCCA or BLACKBOX.
- **Saving:** autosaved in the browser (localStorage) every 2 s after a
  change. SAVE FILE / OPEN FILE use the handheld's `seq4h.pat` format, so a
  pattern moves between the two (rename the download to `seq4h.pat`).
- **Not in the browser yet:** M > MODULATION (LFO CCs), LIVE/ARRANGE pages,
  song files, DRUM MAP note editing, per-step chord notes beyond the CHORD
  menu, slot names. Say if any is wanted.
- **Tests:** `node web/tests/test_web.mjs` (core + clock with fake Ableton
  clock: timing of step 1 and step 5, SPP/Continue, lost clock, internal
  clock spacing, settings ranges, file round trip, drum lanes) and
  `node web/tests/browser_test.cjs` (the page in headless Chromium with
  fake IAC ports). CI: `.github/workflows/genvolve-web.yml`.

### Mac setup (once)

1. **Audio MIDI Setup** (Applications > Utilities) > Window > Show MIDI
   Studio > double-click **IAC Driver** > tick **Device is online**. Bus 1
   is there; click **+** to add **Bus 2**. Apply.
2. **Ableton > Settings > Link, Tempo & MIDI > MIDI Ports:**
   *In: IAC Driver (Bus 1)* **Track** on; *Out: IAC Driver (Bus 2)* **Sync**
   on. Leave *Out: Bus 1* Sync off.
3. **Ableton tracks:** a MIDI track per Genvolve track, *MIDI From* =
   IAC Driver (Bus 1), channel Ch. 1 ... Ch. 8, Monitor **In**.
4. Open the page in **Chrome**, allow MIDI. MIDI OUT = IAC Driver Bus 1,
   CLOCK IN = IAC Driver Bus 2 (picked by themselves).
5. Press **Play in Ableton**.

One bus only also works: Bus 1 for both, and Sync on for *Out: Bus 1*.
If notes are late, set a small negative *MIDI Clock Sync Delay* for Bus 2.

### Browser test checklist (Roy, on the Mac)

Which version: the header shows BUILD with the date, London time, and the
commit (e.g. BUILD 29 Nov 2026 14:50 abc1234). If it looks older than the
latest merge, reload with Cmd+Shift+R (GitHub Pages can cache for 10 min).

W1. Page opens in Chrome, asks for MIDI, shows IAC Driver Bus 1 / Bus 2.
W2. Play in Ableton: the header says FOLLOWING ABLETON, the tempo matches
    Ableton's, playheads run, Ableton's tracks 1-4 play the ambient set.
W3. Change Ableton's tempo while playing: Genvolve follows.
W4. Stop in Ableton: Genvolve stops, no hanging notes. Start from the middle
    of the arrangement: Genvolve starts at the same bar.
W5. Click steps, drag faders, pick menus, ROLL, undo (Cmd+Z): all work.
W6. A DRUMS track with a Drum Rack: hits on the right pads.
W7. GENVOLVE IS THE CLOCK + SEND CLOCK with Ableton on EXT: Ableton follows.
W8. Reload the page: the pattern is still there. SAVE FILE, copy to the
    handheld as seq4h.pat: it loads there.
W9. Select a note track (click T1's name): its PIANO ROLL opens under the
    grid. Click a square: the step plays that note (click again: off).
    HIGHER / LOWER / FIT move the view. On a POLY track clicks add chord
    notes (in the scale, up to 4). A drum track shows its lanes instead.
W10. TRACK card > INSTRUMENT + STYLE: e.g. T1 DRUMS / TECHNO, T2 BASS /
    FUNK, T3 SYNTH / DRONE, T4 LEAD / HOUSE, T5 PADS / AMBIENT. Each makes a
    new pattern that fits (NEW PATTERN gives another one); the track name
    shows e.g. BASS/FUNK. UNDO takes it back. Kept across a reload and in
    SAVE FILE (`wr` lines, which the handheld ignores).
W11. Hover over buttons, faders, grid cells and the piano roll: the box at
    the bottom says what each does.
W12. EXPORT MIDI (or click the LOOP pill in the header): BARS 4, ONE FILE
    PER TRACK, DOWNLOAD .MID. Drag each file from Downloads into a clip slot
    of the matching Ableton track: the clip is exactly 4 bars and plays in
    time with the others. LOOP EVERY BARS makes a 999+ bar pattern loop.
W12b. EXPORT MIDI tick list: tick T1 and T3 only, AS .ZIP, DOWNLOAD: one
    .zip in Downloads with T1 and T3 as separate .mid files (double-click
    opens it). ALL / IN USE / NONE set the ticks. Two tracks on the same
    MIDI channel still come out as two files.
W13. Live take: Ableton Global Quantization 1 Bar, arm the tracks, press
    Play, press the clip record buttons, then after the LOOP number of bars
    click the clips to play: whole-bar clips that loop in time.

Recording into Ableton (2026-11-29). The header's LOOP pill is how many bars
the whole pattern takes to repeat from bar 1 (LCM of every used track's
steps x step rate, its chain and the HARMONY progression; REALIGN caps it;
`~` means evolution, chance, rests or shuffle make passes differ:
gv_cycle_bars / gv_cycle_varies in web/genvolve_web.c). EXPORT MIDI plays
the pattern on a second copy of the core (web/midifile.js), from bar 1 for
exactly BARS bars, and writes a type 1 .mid (96 ticks a beat, a track per
Genvolve track, notes still sounding end on the last bar line). Since PR 52
the panel has a T1-T8 tick list and AS: .ZIP (a stored zip, written in
midifile.js writeZip), SEPARATE FILES or ONE FILE. renderTracks gives every
track its own channel on the spare core for the render, so tracks sharing a
channel come out apart, then puts the real channel back; a ticked muted
track is exported, and solo is ignored. Ableton's Start always begins
Genvolve on bar 1 and Song Position keeps it on Ableton's bars, so a live
take and an exported file line up the same way.

Per-track INSTRUMENT + STYLE (2026-11-29, second pass): every genre has a
recipe for every instrument, built in src/gen.c (style_role_apply, PROFILE,
role_preset): DRUMS, PERC (euclidean shaker/conga/rim/bell with the kit's
kick, snare, clap and open hat muted), BASS, KEYS and STAB (rhythm templates
plus a stacked chord), PADS (CHORDS generator, POLY), ARP, SYNTH (TURING riff
in the genre's rhythm), LEAD (MOTIF/TURING phrased by LEAD_TPL, or DRIFT/BELL)
and TEXTURE (sparse BELL with swell and rests). Rhythm templates
(apply_template): one character a step, r root, o octave, f fifth, t third,
s seventh, n ninth, a approach, x generator note, g ghost, ? half the time,
- tie, . rest, upper case accent, | alternatives. Instrument numbers are
stored in `wr` lines: DRUMS 1, BASS 2, PADS 3, SYNTH 4, LEAD 5, KEYS 6, ARP
7, STAB 8, PERC 9, TEXTURE 10. New genres DEEP HOUSE, DUB TECHNO, TRANCE,
SYNTHWAVE, LO-FI, UK GARAGE, REGGAE (and FUNK) are on the handheld too (M >
STYLE, new kits in drum.c); they need a new handheld build to show there.
W14. TRACK > INSTRUMENT: try KEYS, STAB, ARP, PERC and TEXTURE in DEEP HOUSE,
    TRANCE and REGGAE; STYLE menu: the seven new genres, NEW FROM STYLE.
W15. A track's ⟳ roll (or NEW PATTERN) on an INSTRUMENT track makes a new
    pattern in the same recipe (keeps the genre's rhythm).

### Ableton genre starter pack (2026-11-29)

Roy asked for a cheat sheet of Ableton stock instruments and kits to put on
tracks 1-8 for each genre. `docs/ableton-starter-pack.md` (and the same as a
page, `docs/ableton-starter-pack.html`, also published as the artifact
"Genvolve Ableton starter pack" https://claude.ai/artifact/5BBvmwTLZXZLK1Kue5rZjv):
16 genres, 3-4 eight-track setups each (51 in all; 4 for Ambient, Dub techno
and Trip hop). Each track gives the Genvolve INSTRUMENT (+ STYLE when it
borrows another genre), the approach, and an Ableton device with how to set
it, tagged Standard/Suite with a fallback for lower editions (edition split
from Ableton's Live 13 compare page, 2026-11-29). Also the Drum Rack pads the
GM drum map hits, and the PERC lanes (shaker F#1, rim C#1, conga A1, bell
C#2). Generated: edit `tools/starterpack/pack.py` (setups) or `sounds.py`
(sound recipes), run `python3 tools/starterpack/make_pack.py`. Preset names
are deliberately generic (device + settings + a search word), since they
change between Live versions.
Second pass (Roy, 2026-11-29: "clearer what drums and instrument", "match
its language to both Ableton Live and Genvolve"): each strip now leads with
the Ableton device and kit in bold (e.g. "Drum Rack: 909 Core Kit"), uses
Genvolve's own labels (T1-T8, TRACK card, INSTRUMENT, STYLE, NEW PATTERN,
DRUM MAP GM, the STYLE names as the menu shows them) and Ableton's browser
words (Library > Drums / Instruments / Samples, Places > Packs, Ch. N).
Roy has **Live 12 Suite**; the edition switch is gone and the packs named are
ones installed on his Mac (Chop and Swing, Drum Essentials, Drumdrops
Recording Hybrid Kit, Electric Keyboards, Glitch and Wash, Grand Piano,
Inspired by Nature, Instant Haus, KJ Sawka Mad Beatz, Latin Percussion, Voice
Box). Kit and preset file names inside them could not be read from here, so
kits are named for the browser search.
Third pass (Roy, 2026-11-29: "Dub Techno has track 6 as percussion, but in
genvolve it is notes", "if perc is better go that way, but they need to
match", "use the actual names for the first one as they appear in Ableton,
i.e. Operator/Zap Kick.adv"):
- Browser **NEW FROM STYLE** now fills all 8 tracks: T1-T4 the style's four
  parts (INSTRUMENT AS MADE), T5-T8 the genre's other instruments from
  `style_extra_role()` (gen.c EXTRA table, e.g. DUB TECHNO = PADS, PERC,
  SYNTH, ARP; some borrow a STYLE, e.g. AMBIENT T6 PADS/DRONE). Before, T5-T8
  repeated the parts and only when in use. Locked tracks stay. The handheld
  is unchanged (its NEW FROM STYLE still keeps T5-T8). BLANK leaves T5-T8 AS
  MADE. `tools/starterpack/band.py` mirrors the table; make_pack.py stops if
  setup 1 differs from what Genvolve makes, and marks setups 2-4 tracks
  "change INSTRUMENT to X, STYLE Y".
- Setup 1 of every genre names the exact preset file
  (`tools/starterpack/presets.py`), each checked on Roy's Mac (Core Library
  and Factory Packs folders): e.g. `Operator/Zapp Kick.adv`,
  `Drum Rack/909 Core Kit.adg`, `Chop and Swing/Zoned Kit.adg`, with the
  browser path. Drum kits were checked to have GM pads (kick C1, snare D1,
  clap D#1, hats F#1/A#1); Boom Butter Kit, Riddim Rager Kit, LDre Cozy Kit
  and Strutter Kit do not, so they are not used for DRUMS. Percussion Core
  Kit has claves C#1, cabasa F#1, bongo A1, tambourine C#2: the PERC lanes.
- Techno T1/T2 are the KICK and HATS parts (one note each, A0 and G2):
  Operator Zapp Kick and Analog HiHat Bleep play any note, so no pad moving.
Fourth pass (Roy, 2026-11-29: "Drums being always track 1 and perc track 5
... consistent between the cheat sheet and genvolve's genres"): `style_band()`
(gen.c) places the 8 (4 parts + 4 extras) for browser NEW FROM STYLE: the
DRUMS part (or an extra DRUMS, MELODIC) on T1, the extra PERC on T5, the rest
in their order (parts, then extras). Genres with neither keep their order
(TECHNO: KICK T1, HATS T2, PERC T5; AMBIENT/DRONE: no drums, PERC T5).
`band.slots()` mirrors it and make_pack.py uses it; presets.py lists setup 1
in band order (parts, then extras), not track order. The handheld's
NEW FROM STYLE is unchanged (FM1 drums stay on T4 / ch 4).
W16. Browser NEW FROM STYLE in DUB TECHNO: T1 DRUMS part, T5 PERC (drum grid,
    shaker/rim/conga/bell lanes), T6 PADS, T7 SYNTH, T8 ARP all play; matches
    setup 1 of the starter pack. Lock a track first: it stays.

W17. Timing (since PR 55): Ableton as the clock, a TECHNO or HOUSE drum
    track on T1 sending to a Drum Rack, 4 bars of 16th hats. Play for a few
    minutes while clicking round the page and opening EXPORT MIDI: the hats
    stay tight, no flams or wobble. Change Ableton's tempo while it plays:
    Genvolve follows without a hiccup. Stop: no note hangs. If everything is
    tight but a constant few ms late, set Bus 2's MIDI Clock Sync Delay a few
    ms negative. A track with SHUFFLE, NEVER ON GRID, SPREAD or offsets on
    the STEP page is meant to sit off the grid: check with those off.

Timing in the browser (PR 55): Ableton's clock used to run a clock's first
engine tick only when the clock message reached the page, and its notes went
to Web MIDI stamped with that clock's arrival time, already past, so they
went out "now": late by however busy the page was (drawing, garbage
collection), a few ms and different every time. Steps start on a clock, so
drums wobbled most. clock.js now locks on to Ableton's clock (tempo smoothed
from the gaps, phase pulled 25% towards each arrival) and works ticks out
50 ms early, up to 2 clocks past the last clock, with each note stamped with
the time it is due. Stop and lost clock send their notes off after anything
already sent early. Only the note on Start's own first clock can still be a
little late. test_web 3b simulates a busy page (clocks seen 0-15 ms late, the
odd 30 ms stall): the old code sent 64 of 64 notes late, the new one none,
all within 1.5 ms of the grid.

Start-up safety (PR 56, after Roy saw Chrome crash on opening the page from
a bookmark; not reproduced in headless Chrome with old saved patterns,
broken ones, long playback or port changes):
- Every file is fetched as name?v=<commit> (build.sh), so a cached old
  app.js or genvolve.wasm can never run with a new page.
- Safe start: the page marks itself "starting" in localStorage and clears
  it on leaving or after 10 s. If the mark is still there on the next visit,
  that visit died while starting, so it opens with a fresh pattern and keeps
  the old one as genvolve.pat.unsafe. Open the page with ?restore to load it
  again, or ?safe to start fresh on purpose.
- Errors while drawing, in the clock or in MIDI input no longer stop the
  page: they show in the message line and are kept in localStorage as
  genvolve.lastError (read it in Chrome: View > Developer > JavaScript
  Console, type localStorage['genvolve.lastError']).
- Unreadable preferences fall back to the defaults (they stopped the page).
- Port changes (Ableton starting, IAC buses) settle for 150 ms and only
  refill the menus when the list of ports really changed; the clock input
  is only rewired when it changes.
- MIDI time stamps are checked (finite, no more than 1 s ahead).
- Tests: web/tests/startup_test.cjs opens the page with saved patterns from
  older builds (tests/saves/) and broken ones; web/tests/soak_test.cjs plays
  30 s with Ableton clock while clicking round and checks heap, DOM,
  listeners, frames, MIDI, port-change bursts, Genvolve as the clock, safe
  start and ?restore. Both run in CI.

W18. Open the page from the bookmark: it opens. If it ever crashes again,
    reopen it: it should say LAST VISIT STOPPED EARLY and open with a fresh
    pattern. Then try it with ?restore at the end of the address: if that
    crashes, the saved pattern is the cause (send genvolve.pat.unsafe).

W19. One screen (PR 57): on the MacBook the whole page fits the window
    without scrolling. Click the small triangle by PIANO ROLL (or press E):
    the roll folds away and the cards get the room. Press C: the cards fold
    and the roll gets it. Drag the bar above the cards; double-click it to
    reset. Reload: the folding and the split are kept.

Layout (PR 57): from 1000x560 up, body is a flex column of 100vh (header,
nav, main, info bar) and does not scroll. main holds the track grid (fixed),
#editor (piano roll or drum lanes, scrolls inside, centred on the notes by
FIT) and #inspector (the five cards side by side, each scrolling inside,
height var(--cards-h), default 40%). body.folded-editor / .folded-cards
hide one and let the other take the room; prefs.folded and prefs.cardsH
keep them. Smaller windows get the old scrolling page. The message line
moved into the nav bar; OPEN FILE / SAVE FILE / SETUP + HELP are now OPEN,
SAVE and HELP.

W20. MOD card (PR 58): in Ableton put an Auto Filter on the T1 track.
    MOD card: DESTINATION 1, tick SENDING, SENDS TO T1, CC NUMBER 74, LOW 20,
    HIGH 100, LFO 1 SINE, SYNC TO TEMPO, CYCLE 1 BAR. Press Cmd+M in Ableton,
    click the filter's Frequency knob, click SEND ONCE, Cmd+M again. Play:
    the filter sweeps once a bar and the meter in the card moves with it.
    MODULATION ON off: it stops. Save and reload: still set.

MOD card (PR 58): the handheld's mod.c (4 LFOs, 16 CC destinations, rate
limits, saved as mo/lf/md lines) was already in the wasm core and ticking;
the browser now has the settings (P_MOD_ON .. P_DINV, group G_MOD, U.lfo and
U.dest pick which LFO / destination the card shows), meters
(gv_mod_lfo_out, gv_mod_value) and SEND ONCE (seq_mod_send_once) for
Ableton's MIDI Map mode. CCs go out on the destination's channel(s) with the
notes. MIDI export does not include them yet.

W21. LIVE and ARRANGE (PR 59): NEW FROM STYLE, LIVE tab, STORE scene 1.
    Roll a few tracks, STORE scene 2. Play with Ableton as the clock, click
    SCENE 1 and SCENE 2: each comes in on the next bar line (SWITCH EVERY 1
    BAR), the button blinks while it waits. Drag T1's DENSITY left and right,
    hold FILL on the drum track. ARRANGE tab: + ADD SECTION twice (scene 1 for
    4 bars, scene 2 for 4 bars with FILL: DRUMS), ARRANGE ON, AT THE END
    STOP. Arm Ableton's arrangement record and press Play there: 8 bars,
    scene 1 then scene 2, a drum fill in bar 8, then Genvolve stops.

LIVE / ARRANGE (PR 59): the handheld's live.c (scenes = slot k of every
track, queued to a switch bar; DENSITY; FILL; Arrange sections) was already
in the core. The browser shows it in tabs over the piano roll (NOTES, LIVE,
ARRANGE; keys N, L, A; prefs.view) through gv_density / gv_fill /
gv_scene_* / gv_switch_in / gv_quant and gv_arr_*. Count-in, click, SONG
LENGTH and the start mark are not in the browser (Ableton does those);
song files and their queueing are not either.

W22. Song export (PR 60): with the W21 arrangement (2 sections, 8 bars),
    ARRANGE tab > EXPORT SONG: the export opens on WHAT: WHOLE SONG, BARS
    shows 8 and is greyed out. DOWNLOAD (.ZIP): one 8-bar file per ticked
    track. Drop them on bar 1 of Ableton's Arrangement view: scene 1 for 4
    bars, scene 2 for 4 bars, the drum fill in bar 8. Then WHAT: EACH SCENE
    AS CLIPS, BARS 4: the zip has S1 ... and S2 ... files; put S1's in the
    first row of Session clip slots, S2's in the second, fire the rows.

Song export (PR 60): renderTracks takes a `prep(spare)` that changes the
spare copy before it plays. renderSong turns the arrangement on there and
renders gv_arr_total() bars (at most 512) from section 1, whether it ends in
LOOP or STOP; renderScene turns it off and recalls scene k (stopped, so it
comes in at once). Per-track chains (TRACK > CHAIN) were already in the
pattern export, since the spare plays the whole pattern from bar 1.

Ableton Link (feature 4 of the browser list): not possible from a web page.
Link finds its peers with UDP multicast on the local network, and browsers
give pages no UDP at all (WebRTC and WebTransport cannot reach Link peers).
It would need a helper app on the Mac (such as Carabiner) bridging Link to a
WebSocket. Skipped: Ableton's MIDI clock on IAC Bus 2 already keeps Genvolve
on Ableton's tempo and bars, which is all Link would add here.

W23. MIDI keyboard (PR 61): plug a USB keyboard in, reload, set KEYS to it
    (it starts at NONE). PLAY: keys sound on the selected track's channel.
    RECORD, stopped: select T2 step 1, play C D E: steps 1-3 get them, the
    selection moves on; hold two keys on a POLY track for a chord. RECORD,
    playing with Ableton: play along, each note lands on the nearest step
    of the selected track (a drum track: the DRUM MAP note picks the lane;
    on GM, C1 = kick). UNDO takes notes back. TRANSPOSE: press F, every
    note moves to F at the next bar line. SET KEY: as KEY on the SONG card.
    KEYS and its mode are remembered after a reload.

MIDI keyboard (PR 61): a second input port (prefs.keysIn, keysMode). One
handler per port (onBothIn when KEYS is the clock port too), rewired only
when a port changes. gv_rec_note(t, note, vel, ahead, chord) writes the
note: playing, at the step nearest S.tick - 1 - ahead, where
Clock.ticksAhead(t) says how far the page has worked ahead of the key's
time; stopped, at the selected step, then the selection moves on. A key
pressed while another is held joins the last step (POLY) or replaces it.
gv_key_from_note sets KEY, with MOVE ALL NOTES for TRANSPOSE (KEY CHANGE is
put back after).

W24. Variation (PR 62), LIVE tab, bottom row: MUTATE 20% SELECTED TRACK
    on T2 while it plays: a few notes change; UNDO takes it back. ALL
    TRACKS: every track in use changes a little, locked ones stay. AUTO
    FILL EVERY 4 BARS, DRUMS: the drum track fills on bars 4, 8, 12 ...
    without touching FILL; save and reload, still on. A/B: click B (a copy
    of A), change a few things, click A and B in turn while it plays: each
    keeps its own changes; COPY TO OTHER makes them the same again.

Variation (PR 62): gv_mutate runs gen_evolve_bar once with the track's
EVOLVE kinds at the given amount (pitch, rhythm and velocity when none are
ticked; REGENERATE and the pull back left out), then puts EVOLVE back. AUTO
FILL is Live.fill_every / fill_all in live.c, ORed into fill_auto in
live_bar on the last bar of each period, saved as "lfa EVERY ALL" (the
handheld loads and plays it; it has no page for it yet). A/B keeps two
whole-set texts in localStorage genvolve.ab and flips with gv_load_keep,
which is gv_load without clearing UNDO (the flip is one undo step).

W25. Lanes under the piano roll (PR 63): select a note track. Under the
    roll, VELOCITY: drag across the notes, low to the right: they get
    softer. CHANCE: drag a few down to 50: they play every other pass or
    so. CC LANE: CC 74, tick SEND, draw a slope over 16 steps. In Ableton
    put Auto Filter on the track, Cmd+M, click Frequency, play, Cmd+M: the
    filter follows the lane each pass. UNDO takes drawn values back. Save,
    reload: the CC lane is still there.

Lanes (PR 63): VELOCITY and CHANCE set SeqStep.vel / prob of steps that are
on (gv_set_step_vel / gv_set_step_prob). The CC LANE is new in the shared
engine: SeqTrack.cc_on / cc_num / cc_val[32] (SEQ_CC_NONE = no value). As
each step starts (phase 0 of its grid time, swing and offsets ignored) it
sends the step's value on the track's channel when it differs from the last
sent, and always on step 1, so a receiver that missed one catches up every
pass. Muted and resting tracks send nothing. Saved as "ccl T ON CC" and
"ccv T v1 .. v32" (-1 = none); older versions skip both. The values are in
the undo history (HistTrack.cc_val); ON and the CC number are settings,
like the channel. The handheld plays a CC lane but has no page for it yet.

W26. Shareable sets (PR 64): SHARE (top bar), COPY LINK, paste the link into
    a note or message. Open it on another Mac (or a private Chrome window):
    the page opens with that exact set (tracks, song, scenes, arrangement,
    LFOs, CC lanes), and says the visitor's own set is kept for ?restore.
    With the page already open, pasting a link into its address bar loads
    the set as one UNDO step. SAVE AS .PAT FILE: rename it seq4h.pat, copy
    it to the handheld's genvolve folder: the handheld opens the same set.

Shareable sets (PR 64): share.js puts the .pat text, deflated
(CompressionStream deflate-raw) and base64url, after #set=z in the page's
address (#set=p for plain text where there is no CompressionStream). The
hash never reaches a server, and the page takes it off the address once
read, so a reload does not load it again. A set is the handheld's own
format, so one file or link works on both; browser-only things (ports, KEYS,
folding, A/B) are not in it.

W27. Scale and chord lock (PR 65): piano roll, the menu by HIGHER: SCALE
    ONLY: only the scale's notes have rows; draw a line of notes, every one
    is in the key. CHORD TONES: the chord's notes are lit blue and the title
    shows the chord (HARMONY on: it changes with the progression); click a
    row that is not lit: the note goes on the nearest chord note. ALL NOTES
    as before. The choice is remembered.

Scale and chord lock (PR 65): the roll's rows come from rowNotes (every
note, or the scale's notes down from rollTop), so SCALE ONLY needs no
snapping. gv_chord_tone(note) asks gen_harm_note(.., HARM_CHORD) whether the
note is the chord's root, third or fifth (HARMONY's chord now, I when it is
off); CHORD TONES clicks go to the nearest such note. Page only: nothing in
the pattern changes.

W28. Seed phrases (PR 66): STYLE AMBIENT, type HERON in SEED (right of the
    NOTES / LIVE / ARRANGE tabs), NEW FROM SEED. Write down a few notes of
    what T1 plays. Type OTTER, NEW FROM SEED: a different set. HERON again
    (or pick it from the list under the box): exactly the first set back,
    even after a reload. Same seed in another STYLE: another set.

Seed phrases (PR 66): seedOf (core.js) is FNV-1a of the trimmed, upper-case
word. gv_new_from_seed resets every unlocked track to the defaults (keeping
channel, mute, solo and the stored slots, so scenes stay), sets S.rng and
each track's generator state from the seed, then runs NEW FROM STYLE, so
nothing from before changes the result. The last 12 seeds are kept in the
page's preferences.

W29. Morph and tempo glide (PR 67), LIVE tab, MORPH row: store scene 1,
    change several tracks (or NEW FROM STYLE), play. MORPH TO SCENE 1 OVER
    8 BARS: each bar more of the steps go back to scene 1, and on bar 8 it
    is scene 1 again (the button shows STOP while it glides). With GENVOLVE
    IS THE CLOCK: TEMPO TO 140 OVER 8 BARS, GLIDE: the tempo rises bar by
    bar and stops at 140. With Ableton as the clock GLIDE says to use
    Ableton's tempo automation.

Morph and tempo glide (PR 67): in the shared engine, not saved.
SeqTrack.morph_slot / morph_left: at each bar line gen_morph and
gen_drum_morph move ceil(100 / bars left) % of the steps that still differ,
so the last bar takes all of them (and the slot's length). Seq.bpm_to /
bpm_left: BPM moves (to - bpm) / left each bar line. A rate glide is not
there: step rates are a few fixed values, so a glide between them would
only be a jump; MORPH to a scene whose tracks have other rates is the way.

W30. Call and response (PR 68), LIVE tab: write a short phrase on T2 (four
    notes at the start, the rest empty). CALL AND RESPONSE: T3 ANSWERS T2
    WITH THE CALL UP A THIRD AFTER HALF THE PATTERN, WRITE THE ANSWER. Play:
    T2 asks, T3 answers in the gap, a third higher. Try UPSIDE DOWN and
    AFTER A BEAT. UNDO brings T3's old pattern back.

Call and response (PR 68): gv_respond(src, dst, how, after) writes into dst
src's notes shifted by half the pattern, a bar, two beats or a beat (in src's
own steps), only where src is silent, as an echo, a third up or down (scale
degrees), mirrored round the call's first note, or an octave up; dst takes
src's length and step rate. A one-off write, so it can be edited after;
locked steps stay. Page only.

W31. Groove (PR 69), LIVE tab GROOVE row: a hi-hat or arp track playing
    every 16th, SELECTED TRACK, MPC 62%, APPLY: every second 16th comes late,
    a swung feel (the STEP card's OFFSET shows +6 on steps 2, 4, ...). FLAT
    takes it out. HUMAN and DRUNK on ALL TRACKS: looser each time you press
    it. ACCENTS: beats louder, off-beats softer. UNDO takes each back.

Groove (PR 69): gv_groove writes a feel into SeqStep.nudge (OFFSET, ticks,
+-11) and velocity: MPC 54/58/62/66% = every second step 2/4/6/8 ticks late
(of 24 for a 1/16), LAID BACK +3/+5, PUSHED -2/-4, HUMAN +-2 ticks +-8 vel
at random, DRUNK +-8 / +-20, ACCENTS +18 on beats, -14 off-beats, FLAT all
offsets 0; AMOUNT scales it. Drum hits have no offset, so drum tracks take
the velocity part only (SWING moves them).

W32. Per-track ports (PR 70): FM1 (or the Digitone) on USB, Ableton open.
    PER TRACK (top bar): T1 to the FM1's port, the rest MIDI OUT. Play: T1
    sounds on the FM1 only, the others in Ableton. With GENVOLVE IS THE
    CLOCK and SEND CLOCK the FM1 follows the tempo too (FM1 CLOCK page:
    USB). Unplug the FM1: T1's row says NOT CONNECTED; plug it back in: T1
    plays there again. ALL TO MIDI OUT puts everything back. PANIC and
    HELP moved to the right of the top line.

Per-track ports (PR 70): prefs.trackOut (port names, '' = MIDI OUT), so a
reconnected device is found by name. send() routes a channel message to
the ports of every track on that channel (a channel no track has: MIDI
OUT) and clock / Start / Stop to every port in use; the table is rebuilt
when a port changes and every frame while any track has its own port (a
channel may change). One port for everything costs nothing extra.

W33. Undo history (PR 71): make a few changes (click grid steps, MUTATE,
    GROOVE). The small triangle right of REDO opens HISTORY: the changes,
    newest first. Click the third: the pattern is as it was before all
    three, and they wait above NOW as redos; click one to bring them back.

Undo history (PR 71): gv_undo_label(k) / gv_redo_label(k) read the labels
the history already keeps (hist_undo_entry / hist_redo_entry). A click runs
gv_undo (or gv_redo) k+1 times inside one page edit. Up to 32 entries, as
UNDO keeps; settings that UNDO does not cover are not in it either.

W34. Library (PR 72): LIBRARY (top right). Name a set NIGHT, tick DARK and
    CALM, SAVE TO LIBRARY: a card with a picture of the grid, AMBIENT, the
    tempo and the date. NEW FROM STYLE in another style, save it as DAY
    with BRIGHT. SHOW DARK: only NIGHT. Click NIGHT's picture: that set
    plays (UNDO goes back). DELETE twice takes one out. Reload: still there.

Library (PR 72): library.js keeps [{ id, name, tags, style, bpm, when,
grid, code }] in localStorage genvolve.library; code is the set as share.js
packs it (deflated, about 4 KB), grid the on/off picture (8 x 32) drawn on
a canvas, so the list never loads a set to draw it. The STYLE is the genre
tag; moods are a fixed list. Opening is gv_load_keep (one UNDO step). A
full localStorage says so. Scenes (the slots) are inside each set.

W35. Ableton scene launch (PR 73): store scenes 1 and 2 (LIVE), then on the
    ARRANGE tab add two sections (scene 1, 2 bars; scene 2, 2 bars), ARRANGE
    ON. SCENE LAUNCH CHANNEL 16. In Ableton: Global Quantization 1 Bar,
    Cmd+M, click scene 1's launch button, SCENE 1 + SEND NOTE; scene 2 the
    same; Cmd+M off. Put different clips in Ableton's scenes 1 and 2 and
    press play: Ableton's scenes change on the same bar lines as
    Genvolve's sections. Queue scene 2 on the LIVE tab: Ableton follows.

Scene launch (PR 73): Live.launch_ch (0 off, 1-16) and launch_base (36),
saved as "lsl CH BASE". live_launch_tick runs each playing tick: on beat 4
of a bar (tick 288 of 384) it looks ahead to the bar line; a queued scene
that comes in there, else ARRANGE moving to its next section (none after
the last with STOP), sends note base + scene (on, then off at once). Start
sends the first scene one beat before the end of a count-in, or on tick 0
without one (Ableton then launches it at its next bar). A beat ahead is
because Ableton quantizes a launch to the next bar line. The handheld has
the same engine but no menu row for it yet.

W36. Phone and tablet (PR 74): open the page on an Android phone in Chrome
    (or on an iPad in Bluefy; Safari has no Web MIDI and says so). The page
    is one column; the grid and the piano roll scroll sideways with a
    finger while the track names and note names stay put. Tap a step: it
    switches. M S L and the menus are big enough for a finger. Tap
    anything: the box at the bottom says what it does. iPad on its side:
    the one-screen layout; drag the SONG · TRACK bar to share the room.
    For MIDI from a phone: a USB MIDI cable or interface on the phone's
    USB-C port, or a Bluetooth MIDI synth paired in Bluefy / Chrome.

Touch (PR 74): CSS only, plus the info box wording and the no-Web-MIDI
message. (pointer: coarse) gives 34 px buttons, 40 px steps, 24 px roll
rows and no double-tap zoom (touch-action: manipulation); on a tablet in
the one-screen layout the grid keeps 30 px steps. Under 760 px wide the
grid, roll and drum lanes scroll inside themselves (fixed 32 px steps)
with the label column position: sticky, and the cards go to one column.
Taps reach the existing click handlers; the lane and fader drags already
use pointer events with touch-action: none.

W37. GENERATE keeps your generator on an INSTRUMENT track (PR 75, Roy's
    report 2026-11-30): select T2, TRACK INSTRUMENT BASS, STYLE FUNK. Under
    GENERATE pick another GENERATOR (e.g. TURING): the grid label shows
    BASS/FUNK* and the info line says OWN GENERATOR. Press ROLL NEW PATTERN
    (or R, or the grid's roll button) a few times: the generator stays
    TURING. TRACK > NEW PATTERN: back to the funk bass generator, no *.
    Save, reload the page: the * is still there.

Why (PR 75): ROLL on an INSTRUMENT track redid the whole recipe
(style_role_apply), which writes the instrument's generator, range, BUSY
and Euclid lanes back, so changes under GENERATE were lost on the next
roll. Now changing GENERATOR, its settings, LOWEST NOTE, RANGE, BUSY or a
Euclid lane on an INSTRUMENT track sets OWN GENERATOR (GOWN in
genvolve_web.c, saved as a 4th field `1` on the `wr` line); ROLL then uses
gen_roll with those settings. TRACK > NEW PATTERN, or picking an
INSTRUMENT or STYLE, goes back to the recipe and clears it.

W38. Tabs instead of one busy screen (PR 76, Roy approved 2026-11-30): the
    T1-T8 grid always shows. Under it one tab at a time, keys in brackets:
    EDIT (E: piano roll or drum lanes, STEP beside it), TRACK (T: TRACK,
    GENERATE, EVOLVE), VARY (V: TRANSFORM, MUTATE, A/B, MORPH, TEMPO GLIDE,
    CALL AND RESPONSE, GROOVE), PERFORM (P, or L: scenes, DENSITY, FILL,
    AUTO FILL), ARRANGE (A), SONG (S), MOD (M). Click each tab: nothing
    scrolls the page, only the tab's own area. Reload: the same tab opens.
    SETUP (left of SONG STYLE) holds OUT, PER TRACK, CLOCK IN, KEYS and
    DRUMS; FILE holds OPEN, SAVE, SHARE, EXPORT MIDI. Type a word in SEED,
    press NEW SET twice: a set from the seed; empty SEED: a random set.

Tidy-up (PR 76): the audit's proposal is the Claude Doc "Genvolve browser:
interface tidy-up proposal" (mockups in project files tidy-ui/). Done:
the fold triangles, drag bar and NEW FROM SEED button are gone (prefs
`folded`/`cardsH` ignored; `view` is now edit/track/vary/live/arrange/
song/mod, 'live' = PERFORM). NEW FROM STYLE is NEW SET (uses SEED when
filled); STYLE is SONG STYLE and the TRACK card's is INSTRUMENT STYLE;
NEW PATTERN is RESET TO INSTRUMENT; TRANSFORM moved from GENERATE to its
own card on VARY; SHUFFLE and NEVER ON GRID sit under a FEEL heading;
PERFORM strips lost M and S (the grid has them); the piano roll's lock
menu is labelled ROWS. Cards carry `tab` in CARDS (app.js) and
body[data-view] CSS shows them; drawLive also runs on VARY (A/B, MORPH
state). Chain MORPH's on-screen label was already CHANGE BY, so no clash.

W39. Scene table and ARRANGE switch (PR 77, Roy 2026-11-30): ARRANGE tab.
    The big ARRANGE OFF button: click, it turns green ARRANGE ON and the
    header shows an ARRANGE ON pill; click again: off, the pill goes.
    SCENES table: a column per scene, a row per track. Save T1 into slot 3
    (TRACK tab, PATTERN SLOTS). In SCENE 2 pick 3 for T1 and click T2's ON
    so it says OFF. PERFORM: play scene 2: T1 plays slot 3, T2 is muted (its
    M lights on the grid). Change any cell of SCENE 1 and play it: T2 comes
    back (a scene nobody edited leaves mutes alone). RESET under SCENE 2 puts it back to slot 2 of every track.
    Save and reload: the table is kept. Handheld: loads the same file and
    plays the scenes the same way (it has no table to edit).

How (PR 77): Arrange.scene[k] is a SceneMap {custom, on bitmask, slot[8]}
in engine.h, song data, saved as `sm K ON S1..S8` (older versions skip
it). custom 0 = the old rule (slot k of every track that has it, the rest
keep playing, mutes untouched). custom 1: live_scene_recall mutes OFF
tracks, unmutes ON ones and recalls slot[t]; live_scene_store stores each
ON track into its slot[t]. live_scene_set/reset/on/slot in live.c. Mute is
the per-scene on/off (Roy asked for mute/solo per scene: OFF = muted
covers it; solo is not stored per scene).

W40. Section repeats, transitions and CAPTURE (PR 78, Roy 2026-11-30):
    ARRANGE tab. + ADD SECTION, BARS 4, x 2: the section plays 8 bars (the
    progress bar and "BAR n OF 8" count both passes). Its last-bar menu:
    NO TRANSITION, FILL: DRUMS, FILL: ALL, DRUM DROP (drum tracks are
    silent for the last bar, back on the bar line), FILTER SWEEP (the SWEEP
    CC, 74 by default, falls 127 to 0 through the last bar on every track's
    channel and jumps back to 127 on the next bar line; in Ableton map it
    with Cmd+M to a filter cutoff). Repeats: the transition is only in the
    very last bar, not at the end of each pass.
    CAPTURE NOW (SCENES row on ARRANGE, and on the PERFORM bar): mute a
    track or two, change a pattern, click it: the first free scene column
    becomes what plays now (each track's pattern goes into a free slot, ON
    = the tracks you hear, so mutes and solos count) and a 4-bar section of
    it is added at the end. "NO FREE SCENE" when every scene is edited or
    has no free slot: RESET a column first. Capture is not on UNDO (UNDO
    covers patterns, not the arrangement); delete the section and RESET the
    scene instead.
    Handheld: the X button on a section cycles all 5 transitions, sections
    show xN; older versions load these files (they read 4-field `as` lines
    and play a section once, DROP/SWEEP as FILL: ALL).

How (PR 78): ArrSection gains reps (1..16); `as I SCENE BARS FILL [REPS]`
writes the 5th field only when reps > 1. live_arr_len = bars x reps is
used by arr_bar/arr_begin/launch_tick/live_arr_total. ARR_FILL_DROP sets
Live.drop (a track bitmask the tick loop skips) for the last bar;
ARR_FILL_SWEEP sets Live.sweeping and live_sweep_tick sends the CC every
16th; Arrange.sweep_cc is saved as `aw CC`. live_scene_capture picks the
first non-custom scene k where every track has slot k free and no custom
scene uses slot k, stores there and sets the on mask from
seq_track_audible.

## Genvolve Live for the Mac mini (phase 0 audit, 2026-12-06; nothing built yet)

Roy's brief (6 Dec 2026): a hardware-first Genvolve on his 2014 Intel Mac
mini (Monterey) with a Launchpad X and Launch Control XL 3, driving a
Digitone, then Blackbox 2 and two FM1s. Rules from the brief: the handheld
and browser editions must not change; isolate Mac code; no BIOME or
SuperCollider dependency; must run with no screen, network or phone.

The phase 0 audit is `mac/PLAN.md` (working copy with diagram:
https://claude.ai/artifact/AKUYS6NFDY4oS7iNsPS2A2). Baseline `main` at
`35145ce`. Proposal: native C host in `sequencer/mac/` (CoreMIDI, macOS
timing thread, per-track routing by private internal channel so two FM1s on
the same channel stay apart), core compiled read-only, CI guard against
changes to `src/`, `web/`, `knulli/`. Milestone 1 = Digitone playback from
Terminal with timing logs. Roy's answers (2026-12-06): code in
`sequencer/mac/` on main; original Digitone (1); Launch Control XL mk3. The
Mac mini cannot be linked to Claude (the desktop app needs macOS 13+), so CI
builds the Intel app and Roy copies it across (`mac/README.md`).

### Milestone 1 progress

- **M1.1 host skeleton** (`genvolve-live`, PR after 80): `mac/host.c` timing
  thread (absolute deadlines; `mach_wait_until` and a time-constraint thread
  policy on macOS, `clock_nanosleep` + SCHED_FIFO on Linux; > 50 ms behind =
  skip, not burst), lateness histogram (mean, p99, worst), MIDI to a capture
  file (`src/midi_capture.c`, reused read-only). `--pattern` only reads.
  Tests (`make -C mac test`, Linux and macOS): the live host sends exactly
  the same messages as `seq4h-render` for demo, AMBIENT, drums.pat and
  eight.pat (8 bars at 300 BPM); 2 bars at 300 BPM = 768 ticks, 192 clocks,
  clock span within 2%, p99 lateness <= 5 ms, no hanging notes; stop mid-bar
  releases everything; midicheck passes on a live 120 BPM capture; the
  imported file is unchanged. Linux container figures: mean 29-44 us, p99
  80-110 us, worst ~0.4 ms. CI `genvolve-mac.yml`: isolation guard, Linux
  tests (strict timing), macOS Intel (`macos-15-intel`) build + tests with
  timing report-only (`LATENESS=report`: the runner VM's bare sleeps varied
  from p99 0.4 ms to 50 ms between runs, stalls up to 200 ms) + checks the binary is
  x86_64 with minos 12.0, ad-hoc signed zip `genvolve-live-mac-intel`.
- **M1.2 CoreMIDI output**: `mac/midi_core.c` (`--list`, `--out NAME`):
  destination found by name substring, then followed by CoreMIDI unique ID
  (name again if the ID is gone); client on its own CFRunLoop thread; poll()
  rescans about once a second without the host lock (endpoint swapped
  atomically); back after an unplug = `seq_reconnected` (panic, Start at the
  next bar). Sends with `MIDISendEventList` (macOS 11+) via `mac/ump.c`
  (MIDI 1.0 bytes to UMP, SysEx as type 3; `tests/test_ump.c` on Linux).
  `tests/test_coremidi.c` (macOS CI only) loops notes, clock and SysEx through
  a virtual destination, unplugs and replugs it by unique ID. The Mac
  workflow now runs on push to main only (plus PRs), to cut duplicate
  emails. Roy's on-device sheet: `mac/hardware-sheets/m1.md` (10 tests).
- **M1.3 per-track routing**: `mac/route.c` (`--routing FILE`, format
  `genvolve-live routing 1`, see `mac/routing-example.txt`). The host sets
  track N's channel to N (`route_take_channels`) and the router, a `Midi`
  between the core and the devices, rewrites it to the track's device and
  real channel, so FM1 A and FM1 B on the same channel stay apart. Clock /
  Start-Stop per device; channel messages on no routed track are dropped
  (counted). Note book per device and channel: a device that appears or comes
  back gets its notes off + All Notes Off on its channels, then Stop+Start
  just before the first clock of the next bar, only for that device (the
  core's `seq_reconnected` would restart every device). Two outputs with the
  same name claim different units (`midi_core.c` skips a destination another
  output holds); which unit is A is macOS's listing order, so Roy checks it
  once. Routing is not yet saved by the app (the unique IDs it finds are
  session-only); a missing device is waited for, never replaced.
  Tests: `tests/test_route.c` (same channel to two devices, clock and
  transport per device, nothing held after stop, reconnect offs and the
  bar-line Start for one device only, file round trip and 6 bad files);
  `test_coremidi` adds two same-named virtual destinations. Sheet m1 tests
  11-14.
- **Double-click launcher** (2026-12-06, after Roy double-clicked the binary
  and it sat silent with no output chosen): `mac/Play-Genvolve.command`
  (in the zip) lists the MIDI devices, hides controllers (Launchpad, LCXL), asks for a number (uses the only one
  if there is one), clears quarantine and runs `--demo --out NAME`; with
  nothing connected it says so and waits for Return. The bare binary now
  prints "Output: none chosen" plus the device list. Roy may test with an
  FM1 on Loom-8 instead of the Digitone (sheet m1 note + test 0).
  `tests/launcher_test.sh` checks the no-device path and the picker with a
  stub binary.
- **First Mac mini results (Roy, 2026-12-06, build a69ed63, FM1 on Loom-8):**
  test 1 runs (no security block after unzip); test 2 `--list` shows
  `Launchpad Pro MK3 LPProMK3 MIDI/DIN/DAW`, `LCXL3 2 MIDI In/DAW In/To DIN
  Out/To DIN Out 2`, `LOOM-8 FM-1`; test 3 `--demo --out LOOM` plays on the
  FM1: PASS. Roy then reported "All works" for tests 4-8 (FM1); test 9 (30 min)
  and the timing lines still to come. **The pad controller is a Launchpad Pro MK3, not a Launchpad X**:
  milestone 2 must use the Pro MK3 protocol (PLAN.md to be updated then).

- **M2.1 Launchpad Pro MK3** (2026-12-06): `mac/midi_in.c` (CoreMIDI input
  by name then unique ID, hot-plug, lock-free ring read by the main loop),
  `mac/lpp.c` (Programmer mode SysEx, pad/button decoding, RGB LED frame
  sent as diffs), `mac/lpview.c` (one column per track: bottom pad = mute
  toggle, pads above = note activity meter). main.c: used automatically
  with --out/--routing (`--launchpad NAME`, `--no-launchpad`, `--monitor`
  prints presses); an ActTap Midi before the router records note-ons per
  track. Back to Live mode and dark pads on exit. Button CC numbers come
  from the reference and are unchecked: sheet `mac/hardware-sheets/m2-launchpad.md`
  test L8 collects them. Tests: `tests/test_lpp.c` (Linux), `test_coremidi`
  virtual source read back + replug (macOS CI). PLAN.md corrected to the
  Launchpad Pro MK3.

## Testing without hardware

`make check` runs the whole hardware-free harness (`tests/harness.sh`) and
writes everything to `out/`. CI runs the same thing on every push that touches
`sequencer/` (`.github/workflows/sequencer-harness.yml`) and uploads the
screenshots and MIDI captures as the `seq4h-harness` artifact.

- **MIDI capture backend** (`src/midi_capture.c`): `--midi capture:FILE`
  writes every message with a microsecond timestamp instead of sending it.
  `--capture FILE` does the same *alongside* a real port, so a hardware run
  records exactly what reached the FM1.
- **`seq4h-render`** (`tools/render.c`): runs the engine offline, stamped with
  ideal tick times. Exact and repeatable; used for soak tests (256 bars of
  generators + evolution in `tests/fixtures/evolve.pat`).
- **`--headless SECS`**: the real binary and timing thread with no window;
  plays, stops cleanly, exits, does not autosave.
- **Persist** (`tests/harness.sh persist`): stores nine slots through replayed
  keys, kills seq4h with SIGKILL, checks the autosave has all nine, then
  relaunches, quits with Esc and checks the file is byte-identical.
- **`tools/midicheck.py`** checks a capture: Start first and Stop last, notes
  only on channels 1-4 (tracks 1-4), every note-on released, one note per
  channel at a time, all-notes-off at Stop, clock at 24 PPQN and the right
  tempo, every onset on the 1/16 grid (with swing), and with `--demo` that the
  demo pattern plays as written. `tests/test_midicheck.py` proves it catches
  broken input (wrong channel, hung note, late note, slow clock and so on).
  It also reads `aseqdump` output (`--aseqdump`), without timing.
- **Screenshots**: about two dozen UI states (all four pages) driven by `--keys` with
  `SDL_VIDEODRIVER=dummy`, checked for size, not blank, and that each key
  sequence changed the screen (`tools/shotcheck.py`, also converts to PNG).
- **ALSA loopback**: if `/dev/snd/seq` exists, seq4h sends through the real
  ALSA backend into `aseqdump`, and the dump is checked too.

Findings from the harness so far:

- **Fixed:** swing followed each track's own step number, so a track with an
  odd length (say 7) swung the wrong 16ths against the other tracks. Swing now
  follows the shared 1/16 grid (`seq_tick`, with a unit test).
- **Known, not fixed:** with `--channel N` (Felucca SEL mode) all four tracks
  share a channel, so when two tracks play the same note at once, the first
  note-off ends both. The demo does this (kick and bass both on C2).
- Desktop timing (shared cloud VM, not real-time): p99 under 0.5 ms, with rare
  single-tick hiccups of 4-12 ms. The handheld numbers are tonight's test.

### Harness add-ons for the hardware checklist

These need SSH (see the appendix above). They turn "it sounded fine" into
numbers. `tools/midicheck.py` runs on any PC with Python 3; copy capture files
off the handheld with `scp root@<handheld-ip>:/tmp/h.cap .`.

- **Without the FM1: does the H700 keep time?**
  `./seq4h --midi capture:/tmp/h.cap --demo --headless 20`, then on a PC
  `tools/midicheck.py h.cap --demo --duration 20 --tolerance-ms 2 --max-ms 8`.
  All PASS means the timing thread holds up on the handheld. Record the
  "note timing error" and "clock error" lines.
- **While playing (checklist B): record what reached the FM1.** Add `--capture /tmp/fm1.cap` to
  the seq4h command (it tees, so the FM1 still gets everything), then run
  `tools/midicheck.py fm1.cap --bpm N` (N = the tempo you played at; add
  `--demo` if you didn't edit the pattern). This separates "seq4h sent the
  wrong thing" from "the FM1 did something unexpected with it".
- **During the long run (checklist E):** the same with `--capture` on the 30-minute run (a few MB).


## aarch64 build

Decided 2026-11-19. `knulli/build.sh` is the single build path, used locally
and by CI:

- **Cross-compile, not emulate.** An Ubuntu 20.04 container
  (`knulli/Dockerfile`) with `gcc-aarch64-linux-gnu` and the arm64
  `libsdl2-dev` and `libasound2-dev` from ports.ubuntu.com (multiarch). The
  first CI version ran a native build in an emulated arm64 Debian container,
  which was slow; Debian bullseye was also dropped there because its security
  archive is gone.
- **glibc 2.31 floor.** Ubuntu 20.04's glibc is older than any Knulli release.
  In practice the binary needs only `GLIBC_2.17` symbols.
- **Dynamic SDL2 and ALSA.** It needs `libSDL2-2.0.so.0`, `libasound.so.2`,
  `libpthread.so.0` and `libc.so.6`, which Knulli ships. Using the device's
  SDL means Knulli's own video and input backends are used. The code only
  calls SDL functions from 2.0.5 or older, so the device's SDL version does
  not matter. If a future Knulli lacked one of these, bundle the `.so` next to
  the binary and set `LD_LIBRARY_PATH` in `GENVOLVE.sh`.
- `-mcpu=cortex-a53` for the H700. The script fails if the result is not
  aarch64 or lacks ALSA.
- **Tests:** unit tests natively, the same tests built for aarch64 under
  `qemu-aarch64-static`, then the real binary draws a frame with
  `SDL_VIDEODRIVER=dummy`. This proves it links and runs against arm64 SDL,
  not that it works on the handheld.
- **Reproducible:** `-ffile-prefix-map`, a stripped binary and a zip with
  fixed timestamps give identical SHA-256s on every run.
- **Package:** `dist/genvolve-knulli-aarch64.zip` in the Ports layout
  (`GENVOLVE.sh`, `genvolve/genvolve`; the make target is still `seq4h`). CI
  uploads the zip inside the artifact, because GitHub artifacts drop the
  execute bit.
- Behind a proxy that blocks plain HTTP, the apt sources need switching to
  https (the cloud build container needed this; GitHub's runners do not).

## Handy commands

```sh
cd sequencer
make test                      # engine and generator tests
make check                     # whole hardware-free harness, results in out/
make                           # needs libsdl2-dev and libasound2-dev
knulli/build.sh                # aarch64 binary + Ports zip in dist/ (Docker)
./seq4h --midi none --demo --autoplay --verbose     # no hardware: print MIDI
./seq4h --midi list                                 # sequencer and raw MIDI ports
./seq4h --midi FM --midi-test                       # one note per channel 1-4
SDL_VIDEODRIVER=dummy ./seq4h --midi none --demo --screenshot out.bmp \
    --keys "Down,c,Down,Right"  # replay key names, save a screenshot
```

`--keys` takes comma-separated SDL key names; `+name` presses only and
`-name` releases only. Keyboard map: arrows = D-pad, Z = A, X = B, C = X,
V = Y, Q/W = L1/R1, 1/2 = L2/R2, Tab = Select, Space = Start,
E/R/U/K = page/roll/undo/lock,
Esc = quit. `./seq4h --dump-input` prints the whole map.

## Files

- `src/engine.c`, `engine.h`: tracks, steps, tick processing, save/load
- `src/gen.c`, `gen.h`: scales, generators, evolution
- `src/device.c`, `device.h`: device presets (M > DEVICE + CLOCK) and the per-output `seq4h.midi` file; `tests/test_device.c`
- `src/song.c`, `song.h`: M > SONG SAVE song files (save, read, apply a whole session); `tests/test_song.c`
- `src/drum.c`, `drum.h`: drum tracks: editing, DRUM MAP (FELUCCA, GM and BLACKBOX presets, Felucca sound table), audition, drum
  kit generator, drum evolution, morph and transforms
- `tests/test_drum.c`: drum track tests
- `src/live.c`, `live.h`: M > LIVE + RECORD engine side (count-in, song length, stop at the bar, Song Position, start mark); `tests/test_live.c`
- `src/ui_live.c`: the M > LIVE pages, included by `ui.c`
- `tests/hardware-sheet-live.md`: on-device tests for M > LIVE + RECORD
- `src/history.c`, `history.h`: the undo history (pattern snapshots, undo/redo, merging); `tests/test_history.c`
- `src/help.c`, `help.h`: the HELP page text, per page
- `tests/hardware-sheet-nav.md`: on-device tests for the jump panel, HELP and undo
- `tests/hardware-sheet-all.md`: one 94-test sheet for everything since build #133 (generated; edit `tools/testsheet/tests.py` and run `python3 tools/testsheet/make_sheet.py tests/hardware-sheet-all.md OUT.html`)
- `tools/testsheet/`: source of the combined sheet and its phone page (Pass/Fail/Skip, comments, saves into the artifact, Copy results)
- `tests/hardware-sheet-overnight.md`: the 2026-11-22 overnight build's four sheets in one (8 tracks, rhythm, live, navigation)
- `src/mod.c`, `mod.h`: M > MODULATION: LFOs, CC destinations, the MIDI input parser, monitor and learn; `tests/test_mod.c`
- `tests/hardware-sheet-mod.md`: 10 on-device tests for the modulation module
- `src/player.c`: timing thread and lock
- `src/midi_alsa.c`, `midi_null.c`: MIDI output backends, and MIDI input (raw MIDI of the output's card, or a sequencer port) for M > MODULATION
- `src/ui.c`: SDL2 interface and built-in 5x7 font
- `docs/USER_GUIDE.md`, `docs/DEVELOPER_GUIDE.md`: the user and developer guides (2026-12-06). Update them when a user-visible feature or the code structure changes, then rebuild the PDFs with `python3 tools/docs/make_pdf.py OUTDIR` (needs `pip install markdown` and Playwright's Chromium)
- `tools/docs/make_pdf.py`: guides to PDF
- `web/`: Genvolve in the browser for Ableton (WebAssembly core, Web MIDI, page); see *Genvolve in the browser*
- `src/midi_capture.c`: capture-to-file and tee MIDI backends
- `tools/render.c`: offline renderer (`seq4h-render`)
- `tools/midicheck.py`, `tools/shotcheck.py`: capture and screenshot checks
- `tests/test_engine.c`: engine unit tests
- `tests/test_gen.c`: tests for the newer generators, transforms and evolution
- `src/input.c`, `input.h`: button mapping and the `seq4h.input` file
- `tests/test_input.c`: mapping tests
- `src/battery.c`, `battery.h`: battery level from sysfs; `tests/test_battery.c`
- `src/usbinfo.c`, `usbinfo.h`: USB devices from sysfs for M > MIDI and the log; `tests/test_usbinfo.c`
- `knulli/seq4h.input`: RG40XX-V button map
- `tests/harness.sh`, `tests/test_midicheck.py`, `tests/fixtures/`: harness
- `tests/hardware-sheet-133.md`: 20 on-device tests (PASS/FAIL) for build #133
- `knulli/GENVOLVE.sh`: Ports launcher script (was `SEQ4H.sh`); copies saved work from an old `seq4h/` folder on first start
- `knulli/SHOW-BUTTONS.sh`: Ports entry that starts Genvolve with button codes shown
- `knulli/USB-MIDI-CHECK.sh`: USB/MIDI diagnostic for the device
- `knulli/build.sh`, `knulli/Dockerfile`: aarch64 cross-build and packaging
- `mac/PLAN.md`: Genvolve Live (Mac mini) phase 0 audit and milestone 1 test plan
- `mac/`: Genvolve Live (Mac mini): `main.c`, `host.c`, `clock_mac.c`, `Makefile`, `tests/`, `README.md` (install on the Mac mini); CI `genvolve-mac.yml`
