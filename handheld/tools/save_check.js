// save_check.js: what a backup saved on the handheld changed, next to the backup it came from.
//   node tools/save_check.js original.json saved.json
// Lists every part that differs: the backup's time, each part of data, each pad, each catch's fields.
// Exits 1 if anything changed that the handheld doesn't change (anything but pads, stars and saved marks, and
// sections recorded on the handheld: bars, takes and catch copies added on the end, the song line and the chosen section).
const fs = require('fs');
const [a, b] = process.argv.slice(2).map((f) => JSON.parse(fs.readFileSync(f, 'utf8')));
const same = (x, y) => JSON.stringify(x) === JSON.stringify(y);
let odd = 0;
const say = (s) => console.log(s);

for (const k of ['app', 'format']) if (a[k] !== b[k]) { say(k + ' changed: ' + a[k] + ' -> ' + b[k]); odd++; }
say('saved: ' + a.saved + ' -> ' + b.saved + ' (' + ((Date.parse(b.saved) - Date.parse(a.saved)) / 1000) + ' s later)');
const keys = new Set([...Object.keys(a.data), ...Object.keys(b.data)]);
for (const k of keys) {
  if (a.data[k] === b.data[k]) continue;
  if (k === 'music-director-pads') {
    const pa = JSON.parse(a.data[k] || '[]'), pb = JSON.parse(b.data[k] || '[]');
    pb.forEach((p, i) => {
      if (same(p, pa[i])) return;
      const from = pa.findIndex((q) => same(q, p));
      const fromId = pa.findIndex((q) => q && p && q.clipId === p.clipId && q.lane === p.lane && same(q.snd, p.snd) && q.turn === p.turn);
      const what = from >= 0 ? 'was pad ' + (from + 1) : fromId >= 0 ? 'was pad ' + (fromId + 1) + ', settings changed: ' + JSON.stringify(pa[fromId].fx) + ' -> ' + JSON.stringify(p.fx) : 'new: ' + JSON.stringify(p);
      say('pad ' + (i + 1) + ': ' + what);
      if (from < 0 && fromId < 0) odd++;
    });
    if (pb.length < pa.length) { say('pads list shorter: ' + pa.length + ' -> ' + pb.length); odd++; }
  } else if (k === 'music-director-clips') {
    const ca = JSON.parse(a.data[k]), cb = JSON.parse(b.data[k]);
    if (ca.length !== cb.length) { say('catches: ' + ca.length + ' -> ' + cb.length); odd++; }
    cb.forEach((c, i) => {
      const o = ca[i];
      const diff = Object.keys({ ...o, ...c }).filter((f) => !same(o[f], c[f]));
      if (!diff.length) return;
      say('catch ' + (i + 1) + ' "' + c.name + '": ' + diff.map((f) => f + ' ' + JSON.stringify(o[f]) + ' -> ' + JSON.stringify(c[f])).join(', '));
      if (diff.some((f) => f !== 'stars' && f !== 'saved')) odd++;
    });
  } else if (k === 'music-director-song2') {
    const sa = JSON.parse(a.data[k] || '{"sections":{},"order":[]}'), sb = JSON.parse(b.data[k]);
    for (const f of Object.keys({ ...sa, ...sb })) {
      if (f === 'sections' || f === 'order' || f === 'cur') continue;
      if (!same(sa[f], sb[f])) { say('song: ' + f + ' changed'); odd++; }
    }
    if (!same(sb.order.slice(0, sa.order.length), sa.order)) { say('song line changed: ' + sa.order.join('') + ' -> ' + sb.order.join('')); odd++; }
    else if (sb.order.length > sa.order.length) say('song line: ' + sa.order.join('') + ' -> ' + sb.order.join(''));
    if (sa.cur !== sb.cur) say('section chosen: ' + sa.cur + ' -> ' + sb.cur);
    for (const s of Object.keys({ ...sa.sections, ...sb.sections })) {
      const x = sa.sections[s] || { bars: [], takes: [] }, y = sb.sections[s];
      if (!y) { say('section ' + s + ' gone'); odd++; continue; }
      if (same(x, y)) continue;
      const keptBars = same(y.bars.slice(0, x.bars.length), x.bars), keptTakes = same(y.takes.slice(0, x.takes.length), x.takes);
      const keptClips = Object.keys(x.clips || {}).every((c) => same(x.clips[c], (y.clips || {})[c]));
      const newClips = Object.keys(y.clips || {}).filter((c) => !(x.clips || {})[c]);
      const newBars = y.bars.slice(x.bars.length);
      const okNew = newBars.every((bar) => bar.every((e) => e.dm || (y.clips && y.clips[e.clipId] && y.clips[e.clipId].snap && e.src != null)));
      say('section ' + s + ': ' + x.bars.length + ' -> ' + y.bars.length + ' bars, takes ' + JSON.stringify(x.takes) + ' -> ' + JSON.stringify(y.takes) + ', ' + newClips.length + ' new catch copies');
      if (!keptBars || !keptTakes || !keptClips || !okNew) { say('  but ' + [!keptBars && 'old bars changed', !keptTakes && 'old takes changed', !keptClips && 'old catch copies changed', !okNew && 'new bars point at missing copies'].filter(Boolean).join(', ')); odd++; }
    }
  } else { say(k + ' changed'); odd++; }
}
say(odd ? odd + ' change(s) the handheld should not make' : 'only pads, stars, saved marks and recorded sections changed');
process.exit(odd ? 1 : 0);
