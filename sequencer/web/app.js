// Genvolve in the browser: the page. The music logic is the handheld's own C
// code (genvolve.wasm, see core.js); this file draws it, takes the clicks and
// talks Web MIDI.
import { loadCore, spareCore, seedOf, P, KIND, TRACKS, STEPS, LANES } from './core.js';
import { SET_PREFIX, decodeSet, setLink } from './share.js';
import { MOODS, readLibrary, writeLibrary, entryFor, entryText, drawThumb, matches } from './library.js';
import { renderTracks, renderSong, renderScene, storedScenes, songBars, writeMidi, writeZip, trackName } from './midifile.js';
import { Clock } from './clock.js';

const $ = (id) => document.getElementById(id);
const SAVE_KEY = 'genvolve.pat', PREF_KEY = 'genvolve.prefs', BOOT_KEY = 'genvolve.booting';
// The tabs under the track grid (see setView). 'live' is PERFORM.
const VIEWS = ['edit', 'track', 'vary', 'live', 'arrange', 'song', 'mod'];
function readPrefs() {
  const p = { mode: 'ableton', sendClock: true, out: '', in: '', keysIn: '', keysMode: 'play', lane: 'vel', rollLock: 'all', seeds: [], trackOut: ['', '', '', '', '', '', '', ''], view: 'edit' };
  try {
    const v = JSON.parse(localStorage.getItem(PREF_KEY) || '{}');
    if (v && typeof v === 'object') {
      if (v.mode === 'internal' || v.mode === 'ableton') p.mode = v.mode;
      if (typeof v.sendClock === 'boolean') p.sendClock = v.sendClock;
      if (typeof v.out === 'string') p.out = v.out;
      if (typeof v.in === 'string') p.in = v.in;
      if (typeof v.keysIn === 'string') p.keysIn = v.keysIn;
      if (['play', 'record', 'transpose', 'key'].includes(v.keysMode)) p.keysMode = v.keysMode;
      if (['vel', 'prob', 'cc'].includes(v.lane)) p.lane = v.lane;
      if (['all', 'scale', 'chord'].includes(v.rollLock)) p.rollLock = v.rollLock;
      if (Array.isArray(v.trackOut)) p.trackOut = Array.from({ length: 8 }, (_, t) => (typeof v.trackOut[t] === 'string' ? v.trackOut[t] : ''));
      if (Array.isArray(v.seeds)) p.seeds = v.seeds.filter((x) => typeof x === 'string').slice(0, 12);
      if (VIEWS.includes(v.view)) p.view = v.view;
    }
  } catch (e) { /* unreadable: the defaults */ }
  return p;
}
const prefs = readPrefs();
const savePrefs = () => localStorage.setItem(PREF_KEY, JSON.stringify(prefs));

let core, clock, midi = null, out = null, inp = null, keysPort = null;
let msgUntil = 0;

function say(text) { if (text) { $('msg').textContent = text; msgUntil = performance.now() + 3000; } }

// Every note goes out through here. The time stamp is checked so a bad
// value can never park a message in Chrome's MIDI queue far in the future.
function send(bytes, t) {
  const now = performance.now();
  if (!Number.isFinite(t) || t < now) t = now;
  else if (t > now + 1000) t = now + 1000;
  if (!routed) {
    if (out) try { out.send(bytes, t); } catch (e) { /* port went away: the next refresh picks another */ }
    return;
  }
  const to = bytes[0] >= 0xF0 ? allPorts : chPorts[bytes[0] & 15];
  for (const p of to) try { p.send(bytes, t); } catch (e) { /* gone */ }
}

// PER TRACK outputs: a track can go to its own port (else MIDI OUT).
// Notes go by channel: every port of a track on that channel gets it;
// clock and Start/Stop go to every port in use.
let trackOuts = new Array(8).fill(null), routed = false, chPorts = [], allPorts = [];
function routeOutputs() {
  routed = trackOuts.some((p) => p && p !== out);
  if (!routed) return;
  chPorts = Array.from({ length: 16 }, () => []);
  const all = new Set(out ? [out] : []);
  for (let t = 0; t < TRACKS; t++) {
    const p = trackOuts[t] || out;
    if (!p) continue;
    all.add(p);
    const list = chPorts[core.x.gv_channel(t)];
    if (!list.includes(p)) list.push(p);
  }
  for (let ch = 0; ch < 16; ch++) if (!chPorts[ch].length && out) chPorts[ch].push(out);   // a channel no track has
  allPorts = [...all];
}
function pickTrackOuts() {
  trackOuts = prefs.trackOut.map((name) => (name && midi ? [...midi.outputs.values()].find((p) => p.name === name) || null : null));
  routeOutputs();
}

// An error in drawing or timing must not stop the page: it is shown in the
// header, kept for the next visit (localStorage genvolve.lastError) and
// logged once, and the page carries on.
let lastError = '';
function guard(where, fn) {
  try { fn(); } catch (e) {
    const text = `${where}: ${e && e.message || e}`;
    if (text !== lastError) {
      lastError = text;
      console.error('Genvolve', text, e);
      try { localStorage.setItem('genvolve.lastError', `${new Date().toISOString()} ${text}`); } catch (_) {}
      say('ERROR: ' + text.toUpperCase());
    }
  }
}

// Every edit goes through here, so it lands on the undo history and any
// note it auditions goes out at once.
function edit(fn, key = 0) {
  core.x.gv_edit_begin();
  fn();
  core.x.gv_edit_end(key, Math.floor(performance.now()) >>> 0);
  clock.flush(performance.now());
  say(core.msg());
  dirty = true;
}

// ---------------------------------------------------------------- menus
// SETUP and FILE in the bar open a small menu under the button; a click
// anywhere else (or Escape) closes it.
function wireMenus() {
  const menus = [['setupbtn', 'setupmenu'], ['filebtn', 'filemenu']];
  const closeAll = (but) => menus.forEach(([b, m]) => { if (m !== but) { $(m).hidden = true; $(b).classList.remove('on'); } });
  for (const [b, m] of menus) {
    $(b).onclick = () => { const open = $(m).hidden; closeAll(); $(m).hidden = !open; $(b).classList.toggle('on', open); };
    $(m).addEventListener('click', (e) => { if (e.target.tagName === 'BUTTON') closeAll(); });
  }
  document.addEventListener('pointerdown', (e) => { if (!e.target.closest('.menuwrap')) closeAll(); });
  document.addEventListener('keydown', (e) => { if (e.key === 'Escape') closeAll(); });
}

// ---------------------------------------------------------------- MIDI ports
function fillPorts() {
  const fill = (sel, ports, want, guess) => {
    const list = [...ports.values()];
    sel.innerHTML = '';
    const none = new Option('NONE', '');
    sel.add(none);
    for (const p of list) sel.add(new Option(p.name, p.id));
    let pick = list.find((p) => p.id === want) || list.find((p) => p.name === want);
    if (!pick) pick = list.find((p) => guess.test(p.name)) || list.find((p) => /iac/i.test(p.name)) || list[0];
    sel.value = pick ? pick.id : '';
    return pick || null;
  };
  const o = fill($('out'), midi.outputs, prefs.out, /bus\s*1/i);
  const i = fill($('in'), midi.inputs, prefs.in, /bus\s*2/i);
  // KEYS: only the port chosen before (none at first)
  const ks = $('keysin');
  ks.innerHTML = '';
  ks.add(new Option('NONE', ''));
  for (const p of midi.inputs.values()) ks.add(new Option(p.name, p.id));
  const kp = prefs.keysIn ? [...midi.inputs.values()].find((p) => p.id === prefs.keysIn || p.name === prefs.keysIn) || null : null;
  ks.value = kp ? kp.id : '';
  $('keysmode').hidden = !kp;
  useOut(o);
  pickTrackOuts();
  if (!$('ports').hidden) buildPorts();
  useIn(i, kp);
}

function useOut(port) {
  if (out === port) return;
  if (out) { core.panic(); clock.flush(performance.now()); }
  out = port;
  routeOutputs();
}

// Only rewire when the port really changes: opening a port makes Chrome send
// a statechange of its own, and rewiring on that again would go round and
// round.
const onClockIn = (e) => guard('clock in', () => clock.midiIn(e.data, e.timeStamp));
const onKeysIn = (e) => guard('keys in', () => keysIn(e.data, e.timeStamp));
const onBothIn = (e) => { onClockIn(e); onKeysIn(e); };
function useIn(port, keys = keysPort) {
  if (inp === port && keysPort === keys) return;
  for (const p of [inp, keysPort]) if (p && p !== port && p !== keys) p.onmidimessage = null;
  if (keysPort && keysPort !== keys) keysOff();
  inp = port;
  keysPort = keys;
  if (inp && inp === keysPort) { if (inp.onmidimessage !== onBothIn) inp.onmidimessage = onBothIn; return; }
  if (inp && inp.onmidimessage !== onClockIn) inp.onmidimessage = onClockIn;
  if (keysPort && keysPort.onmidimessage !== onKeysIn) keysPort.onmidimessage = onKeysIn;
}

// ---------------------------------------------------------------- MIDI keyboard
// keys held: note -> { ch } (the channel PLAY / RECORD sent it on)
const held = new Map();
function keysOff() {
  for (const [n, h] of held) if (h.ch >= 0) send([0x80 | h.ch, n, 0], performance.now());
  held.clear();
}
function keysIn(data, t) {
  const st = data[0] & 0xF0;
  if (st !== 0x90 && st !== 0x80) return;
  const note = data[1] & 127, vel = data[2] & 127, x = core.x;
  if (st === 0x80 || vel === 0) {
    const h = held.get(note);
    held.delete(note);
    if (h && h.ch >= 0) send([0x80 | h.ch, note, 0], performance.now());
    if (!held.size) x.gv_rec_reset();
    return;
  }
  const mode = prefs.keysMode, tr = x.gv_sel_track(), chord = held.size > 0;
  const now = performance.now();
  if (mode === 'transpose' || mode === 'key') {
    held.set(note, { ch: -1 });
    edit(() => x.gv_key_from_note(note, mode === 'transpose' ? 1 : 0));
    say(mode === 'transpose' ? `EVERY NOTE MOVES TO ${core.text(P.ROOT, note % 12)} AT THE BAR LINE` : `KEY ${core.text(P.ROOT, note % 12)}`);
    return;
  }
  const ch = x.gv_channel(tr);
  held.set(note, { ch });
  send([0x90 | ch, note, vel], now);
  if (mode !== 'record') return;
  let i = -1;
  edit(() => { i = x.gv_rec_note(tr, note, vel, clock.ticksAhead(Math.min(t || now, now)), chord ? 1 : 0); });
  if (i >= 0) say(`REC T${tr + 1} STEP ${i + 1} ${core.noteName(note)}`);
}

function portList() {
  const ids = (m) => [...m.values()].filter((p) => p.state !== 'disconnected').map((p) => p.id + '=' + p.name).join(',');
  return ids(midi.outputs) + '|' + ids(midi.inputs);
}

async function startMidi() {
  if (!navigator.requestMIDIAccess) {
    const b = $('nomidi');
    b.hidden = false;
    b.textContent = /iPad|iPhone|iPod/.test(navigator.userAgent) || (navigator.maxTouchPoints > 1 && /Macintosh/.test(navigator.userAgent))
      ? 'Safari on an iPad or iPhone has no Web MIDI, so nothing can reach your synths. Open this page in Bluefy (a free Web MIDI browser from the App Store) instead.'
      : 'This browser has no Web MIDI, so nothing can reach Ableton. Open this page in Chrome or Edge (Safari and Firefox on the Mac do not have it; on Android use Chrome).';
    return;
  }
  try {
    midi = await navigator.requestMIDIAccess({ sysex: false });
  } catch (e) {
    const b = $('nomidi');
    b.hidden = false;
    b.textContent = 'MIDI was not allowed. Click the icon at the right of the address bar, allow MIDI devices, then reload.';
    return;
  }
  fillPorts();
  // Ports come and go in bursts (Ableton opening, a cable going in): settle
  // first, and only refill the menus when the list of ports changed.
  let settle = 0, known = portList();
  midi.onstatechange = () => {
    clearTimeout(settle);
    settle = setTimeout(() => {
      const now = portList();
      if (now !== known) { known = now; fillPorts(); }
    }, 150);
  };
}

// ---------------------------------------------------------------- grid
const gridCells = [], gridLabels = [], drumCells = [], drumLabels = [];
let showDrums = -1;

function trackLabel(t, isLane) {
  const d = document.createElement('div');
  d.className = 'tlabel';
  d.innerHTML = `<span class="tn"></span><span class="tg"></span>` +
    (isLane ? `<button class="m" data-help="Mute this lane.">M</button><button class="s" data-help="Solo this lane: while any lane is soloed only soloed lanes play.">S</button><button class="l" data-help="Lock this lane: rolls and evolution leave its hits alone.">L</button>`
            : `<button class="m" data-help="Mute this track.">M</button><button class="s" data-help="Solo this track: while any track is soloed only soloed tracks play.">S</button><button class="l" data-help="Lock this track: ROLL, EVOLVE, transforms and NEW FROM STYLE leave it alone. Your own edits still work.">L</button>` +
              `<button class="roll" data-help="Roll: a new pattern from this track's generator (key R).">&#10227;</button>`);
  return d;
}

