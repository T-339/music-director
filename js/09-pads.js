// 09-pads.js: Pads: the 16-pad grid, launch timing, per-pad sound strip and the long-press options sheet.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- stage 2: the pad grid
let bandWanted = true, padsDirty = true, padClear = false, padSure = -1, padMove = -1;   // padMove: the pad being moved (-1: none)
const PADS = Array.from({ length: 16 }, () => ({ clipId: null, lane: null, playing: false, queued: null, at: 0, start: 0 }));
try { const sp = JSON.parse(localStorage.getItem('music-director-pads') || 'null'); if (Array.isArray(sp)) sp.forEach((x, i) => { if (PADS[i] && x) { PADS[i].clipId = x.clipId || null; PADS[i].lane = x.lane || null; PADS[i].fx = x.fx || null; PADS[i].snd = x.snd || null; PADS[i].turn = x.turn === true ? 'end' : x.turn || false; } }); } catch (e) {}
// while a pad is trying out a fitted version (21-fit.js), its saved settings stay the original's
const savePads = () => { try { localStorage.setItem('music-director-pads', JSON.stringify(PADS.map((p) => { const q = p.fitPreview || p; return { clipId: q.clipId, lane: p.lane, fx: q.fx || null, snd: q.snd || null, turn: p.turn || false }; }))); } catch (e) {} };
// ---------- launch timing: when a pad (or your edit loop) comes in
// "loop": wait for the start of the next cycle of the longest loop already playing, so things recorded together start together
// "bar": the next bar line. "now": straight away, from the start of its loop.
function nextBoundary(abs, s0, len) { return abs <= s0 ? s0 : s0 + Math.ceil((abs - s0) / len) * len; }
function masterCycle(excludePad, excludeLive) {
  let best = null;
  for (const p of PADS) { if (!p.playing || p === excludePad) continue; const c = clipById(p.clipId); if (!c) continue; const len = loopOf(c).len; if (!best || len > best.len) best = { s: p.start, len }; }
  if (!excludeLive && live.clip && absStep() >= live.begin) { const len = loopOf(live.clip).len; if (!best || len > best.len) best = { s: live.start, len }; }
  if (typeof DM !== 'undefined' && DM.on && absStep() >= DM.startBar * 16) { const len = 16 * Math.max(1, partBars(DM.verse).length); if (!best || len > best.len) best = { s: DM.startBar * 16, len }; }   // the drum machine's verse loop
  return best;
}
function launchPoint(excludePad, excludeLive) {
  const abs = absStep(), q = st.launchQ;
  if (q === 'now') return abs;
  const nextBar = (state.bar + 1) * 16;
  if (q === 'bar') return nextBar;
  const m = masterCycle(excludePad, excludeLive);
  if (m) return nextBoundary(abs, m.s, m.len);
  // nothing looping yet but something is waiting to come in: come in with it
  const waiting = PADS.find((p) => p !== excludePad && p.queued === 'on');
  if (waiting) return waiting.at;
  if (!excludeLive && live.clip && live.begin > abs) return live.begin;
  return nextBar;
}
function nothingRunning() { return !state.bandOn && !live.clip && !PADS.some((q) => q.playing || q.queued) && !SP.on && !(typeof DM !== 'undefined' && DM.on); }
function togglePad(i) {
  const p = PADS[i]; if (!p.clipId || !clipById(p.clipId)) return;
  const abs0 = playing ? absStep() : 0;
  if (p.playing) {
    if (p.queued === 'off') { p.queued = null; padsDirty = true; return; }
    const len = loopOf(clipById(p.clipId)).len, q = st.launchQ;
    // stopping: let its own loop finish (or the bar, or right now)
    p.at = q === 'now' ? abs0 : q === 'bar' ? (state.bar + 1) * 16 : nextBoundary(abs0, p.start, len); p.queued = 'off';
    // a turnaround at the end needs a whole bar: if we're already in the last bar, play one more bar for it (30-turnaround.js)
    if (q !== 'now' && p.turn === 'end' && p.at - abs0 < 19) p.at += 16;
  } else {
    if (p.queued === 'on') { p.queued = null; padsDirty = true; return; }
    // pads never wake the band: if nothing is running, start the clock with the band out
    if (!playing) { bandWanted = false; state.bandOn = false; startMusic(); p.at = 0; }
    else if (nothingRunning()) { rephaseClock(true); p.at = absStep(); }
    else p.at = launchPoint(p, false);
    p.queued = 'on';
  }
  padsDirty = true;
}
function assignPad(c, lane) {
  if (!c.saved) { c.saved = true; saveClips(); }
  const i = PADS.findIndex((p) => !p.clipId || !clipById(p.clipId));
  if (i < 0) { flash('The pad grid is full: clear a pad first'); return; }
  Object.assign(PADS[i], { clipId: c.id, lane: lane || null, playing: false, queued: null, fx: null, snd: null, turn: st.turnNew === false ? false : 'end' });   // new pads get a turnaround (30-turnaround.js)
  savePads(); padsDirty = true; renderShelf(); flash('Added to pad ' + (i + 1));
}
// ---------------------------------------------------------------- per-pad sound: volume, EQ, tone, reverb, echo, pan
// Each pad gets its own little channel strip. While a pad's notes are scheduled, the instruments are pointed at that strip,
// and the strip then feeds the normal layer (so the guitar amp, sidechain and mixer still apply).
const padFxDefault = () => ({ vol: 1, low: 0, mid: 0, high: 0, tone: 1, res: 0, drive: 0, reverb: 0, delay: 0, pan: 0 });
let CUR_PAD = null;
const SNAPS = {};
function snapKey(x) { if (!x.fx && !x.snd) return null; const k = 'S' + JSON.stringify([x.fx || null, x.snd || null]); if (!SNAPS[k]) SNAPS[k] = { fx: x.fx || null, snd: x.snd || null }; return k; }
const padOf = (i) => typeof i === 'number' ? PADS[i] : (typeof i === 'string' && SNAPS[i]) || null;
const fxFor = (i) => Object.assign(padFxDefault(), i === 'live' ? {} : (padOf(i) && padOf(i).fx) || {}, (typeof skOverrides === 'function' && skOverrides(i)) || {});
function padFxOn(p) { const f = p.fx, d = padFxDefault(); return !!f && Object.keys(d).some((k) => Math.abs((f[k] ?? d[k]) - d[k]) > 0.001); }
const toneHz = (x) => 180 * Math.pow(2, x * 6.8); // 0..1 → about 180 Hz .. 20 kHz
const RIGS = new Map();
function padRig(i) {
  let r = RIGS.get(i);
  if (r && r.ac === ac) return r;
  r = { ac, strips: {}, sends: {} };
  for (const k of ['verbIn', 'dlyIn', 'gateIn']) { const g = ac.createGain(); g.connect(G0[k]); r.sends[k] = g; }
  r.strip = (key) => {
    if (r.strips[key]) return r.strips[key].in;
    const dest = key.startsWith('lay.') ? G0.lay[key.slice(4)] : G0[key];
    const n = { in: ac.createGain(), low: ac.createBiquadFilter(), mid: ac.createBiquadFilter(), high: ac.createBiquadFilter(), drv: ac.createWaveShaper(), drvAmt: 0, tone: ac.createBiquadFilter(), vol: ac.createGain(), pan: ac.createStereoPanner(), rev: ac.createGain(), del: ac.createGain() };
    n.low.type = 'lowshelf'; n.low.frequency.value = 220; n.mid.type = 'peaking'; n.mid.frequency.value = 1000; n.mid.Q.value = 0.9; n.high.type = 'highshelf'; n.high.frequency.value = 3500; n.tone.type = 'lowpass'; n.tone.Q.value = 0.7;
    n.in.connect(n.low); n.low.connect(n.mid); n.mid.connect(n.high); n.high.connect(n.drv); n.drv.connect(n.tone); n.tone.connect(n.vol); n.vol.connect(n.pan); n.pan.connect(dest);
    n.pan.connect(n.rev); n.rev.connect(G0.verbIn); n.pan.connect(n.del); n.del.connect(G0.dlyIn);
    if (typeof mixPadStrip === 'function') mixPadStrip(i, key, n);   // auto mix (22-mix.js) evens out pads of the same kind
    r.strips[key] = n; applyPadFx(i); return n.in;
  };
  r.lay = {}; for (const k of Object.keys(G0.lay)) Object.defineProperty(r.lay, k, { get: () => r.strip('lay.' + k) });
  RIGS.set(i, r); applyPadFx(i); return r;
}
function applyPadFx(i) {
  const r = RIGS.get(i); if (!r || r.ac !== ac) return;
  const f = fxFor(i), t = ac.currentTime;
  for (const k in r.sends) r.sends[k].gain.setTargetAtTime(f.vol, t, 0.03);
  for (const key in r.strips) { const n = r.strips[key];
    n.low.gain.setTargetAtTime(f.low, t, 0.03); n.mid.gain.setTargetAtTime(f.mid, t, 0.03); n.high.gain.setTargetAtTime(f.high, t, 0.03);
    n.tone.frequency.setTargetAtTime(Math.min(20000, toneHz(f.tone)), t, 0.03); n.tone.Q.setTargetAtTime(0.7 + f.res * 16, t, 0.03);
    const da = Math.round(f.drive * 20) / 20; if (da !== n.drvAmt) { n.drvAmt = da; n.drv.curve = da > 0 ? driveCurve(da * 0.6) : null; } n.vol.gain.setTargetAtTime(f.vol, t, 0.03); n.pan.pan.setTargetAtTime(f.pan, t, 0.03);
    n.rev.gain.setTargetAtTime(f.reverb * 0.9, t, 0.03); n.del.gain.setTargetAtTime(f.delay * 0.8, t, 0.03); }
}
// run fn with the instruments pointed at pad i's strip
function withPad(i, fn) {
  // Pads, sections and the drum machine have their own sound path (29-padbus.js: G0 is the pad graph), so the band's
  // mixer, tick boxes and sound settings never change them. Pads with their own sound settings get their own channel
  // strip; with auto mix on, the others get a light route (one volume control per layer) so auto mix can balance them.
  if (!G0) { const prev = CUR_PAD; CUR_PAD = i; try { return fn(); } finally { CUR_PAD = prev; } }
  const P = i != null ? padOf(i) : null;
  if (P && (padFxOn(P) || liveFxOn(i))) {
    const r = padRig(i);
    return inPadCtx({ lay: r.lay, duck: r.strip('duck'), duckPad: r.strip('duckPad'), guitarIn: r.strip('guitarIn'), verbIn: r.sends.verbIn, dlyIn: r.sends.dlyIn, gateIn: r.sends.gateIn }, i, fn);
  }
  if (P && typeof i === 'number' && st.automix && st.automix.on && typeof lightRig === 'function') {
    const r = lightRig(i);
    return inPadCtx({ lay: r.lay, duck: r.node('duck'), duckPad: r.node('duckPad'), guitarIn: r.node('guitarIn'), verbIn: G0.verbIn, dlyIn: G0.dlyIn, gateIn: G0.gateIn }, i, fn);
  }
  return inPadCtx({ lay: G0.lay, duck: G0.duck, duckPad: G0.duckPad, guitarIn: G0.guitarIn, verbIn: G0.verbIn, dlyIn: G0.dlyIn, gateIn: G0.gateIn }, i, fn);
}
// run fn with the instruments pointed at the pad graph (or a pad's strip) and the effect settings the pads use
function inPadCtx(nodes, i, fn) {
  const saved = { lay: G.lay, duck: G.duck, duckPad: G.duckPad, guitarIn: G.guitarIn, verbIn: G.verbIn, dlyIn: G.dlyIn, gateIn: G.gateIn, leadCurve: G.leadCurve };
  const sst = { fx: st.fx, gate: st.gate }, prevCtx = PAD_CTX, prev = CUR_PAD;
  Object.assign(G, nodes); if (G0.leadCurve) G.leadCurve = G0.leadCurve;
  if (G0.fx) { st.fx = G0.fx; st.gate = G0.gate; }
  PAD_CTX = true; CUR_PAD = i;
  try { return fn(); } finally { Object.assign(G, saved); st.fx = sst.fx; st.gate = sst.gate; PAD_CTX = prevCtx; CUR_PAD = prev; }
}

