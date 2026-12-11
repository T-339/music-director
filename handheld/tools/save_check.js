// save_check.js: what a backup saved on the handheld changed, next to the backup it came from.
//   node tools/save_check.js original.json saved.json
// Lists every part that differs: the backup's time, each part of data, each pad, each catch's fields.
// Exits 1 if anything changed that the handheld doesn't change (anything but pads, stars, saved marks and kept
// layers, turnarounds, and the song: sections recorded on the handheld (bars, takes and catch copies added on
// the end), takes undone, bars repeated or deleted, single cells deleted, added, swapped or made turnarounds,
// sections cleared or made empty, the song line and the chosen section), and new catches made on the handheld (Fit
// and Compose: added to the front of the shelf, as the phone does) and the pads they go on, and the band's energy,
// band brain, feel and mixer levels in the phone's settings (Build 5.1). Catches are matched by id.
const fs = require('fs');
const [a, b] = process.argv.slice(2).map((f) => JSON.parse(fs.readFileSync(f, 'utf8')));
const same = (x, y) => JSON.stringify(x) === JSON.stringify(y);
const clipIds = new Set(JSON.parse(b.data['music-director-clips'] || '[]').map((c) => c.id));
const oldIds = new Set(JSON.parse(a.data['music-director-clips'] || '[]').map((c) => c.id));
// a pad given a catch made on the handheld: a fitted one (Fit's keep: its own fx and snd) or a composition
const madeHere = (p) => p && p.clipId && clipIds.has(p.clipId) && !oldIds.has(p.clipId);
// a pad filled (assignPad) or emptied on the handheld, as savePads writes it
const padShape = (p) => p && same(Object.keys(p), ['clipId', 'lane', 'fx', 'snd', 'turn']) && p.lane === null && p.fx === null && p.snd === null &&
  (p.turn === false || p.turn === 'end' || p.turn === 'every') && (p.clipId === null || clipIds.has(p.clipId));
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
      const fromId = pa.findIndex((q) => q && p && q.clipId === p.clipId && q.lane === p.lane && same(q.snd, p.snd) && (q.clipId !== null || i === pa.indexOf(q)));
      const fresh = from < 0 && fromId < 0 && (padShape(p) || madeHere(p));
      const changed = (q) => [!same(q.fx, p.fx) && 'settings ' + JSON.stringify(q.fx) + ' -> ' + JSON.stringify(p.fx), !same(q.turn, p.turn) && 'turnaround ' + JSON.stringify(q.turn) + ' -> ' + JSON.stringify(p.turn)].filter(Boolean).join(', ');
      const what = from >= 0 ? 'was pad ' + (from + 1) : fromId >= 0 ? 'was pad ' + (fromId + 1) + ', changed: ' + changed(pa[fromId]) :
        fresh ? (p.clipId === null ? 'emptied' : madeHere(p) ? 'a catch made on the handheld put on it (' + p.clipId + ')' : 'a catch put on it: ' + JSON.stringify(p)) : 'new: ' + JSON.stringify(p);
      say('pad ' + (i + 1) + ': ' + what);
      if (from < 0 && fromId < 0 && !fresh) odd++;
    });
    if (pb.length < pa.length) { say('pads list shorter: ' + pa.length + ' -> ' + pb.length); odd++; }
  } else if (k === 'music-director-clips') {
    const ca = JSON.parse(a.data[k]), cb = JSON.parse(b.data[k]);
    const byId = new Map(ca.map((c) => [c.id, c]));
    if (ca.length !== cb.length) say('catches: ' + ca.length + ' -> ' + cb.length);
    ca.forEach((c) => { if (!cb.some((x) => x.id === c.id)) { say('catch "' + c.name + '" gone'); odd++; } });
    const firstOld = cb.findIndex((c) => byId.has(c.id));
    cb.forEach((c, i) => {
      const o = byId.get(c.id);
      if (!o) {   // made on the handheld: on the front of the shelf, with what a catch has
        const shape = c.id && c.name && c.layers && typeof c.layers === 'object' && c.bars > 0 && c.made > 0 && c.saved === true;
        say('catch ' + (i + 1) + ' "' + c.name + '": new, made on the handheld' + (c.fitFrom ? ' (fitted from ' + c.fitFrom + ')' : ''));
        if (!shape || (firstOld >= 0 && i > firstOld)) { say('  but ' + (!shape ? 'it is missing parts a catch has' : 'it is not on the front of the shelf')); odd++; }
        return;
      }
      const diff = Object.keys({ ...o, ...c }).filter((f) => !same(o[f], c[f]));
      if (!diff.length) return;
      say('catch ' + (i + 1) + ' "' + c.name + '": ' + diff.map((f) => f + ' ' + JSON.stringify(o[f]) + ' -> ' + JSON.stringify(c[f])).join(', '));
      const keepOk = !diff.includes('keep') || (c.keep && Object.keys(c.keep).every((k) => same(c.keep[k], (o.keep || {})[k]) || (typeof c.keep[k] === 'boolean' && c.layers && c.layers[k])));
      if (diff.some((f) => f !== 'stars' && f !== 'saved' && f !== 'keep') || !keepOk) odd++;
    });
  } else if (k === 'music-director-song2') {
    const sa = JSON.parse(a.data[k] || '{"sections":{},"order":[]}'), sb = JSON.parse(b.data[k]);
    for (const f of Object.keys({ ...sa, ...sb })) {
      if (f === 'sections' || f === 'order' || f === 'cur') continue;
      if (!same(sa[f], sb[f])) { say('song: ' + f + ' changed'); odd++; }
    }
    if (!same(sb.order, sa.order)) {
      say('song line: ' + sa.order.join('') + ' -> ' + sb.order.join(''));
      if (!sb.order.every((k) => typeof k === 'string' && sb.sections[k])) { say('  but it names a section that is not there'); odd++; }
    }
    if (sa.cur !== sb.cur) say('section chosen: ' + sa.cur + ' -> ' + sb.cur);
    for (const s of Object.keys({ ...sa.sections, ...sb.sections })) {
      const x = sa.sections[s] || { bars: [], takes: [] }, y = sb.sections[s];
      x.takes = x.takes || [];
      if (!y) { say('section ' + s + ' gone'); odd++; continue; }
      if (same(x, y)) continue;
      // what the Song tab does to a section: takes recorded (new bars on the end, pointing at the section's own
      // copies of catches), takes undone, bars repeated or deleted, cells edited (js/31-song-edit.js), the section
      // cleared. So every bar now is one it had (as it was) or a new or edited one whose pads all point at the section's
      // own copies of catches, every take is a bar in it, and its old copies of catches stay.
      const oldBars = new Set(x.bars.map((bar) => JSON.stringify(bar)));
      const newBars = y.bars.filter((bar) => !oldBars.has(JSON.stringify(bar)));
      const okNew = newBars.every((bar) => bar.every((e) => e.dm || (y.clips && y.clips[e.clipId] && y.clips[e.clipId].snap && e.src != null)));
      const okTakes = Array.isArray(y.takes) && y.takes.every((t, i) => Number.isInteger(t) && t >= 0 && t <= y.bars.length && y.takes.indexOf(t) === i);
      const keptClips = Object.keys(x.clips || {}).every((c) => same(x.clips[c], (y.clips || {})[c]));
      const newClips = Object.keys(y.clips || {}).filter((c) => !(x.clips || {})[c]);
      say('section ' + s + ': ' + x.bars.length + ' -> ' + y.bars.length + ' bars (' + newBars.length + ' new or edited), takes ' + JSON.stringify(x.takes) + ' -> ' + JSON.stringify(y.takes) + ', ' + newClips.length + ' new catch copies');
      if (!okTakes || !keptClips || !okNew) { say('  but ' + [!okTakes && 'takes that are not bars', !keptClips && 'old catch copies changed', !okNew && 'new bars point at missing copies'].filter(Boolean).join(', ')); odd++; }
    }
  } else if (k === 'music-director') {
    // the phone's settings (st): the Band screen saves the energy, the band brain, the feel and the mixer levels
    // (Build 5.1); everything else stays as it was, in its place
    const sa = JSON.parse(a.data[k] || '{}'), sb = JSON.parse(b.data[k] || '{}');
    const band = new Set(['inten', 'brain', 'feel', 'mix']), unit = (v) => typeof v === 'number' && v >= 0 && v <= 1;
    const ka = Object.keys(sa).filter((x) => !band.has(x)), kb = Object.keys(sb).filter((x) => !band.has(x));
    if (ka.join() !== kb.join()) { say('settings: other keys added, gone or moved'); odd++; }
    for (const f of ka) if (!same(sa[f], sb[f])) { say('settings: ' + f + ' changed'); odd++; }
    if (sa.inten !== sb.inten) { say('band energy: ' + sa.inten + ' -> ' + sb.inten); if (!unit(sb.inten)) odd++; }
    if (sa.brain !== sb.brain) { say('band brain: ' + sa.brain + ' -> ' + sb.brain); if (typeof sb.brain !== 'boolean') odd++; }
    const fa = sa.feel || {}, fb = sb.feel || {};
    for (const f of Object.keys({ ...fa, ...fb })) {
      if (same(fa[f], fb[f])) continue;
      say('band feel ' + f + ': ' + fa[f] + ' -> ' + fb[f]);
      if (f === 'groove' ? !['straight', 'laid', 'push', 'swung', 'shuffle'].includes(fb[f]) : !['swing', 'human', 'fills'].includes(f) || !unit(fb[f])) odd++;
    }
    const ma = sa.mix || {}, mb = sb.mix || {};
    for (const f of Object.keys({ ...ma, ...mb })) {
      if (same(ma[f], mb[f])) continue;
      say('band level ' + f + ': ' + ma[f] + ' -> ' + mb[f]);
      if (!['drums', 'bass', 'pad', 'arp', 'guitar', 'lead', 'rise', 'acoustic'].includes(f) || !unit(mb[f])) odd++;
    }
  } else { say(k + ' changed'); odd++; }
}
say(odd ? odd + ' change(s) the handheld should not make' : 'only pads, stars, saved marks, kept layers, the song and the band settings changed');
process.exit(odd ? 1 : 0);
