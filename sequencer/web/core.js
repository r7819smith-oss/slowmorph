// Loads genvolve.wasm (the handheld's C core, see genvolve_web.c) and wraps
// its gv_* functions. Works in the browser and in Node (for the tests).

// The settings, in the order of genvolve_web.c's P_* list.
export const PARAMS = ['BPM', 'SWING', 'SCALE', 'ROOT', 'KEYMODE', 'HARM', 'HARM_BARS', 'REALIGN',
  'TYPE', 'CHANNEL', 'LENGTH', 'RATE', 'VOICES', 'FOLLOW', 'CHORD', 'SWELL', 'SWELL_DEPTH', 'REST', 'SHUFFLE', 'OFFGRID',
  'CHAIN', 'CHAIN_BARS', 'MORPH',
  'GEN', 'P0', 'P1', 'P2', 'P3', 'BASE', 'SPAN', 'BUSY', 'ELANE', 'EHITS', 'EROT', 'XFORM', 'XAMT',
  'EVERY', 'AMOUNT', 'EVO0', 'EVO1', 'EVO2', 'EVO3', 'EVO4', 'EVO5', 'EVO6', 'EVO7', 'MINHITS', 'MAXHITS', 'PULL',
  'ON', 'NOTE', 'VEL', 'GATE', 'HOLD', 'NUDGE', 'PROB', 'LOCK', 'SCHORD', 'RATCHET', 'COND',
  'DLANE', 'DVEL', 'DPROB', 'DRAT', 'DCOND', 'ROLE', 'RSTYLE',
  'MOD_ON', 'LFO', 'LWAVE', 'LSYNC', 'LRATE', 'LPHASE', 'LHOLD', 'LSTOPHOLD',
  'DEST', 'DON', 'DLFO', 'DTO', 'DCC', 'DLO', 'DHI', 'DINV'];
export const P = Object.fromEntries(PARAMS.map((n, k) => [n, k]));
export const KIND = { NUM: 0, CHOICE: 1, TOGGLE: 2 };
export const GROUP = { SONG: 0, TRACK: 1, GEN: 2, EVOLVE: 3, STEP: 4, MOD: 5 };
export const TRACKS = 8, STEPS = 32, LANES = 8, PPQN = 96;

// The core only writes text to stdout/stderr (never in normal use) and never
// opens files: these are the only WASI calls it really uses.
function wasiStubs(getMem) {
  const dec = new TextDecoder();
  return {
    fd_write(fd, iovs, n, nwritten) {
      const m = new DataView(getMem().buffer);
      let total = 0, text = '';
      for (let k = 0; k < n; k++) {
        const p = m.getUint32(iovs + 8 * k, true), len = m.getUint32(iovs + 8 * k + 4, true);
        text += dec.decode(new Uint8Array(getMem().buffer, p, len));
        total += len;
      }
      if (text.trim()) console.log('[genvolve core]', text.trim());
      m.setUint32(nwritten, total, true);
      return 0;
    },
    fd_close() { return 0; },
    fd_seek() { return 70; },   // ESPIPE
  };
}

let lastModule = null;   // kept so a second core (for MIDI export) can be made

export async function loadCore(source) {
  let mem = null;
  let bytes = source;
  if (source instanceof WebAssembly.Module) bytes = null;
  else if (!(source instanceof ArrayBuffer || ArrayBuffer.isView(source))) {
    const res = await fetch(source);
    if (!res.ok) throw new Error(`could not load ${source}: ${res.status}`);
    bytes = await res.arrayBuffer();
  }
  const mod = bytes ? await WebAssembly.compile(bytes) : source;
  lastModule = mod;
  // Newer wasi-libc builds also ask for other WASI calls (e.g. fd_prestat_get
  // at start-up). None is needed: answer EBADF (8) to the preopen scan and
  // ENOSYS (52) to the rest.
  const known = wasiStubs(() => mem), wasi = {};
  for (const imp of WebAssembly.Module.imports(mod)) {
    if (imp.module !== 'wasi_snapshot_preview1' || imp.kind !== 'function') continue;
    wasi[imp.name] = known[imp.name] || (imp.name === 'fd_prestat_get' ? () => 8 : imp.name === 'proc_exit' ? (c) => { throw new Error(`core exited (${c})`); } : () => 52);
  }
  const inst = await WebAssembly.instantiate(mod, { wasi_snapshot_preview1: wasi });
  const x = inst.exports;
  mem = x.memory;
  x._initialize();
  x.gv_init();
  return new Core(x);
}