// ---------- the options sheet: press and hold a pad (or right-click it)
let sheetPad = -1;
function openPadSheet(i) {
  const p = PADS[i], c = p && p.clipId && clipById(p.clipId); if (!c) return;
  sheetPad = i; p.fx = Object.assign(padFxDefault(), p.fx || {}); $('#padSheet').classList.remove('fitting');
  const sh = $('#padSheet'); sh.textContent = ''; sh.hidden = false;
  const head = document.createElement('div'); head.className = 'sheethead';
  const h = document.createElement('h2'); h.textContent = 'Pad ' + (i + 1) + ': ' + c.name; const sub = document.createElement('div'); sub.className = 'note'; sub.textContent = (p.lane ? LAYER_NAMES[p.lane] : 'All kept layers');
  const tt = document.createElement('div'); tt.append(h, sub); head.appendChild(tt);
  const done = document.createElement('button'); done.type = 'button'; done.className = 'btn primary'; done.textContent = 'Done'; done.addEventListener('click', closePadSheet); head.appendChild(done);
  sh.appendChild(head);
  padSoundPicker(i, c, sh);
  const rows = [
    ['vol', 'Volume', 0, 1.5, 0.01, (v) => Math.round(v * 100) + '%'],
    ['low', 'Bass (low EQ)', -12, 12, 0.5, (v) => (v > 0 ? '+' : '') + v + ' dB'],
    ['mid', 'Middle (mid EQ)', -12, 12, 0.5, (v) => (v > 0 ? '+' : '') + v + ' dB'],
    ['high', 'Treble (high EQ)', -12, 12, 0.5, (v) => (v > 0 ? '+' : '') + v + ' dB'],
    ['tone', 'Tone (filter: darker ↔ open)', 0, 1, 0.01, (v) => v >= 0.99 ? 'open' : Math.round(toneHz(v)) + ' Hz'],
    ['reverb', 'Reverb', 0, 1, 0.01, (v) => Math.round(v * 100) + '%'],
    ['delay', 'Echo', 0, 1, 0.01, (v) => Math.round(v * 100) + '%'],
    ['pan', 'Pan (left ↔ right)', -1, 1, 0.05, (v) => Math.abs(v) < 0.03 ? 'centre' : (v < 0 ? 'left ' : 'right ') + Math.round(Math.abs(v) * 100) + '%']
  ];
  const grid = document.createElement('div'); grid.className = 'sheetgrid';
  for (const [k, lab, mn, mx, stp, fmt] of rows) {
    const row = document.createElement('div'); row.className = 'row';
    const rh = document.createElement('div'); rh.className = 'rh'; const l = document.createElement('label'); l.htmlFor = 'pfx-' + k; l.textContent = lab; const o = document.createElement('output'); o.textContent = fmt(p.fx[k]); rh.append(l, o);
    const inp = document.createElement('input'); inp.type = 'range'; inp.id = 'pfx-' + k; inp.min = mn; inp.max = mx; inp.step = stp; inp.value = p.fx[k];
    inp.addEventListener('input', () => { p.fx[k] = +inp.value; o.textContent = fmt(p.fx[k]); if (ac && G0) { padRig(i); applyPadFx(i); } savePads(); padsDirty = true; });
    // double-tap a slider's name to put it back to normal
    l.addEventListener('dblclick', () => { p.fx[k] = padFxDefault()[k]; inp.value = p.fx[k]; o.textContent = fmt(p.fx[k]); if (ac && G0) applyPadFx(i); savePads(); });
    row.append(rh, inp); grid.appendChild(row);
  }
  sh.appendChild(grid);
  const btns = document.createElement('div'); btns.className = 'cbtns';
  const mk = (label, fn, cls) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (cls ? ' ' + cls : ''); b.textContent = label; b.addEventListener('click', fn); btns.appendChild(b); return b; };
  mk(p.playing ? '■ Stop this pad' : '▶ Play this pad', () => { togglePad(i); setTimeout(() => openPadSheet(i), 30); });
  if (typeof turnButton === 'function') turnButton(i, c, mk);
  mk('Reset sound', () => { p.fx = padFxDefault(); if (ac && G0) applyPadFx(i); savePads(); padsDirty = true; openPadSheet(i); });
  mk('⇆ Move this pad…', () => padMoveStart(i));
  mk('✎ Edit its notes', () => { closePadSheet(); if (curTab !== 'pads') showTab('pads'); openEditor(c, p.lane, false, 'pads'); });
  // two ways to get rid of it: empty the pad, or delete the recording itself
  const sure = (b, txt, act) => { if (b.dataset.sure) { act(); return; } b.dataset.sure = '1'; b.textContent = txt; setTimeout(() => { if (b.isConnected) { b.dataset.sure = ''; b.textContent = b.dataset.label; } }, 2500); };
  const clr = mk('Empty this pad', () => sure(clr, 'Sure? Tap again', () => { Object.assign(p, { clipId: null, lane: null, playing: false, queued: null, fx: null, snd: null }); if (SK.pad === i) SK.pad = -1; savePads(); padsDirty = true; closePadSheet(); flash('Pad ' + (i + 1) + ' emptied. The recording is still in Capture.'); }), 'danger'); clr.dataset.label = 'Empty this pad';
  const others = PADS.filter((q, k) => k !== i && q.clipId === c.id).length;
  const dl = mk('Delete the recording', () => sure(dl, inSong(c.id) ? 'Sure? It\'s in your song' : others ? 'Sure? ' + others + ' other pad' + (others > 1 ? 's use' : ' uses') + ' it' : 'Sure? Tap again', () => {
    if (live.clip === c) stopClip(); if (ED.clip === c) { $('#editor').hidden = true; ED.clip = null; }
    for (const q of PADS) if (q.clipId === c.id) Object.assign(q, { clipId: null, lane: null, playing: false, queued: null, fx: null, snd: null });
    if (SK.pad === i) SK.pad = -1; clips = clips.filter((x) => x !== c); saveClips(); savePads(); padsDirty = true; songDirty = true; renderShelf(); closePadSheet(); flash('"' + c.name + '" deleted.'); }), 'danger'); dl.dataset.label = 'Delete the recording';
  if (typeof openFit === 'function') mk('⇄ Make it fit another pad…', () => openFit(i));
  if (c.fitFrom && clipById(c.fitFrom)) mk('↶ Put the original back', () => { putOriginalBack(i); openPadSheet(i); });
  mk('◩ Use on the sketch pad', () => { closePadSheet(); SK.pad = i; SK.rep = null; saveSK(); renderSketchCtl(); renderKeys(); skDirty = true; $('#skCv').scrollIntoView({ behavior: 'smooth', block: 'center' }); });
  sh.appendChild(btns);
  const tip = document.createElement('p'); tip.className = 'note'; tip.textContent = 'Changes are heard straight away and saved with the pad. They also apply when this pad plays back in your sections. Double-tap a setting\'s name to put it back to normal.'; sh.appendChild(tip);
}
function closePadSheet() { if (typeof FIT !== 'undefined' && FIT.i >= 0) fitEnd(false); $('#padSheet').classList.remove('fitting'); sheetPad = -1; $('#padSheet').hidden = true; padsDirty = true; }

