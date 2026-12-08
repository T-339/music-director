// 16-editor.js: The note editor: step sequencer, d-pad and dial, follow and scroll.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- stage 2: the note editor (zoomable, finger-friendly)
const ED = { clip: null, lane: null, sel: null, snap: true, undo: [], redo: [], hearAll: false, lo: 24, hi: 100, vx0: 0, vsteps: 64, vy0: 0, vrows: 18, lineSnap: 4, tape: false, pos: 0, page: 0, follow: true, scroll: true, scrolling: false, drum: 'kick', lastM: null };
const PL = 0.3; // where the play line sits across the field when it scrolls
const DROWS = [['crash', 'Crash'], ['hatO', 'Open hat'], ['hat', 'Hat'], ['tom52', 'Tom high'], ['tom48', 'Tom'], ['tom44', 'Tom low'], ['tom40', 'Floor tom'], ['snare', 'Snare'], ['kick', 'Kick']];
const TEMPLATE = { bass: { kind: 'bass' }, pad: { kind: 'pad' }, arp: { kind: 'arp' }, guitar: { kind: 'pc', mute: false }, acoustic: { kind: 'pluck' }, lead: { kind: 'mel', inst: 'synth' }, rise: { kind: 'mel', inst: 'synth' } };
const RULER = 40, GUT = 52;
const edCv = $('#edCv'), eg = edCv.getContext('2d');
const coarse = window.matchMedia && window.matchMedia('(pointer: coarse)').matches;
function edShift() { return st.key - ED.clip.key; }
function edEvents() { return ED.clip.layers[ED.lane]; }
function edTotal() { return ED.clip.bars * 16; }
function edRows() { return ED.lane === 'drums' ? DROWS.length : ED.hi - ED.lo + 1; }
function drumRow(e) { if (e.kind === 'hat') return e.open ? 'hatO' : 'hat'; if (e.kind === 'tom') { const opts = [52, 48, 44, 40]; let b = 52, bd = 99; for (const o of opts) if (Math.abs(o - e.m) < bd) { bd = Math.abs(o - e.m); b = o; } return 'tom' + b; } return e.kind; }
function inScale(m) { const pcs = MODES[ED.clip.scale].map((x) => (st.key + x) % 12); return pcs.includes(((m % 12) + 12) % 12); }
function snapPitch(m) { if (!ED.snap || ED.lane === 'drums') return m; for (let d = 0; d < 7; d++) { if (inScale(m + d)) return m + d; if (inScale(m - d)) return m - d; } return m; }
function clampView() {
  const total = edTotal(), rows = edRows();
  const m = Math.max(1, Math.min(8, total * 0.06));
  ED.vsteps = clamp(ED.vsteps, 4, total + m * 2);
  if (ED.tape || ED.scrolling) ED.vx0 = clamp(ED.vx0, -PL * ED.vsteps, total - PL * ED.vsteps); else ED.vx0 = clamp(ED.vx0, -m, total + m - ED.vsteps);
  ED.vrows = clamp(ED.vrows, Math.min(6, rows), rows); ED.vy0 = clamp(ED.vy0, 0, rows - ED.vrows);
}
// frame the notes: on a phone start at 2 bars wide and about 13 rows tall so notes are fingertip sized
function edFit(whole) {
  const total = edTotal(), rows = edRows();
  if (ED.lane === 'drums') { ED.vy0 = 0; ED.vrows = rows; }
  else {
    const sh = edShift(); let lo = 999, hi = -999; for (const e of edEvents()) { lo = Math.min(lo, e.m + sh); hi = Math.max(hi, e.m + sh); }
    if (lo > hi) { lo = 55; hi = 67; }
    const want = Math.max(12, hi - lo + 4);
    const mid = (lo + hi) / 2; ED.vrows = want; ED.vy0 = Math.round((ED.hi - mid) - want / 2);
  }
  const L = loopOf(ED.clip);
  if (whole) { ED.vx0 = 0; ED.vsteps = total; }
  else { ED.vsteps = coarse ? Math.min(total, 16) : Math.min(total, 64); ED.vx0 = L.st0 - Math.max(1, ED.vsteps * 0.06); }
  clampView();
}
function fitLoopX() { const L = loopOf(ED.clip), pad = Math.max(1, L.len * 0.08); ED.vsteps = L.len + pad * 2; ED.vx0 = L.st0 - pad; clampView(); }
function edGeom() {
  const r = edCv.getBoundingClientRect(), dpr = Math.min(window.devicePixelRatio || 1, 2);
  if (edCv.width !== Math.round(r.width * dpr) || edCv.height !== Math.round(r.height * dpr)) { edCv.width = Math.round(r.width * dpr); edCv.height = Math.round(r.height * dpr); }
  const total = edTotal(), rows = edRows(), cw = (r.width - GUT) / ED.vsteps, rh = (r.height - RULER) / ED.vrows;
  return { r, dpr, gut: GUT, total, rows, cw, rh, sx: (s0) => GUT + (s0 - ED.vx0) * cw, ry: (row) => RULER + (row - ED.vy0) * rh };
}
function rowOfEvent(e) { if (ED.lane === 'drums') return DROWS.findIndex((d) => d[0] === drumRow(e)); return ED.hi - (e.m + edShift()); }
function beatLabel(s0) { const bar = Math.floor(s0 / 16) + 1, beat = Math.floor((s0 % 16) / 4) + 1; return bar + (beat > 1 ? '.' + beat : ''); }
function edPlayPos() { if (live.clip === ED.clip && !live.hold) { const p = livePos(); if (p != null) { const L = loopOf(ED.clip); return p >= L.st0 + L.len ? L.st0 + (p - L.st0) % L.len : p; } } return ED.pos; }
function edFollow() {
  // while playing with Follow on, the notes scroll under a fixed play line; otherwise the picture shows one bar
  ED.vsteps = 16;
  ED.scrolling = !!(ED.scroll && ED.follow && live.clip === ED.clip && playing && !live.hold);
  if (ED.scrolling) { const p = edPlayPos(); if (p != null) { ED.vx0 = p - PL * 16; return; } ED.scrolling = false; }
  ED.vx0 = (ED.page || 0) * 16; return; if (lp && lp.active && (lp.mode === 'move' || lp.mode === 'len')) return; ED.vx0 = edPlayPos() - PL * ED.vsteps; }
