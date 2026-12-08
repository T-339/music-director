// 10-sketch.js: The sketch pad: XY square, live notes, recording a new catch, the gradient drawing.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- the sketch pad: a Kaoss-style XY square for one pad
// Pick a pad and what each axis does. "Play notes" turns the square into an instrument with that pad's sound;
// every other choice bends the pad's own loop (filter, echo, beat repeat, transpose…). Record turns what you play into a new catch.
const SK_AXES = [
  ['pitch', 'Play notes (in key)'], ['tone', 'Filter: dark ↔ bright'], ['res', 'Filter resonance'], ['delay', 'Echo'], ['reverb', 'Reverb'],
  ['vol', 'Volume'], ['pan', 'Pan'], ['drive', 'Distortion'], ['repeat', 'Beat repeat / note repeat'], ['transpose', 'Transpose (in key)']
];
const SK = { pad: -1, x: 'pitch', y: 'tone', hold: false, active: false, vx: 0.5, vy: 0.5, note: null, rec: false, recFrom: 0, take: null, trail: [], rep: null, noteRep: 0, lastNoteAbs: -1 };
try { const sv = JSON.parse(localStorage.getItem('music-director-sketch') || 'null'); if (sv) { SK.x = sv.x || SK.x; SK.y = sv.y || SK.y; SK.pad = sv.pad ?? -1; SK.hold = !!sv.hold; } } catch (e) {}
const saveSK = () => { try { localStorage.setItem('music-director-sketch', JSON.stringify({ x: SK.x, y: SK.y, pad: SK.pad, hold: SK.hold })); } catch (e) {} };
const skPlayMode = () => SK.x === 'pitch' || SK.y === 'pitch';
function skVal(axis) { return SK.x === axis ? SK.vx : SK.y === axis ? SK.vy : null; }
function repeatSteps(v) { return v == null || v < 0.2 ? 0 : v < 0.45 ? 4 : v < 0.7 ? 2 : 1; }
function transposeDeg(v) { return v == null ? 0 : Math.round(v * 14 - 7); }
// what the square is adding on top of a pad's own settings right now
function skOverrides(i) {
  const on = SK.active || SK.hold;
  if (!on) return null;
  const keys = typeof KB !== 'undefined' && KB.held.size > 0;
  if (i === 'live' ? !(skPlayMode() || keys) : (skPlayMode() || keys || i !== SK.pad)) return null;
  const o = {}; const v = (a) => skVal(a);
  if (v('tone') != null) o.tone = v('tone'); if (v('res') != null) o.res = v('res'); if (v('delay') != null) o.delay = v('delay'); if (v('reverb') != null) o.reverb = v('reverb');
  if (v('vol') != null) o.vol = v('vol') * 1.3; if (v('pan') != null) o.pan = v('pan') * 2 - 1; if (v('drive') != null) o.drive = v('drive');
  return o;
}
function liveFxOn(i) { const o = skOverrides(i); return !!o && Object.keys(o).length > 0; }
// scale notes in the band's key, around a centre note
function keyNotes(centre) {
  const pcs = (MODES[st.scale] || MODES.aeolian).map((x) => (st.key + x) % 12), isK = (m) => pcs.includes(((m % 12) + 12) % 12);
  let lo = centre; for (let n = 0; n < 7;) { lo--; if (isK(lo)) n++; } while (!isK(lo)) lo--;
  const out = []; for (let m = lo; out.length < 15; m++) if (isK(m)) out.push(m); return out;
}
function degShift(m, deg) {
  if (!deg) return m; const pcs = (MODES[st.scale] || MODES.aeolian).map((x) => (st.key + x) % 12), isK = (n) => pcs.includes(((n % 12) + 12) % 12);
  let n = m; if (!isK(n)) return m + deg; const dir = Math.sign(deg); for (let k = 0; k < Math.abs(deg);) { n += dir; if (isK(n)) k++; } return n;
}
// the sound the square plays with: the pad's layer, its first note as the template
function skSource() {
  const p = PADS[SK.pad], c = p && p.clipId && clipById(p.clipId); if (!c) return null;
  const lane = p.lane || Object.keys(LANES).find((k) => c.layers[k] && c.keep[k] && c.layers[k].length && k !== 'drums') || Object.keys(c.layers).find((k) => c.layers[k].length);
  const evs = (c.layers[lane] || []); if (!evs.length) return null;
  const ms = evs.filter((e) => !isDrum(e)).map((e) => e.m + (st.key - c.key)).sort((a, b) => a - b);
  return { c, lane, tpl: evs[0], centre: ms.length ? ms[Math.floor(ms.length / 2)] : 60, drums: lane === 'drums' };
}
// ---------- live notes: each one goes through its own gate so lifting your finger cuts it cleanly
function playLive(ev, t) {
  const rig = padRig('live'), gates = [], memo = {};
  const gate = (key, dest) => { if (memo[key]) return memo[key]; const g = ac.createGain(); g.connect(dest); gates.push(g); memo[key] = g; return g; };
  const lay = {}; for (const k of Object.keys(G0.lay)) Object.defineProperty(lay, k, { get: () => gate('lay.' + k, rig.strip('lay.' + k)) });
  const saved = { lay: G.lay, duck: G.duck, duckPad: G.duckPad, guitarIn: G.guitarIn, verbIn: G.verbIn, dlyIn: G.dlyIn, gateIn: G.gateIn };
  G.lay = lay; G.duck = gate('duck', rig.strip('duck')); G.duckPad = gate('duckPad', rig.strip('duckPad')); G.guitarIn = gate('guitarIn', rig.strip('guitarIn'));
  G.verbIn = gate('verbIn', rig.sends.verbIn); G.dlyIn = gate('dlyIn', rig.sends.dlyIn); G.gateIn = gate('gateIn', rig.sends.gateIn);
  const prev = CUR_PAD; CUR_PAD = 'live'; LIVE_FAST = true;
  try { playClipEvent(ev, t, 0); } finally { Object.assign(G, saved); CUR_PAD = prev; LIVE_FAST = false; }
  return gates;
}
function stepPos(t) { const sx = 60 / st.bpm / 4; return absStep() - (nextTime - t) / sx; }
function skNoteAt() {
  const src = skSource(); if (!src) return null;
  const v = SK.x === 'pitch' ? SK.vx : SK.vy;
  if (src.drums) { const row = clamp(Math.floor(v * DROWS.length), 0, DROWS.length - 1); return { drumRow: row, key: 'd' + row }; }
  const notes = keyNotes(src.centre), m = degShift(notes[clamp(Math.floor(v * notes.length), 0, notes.length - 1)], transposeDeg(skVal('transpose')));
  return { m, key: 'm' + m };
}
function skStartNote(t) {
  const src = skSource(), n = skNoteAt(); if (!src || !n) return;
  if (!ac) buildGraph(); if (ac.state === 'suspended') ac.resume();
  t = t || ac.currentTime + 0.005;
  const ev = Object.assign({}, src.tpl, { lane: src.lane, rel: 0, d: 64, v: 0.95, under: false });
  if (src.drums) { ev.d = 1; setRowOnEvent(ev, n.drumRow); } else ev.m = n.m;
  skReleaseNote(t);
  const gates = playLive(ev, t);
  SK.note = { key: n.key, gates, ev, pos: SK.rec ? stepPos(t) : null };
  if (src.drums) SK.note.oneShot = true;
}
function skReleaseNote(t) {
  const nt = SK.note; if (!nt) return; SK.note = null;
  t = t || ac.currentTime;
  if (!nt.oneShot) for (const g of nt.gates) { g.gain.setValueAtTime(1, t); g.gain.setTargetAtTime(0, t, 0.03); }
  if (SK.rec && nt.pos != null) {
    const start = Math.round(nt.pos) - SK.recFrom, len = nt.oneShot ? 1 : Math.max(1, Math.round(stepPos(t) - nt.pos));
    if (start >= 0) SK.take.push(Object.assign({}, nt.ev, { rel: start, d: len }));
  }
}
// called every step by the clock: note repeat for the live voice
function skStep(abs, t) {
  if (SK.rec && SK.recEnd && abs >= SK.recEnd) { const e = SK.recEnd; setTimeout(() => skStopRecord(e), 0); SK.recEnd = 0; }
  if (!SK.active) return;
  const R = repeatSteps(skVal('repeat'));
  if (!R || abs % R !== 0) return;
  if (skPlayMode()) skStartNote(t);
  if (KB.held.size) kbRepeat(t);
}
// beat repeat on the target pad's loop: which step of the loop to play now
function skRepeatRel(i, c, p, abs) {
  if (!(SK.active || SK.hold) || skPlayMode() || KB.held.size || i !== SK.pad) { if (i === SK.pad) SK.rep = null; return null; }
  const R = repeatSteps(skVal('repeat')); if (!R) { SK.rep = null; return null; }
  const L = loopOf(c);
  if (!SK.rep || SK.rep.R !== R) { const cur = L.st0 + (((abs - p.start) % L.len) + L.len) % L.len; SK.rep = { R, a0: abs, rel0: cur - ((cur - L.st0) % R) }; }
  return SK.rep.rel0 + (abs - SK.rep.a0) % R;
}
// ---------- recording what you play into a new catch
function skRecord() {
  if (SK.rec) return skStopRecord();
  const src = skSource(); if (!src) { flash('Pick a pad for the sketch pad first'); return; }
  if (!playing) { bandWanted = false; state.bandOn = false; startMusic(); }
  else if (nothingRunning()) rephaseClock(true);
  const m = masterCycle(null, false), abs = absStep();
  SK.rec = true; SK.take = []; SK.recLoop = m ? m.len : 16;
  SK.recFrom = m ? nextBoundary(abs, m.s, m.len) : (state.bar + 1) * 16;
  SK.recEnd = st.recLoops ? SK.recFrom + st.recLoops * SK.recLoop : 0;
  renderSketchCtl(); flash(m ? 'Recording starts at the top of the next loop: watch the bar above the square.' : 'Recording starts at the next bar: watch the bar above the square.');
}
function skStopRecord(endAt) {
  if (endAt != null) {
    // stopping on its own: notes still held are written up to the loop line and keep sounding
    for (const n of [SK.note, ...KB.held.values()]) { if (!n || n.pos == null) continue; const start = Math.round(n.pos) - SK.recFrom; if (start >= 0 && start < endAt - SK.recFrom) SK.take.push(Object.assign({}, n.ev, { rel: start, d: Math.max(1, endAt - SK.recFrom - start) })); n.pos = null; }
  } else { if (SK.note) skReleaseNote(ac.currentTime); for (const id of [...KB.held.keys()]) kbNoteOff(id); }
  SK.rec = false;
  const src = skSource(), take = SK.take || []; SK.take = null;
  const endAbs = endAt != null ? endAt : Math.max(absStep(), SK.recFrom + 1); let lenSteps = endAbs - SK.recFrom;
  // round the take up to whole loops so it sits in step with what you played over
  if (SK.recLoop >= 16) lenSteps = Math.ceil(lenSteps / SK.recLoop) * SK.recLoop;
  const bars = Math.max(1, Math.ceil(lenSteps / 16));
  if (!take.length) { flash('Nothing recorded: no notes were played'); renderSketchCtl(); return; }
  const layers = {}; for (const e of take) { if (e.rel >= bars * 16) continue; (layers[e.lane] = layers[e.lane] || []).push(Object.assign({}, e, { d: Math.min(e.d, bars * 16 - e.rel) })); }
  const keep = {}; for (const k in layers) keep[k] = true;
  const firstBar = Math.floor(SK.recFrom / 16), chords = []; for (let b = 0; b < bars; b++) chords.push(chordLabel(chordAt(firstBar + b)));
  const c = { id: Date.now() + '' + Math.floor(Math.random() * 1000), name: 'Sketch ' + new Date().toLocaleTimeString('en-GB', { hour: '2-digit', minute: '2-digit' }), bars, key: st.key, scale: st.scale, bpm: st.bpm, chords, layers, keep, stars: 0, saved: true, made: Date.now() };
  clips.unshift(c); saveClips(); renderShelf();
  const free = PADS.findIndex((p) => !p.clipId || !clipById(p.clipId));
  if (free >= 0) { Object.assign(PADS[free], { clipId: c.id, lane: null, playing: false, queued: null, fx: null, snd: null }); savePads(); padsDirty = true; }
  flash('Recorded ' + bars + ' bar' + (bars > 1 ? 's' : '') + ' (' + take.length + ' notes) as "' + c.name + '"' + (free >= 0 ? ', now on pad ' + (free + 1) : '') + '. Edit it in Capture.');
  renderSketchCtl();
}
// ---------- drawing the square: a colour-picker gradient with your finger's glow on top
let skCv = null, skDirty = true, skBg = null;
function drawSketch() {
  skDirty = false; skCv = skCv || $('#skCv'); if (!skCv || skCv.offsetParent === null) return;
  const W = skCv.clientWidth, H = skCv.clientHeight, dpr = Math.min(devicePixelRatio || 1, 2);
  if (skCv.width !== Math.round(W * dpr)) { skCv.width = Math.round(W * dpr); skCv.height = Math.round(H * dpr); }
  const g = skCv.getContext('2d'); g.setTransform(dpr, 0, 0, dpr, 0, 0);
  // the colour gradient is painted once and reused, so drawing each frame stays light and your touches get through quickly
  if (!skBg || skBg.width !== skCv.width || skBg.height !== skCv.height) {
    skBg = document.createElement('canvas'); skBg.width = skCv.width; skBg.height = skCv.height; const b = skBg.getContext('2d'); b.setTransform(dpr, 0, 0, dpr, 0, 0);
    const hue = b.createLinearGradient(0, 0, W, 0); for (let k = 0; k <= 6; k++) hue.addColorStop(k / 6, 'hsl(' + (k * 60 + 190) % 360 + ',95%,52%)');
    b.fillStyle = hue; b.fillRect(0, 0, W, H);
    const sh = b.createLinearGradient(0, 0, 0, H); sh.addColorStop(0, 'rgba(255,255,255,0.55)'); sh.addColorStop(0.45, 'rgba(255,255,255,0)'); sh.addColorStop(0.55, 'rgba(0,0,0,0)'); sh.addColorStop(1, 'rgba(0,0,0,0.85)');
    b.fillStyle = sh; b.fillRect(0, 0, W, H);
  }
  g.setTransform(1, 0, 0, 1, 0, 0); g.drawImage(skBg, 0, 0); g.setTransform(dpr, 0, 0, dpr, 0, 0);
  // note lanes when an axis plays notes
  const src = skSource();
  if (src && skPlayMode()) {
    const n = src.drums ? DROWS.length : 15, alongX = SK.x === 'pitch', labels = src.drums ? DROWS.map((d) => d[1]) : keyNotes(src.centre).map((m) => NOTE[((m % 12) + 12) % 12]);
    g.strokeStyle = 'rgba(10,13,27,0.35)'; g.lineWidth = 1; g.font = "700 11px 'IBM Plex Mono', monospace";
    const lab = (txt, x, y) => { g.fillStyle = 'rgba(10,13,27,0.7)'; const w = g.measureText(txt).width; g.fillRect(x - 2, y - 11, w + 4, 14); g.fillStyle = '#ffffff'; g.fillText(txt, x, y); };
    for (let k = 0; k < n; k++) { const a = k / n; if (alongX) { if (k) { g.beginPath(); g.moveTo(a * W, 0); g.lineTo(a * W, H); g.stroke(); } lab(labels[k], a * W + 3, H - 6); } else { const y = H - a * H; if (k) { g.beginPath(); g.moveTo(0, y); g.lineTo(W, y); g.stroke(); } lab(labels[k], 5, y - 4); } }
  }
  // trail and finger
  const now = performance.now(); SK.trail = SK.trail.filter((p) => now - p.t < 700);
  for (const p of SK.trail) { const a = 1 - (now - p.t) / 700; g.fillStyle = 'rgba(255,255,255,' + (a * 0.35) + ')'; g.beginPath(); g.arc(p.x * W, (1 - p.y) * H, 6 + 10 * a, 0, Math.PI * 2); g.fill(); }
  if (SK.active || SK.hold) { const x = SK.vx * W, y = (1 - SK.vy) * H; g.strokeStyle = '#ffffff'; g.lineWidth = 3; g.beginPath(); g.arc(x, y, 20, 0, Math.PI * 2); g.stroke(); g.fillStyle = 'rgba(255,255,255,0.5)'; g.beginPath(); g.arc(x, y, 8, 0, Math.PI * 2); g.fill(); g.strokeStyle = 'rgba(255,255,255,0.5)'; g.lineWidth = 1; g.beginPath(); g.moveTo(x, 0); g.lineTo(x, H); g.moveTo(0, y); g.lineTo(W, y); g.stroke(); }
  if (SK.rec) { g.fillStyle = '#ff4d73'; g.beginPath(); g.arc(W - 18, 18, 8, 0, Math.PI * 2); g.fill(); }
  // keys you're holding, shown big
  if (KB.held.size) { const names = [...new Set([...KB.held.values()].sort((a, b) => a.m - b.m).map((n) => kbLabel(n.m)))].join('  '); g.font = "700 30px 'Chakra Petch', sans-serif"; const w = g.measureText(names).width; g.fillStyle = 'rgba(10,13,27,0.72)'; g.fillRect(10, 10, w + 20, 44); g.fillStyle = '#ffffff'; g.fillText(names, 20, 43); }
  const ro = $('#skRead'); if (ro) ro.textContent = skReadout();
}
function axisText(axis, v) {
  if (v == null) return '';
  switch (axis) {
    case 'pitch': { const n = skNoteAt(); return n ? (n.m != null ? NOTE[((n.m % 12) + 12) % 12] + (Math.floor(n.m / 12) - 1) : DROWS[n.drumRow][1]) : '–'; }
    case 'tone': return v >= 0.99 ? 'open' : Math.round(toneHz(v)) + ' Hz';
    case 'repeat': { const R = repeatSteps(v); return R === 0 ? 'off' : R === 4 ? 'every beat' : R === 2 ? 'every ½ beat' : 'every 16th'; }
    case 'transpose': { const d = transposeDeg(v); return (d > 0 ? '+' : '') + d + ' steps'; }
    case 'pan': return Math.abs(v - 0.5) < 0.02 ? 'centre' : (v < 0.5 ? 'left ' : 'right ') + Math.round(Math.abs(v * 2 - 1) * 100) + '%';
    default: return Math.round(v * 100) + '%';
  }
}
function skReadout() { if (SK.rec && playing && ac && stepPos(ac.currentTime) < SK.recFrom) return 'Get ready: recording starts at the top of the loop.'; const lab = (a) => (SK_AXES.find((x) => x[0] === a) || [, a])[1].split(':')[0].split(' (')[0]; return (SK.active || SK.hold) ? 'Across: ' + lab(SK.x) + ' ' + axisText(SK.x, SK.vx) + '   ·   Up: ' + lab(SK.y) + ' ' + axisText(SK.y, SK.vy) : 'Touch and drag in the square.'; }
// the loop timeline above the square: where you are in the loop, and when recording starts
function drawSkTime() {
  const cv = $('#skTime'); if (!cv || cv.offsetParent === null) return;
  const W = cv.clientWidth, H = cv.clientHeight, dpr = Math.min(devicePixelRatio || 1, 2);
  if (cv.width !== Math.round(W * dpr)) { cv.width = Math.round(W * dpr); cv.height = Math.round(H * dpr); }
  const g = cv.getContext('2d'); g.setTransform(dpr, 0, 0, dpr, 0, 0);
  g.fillStyle = '#0a0d1b'; g.fillRect(0, 0, W, H);
  const m = playing ? masterCycle(null, false) : null, len = m ? m.len : 16, s0 = m ? m.s : 0;
  const pos = playing && ac ? stepPos(ac.currentTime) : null;
  const inLoop = pos == null ? null : ((pos - s0) % len + len) % len;
  // recording: shade what has been recorded in this pass
  const armed = SK.rec && pos != null && pos < SK.recFrom, recording = SK.rec && pos != null && pos >= SK.recFrom;
  const T = 20; g.fillStyle = '#121733'; g.fillRect(0, T, W, H - T);
  if (recording) { g.fillStyle = 'rgba(255,77,115,0.35)'; g.fillRect(0, T, (inLoop / len) * W, H - T); }
  // bars and beats
  for (let k = 0; k <= len; k++) {
    const x = Math.round((k / len) * W) + 0.5;
    if (k % 16 === 0) { g.fillStyle = '#c5cbe6'; g.fillRect(x - 0.5, T, 2, H - T); if (k < len) { g.font = "700 11px 'IBM Plex Mono', monospace"; g.fillText('bar ' + (k / 16 + 1), x + 4, T + 13); } }
    else if (k % 4 === 0) { g.fillStyle = '#4a5488'; g.fillRect(x, H - 12, 1, 12); }
  }
  // the marker
  if (inLoop != null) { const x = (inLoop / len) * W; g.fillStyle = recording ? '#ff4d73' : '#ffd34d'; g.fillRect(x - 2, T, 4, H - T); g.beginPath(); g.moveTo(x - 7, H); g.lineTo(x + 7, H); g.lineTo(x, H - 9); g.closePath(); g.fill(); }
  // labels on the right
  g.font = "700 12px 'Chakra Petch', sans-serif"; g.textAlign = 'right';
  let txt = !playing ? 'Not playing' : m ? 'Loop: ' + (len % 16 ? len / 4 + ' beats' : len / 16 + ' bar' + (len > 16 ? 's' : '')) : 'No loop playing: bars';
  if (armed) { const beats = Math.ceil((SK.recFrom - pos) / 4); txt = '● Recording in ' + beats + ' beat' + (beats === 1 ? '' : 's') + (SK.recEnd ? ' · ' + (st.recLoops === 1 ? '1 loop' : st.recLoops + ' loops') : ''); g.fillStyle = (Math.floor(pos / 2) % 2) ? '#ff4d73' : '#ffffff'; }
  else if (recording) { const b = Math.floor((pos - SK.recFrom) / 16) + 1, tot = SK.recEnd ? Math.ceil((SK.recEnd - SK.recFrom) / 16) : 0; txt = '● REC · bar ' + b + (tot ? ' of ' + tot : ''); g.fillStyle = '#ff4d73'; }
  else g.fillStyle = '#9aa3c2';
  g.fillText(txt, W - 6, 15); g.textAlign = 'left';
}
function skApply() { if (ac && G0) { if (SK.pad >= 0) { padRig(SK.pad); applyPadFx(SK.pad); } padRig('live'); applyPadFx('live'); } }
function skPointer(e, kind) {
  const r = skCv.getBoundingClientRect(), x = clamp((e.clientX - r.left) / r.width, 0, 1), y = clamp(1 - (e.clientY - r.top) / r.height, 0, 1);
  if (kind === 'down') { if (skSource() == null) { flash('Pick a pad above the square first'); return; } try { skCv.setPointerCapture(e.pointerId); } catch (x2) {} SK.active = true; SK.rep = null; if (!ac) buildGraph(); }
  if (!SK.active) return;
  SK.vx = x; SK.vy = y; SK.trail.push({ x, y, t: performance.now() });
  skApply();
  if (skPlayMode()) { const n = skNoteAt(); const R = repeatSteps(skVal('repeat')); if (kind === 'down' || (n && SK.note && n.key !== SK.note.key && !R) || (!SK.note && !R)) skStartNote(); }
  if (kind === 'up') { SK.active = false; if (skPlayMode()) skReleaseNote(); if (!SK.hold) { SK.rep = null; } skApply(); }
  skDirty = true;
}
// how long a recording runs: a set number of loops (stops itself, right on the loop line) or until you press stop
function recLenCtl(box) {
  const w = document.createElement('div'); w.className = 'cbtns reclen';
  const l = document.createElement('span'); l.className = 'note'; l.textContent = 'Record for:'; w.appendChild(l);
  for (const [v, t] of [[1, '1 loop'], [2, '2 loops'], [4, '4 loops'], [0, 'Until I stop']]) { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn'; b.textContent = t; b.setAttribute('aria-pressed', String((st.recLoops ?? 1) === v)); b.addEventListener('click', () => { st.recLoops = v; save(); renderSketchCtl(); songDirty = true; }); w.appendChild(b); }
  box.appendChild(w);
}
function renderSketchCtl() {
  const box = $('#skCtl'); if (!box) return; box.textContent = '';
  const row1 = document.createElement('div'); row1.className = 'skrow';
  const sel = (id, label, opts, val, fn) => { const w = document.createElement('label'); w.className = 'sksel'; w.htmlFor = id; const sp = document.createElement('span'); sp.textContent = label; const s = document.createElement('select'); s.id = id; for (const [v, t] of opts) { const o = document.createElement('option'); o.value = v; o.textContent = t; if (String(v) === String(val)) o.selected = true; s.appendChild(o); } s.addEventListener('change', () => fn(s.value)); w.append(sp, s); return w; };
  const padOpts = [[-1, 'Pick a pad…']].concat(PADS.map((p, i) => { const c = p.clipId && clipById(p.clipId); return c ? [i, 'Pad ' + (i + 1) + ': ' + c.name + (p.lane ? ' · ' + LAYER_NAMES[p.lane] : '')] : null; }).filter(Boolean));
  row1.appendChild(sel('skPad', 'Pad', padOpts, SK.pad, (v) => { SK.pad = +v; SK.rep = null; saveSK(); skApply(); renderSketchCtl(); renderKeys(); skDirty = true; }));
  row1.appendChild(sel('skX', 'Across (left → right)', SK_AXES, SK.x, (v) => { SK.x = v; if (SK.y === v) SK.y = v === 'tone' ? 'delay' : 'tone'; saveSK(); renderSketchCtl(); skApply(); skDirty = true; }));
  row1.appendChild(sel('skY', 'Up (bottom → top)', SK_AXES, SK.y, (v) => { SK.y = v; if (SK.x === v) SK.x = v === 'pitch' ? 'tone' : 'pitch'; saveSK(); renderSketchCtl(); skApply(); skDirty = true; }));
  box.appendChild(row1);
  const row2 = document.createElement('div'); row2.className = 'cbtns';
  const mk = (label, fn, cls, pressed) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (cls ? ' ' + cls : ''); b.textContent = label; if (pressed != null) b.setAttribute('aria-pressed', String(pressed)); b.addEventListener('click', fn); row2.appendChild(b); return b; };
  const p = PADS[SK.pad];
  if (p && p.clipId) mk(p.playing ? '■ Stop pad ' + (SK.pad + 1) : '▶ Start pad ' + (SK.pad + 1), () => { togglePad(SK.pad); renderPads(); setTimeout(renderSketchCtl, 30); });
  mk('Hold', () => { SK.hold = !SK.hold; if (!SK.hold) { SK.rep = null; skApply(); } saveSK(); renderSketchCtl(); skDirty = true; }, '', SK.hold);
  mk('Notes + filter', () => { SK.x = 'pitch'; SK.y = 'tone'; saveSK(); renderSketchCtl(); skDirty = true; });
  mk('Filter sweep', () => { SK.x = 'tone'; SK.y = 'res'; saveSK(); renderSketchCtl(); skDirty = true; });
  mk('Stutter + echo', () => { SK.x = 'repeat'; SK.y = 'delay'; saveSK(); renderSketchCtl(); skDirty = true; });
  mk(SK.rec ? '■ Stop recording' : '● Record what I play', skRecord, 'rec' + (SK.rec ? ' on' : ''));
  box.appendChild(row2);
  recLenCtl(box);
  const hint = document.createElement('p'); hint.className = 'note';
  hint.textContent = 'While you hold keys below, the square shapes the keys\' sound instead. ' + (skPlayMode() ? 'Play notes: the square becomes an instrument with this pad\'s sound, in the band\'s key. Slide to change note; add "Beat repeat" on the other axis for rolls. Play over your other pads.' : (p && !p.playing ? 'Start the pad to hear the square bend its loop. ' : '') + 'The square bends this pad\'s own loop while your finger is down' + (SK.hold ? ' and stays put when you let go (Hold is on).' : '; let go and it springs back. Turn on Hold to leave it where you left it.'));
  box.appendChild(hint);
}

skCv = $('#skCv');
skCv.addEventListener('pointerdown', (e) => { e.preventDefault(); skPointer(e, 'down'); });
skCv.addEventListener('pointermove', (e) => { if (SK.active) skPointer(e, 'move'); });
skCv.addEventListener('pointerup', (e) => skPointer(e, 'up'));
skCv.addEventListener('pointercancel', (e) => skPointer(e, 'up'));
skCv.addEventListener('contextmenu', (e) => e.preventDefault());
if (window.ResizeObserver) new ResizeObserver(() => { skDirty = true; }).observe(skCv);
