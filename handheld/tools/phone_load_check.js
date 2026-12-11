// phone_load_check.js: load a backup into the phone web app the way a person does (Song tab, "Load a backup
// file…", then "Replace everything" twice) in headless Chromium, and check the app took in its pads, catches and
// sections, and that each section plays.
//   node tools/phone_load_check.js <web app folder> backup.json
// Prints what the app shows, and exits 1 if its pads (catch, settings, turnaround), its catches (stars, kept
// layers) or its song don't match the file.
const { chromium } = require('playwright');
const fs = require('fs'), http = require('http'), path = require('path');
const [root, file] = process.argv.slice(2);
const bk = JSON.parse(fs.readFileSync(file, 'utf8'));
const types = { '.js': 'text/javascript', '.css': 'text/css', '.json': 'application/json', '.html': 'text/html', '.svg': 'image/svg+xml', '.png': 'image/png' };
const server = http.createServer((q, r) => {
  let u = decodeURIComponent(q.url.split('?')[0]); if (u === '/') u = '/index.html';
  const f = path.join(root, u);
  fs.readFile(f, (e, d) => { if (e) { r.writeHead(404); r.end(); return; } r.writeHead(200, { 'Content-Type': types[path.extname(f)] || 'application/octet-stream' }); r.end(d); });
}).listen(0);

(async () => {
  const port = server.address().port, b = await chromium.launch();
  const p = await b.newPage({ viewport: { width: 390, height: 844 } });
  const errs = []; p.on('pageerror', (e) => errs.push(e.message));
  await p.goto('http://127.0.0.1:' + port + '/');
  await p.waitForTimeout(800);
  await p.evaluate(() => showTab('song'));
  await p.waitForTimeout(300);
  await p.setInputFiles('#expBackup input[type=file]', file);
  await p.waitForTimeout(500);
  const go = p.locator('#expBackupMsg button:has-text("Replace everything")');
  await go.click(); await p.waitForTimeout(200);
  const msg = await p.locator('#expBackupMsg').innerText();
  await Promise.all([p.waitForNavigation(), p.locator('#expBackupMsg button:has-text("Sure")').click()]);
  await p.waitForTimeout(1200);
  const got = await p.evaluate(() => ({
    pads: PADS.map((x) => ({ clipId: x.clipId || null, fx: x.fx || null, turn: x.turn, name: x.clipId && clipById(x.clipId) ? clipById(x.clipId).name : null })),
    clips: clips.map((c) => ({ id: c.id, stars: c.stars || 0, saved: !!c.saved, keep: c.keep })),
    song: JSON.stringify(SONG),
    band: { inten: st.inten, brain: brainOn(), feel: feel(), mix: st.mix },   // what the Band screen saves (Build 5.1)
  }));
  // each section: chosen and drawn on the Song tab, then played for a moment
  const played = [];
  for (const s of Object.keys(JSON.parse(got.song).sections).sort()) {
    const r = await p.evaluate((s) => { stopSong(); SONG.cur = s; drawSong(); const l = SONG.sections[s].bars.map((_, b) => ({ sec: s, bar: b })); if (l.length) playList(l, false, 'section'); return { on: SP.on, n: SP.list.length, empty: !l.length }; }, s);
    await p.waitForTimeout(700);
    played.push(s + (r.empty ? ' is empty' : r.on ? ' plays (' + r.n + ' bars)' : ' did not play'));
    if (!r.on && !r.empty) errs.push('section ' + s + ' did not play');
  }
  server.close(); await b.close();

  const fp = JSON.parse(bk.data['music-director-pads'] || '[]'), fc = JSON.parse(bk.data['music-director-clips'] || '[]');
  let bad = 0;
  console.log('the app said: ' + (msg.split('\n').find((l) => l.startsWith('Backup from')) || msg.split('\n')[0]));
  got.pads.forEach((x, i) => {
    const want = fp[i] || {};
    const turn = want.turn === true ? 'end' : want.turn || false;
    const ok = (x.clipId || null) === (want.clipId || null) && JSON.stringify(x.fx || null) === JSON.stringify(want.fx || null) && x.turn === turn;
    if (!ok) bad++;
    if (x.clipId || !ok) console.log((ok ? 'ok    ' : 'FAIL  ') + 'pad ' + (i + 1) + ': ' + (x.name || '(empty)') + (x.turn ? ' (turnaround ' + x.turn + ')' : '') + (x.fx ? ' ' + JSON.stringify(x.fx) : ''));
  });
  const stars = got.clips.filter((c, i) => !fc[i] || c.id !== fc[i].id || c.stars !== (fc[i].stars || 0) || !!c.saved !== !!fc[i].saved || JSON.stringify(c.keep) !== JSON.stringify(fc[i].keep));
  if (stars.length) bad++;
  console.log((stars.length ? 'FAIL  ' : 'ok    ') + got.clips.length + ' catches, stars, kept layers and saved marks as in the file (' + got.clips.filter((c) => c.stars).map((c) => c.stars).join(' ') + ')');
  const fs2 = bk.data['music-director-song2'];
  if (fs2) {
    const want = JSON.parse(fs2), have = JSON.parse(got.song);
    const okSong = JSON.stringify(have.sections) === JSON.stringify(want.sections) && JSON.stringify(have.order) === JSON.stringify(want.order);
    if (!okSong) bad++;
    console.log((okSong ? 'ok    ' : 'FAIL  ') + 'sections ' + Object.keys(have.sections).sort().map((k) => k + ' ' + have.sections[k].bars.length + ' bars').join(', ') + ', song line ' + have.order.join('') + (got.song === fs2 ? ' (exactly as in the file)' : ''));
    console.log('      ' + played.join(', '));
  }
  {   // the band's settings: energy, band brain, feel and levels, as the file has them
    const fs = JSON.parse(bk.data['music-director'] || '{}'), g = got.band;
    const ff = Object.assign({ groove: 'laid', swing: 0.12, human: 0.6, fills: 0.5 }, fs.feel || {});
    const okBand = (fs.inten === undefined || g.inten === fs.inten) && g.brain === (fs.brain !== false) &&
      ['groove', 'swing', 'human', 'fills'].every((k) => g.feel[k] === ff[k]) && Object.keys(fs.mix || {}).every((k) => g.mix[k] === fs.mix[k]);
    if (!okBand) bad++;
    console.log((okBand ? 'ok    ' : 'FAIL  ') + 'band: energy ' + g.inten + ', brain ' + (g.brain ? 'on' : 'off') + ', ' + g.feel.groove + ' (swing ' + g.feel.swing + '), feel ' + g.feel.human +
      ', fills ' + g.feel.fills + ', levels ' + Object.keys(g.mix).map((k) => k + ' ' + g.mix[k]).join(' '));
  }
  console.log((errs.length ? 'note  ' : 'ok    ') + 'page errors: ' + (errs.length ? errs.join(' | ') : 'none'));
  process.exit(bad ? 1 : 0);
})().catch((e) => { console.error(e); server.close(); process.exit(2); });