function drawEditor() {
  if (!ED.clip || $('#editor').hidden) return;
  edFollow(); clampView();
  const G0 = edGeom(), { r, dpr, gut, total, rows, cw, rh, sx, ry } = G0, W = r.width, H = r.height;
  eg.setTransform(dpr, 0, 0, dpr, 0, 0); eg.fillStyle = '#0a0d1b'; eg.fillRect(0, 0, W, H);
  const labels = [];
  eg.save(); eg.beginPath(); eg.rect(gut, RULER, W - gut, H - RULER); eg.clip();
  const r0 = Math.floor(ED.vy0), r1 = Math.min(rows - 1, Math.ceil(ED.vy0 + ED.vrows));
  for (let i = r0; i <= r1; i++) {
    let fill = i % 2 ? '#0d1124' : '#0b0f20', label = '', dim = false;
    if (ED.lane === 'drums') label = DROWS[i][1];
    else { const m = ED.hi - i, pc = ((m % 12) + 12) % 12; if (inScale(m)) fill = pc === st.key % 12 ? '#1d2550' : '#151c3c'; else dim = true; label = NOTE[pc] + (Math.floor(m / 12) - 1); }
    const y = ry(i); eg.fillStyle = fill; eg.fillRect(gut, y, W, rh);
    if (rh >= 9) labels.push([label, y + rh / 2, dim, i % 2]);
  }
  const s0 = Math.floor(ED.vx0), s1 = Math.ceil(ED.vx0 + ED.vsteps);
  for (let k = s0; k <= s1; k++) { eg.fillStyle = k % 16 === 0 ? 'rgba(255,255,255,.3)' : k % 4 === 0 ? 'rgba(255,255,255,.11)' : 'rgba(255,255,255,.04)'; if (cw > 3 || k % 4 === 0) eg.fillRect(sx(k), RULER, 1, H); }
  const L = loopOf(ED.clip);
  eg.fillStyle = '#060812'; if (sx(0) > gut) eg.fillRect(gut, RULER, sx(0) - gut, H); if (sx(total) < W) eg.fillRect(sx(total), RULER, W, H);
  eg.fillStyle = 'rgba(5,7,16,.6)';
  if (L.st0 > 0) eg.fillRect(gut, RULER, Math.max(0, sx(L.st0) - gut), H);
  if (L.st0 + L.len < total) eg.fillRect(sx(L.st0 + L.len), RULER, W, H);
  const col = LCOL[ED.lane], showPh = ED.tape || (live.clip === ED.clip && playing), phNow = showPh ? edPlayPos() : null;
  for (const e of edEvents()) {
    const row = rowOfEvent(e); if (row < r0 - 1 || row > r1 + 1) continue;
    const len = ED.lane === 'drums' ? 1 : e.d, x = sx(e.rel), w = Math.max(6, len * cw - 2), y = ry(row) + 2, h = Math.max(4, rh - 4);
    if (x > W || x + w < gut) continue;
    const lit = phNow != null && phNow >= e.rel && phNow < e.rel + len;
    eg.globalAlpha = lit ? 1 : 0.45 + 0.55 * clamp(e.v, 0, 1); eg.fillStyle = lit ? '#ffffff' : col;
    if (lit) { eg.shadowColor = col; eg.shadowBlur = 14; }
    if (eg.roundRect) { eg.beginPath(); eg.roundRect(x, y, w, h, Math.min(5, h / 3)); eg.fill(); } else eg.fillRect(x, y, w, h);
    eg.globalAlpha = 1; eg.shadowBlur = 0;
    if (ED.lane !== 'drums' && !inScale(e.m + edShift())) { eg.fillStyle = '#ff4d73'; eg.fillRect(x, y, 4, h); }
    if (e === ED.sel) { eg.strokeStyle = '#ffffff'; eg.lineWidth = 2.5; eg.strokeRect(x - 1, y - 1, w + 2, h + 2); if (ED.lane !== 'drums' && w > 24) { eg.fillStyle = 'rgba(255,255,255,.85)'; eg.fillRect(x + w - 5, y + h * 0.25, 2, h * 0.5); } }
  }
  // loop boundary lines through the grid
  for (const [pos, c] of [[L.st0, '#35e6ff'], [L.st0 + L.len, '#ff8a1f']]) { const x = sx(pos); if (x >= gut - 1 && x <= W + 1) { eg.fillStyle = c; eg.fillRect(x - 1.5, RULER, 3, H); } }
  if (phNow != null) { const x = sx(phNow); if (x >= gut - 1 && x <= W) { eg.fillStyle = 'rgba(255,255,255,.18)'; eg.fillRect(x - 5, RULER, 10, H); eg.fillStyle = '#ffffff'; eg.fillRect(x - 1, RULER, 2.5, H); } }
  eg.restore();
  eg.save(); eg.beginPath(); eg.rect(0, RULER, gut, H - RULER); eg.clip(); eg.fillStyle = '#0b0e1e'; eg.fillRect(0, RULER, gut, H);
  eg.font = Math.min(13, rh * 0.62) + "px 'IBM Plex Mono', monospace"; eg.textBaseline = 'middle';
  for (const [lab, y, dim] of labels) { eg.fillStyle = dim ? '#4a5278' : '#aab3d6'; eg.fillText(lab, 6, y); }
  eg.restore();
  // ruler with bar numbers and the two loop handles
  eg.fillStyle = '#141a36'; eg.fillRect(0, 0, W, RULER); eg.fillStyle = '#2b3358'; eg.fillRect(0, RULER - 1, W, 1);
  eg.fillStyle = 'rgba(53,230,255,.16)'; const lx0 = Math.max(gut, sx(L.st0)), lx1 = Math.min(W, sx(L.st0 + L.len)); if (lx1 > lx0) eg.fillRect(lx0, 0, lx1 - lx0, RULER);
  eg.textBaseline = 'middle';
  for (let k = Math.floor(s0 / 4) * 4; k <= s1; k += 4) {
    const x = sx(k); if (x < gut - 2) continue;
    if (k % 16 === 0) { const LL = loopOf(ED.clip), hx = [sx(LL.st0), sx(LL.st0 + LL.len)].some(h => h > x - 14 && h < x + 16) ? 18 : 4; eg.fillStyle = '#e6e9f5'; eg.font = "700 14px 'Chakra Petch', sans-serif"; eg.fillText(String(k / 16 + 1), x + hx, 13); eg.fillStyle = 'rgba(230,233,245,.55)'; eg.font = "500 11px 'IBM Plex Mono', monospace"; eg.fillText(ED.clip.chords[k / 16] || '', x + hx, 30); eg.fillStyle = 'rgba(255,255,255,.45)'; eg.fillRect(x, 0, 1, RULER); }
    else if (cw * 4 > 26) { eg.fillStyle = 'rgba(230,233,245,.4)'; eg.font = "500 10px 'IBM Plex Mono', monospace"; eg.fillText('.' + ((k % 16) / 4 + 1), x + 3, 13); eg.fillStyle = 'rgba(255,255,255,.15)'; eg.fillRect(x, RULER - 10, 1, 10); }
  }
  for (const [pos, c, lab] of [[L.st0, '#35e6ff', 'START'], [L.st0 + L.len, '#ff8a1f', 'END']]) {
    const x = sx(pos); if (x < gut - 12 || x > W + 12) continue;
    eg.fillStyle = c; eg.beginPath(); eg.moveTo(x, RULER); eg.lineTo(x - 11, RULER - 14); eg.lineTo(x - 11, 4); eg.lineTo(x + 11, 4); eg.lineTo(x + 11, RULER - 14); eg.closePath(); eg.fill();
    eg.fillStyle = '#04141a'; eg.font = "700 8.5px 'Chakra Petch', sans-serif"; eg.textAlign = 'center'; eg.fillText(lab === 'START' ? 'S' : 'E', x, 15); eg.textAlign = 'left';
  }
  if (phNow != null) { const x = sx(phNow); if (x >= gut && x <= W) { eg.fillStyle = '#ffffff'; eg.beginPath(); eg.moveTo(x - 7, RULER - 12); eg.lineTo(x + 7, RULER - 12); eg.lineTo(x, RULER); eg.closePath(); eg.fill(); } }
  eg.fillStyle = '#0a0d1b'; eg.fillRect(0, 0, gut, RULER); eg.fillStyle = '#9aa3c2'; eg.font = "600 11px 'Chakra Petch', sans-serif"; eg.fillText('Bar', 8, 13); eg.fillText('Chord', 8, 30);
  eg.fillStyle = '#2b3358'; eg.fillRect(gut - 1, 0, 1, H);
  updateLoopInputs();
}
// ---------- hit tests
function edHit(px, py) {
  const { gut, cw, rh, total, rows, sx, ry } = edGeom();
  if (px < gut || py < RULER) return { step: -1, row: -1, ev: null };
  const stepF = ED.vx0 + (px - gut) / cw, step = Math.floor(stepF), row = Math.floor(ED.vy0 + (py - RULER) / rh);
  if (step < 0 || step >= total || row < 0 || row >= rows) return { step: -1, row: -1, ev: null };
  // direct hit first, then the nearest note within a fingertip's reach
  let ev = null, best = coarse ? 18 : 8;
  for (const e of edEvents()) {
    const rr = rowOfEvent(e), len = ED.lane === 'drums' ? 1 : Math.max(1, e.d), x0 = sx(e.rel), x1 = sx(e.rel + len), y0 = ry(rr), y1 = y0 + rh;
    const dx = px < x0 ? x0 - px : px > x1 ? px - x1 : 0, dy = py < y0 ? y0 - py : py > y1 ? py - y1 : 0, d = Math.hypot(dx, dy);
    if (d === 0) { ev = e; best = -1; break; }
    if (d < best) { best = d; ev = e; }
  }
  return { step, row, ev, stepF };
}
function loopHandleAt(px, py) {
  const { sx } = edGeom(), L = loopOf(ED.clip), reach = coarse ? 22 : 12;
  const ds = Math.abs(px - sx(L.st0)), de = Math.abs(px - sx(L.st0 + L.len));
  if (py < RULER + 4) { if (ds < reach && ds <= de) return 'start'; if (de < reach) return 'end'; }
  else { const h = edHit(px, py); if (h && h.ev) return null; if (ds < 8 && ds <= de) return 'start'; if (de < 8) return 'end'; }
  return null;
}
// ---------- editing helpers
function pushUndo() { ED.undo.push(JSON.stringify(edEvents())); if (ED.undo.length > 60) ED.undo.shift(); ED.redo = []; }
function clipSnap(c) { return JSON.stringify({ all: true, layers: c.layers, bars: c.bars, chords: c.chords, loopStart: c.loopStart, loopLen: c.loopLen }); }
function pushUndoAll() { ED.undo.push(clipSnap(ED.clip)); if (ED.undo.length > 60) ED.undo.shift(); ED.redo = []; }
function restore(json) { const sel = ED.sel ? edEvents().indexOf(ED.sel) : -1; const o = JSON.parse(json); if (o && o.all) { Object.assign(ED.clip, { layers: o.layers, bars: o.bars, chords: o.chords, loopStart: o.loopStart, loopLen: o.loopLen }); ED.sel = null; clampView(); renderShelf(); commit(); return; } ED.clip.layers[ED.lane] = o; ED.sel = sel >= 0 ? edEvents()[sel] || null : null; commit(); }
function commit() { saveClips(); drawEditor(); renderEdTools(); }
function audition(e) { if (!ac) buildGraph(); if (ac.state === 'suspended') ac.resume(); playClipEvent(e, ac.currentTime + 0.02, isDrum(e) ? 0 : edShift()); }
function setRowOnEvent(e, row) {
  if (ED.lane === 'drums') { const k = DROWS[row][0]; if (k.startsWith('tom')) { e.kind = 'tom'; e.m = +k.slice(3); delete e.open; } else if (k === 'hatO') { e.kind = 'hat'; e.open = true; } else { e.kind = k; if (k === 'hat') e.open = false; } return; }
  e.m = snapPitch(ED.hi - row) - edShift();
}
function setLoop(startStep, endStep, keepLen) {
  const c = ED.clip, total = edTotal();
  let a = clamp(Math.round(startStep), 0, total - 1), b = clamp(Math.round(endStep), 1, total);
  if (b - a < 4) { if (keepLen === 'start') b = Math.min(total, a + 4); else a = Math.max(0, b - 4); }
  c.loopStart = a; c.loopLen = b - a; saveClips(); padsDirty = true;
}
function isAll(j) { return j.startsWith('{"all":true'); }
function edUndo() { if (!ED.undo.length) return; const top = ED.undo.pop(); ED.redo.push(isAll(top) ? clipSnap(ED.clip) : JSON.stringify(edEvents())); restore(top); }
function edRedo() { if (!ED.redo.length) return; const top = ED.redo.pop(); ED.undo.push(isAll(top) ? clipSnap(ED.clip) : JSON.stringify(edEvents())); restore(top); }
function placeEditor(where) { const ed = $('#editor'), slot = $(where === 'pads' ? '#padEditSlot' : '#capEditSlot'); if (ed.parentNode !== slot) slot.appendChild(ed); ED.where = where; }
function openEditor(c, lane, quiet, where) {
  placeEditor(where === 'pads' ? 'pads' : 'capture');
  ED.clip = c; ED.lane = lane && c.layers[lane] ? lane : (Object.keys(LANES).find((k) => c.layers[k] && k !== 'drums' && c.keep[k]) || Object.keys(c.layers)[0]);
  ED.sel = null; ED.undo = []; ED.redo = []; ED.pos = loopOf(c).st0; ED.page = Math.floor(loopOf(c).st0 / 16); ED.drum = 'kick'; ED.follow = true; ED.lastM = null;
  if (state.bandOn || bandWanted) { bandWanted = false; state.bandOn = false; if (playing && !live.clip && !PADS.some((p) => p.playing || p.queued)) stopMusic(); padsDirty = true; flash('The band has gone quiet while you edit. Start it again from the top whenever you want it.'); }
  $('#editor').hidden = false; renderEdTools();
  requestAnimationFrame(() => { edFit(false); drawEditor(); });
  if (ED.where !== 'pads' && curTab !== 'capture') showTab('capture');
  if (!quiet) requestAnimationFrame(() => $('#editor').scrollIntoView({ behavior: 'smooth', block: 'start' }));
  renderShelf();
}
function zoomBy(fx, fy, anchorPx, anchorPy) {
  const { gut, cw, rh } = edGeom();
  const ax = anchorPx == null ? ED.vx0 + ED.vsteps / 2 : ED.vx0 + (anchorPx - gut) / cw, ay = anchorPy == null ? ED.vy0 + ED.vrows / 2 : ED.vy0 + (anchorPy - RULER) / rh;
  const nv = clamp(ED.vsteps * fx, 4, edTotal()), nr = ED.lane === 'drums' ? ED.vrows : clamp(ED.vrows * fy, 6, edRows());
  ED.vx0 = ax - (ax - ED.vx0) * nv / ED.vsteps; ED.vy0 = ay - (ay - ED.vy0) * nr / ED.vrows; ED.vsteps = nv; ED.vrows = nr; clampView(); drawEditor();
}
// ---------- toolbar
function updateLoopInputs() {
  const a = $('#loopFrom'), b = $('#loopTo'), t = $('#loopTxt'); if (!a || !ED.clip) return;
  const L = loopOf(ED.clip);
  if (document.activeElement !== a) a.value = Math.floor(L.st0 / 16) + 1;
  if (document.activeElement !== b) b.value = Math.ceil((L.st0 + L.len) / 16);
  const lenTxt = L.len % 16 ? (L.len / 4) + ' beats' : (L.len / 16) + ' bar' + (L.len > 16 ? 's' : '');
  const endS = L.st0 + L.len, endTxt = endS % 16 === 0 ? 'the end of bar ' + endS / 16 : 'bar ' + beatLabel(endS);
  t.textContent = 'Looping ' + lenTxt + ': from bar ' + beatLabel(L.st0) + ' to ' + endTxt + (L.len === edTotal() ? ' (the whole catch)' : '') + '.';
}
// ---------- step sequencer: bar pages, 16 big step buttons, ▲ ▼ and a dial. No swiping, pinching or dragging on the notes.
function stepLenTxt(d0) { const d = d0 >= 1 ? Math.round(d0) : d0; if (d % 16 === 0) return d / 16 + ' bar' + (d > 16 ? 's' : ''); if (d % 4 === 0) return d / 4 + ' beat' + (d > 4 ? 's' : ''); if (d === 2) return '½ beat'; if (d === 1) return '1 sixteenth'; if (d < 1) return 'a tap'; return d + ' sixteenths'; }
function noteName(e) { const m = e.m + edShift(); return NOTE[((m % 12) + 12) % 12] + (Math.floor(m / 12) - 1); }
function pageCount() { return ED.clip ? ED.clip.bars : 1; }
function stepNotes(abs) { return edEvents().filter((e) => e.rel === abs).sort((a, b) => b.m - a.m); }
function drumHit(abs) { return edEvents().find((e) => e.rel === abs && drumRow(e) === ED.drum); }
function typicalLen() { const ds = edEvents().map((e) => e.d).filter((d) => d > 0).sort((a, b) => a - b); return ds.length ? ds[Math.floor(ds.length / 2)] : 2; }
function movePitch(e, dir, big) {
  if (big) e.m = clamp(e.m + 12 * dir, ED.lo - edShift(), ED.hi - edShift());
  else { let m = e.m + edShift() + dir; if (ED.snap) while (!inScale(m)) m += dir; e.m = clamp(m, ED.lo, ED.hi) - edShift(); }
  ED.lastM = e.m;
}
function selectNote(e) { ED.sel = e; if (e) { ED.lastM = e.m; ED.page = clamp(Math.floor(e.rel / 16), 0, pageCount() - 1); } }
function noFollow() { if (ED.follow) { ED.follow = false; const b = $('#edFollow'); if (b) { b.setAttribute('aria-pressed', 'false'); b.textContent = 'Follow: off'; } } }
function edChanged(sound) { saveClips(); drawEditor(); renderStepArea(); if (sound && ED.sel) audition(ED.sel); }
function edPlayFrom(fromBar) {
  const c = ED.clip, L = loopOf(c);
  let r = fromBar ? ED.page * 16 : L.st0; if (r < L.st0 || r >= L.st0 + L.len) r = L.st0;
  launchClip(c, ED.hearAll ? null : ED.lane, true, r); renderEdTools(); drawEditor();
}
function edTogglePlay() { if (!ED.clip) return; if (live.clip === ED.clip) { stopClip(); renderEdTools(); drawEditor(); } else edPlayFrom(false); }