function buildGrid() {
  const g = $('grid');
  g.innerHTML = '';
  for (let t = 0; t < TRACKS; t++) {
    const row = document.createElement('div');
    row.className = 'trow' + (t === 4 ? ' bankgap' : '');
    const lab = trackLabel(t, false);
    lab.dataset.help = `Track ${t + 1}: channel, instrument and generator. Click to select it: its settings show in the cards below, and its piano roll (or drum lanes) opens under the grid. Keys 1-8 select a track.`;
    row.dataset.help = 'Steps of the track. Click: switch a step on or off. Shift-click or right-click: select it for the STEP card. Mouse wheel over a note: move it up or down (Shift: an octave). A green box is the step playing now.';
    lab.addEventListener('click', (e) => {
      const b = e.target.closest('button');
      if (!b) { core.x.gv_select(t, core.x.gv_sel_step(), core.x.gv_sel_lane()); return; }
      if (b.classList.contains('m')) edit(() => core.x.gv_mute_toggle(t));
      else if (b.classList.contains('s')) edit(() => core.x.gv_solo_toggle(t));
      else if (b.classList.contains('l')) edit(() => core.x.gv_lock_toggle(t));
      else if (b.classList.contains('roll')) { core.x.gv_select(t, core.x.gv_sel_step(), core.x.gv_sel_lane()); edit(() => core.x.gv_roll(t)); }
    });
    row.appendChild(lab);
    gridLabels.push(lab);
    const cells = [];
    for (let i = 0; i < STEPS; i++) {
      const c = document.createElement('div');
      c.className = 'cell';
      c.innerHTML = '<span class="f"></span><span class="n"></span>';
      c.addEventListener('click', (e) => stepClick(t, i, e.shiftKey));
      c.addEventListener('contextmenu', (e) => { e.preventDefault(); stepClick(t, i, true); });
      c.addEventListener('wheel', (e) => {
        if (core.x.gv_type(t) === 1 || i >= core.x.gv_len(t) || !core.x.gv_step_on(t, i)) return;
        e.preventDefault();
        core.x.gv_select(t, i, core.x.gv_sel_lane());
        const d = (e.deltaY < 0 ? 1 : -1) * (e.shiftKey ? 12 : 1);
        edit(() => core.set(P.NOTE, core.x.gv_step_note(t, i) + d), 3000 + t * 32 + i);
      }, { passive: false });
      row.appendChild(c);
      cells.push(c);
    }
    gridCells.push(cells);
    g.appendChild(row);
  }
  const dg = $('drumgrid');
  for (let l = 0; l < LANES; l++) {
    const row = document.createElement('div');
    row.className = 'trow lrow';
    const lab = trackLabel(l, true);
    lab.dataset.help = 'A drum lane. Click its name to hear it. M mute, S solo, L lock.';
    lab.addEventListener('click', (e) => {
      const t = showDrums, b = e.target.closest('button');
      if (t < 0) return;
      if (!b) { core.x.gv_select(t, core.x.gv_sel_step(), l); core.x.gv_audition_lane(t, l); clock.flush(performance.now()); return; }
      if (b.classList.contains('m')) edit(() => core.x.gv_lane_mute_toggle(t, l));
      else if (b.classList.contains('s')) edit(() => core.x.gv_lane_solo_toggle(t, l));
      else if (b.classList.contains('l')) edit(() => core.x.gv_lane_lock_toggle(t, l));
    });
    row.appendChild(lab);
    drumLabels.push(lab);
    const cells = [];
    for (let i = 0; i < STEPS; i++) {
      const c = document.createElement('div');
      c.className = 'cell';
      c.innerHTML = '<span class="f"></span><span class="n"></span>';
      c.addEventListener('click', (e) => laneClick(l, i, e.shiftKey));
      c.addEventListener('contextmenu', (e) => { e.preventDefault(); laneClick(l, i, true); });
      row.appendChild(c);
      cells.push(c);
    }
    drumCells.push(cells);
    dg.appendChild(row);
  }
}

function stepClick(t, i, selectOnly) {
  if (i >= core.x.gv_len(t)) return;
  core.x.gv_select(t, i, core.x.gv_sel_lane());
  if (core.x.gv_type(t) === 1) return;   // a drum track: its lanes open below
  if (!selectOnly) edit(() => core.x.gv_toggle(t, i));
}

function laneClick(l, i, selectOnly) {
  const t = showDrums;
  if (t < 0 || i >= core.x.gv_len(t)) return;
  core.x.gv_select(t, i, l);
  if (!selectOnly) edit(() => core.x.gv_drum_toggle(t, l, i));
}

// a step's marks: L lock, x ratchet, : condition, + chord, % chance, ~ off the grid
const FLAG = (f) => (f & 1 ? 'L' : '') + (f & 4 ? 'x' : '') + (f & 8 ? ':' : '') + (f & 16 ? '+' : '') + (f & 2 ? '%' : '') + (f & 32 ? '~' : '');

function setCls(el, cls) { if (el.className !== cls) el.className = cls; }
function setTxt(el, txt) { if (el.textContent !== txt) el.textContent = txt; }

let styleNames = [];
function drawGrid() {
  if (!styleNames.length) styleNames = core.styles();
  const x = core.x, st = x.gv_sel_track(), ss = x.gv_sel_step(), sl = x.gv_sel_lane();
  for (let t = 0; t < TRACKS; t++) {
    const len = x.gv_len(t), ph = x.gv_playhead(t), drums = x.gv_type(t) === 1, lab = gridLabels[t];
    setTxt(lab.children[0], 'T' + (t + 1));
    const role = x.gv_role(t), roleTxt = role ? `${core.str(x.gv_role_name(role))}/${styleNames[x.gv_role_style(t)] || ''}${x.gv_role_own(t) ? '*' : ''} ` : '';
    setTxt(lab.children[1], `CH${x.gv_channel(t) + 1} ${roleTxt}${core.trackName(t)}${x.gv_resting(t) ? ' REST' : ''}`);
    setCls(lab.children[1], 'tg' + (x.gv_evolving(t) ? ' evo' : ''));
    setCls(lab, 'tlabel' + (t === st ? ' sel' : ''));
    setCls(lab.children[2], 'm' + (x.gv_mute(t) ? ' on' : ''));
    setCls(lab.children[3], 's' + (x.gv_solo(t) ? ' on' : ''));
    setCls(lab.children[4], 'l' + (x.gv_locked(t) ? ' on' : ''));
    lab.parentNode.classList.toggle('quiet', !x.gv_audible(t));
    let hold = 0;
    for (let i = 0; i < STEPS; i++) {
      const c = gridCells[t][i];
      let cls = 'cell' + (i % 4 === 0 ? ' beat' : '');
      let txt = '', flag = '';
      if (i >= len) cls += ' out';
      else {
        const on = x.gv_step_on(t, i);
        if (on) {
          cls += ' on';
          hold = x.gv_step_hold(t, i);
          if (!drums) { txt = core.noteName(x.gv_step_note(t, i)); flag = FLAG(x.gv_step_flags(t, i)); }
        } else if (hold > 0) { cls += ' held'; hold--; }
        if (i === ph) cls += ' ph';
        if (t === st && i === ss) cls += ' sel';
      }
      setCls(c, cls);
      setTxt(c.children[1], txt);
      setTxt(c.children[0], flag);
      if (!drums && i < len && x.gv_step_on(t, i)) c.style.opacity = String(0.45 + 0.55 * x.gv_step_vel(t, i) / 127);
      else if (c.style.opacity) c.style.opacity = '';
    }
  }
  // the lanes of the selected track, if it is a drum track
  const dt = view === 'edit' && x.gv_type(st) === 1 ? st : -1;
  if (dt !== showDrums) { showDrums = dt; $('drums').hidden = dt < 0; }
  if (dt < 0) return;
  setTxt($('drumstitle'), `DRUMS T${dt + 1} (CH${x.gv_channel(dt) + 1}): CLICK A STEP TO ADD OR REMOVE A HIT, CLICK A LANE NAME TO HEAR IT`);
  const len = x.gv_len(dt), ph = x.gv_playhead(dt);
  for (let l = 0; l < LANES; l++) {
    const lab = drumLabels[l];
    setTxt(lab.children[0], String(l + 1));
    setTxt(lab.children[1], `${core.laneName(l)} NOTE ${x.gv_lane_note(l)}`);
    setCls(lab, 'tlabel' + (l === sl ? ' sel' : ''));
    setCls(lab.children[2], 'm' + (x.gv_lane_mute(dt, l) ? ' on' : ''));
    setCls(lab.children[3], 's' + (x.gv_lane_solo(dt, l) ? ' on' : ''));
    setCls(lab.children[4], 'l' + (x.gv_lane_lock(dt, l) ? ' on' : ''));
    lab.parentNode.classList.toggle('quiet', !x.gv_lane_audible(dt, l));
    for (let i = 0; i < STEPS; i++) {
      const c = drumCells[l][i], v = i < len ? x.gv_drum_vel(dt, l, i) : 0;
      let cls = 'cell' + (i % 4 === 0 ? ' beat' : '');
      if (i >= len) cls += ' out';
      else {
        if (v) cls += ' on';
        if (i === ph) cls += ' ph';
        if (l === sl && i === x.gv_sel_step()) cls += ' sel';
      }
      setCls(c, cls);
      c.style.opacity = v ? String(0.45 + 0.55 * v / 127) : '';
    }
  }
}


// What each setting does, shown in the info box at the bottom on hover.
const HELP = {
  BPM: 'Tempo in beats a minute. With Ableton as the clock this follows Ableton.',
  SWING: 'Delays every second 1/16 a little (0-12 ticks) for a shuffled groove.',
  SCALE: 'The scale every generator uses. KEY CHANGE says what happens to the notes already there.',
  ROOT: 'The key (root note) of the scale.',
  KEYMODE: 'When you change SCALE or KEY: KEEP NOTES leaves them, SNAP moves them into the new key, MOVE ALL shifts every note at the next bar.',
  HARM: 'A chord progression the tracks can follow (each track\'s FOLLOWS HARMONY says how). DRIFT wanders between nearby chords.',
  HARM_BARS: 'How many bars each chord of the progression lasts.',
  REALIGN: 'Every this many bars, tracks of different lengths or rates jump back to their step 1 together.',
  ROLE: 'What this track plays. DRUMS: the genre\'s kit. PERC: shaker, congas, rim and bell around it. BASS, KEYS (chords in the genre\'s rhythm), STAB (short chord hits), PADS (held chords), ARP, SYNTH (a looping riff), LEAD (a melody) or TEXTURE (rare soft notes). With STYLE it picks the generator, register, rhythm, note lengths, chords and evolution, and makes a new pattern. AS MADE leaves the track as it is.',
  RSTYLE: 'The genre of this track\'s INSTRUMENT, e.g. BASS in FUNK, PADS in AMBIENT, KEYS in REGGAE. Each track can have its own genre. Tempo and key stay the song\'s (pick SONG STYLE above for the genre\'s own tempo and key).',
  TYPE: 'NOTES: one note (or chord) per step, edited in the piano roll. DRUMS: eight lanes of hits, edited in the drum lanes.',
  CHANNEL: 'The MIDI channel this track sends on. Set the Ableton track\'s MIDI From channel to match.',
  LENGTH: 'Steps in the pattern (1-32). Different lengths drift against each other.',
  RATE: 'How long one step lasts. 1/16 is normal; slower rates stretch the pattern.',
  VOICES: 'MONO plays one note at a time. POLY plays chords and lets notes ring over each other.',
  FOLLOW: 'How the track follows HARMONY: MOVE shifts the whole line, CHORD TONES moves notes to the chord, ROOT plays the chord\'s root (for bass).',
  CHORD: 'Stack a chord on every note the track plays (the pattern itself is unchanged).',
  SWELL: 'A slow rise and fall of loudness over this many bars.',
  SWELL_DEPTH: 'How far the swell dips below the notes\' own velocity.',
  REST: 'Chance each bar that the track rests for 1-4 bars.',
  SHUFFLE: 'Each note lands a little early or late, differently every time round.',
  OFFGRID: 'Keep every note slightly off the grid, for a loose feel.',
  CHAIN: 'Play the slots 1 to N in turn, one after another.',
  CHAIN_BARS: 'Bars each chained slot plays for.',
  MORPH: '0 jumps to the next slot. Above 0, steps change towards it a few at a time.',
  GEN: 'The generator ROLL uses to write this track\'s patterns.',
  P0: 'A setting of the generator.', P1: 'A setting of the generator.', P2: 'A setting of the generator.', P3: 'A setting of the generator.',
  BASE: 'The lowest note the generator writes.',
  SPAN: 'How many octaves above the lowest note it may use.',
  BUSY: 'How busy the drum kit is: 50 is the style\'s own, less is sparser, more is busier.',
  ELANE: 'The drum lane EUCLID HITS sets.',
  EHITS: 'Spread this many hits evenly over the lane (a Euclidean rhythm). 0 uses the kit\'s own pattern.',
  EROT: 'Turn the Euclidean rhythm by this many steps.',
  XFORM: 'A change to apply to the whole track with APPLY (reverse, invert, transpose, shift, thin, fill ...).',
  XAMT: 'How much the transform does.',
  EVERY: 'Change the pattern a little every this many bars, while it plays.',
  AMOUNT: 'Chance that each step changes when it evolves.',
  EVO0: 'Evolution may move notes up or down the scale.', EVO1: 'Evolution may add or remove steps.', EVO2: 'Evolution may change velocities.',
  EVO3: 'Evolution may turn the pattern round by a step.', EVO4: 'Evolution may roll a fresh pattern from the generator now and then.',
  EVO5: 'Evolution may change steps\' chances.', EVO6: 'Evolution may nudge steps\' timing.', EVO7: 'Evolution may add or take away ratchets and conditions.',
  MINHITS: 'Evolution keeps at least this many steps on.', MAXHITS: 'Evolution keeps at most this many steps on (0 = any).',
  PULL: 'Chance each bar that a changed step goes back to the ANCHOR pattern.',
  ON: 'Whether the selected step plays.', NOTE: 'The step\'s note (60 = C4; Ableton calls it C3).', VEL: 'How hard the note plays (1-127).',
  GATE: 'How long the note sounds, as a share of the step.', HOLD: 'Tie the note over this many more steps.',
  NUDGE: 'Play the step a little early (-) or late (+).', PROB: 'Chance the step plays each time round.',
  LOCK: 'Rolls and evolution leave a locked step alone.', SCHORD: 'A chord built on this step\'s note (the track turns POLY).',
  RATCHET: 'Repeat the note this many times inside its step.', COND: 'Which passes the step plays on (1:2 = every other time round, FIRST, PRE ...).',
  DLANE: 'The drum lane edited below.', DVEL: 'Velocity of the hit on this step (0 = no hit).', DPROB: 'Chance the hit plays.',
  DRAT: 'Repeat the hit inside its step.', DCOND: 'Which passes the hit plays on.',
  MOD_ON: 'Modulation on or off: four LFOs that move MIDI CCs (filters, pan, sends, macros in Ableton). Off: no CC is sent.',
  LFO: 'Which of the four LFOs the settings below change.', LWAVE: 'The LFO\'s shape: SINE, TRIANGLE, RAMPS, SQUARE, S+H (random steps) or SMOOTH (random glides).',
  LSYNC: 'On: the cycle is in bars and beats and follows the tempo, starting again with bar 1. Off: in seconds.',
  LRATE: 'How long one cycle of the LFO takes.', LPHASE: 'Where in its cycle the LFO starts at bar 1.',
  LHOLD: 'Pause the LFO where it is: its CCs stop moving.', LSTOPHOLD: 'Pause the LFO while Genvolve is stopped.',
  DEST: 'Which of the 16 destinations the settings below change. Each one moves one CC.',
  DON: 'This destination sends its CC.', DLFO: 'The LFO that moves it.',
  DTO: 'Where it goes: a track\'s MIDI channel (it follows the track), the channels of T1-T4, T5-T8 or all eight, or a fixed channel.',
  DCC: 'The MIDI CC number it sends (74 is often a filter cutoff). In Ableton: map it with MIDI Map mode and SEND ONCE.',
  DLO: 'The lowest value it sends.', DHI: 'The highest value it sends. LOW to HIGH is how far it moves.',
  DINV: 'Move the other way: HIGH when the LFO is low.',
};
const BUTTON_HELP = {
  'SNAP NOTES INTO KEY': 'Move every note into the current scale now.',
  'REALIGN NOW': 'Every track back to its step 1 now.',
  'ROLL NEW PATTERN': 'A new pattern from the generator set here (key R). On an INSTRUMENT track, changing these settings makes them the track\'s own (a * after its name on the grid), so ROLL keeps them. UNDO takes it back.',
  'APPLY': 'Apply the transform to the track.',
  'SET ANCHOR': 'Remember this pattern: evolution is pulled back towards it (PULL TO ANCHOR).',
  'CLEAR': 'Forget the anchor.',
  'RESET TO INSTRUMENT': 'A new pattern for this INSTRUMENT and INSTRUMENT STYLE, with the instrument\'s own generator: it undoes changes made under GENERATE (the * goes). On an AS MADE track it rolls a new pattern.',
  'SEND ONCE': 'Send this destination\'s CC once, now. In Ableton: press MIDI Map mode (Cmd+M), click the knob to move, then click SEND ONCE; Ableton learns it.',
};

