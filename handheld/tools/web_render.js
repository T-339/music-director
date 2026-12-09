// web_render.js: render score files with the web app's own sound code, for comparing with md-core.
//   node tools/web_render.js out_dir score1.txt score2.txt ...
// Writes out_dir/<score name>.wav (32-bit float stereo). Needs Playwright with Chromium.
const { chromium } = require('playwright');
const fs = require('fs');
const path = require('path');

function wavFloat(l, r, rate) {
  const n = l.length, data = Buffer.alloc(n * 8), h = Buffer.alloc(44);
  for (let i = 0; i < n; i++) { data.writeFloatLE(l[i], i * 8); data.writeFloatLE(r[i], i * 8 + 4); }
  h.write('RIFF', 0); h.writeUInt32LE(36 + data.length, 4); h.write('WAVEfmt ', 8);
  h.writeUInt32LE(16, 16); h.writeUInt16LE(3, 20); h.writeUInt16LE(2, 22); h.writeUInt32LE(rate, 24);
  h.writeUInt32LE(rate * 8, 28); h.writeUInt16LE(8, 32); h.writeUInt16LE(32, 34); h.write('data', 36); h.writeUInt32LE(data.length, 40);
  return Buffer.concat([h, data]);
}

(async () => {
  const [outDir, ...scores] = process.argv.slice(2);
  if (!outDir || !scores.length) { console.error('usage: node web_render.js out_dir score.txt...'); process.exit(2); }
  fs.mkdirSync(outDir, { recursive: true });
  const browser = await chromium.launch();
  const page = await browser.newPage();
  const errors = [];
  page.on('pageerror', (e) => errors.push(String(e)));
  await page.goto('file://' + path.join(__dirname, 'web_harness.html'));
  for (const s of scores) {
    const txt = fs.readFileSync(s, 'utf8');
    const res = await page.evaluate(([t]) => window.renderScore(t, 44100), [txt]);
    const dec = (b64) => { const b = Buffer.from(b64, 'base64'); return new Float32Array(b.buffer, b.byteOffset, b.length / 4); };
    const name = path.basename(s).replace(/\.txt$/, '.wav');
    fs.writeFileSync(path.join(outDir, name), wavFloat(dec(res.l), dec(res.r), res.rate));
  }
  await browser.close();
  if (errors.length) { console.error('page errors:', errors); process.exit(1); }
})();
