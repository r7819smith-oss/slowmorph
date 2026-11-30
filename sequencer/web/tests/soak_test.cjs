// Soak test: the page plays for a while in headless Chromium with a fake Web
// MIDI, Ableton clock coming in from a timer, and the user clicking round.
// Fails if the page throws or crashes, the JS heap or DOM keeps growing,
// frames stall, or MIDI runs away. Catches runaway loops and leaks.
// Run: node web/tests/soak_test.cjs [seconds]   (default 30)
const http = require('http'), fs = require('fs'), path = require('path');
const { chromium } = require('playwright');
const dist = path.join(__dirname, '..', 'dist');
const types = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm' };
const SECS = Number(process.argv[2]) || 30;

const fakeMidi = () => {
  let count = 0, ahead = 0;
  window.__midi = { count: () => count, ahead: () => ahead };
  const out = { id: 'o1', name: 'IAC Driver Bus 1', send: (d, t) => { count++; if (t && t - performance.now() > ahead) ahead = t - performance.now(); } };
  let handler = null, fills = 0;
  const access = { outputs: new Map([['o1', out]]), inputs: null, onstatechange: null };
  // like Chrome: setting a handler opens the port, which sends a statechange
  const inp = { id: 'i2', name: 'IAC Driver Bus 2', state: 'connected',
    get onmidimessage() { return handler; },
    set onmidimessage(f) { handler = f; fills++; setTimeout(() => access.onstatechange && access.onstatechange({ port: inp }), 0); } };
  access.inputs = new Map([['i2', inp]]);
  window.__midi.rewires = () => fills;
  window.__statechange = () => access.onstatechange && access.onstatechange({ port: inp });
  window.__clockIn = (bytes) => handler && handler({ data: new Uint8Array(bytes), timeStamp: performance.now() });
  navigator.requestMIDIAccess = async () => access;
};

