// Renders bars of the current pattern into a Standard MIDI File, with a spare
// copy of the core, so it never disturbs what is playing. The file starts at
// the song's bar 1, as playing from Ableton's Start does.
import { TRACKS, PPQN, P } from './core.js';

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

// The same, by Genvolve track: Map(t -> [{ t, m }]) for the tracks in `want`
// (an array of track numbers). On the spare copy every track plays on its own
// channel for the render, so two tracks that share a channel still come out
// apart; each message gets its track's real channel back. `prep(spare)`, if
// given, changes the copy first (a scene recalled, the arrangement on or off).
export function renderTracks(core, spare, bars, want, prep) {
  spare.stop();
  spare.drain();
  spare.load(core.save());
  if (prep) prep(spare);
  const real = [];
  for (let t = 0; t < TRACKS; t++) {
    real[t] = core.x.gv_channel(t);
    spare.x.gv_select(t, 0, 0);
    spare.set(P.CHANNEL, t + 1);
    if (want.includes(t) && spare.x.gv_mute(t)) spare.x.gv_mute_toggle(t);   // ticked: exported even if muted
  }
  const loaded = spare.save();
  // solo is ignored: the ticks say what to export
  const { byCh, end } = renderBars({ save: () => loaded, bpm: () => core.bpm(), x: { gv_solo: () => 0 } }, spare, bars);
  const out = new Map();
  for (const t of want) {
    const list = (byCh.get(t) || []).map((e) => ({ t: e.t, m: [(e.m[0] & 0xF0) | real[t], ...e.m.slice(1)] }));
    out.set(t, list);
  }
  return { byTrack: out, end };
}

// The whole arrangement, section 1 to its end, however it is set to end.
export const SONG_MAX_BARS = 512;
export function songBars(core) { return Math.min(SONG_MAX_BARS, core.x.gv_arr_total()); }
export function renderSong(core, spare, want) {
  const bars = songBars(core);
  const r = renderTracks(core, spare, Math.max(1, bars), want, (s) => { s.x.gv_arr_set_on(1); });
  return { ...r, bars };
}
// One stored scene (slot k of every track), arrangement off: a Session clip.
export function storedScenes(core) { return [0, 1, 2, 3, 4, 5, 6, 7].filter((k) => core.x.gv_scene_tracks(k)); }
export function renderScene(core, spare, k, bars, want) {
  return renderTracks(core, spare, bars, want, (s) => { s.x.gv_arr_set_on(0); s.x.gv_scene_queue(k); });
}

// Track names, e.g. "T2 BASS/FUNK EUCLID".
export function trackName(core, styles, t) {
  const role = core.x.gv_role(t);
  return `T${t + 1} ${role ? core.str(core.x.gv_role_name(role)) + '/' + (styles[core.x.gv_role_style(t)] || '') + ' ' : ''}${core.trackName(t)}`;
}

// A .zip with the files stored as they are (MIDI files are small): name -> bytes.
const CRC = (() => { const t = new Uint32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; } return t; })();
function crc32(b) { let c = 0xFFFFFFFF; for (let i = 0; i < b.length; i++) c = CRC[(c ^ b[i]) & 255] ^ (c >>> 8); return (c ^ 0xFFFFFFFF) >>> 0; }
export function writeZip(files) {
  const enc = new TextEncoder(), parts = [], central = [];
  let off = 0;
  const le = (n, size) => { const a = []; for (let k = 0; k < size; k++) a.push((n >>> (8 * k)) & 255); return a; };
  for (const f of files) {
    const name = enc.encode(f.name), crc = crc32(f.data), n = f.data.length;
    // version 2.0, flag bit 11 = UTF-8 names, stored, 1980-01-01 00:00
    const head = [...le(0x04034b50, 4), ...le(20, 2), ...le(0x0800, 2), ...le(0, 2), ...le(0, 2), ...le(0x21, 2),
      ...le(crc, 4), ...le(n, 4), ...le(n, 4), ...le(name.length, 2), ...le(0, 2)];
    central.push([...le(0x02014b50, 4), ...le(20, 2), ...le(20, 2), ...le(0x0800, 2), ...le(0, 2), ...le(0, 2), ...le(0x21, 2),
      ...le(crc, 4), ...le(n, 4), ...le(n, 4), ...le(name.length, 2), ...le(0, 2), ...le(0, 2), ...le(0, 2), ...le(0, 2),
      ...le(0, 4), ...le(off, 4), ...name]);
    parts.push(new Uint8Array(head), name, f.data);
    off += head.length + name.length + n;
  }
  const cd = new Uint8Array(central.flat());
  const endRec = new Uint8Array([...le(0x06054b50, 4), ...le(0, 2), ...le(0, 2), ...le(files.length, 2), ...le(files.length, 2),
    ...le(cd.length, 4), ...le(off, 4), ...le(0, 2)]);
  const total = off + cd.length + endRec.length, out = new Uint8Array(total);
  let p = 0;
  for (const part of [...parts, cd, endRec]) { out.set(part, p); p += part.length; }
  return out;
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