function reroll() { core.x.gv_reapply_role(core.x.gv_sel_track()); }

// ---------------------------------------------------------------- tabs
// The track grid always shows; under it one tab at a time: EDIT (piano roll
// or drum lanes + the STEP card), TRACK (TRACK, GENERATE, EVOLVE cards), VARY
// (one-off changes + TRANSFORM), PERFORM ('live'), ARRANGE, SONG, MOD. Keys
// E T V P A S M. Each card says which tab it is on (CARDS[].tab).
const VIEW_SECTIONS = { live: 'live', vary: 'vary', arrange: 'arrange' };
let view = 'edit';
function setView(v) {
  if (!VIEWS.includes(v)) v = 'edit';
  view = v;
  document.body.dataset.view = v;
  document.querySelectorAll('#tabs [data-view]').forEach((b) => b.classList.toggle('on', b.dataset.view === v));
  for (const id of ['live', 'vary', 'arrange']) $(id).hidden = VIEW_SECTIONS[v] !== id;
  if (v === 'edit') { rollTrack = -1; showDrums = -2; } else $('editor').scrollTop = 0;
  prefs.view = v; savePrefs();
}

const stripEls = [], sceneEls = [];
function buildLive() {
  const sc = $('scenes');
  for (let k = 0; k < 8; k++) {
    const d = document.createElement('div');
    d.className = 'scene';
    d.innerHTML = `<button class="play" data-help="Play scene ${k + 1}: what the SCENES table on ARRANGE says (at first slot ${k + 1} of every track that has it). While playing it switches at the next SWITCH EVERY bar line; click again to cancel.">SCENE ${k + 1}</button><div class="sn"></div><button class="store" data-help="Store every track's pattern now as scene ${k + 1}: into slot ${k + 1}, or into the slot the SCENES table picks for each track that is ON. A used scene needs a second click. UNDO takes it back.">STORE</button>`;
    d.children[0].onclick = () => {
      const x = core.x;
      if (x.gv_scene_queued() === k) { x.gv_scene_queue(-1); say('SCENE CANCELLED'); return; }
      if (!x.gv_scene_tracks(k)) { say(`SCENE ${k + 1} IS EMPTY: STORE IT FIRST`); return; }
      edit(() => { if (x.gv_scene_queue(k)) say(`SCENE ${k + 1} COMES IN AT THE NEXT SWITCH`); });
    };
    d.children[2].onclick = () => {
      if (core.x.gv_scene_tracks(k) && !confirmTwice('scene' + k, `SCENE ${k + 1} IS IN USE: CLICK STORE AGAIN TO REPLACE IT`)) return;
      edit(() => core.x.gv_scene_store(k));
    };
    sc.appendChild(d);
    sceneEls.push(d);
  }
  const st = $('strips');
  for (let t = 0; t < TRACKS; t++) {
    const d = document.createElement('div');
    d.className = 'strip';
    d.innerHTML = `<span class="sname" data-help="Mute and solo are the M and S on the track grid above."></span>` +
      `<label class="dens" data-help="DENSITY: left plays fewer of the notes (beats 1 and 3 stay longest), right adds softer ghost notes and hits. The pattern itself is not changed; double-click for 0."><span>THIN</span><input type="range" min="-100" max="100" step="5"><span>BUSY</span><em></em></label>` +
      `<button class="fill" data-help="FILL while held: a drum track rolls the snare up and plays every hat; a note track plays every step and lifts the last beat. Let go and it goes straight back. Shift-click keeps it on.">FILL</button>`;
    const [name, dens, fill] = d.children;
    const range = dens.querySelector('input');
    range.oninput = () => { core.x.gv_set_density(t, Number(range.value)); dirty = true; };
    dens.ondblclick = () => { core.x.gv_set_density(t, 0); dirty = true; };
    let latched = false;
    fill.onpointerdown = (e) => {
      if (e.shiftKey) { latched = !latched; core.x.gv_fill(t, latched ? 1 : 0); return; }
      latched = false;
      fill.setPointerCapture(e.pointerId);
      core.x.gv_fill(t, 1);
    };
    const release = () => { if (!latched) core.x.gv_fill(t, 0); };
    fill.onpointerup = release;
    fill.onpointercancel = release;
    st.appendChild(d);
    stripEls.push({ d, name, range, em: dens.querySelector('em'), fill });
  }
  $('quant').onchange = () => { core.x.gv_set_quant(Number($('quant').value)); dirty = true; };
  // VARIATION: MUTATE, AUTO FILL, A/B
  $('mutgo').onclick = () => {
    const amt = Math.max(1, Math.min(100, parseInt($('mutamt').value, 10) || 20)), all = $('mutwho').value === 'all';
    const t = core.x.gv_sel_track();
    if (!all && core.x.gv_locked(t)) { say(`T${t + 1} IS LOCKED`); return; }
    edit(() => core.x.gv_mutate(all ? -1 : t, amt));
    say(`MUTATED ${all ? 'EVERY TRACK' : 'T' + (t + 1)} BY ${amt}% (UNDO TAKES IT BACK)`);
  };
  const setAF = () => { core.x.gv_set_auto_fill(Number($('afevery').value), Number($('afwho').value)); dirty = true; };
  $('afevery').onchange = setAF;
  $('afwho').onchange = setAF;
  for (let c = 1; c <= 16; c++) $('slch').add(new Option(`CH ${c}`, String(c)));
  for (let k = 0; k < 8; k++) $('slscene').add(new Option(`SCENE ${k + 1}`, String(k)));
  const setSL = () => {
    const base = Math.max(0, Math.min(120, parseInt($('slbase').value, 10) || 0));
    core.x.gv_set_launch(Number($('slch').value), base);
    dirty = true;
  };
  $('slch').onchange = setSL;
  $('slbase').onchange = setSL;
  $('slsend').onclick = () => {
    const x = core.x, k = Number($('slscene').value);
    if (!x.gv_launch_ch()) { say('PICK A SCENE LAUNCH CHANNEL FIRST'); return; }
    x.gv_launch_note(k); clock.flush(performance.now());
    say(`SENT NOTE ${x.gv_launch_base() + k} ON CH ${x.gv_launch_ch()} (SCENE ${k + 1})`);
  };
  for (let k = 0; k < 8; k++) $('mphto').add(new Option(`SCENE ${k + 1}`, String(k)));
  $('mphgo').onclick = () => {
    const x = core.x, all = $('mphwho').value === 'all', t = x.gv_sel_track();
    let busy = false;
    for (let i = 0; i < TRACKS; i++) busy ||= x.gv_morph_left(i) > 0;
    if (busy) { x.gv_morph_to(-1, -1, 0); say('MORPH STOPPED WHERE IT WAS'); return; }
    const k = Number($('mphto').value), bars = Number($('mphbars').value);
    if (!x.gv_scene_tracks(k)) { say(`SCENE ${k + 1} IS EMPTY: STORE IT FIRST`); return; }
    const n = x.gv_morph_to(all ? -1 : t, k, bars);
    say(n ? `${n} TRACK${n > 1 ? 'S' : ''} GLIDE TO SCENE ${k + 1} OVER ${bars} BARS${core.playing() ? '' : ' (FROM PLAY)'}` : 'NOTHING TO MORPH (LOCKED, OR NOT IN THE SCENE)');
    dirty = true;
  };
  for (let t = 0; t < TRACKS; t++) { $('crdst').add(new Option(`T${t + 1}`, String(t))); $('crsrc').add(new Option(`T${t + 1}`, String(t))); }
  $('crdst').value = '2'; $('crsrc').value = '1';
  $('crgo').onclick = () => {
    const x = core.x, a = Number($('crsrc').value), b = Number($('crdst').value);
    if (a === b) { say('PICK TWO DIFFERENT TRACKS'); return; }
    let n = -1;
    edit(() => { n = x.gv_respond(a, b, Number($('crhow').value), Number($('crafter').value)); });
    if (n === 0) say(`T${a + 1} HAS NO GAPS FOR AN ANSWER (OR NO NOTES): THIN IT OUT FIRST`);
  };
  $('grgo').onclick = () => {
    const x = core.x, all = $('grwho').value === 'all', t = x.gv_sel_track();
    const amt = Math.max(0, Math.min(100, parseInt($('gramt').value, 10) || 0));
    if (!all && x.gv_locked(t)) { say(`T${t + 1} IS LOCKED`); return; }
    edit(() => x.gv_groove(all ? -1 : t, Number($('grtmpl').value), amt));
    say(`${$('grtmpl').selectedOptions[0].textContent} ON ${all ? 'EVERY TRACK' : 'T' + (t + 1)}${amt < 100 ? ` AT ${amt}%` : ''} (UNDO TAKES IT BACK)`);
  };
  $('glgo').onclick = () => {
    const x = core.x;
    if (x.gv_bpm_glide_left()) { x.gv_bpm_glide(0, 0); say('TEMPO GLIDE STOPPED'); return; }
    if (clock.mode !== 'internal') { say('TEMPO GLIDE NEEDS GENVOLVE IS THE CLOCK (ABLETON SETS ITS OWN TEMPO)'); return; }
    const bpm = Math.max(30, Math.min(300, parseInt($('glbpm').value, 10) || 120)), bars = Number($('glbars').value);
    x.gv_bpm_glide(bpm, bars);
    say(`TEMPO GLIDES TO ${bpm} BPM OVER ${bars} BARS`);
  };
  $('abA').onclick = () => abFlip('A');
  $('abB').onclick = () => abFlip('B');
  $('abcopy').onclick = () => {
    const o = ab.cur === 'A' ? 'B' : 'A';
    ab[o] = core.save();
    saveAB();
    say(`${ab.cur} COPIED ONTO ${o}`);
  };
}

// A/B: two versions of the whole set (kept in the browser)
const AB_KEY = 'genvolve.ab';
const ab = (() => {
  try { const v = JSON.parse(localStorage.getItem(AB_KEY) || '{}'); return { cur: v.cur === 'B' ? 'B' : 'A', A: typeof v.A === 'string' ? v.A : '', B: typeof v.B === 'string' ? v.B : '' }; }
  catch (e) { return { cur: 'A', A: '', B: '' }; }
})();
function saveAB() { try { localStorage.setItem(AB_KEY, JSON.stringify(ab)); } catch (e) { say('A/B COULD NOT BE KEPT: BROWSER STORAGE IS FULL'); } }
function abFlip(to) {
  if (to === ab.cur) { say(`${to} IS PLAYING`); return; }
  const here = core.save(), fresh = !ab[to];
  const there = ab[to] || here;
  ab[ab.cur] = here;
  let okLoad = false;
  edit(() => { okLoad = core.loadKeep(there); });
  if (!okLoad) { say(`${to} COULD NOT BE READ: KEPT ${ab.cur}`); return; }
  clock.applySync();
  ab.cur = to;
  ab[to] = there;
  saveAB();
  say(fresh ? `${to} IS A COPY OF ${to === 'A' ? 'B' : 'A'}: CHANGE IT, THEN FLIP BACK TO COMPARE` : `NOW PLAYING ${to}`);
}