function tapStep(i) {
  const c = ED.clip, abs = ED.page * 16 + i; if (abs >= edTotal()) return;
  noFollow();
  if (ED.lane === 'drums') {
    pushUndo(); const h = drumHit(abs);
    if (h) { c.layers.drums = edEvents().filter((x) => x !== h); ED.sel = null; }
    else { const e = { lane: 'drums', rel: abs, d: 1, v: 0.9, m: 0, kind: 'kick' }; setRowOnEvent(e, DROWS.findIndex((d) => d[0] === ED.drum)); edEvents().push(e); ED.sel = e; audition(e); }
    edChanged(false); renderShelf(); return;
  }
  const here = stepNotes(abs);
  if (here.length) {
    // tap again to step through a chord's notes
    const at = here.indexOf(ED.sel); selectNote(here[(at + 1) % here.length]); audition(ED.sel); drawEditor(); renderStepArea(); return;
  }
  pushUndo();
  const first = edEvents()[0], rest = first ? (({ rel, m, d, v, ...o }) => o)(first) : {};
  const m = ED.lastM != null ? ED.lastM : (ED.sel ? ED.sel.m : (first ? first.m : 60 - edShift()));
  const e = Object.assign({}, TEMPLATE[ED.lane] || {}, rest, { lane: ED.lane, rel: abs, d: Math.min(typicalLen(), edTotal() - abs), v: 0.9, m });
  edEvents().push(e); selectNote(e); edChanged(true); renderShelf();
}