(async () => {
  const server = http.createServer((req, res) => {
    const f = path.join(dist, decodeURIComponent(req.url.split('?')[0]).replace(/\/$/, '/index.html'));
    if (!f.startsWith(dist) || !fs.existsSync(f)) { res.writeHead(404); res.end(); return; }
    res.writeHead(200, { 'content-type': types[path.extname(f)] || 'application/octet-stream' });
    fs.createReadStream(f).pipe(res);
  }).listen(0);
  const browser = await chromium.launch();
  const page = await browser.newPage({ viewport: { width: 1500, height: 1000 } });
  const errors = [];
  page.on('pageerror', (e) => errors.push(e.message));
  page.on('console', (m) => { if (m.type() === 'error') errors.push(m.text()); });
  page.on('crash', () => errors.push('PAGE CRASHED'));
  await page.addInitScript(fakeMidi);
  await page.goto(`http://127.0.0.1:${server.address().port}/`);
  await page.waitForFunction(() => window.genvolve);
  await page.evaluate(() => { document.getElementById('help').hidden = true; });
  const cdp = await page.context().newCDPSession(page);
  await cdp.send('Performance.enable');
  const metrics = async () => {
    await cdp.send('HeapProfiler.collectGarbage');
    const m = Object.fromEntries((await cdp.send('Performance.getMetrics')).metrics.map((x) => [x.name, x.value]));
    return { heap: m.JSHeapUsedSize / 1e6, nodes: m.Nodes, listeners: m.JSEventListeners };
  };
  let fails = 0;
  const ok = (c, w) => { console.log(c ? 'ok  ' : 'FAIL', w); if (!c) fails++; };

  // Ableton clock at 120 from a page timer; frame times measured in the page
  await page.evaluate(() => {
    window.__clockIn([0xFA]);
    let next = performance.now();
    const MS = 60000 / (120 * 24);
    setInterval(() => { while (performance.now() >= next) { window.__clockIn([0xF8]); next += MS; } }, 4);
    window.__frames = []; let last = performance.now();
    const f = (t) => { window.__frames.push(t - last); last = t; requestAnimationFrame(f); };
    requestAnimationFrame(f);
  });
  await page.waitForTimeout(3000);
  const m0 = await metrics();
  const styles = await page.$$eval('#style option', (o) => o.length);
  const t0 = Date.now();
  let k = 0;
  while (Date.now() - t0 < SECS * 1000) {
    // click round: grid cells, tracks (piano roll / drum lanes), a new band now and then
    const cells = await page.$$('.cell');
    if (cells.length) await cells[(k * 37) % cells.length].click({ timeout: 2000 }).catch(() => {});
    await page.keyboard.press(String(1 + (k % 8)));
    if (k % 10 === 5) {
      await page.selectOption('#style', { index: k % styles });
      await page.click('#newstyle'); await page.click('#newstyle');
    }
    await page.waitForTimeout(400);
    k++;
  }
  // a burst of port changes (Ableton starting) must not set the page rewiring
  const before = await page.evaluate(() => window.__midi.rewires());
  await page.evaluate(async () => { for (let i = 0; i < 50; i++) { window.__statechange(); await new Promise((r) => setTimeout(r, 2)); } });
  await page.waitForTimeout(1000);
  const rewires = (await page.evaluate(() => window.__midi.rewires())) - before;
  // export panel open while playing (it redraws every frame), a zip download
  await page.click('#filebtn');
  await page.click('#exportbtn');
  await page.waitForTimeout(1500);
  await page.click('#xclose');
  const m1 = await metrics();
  const st = await page.evaluate(() => {
    const f = window.__frames.slice(30);
    f.sort((a, b) => a - b);
    return { playing: window.genvolve.core.playing(), worst: f[f.length - 1], p99: f[Math.floor(f.length * 0.99)],
      midi: window.__midi.count(), ahead: window.__midi.ahead(), frames: f.length };
  });
  console.log(`${SECS}s, ${k} actions: heap ${m0.heap.toFixed(1)} -> ${m1.heap.toFixed(1)} MB, nodes ${m0.nodes} -> ${m1.nodes}, listeners ${m0.listeners} -> ${m1.listeners}`);
  console.log(`frames ${st.frames}, p99 ${st.p99.toFixed(1)} ms, worst ${st.worst.toFixed(1)} ms; MIDI messages ${st.midi}, furthest ahead ${st.ahead.toFixed(1)} ms`);
  ok(st.playing, 'still playing with Ableton');
  ok(rewires <= 1, `port changes do not loop (${rewires} rewires)`);
  ok(errors.length === 0, `no page errors ${errors.slice(0, 3).join(' | ')}`);
  ok(m1.heap < m0.heap * 1.5 + 5, 'JS heap does not keep growing');
  ok(m1.nodes < m0.nodes * 1.3 + 500, 'DOM does not keep growing');
  ok(m1.listeners < m0.listeners * 1.3 + 200, 'event listeners do not pile up');
  ok(st.p99 < 100, 'frames keep coming (99% under 100 ms)');
  ok(st.ahead < 200, 'no MIDI scheduled far ahead');
  ok(st.midi < SECS * 2000, 'no runaway MIDI');

  // Genvolve as the clock for 10 s
  await page.selectOption('#clockmode', 'internal');
  await page.click('#play');
  const c0 = await page.evaluate(() => window.__midi.count());
  await page.waitForTimeout(10000);
  const c1 = await page.evaluate(() => window.__midi.count());
  ok(await page.evaluate(() => window.genvolve.core.playing()), 'Genvolve as the clock: playing');
  ok(c1 - c0 > 100 && c1 - c0 < 20000, `Genvolve as the clock: MIDI flows, no runaway (${c1 - c0} in 10 s)`);
  await page.click('#play');

  // safe start: a visit that died while starting leaves its flag; the next
  // one starts fresh and keeps the old pattern
  // (set before the page's own code runs, as if the last visit had died)
  await page.addInitScript(() => {
    if (sessionStorage.getItem('crashed')) return;
    sessionStorage.setItem('crashed', '1');
    localStorage.setItem('genvolve.pat', 'seq4h 1\nbpm 77\n');
    localStorage.setItem('genvolve.booting', '1');
  });
  const p2 = page;
  await p2.reload();
  await p2.waitForFunction(() => window.genvolve);
  ok(await p2.evaluate(() => window.genvolve.core.bpm() !== 77 && localStorage.getItem('genvolve.pat.unsafe').includes('bpm 77')), 'safe start after a crash keeps the old pattern aside');
  await p2.goto(page.url().replace(/\/?$/, '/?restore'));
  await p2.waitForFunction(() => window.genvolve);
  ok(await p2.evaluate(() => window.genvolve.core.bpm() === 77), '?restore brings it back');
  ok(errors.length === 0, `no page errors at the end ${errors.slice(0, 3).join(' | ')}`);
  await browser.close();
  server.close();
  console.log(fails ? `${fails} failed` : 'all passed');
  process.exit(fails ? 1 : 0);
})();