function drawLive() {
  const x = core.x;
  const ae = document.activeElement;
  if (ae !== $('afevery') && $('afevery').value !== String(x.gv_auto_fill())) $('afevery').value = String(x.gv_auto_fill());
  if (ae !== $('afwho') && $('afwho').value !== String(x.gv_auto_fill_all())) $('afwho').value = String(x.gv_auto_fill_all());
  let mph = -1, mphLeft = 0;
  for (let i = 0; i < TRACKS; i++) if (x.gv_morph_left(i) > mphLeft) { mphLeft = x.gv_morph_left(i); mph = x.gv_morph_slot(i); }
  setTxt($('mphgo'), mphLeft ? 'STOP' : 'MORPH');
  setTxt($('glgo'), x.gv_bpm_glide_left() ? 'STOP' : 'GLIDE');
  setTxt($('mphstate'), (mphLeft ? `GLIDING TO SCENE ${mph + 1}, ${mphLeft} BAR${mphLeft > 1 ? 'S' : ''} TO GO` : '') +
    (x.gv_bpm_glide_left() ? `${mphLeft ? ' . ' : ''}TEMPO ${core.bpm()} -> ${x.gv_bpm_glide_to()} BPM` : ''));
  setCls($('abA'), 'ab' + (ab.cur === 'A' ? ' cur' : ''));
  setCls($('abB'), 'ab' + (ab.cur === 'B' ? ' cur' : '') + (ab.B || ab.cur === 'B' ? '' : ' empty'));
  const now = x.gv_scene_now(), q = x.gv_scene_queued();
  sceneEls.forEach((d, k) => {
    const n = x.gv_scene_tracks(k);
    setCls(d, 'scene' + (n ? ' used' : '') + (k === now ? ' cur' : '') + (k === q ? ' queued' : ''));
    setTxt(d.children[1], n ? `${n} TRACK${n > 1 ? 'S' : ''}` : 'EMPTY');
  });
  if ($('quant').value !== String(x.gv_quant())) $('quant').value = String(x.gv_quant());
  const sw = x.gv_switch_in();
  setTxt($('lvstate'), q >= 0 && sw ? `SCENE ${q + 1} IN ${Math.floor(sw / 16)} BAR${Math.floor(sw / 16) === 1 ? '' : 'S'} ${sw % 16} BEAT${sw % 16 === 1 ? '' : 'S'}`
    : q >= 0 ? `SCENE ${q + 1} WAITING FOR PLAY` : now >= 0 ? `PLAYING SCENE ${now + 1}` : '');
  stripEls.forEach((e, t) => {
    setTxt(e.name, `T${t + 1} ${core.trackName(t)}${x.gv_mute(t) ? ' (MUTED)' : x.gv_audible(t) ? '' : ' (SOLO ELSEWHERE)'}`);
    const dv = x.gv_density(t);
    if (document.activeElement !== e.range && e.range.value !== String(dv)) e.range.value = String(dv);
    setTxt(e.em, dv > 0 ? '+' + dv : String(dv));
    setCls(e.fill, 'fill' + (x.gv_filling(t) ? ' on' : ''));
    e.d.classList.toggle('quiet', !x.gv_audible(t));
  });
}

let arrSig = '';
function buildArrange() {
  $('arron').onclick = () => { edit(() => { core.x.gv_arr_set_on(core.x.gv_arr_on() ? 0 : 1); say(core.x.gv_arr_on() ? 'ARRANGE ON: START PLAYS THE SECTIONS' : 'ARRANGE OFF: SCENES ARE YOURS TO PLAY'); }); drawArrSwitch(); };
  $('arrpill').onclick = () => setView('arrange');
  $('arrend').onchange = () => edit(() => core.x.gv_arr_set_end(Number($('arrend').value)));
  $('arradd').onclick = () => edit(() => core.x.gv_arr_insert(core.x.gv_arr_n()));
  $('arrexport').onclick = exportSong;
  wireSceneTable();
  $('sweepcc').onchange = () => edit(() => core.x.gv_set_sweep_cc(Number($('sweepcc').value) || 74));
  $('capture').onclick = () => edit(() => core.x.gv_scene_capture(1));
  $('lvcapture').onclick = () => edit(() => core.x.gv_scene_capture(1));
  $('arrlist').addEventListener('change', (e) => {
    const r = e.target.closest('[data-i]');
    if (!r) return;
    const i = Number(r.dataset.i), f = Number(e.target.dataset.f);
    edit(() => core.x.gv_arr_set(i, f, Number(e.target.value)));
  });
  $('arrlist').addEventListener('click', (e) => {
    const b = e.target.closest('button'), r = e.target.closest('[data-i]');
    if (!b || !r) return;
    const i = Number(r.dataset.i);
    if (b.dataset.a === 'del') edit(() => core.x.gv_arr_delete(i));
    else if (b.dataset.a === 'ins') edit(() => core.x.gv_arr_insert(i + 1));
  });
}

// The SCENES table on ARRANGE: a column per scene, a row per track; each
// cell is ON/OFF (off = muted while that scene plays) and which saved
// pattern slot it plays. Built again only when something in it changed.
let sceneSig = '';
function wireSceneTable() {
  const box = $('scenetable');
  box.addEventListener('click', (e) => {
    const b = e.target.closest('button');
    if (!b) return;
    const k = Number(b.dataset.k), t = Number(b.dataset.t);
    if (b.dataset.a === 'reset') edit(() => core.x.gv_scene_reset(k));
    else if (b.dataset.a === 'on') edit(() => core.x.gv_scene_set(k, t, core.x.gv_scene_on(k, t) ? 0 : 1, core.x.gv_scene_slot(k, t)));
  });
  box.addEventListener('change', (e) => {
    const sel = e.target.closest('select');
    if (!sel) return;
    const k = Number(sel.dataset.k), t = Number(sel.dataset.t);
    edit(() => core.x.gv_scene_set(k, t, core.x.gv_scene_on(k, t), Number(sel.value)));
    sceneSig = '';
  });
}
function drawSceneTable() {
  const x = core.x, box = $('scenetable'), now = x.gv_scene_now();
  const parts = [now];
  for (let k = 0; k < 8; k++) {
    parts.push(x.gv_scene_custom(k));
    for (let t = 0; t < TRACKS; t++) parts.push(x.gv_scene_on(k, t), x.gv_scene_slot(k, t));
  }
  for (let t = 0; t < TRACKS; t++) {
    parts.push(core.trackName(t));
    for (let k = 0; k < 8; k++) parts.push(x.gv_track_slot_used(t, k), core.str(x.gv_track_slot_name(t, k)));
  }
  const sig = parts.join('|'), ae = document.activeElement;
  if (sig === sceneSig || (box.contains(ae) && ae.tagName === 'SELECT')) return;
  sceneSig = sig;
  let h = '<div class="sth"></div>';
  for (let k = 0; k < 8; k++) {
    h += `<div class="sth${k === now ? ' cur' : ''}">SCENE ${k + 1}` +
      (x.gv_scene_custom(k) ? ` <button data-a="reset" data-k="${k}" data-help="Put scene ${k + 1} back to slot ${k + 1} of every track, every track on.">RESET</button>` : '') + '</div>';
  }
  for (let t = 0; t < TRACKS; t++) {
    h += `<div class="stn">T${t + 1} ${core.trackName(t)}</div>`;
    for (let k = 0; k < 8; k++) {
      const on = x.gv_scene_on(k, t), sl = x.gv_scene_slot(k, t);
      const opts = [0, 1, 2, 3, 4, 5, 6, 7].map((j) => {
        const nm = core.str(x.gv_track_slot_name(t, j)), named = nm && nm !== `SLOT ${j + 1}`;
        const txt = !x.gv_track_slot_used(t, j) ? `${j + 1} \u00b7 EMPTY` : named ? `${j + 1} ${nm}` : `SLOT ${j + 1}`;
        return `<option value="${j}"${j === sl ? ' selected' : ''}>${txt}</option>`;
      }).join('');
      const empty = on && !x.gv_track_slot_used(t, sl);
      h += `<div class="stc${on ? '' : ' off'}${empty ? ' empty' : ''}">` +
        `<button data-a="on" data-k="${k}" data-t="${t}" class="${on ? 'on' : ''}" data-help="T${t + 1} in scene ${k + 1}: ON plays it, OFF mutes it while the scene plays.">${on ? 'ON' : 'OFF'}</button>` +
        `<select data-k="${k}" data-t="${t}" data-help="Which of T${t + 1}'s 8 saved patterns scene ${k + 1} plays. (EMPTY): nothing saved there yet, so the track keeps playing what it plays.">${opts}</select></div>`;
    }
  }
  box.innerHTML = h;
}

// ARRANGE ON / OFF: the big switch on the tab and a pill in the header.
function drawArrSwitch() {
  const on = !!core.x.gv_arr_on();
  setTxt($('arron'), on ? 'ARRANGE ON' : 'ARRANGE OFF');
  $('arron').classList.toggle('on', on);
  $('arrpill').hidden = !on;
}

function drawLaunch() {
  const x = core.x, ae = document.activeElement;
  if (ae !== $('sweepcc') && $('sweepcc').value !== String(x.gv_sweep_cc())) $('sweepcc').value = String(x.gv_sweep_cc());
  if (ae !== $('slch') && $('slch').value !== String(x.gv_launch_ch())) $('slch').value = String(x.gv_launch_ch());
  if (ae !== $('slbase') && $('slbase').value !== String(x.gv_launch_base())) $('slbase').value = String(x.gv_launch_base());
  const slc = x.gv_launch_ch();
  setTxt($('slstate'), slc ? `SCENE 1 = NOTE ${x.gv_launch_base()} ON CH ${slc}` : '');
}

function drawArrange() {
  guard('scene launch', drawLaunch);
  guard('scene table', drawSceneTable);
  const x = core.x, n = x.gv_arr_n();
  if ($('arrend').value !== String(x.gv_arr_end())) $('arrend').value = String(x.gv_arr_end());
  const fields = [];
  for (let i = 0; i < n; i++) fields.push(`${x.gv_arr_get(i, 0)}.${x.gv_arr_get(i, 1)}.${x.gv_arr_get(i, 2)}.${x.gv_arr_get(i, 3)}`);
  const sig = fields.join(',') + '|' + [0, 1, 2, 3, 4, 5, 6, 7].map((k) => x.gv_scene_tracks(k)).join('');
  const list = $('arrlist');
  const ae = document.activeElement, editing = list.contains(ae) && (ae.tagName === 'INPUT' || ae.tagName === 'SELECT');
  if (sig !== arrSig && !editing) {
    arrSig = sig;
    const sceneOpts = (sel) => [0, 1, 2, 3, 4, 5, 6, 7].map((k) => `<option value="${k}"${k === sel ? ' selected' : ''}>SCENE ${k + 1}${x.gv_scene_tracks(k) ? '' : ' (EMPTY)'}</option>`).join('');
    const fillOpts = (sel) => ['NO TRANSITION', 'FILL: DRUMS', 'FILL: ALL', 'DRUM DROP', 'FILTER SWEEP'].map((t, k) => `<option value="${k}"${k === sel ? ' selected' : ''}>${t}</option>`).join('');
    list.innerHTML = n ? fields.map((_, i) => `<div class="arow" data-i="${i}"><span class="anum">${i + 1}</span>` +
      `<select data-f="0" data-help="The scene this section plays (the SCENES table above says what it plays).">${sceneOpts(x.gv_arr_get(i, 0))}</select>` +
      `<label data-help="How many bars the scene plays.">BARS <input type="number" data-f="1" min="1" max="64" value="${x.gv_arr_get(i, 1)}"></label>` +
      `<label data-help="Play those bars this many times before the next section (the transition comes in the very last bar).">&times; <input type="number" data-f="3" min="1" max="16" value="${x.gv_arr_get(i, 3)}"></label>` +
      `<select data-f="2" data-help="The transition in the section's last bar, into the next one. FILL: DRUMS or FILL: ALL plays a fill. DRUM DROP: the drum tracks fall silent. FILTER SWEEP: the SWEEP CC falls from 127 to 0 through the bar on every track's channel and is back at 127 on the bar line (map it in Ableton to a filter's cutoff, Cmd+M).">${fillOpts(x.gv_arr_get(i, 2))}</select>` +
      `<button data-a="ins" data-help="Add a section after this one.">+</button><button data-a="del" data-help="Remove this section.">&#10005;</button><i class="abar"><b></b></i></div>`).join('')
      : '<p class="mnone">NO SECTIONS YET. SET UP SCENES ABOVE (OR STORE THEM ON PERFORM), THEN + ADD SECTION.</p>';
  }
  const w = x.gv_arr_where(), cur = w >= 0 ? Math.floor(w / 1000) : -1;
  list.querySelectorAll('.arow').forEach((r, i) => {
    r.classList.toggle('cur', i === cur);
    const b = r.querySelector('.abar b');
    b.style.width = i === cur ? ((w % 1000) / Math.max(1, x.gv_arr_get(i, 4)) * 100).toFixed(0) + '%' : '0';
  });
  const total = x.gv_arr_total();
  setTxt($('arrstate'), `${n} SECTION${n === 1 ? '' : 'S'}, ${total} BARS` + (cur >= 0 ? ` . PLAYING ${cur + 1}, BAR ${(w % 1000) + 1} OF ${x.gv_arr_get(cur, 4)}` : x.gv_arr_on() && n ? ' . STARTS FROM SECTION 1 ON PLAY' : ''));
}