// where "Add" puts a note: just after the picked note, or at the start of the bar on screen
function addAtCursor() {
  const drum = ED.lane === 'drums', total = edTotal(), e0 = ED.sel;
  let pos = e0 ? e0.rel + (drum ? 1 : Math.max(1, Math.round(e0.d))) : ED.page * 16;
  if (!e0) { for (let i = 0; i < 16; i++) { const a = ED.page * 16 + i; if (a < total && !edEvents().some((x) => x.rel === a && (!drum || drumRow(x) === ED.drum))) { pos = a; break; } } }
  if (pos >= total) pos = ED.page * 16;
  pushUndo(); noFollow();
  let e;
  if (drum) { e = { lane: 'drums', rel: pos, d: 1, v: 0.9, m: 0, kind: 'kick' }; setRowOnEvent(e, Math.max(0, DROWS.findIndex((d) => d[0] === (e0 ? drumRow(e0) : ED.drum)))); }
  else { const first = edEvents()[0], rest = first ? (({ rel, m, d, v, ...o }) => o)(first) : {}; const m = e0 ? e0.m : ED.lastM != null ? ED.lastM : first ? first.m : 60 - edShift(); e = Object.assign({}, TEMPLATE[ED.lane] || {}, rest, { lane: ED.lane, rel: pos, d: Math.min(e0 ? Math.max(1, Math.round(e0.d)) : typicalLen(), total - pos), v: 0.9, m }); }
  edEvents().push(e); selectNote(e); if (drum) ED.drum = drumRow(e); edChanged(true); renderShelf();
}
function renderStepArea() {
  if (!ED.clip) return;
  const c = ED.clip, drum = ED.lane === 'drums', L = loopOf(c), base = ED.page * 16, total = edTotal();
  // bar pages
  const nav = $('#edNav'); nav.textContent = '';
  const nb = (label, fn, opts) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (opts && opts.cls ? ' ' + opts.cls : ''); b.textContent = label; if (opts && opts.disabled) b.disabled = true; if (opts && opts.id) b.id = opts.id; if (opts && opts.label) b.setAttribute('aria-label', opts.label); if (opts && opts.pressed != null) b.setAttribute('aria-pressed', String(opts.pressed)); b.addEventListener('click', fn); nav.appendChild(b); return b; };
  nb('‹', () => { noFollow(); ED.page = Math.max(0, ED.page - 1); drawEditor(); renderStepArea(); }, { cls: 'big', disabled: ED.page === 0, label: 'Previous bar' });
  const bl = document.createElement('span'); bl.className = 'barlabel'; bl.innerHTML = 'Bar <b>' + (ED.page + 1) + '</b> of ' + pageCount() + (c.chords[ED.page] ? ' <small>' + c.chords[ED.page] + '</small>' : ''); nav.appendChild(bl);
  nb('›', () => { noFollow(); ED.page = Math.min(pageCount() - 1, ED.page + 1); drawEditor(); renderStepArea(); }, { cls: 'big', disabled: ED.page >= pageCount() - 1, label: 'Next bar' });
  nb(ED.follow ? 'Follow: on' : 'Follow: off', () => { ED.follow = !ED.follow; renderStepArea(); drawEditor(); }, { pressed: ED.follow, id: 'edFollow' });
  nb(ED.scroll ? 'Scroll while playing: on' : 'Scroll while playing: off', () => { ED.scroll = !ED.scroll; renderStepArea(); drawEditor(); }, { pressed: ED.scroll });
  // drum picker
  const dp = $('#edDrums'); dp.textContent = ''; dp.hidden = !drum;
  if (drum) for (const [k, name] of DROWS) { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn'; b.textContent = name; const n = edEvents().filter((e) => drumRow(e) === k && e.rel >= base && e.rel < base + 16).length; if (n) { const s = document.createElement('small'); s.textContent = ' ' + n; b.appendChild(s); } b.setAttribute('aria-pressed', String(k === ED.drum)); b.addEventListener('click', () => { ED.drum = k; ED.sel = null; const e = { lane: 'drums', rel: 0, d: 1, v: 0.9, m: 0, kind: 'kick' }; setRowOnEvent(e, DROWS.findIndex((d) => d[0] === k)); audition(e); renderStepArea(); drawEditor(); }); dp.appendChild(b); }
  // the 16 steps
  const box = $('#edSteps'); box.textContent = ''; box.style.setProperty('--lc', LCOL[ED.lane]);
  for (let i = 0; i < 16; i++) {
    const abs = base + i, b = document.createElement('button'); b.type = 'button'; b.className = 'stp' + (i % 4 === 0 ? ' beat' : ''); b.dataset.i = i;
    const n = document.createElement('span'); n.className = 'n'; n.textContent = i + 1; b.appendChild(n);
    const lab = document.createElement('span'); lab.className = 'v';
    if (abs >= total) { b.disabled = true; b.classList.add('out'); }
    else {
      if (abs < L.st0 || abs >= L.st0 + L.len) b.classList.add('out');
      if (drum) { if (drumHit(abs)) { b.classList.add('on'); lab.textContent = '●'; } }
      else {
        const here = stepNotes(abs);
        if (here.length) { b.classList.add('on'); lab.textContent = noteName(ED.sel && here.includes(ED.sel) ? ED.sel : here[0]) + (here.length > 1 ? ' +' + (here.length - 1) : ''); if (here.includes(ED.sel)) b.classList.add('sel'); }
        else if (edEvents().some((e) => e.rel < abs && e.rel + e.d > abs)) b.classList.add('tie');
      }
    }
    b.appendChild(lab);
    b.setAttribute('aria-label', 'Step ' + (i + 1) + (lab.textContent ? ': ' + lab.textContent : ', empty'));
    b.addEventListener('click', () => tapStep(i));
    box.appendChild(b);
  }
  // the selected note
  const sp = $('#edSel'); sp.textContent = '';
  const mk = (label, fn, opts, parent) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (opts && opts.cls ? ' ' + opts.cls : ''); b.textContent = label; if (opts && opts.disabled) b.disabled = true; if (opts && opts.label) b.setAttribute('aria-label', opts.label); b.addEventListener('click', fn); (parent || sp).appendChild(b); return b; };
  const e = ED.sel;
  const info = document.createElement('div'); info.className = 'selinfo'; info.id = 'edSelInfo';
  if (drum) info.textContent = 'Drums: pick a drum above, then tap steps to add or remove its hits.' + (e ? ' Last hit: step ' + (e.rel % 16 + 1) + ', ' + DROWS.find((d) => d[0] === drumRow(e))[1] + '.' : '');
  else info.innerHTML = e ? 'Step <b>' + (e.rel % 16 + 1) + '</b> of bar ' + (Math.floor(e.rel / 16) + 1) + ' · <b class="nn">' + noteName(e) + '</b> · ' + stepLenTxt(e.d) + ' · volume ' + Math.round(e.v * 100) + '%' + (inScale(e.m + edShift()) ? '' : ' · <span style="color:#ff4d73">outside the key</span>') : 'Tap a lit step to pick its note, or an empty step to add one.';
  sp.appendChild(info);
  // add a note with one press, then steer it with the arrows
  const pitch = document.createElement('div'); pitch.className = 'pitchrow';
  mk(drum ? '＋ Add hit' : '＋ Add note', () => addAtCursor(), { cls: 'addnote' }, pitch);
  const pad = document.createElement('div'); pad.className = 'dpad';
  const nudge = (dir) => { pushUndo(); const len = drum ? 1 : Math.max(1, Math.ceil(e.d)); e.rel = clamp(e.rel + dir, 0, total - len); selectNote(e); noFollow(); edChanged(true); };
  const vert = (dir) => { pushUndo(); if (drum) { const row = clamp(DROWS.findIndex((d) => d[0] === drumRow(e)) - dir, 0, DROWS.length - 1); setRowOnEvent(e, row); ED.drum = drumRow(e); } else movePitch(e, dir); edChanged(true); };
  mk('▲', () => vert(1), { cls: 'u', disabled: !e, label: drum ? 'Drum above' : 'Note up' }, pad);
  mk('◄', () => nudge(-1), { cls: 'l', disabled: !e, label: 'Earlier' }, pad);
  const mid = document.createElement('span'); mid.className = 'c'; mid.textContent = e ? (drum ? DROWS.find((d) => d[0] === drumRow(e))[1] : noteName(e)) : '–'; pad.appendChild(mid);
  mk('►', () => nudge(1), { cls: 'r', disabled: !e, label: 'Later' }, pad);
  mk('▼', () => vert(-1), { cls: 'd', disabled: !e, label: drum ? 'Drum below' : 'Note down' }, pad);
  pitch.appendChild(pad);
  if (!drum) {
    const dial = document.createElement('div'); dial.className = 'dial' + (e ? '' : ' off'); dial.setAttribute('role', 'slider'); dial.setAttribute('aria-label', 'Pitch dial: drag up or down'); dial.tabIndex = 0;
    dial.style.setProperty('--rot', ((e ? (e.m + edShift() - 60) * 12 : 0) % 360) + 'deg');
    if (e) setupDial(dial, e);
    pitch.appendChild(dial);
    const oct = document.createElement('div'); oct.className = 'cbtns';
    mk('Octave down', () => { pushUndo(); movePitch(e, -1, true); edChanged(true); }, { disabled: !e }, oct);
    mk('Octave up', () => { pushUndo(); movePitch(e, 1, true); edChanged(true); }, { disabled: !e }, oct);
    pitch.appendChild(oct);
  }
  sp.appendChild(pitch);
  const row = document.createElement('div'); row.className = 'cbtns';
  if (!drum) { mk('Shorter', () => { pushUndo(); e.d = e.d > 1 ? e.d - 1 : 0.5; edChanged(true); }, { disabled: !e }, row); mk('Longer', () => { pushUndo(); e.d = Math.min(total - e.rel, Math.max(1, Math.floor(e.d)) + 1); edChanged(true); }, { disabled: !e }, row); }
  mk('Softer', () => { pushUndo(); e.v = Math.max(0.1, +(e.v * 0.8).toFixed(2)); edChanged(true); }, { disabled: !e }, row);
  mk('Louder', () => { pushUndo(); e.v = Math.min(1.2, +(e.v * 1.2).toFixed(2)); edChanged(true); }, { disabled: !e }, row);
  if (!drum) mk('Add a note on this step', () => { pushUndo(); const n = Object.assign({}, e); movePitch(n, 1); movePitch(n, 1); edEvents().push(n); selectNote(n); edChanged(true); }, { disabled: !e }, row);
  mk('Delete note', () => { pushUndo(); ED.clip.layers[ED.lane] = edEvents().filter((x) => x !== e); ED.sel = null; edChanged(false); renderShelf(); }, { disabled: !e, cls: 'danger' }, row);
  sp.appendChild(row);
  const ub = $('#edUndoB'), rb = $('#edRedoB'); if (ub) ub.disabled = !ED.undo.length; if (rb) rb.disabled = !ED.redo.length;
  stepsTick(true);
}
// the dial: drag up or down on it (or use the mouse wheel); every small movement is one note in the key
function setupDial(dial, e) {
  let y0 = null, acc = 0, pushed = false;
  const turn = (dir) => { if (!pushed) { pushUndo(); pushed = true; } movePitch(e, dir); audition(e); dial.style.setProperty('--rot', ((e.m + edShift() - 60) * 12 % 360) + 'deg'); const nn = $('#edSelInfo .nn'); if (nn) nn.textContent = noteName(e); saveClips(); drawEditor(); };
  dial.addEventListener('pointerdown', (ev) => { ev.preventDefault(); try { dial.setPointerCapture(ev.pointerId); } catch (x) {} y0 = ev.clientY; acc = 0; pushed = false; dial.classList.add('turning'); });
  dial.addEventListener('pointermove', (ev) => { if (y0 == null) return; acc += y0 - ev.clientY; y0 = ev.clientY; while (acc > 22) { acc -= 22; turn(1); } while (acc < -22) { acc += 22; turn(-1); } });
  const end = () => { if (y0 == null) return; y0 = null; dial.classList.remove('turning'); renderStepArea(); };
  dial.addEventListener('pointerup', end); dial.addEventListener('pointercancel', end);
  dial.addEventListener('wheel', (ev) => { ev.preventDefault(); pushed = false; turn(ev.deltaY < 0 ? 1 : -1); renderStepArea(); }, { passive: false });
  dial.addEventListener('keydown', (ev) => { if (ev.key === 'ArrowUp' || ev.key === 'ArrowDown') { ev.preventDefault(); pushed = false; turn(ev.key === 'ArrowUp' ? 1 : -1); renderStepArea(); } });
}
// light the step under the play line, and turn the page when following
let lastNow = -1, lastPage = -1;
function stepsTick(force) {
  if (!ED.clip || $('#editor').hidden) return;
  const on = live.clip === ED.clip && playing && !live.hold, p = on ? edPlayPos() : null;
  if (on && ED.follow && p != null) { const pg = clamp(Math.floor(p / 16), 0, pageCount() - 1); if (pg !== ED.page) { ED.page = pg; renderStepArea(); return; } }
  const now = p == null ? -1 : Math.floor(p) - ED.page * 16;
  if (!force && now === lastNow && lastPage === ED.page) return;
  lastNow = now; lastPage = ED.page;
  for (const b of $('#edSteps').children) b.classList.toggle('now', +b.dataset.i === now);
}

