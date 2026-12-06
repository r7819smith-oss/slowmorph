# Genvolve user guide

Genvolve is a generative step sequencer. It writes note patterns, lets you
edit them by hand, and lets them change slowly by themselves while they play.
It makes no sound of its own: it sends MIDI notes and clock to an instrument,
and the instrument does the sound and the effects.

There are two versions, and both use the same engine and the same pattern
files:

- **The handheld version** runs on the Anbernic RG40XX-V under Knulli and
  plays an M-VAVE FM1 running Felucca (or another MIDI instrument) over USB.
  Parts 1 to 12 of this guide are about it.
- **The browser version** runs in Chrome or Edge on the Mac and plays
  Ableton (or any app) through the IAC Driver. Part 13 is about it.

This guide is the place to start. The full reference, with every row and
button of every page, is [README.md](../README.md). Design notes, what has
been tested and the hardware test checklists are in [NOTES.md](../NOTES.md).

*Genvolve was called seq4h until November 2026. The saved files still have
seq4h names (`seq4h.pat` and so on); that is expected.*

---

## Contents

1. [Install on the handheld](#1-install-on-the-handheld)
2. [Connect the FM1](#2-connect-the-fm1)
3. [First five minutes](#3-first-five-minutes)
4. [The buttons](#4-the-buttons)
5. [The pages](#5-the-pages)
6. [Making patterns](#6-making-patterns)
7. [Letting patterns evolve](#7-letting-patterns-evolve)
8. [Drums](#8-drums)
9. [Saving: autosave, pattern slots and songs](#9-saving-autosave-pattern-slots-and-songs)
10. [Playing live and arranging](#10-playing-live-and-arranging)
11. [Modulation (MIDI CCs)](#11-modulation-midi-ccs)
12. [Other instruments, tracks 5-8 and the clock](#12-other-instruments-tracks-5-8-and-the-clock)
13. [The browser version, for Ableton](#13-the-browser-version-for-ableton)
14. [Troubleshooting](#14-troubleshooting)
15. [Words used in Genvolve](#15-words-used-in-genvolve)

---

## 1. Install on the handheld

You need no SSH and no terminal. A computer that can read the handheld's SD
card is enough.

### Get the build

1. On GitHub, open the repository's **Actions** tab and pick the workflow
   **Genvolve aarch64 build**.
2. Open the newest run with a green tick (one on `main` is the released
   version; a run from a pull request is a build to test).
3. Under **Artifacts**, download **genvolve-knulli-aarch64**. It is a zip that
   holds another zip, `genvolve-knulli-aarch64.zip`. Unzip both.

Inside are:

| File | What it is |
|---|---|
| `GENVOLVE.sh` | the Ports menu entry that starts Genvolve |
| `SHOW-BUTTONS.sh` | starts Genvolve with each button's code on screen (for checking buttons) |
| `USB-MIDI-CHECK.sh` | writes a report on USB and MIDI to a log, for when the FM1 is not found |
| `genvolve/genvolve` | the program |
| `genvolve/seq4h.input` | the button map for the RG40XX-V |

### Copy it to the handheld

1. Turn the handheld off and put its SD card in the computer (the card that
   holds your games; Knulli's `roms` folder is on it).
2. Copy `GENVOLVE.sh`, `SHOW-BUTTONS.sh`, `USB-MIDI-CHECK.sh` and the whole
   `genvolve` folder into `roms/ports/`. Replace the files if asked.
3. Put the card back, turn the handheld on and refresh the game list (in
   Knulli's main menu, under the game settings, *Update gamelists*).
4. **GENVOLVE** is now in the **Ports** list.

### Updating to a new build

Do the same copy again. Your saved work lives in `roms/ports/genvolve/`
(`seq4h.pat`, `seq4h.midi`, `seq4h-song1.pat` to `seq4h-song8.pat`), and the
new build never deletes it. Copy over `genvolve/genvolve` and
`genvolve/seq4h.input`; leave the other files in that folder as they are.

Tip: before an update, copy the `genvolve` folder somewhere on the computer
as a backup.

### Coming from the old seq4h build

If you still have `SEQ4H.sh` and a `seq4h/` folder: install as above, delete
`SEQ4H.sh`, and start GENVOLVE once. It copies your saved patterns, songs and
MIDI setting from `seq4h/` into `genvolve/` (it never overwrites anything) and
notes each copy in `genvolve/genvolve.log`. Once everything looks right you
can delete the old `seq4h` folder.

### Files in `roms/ports/genvolve/`

| File | What it holds |
|---|---|
| `seq4h.pat` | the session: all 8 tracks, their 8 pattern slots, chains, styles, scale, tempo, scenes, arrangement, modulation. Plain text |
| `seq4h-song1.pat` ... `seq4h-song8.pat` | saved songs (same format plus a name) |
| `seq4h.midi` | the chosen MIDI output, and the clock settings for each output |
| `seq4h.input` | the button map (only change it if a button is wrong) |
| `genvolve.log` | what happened: MIDI ports found, battery, errors. Send this when something goes wrong |

A song file copied over `seq4h.pat` opens as the session. A `.pat` file saved
from the browser version opens on the handheld too (rename it `seq4h.pat`).

---

## 2. Connect the FM1

### The simple way: USB-C straight to the FM1

1. Plug a USB-C to USB-C cable from the handheld's USB-C port into the FM1.
2. On the FM1 (Felucca), set **MENU > MIDI > MIDI IN** to **CH1-4**. MIDI
   channels 1 to 4 then play FM1 tracks 1 to 4, which is what Genvolve sends
   by default (T1 on channel 1 ... T4 on channel 4).
3. On the FM1's **CLOCK** page (tap HOME to cycle HOME, MIXER, CLOCK), set the
   clock source to **USB**. The FM1 then follows Genvolve's tempo. Without
   this only the notes line up.
4. Start GENVOLVE from Ports. The header shows the MIDI port it found; press
   **Start** and the FM1 plays.

The handheld is the clock master: it sends MIDI clock all the time (also
while stopped) plus Start and Stop.

### Power and noise

Over a direct cable the handheld also powers (and charges) the FM1, which
drains the handheld. Things that help:

- Charge the FM1 before a session.
- A **USB splitter** (power in on one side) is what made the quiet
  "fluttering" noise on the FM1's audio go away on Roy's setup, and it was
  better than the MIDI hub chain.
- A powered hub should also work, but has not been tested yet.

### Through a USB MIDI cable

A cheap USB MIDI cable (DIN IN/OUT plugs) works from the handheld:
cable DIN OUT > a powered USB MIDI host box > USB > FM1. The host box then
powers the FM1. Pick the cable on **M > MIDI OUTPUT**. A host box can never
take the handheld directly (both are hosts).

For the FM1's 3.5 mm TRS MIDI input you need a **TRS Type A** adapter. A Type
B adapter does not work.

### Felucca settings worth knowing

- **Chords:** for Genvolve's POLY tracks, set the FM1 track's voice mode to
  POLY (EDIT > VOICE, first knob VCE). Mono presets load as LEG and play one
  note of each chord. All four FM1 tracks share 8 voices.
- **Drums:** a Genvolve drum track on channel *n* needs FM1 track *n* on its
  DRUM engine. See [Drums](#8-drums).
- Felucca does not send its knob movements back over MIDI and has no MIDI-in
  monitor.

---

## 3. First five minutes

1. Start **GENVOLVE** from Ports. The first time, it opens with the
   **ambient** set: 72 BPM, D major pentatonic, four tracks of different
   lengths that drift against each other and slowly change.
2. Press **Start** to play and again to stop.
3. Move round the **GRID** with the d-pad. **A** turns a step on or off.
   **X** opens that step on the **STEP** page, where you can change its note,
   velocity and length.
4. Press **L1 / R1** to go through the pages **GRID > STEP > TRACK >
   GENERATE**. On GENERATE, press **A** to roll a new pattern for the track,
   and **X** to undo it. **L2 / R2** change track on any page.
5. Tap **M** for the main menu. Pick **MUSIC STYLE** (AMBIENT, TECHNO, DRONE,
   HOUSE and many more), go down to **NEW FROM STYLE** and press **A** twice
   for a whole new set in that style.
6. Hold **M** for the **jump panel**: a tile for every page. Let go of M on
   a tile to go there.
7. Lost? **M > HELP** shows the buttons of the page you came from.
8. To quit, hold **Select** and press **Start**. Everything is saved.

You never need to save by hand: the session is saved two seconds after each
edit, once a minute while playing and when you quit, so it even survives a
flat battery.

---

## 4. The buttons

The buttons are for moving round and editing values; there is no finger
drumming.

### Everywhere

| Button | What it does |
|---|---|
| **Start** | play / stop |
| **L1 / R1** | previous / next page |
| **L2 / R2** | previous / next track |
| **M** (tap) | main menu (opens when you let go) |
| **M** (hold) | jump panel: every page as a tile; d-pad picks, let go of M to go there |
| **B** | back to the grid |
| **Left stick** left / right | previous / next step |
| **Left stick** up / down | velocity of the step or note under the cursor (on list pages it changes the selected row) |
| **Stick press** | roll a new pattern for this track |
| hold **Select** + **A** | roll this track |
| hold **Select** + **X** / **B** | undo / redo (up to 32 edits) |
| hold **Select** + **Y** | lock / unlock the whole track |
| hold **Select** + stick up / down | tempo up / down |
| **Select** + **Start** | save and quit |
| hold **Y** while changing a value | bigger steps (an octave, 10 instead of 1, the next style ...) |

### On the GRID

| Button | On a step | On a track name (left of step 1) |
|---|---|---|
| **A** | step on / off | mute / unmute |
| **B** | back | solo / unsolo |
| **X** | edit the step (STEP page) | roll this track (hold X: undo the roll) |
| **Y** | lock / unlock the step | lock / unlock the whole track |
| **Select** | piano roll (or drum grid) | ALL STEPS: change every step at once |

A full list of every page's buttons is in the README's
[Controls](../README.md#controls) section, and on the device under **M > HELP**.

### If a button does the wrong thing

Open **M > BUTTON CODES** (or start **SHOW-BUTTONS** from Ports if M itself
does not work). Each press shows its code and what Genvolve does with it, for
example `JOY 10 = START`. The codes for Knulli on the RG40XX-V are:

| A | B | Y | X | L1 | R1 | Select | Start | M | Stick press | L2 | R2 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 |

To change one, edit `genvolve/seq4h.input` on the SD card in any text editor
and add a line such as `joy 12 undo` (stick press undoes instead of rolling).
Lines you leave out keep their default. The file format is in the README
under [Button mapping](../README.md#button-mapping).

---

## 5. The pages

### GRID

Four tracks at a time with 16 steps each. **T1-T4** is the first page;
moving down past T4 (or R2) shows **T5-T8**. A dot in the top right means a
track on the other page has notes. Patterns can be up to 32 steps: move the
cursor past step 16 to see steps 17-32.

What you see on a step: a filled block is a note, brighter when louder; a
bar across several steps is a held note; a block moved left or right in its
box plays early or late (OFFSET); a yellow square is a locked step; small
white dots are chord notes. Under each track name is its generator (bright
while it is evolving). Badges: grey **M** muted, yellow **S** soloed, orange
**L** locked track.

### STEP

Everything about one step: on/off, note (by scale degree; hold Y for an
octave), velocity, gate (length within the step), HOLD (tie over up to 31 more
steps), OFFSET (play up to almost half a step early or late), probability
(chance it plays), lock, CHORD, RATCHET (repeat 2-8 times inside the step)
and CONDITION (which passes it plays on: 1:2, 2:4, FIRST, NOT FIRST, PRE,
NOT PRE). The stick or X + left/right walks to the next step without going
back to the grid.

### TRACK

The track's settings: TYPE (NOTES or DRUMS), MIDI channel, LENGTH (1-32
steps), STEP RATE (1/32 to one bar per step), mute, SHUFFLE and NEVER ON GRID
(loose timing), VOICES (MONO or POLY), swing and BPM.

### GENERATE

The track's generator and its settings, evolution, anchor and pull,
transforms, slots and chains, scale and root, chord, swell, rests, HARMONY
and FOLLOW. **A** rolls (or does the action of the row you are on), **X**
undoes.

### PIANO ROLL (note tracks) and DRUM GRID (drum tracks)

Press **Select** on the grid. The piano roll shows one track full screen,
steps across and the scale's notes down the side. **A** puts a note on or
takes it off (on a POLY track, adds or removes a chord note). Hold **Y** +
left/right for shorter/longer notes (this also sets the length of the next
notes you add), hold Y + up/down to move a note, hold **X** + left/right for
the offset and X + up/down for velocity.

The drum grid shows the 8 lanes of a drum track. See [Drums](#8-drums).

### ALL STEPS

**Select** on a track name: change velocity, gate, hold, offset, probability
or step locks for every step of the track at once.

### The main menu (tap M)

| Row | What it is |
|---|---|
| BACK TO EDITING | close the menu |
| MUSIC STYLE | the style NEW FROM STYLE uses |
| T1 ... T8 | what each track gets from NEW FROM STYLE: KEEP, a part of any style, or BLANK |
| NEW FROM STYLE | A twice: replace the tracks the T rows say |
| PATTERN SAVE | the 8 pattern slots of the current track |
| SONG SAVE | 8 saved whole sessions |
| DRUM MAP | which MIDI note each drum lane sends |
| MIDI OUTPUT | pick the MIDI port |
| DEVICE + CLOCK | instrument presets, clock and Start/Stop on or off |
| MODULATION | LFOs sending MIDI CCs |
| LIVE + RECORD | PERFORM, ARRANGE and RECORD pages |
| UNDO HISTORY | the last 32 edits; pick one to go back to it |
| HELP | the buttons of the page you came from |
| BUTTON CODES | show each button's code |
| SAVE AND QUIT | |

---

## 6. Making patterns

Generators **write into the step grid**, so whatever they make you can edit
afterwards. Each track has its own generator; **MANUAL** means none.

### Quickest: a whole set from a style

**M > MUSIC STYLE**, then **NEW FROM STYLE** (A twice). Styles: AMBIENT,
DRONE, TECHNO, MELODIC, HIP HOP, DRUM N BASS, HOUSE, TRIP HOP, FUNK, DEEP
HOUSE, DUB TECHNO, TRANCE, SYNTHWAVE, LO-FI, UK GARAGE, REGGAE, and BLANK
(empty tracks to build from scratch). A full replace also sets the style's
tempo, swing, scale and root.

**Mix styles per track.** Each T row in the menu picks what that track gets:
for example techno drums on one track, a drone on another and an ambient
motif on a third. Rows set to **KEEP** are left exactly as they are, and so
are locked tracks.

### One track at a time: GENERATE

Pick a generator, set its rows, press **A** to roll, **X** to undo. Each roll
gives a new pattern in the same spirit.

| Generator | Good for |
|---|---|
| EUCLID | evenly spread rhythms |
| WALK | wandering melodies |
| MARKOV | a new phrase in the style of the track's current one |
| CHAOS | patterns from order to chaos (the R row) |
| CELLULAR | rhythms that scroll on a generation each roll |
| WEIGHTED | notes picked by chance, favouring root, fifth and third |
| FOLLOW | a part that follows another track's rhythm (a bass on the kick) |
| ARP | arpeggios |
| TURING | a looping melody that mutates a little each roll |
| MOTIF | a short phrase developed across the bar |
| DRONE | one to four long held notes |
| DRIFT | a few long notes that wander slowly |
| BELL | sparse, soft, chance-played high notes |
| CHORDS | a chord progression as real chords (sets the track to POLY) |

What each one's settings do is in the README's table under
[Making and evolving patterns](../README.md#making-and-evolving-patterns).
The notes always come from the track's **LOWEST NOTE** and **RANGE**, in the
song's scale.

### Keep what you like: locks

- **Y** on a step locks it: rolls, evolution and transforms never change it.
- **Y** on a track name (or Select + Y) locks the whole track. You can still
  edit it by hand.
- On the drum grid, **Y** locks a lane.

### Transforms

On GENERATE, the TRANSFORM row: reverse, invert, transpose, shift, thin, fill,
humanize, clear, spread (every note a different small offset), on grid, write
chord, Euclid, ratchet and vary. Pick one and press A.

### Chords

Set the track's **VOICES** to **POLY** (TRACK page). Then give steps chords
with the STEP page's CHORD row, by hand in the piano roll (A adds a note to
the step's chord, up to 4), with the CHORDS generator or the write-chord
transform. Remember to set the FM1 track to POLY too.

### Harmony across tracks

**HARMONY** on GENERATE picks a chord progression for the whole song (I-IV,
I-V, I-VI-IV-V, II-V-I, DRIFT and more), changing every 1, 2, 4 or 8 bars;
the header shows the current chord. Each track's **FOLLOWS** row decides how
it follows: OFF, MOVE (transposed with the chord), CHORD TONES (pulled onto
the chord's notes) or ROOT. **KEY CHANGE > MOVE ALL** moves every track to a
new key at the next bar.

---

## 7. Letting patterns evolve

This is where Genvolve differs from an ordinary step sequencer.

- **Probability** (STEP page): a step plays only that percent of the time.
- **EVOLVE** (GENERATE page): every 1 to 64 bars, change the track a little.
  **AMOUNT** is the chance each step changes (below 10% it moves in 1%
  steps, for very slow drifts). Tick what may change: PITCH, RHYTHM,
  VELOCITY, ROTATE, REGEN (re-run the generator), CHANCE, OFFSET, RATCHET +
  COND. **MIN / MAX HITS** stop a track emptying out or filling up.
- **ANCHOR and PULL:** set the anchor to remember the track as it is now. Each
  bar, steps that have drifted go back with chance PULL, so a track wanders
  and comes home.
- **SHUFFLE** (TRACK): every note gets a fresh small random offset each time
  it plays; **NEVER ON GRID** keeps notes slightly off the beat.
- **SWELL** (GENERATE): a slow rise and fall of velocity over 2 to 32 bars.
- **RESTS** (GENERATE): the chance each bar that the track sits out for 1 to
  4 bars.
- **Polymeter:** give tracks different LENGTHs (the ambient set uses 16, 13,
  11 and 23) or STEP RATEs, and they drift against each other and meet again
  later. **REALIGN** brings them back to step 1 every so many bars.
- **Conditions** (STEP): a step can play only on some passes (1:2, 3:4 ...),
  only the first time, or take turns with another step (PRE / NOT PRE).
- **Chains:** play a track's slots 1 to N in turn, each for some bars, either
  jumping or morphing gradually into the next.

A good ambient recipe: long track lengths that differ, DRONE or DRIFT on one
track, BELL on another with RESTS, EVOLVE every 8-32 bars at a low AMOUNT,
an anchor with PULL around 20-40%, and a slow SWELL.

---

## 8. Drums

### Make a drum track

On the TRACK page set **TYPE** to **DRUMS**. The track now plays 8 lanes
instead of one note per step: KICK, SNARE, HAT CL, HAT OP, CLAP, RIM, TOM and
BELL. Switching TYPE back keeps both patterns.

On the handheld, the styles that have drums put them on **T4**, so for the FM1
set **FM1 track 4 to its DRUM engine**.

### Drum grid

Press **Select** (or A or X) on a drum track in the grid.

| Button | What it does |
|---|---|
| d-pad | lane up/down, step left/right |
| **A** | hit on / off |
| hold **X** + up / down | velocity |
| hold **X** + left / right | chance |
| **Y** | lock / unlock the lane |
| left from step 1 | onto the lane name: **A** mute the lane, **B** solo it, **X** hear it, **Y** lock it |

### Generating drums

On GENERATE, a drum track's generator is the **DRUM KIT** in the track's
style. **A** rolls a kit pattern, **BUSY** makes it sparser or busier.
**EUCLID LANE / HITS / ROTATE** give single lanes an even Euclidean rhythm
instead (for example 5 hits for the rim). Evolution and most transforms
work per lane.

### DRUM MAP: which note each lane plays

**M > DRUM MAP.** One map for every drum track. Presets:

| Preset | Notes |
|---|---|
| FELUCCA (default on the handheld) | KICK 36, SNARE 38, HAT CL 42, HAT OP 46, CLAP 39, RIM 37, TOM 45, BELL 56 |
| GM (default in the browser, matches an Ableton Drum Rack) | the same with a crash (49) instead of the bell |
| BLACKBOX | Roy's Blackbox 2 909 kit: KICK 36, SNARE 47, CL HAT 39, OP HAT 44, CLAP 41, RIM 46, TOM 51, CRASH 42 |

Left/right changes a lane's note and plays it, so you can find sounds by ear.
Hold Y + left/right to jump to the next Felucca sound.

To check on the FM1 which lanes sound: in its EDIT layer, the black keys 1-8
mute the drum lanes KICK, SNARE, CLAP, HAT CL, HAT OP, TOM, RIM, BELL (lit =
sounding).

---

## 9. Saving: autosave, pattern slots and songs

**Autosave.** The session (`seq4h.pat`) is saved by itself: two seconds after
each edit, once a minute while playing and when you quit.

**Pattern slots** (M > PATTERN SAVE). Each track has 8 slots.

| Button | What it does |
|---|---|
| **X** | save the track's pattern into the slot (a full slot asks for X again) |
| **A** | load the slot (X on GENERATE undoes it) |
| **Y** | rename (8 characters; up/down changes the letter) |
| **Select** | copy to another slot, or clear |

Slots are also what **scenes** use: scene 3 means slot 3 of each track.

**Songs** (M > SONG SAVE). A song is everything: all eight tracks with their
slots and chains, tempo, scale, style, channels, mutes, drum map,
arrangement. 8 songs, each its own file. **X** saves, **A** loads (A again to
confirm; while playing it carries on in time), **Y** renames, and **Select**
has copy, clear and **UNDO LOAD** (back to the session before the last
load).

**Backups.** Copy `roms/ports/genvolve/` to a computer now and then. Every
file is plain text.

---

## 10. Playing live and arranging

**M > LIVE + RECORD** opens three pages; L1/R1 moves between them.

### PERFORM

| Row | Buttons |
|---|---|
| T1-T8 | **A** mute, **B** solo, hold **X** a FILL, left/right DENSITY (thinner or busier, the pattern is not changed), hold Y + left/right EVOLVE amount |
| ALL TRACKS | the same for every track |
| SCENE | pick 1-8; **A** switches every track to that slot at the next switch bar; **X** saves every track into it |
| SONG | pick a saved song; **A** switches to it in time |
| SWITCH AT | every 1, 2, 4 or 8 bars |

A waiting switch counts down in the header.

### ARRANGE

Up to 16 sections, each a scene played for 1-64 bars (and repeated up to 16
times), with a transition in its last bar: drum fill, fill on every track,
DRUM DROP (drums silent for the last bar) or FILTER SWEEP (a CC falls through
the last bar). With ARRANGE ON, Start plays from section 1, and at the end it
loops or stops. A on a section adds a copy below, Select removes it, X
changes its transition. The arrangement is saved with the song.

Scenes can also say exactly which slot each track plays and which tracks are
off. That table is edited in the browser version (ARRANGE tab, SCENES); the
handheld plays it from the same file.

### RECORD (for recording the FM1 into something else)

COUNT-IN (1, 2 or 4 bars, optional click; the receiver gets Start only when
it ends), SONG LENGTH (stops on a bar line), STOP AT BAR END, SONG POSITION
(a DAW always starts at bar 1), and a **start mark** so that an evolving take
plays the same way every time.

---

## 11. Modulation (MIDI CCs)

**M > MODULATION** has 4 LFOs and 16 destinations. Each destination moves
one MIDI CC between LOW and HIGH on a track's channel (or a fixed channel).
LFO shapes: sine, triangle, ramps, square, sample and hold, smooth random;
synced to the tempo (1/16 to 64 bars) or free (0.1 s to 10 minutes).

For Felucca: pick a free CC on the destination, put Felucca's own LEARN on
the parameter you want (GLO + D4), then press **SEND ONCE** on the
destination. Felucca's fixed CCs include 74 brightness, 71 resonance, 7
level, 10 pan and 91/93/94 reverb/chorus/delay sends.

The **MIDI IN** page shows what the instrument sends back, and **LEARN CC**
takes the CC number from a control you move (Felucca itself does not send its
knobs).

---

## 12. Other instruments, tracks 5-8 and the clock

**Tracks 5-8** start empty on MIDI channels 5-8, so an FM1-only setup is not
affected. Use them for a second instrument such as the Blackbox 2 or the
Digitone; in the menu's T5-T8 rows any style's part can go on them.

**M > MIDI OUTPUT** picks the port (the FM1, a USB MIDI cable ...). It lists
the USB devices it sees and gives hints. If the instrument is unplugged
while Genvolve runs, the header says `MIDI: WAITING FOR ...` and it
reconnects by itself.

**M > DEVICE + CLOCK** sets an instrument up in one go:

| Preset | Drum map | Clock | Start/Stop |
|---|---|---|---|
| FELUCCA | FELUCCA | on | on |
| JANGADA | GM | on | on |
| DIGITONE | GM | on | off |
| BLACKBOX 2 | BLACKBOX | on | on |

MIDI CLOCK and START/STOP can each be turned off, and the settings are kept
for each output separately, so switching output brings back its own setup.
The right side of the page lists what to set on the instrument itself.

**Battery:** the header shows `BAT nn%` (`+` while charging, amber under 20%,
red under 10%), the same number Knulli shows.

---

## 13. The browser version, for Ableton

Open <https://r7819smith-oss.github.io/slowmorph/genvolve/> in **Chrome or
Edge** (Safari and Firefox have no Web MIDI). The tab must stay open but can
be in the background. The header shows **BUILD** with the date and commit; if
it looks older than the latest change, reload with Cmd+Shift+R.

It is the same engine as the handheld, controlled with mouse and keyboard
(menus, number boxes, faders) instead of the handheld's buttons. Hover over
anything (tap on a phone) and the box at the bottom says what it does.

### Mac setup (once)

1. **Audio MIDI Setup** > Window > Show MIDI Studio > double-click **IAC
   Driver** > tick **Device is online**. Add a second bus with **+** so there
   is **Bus 1** and **Bus 2**. Apply.
2. **Ableton > Settings > Link, Tempo & MIDI**: *In: IAC Driver (Bus 1)*
   **Track** on; *Out: IAC Driver (Bus 2)* **Sync** on.
3. In Ableton, one MIDI track per Genvolve track: *MIDI From* IAC Driver
   (Bus 1), channel 1 ... 8, Monitor **In**.
4. Open the page, allow MIDI. In **SETUP**, OUT is IAC Driver Bus 1 and CLOCK
   IN is Bus 2 (picked by themselves).
5. Press **Play in Ableton**. Genvolve follows Ableton's tempo, Start, Stop
   and song position.

**Ableton is the clock** by default. **GENVOLVE IS THE CLOCK** is the other
choice; with SEND CLOCK on, Ableton can follow it (EXT on in Ableton).

### The screen

The T1-T8 grid is always at the top. Click a track name to select it, click
steps to switch them. Under the grid one tab at a time (key in brackets):

| Tab | What is on it |
|---|---|
| EDIT (E) | piano roll or drum lanes, with the STEP card; VELOCITY, CHANCE and a CC LANE to draw under the roll |
| TRACK (T) | TRACK (INSTRUMENT, INSTRUMENT STYLE, channel, length, rate, voices, pattern slots, chain), GENERATE and EVOLVE |
| VARY (V) | TRANSFORM, MUTATE, A/B, MORPH, TEMPO GLIDE, CALL AND RESPONSE, GROOVE |
| PERFORM (P) | scenes, DENSITY, FILL, AUTO FILL, CAPTURE NOW |
| ARRANGE (A) | sections, the SCENES table, ARRANGE ON/OFF, transitions, scene launch notes for Ableton |
| SONG (S) | tempo, swing, scale, root, HARMONY, REALIGN |
| MOD (M) | LFOs and CC destinations, SEND ONCE for Ableton's MIDI Map mode |

Top bar: **SETUP** (MIDI ports, a port per track, clock, a MIDI keyboard, the
drum map), **FILE** (OPEN, SAVE, SHARE, EXPORT MIDI), SONG STYLE, **SEED** and
**NEW SET**, LIBRARY, PANIC and HELP.

Keys: Space play/stop (when Genvolve is the clock), arrows move the
selection, Enter toggles the step, R rolls the selected track, 1-8 pick a
track, Cmd+Z undo, Cmd+Shift+Z redo.

### Browser-only things

- **INSTRUMENT + INSTRUMENT STYLE** per track (DRUMS, PERC, BASS, KEYS, STAB,
  PADS, ARP, SYNTH, LEAD, TEXTURE in any genre). **RESET TO INSTRUMENT**
  makes a fresh pattern from that recipe. Changing the GENERATE settings on
  such a track marks it with `*` (its own generator).
- **NEW SET** fills all 8 tracks: drums on T1, the style's parts, extra
  instruments on T5-T8 (percussion on T5). Type a word in **SEED** first and
  the same word always gives the same set.
- **EXPORT MIDI** writes exactly N bars as .mid files to drag into Ableton
  clips; the **LOOP** pill says how many bars the pattern takes to repeat.
  ARRANGE's EXPORT SONG writes the whole arrangement or each scene as clips.
- **SHARE** makes a link that opens the exact set; **LIBRARY** keeps named,
  tagged sets in the browser.
- **A MIDI keyboard** (SETUP > KEYS) can play, record steps, or transpose.
- **Per-track ports:** send some tracks to the FM1 or another device and
  the rest to Ableton.
- The Ableton genre starter pack (which Ableton instruments to load on T1-T8
  for each genre) is in [ableton-starter-pack.md](ableton-starter-pack.md).

### Moving sets between the browser and the handheld

FILE > SAVE writes the handheld's own `.pat` format. Rename it `seq4h.pat` and
copy it into `roms/ports/genvolve/`. The other way, FILE > OPEN reads a
handheld `seq4h.pat` or song file. Browser-only settings (ports, instruments)
are kept in the file but ignored by the handheld.

### If the page misbehaves

If it crashed, reopen it: it says LAST VISIT STOPPED EARLY and starts with a
fresh pattern, keeping the old one. Add `?restore` to the address to try the
old one again.

---

## 14. Troubleshooting

| Problem | What to try |
|---|---|
| No sound from the FM1 | Header says the MIDI port? Check M > MIDI OUTPUT. FM1 MIDI IN = CH1-4. Track not muted (grey M) and not silenced by a solo elsewhere. |
| FM1 plays but at its own tempo | FM1 CLOCK page: clock source USB. M > DEVICE + CLOCK: MIDI CLOCK = SEND. |
| `MIDI: WAITING FOR ...` | The instrument is unplugged or not seen. Replug it; it reconnects. If never found, run USB-MIDI-CHECK from Ports and send `genvolve.log`. |
| Only one note of each chord | Genvolve track VOICES = POLY, and the FM1 track's voice mode (VCE) = POLY. |
| Drums sound wrong | The FM1 track on that channel must be on its DRUM engine; check M > DRUM MAP's preset. |
| A note hangs | Stop and Start again; unplugging and replugging also clears stuck notes. |
| Quiet fluttering noise on the FM1 audio | Power: use a USB splitter or charge the FM1 first. |
| A button does the wrong thing | M > BUTTON CODES, then a line in `seq4h.input`. |
| A roll changed nothing | The track or step is locked (orange L or yellow squares), or the generator is MANUAL. |
| Something went wrong after an edit | Select + X undoes; M > UNDO HISTORY goes back further. |
| Lost a song by loading over it | SONG SAVE > Select > UNDO LOAD. |
| Browser: notes late or loose | Ableton: a small negative MIDI Clock Sync Delay on Bus 2. |

---

## 15. Words used in Genvolve

| Word | Meaning |
|---|---|
| Roll | run the track's generator once to write a new pattern |
| Evolve | small automatic changes every few bars while playing |
| Anchor / pull | a saved version of the track that evolution is pulled back to |
| Lock | a step, lane or track that rolls and evolution never touch |
| Slot | one of a track's 8 stored patterns |
| Chain | play a track's slots one after another |
| Scene | slot *k* of every track (or a custom table): a whole section of music |
| Song | a whole saved session in its own file |
| Style | a genre recipe: tempo, key, and a part for each track |
| Part | one of a style's four tracks (for example AMBIENT LOW, TECHNO KICK) |
| MONO / POLY | one note at a time, or chords and overlapping notes |
| Offset | how early or late a note plays against the grid |
| Ratchet | a step repeated quickly inside its own length |
| Condition | which passes of the pattern a step plays on |
| Polymeter | tracks of different lengths or rates drifting against each other |
| Clock master | the device whose tempo everything follows (the handheld, or Ableton in the browser) |
