// cell_check.js: do a list of cell edits (the Song tab's grid, js/31-song-edit.js) in the phone web app itself, and
// check md-core made the same song (tools/cell_run.c with the same list).
//   node tools/cell_check.js <web app folder> backup.json ops.json md-core-result.json
// The web app loads backup.json as a person does, then for each edit picks the cells (CELLSEL, as tapping them does)
// and presses the button the edit names (Delete, Add the pad, the swap list, Make a turnaround, Undo). Catch copies
// made by either side get new random ids, so those are numbered in the order they first appear before comparing.
// Exits 1 if the sections or the song line differ. Page errors are listed (the web app's own) but don't fail it.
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

// snap ids that aren't in the original backup, numbered in the order they appear
function plainIds(text, orig) {
  const map = new Map();
  return text.replace(/snap[0-9a-z]+/g, (id) => {
    if (orig.includes('"' + id + '"') || orig.includes('\\"' + id + '\\"')) return id;
    if (!map.has(id)) map.set(id, 'NEW' + (map.size + 1));
    return map.get(id);
  });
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
  for (const op of ops) {
    const said = await p.evaluate((op) => {
      if (op.op === 'keep') { clips[op.clip].keep[op.lane] = op.on; return 'keep ' + op.lane + ' on catch ' + op.clip + ': ' + (op.on ? 'on' : 'off'); }
      SONG.cur = op.sec; CELLSEL.clear(); CELL_SEC = op.sec;
      const rows = cellRows();
      for (const [bar, r] of op.picks || []) if (r >= 0 && r < rows.length) CELLSEL.add(bar + '|' + rows[r][0]);
      songEditCtl();
      const box = document.querySelector('#cellCtl'), btns = [...box.querySelectorAll('button')];
      const press = (pre) => { const x = btns.find((y) => y.textContent.startsWith(pre)); if (!x) return 'no button'; if (x.disabled) return 'disabled'; x.click(); return 'pressed'; };
      let r;
      if (op.op === 'delete') r = press('Delete');
      else if (op.op === 'add') r = press('Add the pad');
      else if (op.op === 'turn') r = press('↩ Make a turnaround') === 'pressed' ? 'made' : press('No turnaround') === 'pressed' ? 'taken off' : 'disabled';
      else if (op.op === 'undo') r = press('↶');
      else if (op.op === 'swap') { const s = box.querySelector('select.cellswap'); if (!s || s.disabled || !s.querySelector('option[value="' + op.pad + '"]')) r = 'disabled'; else { s.value = String(op.pad); s.dispatchEvent(new Event('change')); r = 'swapped'; } }
      return op.op + ' ' + op.sec + ': ' + r;
    }, op);
    console.log('      phone: ' + said);
  }
  const song = await p.evaluate(() => JSON.stringify(SONG));
  server.close(); await b.close();

  const orig = fs.readFileSync(file, 'utf8');
  const have = JSON.parse(plainIds(song, orig)), want = JSON.parse(plainIds(JSON.parse(fs.readFileSync(mine, 'utf8')).data['music-director-song2'], orig));
  let bad = 0;
  for (const k of new Set([...Object.keys(have.sections), ...Object.keys(want.sections)])) {
    const a = JSON.stringify(have.sections[k]), c = JSON.stringify(want.sections[k]);
    if (a === c) { console.log('ok    section ' + k + ': ' + have.sections[k].bars.length + ' bars, ' + have.sections[k].bars.reduce((n, x) => n + x.length, 0) + ' cells, ' + Object.keys(have.sections[k].clips || {}).length + ' catch copies, the same'); continue; }
    bad++;
    let i = 0; while (i < a.length && a[i] === c[i]) i++;
    console.log('FAIL  section ' + k + ' differs at ' + i + ':\n      phone:   ' + (a || '').slice(Math.max(0, i - 120), i + 160) + '\n      md-core: ' + (c || '').slice(Math.max(0, i - 120), i + 160));
  }
  const okOrder = JSON.stringify(have.order) === JSON.stringify(want.order);
  if (!okOrder) bad++;
  console.log((okOrder ? 'ok    ' : 'FAIL  ') + 'song line ' + have.order.join('') + (okOrder ? '' : ' (md-core: ' + want.order.join('') + ')'));
  console.log((errs.length ? 'note  ' : 'ok    ') + 'page errors: ' + (errs.length ? errs.join(' | ') : 'none'));
  process.exit(bad ? 1 : 0);
})().catch((e) => { console.error(e); server.close(); process.exit(2); });