// a seed phrase (word or number) -> 32 bits: FNV-1a of the trimmed, upper-case text
export function seedOf(phrase) {
  let h = 0x811C9DC5;
  for (const b of new TextEncoder().encode(String(phrase).trim().toUpperCase())) { h ^= b; h = Math.imul(h, 0x01000193) >>> 0; }
  return h >>> 0;
}

// Another core from the same module, e.g. to render a MIDI file without
// disturbing the one that is playing.
export function spareCore() { return loadCore(lastModule); }

export class Core {
  constructor(x) {
    this.x = x;
    this.enc = new TextEncoder();
    this.dec = new TextDecoder();
  }
  str(p) {
    const b = new Uint8Array(this.x.memory.buffer);
    let e = p;
    while (b[e]) e++;
    return this.dec.decode(b.subarray(p, e));
  }
  // MIDI the core queued since the last call, as an array of byte arrays.
  drain() {
    const n = this.x.gv_outn();
    if (!n) return [];
    const b = new Uint8Array(this.x.memory.buffer, this.x.gv_out(), n);
    const msgs = [];
    for (let i = 0; i < n;) { const len = b[i]; msgs.push(Array.from(b.subarray(i + 1, i + 1 + len))); i += 1 + len; }
    this.x.gv_out_reset();
    return msgs;
  }
  tick() { this.x.gv_tick(); }
  start() { this.x.gv_start(); }
  startAt(step) { this.x.gv_start_at(step); }
  stop() { this.x.gv_stop(); }
  panic() { this.x.gv_panic(); }
  playing() { return !!this.x.gv_playing(); }
  tickPos() { return this.x.gv_tickpos() >>> 0; }
  bar() { return this.x.gv_bar(); }
  bpm() { return this.x.gv_bpm(); }
  setBpm(b) { this.x.gv_set_bpm(Math.round(b)); }
  setSync(clock, transport) { this.x.gv_set_sync(clock ? 1 : 0, transport ? 1 : 0); }
  msg() { const m = this.str(this.x.gv_msg()); this.x.gv_msg_clear(); return m; }

  // settings (see the P_* list in genvolve_web.c and PARAMS below)
  param(id) {
    const x = this.x, value = x.gv_param(id);
    return { id, value, label: this.str(x.gv_label()), kind: x.gv_param_kind(), min: x.gv_param_min(), max: x.gv_param_max(),
             group: x.gv_param_group(), shown: !!x.gv_param_shown() };
  }
  text(id, v) { return this.str(this.x.gv_param_text(id, v)); }
  set(id, v) { this.x.gv_set(id, Math.round(v)); }

  // pattern file (the handheld's seq4h.pat text)
  save() { const p = this.x.gv_save(); return this.dec.decode(new Uint8Array(this.x.memory.buffer, p, this.x.gv_save_len())); }
  load(text) {
    const bytes = this.enc.encode(text);
    const p = this.x.gv_inbuf(bytes.length);
    if (!p) return false;
    new Uint8Array(this.x.memory.buffer, p, bytes.length).set(bytes);
    return this.x.gv_load(bytes.length) === 0;
  }
  // the same, kept in UNDO (A/B)
  loadKeep(text) {
    const bytes = this.enc.encode(text);
    const p = this.x.gv_inbuf(bytes.length);
    if (!p) return false;
    new Uint8Array(this.x.memory.buffer, p, bytes.length).set(bytes);
    return this.x.gv_load_keep(bytes.length) === 0;
  }
  styles() { const n = this.x.gv_style_count(), a = []; for (let k = 0; k < n; k++) a.push(this.str(this.x.gv_style_name(k))); return a; }
  trackName(t) { return this.str(this.x.gv_track_name(t)); }
  laneName(l) { return this.str(this.x.gv_lane_name(l)); }
  noteName(n) { return this.str(this.x.gv_note_name(n)); }
}
