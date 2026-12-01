// End-to-end test in headless Chromium with a fake Web MIDI (IAC Bus 1 out,
// IAC Bus 2 in): serves web/dist, plays Ableton clock into the page and
// checks notes come out. Run: node web/tests/browser_test.cjs [screenshot.png]
const http = require('http'), fs = require('fs'), path = require('path');
const { chromium } = require('playwright');
const dist = path.join(__dirname, '..', 'dist');
const types = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.wasm': 'application/wasm' };

const fakeMidi = () => {
  const sent = [];
  window.__sent = sent;
  const out = { id: 'o1', name: 'IAC Driver Bus 1', send: (d, t) => sent.push({ d: Array.from(d), t: t || performance.now() }) };
  const inp = { id: 'i2', name: 'IAC Driver Bus 2', onmidimessage: null };
  window.__clockIn = (bytes) => inp.onmidimessage && inp.onmidimessage({ data: new Uint8Array(bytes), timeStamp: performance.now() });
  const keys = { id: 'k1', name: 'Keystation 49', onmidimessage: null };
  window.__keyIn = (bytes) => keys.onmidimessage && keys.onmidimessage({ data: new Uint8Array(bytes), timeStamp: performance.now() });
  navigator.requestMIDIAccess = async () => ({
    outputs: new Map([['o0', { id: 'o0', name: 'Other synth', send: (d) => (window.__sent0 = window.__sent0 || []).push(Array.from(d)) }], ['o1', out]]),
    inputs: new Map([['i1', { id: 'i1', name: 'IAC Driver Bus 1' }], ['i2', inp], ['k1', keys]]),
    onstatechange: null,
  });
};