// ---------------------------------------------------------------- piano roll
const ROLL_ROWS = 25;   // two octaves and one note
let rollTop = 72, rollTrack = -1;
// the note on each row: every note (ALL), or only the scale's (SCALE, CHORD)
const rowNotes = new Array(ROLL_ROWS).fill(0), lockCt = new Array(ROLL_ROWS).fill(false);
function computeRows() {
  const x = core.x, lock = prefs.rollLock;
  let n = rollTop;
  for (let r = 0; r < ROLL_ROWS; r++) {
    if (lock !== 'all') while (n > 0 && !x.gv_in_scale(n)) n--;
    rowNotes[r] = Math.max(0, n);
    n--;
  }
}
// CHORD: a click on a row that is not a chord tone takes the nearest one
function lockNote(note) {
  if (prefs.rollLock !== 'chord') return note;
  for (let d = 0; d < 12; d++) {
    if (core.x.gv_chord_tone(note - d)) return note - d;
    if (core.x.gv_chord_tone(note + d)) return note + d;
  }
  return note;
}
const rollKeys = [], rollCells = [];
const BLACK = [1, 3, 6, 8, 10];

function buildRoll() {
  const g = $('rollgrid');
  for (let r = 0; r < ROLL_ROWS; r++) {
    const row = document.createElement('div');
    row.className = 'prow';
    const key = document.createElement('div');
    key.className = 'pkey';
    key.dataset.help = 'A note. Click it to hear it.';
    key.addEventListener('click', () => {
      const t = core.x.gv_sel_track();
      core.x.gv_audition_note(t, rowNotes[r]);
      clock.flush(performance.now());
    });
    row.appendChild(key);
    rollKeys.push(key);
    const cells = [];
    for (let i = 0; i < STEPS; i++) {
      const c = document.createElement('div');
      c.className = 'pc';
      c.addEventListener('click', (e) => {
        const t = core.x.gv_sel_track();
        if (i >= core.x.gv_len(t)) return;
        if (e.shiftKey) { core.x.gv_select(t, i, core.x.gv_sel_lane()); return; }
        edit(() => core.x.gv_roll_click(t, i, lockNote(rowNotes[r])));
      });
      c.addEventListener('contextmenu', (e) => { e.preventDefault(); const t = core.x.gv_sel_track(); core.x.gv_select(t, i, core.x.gv_sel_lane()); });
      row.appendChild(c);
      cells.push(c);
    }
    rollCells.push(cells);
    row.dataset.help = 'Piano roll. Click a square to put the step on that note (click it again to switch it off). On a POLY track clicks add and remove chord notes. Shift-click selects the step. Dim rows are outside the scale.';
    g.appendChild(row);
  }
  $('rolllock').value = prefs.rollLock;
  $('rolllock').onchange = () => { prefs.rollLock = $('rolllock').value; savePrefs(); fitRoll(core.x.gv_sel_track()); };
  $('rollup').onclick = () => { rollTop = Math.min(127, rollTop + 12); centreRoll(); };
  $('rolldown').onclick = () => { rollTop = Math.max(ROLL_ROWS - 1, rollTop - 12); centreRoll(); };
  $('rollfit').onclick = () => fitRoll(core.x.gv_sel_track());
}

// Put the track's notes (or its generator's range) in the middle of the roll.
function fitRoll(t) {
  const x = core.x;
  let lo = 999, hi = -1;
  for (let i = 0; i < x.gv_len(t); i++) if (x.gv_step_on(t, i)) { const n = x.gv_step_note(t, i); lo = Math.min(lo, n); hi = Math.max(hi, n + 7); }
  if (hi < 0) { lo = x.gv_base(t); hi = lo + 12 * x.gv_span(t); }
  const mid = Math.round((lo + hi) / 2);
  rollTop = Math.max(ROLL_ROWS - 1, Math.min(127, mid + 12));
  if (prefs.rollLock !== 'all') {   // half the rows above the middle, in scale notes
    let n = mid, k = 0;
    while (n < 127 && k < ROLL_ROWS >> 1) { n++; if (x.gv_in_scale(n)) k++; }
    rollTop = n;
  }
  centreRoll();
}

// When the roll is taller than its room, scroll it so the middle rows (where
// fitRoll put the notes) show.
function centreRoll() {
  requestAnimationFrame(() => {
    const ed = $('editor'), g = $('rollgrid');
    if (ed.scrollHeight <= ed.clientHeight) return;
    ed.scrollTop = Math.max(0, g.offsetTop - ed.offsetTop + g.offsetHeight / 2 - ed.clientHeight / 2);
  });
}

function drawRoll() {
  const x = core.x, t = x.gv_sel_track(), show = view === 'edit' && x.gv_type(t) === 0;
  $('roll').hidden = !show;
  if (!show) return;
  if (t !== rollTrack) { rollTrack = t; fitRoll(t); }
  setTxt($('rolltitle'), `PIANO ROLL T${t + 1} (CH${x.gv_channel(t) + 1}, ${x.gv_poly(t) ? 'POLY: CLICKS ADD CHORD NOTES' : 'MONO'})`);
  const len = x.gv_len(t), ph = x.gv_playhead(t), ss = x.gv_sel_step();
  computeRows();
  if (prefs.rollLock === 'chord') setTxt($('rolltitle'), $('rolltitle').textContent + ` . CHORD ${core.str(x.gv_chord_roman())}`);
  const holdLeft = new Array(ROLL_ROWS).fill(0);
  for (let r = 0; r < ROLL_ROWS; r++) {
    const note = rowNotes[r], pc = ((note % 12) + 12) % 12, oos = !x.gv_in_scale(note);
    const ct = prefs.rollLock === 'chord' && x.gv_chord_tone(note);
    setCls(rollKeys[r], 'pkey' + (BLACK.includes(pc) ? ' black' : '') + (oos ? ' oos' : '') + (pc === 0 ? ' c' : '') + (ct ? ' ct' : ''));
    setTxt(rollKeys[r], `${core.noteName(note)}  ${note}`);
  }
  for (let r = 0; r < ROLL_ROWS; r++) lockCt[r] = prefs.rollLock === 'chord' && x.gv_chord_tone(rowNotes[r]);
  for (let i = 0; i < STEPS; i++) {
    const on = i < len && x.gv_step_on(t, i), main = on ? x.gv_step_note(t, i) : -1, hold = on ? x.gv_step_hold(t, i) : 0;
    for (let r = 0; r < ROLL_ROWS; r++) {
      const note = rowNotes[r];
      let cls = 'pc' + (i % 4 === 0 ? ' beat' : '');
      if (i >= len) cls += ' out';
      else {
        const has = on ? x.gv_roll_has(t, i, note) : 0;
        if (has === 2) { cls += ' on'; holdLeft[r] = hold; }
        else if (has === 1) { cls += ' chord'; holdLeft[r] = hold; }
        else if (holdLeft[r] > 0 && !on) { cls += ' held'; holdLeft[r]--; }
        else { if (holdLeft[r] > 0) holdLeft[r] = 0; if (!x.gv_in_scale(note)) cls += ' oos'; else if (lockCt[r]) cls += ' ct'; }
        if (i === ph) cls += ' ph';
        if (i === ss) cls += ' sel';
      }
      setCls(rollCells[r][i], cls);
    }
  }
  drawLane();
}

// ---------------------------------------------------------------- lanes under the piano roll
const laneCells = [];
let laneKey = null;
function buildLane() {
  const g = $('lanegrid');
  laneKey = document.createElement('div');
  laneKey.className = 'lk';
  g.appendChild(laneKey);
  for (let i = 0; i < STEPS; i++) {
    const c = document.createElement('div');
    c.className = 'lc';
    c.appendChild(document.createElement('b'));
    g.appendChild(c);
    laneCells.push(c);
  }
  // drag across the steps to draw: the height in the cell is the value
  let rects = null;
  const at = (e) => {
    for (let i = 0; i < STEPS; i++) { const r = rects[i]; if (e.clientX >= r.left - 0.5 && e.clientX < r.right + 1) return { i, f: Math.max(0, Math.min(1, (r.bottom - e.clientY) / r.height)) }; }
    return null;
  };
  const paint = (e, clear) => {
    const hit = at(e);
    if (!hit) return;
    const x = core.x, t = x.gv_sel_track(), lane = $('lanesel').value;
    if (hit.i >= x.gv_len(t)) return;
    if (lane === 'cc') edit(() => x.gv_set_cc_val(t, hit.i, clear ? -1 : Math.round(hit.f * 127)), 0x4C430000 + t);
    else if (!x.gv_step_on(t, hit.i)) return;
    else if (lane === 'vel') edit(() => x.gv_set_step_vel(t, hit.i, Math.max(1, Math.round(hit.f * 127))), 0x4C560000 + t);
    else edit(() => x.gv_set_step_prob(t, hit.i, Math.round(hit.f * 100)), 0x4C500000 + t);
  };
  g.addEventListener('contextmenu', (e) => e.preventDefault());
  g.addEventListener('pointerdown', (e) => {
    rects = laneCells.map((c) => c.getBoundingClientRect());
    const clear = e.button === 2 || e.altKey;
    g.setPointerCapture(e.pointerId);
    paint(e, clear);
    const move = (ev) => paint(ev, clear);
    const up = () => { g.removeEventListener('pointermove', move); g.removeEventListener('pointerup', up); g.removeEventListener('pointercancel', up); };
    g.addEventListener('pointermove', move);
    g.addEventListener('pointerup', up);
    g.addEventListener('pointercancel', up);
  });
  $('lanesel').onchange = () => { prefs.lane = $('lanesel').value; savePrefs(); };
  $('lanesel').value = prefs.lane;
  const setCC = () => edit(() => core.x.gv_set_cc(core.x.gv_sel_track(), $('ccon').checked ? 1 : 0, Math.max(0, Math.min(127, parseInt($('ccnum').value, 10) || 0))));
  $('ccon').onchange = setCC;
  $('ccnum').onchange = setCC;
  $('ccclear').onclick = () => {
    const x = core.x, t = x.gv_sel_track();
    edit(() => { for (let i = 0; i < STEPS; i++) x.gv_set_cc_val(t, i, -1); });
    say(`CC LANE OF T${t + 1} CLEARED (UNDO BRINGS IT BACK)`);
  };
}
function drawLane() {
  const x = core.x, t = x.gv_sel_track(), lane = $('lanesel').value, len = x.gv_len(t), ph = x.gv_playhead(t);
  const cc = lane === 'cc';
  $('ccwrap').hidden = !cc;
  const ae = document.activeElement;
  if (cc) {
    if (ae !== $('ccnum') && $('ccnum').value !== String(x.gv_cc_num(t))) $('ccnum').value = String(x.gv_cc_num(t));
    $('ccon').checked = !!x.gv_cc_on(t);
  }
  setTxt(laneKey, cc ? `CC ${x.gv_cc_num(t)}${x.gv_cc_on(t) ? '' : ' (NOT SENDING)'}` : lane === 'vel' ? 'VELOCITY' : 'CHANCE %');
  setTxt($('lanehint'), cc ? 'DRAG TO DRAW, RIGHT-CLICK TAKES A VALUE OFF' : 'DRAG ACROSS THE NOTES');
  for (let i = 0; i < STEPS; i++) {
    const c = laneCells[i];
    let v = -1, max = 127;
    if (i < len) {
      if (cc) v = x.gv_cc_val(t, i);
      else if (x.gv_step_on(t, i)) { if (lane === 'vel') v = x.gv_step_vel(t, i); else { v = x.gv_step_prob(t, i); max = 100; } }
    }
    setCls(c, 'lc' + (i % 4 === 0 ? ' beat' : '') + (i >= len ? ' out' : '') + (cc ? ' cc' : '') + (i === ph ? ' ph' : ''));
    const h = v < 0 ? '0' : Math.max(4, (v / max) * 100).toFixed(0) + '%';
    if (c.firstChild.style.height !== h) c.firstChild.style.height = h;
    const tip = v < 0 ? (i < len ? (cc ? 'no value' : 'no note') : '') : String(v);
    if (c.title !== tip) c.title = tip;
  }
}

// ---------------------------------------------------------------- info box
const TOUCH = matchMedia('(pointer: coarse)').matches;
const INFO_DEFAULT = TOUCH ? 'Tap anything to see what it does here.' : 'Hover over anything to see what it does here.';
function wireInfo() {
  const box = $('info');
  box.textContent = INFO_DEFAULT;
  document.addEventListener('mouseover', (e) => {
    const el = e.target.closest('[data-help]');
    const text = el ? el.dataset.help : INFO_DEFAULT;
    if (box.dataset.cur === text) return;
    box.dataset.cur = text;
    const name = el && el.dataset.helpName;
    box.innerHTML = '';
    if (name) { const b = document.createElement('b'); b.textContent = name; box.appendChild(b); }
    box.appendChild(document.createTextNode(text));
  });
}

