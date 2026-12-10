// phone_load_check.js: load a backup into the phone web app the way a person does (Song tab, "Load a backup
// file…", then "Replace everything" twice) in headless Chromium, and check the app took in its pads and catches.
//   node tools/phone_load_check.js <web app folder> backup.json
// Prints what the app shows, and exits 1 if its pads or stars don't match the file.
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
    pads: PADS.map((x) => ({ clipId: x.clipId || null, fx: x.fx || null, name: x.clipId && clipById(x.clipId) ? clipById(x.clipId).name : null })),
    clips: clips.map((c) => ({ id: c.id, stars: c.stars || 0, saved: !!c.saved })),
  }));
  server.close(); await b.close();

  const fp = JSON.parse(bk.data['music-director-pads'] || '[]'), fc = JSON.parse(bk.data['music-director-clips'] || '[]');
  let bad = 0;
  console.log('the app said: ' + (msg.split('\n').find((l) => l.startsWith('Backup from')) || msg.split('\n')[0]));
  got.pads.forEach((x, i) => {
    const want = fp[i] || {};
    const ok = (x.clipId || null) === (want.clipId || null) && JSON.stringify(x.fx || null) === JSON.stringify(want.fx || null);
    if (!ok) bad++;
    if (x.clipId || !ok) console.log((ok ? 'ok    ' : 'FAIL  ') + 'pad ' + (i + 1) + ': ' + (x.name || '(empty)') + (x.fx ? ' ' + JSON.stringify(x.fx) : ''));
  });
  const stars = got.clips.filter((c, i) => !fc[i] || c.id !== fc[i].id || c.stars !== (fc[i].stars || 0));
  if (stars.length) bad++;
  console.log((stars.length ? 'FAIL  ' : 'ok    ') + got.clips.length + ' catches, stars as in the file (' + got.clips.filter((c) => c.stars).map((c) => c.stars).join(' ') + ')');
  console.log((errs.length ? 'note  ' : 'ok    ') + 'page errors: ' + (errs.length ? errs.join(' | ') : 'none'));
  process.exit(bad ? 1 : 0);
})().catch((e) => { console.error(e); server.close(); process.exit(2); });
