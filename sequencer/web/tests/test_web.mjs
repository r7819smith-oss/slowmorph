// Tests the browser build without a browser: genvolve.wasm through core.js,
// and clock.js fed fake Ableton clock. Run: node web/tests/test_web.mjs
// (after sh web/build.sh).
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { loadCore, seedOf, P, PARAMS, KIND, TRACKS } from '../core.js';
import { Clock } from '../clock.js';
import { encodeSet, decodeSet, setLink } from '../share.js';
import { readLibrary, writeLibrary, entryFor, entryText, matches } from '../library.js';
import { renderBars, renderTracks, renderSong, renderScene, storedScenes, writeMidi, writeZip, channelNames } from '../midifile.js';
import { writeFileSync, mkdtempSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const wasm = readFileSync(fileURLToPath(new URL('../dist/genvolve.wasm', import.meta.url)));
let fails = 0, passes = 0;
const ok = (cond, what) => { if (cond) passes++; else { fails++; console.log('FAIL', what); } };

async function fresh() {
  const core = await loadCore(wasm);
  const sent = [];
  const clock = new Clock(core, (m, t) => sent.push({ m, t }));
  return { core, clock, sent };
}
const noteOns = (sent) => sent.filter((e) => (e.m[0] & 0xF0) === 0x90 && e.m[2] > 0);
const MS_CLOCK = 60000 / (120 * 24);

// 1. first run: the handheld's ambient set
{
  const { core } = await fresh();
  let on = 0;
  for (let t = 0; t < 4; t++) for (let i = 0; i < core.x.gv_len(t); i++) on += core.x.gv_step_on(t, i);
  ok(on > 4, `ambient set has notes (${on})`);
  ok(core.styles().includes('AMBIENT'), 'styles listed');
  ok(core.x.gv_drum_map() === 1, 'drum map starts as GM');
}

// 2. Ableton is the clock: Start, 8 bars of clock, Stop
{
  const { core, clock, sent } = await fresh();
  ok(clock.mode === 'ableton', 'Ableton is the default clock');
  let t = 1000;
  clock.pump(t);
  sent.length = 0;
  clock.midiIn([0xFA], t);
  const clocks = 24 * 4 * 8;
  for (let k = 0; k < clocks; k++) { clock.midiIn([0xF8], t); t += MS_CLOCK; clock.pump(t - 1); }
  ok(core.playing(), 'playing after Start + clock');
  ok(core.tickPos() > (clocks - 1) * 4 && core.tickPos() <= (clocks + 1) * 4, `4 engine ticks a clock, at most 2 clocks ahead (${core.tickPos()})`);
  ok(!sent.some((e) => e.m[0] >= 0xF8 || e.m[0] === 0xFA), 'sends no clock or Start back to Ableton');
  const ons = noteOns(sent);
  const chans = new Set(ons.map((e) => e.m[0] & 15));
  ok(ons.length > 10, `notes played (${ons.length})`);
  ok([...chans].every((c) => c < TRACKS), `channels are 1-8 (${[...chans].map((c) => c + 1)})`);
  ok(Math.abs(Math.round(clock.extBpm) - 120) <= 1, `tempo read from clock (${clock.extBpm.toFixed(1)})`);
  ok(core.bpm() === 120, 'engine tempo follows');
  // every note starts on a clock or between clocks, never in the past of Start
  ok(ons.every((e) => e.t >= 1000), 'no note before Start');
  sent.length = 0;
  clock.midiIn([0xFC], t);
  ok(!core.playing(), 'Stop stops');
  ok(sent.some((e) => (e.m[0] & 0xF0) === 0xB0 && e.m[1] === 123), 'Stop sends all notes off');
  sent.length = 0;
  for (let k = 0; k < 96; k++) { t += MS_CLOCK; clock.midiIn([0xF8], t); clock.pump(t); }
  ok(noteOns(sent).length === 0, 'no notes while Ableton is stopped');
}

// 3. note timing: a step on step 1 plays at the Start clock, step 5 one beat later
{
  const { core, clock, sent } = await fresh();
  core.load('seq4h 1\nbpm 120\n');
  for (let t = 0; t < TRACKS; t++) for (let i = 0; i < 32; i++) if (core.x.gv_step_on(t, i)) core.x.gv_toggle(t, i);
  core.x.gv_toggle(0, 0);
  core.x.gv_toggle(0, 4);
  let t = 5000;
  clock.midiIn([0xFA], t);
  for (let k = 0; k < 48; k++) { clock.midiIn([0xF8], t); t += MS_CLOCK; }
  const ons = noteOns(sent).filter((e) => (e.m[0] & 15) === 0);
  ok(ons.length === 2, `two notes on T1 (${ons.length})`);
  ok(ons[0] && Math.abs(ons[0].t - 5000) < 0.01, `step 1 on the first clock (${ons[0] && ons[0].t})`);
  ok(ons[1] && Math.abs(ons[1].t - (5000 + 24 * MS_CLOCK)) < 0.01, `step 5 one beat later (${ons[1] && ons[1].t})`);
}

// 3b. Ableton clock reaching a busy page late: notes still go out on time.
// Clocks are stamped when they arrive (timeStamp) but the page only sees
// them 0-15 ms later; the pump runs every 5 ms with the odd 30 ms stall.
// Every note must be handed to Web MIDI before it is due, on a steady grid.
{
  const { core, clock } = await fresh();
  core.load('seq4h 1\nbpm 120\n');
  for (let t = 0; t < TRACKS; t++) for (let i = 0; i < 32; i++) if (core.x.gv_step_on(t, i)) core.x.gv_toggle(t, i);
  for (let i = 0; i < 16; i++) core.x.gv_toggle(0, i);   // T1: every 16th
  let now = 0, rnd = 12345;
  const rand = () => ((rnd = (rnd * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff);
  const log = [];
  clock.send = (m, t) => log.push({ m, t, at: now });
  const T0 = 2000, CLOCKS = 24 * 4 * 4;               // 4 bars
  const events = [{ at: T0, ts: T0, d: [0xFA] }];
  for (let k = 0; k < CLOCKS; k++) {
    const ts = T0 + k * MS_CLOCK + (rand() - 0.5) * 0.6;  // CoreMIDI stamps: well under 1 ms off
    events.push({ at: ts + rand() * 15, ts, d: [0xF8] });
  }
  events.sort((a, b) => a.at - b.at);
  let e = 0, nextPump = 0;
  while (e < events.length) {
    if (events[e].at <= nextPump) { now = events[e].at; clock.midiIn(events[e].d, events[e].ts); e++; continue; }
    now = nextPump; clock.pump(now);
    nextPump += rand() < 0.02 ? 30 : 5;
  }
  const ons = noteOns(log).filter((x) => (x.m[0] & 15) === 0);
  // (the note on Start's own first clock cannot be known before that clock arrives)
  const late = ons.slice(1).filter((x) => x.t < x.at - 0.01);
  ok(ons.length >= 60, `T1 16ths played (${ons.length})`);
  ok(late.length === 0, `notes handed out before they are due (${late.length} late of ${ons.length - 1})`);
  const devs = ons.map((x, k) => x.t - (T0 + k * 6 * MS_CLOCK));
  const worst = Math.max(...devs.map(Math.abs));
  ok(worst < 1.5, `16ths within 1.5 ms of the clock grid (worst ${worst.toFixed(2)} ms)`);
  // Stop: notes off go after anything sent early
  const lastOn = Math.max(...log.map((x) => x.t));
  log.length = 0;
  clock.midiIn([0xFC], now);
  const off = log.find((x) => (x.m[0] & 0xF0) === 0xB0 && x.m[1] === 123);
  ok(off && off.t > lastOn, 'Stop: notes off after the last note sent ahead');
}

// 3c. Ableton changes tempo mid-bar (120 -> 90): Genvolve stays locked,
// never more than 2 clocks ahead or 1 behind, and time only goes forward.
{
  const { core, clock, sent } = await fresh();
  let t = 1000, worstLead = 0;
  clock.midiIn([0xFA], t);
  for (let k = 0; k < 24 * 16; k++) {
    clock.midiIn([0xF8], t);
    const lead = core.tickPos() - (k + 1) * 4;
    worstLead = Math.max(worstLead, Math.abs(lead));
    t += k < 24 * 8 ? MS_CLOCK : 60000 / (90 * 24);
    for (let p = t - 15; p < t; p += 5) clock.pump(p);
  }
  ok(worstLead <= 8, `tempo change: engine within 2 clocks of Ableton (${worstLead} ticks)`);
  const times = sent.filter((e) => (e.m[0] & 0xF0) === 0x90).map((e) => e.t);
  ok(times.every((x, k) => k === 0 || x >= times[k - 1] - 0.01), 'tempo change: note times only go forward');
}

// 3d. MOD card: an LFO moves a CC on T1's channel between LOW and HIGH
{
  const { core, clock, sent } = await fresh();
  core.set(P.DEST, 0);
  core.set(P.DON, 1); core.set(P.DCC, 74); core.set(P.DLO, 20); core.set(P.DHI, 100); core.set(P.DTO, 0);
  core.set(P.LFO, core.param(P.DLFO).value);
  core.set(P.LSYNC, 1); core.set(P.LRATE, 4);          // one bar
  core.set(P.LWAVE, 0);
  clock.setMode('internal');
  core.setBpm(120);
  let now = 0;
  clock.togglePlay(now);
  for (; now < 4000; now += 5) clock.pump(now);
  const ccs = sent.filter((e) => (e.m[0] & 0xF0) === 0xB0 && e.m[1] === 74);
  ok(ccs.length > 20, `LFO sends CC 74 (${ccs.length} in 4 s)`);
  ok(ccs.every((e) => e.m[2] >= 20 && e.m[2] <= 100), 'CC stays between LOW and HIGH');
  ok(Math.max(...ccs.map((e) => e.m[2])) - Math.min(...ccs.map((e) => e.m[2])) > 50, 'and moves across most of it');
  ok(ccs.every((e) => (e.m[0] & 15) === core.x.gv_channel(0)), `on T1's channel (${(ccs[0].m[0] & 15) + 1})`);
  ok(core.x.gv_mod_sent() >= ccs.length, 'sent count kept');
  core.set(P.MOD_ON, 0);
  sent.length = 0;
  for (let k = 0; k < 200; k++) clock.pump(now += 5);
  ok(!sent.some((e) => (e.m[0] & 0xF0) === 0xB0 && e.m[1] === 74), 'MODULATION ON off: no CC');
  const saved = core.save();
  ok(/^md 0 1 /m.test(saved), 'destination saved in the pattern file (md line)');
  core.set(P.MOD_ON, 1);
  ok(core.x.gv_mod_send_once() >= 1, 'SEND ONCE sends for MIDI Map');
}

// 3e. LIVE: scenes switch at the bar line, DENSITY thins; ARRANGE plays sections
{
  const { core, clock, sent } = await fresh();
  const x = core.x;
  core.load('seq4h 1\nbpm 120\n');
  for (let t = 0; t < TRACKS; t++) for (let i = 0; i < 32; i++) if (x.gv_step_on(t, i)) x.gv_toggle(t, i);
  for (let i = 0; i < 16; i++) x.gv_toggle(0, i);           // scene 1: T1 every 16th
  x.gv_scene_store(0);
  for (let i = 0; i < 16; i += 2) x.gv_toggle(0, i);        // scene 2: T1 off-beat 16ths
  x.gv_scene_store(1);
  ok(x.gv_scene_tracks(0) === TRACKS && x.gv_scene_now() === 1, 'STORE: slot k of every track');
  ok(x.gv_scene_queue(0) === 0 && x.gv_step_on(0, 0) === 1, 'stopped: a scene comes in at once');
  clock.setMode('internal');
  core.setBpm(120);
  let now = 0;
  clock.togglePlay(now);
  for (; now < 500; now += 5) clock.pump(now);                // into bar 1
  ok(x.gv_scene_queue(1) === 1 && x.gv_scene_queued() === 1, 'playing: scene 2 queued');
  ok(x.gv_switch_in() > 0, 'switch countdown shown');
  for (; now < 2100; now += 5) clock.pump(now);               // past bar 2's line
  ok(x.gv_scene_now() === 1 && x.gv_scene_queued() === -1 && x.gv_step_on(0, 0) === 0, 'scene 2 came in at the bar line');
  // DENSITY -100 thins T1 out
  const count = (ms) => { sent.length = 0; const end = now + ms; for (; now < end; now += 5) clock.pump(now); return noteOns(sent).filter((e) => (e.m[0] & 15) === x.gv_channel(0)).length; };
  const full = count(2000);
  x.gv_set_density(0, -100);
  ok(x.gv_density(0) === -100, 'DENSITY set');
  const thin = count(2000);
  ok(thin < full, `DENSITY -100 plays fewer notes (${full} -> ${thin})`);
  x.gv_set_density(0, 0);
  clock.togglePlay(now);
  // ARRANGE: scene 1 for 1 bar, scene 2 for 2 bars, then stop
  x.gv_arr_insert(0); x.gv_arr_set(0, 0, 0); x.gv_arr_set(0, 1, 1);
  x.gv_arr_insert(1); x.gv_arr_set(1, 0, 1); x.gv_arr_set(1, 1, 2);
  x.gv_arr_set_on(1); x.gv_arr_set_end(1);
  ok(x.gv_arr_n() === 2 && x.gv_arr_total() === 3, 'two sections, 3 bars');
  clock.togglePlay(now);
  for (let k = 0; k < 20; k++) clock.pump(now += 5);
  ok(Math.floor(x.gv_arr_where() / 1000) === 0 && x.gv_scene_now() === 0, 'Start plays section 1 (scene 1)');
  for (let end = now + 2200; now < end; now += 5) clock.pump(now);
  ok(Math.floor(x.gv_arr_where() / 1000) === 1 && x.gv_scene_now() === 1, 'then section 2 (scene 2)');
  for (let end = now + 4500; now < end; now += 5) clock.pump(now);
  ok(!core.playing(), 'STOP at the end of the arrangement');
  ok(/^ar 1 1 2/m.test(core.save()), 'arrangement saved (ar line)');
}

// 4. Song Position Pointer + Continue
{
  const { core, clock } = await fresh();
  clock.midiIn([0xF2, 16, 0], 0);
  clock.midiIn([0xFB], 0);
  ok(core.playing() && core.tickPos() === 16 * 24, `Continue from bar 2 (${core.tickPos()})`);
}

// 5. clock lost while playing: stop so nothing hangs
{
  const { core, clock, sent } = await fresh();
  clock.midiIn([0xFA], 0);
  for (let k = 0; k < 30; k++) clock.midiIn([0xF8], k * MS_CLOCK);
  clock.pump(3000);
  ok(!core.playing(), 'stops when Ableton clock disappears');
  ok(sent.some((e) => (e.m[0] & 0xF0) === 0xB0 && e.m[1] === 123), 'and sends notes off');
}

// 6. Genvolve is the clock, sending clock to Ableton
{
  const { core, clock, sent } = await fresh();
  clock.setMode('internal');
  core.setBpm(120);
  let now = 0;
  clock.togglePlay(now);
  ok(sent.some((e) => e.m[0] === 0xFA), 'internal: sends Start');
  for (; now < 4000; now += 5) clock.pump(now);   // 4 s = 8 beats at 120
  const f8 = sent.filter((e) => e.m[0] === 0xF8);
  ok(Math.abs(f8.length - 8 * 24) <= 2 + 24 * 40 / 500, `internal: 24 clocks a beat (${f8.length})`);
  ok(f8.every((e, k) => k === 0 || Math.abs(e.t - f8[k - 1].t - MS_CLOCK) < 0.01), 'internal: clock evenly spaced');
  ok(noteOns(sent).length > 3, 'internal: notes played');
  clock.togglePlay(now);
  ok(!core.playing() && sent.some((e) => e.m[0] === 0xFC), 'internal: Stop sent');
  clock.setSendClock(false);
  sent.length = 0;
  for (let k = 0; k < 100; k++) clock.pump(now += 5);
  ok(!sent.some((e) => e.m[0] === 0xF8), 'internal without SEND CLOCK: no clock');
  // ignores incoming clock in this mode
  clock.midiIn([0xFA], now);
  ok(!core.playing(), 'internal: ignores Ableton Start');
}

// 7. pattern file round trip, and the handheld's format
{
  const { core } = await fresh();
  const text = core.save();
  ok(text.startsWith('seq4h 1\n'), 'saves seq4h.pat format');
  const b = await fresh();
  ok(b.core.load(text), 'loads it back');
  ok(b.core.save() === text, 'round trip is exact');
  ok(!b.core.load('not a pattern'), 'refuses other files');
  const pat = readFileSync(fileURLToPath(new URL('../../tests/fixtures/', import.meta.url)) + 'drums.pat', 'utf8').toString();
  ok(b.core.load(pat), 'loads an old handheld file');
}

// 8. settings, buttons and undo
{
  const { core } = await fresh();
  ok(core.x.gv_param_count() === PARAMS.length, `core.js knows every setting (${PARAMS.length} of ${core.x.gv_param_count()})`);
  for (let id = 0; id < PARAMS.length; id++) {
    const p = core.param(id);
    if (p.shown) ok(p.label.length > 0 && p.min <= p.max && p.value >= p.min && p.value <= p.max, `${PARAMS[id]} named and in range (${p.label} ${p.value} ${p.min}..${p.max})`);
    if (p.kind === KIND.CHOICE) for (let v = p.min; v <= p.max; v++) if (!core.text(id, v)) ok(false, `${PARAMS[id]} option ${v} has a name`);
  }
  core.set(P.BPM, 97);
  ok(core.bpm() === 97, 'tempo set by number');
  core.set(P.BPM, 999);
  ok(core.bpm() === 300, 'tempo clamped');
  core.x.gv_select(5, 0, 0);   // T6: empty
  core.set(P.LENGTH, 12);
  ok(core.x.gv_len(5) === 12, 'length typed in');
  core.set(P.CHANNEL, 10);
  ok(core.x.gv_channel(5) === 9, 'channel 10');
  core.set(P.GEN, 2);
  ok(core.text(P.GEN, core.param(P.GEN).value) === 'WALK', `generator picked from the menu (${core.text(P.GEN, 2)})`);
  core.x.gv_edit_begin();
  core.x.gv_roll(5);
  core.x.gv_edit_end(0, 10);
  let hits = 0;
  for (let i = 0; i < 32; i++) hits += core.x.gv_step_on(5, i);
  ok(hits > 0, `roll writes notes (${hits})`);
  core.x.gv_undo();
  hits = 0;
  for (let i = 0; i < 32; i++) hits += core.x.gv_step_on(5, i);
  ok(hits === 0, 'undo takes the roll back');
  core.x.gv_select(5, 3, 0);
  core.set(P.NOTE, 64);
  ok(core.x.gv_step_on(5, 3) && core.x.gv_step_note(5, 3) === 64, 'note typed in switches the step on');
  core.set(P.RATCHET, 3);
  ok(core.param(P.RATCHET).value === 3 && core.text(P.RATCHET, 3) === 'x3', 'ratchet x3');
  core.set(P.EVERY, 3);
  ok(core.text(P.EVERY, core.param(P.EVERY).value) === 'EVERY 4 BARS', 'evolve every 4 bars');
  core.set(P.EVO0 + 2, 1);
  ok(core.param(P.EVO0 + 2).value === 1, 'evolve velocity ticked');
  core.x.gv_slot_save(2);
  ok(core.x.gv_slot_used(2), 'slot saved');
  // drum track
  core.x.gv_select(3, 0, 0);
  core.set(P.TYPE, 1);
  ok(core.x.gv_type(3) === 1 && core.param(P.DVEL).shown && !core.param(P.NOTE).shown, 'drum track shows lane settings');
  core.set(P.DLANE, 2);
  core.set(P.DVEL, 90);
  ok(core.x.gv_drum_vel(3, 2, 0) === 90, 'drum hit added by velocity');
  core.set(P.DVEL, 0);
  ok(core.x.gv_drum_vel(3, 2, 0) === 0, 'velocity 0 removes it');
  core.set(P.EHITS, 5);
  let eh = 0;
  for (let i = 0; i < core.x.gv_len(3); i++) eh += core.x.gv_drum_vel(3, 2, i) ? 1 : 0;
  ok(eh === 5, `euclid lane with 5 hits (${eh})`);
}

// NEW FROM STYLE fills all 8 tracks: the style's parts and its other
// instruments, drums on T1 and PERC on T5 (the Ableton starter pack's first
// setup follows this)
{
  const core = await loadCore(wasm);
  const styles = core.styles(), x = core.x;
  x.gv_set_style(styles.indexOf('DUB TECHNO'));
  x.gv_new_from_style();
  const R = { ASIS: 0, DRUMS: 1, BASS: 2, PADS: 3, SYNTH: 4, ARP: 7, PERC: 9 };
  ok([0, 1, 2, 3].every(t => x.gv_role(t) === R.ASIS), 'DUB TECHNO T1-T4 are the style parts (AS MADE)');
  ok(x.gv_role(4) === R.PERC && x.gv_role(5) === R.PADS && x.gv_role(6) === R.SYNTH && x.gv_role(7) === R.ARP,
     'DUB TECHNO T5-T8: PERC PADS SYNTH ARP');
  ok(x.gv_type(4) === 1, 'T5 PERC is a drum track');
  ok([4, 5, 6, 7].every(t => styles[x.gv_role_style(t)] === 'DUB TECHNO'), 'T5-T8 play in DUB TECHNO');
  let t1 = 0;
  for (let i = 0; i < x.gv_len(0); i++) t1 += x.gv_step_on(0, i) && x.gv_step_note(0, i) === 36 ? 1 : 0;
  ok(t1 > 0, `DUB TECHNO T1 is the DRUMS part: kicks on note 36 (${t1})`);
  let hits = 0;
  for (let t = 4; t < 8; t++) for (let i = 0; i < x.gv_len(t); i++) hits += x.gv_step_on(t, i) ? 1 : 0;
  ok(hits > 0, `T5-T8 have patterns (${hits} steps)`);
  x.gv_set_style(styles.indexOf('AMBIENT'));
  x.gv_new_from_style();
  ok(x.gv_role(4) === R.PERC && x.gv_role(6) === R.PADS && styles[x.gv_role_style(6)] === 'DRONE',
     'AMBIENT T5 PERC, T7 PADS / DRONE');
  x.gv_set_style(styles.indexOf('MELODIC'));
  x.gv_new_from_style();
  ok(x.gv_role(0) === R.DRUMS && x.gv_role(4) === R.ASIS, 'MELODIC: DRUMS on T1, the ANSWER part on T5');
  // every genre: an extra PERC is always T5, an extra DRUMS always T1
  let bad = [];
  for (const name of styles) {
    if (name === 'BLANK') continue;
    x.gv_set_style(styles.indexOf(name));
    x.gv_new_from_style();
    for (let t = 0; t < 8; t++) {
      if (x.gv_role(t) === R.PERC && t !== 4) bad.push(`${name} PERC on T${t + 1}`);
      if (x.gv_role(t) === R.DRUMS && t !== 0) bad.push(`${name} DRUMS on T${t + 1}`);
    }
  }
  ok(!bad.length, `drums T1, PERC T5 in every genre ${bad.join(', ')}`);
}

// instrument + style per track, FUNK, piano roll clicks
{
  const core = await loadCore(wasm);
  const styles = core.styles();
  ok(styles.includes('FUNK'), 'FUNK style exists');
  const x = core.x;
  x.gv_select(1, 0, 0);
  core.set(P.ROLE, 2);                       // BASS
  core.set(P.RSTYLE, styles.indexOf('FUNK'));
  ok(x.gv_role(1) === 2 && styles[x.gv_role_style(1)] === 'FUNK', 'T2 is BASS / FUNK');
  ok(x.gv_type(1) === 0 && core.trackName(1) === 'EUCLID', `funk bass uses EUCLID (${core.trackName(1)})`);
  let hi = 0;
  for (let i = 0; i < x.gv_len(1); i++) if (x.gv_step_on(1, i)) hi = Math.max(hi, x.gv_step_note(1, i));
  ok(hi > 0 && hi < 60, `bass notes stay low (${hi})`);
  x.gv_select(2, 0, 0);
  core.set(P.ROLE, 1);                       // DRUMS
  core.set(P.RSTYLE, styles.indexOf('TECHNO'));
  ok(x.gv_type(2) === 1, 'DRUMS makes a drum track');
  const text = core.save();
  ok(/^wr 1 2 /m.test(text) && /^wr 2 1 /m.test(text), 'roles saved as wr lines');
  const c2 = await loadCore(wasm);
  ok(c2.load(text) && c2.x.gv_role(1) === 2 && styles[c2.x.gv_role_style(1)] === 'FUNK', 'roles load back');
  ok(c2.x.gv_param_count() === PARAMS.length, 'param count matches');
  // piano roll
  x.gv_select(1, 0, 0);
  core.set(P.ROLE, 0);
  let free = -1;
  for (let i = 0; i < x.gv_len(1); i++) if (!x.gv_step_on(1, i)) { free = i; break; }
  let n = 48; while (!x.gv_in_scale(n)) n++;
  x.gv_roll_click(1, free, n);
  ok(x.gv_step_on(1, free) && x.gv_step_note(1, free) === n && x.gv_roll_has(1, free, n) === 2, 'roll click puts a note on');
  x.gv_roll_click(1, free, n);
  ok(!x.gv_step_on(1, free), 'second click switches it off');
  const before = core.save();
  x.gv_reapply_role(1);
  ok(core.save() !== before, 'NEW PATTERN on AS MADE rolls a new pattern');
}

// scene table: per scene, tracks ON/OFF and which slot; saved as sm lines
{
  const core = await loadCore(wasm);
  const x = core.x;
  x.gv_select(0, 0, 0);
  x.gv_slot_save(2);                          // T1 slot 3
  ok(!x.gv_scene_custom(1) && x.gv_scene_slot(1, 0) === 1 && x.gv_scene_on(1, 4), 'scene 2 starts as slot 2 of every track');
  x.gv_scene_set(1, 0, 1, 2);                 // scene 2: T1 plays slot 3
  x.gv_scene_set(1, 1, 0, 1);                 // T2 off
  ok(x.gv_scene_custom(1) && x.gv_scene_slot(1, 0) === 2 && !x.gv_scene_on(1, 1), 'table cells set');
  x.gv_scene_queue(1);                        // stopped: now
  ok(x.gv_mute(1) && !x.gv_mute(0), 'scene 2 mutes T2 (OFF) and plays T1');
  const text = core.save();
  ok(/^sm 1 253 2 1 1 1 1 1 1 1$/m.test(text), 'saved as an sm line');
  const c2 = await loadCore(wasm);
  ok(c2.load(text) && c2.x.gv_scene_slot(1, 0) === 2 && !c2.x.gv_scene_on(1, 1), 'and loads back');
  x.gv_scene_reset(1);
  ok(!x.gv_scene_custom(1) && x.gv_scene_slot(1, 0) === 1, 'RESET: slot 2 of every track again');
}

// ARRANGE: repeats, transitions, CAPTURE
{
  const core = await loadCore(wasm);
  const x = core.x;
  x.gv_arr_set_on(1);
  x.gv_arr_insert(0);
  x.gv_arr_set(0, 1, 2); x.gv_arr_set(0, 3, 3); x.gv_arr_set(0, 2, 4);   // 2 bars x 3, FILTER SWEEP
  ok(x.gv_arr_get(0, 4) === 6 && x.gv_arr_total() === 6 && x.gv_arr_get(0, 2) === 4, 'section: 2 bars x 3 = 6, sweep');
  x.gv_set_sweep_cc(21);
  const text = core.save();
  ok(/^as 0 0 2 4 3$/m.test(text) && /^aw 21$/m.test(text), 'repeats and SWEEP CC saved');
  x.gv_mute_toggle(2);
  const k = x.gv_scene_capture(1);
  ok(k === 0 && x.gv_scene_custom(0) && !x.gv_scene_on(0, 2) && x.gv_scene_on(0, 0) && x.gv_arr_n() === 2 && x.gv_arr_get(1, 0) === 0, `CAPTURE: scene ${k + 1}, T3 off, added as section 2`);
  ok(x.gv_scene_capture(0) === 1, 'the next capture takes scene 2');
}

// TRACK INSTRUMENT then GENERATE: ROLL keeps the generator picked under GENERATE
{
  const core = await loadCore(wasm);
  const x = core.x, styles = core.styles();
  x.gv_select(1, 0, 0);
  core.set(P.ROLE, 2);                       // BASS
  core.set(P.RSTYLE, styles.indexOf('FUNK'));
  const made = core.param(P.GEN).value;
  ok(!x.gv_role_own(1), 'a fresh INSTRUMENT uses its own generator');
  const other = made === 1 ? 2 : 1;
  core.set(P.GEN, other);
  ok(x.gv_role_own(1), 'changing GENERATOR makes it the track\'s own');
  x.gv_roll(1);
  ok(core.param(P.GEN).value === other, `ROLL keeps the GENERATE choice (${core.param(P.GEN).value}, wanted ${other})`);
  ok(x.gv_role(1) === 2, 'the track is still BASS');
  const text = core.save();
  ok(/^wr 1 2 \d+ 1$/m.test(text), 'own generator saved on the wr line');
  const c2 = await loadCore(wasm);
  ok(c2.load(text) && c2.x.gv_role_own(1), 'own generator loads back');
  x.gv_reapply_role(1);
  ok(core.param(P.GEN).value === made && !x.gv_role_own(1), 'TRACK > NEW PATTERN goes back to the instrument\'s generator');
  // drums: BUSY under GENERATE survives ROLL
  x.gv_select(2, 0, 0);
  core.set(P.ROLE, 1);                       // DRUMS
  core.set(P.BUSY, 90);
  x.gv_roll(2);
  ok(core.param(P.BUSY).value === 90, 'ROLL keeps BUSY on a DRUMS instrument');
}

// loop length and MIDI export
{
  const core = await loadCore(wasm), spare = await loadCore(wasm), x = core.x;
  for (let t = 0; t < TRACKS; t++) { x.gv_select(t, 0, 0); core.set(P.LENGTH, 16); }
  // a plain, repeating set: no evolution, chance, rests or shuffle
  for (let t = 0; t < TRACKS; t++) {
    x.gv_select(t, 0, 0);
    core.set(P.EVERY, 0); core.set(P.REST, 0); core.set(P.SHUFFLE, 0); core.set(P.CHAIN, 0);
    for (let i = 0; i < x.gv_len(t); i++) {
      if (x.gv_type(t) === 1) continue;
      if (x.gv_step_on(t, i)) { x.gv_select(t, i, 0); core.set(P.PROB, 100); }
    }
  }
  core.set(P.HARM, 0); core.set(P.REALIGN, 0);
  x.gv_select(0, 0, 0); core.set(P.TYPE, 0);
  let drums = 0;
  for (let t = 0; t < TRACKS; t++) if (x.gv_type(t) === 1) { x.gv_select(t, 0, 0); core.set(P.TYPE, 0); drums++; }
  x.gv_select(1, 0, 0); core.set(P.LENGTH, 12);
  ok(x.gv_cycle_bars() === 3, `16 + 12 steps loop every 3 bars (${x.gv_cycle_bars()})`);
  ok(!x.gv_cycle_varies(), `nothing varies (${x.gv_cycle_varies()})`);
  const r0 = core.param(P.RATE).value;
  core.set(P.RATE, r0 + 1);   // 1/8T: 12 steps of 32 ticks = exactly a bar
  ok(x.gv_cycle_bars() === 1, `12 steps of 1/8T + 16 of 1/16 loop every bar (${x.gv_cycle_bars()})`);
  core.set(P.RATE, r0 + 2);   // 1/8: 12 x 48 ticks = 1.5 bars
  ok(x.gv_cycle_bars() === 3, `12 steps of 1/8 loop every 3 bars (${x.gv_cycle_bars()})`);
  core.set(P.RATE, r0);
  core.set(P.REALIGN, 1);
  ok(x.gv_cycle_bars() >= 1 && x.gv_cycle_bars() <= 4, `REALIGN caps the loop (${x.gv_cycle_bars()})`);
  core.set(P.REALIGN, 0);

  const { byCh, end } = renderBars(core, spare, 6);
  ok(end === 6 * 384, 'render is exactly 6 bars');
  let balanced = true, inRange = true, ons = 0;
  for (const list of byCh.values()) {
    const down = new Map();
    for (const e of list) {
      if (e.t < 0 || e.t > end) inRange = false;
      const st = e.m[0] & 0xF0;
      if (st === 0x90 && e.m[2]) { down.set(e.m[1], (down.get(e.m[1]) || 0) + 1); ons++; }
      else if (st === 0x80 || st === 0x90) down.set(e.m[1], (down.get(e.m[1]) || 0) - 1);
    }
    for (const v of down.values()) if (v > 0) balanced = false;
  }
  ok(ons > 0 && inRange, `${ons} notes, all inside the 6 bars`);
  ok(balanced, 'every note is switched off by the end');
  // with a 3-bar loop, bars 4-6 repeat bars 1-3
  const sig = (from, to) => [...byCh.entries()].map(([ch, l]) => ch + ':' + l.filter((e) => e.t >= from && e.t < to && (e.m[0] & 0xF0) === 0x90 && e.m[2]).map((e) => `${e.t - from}/${e.m[1]}`).join(',')).join('|');
  ok(sig(0, 1152) === sig(1152, 2304), 'the second pass of the loop is the same as the first');
  // the playing core was not disturbed
  ok(!core.playing() && core.drain().length === 0, 'export leaves the playing core alone');

  // file layout
  const names = channelNames(core, core.styles());
  const tracks = [...byCh.keys()].map((ch) => ({ name: names.get(ch), events: byCh.get(ch) }));
  const f = writeMidi(tracks, 120, end, 'test');
  const dv = new DataView(f.buffer);
  ok(String.fromCharCode(...f.slice(0, 4)) === 'MThd' && dv.getUint16(8) === 1 && dv.getUint16(10) === tracks.length + 1 && dv.getUint16(12) === 96, 'type 1 file, 96 ticks a beat, a track per channel + tempo');
  // walk every track: delta times must add up to exactly the end
  let p = 14, okEnd = true;
  const vl = () => { let n = 0, b; do { b = f[p++]; n = (n << 7) | (b & 127); } while (b & 128); return n; };
  for (let k = 0; k < tracks.length + 1; k++) {
    ok(String.fromCharCode(...f.slice(p, p + 4)) === 'MTrk', `track ${k} chunk`);
    const len = dv.getUint32(p + 4); p += 8; const stop = p + len; let t = 0, run = 0;
    while (p < stop) {
      t += vl();
      let st = f[p];
      if (st === 0xFF) { const ty = f[p + 1]; p += 2; const n = vl(); p += n; if (ty === 0x2F && t !== end) okEnd = false; continue; }
      if (st & 0x80) { run = st; p++; } else st = run;
      p += ((st & 0xF0) === 0xC0 || (st & 0xF0) === 0xD0) ? 1 : 2;
    }
  }
  ok(okEnd && p === f.length, 'every track ends exactly on the last bar line');
}

// export by track: two tracks on one channel come out apart; zip opens
{
  const core = await loadCore(wasm), spare = await loadCore(wasm), x = core.x;
  x.gv_select(0, 0, 0); core.set(P.TYPE, 0); core.set(P.EVERY, 0); core.set(P.CHANNEL, 3);
  x.gv_select(1, 0, 0); core.set(P.TYPE, 0); core.set(P.EVERY, 0); core.set(P.CHANNEL, 3);
  ok(x.gv_channel(0) === 2 && x.gv_channel(1) === 2, 'T1 and T2 share channel 3');
  x.gv_mute_toggle(2);   // T3 muted, but ticked: exported anyway
  const ons = (list) => list.filter((e) => (e.m[0] & 0xF0) === 0x90 && e.m[2]);
  const { byTrack, end } = renderTracks(core, spare, 2, [0, 1, 2]);
  ok(end === 768 && byTrack.size === 3, 'three tracks rendered, 2 bars');
  const n0 = ons(byTrack.get(0)).length, n1 = ons(byTrack.get(1)).length;
  let want0 = 0, want1 = 0;
  for (let i = 0; i < x.gv_len(0); i++) want0 += x.gv_step_on(0, i) ? 1 : 0;
  ok(n0 > 0 && n1 > 0, `T1 ${n0} notes, T2 ${n1} notes, kept apart`);
  ok(ons(byTrack.get(0)).every((e) => (e.m[0] & 15) === 2) && ons(byTrack.get(1)).every((e) => (e.m[0] & 15) === 2), 'each keeps its real channel 3');
  ok(ons(byTrack.get(2)).length > 0, 'a ticked muted track is exported');
  ok(x.gv_mute(2) && x.gv_channel(0) === 2, 'the playing core is unchanged');
  const files = [0, 1, 2].map((t) => ({ name: `T${t + 1} test.mid`, data: writeMidi([{ name: `T${t + 1}`, events: byTrack.get(t) }], 120, end, 'x') }));
  const zip = writeZip(files);
  const dir = mkdtempSync(join(tmpdir(), 'gvzip'));
  writeFileSync(join(dir, 'a.zip'), zip);
  let listing = '';
  try { listing = execFileSync('python3', ['-c', 'import zipfile,sys; z=zipfile.ZipFile(sys.argv[1]); print(z.testzip(), [(i.filename, i.file_size) for i in z.infolist()])', join(dir, 'a.zip')]).toString(); } catch (e) { listing = String(e); }
  ok(/^None /.test(listing) && listing.includes("'T1 test.mid'") && listing.includes("'T3 test.mid'"), `zip opens with 3 files, CRCs good (${listing.trim().slice(0, 80)})`);
}

// export the whole song (ARRANGE) and each scene as clips
{
  const core = await loadCore(wasm), spare = await loadCore(wasm), x = core.x;
  core.load('seq4h 1\nbpm 120\n');
  for (let t = 0; t < TRACKS; t++) for (let i = 0; i < 32; i++) if (x.gv_step_on(t, i)) x.gv_toggle(t, i);
  for (let i = 0; i < 32; i++) x.gv_toggle(0, i);            // scene 1: T1 every 16th
  x.gv_scene_store(0);
  for (let i = 0; i < 32; i += 2) x.gv_toggle(0, i);         // scene 2: every other 16th
  x.gv_scene_store(1);
  ok(storedScenes(core).join() === '0,1', 'two scenes stored');
  const ons = (list) => (list || []).filter((e) => (e.m[0] & 0xF0) === 0x90 && e.m[2]);
  const s1 = renderScene(core, spare, 0, 2, [0]), s2 = renderScene(core, spare, 1, 2, [0]);
  ok(ons(s1.byTrack.get(0)).length === 32 && ons(s2.byTrack.get(0)).length === 16, `each scene renders as its own clip (${ons(s1.byTrack.get(0)).length}, ${ons(s2.byTrack.get(0)).length})`);
  x.gv_arr_insert(0); x.gv_arr_set(0, 0, 0); x.gv_arr_set(0, 1, 1);
  x.gv_arr_insert(1); x.gv_arr_set(1, 0, 1); x.gv_arr_set(1, 1, 2);
  x.gv_arr_set_end(0);
  const song = renderSong(core, spare, [0]);
  const notes = ons(song.byTrack.get(0));
  ok(song.bars === 3 && song.end === 3 * 384, `song is the arrangement's 3 bars (${song.bars})`);
  const bar1 = notes.filter((e) => e.t < 384).length, later = notes.filter((e) => e.t >= 384).length;
  ok(bar1 === 16 && later === 16, `section 1 then section 2 (${bar1} + ${later} notes)`);
  ok(!x.gv_arr_on() && x.gv_scene_now() === 1, 'the playing core is unchanged (arrangement still off)');
  x.gv_arr_set_end(1);
  const stop = renderSong(core, spare, [0]);
  ok(stop.end === 3 * 384 && ons(stop.byTrack.get(0)).length === 32, 'a song set to STOP renders the same 3 bars');
}

// MIDI keyboard: step record, record while playing, drums by DRUM MAP, transpose
{
  const { core, clock } = await fresh();
  const x = core.x;
  core.load('seq4h 1\nbpm 120\n');
  for (let t = 0; t < TRACKS; t++) for (let i = 0; i < 32; i++) if (x.gv_step_on(t, i)) x.gv_toggle(t, i);
  x.gv_select(1, 4, 0);
  ok(x.gv_rec_note(1, 60, 100, 0, 0) === 4 && x.gv_rec_note(1, 62, 90, 0, 0) === 5, 'stopped: step record from the selected step');
  ok(x.gv_step_on(1, 4) && x.gv_step_note(1, 4) === 60 && x.gv_step_note(1, 5) === 62 && x.gv_step_vel(1, 5) === 90 && x.gv_sel_step() === 6, 'notes and velocity written, selection moved on');
  ok(x.gv_rec_note(1, 64, 100, 0, 1) === 5 && x.gv_step_note(1, 5) === 64, 'a chord key (another held) stays on the same step');
  x.gv_rec_reset();
  clock.setMode('internal');
  core.setBpm(120);
  let now = 0;
  clock.togglePlay(now);
  for (; now <= 1000; now += 5) clock.pump(now);           // 1 s = 2 beats = step 8 (16ths)
  const ahead = clock.ticksAhead(1000);
  ok(ahead > 0 && ahead < 40, `the page runs ahead of time (${ahead} ticks)`);
  const i = x.gv_rec_note(1, 67, 100, ahead, 0);
  ok(i === 8 && x.gv_step_note(1, 8) === 67, `playing: lands on the nearest step (${i})`);
  ok(x.gv_rec_note(1, 69, 100, clock.ticksAhead(1000 - 130), 0) === 8 - 1, 'a key 130 ms earlier lands a step earlier');
  clock.togglePlay(now);
  x.gv_select(3, 0, 0); core.set(P.TYPE, 1);
  x.gv_select(3, 2, 0);
  const lane = 1, ln = x.gv_lane_note(lane);
  ok(x.gv_rec_note(3, ln, 80, 0, 0) === 2 && x.gv_drum_vel(3, lane, 2) === 80, `drum track: note ${ln} records lane ${lane + 1}`);
  ok(x.gv_rec_note(3, 1, 80, 0, 0) === -1, 'a note not in the DRUM MAP is left out');
  const root = core.param(P.ROOT).value;
  x.gv_key_from_note(62, 0);
  ok(core.param(P.ROOT).value === 2, 'SET KEY: D');
  const before = x.gv_step_note(1, 4);
  x.gv_key_from_note(65, 1);
  clock.togglePlay(now);
  for (let end = now + 2200; now < end; now += 5) clock.pump(now);
  clock.togglePlay(now);
  ok(core.param(P.ROOT).value === 5 && x.gv_step_note(1, 4) !== before, `TRANSPOSE: F at the bar line, notes moved (${before} -> ${x.gv_step_note(1, 4)})`);
  ok(core.param(P.KEYMODE).value === 0 && root >= 0, 'KEY CHANGE setting left as it was');
}

// VARIATION: MUTATE, AUTO FILL, A/B load kept in UNDO
{
  const core = await loadCore(wasm), spare = await loadCore(wasm), x = core.x;
  const snap = (t) => { const a = []; for (let i = 0; i < 32; i++) a.push(x.gv_step_on(t, i) + ':' + x.gv_step_note(t, i) + ':' + x.gv_step_vel(t, i)); return a.join(','); };
  const t0 = snap(0), t1 = snap(1);
  x.gv_select(0, 0, 0);
  const amt0 = core.param(P.AMOUNT).value;
  x.gv_lock_toggle(1);
  x.gv_edit_begin(); x.gv_mutate(-1, 60); x.gv_edit_end(0, 1);
  ok(snap(0) !== t0, 'MUTATE 60% changes T1');
  ok(snap(1) === t1, 'a locked track stays');
  x.gv_undo();
  ok(snap(0) === t0, 'UNDO takes the mutation back');
  x.gv_lock_toggle(1);
  ok(core.param(P.AMOUNT).value === amt0, `EVOLVE AMOUNT left as it was (${amt0})`);
  // AUTO FILL: a drum track with one kick; a fill bar plays more
  core.load('seq4h 1\nbpm 120\n');
  for (let t = 0; t < TRACKS; t++) for (let i = 0; i < 32; i++) if (x.gv_step_on(t, i)) x.gv_toggle(t, i);
  x.gv_select(0, 0, 0); core.set(P.TYPE, 1);
  for (let l = 0; l < 8; l++) for (let i = 0; i < 32; i++) if (x.gv_drum_vel(0, l, i)) x.gv_drum_toggle(0, l, i);
  x.gv_drum_toggle(0, 0, 0);
  const perBar = () => { const { byCh } = renderBars(core, spare, 4); const l = (byCh.get(x.gv_channel(0)) || []).filter((e) => (e.m[0] & 0xF0) === 0x90 && e.m[2]); return [0, 1, 2, 3].map((b) => l.filter((e) => e.t >= b * 384 && e.t < (b + 1) * 384).length); };
  const plain = perBar();
  x.gv_set_auto_fill(2, 0);
  const filled = perBar();
  ok(x.gv_auto_fill() === 2 && /^lfa 2 0$/m.test(core.save()), 'AUTO FILL every 2 bars, saved (lfa line)');
  ok(filled[0] === plain[0] && filled[2] === plain[2] && filled[1] > plain[1] && filled[3] > plain[3], `fills on bars 2 and 4 (${plain} -> ${filled})`);
  x.gv_set_auto_fill(0, 0);
  ok(!/^lfa /m.test(core.save()), 'AUTO FILL off: no line');
  // A/B: loadKeep keeps playing and is one UNDO step
  const a = core.save();
  x.gv_toggle(0, 5);
  const b = core.save();
  core.loadKeep(a);
  x.gv_edit_begin(); core.loadKeep(b); x.gv_edit_end(0, 2);
  ok(core.save() === b && x.gv_undo_count() > 0, 'A/B flip is kept in UNDO');
  x.gv_undo();
  ok(core.save() === a, 'UNDO flips back');
}

// lanes under the piano roll: VELOCITY, CHANCE, CC LANE (sent, saved, undone)
{
  const core = await loadCore(wasm), spare = await loadCore(wasm), x = core.x;
  core.load('seq4h 1\nbpm 120\n');
  for (let t = 0; t < TRACKS; t++) for (let i = 0; i < 32; i++) if (x.gv_step_on(t, i)) x.gv_toggle(t, i);
  x.gv_toggle(1, 0);
  x.gv_edit_begin(); x.gv_set_step_vel(1, 0, 33); x.gv_set_step_prob(1, 0, 40); x.gv_edit_end(0, 1);
  ok(x.gv_step_vel(1, 0) === 33 && x.gv_step_prob(1, 0) === 40, 'VELOCITY and CHANCE lanes set a step');
  x.gv_edit_begin();
  x.gv_set_cc(1, 1, 21);
  for (let i = 0; i < 16; i++) x.gv_set_cc_val(1, i, i < 8 ? 10 : 100);
  x.gv_edit_end(0, 2);
  ok(x.gv_cc_on(1) && x.gv_cc_num(1) === 21 && x.gv_cc_val(1, 3) === 10 && x.gv_cc_val(1, 20) === -1, 'CC LANE on CC 21');
  const { byCh } = renderBars(core, spare, 2);
  const ccs = (byCh.get(x.gv_channel(1)) || []).filter((e) => (e.m[0] & 0xF0) === 0xB0 && e.m[1] === 21);
  ok(ccs.length >= 3 && ccs[0].t === 0 && ccs[0].m[2] === 10 && ccs.some((e) => e.t === 8 * 24 && e.m[2] === 100), `sent on the step lines when the value changes (${ccs.map((e) => e.t + ':' + e.m[2]).join(' ')})`);
  ok(ccs.filter((e) => e.t > 0 && e.t < 8 * 24).length === 0, 'not again while the value stays');
  const saved = core.save();
  ok(/^ccl 1 1 21$/m.test(saved) && /^ccv 1 10 10 10 10 10 10 10 10 100 /m.test(saved), 'saved as ccl / ccv lines');
  const c2 = await loadCore(wasm);
  c2.load(saved);
  ok(c2.x.gv_cc_on(1) && c2.x.gv_cc_num(1) === 21 && c2.x.gv_cc_val(1, 9) === 100 && c2.x.gv_cc_val(1, 31) === -1, 'and loads back');
  x.gv_undo();
  ok(x.gv_cc_val(1, 3) === -1, 'UNDO takes the CC values back');
}

// shareable sets: the whole .pat text in a link, back exactly
{
  const core = await loadCore(wasm), x = core.x;
  x.gv_scene_store(0); x.gv_arr_insert(0); x.gv_set_auto_fill(4, 1);
  const text = core.save();
  const link = await setLink(text, 'https://example.org/genvolve/?x#old');
  ok(link.startsWith('https://example.org/genvolve/?x#set=z') && link.length < text.length, `link is short (${link.length} for ${text.length} characters)`);
  const back = await decodeSet(link.split('#set=')[1]);
  ok(back === text, 'the link gives the same set back');
  const c2 = await loadCore(wasm);
  ok(c2.load(back) && c2.save() === text, 'and it loads as the same set');
  let bad = false;
  try { await decodeSet((await encodeSet('hello')).slice(0, 5)); } catch (e) { bad = true; }
  ok(bad, 'a cut-off or foreign link is refused');
}

// CHORD LOCK: chord tones of the chord now
{
  const core = await loadCore(wasm), x = core.x;
  const pm = core.param(P.SCALE);
  let maj = -1;
  for (let v = pm.min; v <= pm.max; v++) if (core.text(P.SCALE, v) === 'MAJOR') maj = v;
  core.set(P.KEYMODE, 0); core.set(P.SCALE, maj); core.set(P.ROOT, 0); core.set(P.HARM, 0);
  const tones = [60, 61, 62, 63, 64, 65, 66, 67, 69, 71, 72].filter((n) => x.gv_chord_tone(n));
  ok(maj >= 0 && tones.join() === '60,64,67,72', `C major, HARMONY off: chord I = C E G (${tones})`);
  ok(core.str(x.gv_chord_roman()) === 'I', 'chord shown as I');
}

// SEED: the same word and STYLE always rebuild the same set
{
  const a = await loadCore(wasm), b = await loadCore(wasm);
  // b has a different history first
  b.x.gv_new_from_style(); b.x.gv_roll(2); for (let k = 0; k < 500; k++) b.x.gv_tick();
  b.x.gv_stop();
  for (const c of [a, b]) c.x.gv_set_style(a.x.gv_style());
  a.x.gv_new_from_seed(seedOf('heron')); b.x.gv_new_from_seed(seedOf('  Heron '));
  const body = (c) => c.save().split('\n').filter((l) => !/^(bpm|gs) /.test(l) || true).join('\n');
  ok(body(a) === body(b), 'same seed, same STYLE: the same set, whatever came before');
  a.x.gv_new_from_seed(seedOf('otter'));
  ok(body(a) !== body(b), 'another seed: another set');
  ok(seedOf('42') !== seedOf('43') && seedOf('x') === seedOf(' X '), 'seed words: case and spaces do not matter');
}

// MORPH to a scene over bars; TEMPO GLIDE
{
  const { core, clock } = await fresh();
  const x = core.x;
  core.load('seq4h 1\nbpm 120\n');
  for (let t = 0; t < TRACKS; t++) for (let i = 0; i < 32; i++) if (x.gv_step_on(t, i)) x.gv_toggle(t, i);
  for (let i = 0; i < 16; i++) x.gv_toggle(0, i);
  x.gv_scene_store(0);                                        // scene 1: T1 every 16th
  for (let i = 0; i < 16; i++) x.gv_toggle(0, i);             // now T1 empty
  const on = () => { let n = 0; for (let i = 0; i < 16; i++) n += x.gv_step_on(0, i); return n; };
  ok(x.gv_morph_to(-1, 0, 4) === TRACKS && x.gv_morph_left(0) === 4, 'MORPH to scene 1 over 4 bars, every track');
  x.gv_bpm_glide(160, 4);
  clock.setMode('internal');
  let now = 0;
  clock.togglePlay(now);
  const counts = [], bpms = [];
  for (let bar = 1; bar <= 4; bar++) {
    for (; core.tickPos() < bar * 384 + 2; now += 5) clock.pump(now);
    counts.push(on()); bpms.push(core.bpm());
  }
  clock.togglePlay(now);
  ok(counts[0] > 0 && counts[0] < 16 && counts[3] === 16 && counts.every((c, i) => !i || c >= counts[i - 1]), `steps arrive bar by bar, all on the last (${counts})`);
  ok(x.gv_morph_left(0) === 0 && x.gv_morph_slot(0) === -1, 'MORPH done');
  ok(bpms[0] > 120 && bpms[0] < 160 && bpms[3] === 160 && x.gv_bpm_glide_left() === 0, `TEMPO GLIDE 120 -> 160 over 4 bars (${bpms})`);
}

// CALL AND RESPONSE: T2 answers T1 in its gaps
{
  const core = await loadCore(wasm), x = core.x;
  core.load('seq4h 1\nbpm 120\n');
  const pm = core.param(P.SCALE);
  let maj = -1;
  for (let v = pm.min; v <= pm.max; v++) if (core.text(P.SCALE, v) === 'MAJOR') maj = v;
  core.set(P.KEYMODE, 0); core.set(P.SCALE, maj); core.set(P.ROOT, 0);
  for (let t = 0; t < TRACKS; t++) for (let i = 0; i < 32; i++) if (x.gv_step_on(t, i)) x.gv_toggle(t, i);
  x.gv_select(0, 0, 0); core.set(P.LENGTH, 16);
  [60, 62, 64, 65].forEach((n, i) => x.gv_roll_click(0, i, n));
  x.gv_edit_begin(); const n = x.gv_respond(0, 1, 0, 0); x.gv_edit_end(0, 3);
  const notes = (t) => { const a = []; for (let i = 0; i < x.gv_len(t); i++) a.push(x.gv_step_on(t, i) ? x.gv_step_note(t, i) : '.'); return a.join(' '); };
  ok(n === 4 && notes(1) === '. . . . . . . . 60 62 64 65 . . . .', `ECHO after half the pattern (${notes(1)})`);
  x.gv_respond(0, 1, 1, 2);
  ok(notes(1) === '. . . . . . . . 64 65 67 69 . . . .', `UP A THIRD after two beats (${notes(1)})`);
  x.gv_respond(0, 1, 3, 0);
  ok(notes(1) === '. . . . . . . . 60 59 57 55 . . . .', `UPSIDE DOWN (${notes(1)})`);
  x.gv_toggle(0, 9);  // the call plays on step 10: the answer leaves it
  x.gv_respond(0, 1, 0, 0);
  ok(!x.gv_step_on(1, 9), 'the answer stays out of the call\'s notes');
  ok(x.gv_respond(0, 0, 0, 0) === -1, 'a track cannot answer itself');
}

// GROOVE: MPC swing moves every second step late; ACCENTS; FLAT; drums get velocity
{
  const core = await loadCore(wasm), spare = await loadCore(wasm), x = core.x;
  core.load('seq4h 1\nbpm 120\n');
  for (let t = 0; t < TRACKS; t++) for (let i = 0; i < 32; i++) if (x.gv_step_on(t, i)) x.gv_toggle(t, i);
  x.gv_select(0, 0, 0); core.set(P.LENGTH, 16);
  for (let i = 0; i < 16; i++) x.gv_toggle(0, i);
  x.gv_groove(0, 3, 100);
  const nudge = (i) => { x.gv_select(0, i, 0); return core.param(P.NUDGE).value; };
  ok(nudge(0) === 0 && nudge(1) === 8 && nudge(2) === 0 && nudge(3) === 8, `MPC 66%: every second step 8 ticks late (${[0, 1, 2, 3].map(nudge)})`);
  const { byCh } = renderBars(core, spare, 1);
  const t1 = (byCh.get(x.gv_channel(0)) || []).filter((e) => (e.m[0] & 0xF0) === 0x90 && e.m[2]).map((e) => e.t);
  ok(t1[0] === 0 && t1[1] === 24 + 8 && t1[2] === 48, `and plays that way (${t1.slice(0, 4)})`);
  x.gv_groove(0, 9, 100);
  ok(nudge(1) === 0, 'FLAT puts the offsets back');
  const v0 = x.gv_step_vel(0, 0), v1 = x.gv_step_vel(0, 1);
  x.gv_groove(0, 8, 100);
  ok(x.gv_step_vel(0, 0) > v0 && x.gv_step_vel(0, 1) < v1, 'ACCENTS: strong beat louder, off-beat softer');
  x.gv_select(3, 0, 0); core.set(P.TYPE, 1);
  x.gv_drum_toggle(3, 0, 0); x.gv_drum_toggle(3, 0, 1);
  const d0 = x.gv_drum_vel(3, 0, 0), d1 = x.gv_drum_vel(3, 0, 1);
  x.gv_groove(3, 8, 50);
  ok(x.gv_drum_vel(3, 0, 0) === d0 + 9 && x.gv_drum_vel(3, 0, 1) === d1 - 7, `drum track: velocity feel at 50% (${d0}->${x.gv_drum_vel(3, 0, 0)}, ${d1}->${x.gv_drum_vel(3, 0, 1)})`);
}

// HISTORY labels
{
  const core = await loadCore(wasm), x = core.x;
  const ed = (fn) => { x.gv_edit_begin(); fn(); x.gv_edit_end(0, 0); };
  ed(() => x.gv_toggle(1, 3)); ed(() => x.gv_mutate(0, 30)); ed(() => x.gv_groove(2, 8, 100));
  ok(x.gv_undo_count() === 3 && core.str(x.gv_undo_label(0)).startsWith('GROOVE') && core.str(x.gv_undo_label(2)) === 'GRID T2', `undo labels newest first (${[0, 1, 2].map((k) => core.str(x.gv_undo_label(k)))})`);
  x.gv_undo();
  ok(x.gv_redo_count() === 1 && core.str(x.gv_redo_label(0)).startsWith('GROOVE'), 'redo label');
}

// SCENE LAUNCH: a note per scene change, on beat 4 of the bar before
{
  const { core, clock, sent } = await fresh();
  const x = core.x;
  core.load('seq4h 1\nbpm 120\n');
  for (let t = 0; t < TRACKS; t++) for (let i = 0; i < 32; i++) if (x.gv_step_on(t, i)) x.gv_toggle(t, i);
  x.gv_select(0, 0, 0); core.set(P.LENGTH, 16);
  for (let i = 0; i < 16; i++) x.gv_toggle(0, i);
  x.gv_scene_store(0); x.gv_scene_store(1);
  x.gv_arr_insert(0); x.gv_arr_set(0, 0, 0); x.gv_arr_set(0, 1, 1);   // section 1: scene 1, 1 bar
  x.gv_arr_insert(1); x.gv_arr_set(1, 0, 1); x.gv_arr_set(1, 1, 2);   // section 2: scene 2, 2 bars
  x.gv_arr_set_end(0); x.gv_arr_set_on(1);
  ok(x.gv_launch_ch() === 0 && x.gv_launch_base() === 36 && !/^lsl /m.test(core.save()), 'SCENE LAUNCH off at first, first note 36, no line saved');
  x.gv_set_launch(16, 36);
  ok(/^lsl 16 36$/m.test(core.save()), 'saved as an lsl line');
  const c2 = await loadCore(wasm);
  ok(c2.load(core.save()) && c2.x.gv_launch_ch() === 16 && c2.x.gv_launch_base() === 36, 'and loads back');
  clock.setMode('internal');
  let now = 0;
  clock.togglePlay(now);
  for (; core.tickPos() < 4 * 384 + 2; now += 5) clock.pump(now);
  clock.togglePlay(now);
  const t1 = sent.filter((e) => e.m[0] === 0x90 && e.m[2] > 0);
  const t0 = t1[0].t, beat = 500;
  const la = sent.filter((e) => e.m[0] === 0x9F && e.m[2] > 0).map((e) => ({ n: e.m[1], b: Math.round((e.t - t0) / beat) }));
  const want = [{ n: 36, b: 0 }, { n: 37, b: 3 }, { n: 36, b: 11 }];
  ok(JSON.stringify(la.slice(0, 3)) === JSON.stringify(want), `notes for scene 1 at Start, scene 2 on beat 4 of bar 1, scene 1 on beat 4 of bar 3 (${JSON.stringify(la)})`);
  ok(sent.some((e) => e.m[0] === 0x8F && e.m[1] === 37), 'each launch note has its note off');
  sent.length = 0;
  x.gv_launch_note(2); clock.pump(now += 5);
  ok(sent.length >= 1 && sent[0].m[0] === 0x9F && sent[0].m[1] === 38, 'SEND NOTE sends scene 3 note 38 now');
  x.gv_set_launch(0, 36); sent.length = 0; x.gv_launch_note(2); clock.pump(now += 5);
  ok(sent.length === 0, 'off: SEND NOTE sends nothing');
}

// LIBRARY: entries keep the whole set, tags filter
{
  const core = await loadCore(wasm);
  const mem = new Map(), store = { getItem: (k) => (mem.has(k) ? mem.get(k) : null), setItem: (k, v) => mem.set(k, String(v)) };
  const e1 = await entryFor(core, 'NIGHT', ['DARK', 'CALM']);
  core.x.gv_toggle(0, 1);
  const e2 = await entryFor(core, 'DAY', ['BRIGHT']);
  writeLibrary([e1, e2], store);
  const l = readLibrary(store);
  ok(l.length === 2 && l[0].name === 'NIGHT' && l[0].grid.length === 8 && l[0].grid[0].length === 32, 'two sets kept, with their grid pictures');
  ok(matches(l[0], ['DARK']) && !matches(l[1], ['DARK']) && matches(l[1], [l[1].style]) && matches(l[0], []), 'tags and the style filter');
  const text = await entryText(l[1]);
  ok(text === core.save(), 'an entry opens as the same set');
  store.setItem('genvolve.library', 'not json');
  ok(readLibrary(store).length === 0, 'an unreadable library is empty, not an error');
}

console.log(`${passes} passed, ${fails} failed`);
process.exit(fails ? 1 : 0);