// ---------------------------------------------------------------- settings
// Five cards under the grid. Each setting is a fader with a number box, a
// menu, or a tick box, made from what the core says about it (kind, range,
// name), so new settings in genvolve_web.c only need a place here.
const CARDS = [
  { title: 'SONG', tab: 'song', items: ['BPM', 'SWING', 'SCALE', 'ROOT', 'KEYMODE', ['SNAP NOTES INTO KEY', () => core.x.gv_snap_now()],
    'HARM', 'HARM_BARS', 'REALIGN', ['REALIGN NOW', () => core.x.gv_realign_now()]] },
  { title: 'TRACK', tab: 'track', track: true, items: ['ROLE', 'RSTYLE', ['RESET TO INSTRUMENT', reroll], 'TYPE', 'CHANNEL', 'LENGTH', 'RATE', 'VOICES', 'FOLLOW', 'CHORD', 'SWELL', 'SWELL_DEPTH', 'REST',
    '-FEEL', 'SHUFFLE', 'OFFGRID', '-PATTERN SLOTS', 'SLOTS', 'CHAIN', 'CHAIN_BARS', 'MORPH'] },
  { title: 'GENERATE', tab: 'track', track: true, items: ['GEN', 'P0', 'P1', 'P2', 'P3', 'BASE', 'SPAN', 'BUSY', 'ELANE', 'EHITS', 'EROT',
    ['ROLL NEW PATTERN', () => core.x.gv_roll(core.x.gv_sel_track())]] },
  { title: 'TRANSFORM', tab: 'vary', track: true, items: ['XFORM', 'XAMT', ['APPLY', () => core.x.gv_transform()]] },
  { title: 'EVOLVE', tab: 'track', track: true, items: ['EVERY', 'AMOUNT', 'EVO0', 'EVO1', 'EVO2', 'EVO3', 'EVO4', 'EVO5', 'EVO6', 'EVO7', 'MINHITS', 'MAXHITS',
    '-ANCHOR', ['SET ANCHOR', () => core.x.gv_anchor(1)], ['CLEAR', () => core.x.gv_anchor(0)], 'PULL'] },
  { title: 'STEP', tab: 'edit', step: true, items: ['ON', 'NOTE', 'VEL', 'GATE', 'HOLD', 'NUDGE', 'PROB', 'LOCK', 'SCHORD', 'RATCHET', 'COND',
    'DLANE', 'DVEL', 'DPROB', 'DRAT', 'DCOND'] },
  { title: 'MOD', tab: 'mod', items: ['MOD_ON', 'MODMETER', '-LFO', 'LFO', 'LWAVE', 'LSYNC', 'LRATE', 'LPHASE', 'LHOLD', 'LSTOPHOLD',
    '-DESTINATION', 'DEST', 'DON', 'DLFO', 'DTO', 'DCC', 'DLO', 'DHI', 'DINV',
    ['SEND ONCE', () => { const n = core.x.gv_mod_send_once(); say(n ? 'SENT: NOW CLICK THE CONTROL IN ABLETON\'S MIDI MAP MODE' : 'NOTHING SENT'); }]] },
];
const controls = [];   // { id, el, kind, ... }
let slotEls = [];

function makeControl(id) {
  const p = core.param(id);
  const el = document.createElement('div');
  const c = { id, el, kind: p.kind, sig: '' };
  const name = Object.keys(P).find((k) => P[k] === id);
  el.dataset.help = HELP[name] || p.label;
  if (p.kind === KIND.TOGGLE) {
    el.className = 'ctl tog';
    el.innerHTML = '<input type="checkbox"><label class="lab"></label>';
    c.box = el.children[0];
    c.labEl = el.children[1];
    c.box.onchange = () => edit(() => core.set(id, c.box.checked ? 1 : 0));
  } else if (p.kind === KIND.CHOICE) {
    el.className = 'ctl';
    el.innerHTML = '<div class="lab"><span></span></div><select></select>';
    c.labEl = el.querySelector('.lab span');
    c.sel = el.children[1];
    c.sel.onchange = () => edit(() => core.set(id, Number(c.sel.value)));
  } else {
    el.className = 'ctl';
    el.innerHTML = '<div class="lab"><span></span><span class="tx"></span></div><div class="line"><input type="range" step="1"><input type="number" step="1"></div>';
    c.labEl = el.querySelector('.lab span');
    c.tx = el.querySelector('.tx');
    c.range = el.querySelector('input[type=range]');
    c.num = el.querySelector('input[type=number]');
    c.range.oninput = () => edit(() => core.set(id, Number(c.range.value)), 2000 + id);
    c.num.onchange = () => { if (c.num.value !== '') edit(() => core.set(id, Number(c.num.value))); };
    c.num.onkeydown = (e) => { if (e.key === 'Enter') c.num.blur(); };
  }
  controls.push(c);
  return el;
}

function buildInspector() {
  const host = $('inspector');
  host.innerHTML = '';
  for (const card of CARDS) {
    const d = document.createElement('div');
    d.className = 'card';
    d.dataset.tab = card.tab;
    d.innerHTML = `<h2>${card.title} <span class="trk"></span></h2>`;
    card.head = d.querySelector('.trk');
    let btns = null;
    for (const it of card.items) {
      if (Array.isArray(it)) {
        if (!btns) { btns = document.createElement('div'); btns.className = 'btnrow'; d.appendChild(btns); }
        const b = document.createElement('button');
        b.className = 'go';
        b.textContent = it[0];
        b.dataset.help = BUTTON_HELP[it[0]] || it[0];
        b.onclick = () => edit(it[1]);
        btns.appendChild(b);
        continue;
      }
      btns = null;
      if (it.startsWith('-')) { const h = document.createElement('div'); h.className = 'sub'; h.textContent = it.slice(1); d.appendChild(h); }
      else if (it === 'SLOTS') d.appendChild(buildSlots());
      else if (it === 'MODMETER') d.appendChild(buildModMeter());
      else d.appendChild(makeControl(P[it]));
    }
    host.appendChild(d);
  }
}

// MOD card: the four LFOs moving, and every destination that is on with the
// value it sends now (click one to edit it).
let modEls = null;
function buildModMeter() {
  const g = document.createElement('div');
  g.className = 'modmeter';
  g.dataset.help = 'The four LFOs as they move, and below them every destination that is sending: its CC, where it goes and its value now. Click a destination to edit it.';
  g.innerHTML = [0, 1, 2, 3].map((l) => `<div class="mlfo"><span>LFO ${l + 1}</span><i><b></b></i></div>`).join('') + '<div class="mdests"></div>';
  modEls = { lfos: [...g.querySelectorAll('.mlfo b')], dests: g.querySelector('.mdests'), sig: '' };
  modEls.dests.addEventListener('click', (e) => {
    const r = e.target.closest('[data-d]');
    if (r) core.set(P.DEST, Number(r.dataset.d));
  });
  return g;
}
function drawModMeter() {
  if (!modEls) return;
  const x = core.x;
  modEls.lfos.forEach((b, l) => { b.style.width = (x.gv_mod_lfo_out(l) / 10).toFixed(1) + '%'; });
  const on = [];
  for (let d = 0; d < 16; d++) if (x.gv_mod_dest_on(d)) on.push(d);
  const sig = on.join(',') + '|' + on.map((d) => x.gv_mod_dest_cc(d) + core.str(x.gv_mod_dest_to(d)) + x.gv_mod_dest_lfo(d)).join(',');
  if (sig !== modEls.sig) {
    modEls.sig = sig;
    modEls.dests.innerHTML = on.length ? on.map((d) => `<div class="mdest" data-d="${d}"><span>${d + 1}: L${x.gv_mod_dest_lfo(d) + 1} ${core.str(x.gv_mod_dest_to(d))} CC ${x.gv_mod_dest_cc(d)}</span><i><b></b></i><em></em></div>`).join('')
      : '<div class="mnone">NO DESTINATION IS SENDING YET: PICK ONE BELOW AND TICK SENDING</div>';
  }
  modEls.dests.querySelectorAll('.mdest').forEach((r) => {
    const v = x.gv_mod_value(Number(r.dataset.d));
    r.querySelector('b').style.width = (v / 1.27).toFixed(1) + '%';
    setTxt(r.querySelector('em'), String(v));
  });
  modEls.dests.classList.toggle('off', !x.gv_mod_on());
}

function buildSlots() {
  const g = document.createElement('div');
  g.className = 'slots';
  slotEls = [];
  for (let k = 0; k < 8; k++) {
    const s = document.createElement('div');
    s.className = 'slot';
    s.innerHTML = `<div class="nm"></div><button data-help="Load this slot's pattern into the track (UNDO takes it back).">LOAD</button><button data-help="Save the track's pattern into this slot. A slot in use needs a second click.">SAVE</button>`;
    s.children[1].onclick = () => edit(() => core.x.gv_slot_load(k));
    s.children[2].onclick = () => {
      if (core.x.gv_slot_used(k) && !confirmTwice('slot' + k, `SLOT ${k + 1} IS IN USE: CLICK SAVE AGAIN TO REPLACE IT`)) return;
      edit(() => core.x.gv_slot_save(k));
    };
    g.appendChild(s);
    slotEls.push(s);
  }
  return g;
}

function drawInspector() {
  const x = core.x, t = x.gv_sel_track(), i = x.gv_sel_step(), drums = x.gv_type(t) === 1;
  for (const card of CARDS) {
    if (card.track) setTxt(card.head, `T${t + 1}`);
    if (card.title === 'MOD') setTxt(card.head, x.gv_mod_on() ? `${x.gv_mod_sent()} CC SENT` : 'OFF');
    if (card.step) setTxt(card.head, drums ? `T${t + 1} STEP ${i + 1} ${core.laneName(x.gv_sel_lane())}` : `T${t + 1} STEP ${i + 1}`);
  }
  drawModMeter();
  const focused = document.activeElement;
  for (const c of controls) {
    const p = core.param(c.id);
    c.el.hidden = !p.shown;
    if (!p.shown) continue;
    setTxt(c.labEl, p.label);
    if (c.el.dataset.helpName !== p.label) c.el.dataset.helpName = p.label;
    const locked = c.id === P.BPM && clock.mode === 'ableton';
    if (c.kind === KIND.TOGGLE) {
      c.box.checked = !!p.value;
    } else if (c.kind === KIND.CHOICE) {
      let names = '';
      for (let v = p.min; v <= p.max; v++) names += core.text(c.id, v) + '|';
      if (names !== c.sig) {
        c.sig = names;
        c.sel.innerHTML = '';
        for (let v = p.min; v <= p.max; v++) c.sel.add(new Option(core.text(c.id, v), String(v)));
      }
      if (c.sel.value !== String(p.value) && focused !== c.sel) c.sel.value = String(p.value);
    } else {
      if (c.range.min !== String(p.min)) c.range.min = String(p.min);
      if (c.range.max !== String(p.max)) c.range.max = String(p.max);
      c.num.min = String(p.min);
      c.num.max = String(p.max);
      if (focused !== c.range && c.range.value !== String(p.value)) c.range.value = String(p.value);
      if (focused !== c.num && c.num.value !== String(p.value)) c.num.value = String(p.value);
      setTxt(c.tx, locked ? 'FROM ABLETON' : core.text(c.id, p.value));
      c.range.disabled = c.num.disabled = locked;
    }
  }
  const cur = x.gv_slot_current();
  slotEls.forEach((s, k) => {
    const used = x.gv_slot_used(k);
    setCls(s, 'slot' + (used ? ' used' : '') + (used && k === cur ? ' cur' : ''));
    setTxt(s.children[0], used ? `${k + 1} ${core.str(x.gv_slot_name(k))}` : `${k + 1} EMPTY`);
    s.children[1].disabled = !used;
  });
}

// ---------------------------------------------------------------- header
function drawHeader(now) {
  const playing = core.playing();
  const p = $('play');
  setTxt(p, playing ? '■ STOP' : '▶ PLAY');
  p.classList.toggle('on', playing);
  p.disabled = clock.mode === 'ableton';
  setTxt($('pos'), playing ? `BAR ${core.bar()}` : 'STOPPED');
  setTxt($('loop'), loopText());
  if (!$('export').hidden) drawExport();
  const bpm = clock.mode === 'ableton' && clock.extBpm ? clock.extBpm.toFixed(1) : String(core.bpm());
  setTxt($('tempo'), bpm + ' BPM');
  $('sendclockwrap').hidden = clock.mode === 'ableton';
  $('inwrap').style.opacity = clock.mode === 'ableton' ? '' : '0.5';
  const st = clock.describe(now);
  setTxt($('clockstatus'), st);
  $('clockstatus').classList.toggle('warn', /LOST|WAITING FOR CLOCK/.test(st));
  $('undo').disabled = !core.x.gv_undo_count();
  $('redo').disabled = !core.x.gv_redo_count();
  if ($('style').value !== String(core.x.gv_style())) $('style').value = String(core.x.gv_style());
  const dm = core.x.gv_drum_map();
  if ($('drummap').value !== String(dm)) $('drummap').value = String(dm);
  if (now > msgUntil) setTxt($('msg'), '');
}

// ---------------------------------------------------------------- saving
let dirty = false, lastSaved = '';
function autosave() {
  const text = core.save();
  if (text !== lastSaved) { localStorage.setItem(SAVE_KEY, text); lastSaved = text; }
  dirty = false;
}

function download() {
  const blob = new Blob([core.save()], { type: 'text/plain' });
  const a = document.createElement('a');
  a.href = URL.createObjectURL(blob);
  a.download = 'genvolve.pat';
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  say('SAVED genvolve.pat: RENAME IT seq4h.pat FOR THE HANDHELD');
}