// a short tap plays the pad; holding it for half a second opens its options instead
let padPress = null;
function padPointerDown(e, i, mini) {
  if (e.button > 0) return; e.preventDefault();
  const p = PADS[i], has = p.clipId && clipById(p.clipId);
  if (padMove >= 0 && !mini) { padMoveTo(i); return; }
  if (padClear && !mini) { padClearTap(i); return; }
  if (!has) return;
  padPress = { i, x: e.clientX, y: e.clientY, long: false, timer: setTimeout(() => { if (!padPress) return; padPress.long = true; try { if (navigator.vibrate) navigator.vibrate(20); } catch (x) {} openPadSheet(i); }, 480) };
}
addEventListener('pointermove', (e) => { if (padPress && Math.hypot(e.clientX - padPress.x, e.clientY - padPress.y) > 14) { clearTimeout(padPress.timer); padPress = null; } });
addEventListener('pointerup', () => { if (!padPress) return; clearTimeout(padPress.timer); const { i, long } = padPress; padPress = null; if (!long) { togglePad(i); renderPads(); } });
addEventListener('pointercancel', () => { if (padPress) { clearTimeout(padPress.timer); padPress = null; } });
function padClearTap(i) { if (padSure === i) { Object.assign(PADS[i], { clipId: null, lane: null, playing: false, queued: null, fx: null, snd: null }); padSure = -1; savePads(); } else { padSure = i; setTimeout(() => { if (padSure === i) { padSure = -1; padsDirty = true; } }, 2500); } padsDirty = true; }


