// fit_check.js: make pads fit other pads (js/21-fit.js) in the phone web app itself, and check md-core did the same
// (tools/fit_run.c with the same list).
//   node tools/fit_check.js <web app folder> backup.json ops.json md-core-result.json
// The web app loads backup.json as a person does, then for each step does what the fitting sheet's buttons do: picks the
// pad to fit to (openFit, fitChooseRef), changes options (FIT.opt, then fitApply), keeps it (fitEnd) or puts the original
// back (putOriginalBack). The shelf and the pads it saves are compared with md-core's backup. Fitted catches get new ids
// and times on each side, so those are numbered in the order they first appear before comparing. Exits 1 if they differ.
const { chromium } = require('playwright');
const fs = require('fs'), http = require('http'), path = require('path');
const [root, file, opsFile, mine] = process.argv.slice(2);
const ops = JSON.parse(fs.readFileSync(opsFile, 'utf8'));
const types = { '.js': 'text/javascript', '.css': 'text/css', '.json': 'application/json', '.html': 'text/html', '.svg': 'image/svg+xml', '.png': 'image/png' };
const server = http.createServer((q, r) => {
  let u = decodeURIComponent(q.url.split('?')[0]); if (u === '/') u = '/index.html';
  const f = path.join(root, u);
  fs.readFile(f, (e, d) => { if (e) { r.writeHead(404); r.end(); return; } r.writeHead(200, { 'Content-Type': types[path.extname(f)] || 'application/octet-stream' }); r.end(d); });
}).listen(0);

// new catches' ids numbered in the order they appear, and their times left out
function plain(clipsText, padsText, orig) {
  const map = new Map(), id = (x) => { if (x == null || orig.has(String(x))) return x; if (!map.has(String(x))) map.set(String(x), 'NEW' + (map.size + 1)); return map.get(String(x)); };
  const clips = JSON.parse(clipsText).map((c) => { const o = Object.assign({}, c); if (!orig.has(String(c.id))) o.made = 'TIME'; for (const k of ['id', 'fitFrom', 'fitTo']) if (k in o) o[k] = id(o[k]); return o; });
  const pads = JSON.parse(padsText).map((p) => Object.assign({}, p, { clipId: id(p.clipId) }));
  return { clips, pads };
}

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
  await p.locator('#expBackupMsg button:has-text("Replace everything")').click(); await p.waitForTimeout(200);
  await Promise.all([p.waitForNavigation(), p.locator('#expBackupMsg button:has-text("Sure")').click()]);
  await p.waitForTimeout(1200);
  const origIds = new Set(await p.evaluate(() => clips.map((c) => String(c.id))));
  for (const op of ops) {
    const said = await p.evaluate((op) => {
      const rep = () => { const r = FIT.report; return r ? '      ' + r.moved + ' of ' + r.notes + ' notes moved; picks' + (r.picks ? ' ' + r.picks.join(' ') : '') : ''; };
      if (op.op === 'fit') { openFit(op.pad); fitChooseRef(op.ref); return 'fit pad ' + (op.pad + 1) + ' to pad ' + (op.ref + 1) + ': ' + JSON.stringify(FIT.opt) + '\n' + rep(); }
      if (op.op === 'set') {
        for (const k of ['len', 'notes', 'oct', 'tone', 'inst']) if (k in op) FIT.opt[k] = op[k];
        if (op.hearing) FIT.hearing = op.hearing;
        fitApply(); renderFit();
        return 'set: ' + JSON.stringify(FIT.opt) + ' hearing ' + FIT.hearing + '\n' + rep();
      }
      if (op.op === 'end') { const before = PADS.map((q) => q.clipId); fitEnd(!!op.keep, op.where || 'here'); const at = PADS.findIndex((q, k) => q.clipId !== before[k]); return 'end (' + (op.keep ? op.where || 'here' : 'cancel') + '): on pad ' + (op.keep ? at + 1 : 0); }
      if (op.op === 'original') return 'original back on pad ' + (op.pad + 1) + ': ' + putOriginalBack(op.pad);
      return 'unknown ' + op.op;
    }, op);
    console.log('      phone: ' + said);
  }
  const got = await p.evaluate(() => { saveClips(); savePads(); return { clips: localStorage.getItem('music-director-clips'), pads: localStorage.getItem('music-director-pads') }; });
  server.close(); await b.close();

  const data = JSON.parse(fs.readFileSync(mine, 'utf8')).data;
  const have = plain(got.clips, got.pads, origIds), want = plain(data['music-director-clips'], data['music-director-pads'], origIds);
  let bad = 0;
  const cmp = (what, a, c) => {
    a = JSON.stringify(a); c = JSON.stringify(c);
    if (a === c) { console.log('ok    ' + what + ': the same'); return; }
    bad++;
    let i = 0; while (i < a.length && a[i] === c[i]) i++;
    console.log('FAIL  ' + what + ' differs at ' + i + ':\n      phone:   ' + a.slice(Math.max(0, i - 160), i + 160) + '\n      md-core: ' + c.slice(Math.max(0, i - 160), i + 160));
  };
  console.log('      shelf: ' + have.clips.length + ' catches (md-core ' + want.clips.length + '), ' + have.clips.filter((c) => String(c.id).startsWith('NEW')).length + ' fitted here');
  for (let k = 0; k < Math.max(have.clips.length, want.clips.length); k++) cmp('catch ' + k + ' (' + ((have.clips[k] || want.clips[k]).name) + ')', have.clips[k], want.clips[k]);
  cmp('pads', have.pads, want.pads);
  console.log((errs.length ? 'note  ' : 'ok    ') + 'page errors: ' + (errs.length ? errs.join(' | ') : 'none'));
  process.exit(bad ? 1 : 0);
})().catch((e) => { console.error(e); server.close(); process.exit(2); });