// ---------------------------------------------------------------- HISTORY
function buildHistory() {
  const x = core.x, h = $('history');
  h.innerHTML = '';
  const nr = x.gv_redo_count(), nu = x.gv_undo_count();
  const item = (cls, text, help, fn) => {
    const b = document.createElement('button');
    b.className = cls; b.textContent = text; b.dataset.help = help;
    b.onclick = (e) => { e.stopPropagation(); fn(); buildHistory(); };
    h.appendChild(b);
  };
  for (let k = nr - 1; k >= 0; k--) item('redo', `${k + 1}. ${core.str(x.gv_redo_label(k)) || 'CHANGE'} (UNDONE)`, 'Click to do it again (and everything undone before it).', () => edit(() => { for (let i = 0; i <= k; i++) x.gv_redo(); }));
  const now = document.createElement('div');
  now.className = 'now'; now.textContent = 'NOW';
  h.appendChild(now);
  for (let k = 0; k < nu; k++) item('undo', `${k + 1}. ${core.str(x.gv_undo_label(k)) || 'CHANGE'}`, 'Click to go back to just before this change (UNDO this many times). REDO brings them back.', () => edit(() => { for (let i = 0; i <= k; i++) x.gv_undo(); }));
  if (!nu && !nr) { const d = document.createElement('div'); d.className = 'none'; d.textContent = 'NO CHANGES YET'; h.appendChild(d); }
}

// ---------------------------------------------------------------- LIBRARY
const libMoods = new Set(), libWant = new Set();
function chip(text, on, fn, help) {
  const b = document.createElement('button');
  b.className = 'chip' + (on ? ' on' : '');
  b.textContent = text;
  if (help) b.dataset.help = help;
  b.onclick = fn;
  return b;
}
function buildLibrary() {
  const list = readLibrary();
  const m = $('lmoods');
  m.innerHTML = '';
  for (const t of MOODS) m.appendChild(chip(t, libMoods.has(t), () => { libMoods.has(t) ? libMoods.delete(t) : libMoods.add(t); buildLibrary(); }));
  const tags = new Set();
  for (const e of list) { if (e.style) tags.add(e.style); e.tags.forEach((t) => tags.add(t)); }
  for (const t of [...libWant]) if (!tags.has(t)) libWant.delete(t);
  const f = $('lfilter');
  f.innerHTML = '';
  f.appendChild(chip('ALL', !libWant.size, () => { libWant.clear(); buildLibrary(); }));
  for (const t of [...tags].sort()) f.appendChild(chip(t, libWant.has(t), () => { libWant.has(t) ? libWant.delete(t) : libWant.add(t); buildLibrary(); }));
  const shown = list.filter((e) => matches(e, [...libWant])).reverse();
  setTxt($('lcount'), `${shown.length} OF ${list.length} SET${list.length === 1 ? '' : 'S'}`);
  const g = $('lgrid');
  g.innerHTML = '';
  if (!list.length) { const p = document.createElement('p'); p.className = 'lanehint'; p.textContent = 'NOTHING HERE YET: NAME THE SET, PICK SOME MOODS, SAVE TO LIBRARY.'; g.appendChild(p); }
  for (const e of shown) {
    const c = document.createElement('div');
    c.className = 'libcard';
    const cv = document.createElement('canvas');
    cv.width = 256; cv.height = 64;
    cv.dataset.help = 'Click the picture to open this set (UNDO goes back).';
    drawThumb(cv, e.grid);
    const name = document.createElement('b'); name.textContent = e.name;
    const meta = document.createElement('span'); meta.className = 'lmeta'; meta.textContent = `${e.style} . ${e.bpm} BPM . ${e.when}`;
    const tg = document.createElement('span'); tg.className = 'lmeta'; tg.textContent = e.tags.join(' ');
    const btns = document.createElement('span'); btns.className = 'lbtns';
    const open = document.createElement('button'); open.textContent = 'OPEN'; open.className = 'go'; open.dataset.help = 'Open this set (UNDO goes back to the one playing now).';
    const del = document.createElement('button'); del.textContent = 'DELETE'; del.dataset.help = 'Take it out of the library (click twice).';
    const go = async () => {
      let text;
      try { text = await entryText(e); } catch (err) { say('THAT SET COULD NOT BE READ'); return; }
      let okLoad = false;
      edit(() => { okLoad = core.loadKeep(text); });
      if (okLoad) { clock.applySync(); say(`OPENED ${e.name} (UNDO GOES BACK)`); } else say('THAT SET COULD NOT BE READ');
    };
    open.onclick = go; cv.onclick = go;
    del.onclick = () => {
      if (!confirmTwice('libdel' + e.id, `CLICK DELETE AGAIN TO TAKE ${e.name} OUT OF THE LIBRARY`)) return;
      writeLibrary(readLibrary().filter((x) => x.id !== e.id));
      say(`${e.name} DELETED`);
      buildLibrary();
    };
    btns.append(open, del);
    c.append(cv, name, meta, tg, btns);
    g.appendChild(c);
  }
}
async function saveToLibrary() {
  const name = ($('lname').value.trim() || `SET ${readLibrary().length + 1}`).toUpperCase().slice(0, 32);
  const e = await entryFor(core, name, [...libMoods]);
  const list = readLibrary();
  list.push(e);
  try { writeLibrary(list); } catch (err) { say('THE LIBRARY IS FULL: DELETE SOME SETS FIRST'); return; }
  say(`${name} SAVED IN THE LIBRARY`);
  $('lname').value = '';
  libMoods.clear();
  buildLibrary();
}

// ---------------------------------------------------------------- PER TRACK outputs
function buildPorts() {
  const box = $('portlist');
  box.innerHTML = '';
  const names = midi ? [...midi.outputs.values()].map((p) => p.name) : [];
  for (let t = 0; t < TRACKS; t++) {
    const l = document.createElement('label');
    l.className = 'xtrk';
    l.dataset.help = `Where T${t + 1} goes. MIDI OUT: the port at the top (now ${out ? out.name : 'none'}).`;
    const sel = document.createElement('select');
    sel.add(new Option('MIDI OUT', ''));
    for (const n of names) sel.add(new Option(n, n));
    if (prefs.trackOut[t] && !names.includes(prefs.trackOut[t])) sel.add(new Option(prefs.trackOut[t] + ' (NOT CONNECTED)', prefs.trackOut[t]));
    sel.value = prefs.trackOut[t];
    sel.onchange = () => {
      prefs.trackOut[t] = sel.value; savePrefs();
      core.panic(); clock.flush(performance.now());   // notes on the old port end there
      pickTrackOuts();
      say(`T${t + 1} GOES TO ${sel.value || 'MIDI OUT'}`);
    };
    l.append(`T${t + 1} `, sel);
    box.appendChild(l);
  }
}

// ---------------------------------------------------------------- share
const shareBase = () => location.origin + location.pathname;
async function openShare() {
  const link = await setLink(core.save(), shareBase());
  $('sharelink').value = link;
  setTxt($('sharesize'), `LINK: ${link.length} CHARACTERS`);
  $('share').hidden = false;
}
// A #set= link: load the set (while the page is open: as one UNDO step).
async function openSharedHash(live) {
  if (!location.hash.startsWith(SET_PREFIX)) return null;
  const code = location.hash.slice(SET_PREFIX.length);
  history.replaceState(null, '', location.pathname + location.search);   // a reload does not load it again
  let text;
  try { text = await decodeSet(code); } catch (e) { say('THAT LINK IS NOT A WHOLE GENVOLVE SET (CUT SHORT?)'); return null; }
  if (!live) return text;
  let okLoad = false;
  edit(() => { okLoad = core.loadKeep(text); });
  if (okLoad) { clock.applySync(); say('OPENED THE SHARED SET (UNDO GOES BACK TO YOURS)'); }
  else say('THAT LINK IS NOT A WHOLE GENVOLVE SET');
  return text;
}

// ---------------------------------------------------------------- MIDI export
let spare = null;
function loopText() {
  const n = core.x.gv_cycle_bars(), varies = core.x.gv_cycle_varies();
  return (n ? `LOOP ${n} BAR${n > 1 ? 'S' : ''}` : 'LOOP 999+ BARS') + (varies ? ' ~' : '');
}
function openExport() {
  const n = core.x.gv_cycle_bars();
  $('xbars').value = String(n && n <= 64 ? n : 8);
  if ($('xwhat').value === 'song' && !core.x.gv_arr_n()) $('xwhat').value = 'pattern';
  exportWhat();
  buildExportTracks();
  drawExport();
  $('export').hidden = false;
}
function drawExport() {
  const n = core.x.gv_cycle_bars(), varies = core.x.gv_cycle_varies();
  let t = n ? `The whole pattern repeats every ${n} bar${n > 1 ? 's' : ''} from Ableton's bar 1, so a clip of ${n} bar${n > 1 ? 's' : ''} (or a multiple) loops seamlessly.`
    : 'The tracks take more than 999 bars to line up again, because their lengths and rates differ. LOOP EVERY BARS makes them start again together every BARS bars.';
  if (varies) t += ' Evolution, chance, rests or shuffle are on, so each pass differs: the file is one take of it.';
  const what = $('xwhat').value;
  if (what === 'song') t = `The whole song: ${core.x.gv_arr_n()} section${core.x.gv_arr_n() === 1 ? '' : 's'}, ${core.x.gv_arr_total()} bars from section 1, as one clip per track. Drop them at bar 1 in Ableton's Arrangement view.`;
  else if (what === 'scenes') { const k = storedScenes(core).length; t = `${k} stored scene${k === 1 ? '' : 's'}, BARS bars each, a clip per track per scene. Put scene 1's files in Ableton's first row of clip slots, scene 2's in the next, and fire the rows as scenes.`; }
  setTxt($('xinfo'), t);
}
function safeName(s) { return s.replace(/[^A-Za-z0-9 _+-]+/g, '-').replace(/\s+/g, ' ').trim(); }
function trackUsed(t) {
  const x = core.x;
  if (x.gv_mute(t)) return false;
  for (let i = 0; i < x.gv_len(t); i++) if (x.gv_step_on(t, i)) return true;
  return false;
}
function buildExportTracks() {
  const box = $('xtracks'), styles = core.styles();
  box.innerHTML = '';
  for (let t = 0; t < TRACKS; t++) {
    const l = document.createElement('label');
    l.className = 'xtrk';
    l.dataset.help = `Export ${trackName(core, styles, t)} (MIDI channel ${core.x.gv_channel(t) + 1}${core.x.gv_mute(t) ? ', muted' : ''}${trackUsed(t) ? '' : ', no notes'}).`;
    l.innerHTML = '<input type="checkbox"> <span></span>';
    l.children[0].checked = trackUsed(t);
    l.children[0].dataset.t = String(t);
    l.children[1].textContent = trackName(core, styles, t);
    box.appendChild(l);
  }
}
function tickedTracks() { return [...$('xtracks').querySelectorAll('input')].filter((c) => c.checked).map((c) => +c.dataset.t); }
function saveBlob(name, data, type) {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([data], { type }));
  a.download = name;
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 2000);
}
function exportWhat() {
  const what = $('xwhat').value, song = what === 'song';
  $('xbars').disabled = song;
  if (song) $('xbars').value = String(Math.max(1, songBars(core)));
  return what;
}
function exportMidi() {
  const what = exportWhat();
  let bars = Math.max(1, Math.min(256, parseInt($('xbars').value, 10) || 1));
  const want = tickedTracks();
  if (!want.length) { say('TICK AT LEAST ONE TRACK TO EXPORT'); return; }
  const styles = core.styles(), bpm = core.bpm();
  const style = styles[core.x.gv_style()] || 'GENVOLVE';
  const mode = $('xmode').value;
  // takes: [{ prefix, byTrack, end }], one per file set
  let takes, label;
  if (what === 'song') {
    if (!core.x.gv_arr_n()) { say('NO ARRANGEMENT YET: ADD SECTIONS ON THE ARRANGE TAB'); return; }
    const r = renderSong(core, spare, want);
    bars = r.bars;
    takes = [{ prefix: '', byTrack: r.byTrack, end: r.end }];
    label = `Genvolve ${style} song ${bars} bars`;
  } else if (what === 'scenes') {
    const ks = storedScenes(core);
    if (!ks.length) { say('NO SCENES STORED YET: STORE SOME ON THE LIVE TAB'); return; }
    takes = ks.map((k) => ({ prefix: `S${k + 1} `, ...renderScene(core, spare, k, bars, want) }));
    label = `Genvolve ${style} ${ks.length} scenes ${bars} bars`;
  } else {
    const r = renderTracks(core, spare, bars, want);
    takes = [{ prefix: '', byTrack: r.byTrack, end: r.end }];
    label = `Genvolve ${style} ${bars} bars`;
  }
  const empty = new Set(), files = [];
  for (const tk of takes) {
    const tracks = want.map((t) => ({ t, name: tk.prefix + trackName(core, styles, t), events: tk.byTrack.get(t) || [] }));
    tracks.filter((tr) => !tr.events.length).forEach((tr) => empty.add(`T${tr.t + 1}`));
    if (mode === 'one') files.push({ name: `${tk.prefix}${label}.mid`, data: writeMidi(tracks, bpm, tk.end, `${tk.prefix}Genvolve ${style}`) });
    else tracks.forEach((tr) => files.push({ name: `${safeName(tr.name)} ${bars} bars.mid`, data: writeMidi([tr], bpm, tk.end, tr.name) }));
  }
  if (mode === 'zip' || (mode === 'one' && files.length > 1)) saveBlob(`${label}.zip`, writeZip(files), 'application/zip');
  else files.forEach((f, k) => setTimeout(() => saveBlob(f.name, f.data, 'audio/midi'), k * 250));
  const n = files.length, kind = mode === 'zip' || (mode === 'one' && n > 1) ? `A .ZIP OF ${n} FILE${n > 1 ? 'S' : ''}` : `${n} MIDI FILE${n > 1 ? 'S' : ''}`;
  const head = what === 'song' ? `THE SONG (${bars} BARS)` : what === 'scenes' ? `${takes.length} SCENES x ${bars} BARS` : `${bars} BARS`;
  say(`EXPORTED ${head}: ${kind} IN DOWNLOADS${empty.size ? ` (NO NOTES IN ${[...empty].join(' ')})` : ''}`);
}
function exportSong() {
  openExport();
  $('xwhat').value = 'song';
  exportWhat();
}