(async () => {
  const server = http.createServer((req, res) => {
    const f = path.join(dist, decodeURIComponent(req.url.split('?')[0]).replace(/\/$/, '/index.html'));
    if (!f.startsWith(dist) || !fs.existsSync(f)) { res.writeHead(404); res.end(); return; }
    res.writeHead(200, { 'content-type': types[path.extname(f)] || 'application/octet-stream' });
    fs.createReadStream(f).pipe(res);
  }).listen(0);
  const url = `http://127.0.0.1:${server.address().port}/`;
  const browser = await chromium.launch();
  const page = await browser.newPage({ acceptDownloads: true, viewport: { width: 1500, height: 1000 }, deviceScaleFactor: process.argv[2] ? 2 : 1 });
  const errors = [];
  page.on('pageerror', (e) => errors.push(e.message));
  page.on('console', (m) => { if (m.type() === 'error') errors.push(m.text()); });
  await page.addInitScript(fakeMidi);
  await page.goto(url);
  await page.waitForFunction(() => window.genvolve);
  let fails = 0;
  const ok = (c, w) => { console.log(c ? 'ok  ' : 'FAIL', w); if (!c) fails++; };

  ok(await page.$eval('#out', (s) => s.selectedOptions[0].textContent) === 'IAC Driver Bus 1', 'MIDI OUT picks IAC Bus 1');
  ok(await page.$eval('#in', (s) => s.selectedOptions[0].textContent) === 'IAC Driver Bus 2', 'CLOCK IN picks IAC Bus 2');
  ok(!(await page.$eval('#help', (h) => h.hidden)), 'setup help opens on the first visit');
  await page.click('#helpclose');
  ok(await page.$eval('#play', (b) => b.disabled), 'Play is Ableton\'s while Ableton is the clock');

  // Ableton: Start + 4 bars of clock at 120 BPM, in real time
  await page.evaluate(async () => {
    window.__sent.length = 0;
    window.__clockIn([0xFA]);
    for (let k = 0; k < 24 * 4 * 4; k++) { window.__clockIn([0xF8]); await new Promise((r) => setTimeout(r, 20.8)); }
  });
  ok(await page.evaluate(() => window.genvolve.core.playing()), 'playing with Ableton');
  const status = await page.$eval('#clockstatus', (e) => e.textContent);
  ok(status === 'FOLLOWING ABLETON', `status: ${status}`);
  const tempo = await page.$eval('#tempo', (e) => e.textContent);
  ok(/^1[1-3]\d\.\d BPM$/.test(tempo), `tempo shown: ${tempo}`);
  const notes = await page.evaluate(() => window.__sent.filter((e) => (e.d[0] & 0xF0) === 0x90 && e.d[2]).length);
  ok(notes > 5, `notes sent to IAC Bus 1: ${notes}`);
  ok(await page.$$eval('.cell.ph', (c) => c.length) >= 4, 'playheads drawn');
  if (process.argv[2]) await page.screenshot({ path: process.argv[2], fullPage: true });
  await page.evaluate(() => window.__clockIn([0xFC]));
  ok(!(await page.evaluate(() => window.genvolve.core.playing())), 'Ableton Stop stops');

  // editing: click a step on T6 (empty) and roll T1
  const cell = (t, i) => `#grid .trow:nth-child(${t + 1}) .cell:nth-of-type(${i + 1})`;
  await page.click('#grid .trow:nth-child(6) .cell >> nth=2');
  ok(await page.evaluate(() => window.genvolve.core.x.gv_step_on(5, 2)) === 1, 'click switches a step on');
  ok(await page.$eval('#inspector', (r) => r.textContent.includes('VELOCITY')), 'STEP card shows the step');
  await page.keyboard.press('Control+z');
  ok(await page.evaluate(() => window.genvolve.core.x.gv_step_on(5, 2)) === 0, 'Ctrl+Z undoes it');
  // settings: pick a generator from the menu, roll, type a length, drag a fader
  await page.click('#grid .trow:nth-child(6) .tlabel .tn');
  await page.keyboard.press('t');
  ok(await page.$eval('body', (b) => b.dataset.view) === 'track' && await page.locator('.card[data-tab=track]').first().isVisible()
    && !(await page.locator('.card[data-tab=edit]').isVisible()), 'key T: the TRACK tab shows TRACK, GENERATE, EVOLVE and hides STEP');
  const genSel = page.locator('.card:nth-child(3) select').first();
  await genSel.selectOption({ label: 'WALK' });
  await page.click('text=ROLL NEW PATTERN');
  const hits = await page.evaluate(() => { let n = 0; for (let i = 0; i < 32; i++) n += window.genvolve.core.x.gv_step_on(5, i); return n; });
  ok(hits > 0, `menu GENERATOR + ROLL fill T6 (${hits} steps)`);
  const lenBox = page.locator('.card:nth-child(2) .ctl').filter({ hasText: 'LENGTH' }).locator('input[type=number]');
  await lenBox.fill('12');
  await lenBox.press('Enter');
  ok(await page.evaluate(() => window.genvolve.core.x.gv_len(5)) === 12, 'LENGTH typed as 12');
  const fader = page.locator('.card:nth-child(5) .ctl').filter({ hasText: 'AMOUNT' }).locator('input[type=range]');
  await fader.fill('60');
  ok(await page.evaluate(() => window.genvolve.core.param(37).value) === 60, 'AMOUNT fader to 60%');
  await page.click('#undo');
  ok(await page.evaluate(() => window.genvolve.core.x.gv_len(5)) === 16, 'UNDO takes the length back');

  // internal clock
  await page.selectOption('#clockmode', 'internal');
  await page.click('#play');
  await page.waitForTimeout(1000);
  const f8 = await page.evaluate(() => window.__sent.filter((e) => e.d[0] === 0xF8).length);
  ok(f8 > 20, `internal clock sends MIDI clock (${f8} in 1 s)`);
  await page.click('#play');

  // drum track lanes
  await page.selectOption('#clockmode', 'ableton');
  await page.evaluate(() => { window.genvolve.core.x.gv_select(3, 0, 0); });
  const trackSel = (name) => page.locator('.card:nth-child(2) .ctl').filter({ has: page.locator('.lab', { hasText: new RegExp('^' + name + '$') }) }).locator('select');
  await trackSel('TYPE').selectOption({ label: 'DRUMS (8 LANES)' });
  await page.keyboard.press('e');
  await page.waitForTimeout(100);
  ok(!(await page.$eval('#drums', (d) => d.hidden)), 'a drum track opens its lanes');
  ok(await page.$eval('#roll', (d) => d.hidden), 'no piano roll on a drum track');

  // piano roll on a note track
  await page.evaluate(() => { window.genvolve.core.x.gv_select(0, 0, 0); });
  await page.waitForTimeout(100);
  ok(!(await page.$eval('#roll', (d) => d.hidden)), 'a note track opens its piano roll');
  ok(await page.$eval('#drums', (d) => d.hidden), 'drum lanes hidden on a note track');
  // click an empty step in the scale: the step goes on at that note
  const clicked = await page.evaluate(() => {
    const x = window.genvolve.core.x, rows = document.querySelectorAll('#rollgrid .prow');
    for (let i = 0; i < x.gv_len(0); i++) {
      if (x.gv_step_on(0, i)) continue;
      for (const row of rows) {
        const note = parseInt(row.children[0].textContent.split(/\s+/).pop(), 10);
        if (x.gv_in_scale(note)) { row.children[1 + i].click(); return { i, note, on: x.gv_step_on(0, i), got: x.gv_step_note(0, i) }; }
      }
    }
    return null;
  });
  ok(clicked && clicked.on && clicked.got === clicked.note, `piano roll click puts a note on (${JSON.stringify(clicked)})`);
  await page.waitForTimeout(50);
  ok(clicked && await page.evaluate((c) => document.querySelectorAll('#rollgrid .prow')[0].parentNode.querySelectorAll('.pc.on').length > 0, clicked), 'the note is drawn in the roll');

  // instrument + style per track
  await page.keyboard.press('t');
  await trackSel('INSTRUMENT').selectOption({ label: 'BASS' });
  await trackSel('INSTRUMENT STYLE').selectOption({ label: 'FUNK' });
  await page.waitForTimeout(100);
  const lab0 = await page.$eval('#grid .tlabel .tg', (e) => e.textContent);
  ok(/BASS\/FUNK/.test(lab0), `track 1 is BASS / FUNK (${lab0})`);
  ok(await page.evaluate(() => window.genvolve.core.save().includes('wr 0 2 ')), 'instrument saved in the pattern file');

  // the info box explains what the mouse is over
  await page.hover('#panic');
  ok(/Stop every note/.test(await page.$eval('#info', (e) => e.textContent)), 'info box explains PANIC');
  await trackSel('INSTRUMENT').hover();
  ok(/INSTRUMENT/.test(await page.$eval('#info', (e) => e.textContent)), 'info box explains INSTRUMENT');
  if (process.argv[3]) await page.screenshot({ path: process.argv[3], fullPage: true });


  // EXPORT MIDI: one exact file per track
  ok(/^LOOP \d+ BARS?( ~)?$|^LOOP 999\+ BARS/.test(await page.$eval('#loop', (e) => e.textContent)), 'loop length in the header');
  await page.click('#filebtn');
  ok(!(await page.$eval('#filemenu', (d) => d.hidden)), 'FILE opens its menu');
  await page.click('#exportbtn');
  ok(!(await page.$eval('#export', (d) => d.hidden)) && await page.$eval('#filemenu', (d) => d.hidden), 'EXPORT MIDI opens the export panel and closes the menu');
  await page.fill('#xbars', '4');
  await page.click('#xrealign');
  await page.waitForTimeout(100);
  const lt = await page.$eval('#loop', (e) => e.textContent);
  ok(/^LOOP 4 BARS/.test(lt), `LOOP EVERY BARS makes it loop every 4 bars (${lt})`);
  await page.fill('#xbars', '2');
  ok(await page.$$eval('#xtracks input', (b) => b.length) === 8, 'T1-T8 tick list');
  await page.click('#xall');
  await page.selectOption('#xmode', 'one');
  const [dl] = await Promise.all([page.waitForEvent('download'), page.click('#xgo')]);
  const mid = fs.readFileSync(await dl.path());
  ok(/\.mid$/.test(dl.suggestedFilename()) && mid.slice(0, 4).toString() === 'MThd' && mid.readUInt16BE(10) === 9, `one file with 8 tracks + tempo: ${dl.suggestedFilename()} (${mid.length} bytes)`);
  await page.click('#xnone');
  await page.locator('#xtracks input').nth(0).check();
  await page.locator('#xtracks input').nth(2).check();
  await page.selectOption('#xmode', 'zip');
  const [dz] = await Promise.all([page.waitForEvent('download'), page.click('#xgo')]);
  const zip = fs.readFileSync(await dz.path());
  const names = [];
  for (let p = 0; p + 30 < zip.length && zip.readUInt32LE(p) === 0x04034b50;) { const n = zip.readUInt16LE(26 + p), len = zip.readUInt32LE(18 + p); names.push(zip.slice(p + 30, p + 30 + n).toString()); p += 30 + n + len; }
  ok(/\.zip$/.test(dz.suggestedFilename()) && names.length === 2 && /^T1 /.test(names[0]) && /^T3 /.test(names[1]), `zip of the ticked tracks: ${names.join(', ')}`);
  await page.click('#xclose');

  // saved in the browser across a reload
  await page.waitForTimeout(2500);
  const before = await page.evaluate(() => window.genvolve.core.save());
  await page.reload();
  await page.waitForFunction(() => window.genvolve);
  ok(await page.evaluate(() => window.genvolve.core.save()) === before, 'pattern kept across a reload');
  ok(await page.$eval('#clockmode', (s) => s.value) === 'ableton', 'clock choice kept');

  // PERFORM and ARRANGE tabs
  await page.keyboard.press('p');
  ok(!(await page.$eval('#live', (e) => e.hidden)) && (await page.$$('#strips .strip')).length === 8 && (await page.$$('#scenes .scene')).length === 8, 'PERFORM tab: 8 scenes, 8 track strips');
  ok(!(await page.locator('#roll').isVisible()) && !(await page.locator('#drums').isVisible()) && !(await page.locator('#inspector').isVisible()), 'no piano roll or cards on PERFORM');
  await page.click('#scenes .scene:nth-child(1) .store');
  if (!(await page.evaluate(() => window.genvolve.core.x.gv_scene_tracks(0) === 8))) await page.click('#scenes .scene:nth-child(1) .store');
  ok(await page.evaluate(() => window.genvolve.core.x.gv_scene_tracks(0) === 8), 'STORE scene 1');
  await page.$eval('#strips .strip:nth-child(2) input[type=range]', (r) => { r.value = '-60'; r.dispatchEvent(new Event('input')); });
  ok(await page.evaluate(() => window.genvolve.core.x.gv_density(1) === -60), 'DENSITY fader sets T2');
  await page.$eval('#strips .strip:nth-child(2) input[type=range]', (r) => { r.value = '0'; r.dispatchEvent(new Event('input')); });
  await page.keyboard.press('a');
  ok(await page.$eval('#arron', (b) => b.textContent) === 'ARRANGE OFF' && await page.$eval('#arrpill', (p) => p.hidden), 'ARRANGE starts OFF, no header pill');
  await page.click('#arron');
  await page.waitForTimeout(100);
  ok(await page.evaluate(() => window.genvolve.core.x.gv_arr_on() === 1) && !(await page.$eval('#arrpill', (p) => p.hidden)), 'ARRANGE ON: the header says so');
  await page.click('#arron');
  ok(await page.evaluate(() => window.genvolve.core.x.gv_arr_on() === 0), 'and OFF again');
  ok((await page.$$('#scenetable .stc')).length === 64, 'SCENES table: 8 tracks x 8 scenes');
  await page.click('#scenetable button[data-a="on"][data-k="0"][data-t="0"]');
  ok(await page.evaluate(() => window.genvolve.core.x.gv_scene_on(0, 0) === 0 && window.genvolve.core.x.gv_scene_custom(0) === 1), 'OFF button on T1 / scene 1');
  await page.locator('#scenetable select[data-k="0"][data-t="1"]').selectOption('3');
  ok(await page.evaluate(() => window.genvolve.core.x.gv_scene_slot(0, 1) === 3), 'T2 / scene 1 picks slot 4');
  await page.waitForTimeout(100);
  await page.click('#scenetable button[data-a="reset"][data-k="0"]');
  ok(await page.evaluate(() => window.genvolve.core.x.gv_scene_custom(0) === 0), 'RESET puts scene 1 back');
  await page.click('#arradd');
  await page.waitForTimeout(100);
  await page.locator('#arrlist .arow input[data-f="3"]').fill('2');
  await page.locator('#arrlist .arow input[data-f="3"]').press('Tab');
  await page.locator('#arrlist .arow select[data-f="2"]').selectOption('3');
  ok(await page.evaluate(() => window.genvolve.core.x.gv_arr_get(0, 3) === 2 && window.genvolve.core.x.gv_arr_get(0, 2) === 3), 'section: x 2 repeats, DRUM DROP');
  await page.click('#capture');
  ok(await page.evaluate(() => window.genvolve.core.x.gv_arr_n() === 2), 'CAPTURE NOW adds a scene and a section');
  await page.locator('#arrlist .arow button[data-a="del"]').last().click();
  await page.waitForTimeout(100);
  ok((await page.$$('#arrlist .arow')).length === 1, 'ARRANGE tab: + ADD SECTION');
  await page.selectOption('#slch', '16');
  await page.evaluate(() => { window.__sent0 = []; window.__sent.length = 0; });
  await page.selectOption('#slscene', '1');
  await page.click('#slsend');
  await page.waitForTimeout(50);
  const sl = await page.evaluate(() => [...(window.__sent0 || []), ...window.__sent.map((e) => e.d)].filter((m) => m[0] === 0x9F).map((m) => m[1]));
  ok(sl.includes(37) && await page.evaluate(() => /^lsl 16 36$/m.test(window.genvolve.core.save())), `SCENE LAUNCH: channel 16, SEND NOTE for scene 2 sends note 37 (${sl})`);
  ok(/NOTE 36 ON CH 16/.test(await page.$eval('#slstate', (e) => e.textContent)), 'SCENE LAUNCH says which note scene 1 is');
  await page.selectOption('#slch', '0');
  await page.click('#arrexport');
  ok(await page.$eval('#xwhat', (e) => e.value) === 'song' && await page.$eval('#xbars', (e) => e.disabled), 'EXPORT SONG opens the export on WHOLE SONG');
  await page.click('#xall');
  await page.selectOption('#xmode', 'zip');
  const [ds] = await Promise.all([page.waitForEvent('download'), page.click('#xgo')]);
  ok(/song \d+ bars\.zip$/.test(ds.suggestedFilename()), `song export: ${ds.suggestedFilename()}`);
  await page.selectOption('#xwhat', 'scenes');
  const [dc] = await Promise.all([page.waitForEvent('download'), page.click('#xgo')]);
  const zc = fs.readFileSync(await dc.path());
  const sn = [];
  for (let p = 0; p + 30 < zc.length && zc.readUInt32LE(p) === 0x04034b50;) { const n = zc.readUInt16LE(26 + p), len = zc.readUInt32LE(18 + p); sn.push(zc.slice(p + 30, p + 30 + n).toString()); p += 30 + n + len; }
  ok(sn.length === 16 && sn.filter((n) => /^S1 T\d/.test(n)).length === 8 && sn.filter((n) => /^S2 T\d/.test(n)).length === 8, `each scene as clips (the stored one and the captured one): ${sn.length} files (${sn[0]})`);
  await page.selectOption('#xwhat', 'pattern');
  await page.click('#xclose');
  await page.click('#arrlist .arow button[data-a="del"]');
  await page.waitForTimeout(100);
  ok((await page.$$('#arrlist .arow')).length === 0, 'and remove it');
  await page.keyboard.press('n');
  await page.waitForTimeout(100);
  ok(await page.$eval('#live', (e) => e.hidden) && await page.locator('#roll').isVisible(), 'N: back to the notes (EDIT)');

  // MIDI keyboard: KEYS starts at NONE; RECORD step-records into the selected track
  ok(await page.$eval('#keysin', (s) => s.value) === '', 'KEYS starts at NONE');
  await page.click('#setupbtn');
  await page.selectOption('#keysin', 'k1');
  ok(!(await page.$eval('#setupmenu', (m) => m.hidden)) && !(await page.$eval('#keysmode', (m) => m.hidden)), 'SETUP menu stays open, KEYS mode shows');
  await page.selectOption('#keysmode', 'record');
  const rec = await page.evaluate(async () => {
    const g = window.genvolve;
    if (g.core.playing()) g.clock.stopAt(performance.now());
    g.core.x.gv_select(1, 3, 0);
    window.__sent.length = 0;
    window.__keyIn([0x90, 61, 99]); window.__keyIn([0x80, 61, 0]);
    window.__keyIn([0x90, 63, 99]); window.__keyIn([0x80, 63, 0]);
    const ch = g.core.x.gv_channel(1);
    return { a: g.core.x.gv_step_note(1, 3), b: g.core.x.gv_step_note(1, 4), thru: window.__sent.filter((e) => e.d[0] === (0x90 | ch) && e.d[1] === 61).length,
      offs: window.__sent.filter((e) => e.d[0] === (0x80 | ch) && e.d[1] === 61).length, clockStill: g.core.x.gv_sel_step() };
  });
  ok(rec.a === 61 && rec.b === 63 && rec.clockStill === 5, `KEYS RECORD: step record T2 steps 4, 5 (${rec.a}, ${rec.b})`);
  ok(rec.thru >= 1 && rec.offs >= 1, 'and you hear what you play on the track\'s channel');
  await page.click('#undo'); await page.click('#undo');
  await page.click('#setupbtn');
  await page.selectOption('#keysmode', 'play');
  await page.selectOption('#keysin', '');

  // lanes under the piano roll: draw a CC lane by dragging
  await page.evaluate(() => window.genvolve.core.x.gv_select(1, 0, 0));
  await page.waitForTimeout(100);
  if (await page.$eval('#roll', (e) => !e.hidden)) {
    await page.selectOption('#lanesel', 'cc');
    await page.waitForTimeout(100);
    const cells = await page.$$eval('#lanegrid .lc', (cs) => cs.slice(0, 4).map((c) => { const r = c.getBoundingClientRect(); return [r.left + r.width / 2, r.top + 4, r.bottom - 2]; }));
    await page.mouse.move(cells[0][0], cells[0][1]);
    await page.mouse.down();
    await page.mouse.move(cells[3][0], cells[3][2], { steps: 6 });
    await page.mouse.up();
    const v = await page.evaluate(() => [0, 1, 2, 3].map((i) => window.genvolve.core.x.gv_cc_val(1, i)));
    ok(v[0] > 80 && v[3] < 20 && v[1] >= v[3], `CC LANE drawn by dragging (${v.join(' ')})`);
    await page.click('#ccon');
    ok(await page.evaluate(() => window.genvolve.core.x.gv_cc_on(1) === 1), 'SEND turns the CC lane on');
    await page.click('#ccon');
    await page.click('#ccclear');
    ok(await page.evaluate(() => window.genvolve.core.x.gv_cc_val(1, 0) === -1), 'CLEAR takes the values off');
    await page.selectOption('#lanesel', 'vel');
    // SCALE ONLY: every row in the scale; CHORD TONES: a click lands on a chord note
    await page.selectOption('#rolllock', 'scale');
    await page.waitForTimeout(150);
    const rows = await page.$$eval('#rollgrid .pkey', (k) => k.map((e) => +e.textContent.trim().split(/\s+/).pop()));
    ok(await page.evaluate((r) => r.every((n) => window.genvolve.core.x.gv_in_scale(n)), rows), `SCALE ONLY: ${rows.length} rows, all in the scale`);
    await page.selectOption('#rolllock', 'chord');
    await page.waitForTimeout(150);
    const r2 = await page.$$eval('#rollgrid .pkey', (k) => k.map((e) => ({ n: +e.textContent.trim().split(/\s+/).pop(), ct: e.classList.contains('ct') })));
    const k = r2.findIndex((r) => !r.ct);
    await page.evaluate(() => { const x = window.genvolve.core.x; if (x.gv_step_on(1, 9)) x.gv_toggle(1, 9); });
    await page.locator('#rollgrid .prow').nth(k).locator('.pc').nth(9).click();
    const put = await page.evaluate(() => [window.genvolve.core.x.gv_step_on(1, 9), window.genvolve.core.x.gv_step_note(1, 9), window.genvolve.core.x.gv_chord_tone(window.genvolve.core.x.gv_step_note(1, 9))]);
    ok(put[0] && put[2] && put[1] !== r2[k].n, `CHORD TONES: a click on ${r2[k].n} writes chord note ${put[1]}`);
    await page.click('#undo');
    await page.selectOption('#rolllock', 'all');
  } else ok(false, 'piano roll shown for T2');

  // VARY tab: A/B flips keep each version; MUTATE; AUTO FILL (PERFORM)
  await page.keyboard.press('v');
  const a0 = await page.evaluate(() => window.genvolve.core.save());
  await page.click('#abB');
  await page.evaluate(() => window.genvolve.core.x.gv_toggle(0, 7));
  const b0 = await page.evaluate(() => window.genvolve.core.save());
  await page.click('#abA');
  const backA = await page.evaluate(() => window.genvolve.core.save());
  await page.click('#abB');
  const backB = await page.evaluate(() => window.genvolve.core.save());
  ok(b0 !== a0 && backA === a0 && backB === b0, 'A/B: B is a copy to change, flipping keeps both');
  ok(await page.waitForFunction(() => document.getElementById('abB').classList.contains('cur'), null, { timeout: 2000 }).then(() => true, () => false), 'B shown as playing');
  await page.click('#abA');
  await page.fill('#mutamt', '50');
  await page.click('#mutgo');
  ok(await page.evaluate(() => window.genvolve.core.save()) !== a0, 'MUTATE changes the pattern');
  await page.click('#undo');
  ok(await page.evaluate(() => window.genvolve.core.save()) === a0, 'and UNDO takes it back');
  await page.keyboard.press('p');
  await page.selectOption('#afevery', '4');
  ok(await page.evaluate(() => window.genvolve.core.x.gv_auto_fill()) === 4, 'AUTO FILL every 4 bars');
  await page.selectOption('#afevery', '0');
  await page.keyboard.press('v');
  await page.selectOption('#mphto', '0');
  await page.click('#mphgo');
  ok(await page.waitForFunction(() => document.getElementById('mphgo').textContent === 'STOP', null, { timeout: 2000 }).then(() => true, () => false)
    && await page.evaluate(() => window.genvolve.core.x.gv_morph_left(0) === 4), 'MORPH to scene 1 starts (STOP shown)');
  await page.click('#mphgo');
  ok(await page.evaluate(() => window.genvolve.core.x.gv_morph_left(0) === 0), 'and STOP stops it');
  const before3 = await page.evaluate(() => window.genvolve.core.save());
  await page.click('#crgo');
  ok(await page.evaluate((b) => window.genvolve.core.save() !== b && /T3 ANSWERS T2/.test(document.getElementById('msg').textContent), before3), 'WRITE THE ANSWER: T3 answers T2');
  await page.click('#undo');
  await page.selectOption('#grtmpl', '7');
  await page.selectOption('#grwho', 'all');
  await page.click('#grgo');
  ok(await page.evaluate((b) => window.genvolve.core.save() !== b, before3) && /DRUNK ON EVERY TRACK/.test(await page.$eval('#msg', (e) => e.textContent)), 'GROOVE: DRUNK on every track');
  await page.click('#undo');
  await page.keyboard.press('n');

  // one screen, in tabs: on a laptop-sized window the page does not scroll
  // on any tab, and the tab is kept across a reload
  await page.setViewportSize({ width: 1280, height: 760 });
  await page.keyboard.press('2');
  await page.waitForTimeout(200);
  for (const k of ['e', 't', 'v', 'p', 'a', 's', 'm']) {
    await page.keyboard.press(k);
    await page.waitForTimeout(80);
    const f = await page.evaluate(() => [document.body.dataset.view, document.documentElement.scrollHeight <= innerHeight && document.documentElement.scrollWidth <= innerWidth]);
    ok(f[1], `the page fits a 1280x760 window on the ${f[0]} tab`);
  }
  ok(await page.locator('.card[data-tab=mod]').isVisible() && !(await page.locator('.card[data-tab=song]').isVisible()), 'MOD tab shows only the MOD card');
  await page.click('#tabs [data-view=song]');
  await page.reload();
  await page.waitForFunction(() => window.genvolve);
  ok(await page.$eval('body', (b) => b.dataset.view) === 'song' && await page.locator('.card[data-tab=song]').isVisible(), 'the tab is kept across a reload');
  await page.keyboard.press('e');
  await page.waitForTimeout(150);
  ok(await page.locator('#roll').isVisible() || await page.locator('#drums').isVisible(), 'E: the piano roll (or drum lanes) again');

  // PER TRACK: T1 to another port; its notes go there, the rest stay on MIDI OUT
  await page.click('#setupbtn');
  await page.click('#portsbtn');
  await page.locator('#portlist select').nth(0).selectOption('Other synth');
  await page.click('#pclose');
  const routed = await page.evaluate(async () => {
    const g = window.genvolve, x = g.core.x;
    window.__sent0 = []; window.__sent.length = 0;
    for (let i = 0; i < 16; i++) if (!x.gv_step_on(0, i)) x.gv_toggle(0, i);
    g.clock.setMode('internal');
    g.clock.togglePlay(performance.now());
    await new Promise((r) => setTimeout(r, 1200));
    g.clock.togglePlay(performance.now());
    const ch0 = x.gv_channel(0);
    const on = (l) => l.filter((d) => (d[0] & 0xF0) === 0x90 && d[2]);
    const a = on(window.__sent0), b = on(window.__sent.map((e) => e.d));
    g.clock.setMode('ableton');
    return { other: a.length, otherOk: a.every((d) => (d[0] & 15) === ch0), main: b.length, mainNoT1: b.every((d) => (d[0] & 15) !== ch0) };
  });
  ok(routed.other > 0 && routed.otherOk, `T1's notes go to Other synth (${routed.other})`);
  ok(routed.mainNoT1, `and not to MIDI OUT, which keeps the rest (${routed.main})`);
  await page.click('#setupbtn');
  await page.click('#portsbtn');
  await page.click('#pallmain');
  await page.click('#pclose');

  // HISTORY: click the third change back to undo all three
  const hist0 = await page.evaluate(() => window.genvolve.core.save());
  for (const i of [3, 5, 7]) await page.locator('.trow').nth(1).locator('.cell').nth(i).click();
  await page.click('#histbtn');
  const items = await page.$$eval('#history button.undo', (b) => b.map((e) => e.textContent));
  ok(items.length >= 3 && /^1\. GRID/.test(items[0]), `HISTORY lists the changes (${items.slice(0, 3).join(' | ')})`);
  await page.locator('#history button.undo').nth(2).click();
  ok(await page.evaluate((b) => window.genvolve.core.save() === b, hist0), 'clicking the third goes back to before all three');
  ok(await page.$$eval('#history button.redo', (b) => b.length) === 3, 'and they wait as redos');
  await page.locator('#history button.redo').first().click();
  await page.mouse.click(5, 300);
  ok(await page.$eval('#history', (e) => e.hidden), 'a click elsewhere closes it');

  // LIBRARY: save two sets with moods, filter, open one
  await page.click('#libbtn');
  const libA = await page.evaluate(() => window.genvolve.core.save());
  await page.fill('#lname', 'night drive');
  await page.click('#lmoods .chip:has-text("DARK")');
  await page.click('#lsave');
  await page.waitForFunction(() => document.querySelectorAll('#lgrid .libcard').length === 1);
  await page.evaluate(() => window.genvolve.core.x.gv_toggle(2, 2));
  await page.fill('#lname', 'morning');
  await page.click('#lmoods .chip:has-text("BRIGHT")');
  await page.click('#lsave');
  await page.waitForFunction(() => document.querySelectorAll('#lgrid .libcard').length === 2);
  await page.click('#lfilter .chip:has-text("DARK")');
  const shownLib = await page.$$eval('#lgrid .libcard b', (b) => b.map((e) => e.textContent));
  ok(shownLib.join() === 'NIGHT DRIVE', `LIBRARY: the DARK filter shows one set (${shownLib})`);
  await page.click('#lgrid .libcard .go');
  await page.waitForFunction((a) => window.genvolve.core.save() === a, libA, { timeout: 3000 }).catch(() => {});
  ok(await page.evaluate((a) => window.genvolve.core.save() === a, libA), 'OPEN brings that set back');
  ok(await page.$eval('#lgrid canvas', (c) => c.width === 256), 'cards have a picture of the grid');
  await page.click('#lclose');

  // SEED: the same word rebuilds the same set (NEW SET twice, or Enter)
  await page.fill('#seed', 'heron');
  await page.click('#newstyle'); await page.click('#newstyle');
  const s1 = await page.evaluate(() => window.genvolve.core.save());
  await page.fill('#seed', 'otter');
  await page.press('#seed', 'Enter');
  const s2 = await page.evaluate(() => window.genvolve.core.save());
  await page.fill('#seed', 'HERON');
  await page.click('#newstyle'); await page.click('#newstyle');
  const s3 = await page.evaluate(() => window.genvolve.core.save());
  ok(s1 === s3 && s1 !== s2, 'SEED: heron, otter, heron again gives the first set back');
  ok(await page.$$eval('#seeds option', (o) => o.map((e) => e.value).join()) === 'HERON,OTTER', 'recent seeds offered');

  // SHARE: a link with the whole set opens it in another browser; theirs is kept
  await page.click('#filebtn');
  await page.click('#sharebtn');
  await page.waitForFunction(() => document.getElementById('sharelink').value.includes('#set='));
  const link = await page.$eval('#sharelink', (e) => e.value);
  const mine = await page.evaluate(() => window.genvolve.core.save());
  await page.click('#sclose');
  const ctx2 = await browser.newContext({ viewport: { width: 1500, height: 1000 } });
  const p2 = await ctx2.newPage();
  const errs2 = [];
  p2.on('pageerror', (e) => errs2.push(e.message));
  await p2.addInitScript(fakeMidi);
  await p2.addInitScript(() => { if (!sessionStorage.getItem('s')) { sessionStorage.setItem('s', '1'); localStorage.setItem('genvolve.pat', 'seq4h 1\nbpm 91\n'); localStorage.setItem('genvolve.seenHelp', '1'); } });
  await p2.goto(link);
  await p2.waitForFunction(() => window.genvolve);
  const got = await p2.evaluate(() => ({ save: window.genvolve.core.save(), hash: location.hash, kept: localStorage.getItem('genvolve.pat.unsafe') }));
  ok(got.save === mine, `SHARE link opens the same set (${link.length} characters)`);
  ok(got.hash === '' && /bpm 91/.test(got.kept || ''), 'the link is taken off the address, their own set kept for ?restore');
  ok(errs2.length === 0, `no errors opening a shared link ${errs2.join(' | ')}`);
  await ctx2.close();

  // PHONE: a touch screen 412 wide: the page does not scroll sideways, the
  // grid and piano roll do; a tap switches a step; bigger buttons
  const { devices } = require('playwright');
  const ctx3 = await browser.newContext({ ...devices['Pixel 7'] });
  const p3 = await ctx3.newPage();
  const errs3 = [];
  p3.on('pageerror', (e) => errs3.push(e.message));
  await p3.addInitScript(fakeMidi);
  await p3.addInitScript(() => localStorage.setItem('genvolve.seenHelp', '1'));
  await p3.goto(url);
  await p3.waitForFunction(() => window.genvolve);
  const lay = await p3.evaluate(() => {
    const g = document.getElementById('grid'), r = document.getElementById('roll');
    return { page: document.documentElement.scrollWidth - innerWidth, grid: g.scrollWidth > g.clientWidth + 100, roll: r.hidden || r.scrollWidth > r.clientWidth + 100,
      btn: document.querySelector('.tlabel button').getBoundingClientRect().height, info: document.getElementById('info').textContent };
  });
  ok(lay.page <= 1 && lay.grid && lay.roll, `phone: the page fits the width, the grid and roll scroll sideways (${JSON.stringify(lay)})`);
  ok(lay.btn >= 28 && /^Tap /.test(lay.info), 'phone: track buttons big enough to tap, the info box says tap');
  const tapWas = await p3.evaluate(() => window.genvolve.core.x.gv_step_on(5, 2));
  await p3.tap('#grid .trow:nth-child(6) .cell >> nth=2');
  ok(await p3.evaluate((b) => window.genvolve.core.x.gv_step_on(5, 2) !== b, tapWas), 'phone: a tap switches a step');
  await p3.evaluate(() => { document.getElementById('grid').scrollLeft = 600; });
  const stuck = await p3.evaluate(() => document.querySelector('#grid .tlabel').getBoundingClientRect().left);
  ok(stuck >= 0 && stuck < 20, `phone: track names stay put while the steps scroll (${stuck})`);
  ok(errs3.length === 0, `no errors on a phone ${errs3.join(' | ')}`);
  await ctx3.close();

  ok(/^BUILD \d\d \w{3} \d{4} \d\d:\d\d \w+$|^BUILD LOCAL$/.test(await page.$eval('#build', (e) => e.textContent)), 'build stamp in the header');
  ok(errors.length === 0, `no page errors ${errors.join(' | ')}`);
  await browser.close();
  server.close();
  console.log(fails ? `${fails} failed` : 'all passed');
  process.exit(fails ? 1 : 0);
})();