// ---------- moving a pad (Terry, 10 December: put the pads in any order, by type or however you need them)
// "Move this pad…" in its sheet, then tap where it should go: it swaps places with the pad there (or moves into an
// empty one). Everything about a pad goes with it: what it plays, its sound settings, its turnaround, and whether it's
// playing. Sections keep their own copy of each pad's settings (14-song.js), so moving pads doesn't change them.
function padMoveStart(i) {
  closePadSheet(); padClear = false; padSure = -1; padMove = i; padsDirty = true;
  flash('Tap where pad ' + (i + 1) + ' should go. It swaps with the pad there.');
}
function padMoveTo(j) {
  const i = padMove; padMove = -1; padsDirty = true;
  if (i < 0 || i === j) { flash('Pad ' + (i + 1) + ' stays where it was'); return; }
  [PADS[i], PADS[j]] = [PADS[j], PADS[i]];
  if (SK.pad === i) SK.pad = j; else if (SK.pad === j) SK.pad = i;
  saveSK(); savePads();
  // each place has its own channel strip (RIGS): set both to the sound of the pad now there
  if (ac && G0) { applyPadFx(i); applyPadFx(j); }
  const filled = PADS[i].clipId && clipById(PADS[i].clipId);
  flash(filled ? 'Pads ' + (i + 1) + ' and ' + (j + 1) + ' swapped' : 'Moved to pad ' + (j + 1));
}