function renderEdTools() {
  if (!ED.clip) return; const c = ED.clip;
  $('#edTitle').textContent = 'Edit notes: ' + c.name;
  const ls = $('#edLayers'); ls.textContent = '';
  for (const k of Object.keys(LANES).filter((k) => c.layers[k])) { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn'; b.textContent = LAYER_NAMES[k] + (c.keep[k] ? '' : ' (dropped)'); if (!c.keep[k]) b.style.opacity = '0.7'; b.setAttribute('aria-pressed', String(k === ED.lane)); b.addEventListener('click', () => { ED.lane = k; ED.sel = null; ED.lastM = null; ED.undo = []; ED.redo = []; renderEdTools(); edFit(false); drawEditor(); if (live.clip === c && !ED.hearAll) live.solo = k; }); ls.appendChild(b); }
  const tb = $('#edTools'); tb.textContent = ''; const qb = $('#edQuick'); qb.textContent = '';
  const dn = $('#edDropped'); if (dn) { dn.hidden = !!c.keep[ED.lane]; dn.textContent = ''; if (!c.keep[ED.lane]) { dn.append('You dropped ' + LAYER_NAMES[ED.lane] + ' from this catch. You still hear it here while you edit it, but not in "whole clip", pads or layering. '); const bb = document.createElement('button'); bb.type = 'button'; bb.className = 'btn'; bb.textContent = 'Bring it back'; bb.addEventListener('click', () => { c.keep[ED.lane] = true; saveClips(); renderShelf(); renderEdTools(); }); dn.appendChild(bb); } }
  const mk = (label, fn, opts, parent) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (opts && opts.cls ? ' ' + opts.cls : ''); b.textContent = label; if (opts && opts.pressed != null) b.setAttribute('aria-pressed', String(opts.pressed)); if (opts && opts.disabled) b.disabled = true; if (opts && opts.title) b.title = opts.title; b.addEventListener('click', fn); (parent || tb).appendChild(b); return b; };
  const looping = live.clip === c;
  if (looping) mk('Stop', edTogglePlay, { cls: 'primary' }, qb);
  else { mk('Play loop', () => edPlayFrom(false), null, qb); mk('Play from this bar', () => edPlayFrom(true), null, qb); }
  mk(ED.hearAll ? 'Hearing whole clip' : 'Hearing this layer', () => { ED.hearAll = !ED.hearAll; if (live.clip === c) live.solo = ED.hearAll ? null : ED.lane; renderEdTools(); }, { pressed: ED.hearAll }, qb);
  mk('Undo', () => { edUndo(); renderStepArea(); }, { disabled: !ED.undo.length }, qb).id = 'edUndoB';
  mk('Redo', () => { edRedo(); renderStepArea(); }, { disabled: !ED.redo.length }, qb).id = 'edRedoB';
  const lab = document.createElement('label'); lab.className = 'chkinline'; const cb = document.createElement('input'); cb.type = 'checkbox'; cb.checked = ED.snap; cb.addEventListener('change', () => { ED.snap = cb.checked; }); lab.append(cb, 'Keep notes in the key'); tb.appendChild(lab);
  // loop
  const lp2 = document.createElement('div'); lp2.className = 'cbtns edrow looprow';
  const mkNum = (id, label) => { const l = document.createElement('label'); l.className = 'chkinline'; l.htmlFor = id; l.textContent = label; const i = document.createElement('input'); i.type = 'number'; i.id = id; i.min = 1; i.max = c.bars; i.inputMode = 'numeric'; i.className = 'num'; lp2.append(l, i); return i; };
  const fromI = mkNum('loopFrom', 'Loop from bar'), toI = mkNum('loopTo', 'to bar');
  const relaunch = () => { drawEditor(); renderShelf(); renderStepArea(); if (live.clip === c) launchClip(c, live.solo, !state.bandOn, edPlayPos()); };
  const applyTyped = () => { const a = clamp(Math.round(+fromI.value || 1), 1, c.bars), b = clamp(Math.round(+toI.value || a), a, c.bars); setLoop((a - 1) * 16, b * 16, 'start'); relaunch(); };
  fromI.addEventListener('change', applyTyped); toI.addEventListener('change', applyTyped);
  fromI.addEventListener('keydown', (e) => { if (e.key === 'Enter') { applyTyped(); fromI.blur(); } }); toI.addEventListener('keydown', (e) => { if (e.key === 'Enter') { applyTyped(); toI.blur(); } });
  mk('Loop this bar', () => { setLoop(ED.page * 16, ED.page * 16 + 16, 'start'); relaunch(); }, null, lp2);
  mk('Whole catch as loop', () => { setLoop(0, edTotal()); relaunch(); }, null, lp2);
  const txt = document.createElement('span'); txt.id = 'loopTxt'; txt.className = 'note'; lp2.appendChild(txt);
  tb.appendChild(lp2);
  const L = loopOf(c), total = edTotal();
  const ed2 = document.createElement('div'); ed2.className = 'cbtns edrow';
  mk('Double the catch', () => { pushUndoAll(); for (const k in c.layers) c.layers[k] = c.layers[k].concat(c.layers[k].map((e) => Object.assign({}, e, { rel: e.rel + total }))); c.chords = c.chords.concat(c.chords); c.bars *= 2; c.loopLen = c.bars * 16; c.loopStart = 0; saveClips(); renderEdTools(); drawEditor(); renderShelf(); flash('Doubled: now ' + c.bars + ' bars'); }, null, ed2);
  mk('Add an empty bar', () => { pushUndoAll(); c.bars += 1; c.chords.push(c.chords[c.chords.length - 1] || ''); saveClips(); renderEdTools(); drawEditor(); renderShelf(); }, null, ed2);
  mk('Trim to loop', () => { if (L.len >= total) { flash('Pick a shorter loop first'); return; } pushUndoAll(); for (const k in c.layers) c.layers[k] = c.layers[k].filter((e) => e.rel >= L.st0 && e.rel < L.st0 + L.len).map((e) => Object.assign({}, e, { rel: e.rel - L.st0, d: Math.min(e.d, L.st0 + L.len - e.rel) })); const b0 = Math.floor(L.st0 / 16), nb = Math.max(1, Math.ceil(L.len / 16)); c.chords = c.chords.slice(b0, b0 + nb); c.bars = nb; c.loopStart = 0; c.loopLen = L.len; ED.page = 0; saveClips(); edFit(false); renderEdTools(); drawEditor(); renderShelf(); flash('Trimmed to the loop'); }, { disabled: L.len >= total }, ed2);
  mk('Save as a copy', () => { const cp = JSON.parse(JSON.stringify(c)); cp.id = Date.now() + '' + Math.floor(Math.random() * 1000); cp.name = c.name + ' (copy)'; cp.saved = true; cp.made = Date.now(); clips.splice(clips.indexOf(c) + 1, 0, cp); saveClips(); renderShelf(); openEditor(cp, ED.lane); flash('Copy made: you are now editing the copy'); }, null, ed2);
  mk('Add this layer to pads', () => assignPad(c, ED.lane), null, ed2);
  mk('Close', () => { if (live.clip === c) stopClip(); $('#editor').hidden = true; ED.clip = null; renderShelf(); }, null, ed2);
  tb.appendChild(ed2);
  ED.page = clamp(ED.page || 0, 0, pageCount() - 1);
  updateLoopInputs(); renderStepArea();
  $('#edHelp').textContent = 'Works like a hardware step sequencer: one bar at a time. Use ‹ and › to change bar. ' + (ED.lane === 'drums' ? 'Pick a drum, then tap steps to switch its hits on and off.' : 'Tap a lit step to pick its note (tap again to go through a chord), or tap an empty step to add a note. Then use ▲ ▼ or turn the dial to change the pitch, and the buttons to move, lengthen or soften it.') + ' The step under the play line glows yellow. While it plays with Follow on, the notes scroll under a fixed play line and the steps turn the page with the music. Tapping a step or a note switches Follow off, so the picture stops on that bar while you work. You can also tap a note in the picture above to pick it.';
}