// ---------------------------------------------------------------- controls
function wire() {
  const styles = core.styles();
  styles.forEach((n, k) => $('style').add(new Option(n, String(k))));
  for (let k = 0; k < 3; k++) $('drummap').add(new Option(core.str(core.x.gv_drum_map_name(k)), String(k)));
  $('drummap').add(new Option('CHANGED', '-1'));
  $('drummap').onchange = (e) => { if (e.target.value !== '-1') edit(() => core.x.gv_set_drum_map(Number(e.target.value))); };
  $('style').onchange = (e) => { core.x.gv_set_style(Number(e.target.value)); dirty = true; say('NOW PRESS NEW SET'); };
  $('newstyle').onclick = () => {
    const w = $('seed').value.trim();
    if (!confirmTwice('newstyle', w ? `CLICK AGAIN FOR A NEW SET FROM SEED ${w.toUpperCase()} (UNDO BRINGS THE OLD ONE BACK)` : 'CLICK AGAIN TO REPLACE THE TRACKS (UNDO BRINGS THEM BACK)')) return;
    if (w) seedGo(); else edit(() => core.x.gv_new_from_style());
  };
  const fillSeeds = () => { $('seeds').innerHTML = ''; for (const w of prefs.seeds) $('seeds').appendChild(new Option(w)); };
  fillSeeds();
  const seedGo = () => {
    const w = $('seed').value.trim().toUpperCase();
    if (!w) { say('TYPE A SEED FIRST: ANY WORD OR NUMBER'); return; }
    edit(() => core.x.gv_new_from_seed(seedOf(w)));
    clock.applySync();
    prefs.seeds = [w, ...prefs.seeds.filter((x) => x !== w)].slice(0, 12);
    savePrefs();
    fillSeeds();
    say(`NEW ${core.styles()[core.x.gv_style()] || ""} SET FROM SEED ${w}: THE SAME SEED AND STYLE ALWAYS GIVE IT AGAIN`);
  };
  $('seed').onkeydown = (e) => { if (e.key === 'Enter') seedGo(); };
  $('undo').onclick = () => edit(() => core.x.gv_undo());
  $('redo').onclick = () => edit(() => core.x.gv_redo());
  $('panic').onclick = () => { core.panic(); clock.flush(performance.now()); say('ALL NOTES OFF'); };
  $('play').onclick = () => clock.togglePlay(performance.now());
  $('clockmode').value = prefs.mode;
  $('clockmode').onchange = (e) => { prefs.mode = e.target.value; savePrefs(); clock.setMode(prefs.mode); };
  $('sendclock').checked = prefs.sendClock;
  $('sendclock').onchange = (e) => { prefs.sendClock = e.target.checked; savePrefs(); clock.setSendClock(prefs.sendClock); };
  $('out').onchange = (e) => { const p = midi && midi.outputs.get(e.target.value); prefs.out = p ? p.name : ''; savePrefs(); useOut(p || null); };
  $('in').onchange = (e) => { const p = midi && midi.inputs.get(e.target.value); prefs.in = p ? p.name : ''; savePrefs(); useIn(p || null); };
  $('keysin').onchange = (e) => { const p = midi && midi.inputs.get(e.target.value); prefs.keysIn = p ? p.name : ''; savePrefs(); useIn(inp, p || null); $('keysmode').hidden = !p; };
  $('keysmode').value = prefs.keysMode;
  $('keysmode').onchange = (e) => { prefs.keysMode = e.target.value; savePrefs(); keysOff(); };
  $('savefile').onclick = download;
  $('openfile').onclick = () => $('fileinput').click();
  $('fileinput').onchange = async (e) => {
    const f = e.target.files[0];
    if (!f) return;
    const text = await f.text();
    if (core.load(text)) { clock.applySync(); dirty = true; say(`OPENED ${f.name.toUpperCase()}`); }
    else say(`${f.name.toUpperCase()} IS NOT A GENVOLVE PATTERN FILE`);
    e.target.value = '';
  };
  $('helpbtn').onclick = () => { $('help').hidden = !$('help').hidden; };
  $('helpclose').onclick = () => { $('help').hidden = true; };
  $('histbtn').onclick = (e) => {
    e.stopPropagation();
    const h = $('history');
    if (!h.hidden) { h.hidden = true; return; }
    buildHistory();
    const b = $('histbtn').getBoundingClientRect(), nav = $('histbtn').parentElement.getBoundingClientRect();
    h.style.left = Math.max(0, Math.min(b.left - nav.left, nav.width - 260)) + 'px';
    h.hidden = false;
  };
  document.addEventListener('click', (e) => { if (!$('history').hidden && !$('history').contains(e.target)) $('history').hidden = true; });
  $('libbtn').onclick = () => { if ($('library').hidden) { buildLibrary(); $('library').hidden = false; } else $('library').hidden = true; };
  $('lclose').onclick = () => { $('library').hidden = true; };
  $('lsave').onclick = () => guard('library', () => { saveToLibrary(); });
  $('lname').onkeydown = (e) => { if (e.key === 'Enter') saveToLibrary(); };
  $('portsbtn').onclick = () => { if ($('ports').hidden) { buildPorts(); $('ports').hidden = false; } else $('ports').hidden = true; };
  $('pclose').onclick = () => { $('ports').hidden = true; };
  $('pallmain').onclick = () => { prefs.trackOut = prefs.trackOut.map(() => ''); savePrefs(); core.panic(); clock.flush(performance.now()); pickTrackOuts(); buildPorts(); say('EVERY TRACK GOES TO MIDI OUT'); };
  $('sharebtn').onclick = () => { if ($('share').hidden) openShare(); else $('share').hidden = true; };
  $('sclose').onclick = () => { $('share').hidden = true; };
  $('sharecopy').onclick = async () => {
    try { await navigator.clipboard.writeText($('sharelink').value); say('LINK COPIED'); }
    catch (e) { $('sharelink').select(); say('PRESS CMD+C TO COPY THE LINK'); }
  };
  $('sharepat').onclick = download;
  addEventListener('hashchange', () => guard('shared set', () => openSharedHash(true)));
  $('exportbtn').onclick = () => { if ($('export').hidden) openExport(); else $('export').hidden = true; };
  $('xclose').onclick = () => { $('export').hidden = true; };
  $('xgo').onclick = exportMidi;
  $('xwhat').onchange = exportWhat;
  $('xall').onclick = () => $('xtracks').querySelectorAll('input').forEach((c) => { c.checked = true; });
  $('xnone').onclick = () => $('xtracks').querySelectorAll('input').forEach((c) => { c.checked = false; });
  $('xused').onclick = () => $('xtracks').querySelectorAll('input').forEach((c) => { c.checked = trackUsed(+c.dataset.t); });
  $('xcycle').onclick = () => { const n = core.x.gv_cycle_bars(); if (n) $('xbars').value = String(Math.min(256, n)); };
  $('loop').onclick = openExport;
  $('xrealign').onclick = () => {
    const want = Math.max(1, parseInt($('xbars').value, 10) || 1), opts = [1, 2, 4, 8, 16, 32, 64];
    const k = opts.reduce((b, v, i) => (Math.abs(v - want) < Math.abs(opts[b] - want) ? i : b), 0);
    edit(() => core.set(P.REALIGN, k + 1));
    $('xbars').value = String(core.x.gv_cycle_bars() || opts[k]);
    say(`EVERY TRACK NOW STARTS AGAIN EVERY ${opts[k]} BAR${k ? 'S' : ''} (REALIGN)`);
  };

  document.addEventListener('keydown', (e) => {
    if (e.target.tagName === 'SELECT' || e.target.tagName === 'INPUT') return;
    const x = core.x, t = x.gv_sel_track(), i = x.gv_sel_step();
    const mod = e.metaKey || e.ctrlKey;
    if (mod && e.key.toLowerCase() === 'z') { e.preventDefault(); edit(() => (e.shiftKey ? x.gv_redo() : x.gv_undo())); }
    else if (mod) return;
    else if (e.key === ' ') { e.preventDefault(); if (!clock.togglePlay(performance.now())) say('ABLETON IS THE CLOCK: PRESS PLAY IN ABLETON'); }
    else if (e.key === 'ArrowRight') { e.preventDefault(); x.gv_select(t, (i + 1) % x.gv_len(t), x.gv_sel_lane()); }
    else if (e.key === 'ArrowLeft') { e.preventDefault(); x.gv_select(t, (i + x.gv_len(t) - 1) % x.gv_len(t), x.gv_sel_lane()); }
    else if (e.key === 'ArrowDown') { e.preventDefault(); x.gv_select((t + 1) % TRACKS, Math.min(i, x.gv_len((t + 1) % TRACKS) - 1), x.gv_sel_lane()); }
    else if (e.key === 'ArrowUp') { e.preventDefault(); x.gv_select((t + TRACKS - 1) % TRACKS, Math.min(i, x.gv_len((t + TRACKS - 1) % TRACKS) - 1), x.gv_sel_lane()); }
    else if (e.key === 'Enter') { e.preventDefault(); stepClick(t, i, false); }
    else if (e.key === 'r' || e.key === 'R') edit(() => x.gv_roll(t));
    else if (e.key >= '1' && e.key <= '8') x.gv_select(Number(e.key) - 1, Math.min(i, x.gv_len(Number(e.key) - 1) - 1), x.gv_sel_lane());
    else if (TAB_KEYS[e.key.toLowerCase()]) setView(TAB_KEYS[e.key.toLowerCase()]);
    else if (e.key === 'Escape') $('help').hidden = true;
  });
}

// E T V P A S M pick a tab (N and L still work for EDIT and PERFORM).
const TAB_KEYS = { e: 'edit', n: 'edit', t: 'track', v: 'vary', p: 'live', l: 'live', a: 'arrange', s: 'song', m: 'mod' };
const armed = {};
function confirmTwice(id, text) {
  const now = performance.now();
  if (armed[id] && now - armed[id] < 4000) { armed[id] = 0; return true; }
  armed[id] = now;
  say(text);
  return false;
}

// ---------------------------------------------------------------- start
async function main() {
  core = await loadCore('genvolve.wasm');
  spare = await spareCore();
  // Safe start: if the last visit died within 10 s of opening, maybe its
  // saved pattern is to blame, so start fresh this time and keep the old one
  // as genvolve.pat.unsafe. ?safe in the address does the same on purpose.
  const died = localStorage.getItem(BOOT_KEY), safe = /[?&]safe\b/.test(location.search);
  let saved = localStorage.getItem(SAVE_KEY);
  if ((died || safe) && saved) {
    localStorage.setItem(SAVE_KEY + '.unsafe', saved);
    saved = null;
  }
  localStorage.setItem(BOOT_KEY, String(Date.now()));
  setTimeout(() => localStorage.removeItem(BOOT_KEY), 10000);
  if (/[?&]restore\b/.test(location.search) && localStorage.getItem(SAVE_KEY + '.unsafe')) saved = localStorage.getItem(SAVE_KEY + '.unsafe');
  // a shared link: its set, with the visitor's own kept for ?restore
  let shared = await openSharedHash(false);
  if (shared && core.load(shared)) {
    if (saved) localStorage.setItem(SAVE_KEY + '.unsafe', saved);
    dirty = true;
  } else {
    if (shared) { shared = null; say('THAT LINK IS NOT A WHOLE GENVOLVE SET'); }
    if (saved && core.load(saved)) lastSaved = saved;
  }
  clock = new Clock(core, send);
  clock.sendClock = prefs.sendClock;
  clock.mode = prefs.mode;
  clock.applySync();
  wireMenus();
  buildGrid();
  buildLive();
  buildArrange();
  document.querySelectorAll('#tabs [data-view]').forEach((b) => { b.onclick = () => setView(b.dataset.view); });
  setView(prefs.view);
  buildInspector();
  buildRoll();
  buildLane();
  wireInfo();
  wire();
  await startMidi();
  if (!localStorage.getItem('genvolve.seenHelp')) { $('help').hidden = false; localStorage.setItem('genvolve.seenHelp', '1'); }

  const worker = new Worker('tick-worker.js');
  worker.onmessage = () => guard('clock', () => clock.pump(performance.now()));
  setInterval(() => { if (dirty) autosave(); }, 2000);
  addEventListener('pagehide', () => { localStorage.removeItem(BOOT_KEY); autosave(); core.panic(); clock.flush(performance.now()); });

  const frame = () => {
    requestAnimationFrame(frame);       // first, so an error below cannot stop the page
    const now = performance.now();
    guard('header', () => drawHeader(now));
    guard('grid', drawGrid);
    guard('piano roll', drawRoll);
    if (view === 'live' || view === 'vary') guard('live', drawLive);
    if (view === 'arrange') guard('arrange', drawArrange);
    guard('arrange switch', drawArrSwitch);
    guard('track card', drawInspector);
    if (routed) guard('ports', routeOutputs);   // a track's channel may have changed
    if (core.playing()) dirty = true;   // evolve changes the pattern while it plays
  };
  requestAnimationFrame(frame);
  window.genvolve = { core, clock };   // for the tests and the console
  if (shared) say('OPENED A SHARED SET. YOURS IS KEPT: OPEN THE PAGE WITH ?restore TO GET IT BACK');
  else if (died && !safe) say('LAST VISIT STOPPED EARLY: STARTED WITH A FRESH PATTERN (OPEN THE PAGE WITH ?restore TO GET IT BACK)');
}

main().catch((e) => {
  const b = $('nomidi');
  b.hidden = false;
  b.textContent = 'Genvolve could not start: ' + e.message;
  console.error(e);
});
