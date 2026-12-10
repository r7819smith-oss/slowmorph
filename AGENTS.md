# AGENTS.md

Guidance for coding agents (Codex) working in this repository.

**Start with [sequencer/docs/HANDOVER.md](sequencer/docs/HANDOVER.md).** It
explains the project, its history, hardware facts, open items and the owner's
preferences. Then [sequencer/docs/DEVELOPER_GUIDE.md](sequencer/docs/DEVELOPER_GUIDE.md)
for architecture and recipes.

## What is here

- `sequencer/` is **Genvolve** (formerly seq4h): a generative 8-track MIDI
  note-pattern sequencer. Main edition runs on an Anbernic RG40XX-V handheld
  (Knulli) and drives an M-VAVE FM1 synth on Felucca firmware. Also a browser
  edition (`sequencer/web`, WebAssembly, for Ableton) and an early Mac mini
  edition (`sequencer/mac`, CoreMIDI). All share the C core in `sequencer/src`.
- `browser/` (SlowMorph sample morpher) and `firmware/` are a separate
  project. Don't change them unless asked.

## Commands

```sh
cd sequencer
make && make test && make test-asan   # desktop build + unit tests (gcc)
make check                            # + hardware-free harness
sh web/build.sh && node web/tests/test_web.mjs   # browser (clang -Werror)
make -C mac test                      # Mac host tests (run on Linux too)
knulli/build.sh                       # aarch64 Knulli build (Docker)
```

Deps: `build-essential libsdl2-dev libasound2-dev`; browser needs clang, lld,
wasi-libc.

## Rules

- Genvolve only generates, edits and evolves notes; the instrument does the
  sound. Tracks T1-T8 = MIDI channels 1-8. The handheld is the clock master.
- Keep `sequencer/NOTES.md` up to date with every change (what, why, and a
  numbered hardware checklist step). Update `sequencer/docs/USER_GUIDE.md`
  and `DEVELOPER_GUIDE.md` when user-visible features change.
- Never break saved files: `seq4h.pat` format stays `seq4h 1`; add new tags
  or trailing fields only; never reuse or reorder saved enum values. Do not
  rename the `seq4h*` source/data names.
- Every generator/evolution change respects all locks and uses `seq_rand()`,
  never `rand()`.
- A PR that touches `sequencer/mac/` must not also touch `sequencer/src`,
  `web`, `knulli` (CI isolation guard).
- Build both gcc and clang: the browser build is `-Werror`.
- One feature per PR; CI green before merge. Say which build to install and
  which checklist step tests it.
- The owner (Roy) is a musician, not a developer, and has no SSH on the
  handheld. Write test steps as plain, numbered, on-device or copy-file
  steps, and link directly to the CI run whose artifact he should install.