// ---------- the picture: a tap picks a note; nothing else happens under your finger
const ptrs = new Map(); let lp = null, pinch = null;
function localXY(ev) { const r = edCv.getBoundingClientRect(); return [ev.clientX - r.left, ev.clientY - r.top]; }
edCv.addEventListener('pointerdown', (ev) => { if (!ED.clip) return; const [x, y] = localXY(ev); ptrs.set(ev.pointerId, { x, y }); });
edCv.addEventListener('pointerup', (ev) => {
  const p0 = ptrs.get(ev.pointerId); ptrs.delete(ev.pointerId); if (!p0 || !ED.clip) return;
  const [x, y] = localXY(ev); if (Math.hypot(x - p0.x, y - p0.y) > 12) return;
  const h = edHit(x, y); if (!h.ev) return;
  noFollow(); drawEditor();
  if (ED.lane === 'drums') { ED.drum = drumRow(h.ev); ED.sel = h.ev; } else selectNote(h.ev);
  audition(h.ev); drawEditor(); renderStepArea();
});
edCv.addEventListener('pointercancel', (ev) => ptrs.delete(ev.pointerId));
edCv.addEventListener('contextmenu', (e) => e.preventDefault());
// keyboard on a computer: arrows change the picked note, Delete removes it, [ and ] change bar
$('#editor').addEventListener('keydown', (ev) => {
  if (!ED.clip) return; const tg = ev.target && ev.target.tagName; if (tg === 'INPUT' || tg === 'SELECT') return;
  const e = ED.sel, k = ev.key;
  if ((ev.ctrlKey || ev.metaKey) && k.toLowerCase() === 'z') { ev.preventDefault(); edUndo(); renderStepArea(); return; }
  if ((ev.ctrlKey || ev.metaKey) && k.toLowerCase() === 'y') { ev.preventDefault(); edRedo(); renderStepArea(); return; }
  if (k === '[' || k === ']') { noFollow(); ED.page = clamp(ED.page + (k === ']' ? 1 : -1), 0, pageCount() - 1); drawEditor(); renderStepArea(); return; }
  if (!e || ev.target.classList.contains('dial')) return;
  if (ED.lane !== 'drums' && (k === 'ArrowUp' || k === 'ArrowDown')) { ev.preventDefault(); pushUndo(); movePitch(e, k === 'ArrowUp' ? 1 : -1, ev.shiftKey); edChanged(true); }
  else if (k === 'ArrowLeft' || k === 'ArrowRight') { ev.preventDefault(); pushUndo(); e.rel = clamp(e.rel + (k === 'ArrowRight' ? 1 : -1), 0, edTotal() - 1); selectNote(e); edChanged(false); }
  else if (k === 'Delete' || k === 'Backspace') { ev.preventDefault(); pushUndo(); ED.clip.layers[ED.lane] = edEvents().filter((x) => x !== e); ED.sel = null; edChanged(false); renderShelf(); }
});
if (window.ResizeObserver) new ResizeObserver(() => drawEditor()).observe(edCv);

