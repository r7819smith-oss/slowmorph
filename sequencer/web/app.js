// Genvolve in the browser: the page. The music logic is the handheld's own C
// code (genvolve.wasm, see core.js); this file draws it, takes the clicks and
// talks Web MIDI.
import { loadCore, P, KIND, TRACKS, STEPS, LANES } from './core.js';
import { Clock } from './clock.js';

const $ = (id) => document.getElementById(id);
const SAVE_KEY = 'genvolve.pat', PREF_KEY = 'genvolve.prefs';
const prefs = Object.assign({ mode: 'ableton', sendClock: true, out: '', in: '' }, JSON.parse(localStorage.getItem(PREF_KEY) || '{}'));
const savePrefs = () => localStorage.setItem(PREF_KEY, JSON.stringify(prefs));

let core, clock, midi = null, out = null, inp = null;
let msgUntil = 0;

function say(text) { if (text) { $('msg').textContent = text; msgUntil = performance.now() + 3000; } }

function send(bytes, t) {
  if (!out) return;
  try { out.send(bytes, t); } catch (e) { /* port went away: the next refresh picks another */ }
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
  useOut(o);
  useIn(i);
}

function useOut(port) {
  if (out && out !== port) { core.panic(); clock.flush(performance.now()); }
  out = port;
}

function useIn(port) {
  if (inp) inp.onmidimessage = null;
  inp = port;
  if (inp) inp.onmidimessage = (e) => clock.midiIn(e.data, e.timeStamp);
}

