// Start-up test in headless Chromium: the page must open, whatever an earlier
// visit left in the browser. Each case puts a saved pattern (from older
// builds in tests/saves/, or broken on purpose) and old preferences into
// localStorage, opens the page with a fake Web MIDI, and checks it is up
// within a few seconds, with no errors, and still plays.
// Run: node web/tests/startup_test.cjs
const http = require('http'), fs = require('fs'), path = require('path');
const { chromium } = require('playwright');
const dist = path.join(__dirname, '..', 'dist');
const types = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm' };

const fakeMidi = () => {
  const out = { id: 'o1', name: 'IAC Driver Bus 1', state: 'connected', send() {} };
  const inp = { id: 'i2', name: 'IAC Driver Bus 2', state: 'connected', onmidimessage: null };
  navigator.requestMIDIAccess = async () => ({ outputs: new Map([['o1', out]]), inputs: new Map([['i2', inp]]), onstatechange: null });
};

const savesDir = path.join(__dirname, 'saves');
const cases = fs.readdirSync(savesDir).sort().map((f) => ({ name: f, pat: fs.readFileSync(path.join(savesDir, f), 'utf8'), real: true }));
const techno = cases.find((c) => /techno/.test(c.name)).pat;
cases.push(
  { name: 'cut off half way', pat: techno.slice(0, Math.floor(techno.length / 2)) },
  { name: 'garbage', pat: '\u0000ÿ not a pattern at all {"json": true}' },
  { name: 'huge numbers', pat: techno.replace(/\b\d+\b/g, '99999999') },
  { name: 'negative numbers', pat: techno.replace(/ (\d+)/g, ' -$1') },
  { name: 'roles out of range', pat: techno + 'wr 0 250 250\nwr 9 3 3\nwr -1 2 2\n' },
  { name: 'empty', pat: '' },
);
const badPrefs = ['{"mode":"internal","sendClock":true,"out":"gone","in":"gone"}', 'not json', '{"mode":"nonsense"}'];

(async () => {
  const server = http.createServer((req, res) => {
    const f = path.join(dist, decodeURIComponent(req.url.split('?')[0]).replace(/\/$/, '/index.html'));
    if (!f.startsWith(dist) || !fs.existsSync(f)) { res.writeHead(404); res.end(); return; }
    res.writeHead(200, { 'content-type': types[path.extname(f)] || 'application/octet-stream' });
    fs.createReadStream(f).pipe(res);
  }).listen(0);
  const url = `http://127.0.0.1:${server.address().port}/`;
  const browser = await chromium.launch();
  let fails = 0;
  const ok = (c, w) => { console.log(c ? 'ok  ' : 'FAIL', w); if (!c) fails++; };

  for (const [k, c] of cases.entries()) {
    const ctx = await browser.newContext();
    const page = await ctx.newPage();
    const errors = [];
    page.on('pageerror', (e) => errors.push(e.message));
    page.on('console', (m) => { if (m.type() === 'error') errors.push(m.text()); });
    page.on('crash', () => errors.push('PAGE CRASHED'));
    await page.addInitScript(fakeMidi);
    await page.addInitScript(([pat, prefs]) => {
      if (sessionStorage.getItem('seeded')) return;
      sessionStorage.setItem('seeded', '1');
      localStorage.setItem('genvolve.pat', pat);
      localStorage.setItem('genvolve.prefs', prefs);
      localStorage.setItem('genvolve.seenHelp', '1');
    }, [c.pat, badPrefs[k % badPrefs.length]]);
    const t0 = Date.now();
    let up = true;
    await page.goto(url);
    await page.waitForFunction(() => window.genvolve, null, { timeout: 8000 }).catch(() => { up = false; });
    const ms = Date.now() - t0;
    let plays = false;
    if (up) {
      plays = await page.evaluate(async () => {
        const g = window.genvolve;
        g.clock.setMode('internal');
        g.clock.togglePlay(performance.now());
        await new Promise((r) => setTimeout(r, 600));
        const p = g.core.playing() && g.core.tickPos() > 0;
        g.clock.togglePlay(performance.now());
        return p;
      });
    }
    // a broken file may load as something odd (a count-in of 99999999 bars), but the page must be up
    ok(up && (plays || !c.real) && !errors.length, `${c.name}: opens in ${ms} ms${c.real ? ' and plays' : ''}${errors.length ? ' - ' + errors.slice(0, 2).join(' | ') : ''}`);
    await ctx.close();
  }
  await browser.close();
  server.close();
  console.log(fails ? `${fails} failed` : 'all passed');
  process.exit(fails ? 1 : 0);
})();
