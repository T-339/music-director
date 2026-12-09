// 31-song-edit.js: edit a recorded section pad by pad, not just bar by bar.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.
//
// The Song tab grid has one column per bar and one row per pad that played. Tap a block (one pad in one bar) to pick
// it; tap more to pick several, tap an empty spot in a row to pick that too, or tap a row's name underneath to pick
// all of it. Then: delete them, add that row's pad into picked empty bars (its loop carries on where it left off),
// swap them for another pad (same timing), or make those bars turnarounds. Every change can be undone.

const CELLSEL = new Set();   // 'bar|rowKey'
let CELL_SEC = null, SONG_UNDO = null;
const rowKeyOf = (x) => x.dm ? 'dm' : x.clipId + '|' + (x.lane || '');
function cellRows() { return songRows(curSec().bars); }
function songCellTap(b, i) {
  if (REC.on) return;
  const rows = cellRows(); if (i < 0 || i >= rows.length) return;
  if (CELL_SEC !== SONG.cur) { CELLSEL.clear(); CELL_SEC = SONG.cur; }
  const k = b + '|' + rows[i][0]; if (CELLSEL.has(k)) CELLSEL.delete(k); else CELLSEL.add(k);
  songSel = -1; songDirty = true;
}
function songEditKey(span, rk) {
  span.classList.add('pick'); span.setAttribute('role', 'button'); span.tabIndex = 0; span.title = 'Pick this whole row';
  const go = () => {
    if (REC.on) return; if (CELL_SEC !== SONG.cur) { CELLSEL.clear(); CELL_SEC = SONG.cur; }
    const bars = curSec().bars, keys = bars.map((bar, b) => bar.some((x) => rowKeyOf(x) === rk) ? b + '|' + rk : null).filter(Boolean);
    const all = keys.every((k) => CELLSEL.has(k)); for (const k of keys) all ? CELLSEL.delete(k) : CELLSEL.add(k); songDirty = true;
  };
  span.addEventListener('click', go); span.addEventListener('keydown', (e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); go(); } });
}
function songEditDraw(g, rows, bars, CW, RH, TOP) {
  if (CELL_SEC !== SONG.cur) { CELLSEL.clear(); CELL_SEC = SONG.cur; }
  rows.forEach(([rk], i) => bars.forEach((bar, b) => {
    const x = bar.find((y) => rowKeyOf(y) === rk), X = b * CW, Y = TOP + i * RH;
    if (x && x.turn) { g.fillStyle = '#0a0d1b'; g.font = "700 12px 'Chakra Petch', sans-serif"; g.fillText('↩', X + 9, Y + 17); }
    if (CELLSEL.has(b + '|' + rk)) { g.strokeStyle = '#ffffff'; g.lineWidth = 2; g.setLineDash(x ? [] : [3, 3]); g.strokeRect(X + 2, Y + 2, CW - 4, RH - 4); g.setLineDash([]); }
  }));
}
// the picked cells, split into ones with something in and empty ones
function picked() {
  const sec = curSec(), rows = new Map(cellRows()), full = [], empty = [];
  for (const k of CELLSEL) {
    const i = k.indexOf('|'), b = +k.slice(0, i), rk = k.slice(i + 1), bar = sec.bars[b]; if (!bar || !rows.has(rk)) continue;
    const x = bar.find((y) => rowKeyOf(y) === rk); (x ? full : empty).push({ b, rk, x, row: rows.get(rk) });
  }
  return { sec, full, empty };
}
function songEdit(fn, msg) {
  const sec = curSec(); SONG_UNDO = { k: SONG.cur, bars: JSON.parse(JSON.stringify(sec.bars)), clips: JSON.parse(JSON.stringify(sec.clips || {})) };
  fn(sec); CELLSEL.clear(); saveSong(); songDirty = true; if (msg) flash(msg);
}
// where a row's loop would be in bar b, carrying on from its nearest neighbour in that row
function carryOff(sec, rk, b, len) {
  for (let d = 1; d < sec.bars.length; d++) {
    for (const bb of [b - d, b + d]) { const x = sec.bars[bb] && sec.bars[bb].find((y) => rowKeyOf(y) === rk); if (x && !x.dm) return ((x.off + 16 * (b - bb)) % len + len) % len; }
  }
  return 0;
}
function songEditCtl() {
  const box = $('#cellCtl'); box.textContent = '';
  const { sec, full, empty } = picked(), nf = full.length, ne = empty.length;
  const mk = (label, fn, opts) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (opts && opts.cls ? ' ' + opts.cls : ''); b.textContent = label; if (opts && opts.disabled) b.disabled = true; b.addEventListener('click', fn); box.appendChild(b); return b; };
  if (!nf && !ne) {
    const n = document.createElement('span'); n.className = 'note'; n.textContent = sec.bars.length ? 'Tap a block in the grid (or a name under it) to pick it, to delete, swap or change it.' : ''; box.appendChild(n);
    if (SONG_UNDO && SONG_UNDO.k === SONG.cur) mk('↶ Undo the last change', undoSongEdit);
    return;
  }
  const what = (n) => n + ' block' + (n > 1 ? 's' : '');
  const title = document.createElement('span'); title.className = 'note'; title.textContent = 'Picked: ' + [nf ? what(nf) : '', ne ? ne + ' empty' : ''].filter(Boolean).join(', ') + '.'; box.appendChild(title);
  mk('Delete ' + (nf ? what(nf) : ''), () => songEdit((s) => { for (const p of full) s.bars[p.b] = s.bars[p.b].filter((y) => y !== p.x); }, 'Deleted ' + what(nf)), { disabled: !nf, cls: 'danger' });
  mk('Add the pad to ' + (ne ? ne + ' empty bar' + (ne > 1 ? 's' : '') : 'empty bars'), () => songEdit((s) => {
    for (const p of empty) {
      const tpl = s.bars.flat().find((y) => rowKeyOf(y) === p.rk); if (!tpl) continue;
      const nx = JSON.parse(JSON.stringify(tpl)); delete nx.turn;
      if (!nx.dm) { const c = secClip(s, nx.clipId); nx.off = c ? carryOff(s, p.rk, p.b, loopOf(c).len) : 0; }
      s.bars[p.b].push(nx);
    }
  }, 'Added to ' + ne + ' bar' + (ne > 1 ? 's' : '')), { disabled: !ne });
  // swap for another pad
  const swappable = full.filter((p) => !p.x.dm);
  const sel = document.createElement('select'); sel.className = 'cellswap'; sel.setAttribute('aria-label', 'Swap the picked blocks for');
  const o0 = document.createElement('option'); o0.value = ''; o0.textContent = 'Swap for a pad…'; sel.appendChild(o0);
  PADS.forEach((pd, i) => { const c = pd.clipId && clipById(pd.clipId); if (!c) return; const o = document.createElement('option'); o.value = i; o.textContent = 'Pad ' + (i + 1) + ': ' + c.name + (pd.lane ? ' · ' + LAYER_NAMES[pd.lane] : ''); sel.appendChild(o); });
  sel.disabled = !swappable.length; box.appendChild(sel);
  sel.addEventListener('change', () => {
    if (sel.value === '') return; const i = +sel.value, pd = PADS[i], c = clipById(pd.clipId); if (!c) return;
    songEdit((s) => {
      const lanes = pd.lane ? [pd.lane] : Object.keys(c.layers).filter((l) => c.keep[l]), id = snapClip(c, lanes, s), len = loopOf(c).len;
      for (const p of swappable) {
        const nx = { pad: i, fx: pd.fx ? Object.assign({}, pd.fx) : null, snd: pd.snd ? Object.assign({}, pd.snd) : null, clipId: id, src: c.id, lane: pd.lane || null, off: ((p.x.off || 0) % len + len) % len };
        if (p.x.turn) nx.turn = true;
        s.bars[p.b] = s.bars[p.b].map((y) => y === p.x ? nx : y);
      }
    }, 'Swapped ' + what(swappable.length) + ' for pad ' + (i + 1));
  });
  const turnable = full.filter((p) => !p.x.dm), allTurn = turnable.length && turnable.every((p) => p.x.turn);
  mk(allTurn ? 'No turnaround' : '↩ Make a turnaround', () => songEdit((s) => { for (const p of turnable) { if (allTurn) delete p.x.turn; else p.x.turn = true; } }, allTurn ? 'Back to the recording' : 'Those bars play a turnaround'), { disabled: !turnable.length });
  mk('Clear the picks', () => { CELLSEL.clear(); songDirty = true; });
  if (SONG_UNDO && SONG_UNDO.k === SONG.cur) mk('↶ Undo the last change', undoSongEdit);
}
function undoSongEdit() {
  const u = SONG_UNDO; if (!u || !SONG.sections[u.k]) return;
  SONG.sections[u.k].bars = u.bars; SONG.sections[u.k].clips = u.clips; SONG_UNDO = null; CELLSEL.clear(); saveSong(); songDirty = true; flash('Change undone');
}
