// Renders bars of the current pattern into a Standard MIDI File, with a spare
// copy of the core, so it never disturbs what is playing. The file starts at
// the song's bar 1, as playing from Ableton's Start does.
import { TRACKS, PPQN } from './core.js';

const BAR = PPQN * 4;

function vlq(n) {
  const out = [n & 0x7F];
  while ((n >>= 7)) out.unshift((n & 0x7F) | 0x80);
  return out;
}
const str = (s) => Array.from(new TextEncoder().encode(s));
const u32 = (n) => [(n >>> 24) & 255, (n >>> 16) & 255, (n >>> 8) & 255, n & 255];
const isOff = (m) => (m[0] & 0xF0) === 0x80 || ((m[0] & 0xF0) === 0x90 && m[2] === 0);

function chunk(events, end) {
  // events: [{ t, m }] already in time order; end: tick of End of Track
  const body = [];
  let last = 0;
  for (const e of events) { body.push(...vlq(e.t - last), ...e.m); last = e.t; }
  body.push(...vlq(Math.max(0, end - last)), 0xFF, 0x2F, 0x00);
  return [...str('MTrk'), ...u32(body.length), ...body];
}
const meta = (type, data) => [0xFF, type, ...vlq(data.length), ...data];

// tracks: [{ name, events: [{ t, m }] }]; a type 1 file with a tempo track first.
export function writeMidi(tracks, bpm, end, title) {
  const usq = Math.round(60000000 / bpm);
  const tempo = [{ t: 0, m: meta(0x03, str(title)) }, { t: 0, m: meta(0x51, [(usq >> 16) & 255, (usq >> 8) & 255, usq & 255]) },
    { t: 0, m: meta(0x58, [4, 2, 24, 8]) }];
  const chunks = [chunk(tempo, end)];
  for (const tr of tracks) chunks.push(chunk([{ t: 0, m: meta(0x03, str(tr.name)) }, ...tr.events], end));
  const head = [...str('MThd'), ...u32(6), 0, 1, 0, chunks.length, (PPQN >> 8) & 255, PPQN & 255];
  return new Uint8Array([...head, ...chunks.flat()]);
}

// Plays `bars` bars on `spare` (a second Core) from the state of `core` and
// returns the channel messages it sent, by MIDI channel: Map(ch -> [{ t, m }]).
export function renderBars(core, spare, bars) {
  spare.stop();
  spare.drain();
  spare.load(core.save());
  for (let t = 0; t < TRACKS; t++) if (!!spare.x.gv_solo(t) !== !!core.x.gv_solo(t)) spare.x.gv_solo_toggle(t);
  spare.setBpm(core.bpm());
  spare.setSync(false, false);
  const byCh = new Map();
  const take = (t) => {
    for (const m of spare.drain()) {
      if (m[0] < 0x80 || m[0] >= 0xF0) continue;   // clock and transport: not in a clip
      if ((m[0] & 0xF0) === 0xB0 && m[1] >= 120) continue;   // all-notes-off on stop
      const ch = m[0] & 15;
      if (!byCh.has(ch)) byCh.set(ch, []);
      byCh.get(ch).push({ t, m });
    }
  };
  spare.start();
  take(0);
  const end = bars * BAR;
  for (let t = 0; t < end; t++) { spare.tick(); take(t); }
  spare.stop();
  take(end);                                         // notes still held end on the last bar line
  for (const list of byCh.values()) {
    list.sort((a, b) => a.t - b.t || (isOff(b.m) ? 1 : 0) - (isOff(a.m) ? 1 : 0));
    // a note still sounding at the end: its note-off sits exactly on the end
    for (const e of list) if (e.t > end) e.t = end;
  }
  return { byCh, end };
}

// Track names for each channel, e.g. "T2 BASS/FUNK EUCLID".
export function channelNames(core, styles) {
  const names = new Map();
  for (let t = 0; t < TRACKS; t++) {
    const ch = core.x.gv_channel(t), role = core.x.gv_role(t);
    const nm = `T${t + 1} ${role ? core.str(core.x.gv_role_name(role)) + '/' + (styles[core.x.gv_role_style(t)] || '') + ' ' : ''}${core.trackName(t)}`;
    names.set(ch, names.has(ch) ? names.get(ch) + ' + ' + nm : nm);
  }
  return names;
}