async function startMidi() {
  if (!navigator.requestMIDIAccess) {
    const b = $('nomidi');
    b.hidden = false;
    b.textContent = 'This browser has no Web MIDI, so nothing can reach Ableton. Open this page in Chrome or Edge (Safari and Firefox on the Mac do not have it).';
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
  midi.onstatechange = () => fillPorts();
}

// ---------------------------------------------------------------- grid
const gridCells = [], gridLabels = [], drumCells = [], drumLabels = [];
let showDrums = -1;

function trackLabel(t, isLane) {
  const d = document.createElement('div');
  d.className = 'tlabel';
  d.innerHTML = `<span class="tn"></span><span class="tg"></span>` +
    `<button class="m" title="Mute">M</button><button class="s" title="Solo">S</button><button class="l" title="Lock">L</button>` +
    (isLane ? '' : `<button class="roll" title="Roll a new pattern (R)">&#10227;</button>`);
  return d;
}

function buildGrid() {
  const g = $('grid');
  g.innerHTML = '';
  for (let t = 0; t < TRACKS; t++) {
    const row = document.createElement('div');
    row.className = 'trow' + (t === 4 ? ' bankgap' : '');
    const lab = trackLabel(t, false);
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
    lab.title = 'Click the name to hear the lane';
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

function drawGrid() {
  const x = core.x, st = x.gv_sel_track(), ss = x.gv_sel_step(), sl = x.gv_sel_lane();
  for (let t = 0; t < TRACKS; t++) {
    const len = x.gv_len(t), ph = x.gv_playhead(t), drums = x.gv_type(t) === 1, lab = gridLabels[t];
    setTxt(lab.children[0], 'T' + (t + 1));
    setTxt(lab.children[1], `CH${x.gv_channel(t) + 1} ${core.trackName(t)}${x.gv_resting(t) ? ' REST' : ''}`);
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
  const dt = x.gv_type(st) === 1 ? st : -1;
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

// ---------------------------------------------------------------- settings
// Five cards under the grid. Each setting is a fader with a number box, a
// menu, or a tick box, made from what the core says about it (kind, range,
// name), so new settings in genvolve_web.c only need a place here.
const CARDS = [
  { title: 'SONG', items: ['BPM', 'SWING', 'SCALE', 'ROOT', 'KEYMODE', ['SNAP NOTES INTO KEY', () => core.x.gv_snap_now()],
    'HARM', 'HARM_BARS', 'REALIGN', ['REALIGN NOW', () => core.x.gv_realign_now()]] },
  { title: 'TRACK', track: true, items: ['TYPE', 'CHANNEL', 'LENGTH', 'RATE', 'VOICES', 'FOLLOW', 'CHORD', 'SWELL', 'SWELL_DEPTH', 'REST',
    'SHUFFLE', 'OFFGRID', '-PATTERN SLOTS', 'SLOTS', 'CHAIN', 'CHAIN_BARS', 'MORPH'] },
  { title: 'GENERATE', track: true, items: ['GEN', 'P0', 'P1', 'P2', 'P3', 'BASE', 'SPAN', 'BUSY', 'ELANE', 'EHITS', 'EROT',
    ['ROLL NEW PATTERN', () => core.x.gv_roll(core.x.gv_sel_track())],
    '-TRANSFORM', 'XFORM', 'XAMT', ['APPLY', () => core.x.gv_transform()]] },
  { title: 'EVOLVE', track: true, items: ['EVERY', 'AMOUNT', 'EVO0', 'EVO1', 'EVO2', 'EVO3', 'EVO4', 'EVO5', 'EVO6', 'EVO7', 'MINHITS', 'MAXHITS',
    '-ANCHOR', ['SET ANCHOR', () => core.x.gv_anchor(1)], ['CLEAR', () => core.x.gv_anchor(0)], 'PULL'] },
  { title: 'STEP', step: true, items: ['ON', 'NOTE', 'VEL', 'GATE', 'HOLD', 'NUDGE', 'PROB', 'LOCK', 'SCHORD', 'RATCHET', 'COND',
    'DLANE', 'DVEL', 'DPROB', 'DRAT', 'DCOND'] },
];
const controls = [];   // { id, el, kind, ... }
let slotEls = [];

function makeControl(id) {
  const p = core.param(id);
  const el = document.createElement('div');
  const c = { id, el, kind: p.kind, sig: '' };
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
    d.innerHTML = `<h2>${card.title} <span class="trk"></span></h2>`;
    card.head = d.querySelector('.trk');
    let btns = null;
    for (const it of card.items) {
      if (Array.isArray(it)) {
        if (!btns) { btns = document.createElement('div'); btns.className = 'btnrow'; d.appendChild(btns); }
        const b = document.createElement('button');
        b.className = 'go';
        b.textContent = it[0];
        b.onclick = () => edit(it[1]);
        btns.appendChild(b);
        continue;
      }
      btns = null;
      if (it.startsWith('-')) { const h = document.createElement('div'); h.className = 'sub'; h.textContent = it.slice(1); d.appendChild(h); }
      else if (it === 'SLOTS') d.appendChild(buildSlots());
      else d.appendChild(makeControl(P[it]));
    }
    host.appendChild(d);
  }
}

function buildSlots() {
  const g = document.createElement('div');
  g.className = 'slots';
  slotEls = [];
  for (let k = 0; k < 8; k++) {
    const s = document.createElement('div');
    s.className = 'slot';
    s.innerHTML = `<div class="nm"></div><button title="Load this slot into the track">LOAD</button><button title="Save the track's pattern here">SAVE</button>`;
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
    if (card.step) setTxt(card.head, drums ? `T${t + 1} STEP ${i + 1} ${core.laneName(x.gv_sel_lane())}` : `T${t + 1} STEP ${i + 1}`);
  }
  const focused = document.activeElement;
  for (const c of controls) {
    const p = core.param(c.id);
    c.el.hidden = !p.shown;
    if (!p.shown) continue;
    setTxt(c.labEl, p.label);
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
  p.title = clock.mode === 'ableton' ? 'Ableton is the clock: press Play in Ableton' : 'Space';
  setTxt($('pos'), playing ? `BAR ${core.bar()}` : 'STOPPED');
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

// ---------------------------------------------------------------- controls
function wire() {
  const styles = core.styles();
  styles.forEach((n, k) => $('style').add(new Option(n, String(k))));
  for (let k = 0; k < 3; k++) $('drummap').add(new Option(core.str(core.x.gv_drum_map_name(k)), String(k)));
  $('drummap').add(new Option('CHANGED', '-1'));
  $('drummap').onchange = (e) => { if (e.target.value !== '-1') edit(() => core.x.gv_set_drum_map(Number(e.target.value))); };
  $('style').onchange = (e) => { core.x.gv_set_style(Number(e.target.value)); dirty = true; say('NOW PRESS NEW FROM STYLE'); };
  $('newstyle').onclick = () => {
    if (!confirmTwice('newstyle', 'CLICK AGAIN TO REPLACE THE TRACKS (UNDO BRINGS THEM BACK)')) return;
    edit(() => core.x.gv_new_from_style());
  };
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
    else if (e.key === 'Escape') $('help').hidden = true;
  });
}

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
  const saved = localStorage.getItem(SAVE_KEY);
  if (saved && core.load(saved)) lastSaved = saved;
  clock = new Clock(core, send);
  clock.sendClock = prefs.sendClock;
  clock.mode = prefs.mode;
  clock.applySync();
  buildGrid();
  buildInspector();
  wire();
  await startMidi();
  if (!localStorage.getItem('genvolve.seenHelp')) { $('help').hidden = false; localStorage.setItem('genvolve.seenHelp', '1'); }

  const worker = new Worker('tick-worker.js');
  worker.onmessage = () => clock.pump(performance.now());
  setInterval(() => { if (dirty) autosave(); }, 2000);
  addEventListener('pagehide', () => { autosave(); core.panic(); clock.flush(performance.now()); });

  const frame = () => {
    const now = performance.now();
    drawHeader(now);
    drawGrid();
    drawInspector();
    if (core.playing()) dirty = true;   // evolve changes the pattern while it plays
    requestAnimationFrame(frame);
  };
  requestAnimationFrame(frame);
  window.genvolve = { core, clock };   // for the tests and the console
}

main().catch((e) => {
  const b = $('nomidi');
  b.hidden = false;
  b.textContent = 'Genvolve could not start: ' + e.message;
  console.error(e);
});
