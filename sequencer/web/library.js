// LIBRARY: whole sets kept in this browser, with a name, tags (the style as
// the genre, moods the user picks) and a thumbnail of the grid. Stored in
// localStorage genvolve.library as [{ id, name, tags, style, bpm, when, code }],
// code = the set as share.js packs it (deflated), so a few hundred fit.
import { encodeSet, decodeSet } from './share.js';
import { TRACKS, STEPS } from './core.js';

export const LIB_KEY = 'genvolve.library';
export const MOODS = ['CALM', 'DARK', 'BRIGHT', 'DREAMY', 'DRIVING', 'SPARSE', 'BUSY', 'WARM', 'COLD', 'SAD', 'HAPPY', 'WEIRD'];

export function readLibrary(storage = localStorage) {
  try {
    const v = JSON.parse(storage.getItem(LIB_KEY) || '[]');
    return Array.isArray(v) ? v.filter((e) => e && typeof e.code === 'string' && typeof e.name === 'string') : [];
  } catch (e) { return []; }
}
export function writeLibrary(list, storage = localStorage) {
  storage.setItem(LIB_KEY, JSON.stringify(list));   // throws when full: the caller says so
}

// What the grid looks like: per track, per step: 0 off, 1 on (notes), 2 on (drums)
export function gridOf(core) {
  const x = core.x, rows = [];
  for (let t = 0; t < TRACKS; t++) {
    const len = x.gv_len(t), drums = x.gv_type(t) === 1, r = [];
    for (let i = 0; i < STEPS; i++) r.push(i < len && x.gv_step_on(t, i) ? (drums ? 2 : 1) : i < len ? 0 : -1);
    rows.push(r);
  }
  return rows;
}

export async function entryFor(core, name, tags) {
  const styles = core.styles();
  return { id: Date.now().toString(36) + Math.random().toString(36).slice(2, 6), name, tags, style: styles[core.x.gv_style()] || '',
    bpm: core.bpm(), when: new Date().toISOString().slice(0, 10), grid: gridOf(core), code: await encodeSet(core.save()) };
}
export const entryText = (e) => decodeSet(e.code);

// A small picture of the grid on a canvas.
export function drawThumb(canvas, grid) {
  const w = canvas.width, h = canvas.height, g = canvas.getContext('2d');
  g.fillStyle = '#12131b'; g.fillRect(0, 0, w, h);
  if (!Array.isArray(grid)) return;
  const cw = w / STEPS, ch = h / TRACKS;
  grid.forEach((row, t) => row.forEach((v, i) => {
    if (v < 0) return;
    g.fillStyle = v === 2 ? '#4fc3f7' : v === 1 ? '#e8a33d' : (i % 4 ? '#1b1d28' : '#22253a');
    g.fillRect(i * cw + 0.5, t * ch + 0.5, cw - 1, ch - 1);
  }));
}

export function matches(e, want) { return !want.length || want.every((t) => e.tags.includes(t) || e.style === t); }
