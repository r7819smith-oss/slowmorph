// Shareable sets: the whole set (the handheld's .pat text, which holds every
// track, the song settings, the drum map, scenes, the arrangement and the
// LFOs) squeezed into a link: https://.../#set=<deflated, base64url>. The
// same text saved as a file opens on the handheld as seq4h.pat.
export const SET_PREFIX = '#set=';

const b64url = (bytes) => {
  let s = '';
  for (let i = 0; i < bytes.length; i += 0x8000) s += String.fromCharCode(...bytes.subarray(i, i + 0x8000));
  return btoa(s).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
};
const unb64url = (str) => {
  const s = atob(str.replace(/-/g, '+').replace(/_/g, '/') + '==='.slice((str.length + 3) % 4));
  const out = new Uint8Array(s.length);
  for (let i = 0; i < s.length; i++) out[i] = s.charCodeAt(i);
  return out;
};
async function pipe(bytes, stream) {
  const res = new Response(new Blob([bytes]).stream().pipeThrough(stream));
  return new Uint8Array(await res.arrayBuffer());
}

// "z" + deflate-raw where the browser has CompressionStream, else "p" + plain
export async function encodeSet(text) {
  const raw = new TextEncoder().encode(text);
  if (typeof CompressionStream === 'function') return 'z' + b64url(await pipe(raw, new CompressionStream('deflate-raw')));
  return 'p' + b64url(raw);
}

export async function decodeSet(code) {
  if (!code || code.length < 2) throw new Error('empty');
  const kind = code[0], bytes = unb64url(code.slice(1));
  const raw = kind === 'z' ? await pipe(bytes, new DecompressionStream('deflate-raw')) : kind === 'p' ? bytes : null;
  if (!raw) throw new Error('not a Genvolve set');
  const text = new TextDecoder().decode(raw);
  if (!/^seq4h 1\b/.test(text)) throw new Error('not a Genvolve set');
  return text;
}

export async function setLink(text, base) {
  return base.replace(/#.*$/, '') + SET_PREFIX + await encodeSet(text);
}
