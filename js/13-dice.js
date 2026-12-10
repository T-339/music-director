// 13-dice.js: Dice and styles: randomise the band's sounds, undo, lock.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- dice and styles for the band's sounds
const SND_KEYS = ['drumKit', 'bassInst', 'padInst', 'arpInst', 'rhythmInst', 'acInst'];
const STYLES = {
  'Synthwave': { drumKit: 'gated', bassInst: 'pulse', padInst: 'saw', arpInst: 'square', rhythmInst: 'chug', acInst: 'pluck', leads: ['synth', 'guitar', 'square'] },
  'Industrial': { drumKit: 'industrial', bassInst: 'grit', padInst: 'organ', arpInst: 'lofi', rhythmInst: 'chug', acInst: 'pluck', leads: ['guitar', 'synth', 'brass'] },
  'Trance': { drumKit: 'tight', bassInst: 'pulse', padInst: 'supersaw', arpInst: 'supersaw', rhythmInst: 'off', acInst: 'pluck', leads: ['supersaw', 'square'] },
  'Bossa nova': { drumKit: 'brushes', bassInst: 'upright', padInst: 'strings', arpInst: 'nylon', rhythmInst: 'bossa', acInst: 'nylon', leads: ['nylon', 'organ', 'bell'] },
  'Country': { drumKit: 'brushes', bassInst: 'upright', padInst: 'drawbar', arpInst: 'pluck', rhythmInst: 'twang', acInst: 'pluck', leads: ['twang', 'organ', 'pluck'] },
  'Cinematic': { drumKit: 'heavy', bassInst: 'sub', padInst: 'choir', arpInst: 'bell', rhythmInst: 'sustain', acInst: 'nylon', leads: ['choir', 'brass', 'bell'] },
  'Lo-fi': { drumKit: 'tight', bassInst: 'sub', padInst: 'drawbar', arpInst: 'lofi', rhythmInst: 'off', acInst: 'nylon', leads: ['lofi', 'bell', 'nylon'] },
  'Heavy rock': { drumKit: 'heavy', bassInst: 'pick', padInst: 'organ', arpInst: 'pluck', rhythmInst: 'gallop', acInst: 'pluck', leads: ['guitar', 'brass'] }
};
const LOCK_KEY = { drums: 'drumKit', bass: 'bassInst', pad: 'padInst', arp: 'arpInst', guitar: 'rhythmInst', acoustic: 'acInst' };
let sndUndo = null;
function sndSnapshot() { const o = {}; for (const k of SND_KEYS) o[k] = st[k]; o.leads = Object.assign({}, st.leads); o.layFx = JSON.parse(JSON.stringify(st.layFx || {})); return o; }
const locked = (lane) => !!(st.sndLock && st.sndLock[lane]);
function applyLeads(list) { if (locked('lead') && locked('rise')) return; for (const k in LEADS) st.leads[k] = list.includes(k); if (voices.lead) voices.lead.inst = list[0]; if (voices.rise) voices.rise.inst = list[1] || list[0]; }
function sndSummary() { return ['drums', 'bass', 'pad', 'guitar', 'lead'].map((k) => soundName(k)).join(' · '); }
function applyStyle(name) {
  const S = STYLES[name]; sndUndo = sndSnapshot();
  for (const lane in LOCK_KEY) if (!locked(lane)) st[LOCK_KEY[lane]] = S[LOCK_KEY[lane]];
  applyLeads(S.leads); save(); renderSounds(); flash(name + ': ' + sndSummary());
}
function randomiseSounds(shape) {
  sndUndo = sndSnapshot();
  for (const lane in LOCK_KEY) { if (locked(lane)) continue; const opts = SOUND_OPTS[lane][1].map((o) => o[0]).filter((v) => v !== 'off' || Math.random() < 0.15); st[LOCK_KEY[lane]] = pick(opts); }
  const all = Object.keys(LEADS); const n = 2 + Math.floor(Math.random() * 2), chosen = []; while (chosen.length < n) { const k = pick(all); if (!chosen.includes(k)) chosen.push(k); } applyLeads(chosen);
  if (shape) {
    st.layFx = st.layFx || {};
    for (const lane of SOUND_LANES) {
      if (locked(lane)) continue;
      const low = lane === 'bass' || lane === 'drums';
      st.layFx[lane] = { low: Math.round(rnd(-3, 4) * 2) / 2, mid: Math.round(rnd(-3, 3) * 2) / 2, high: Math.round(rnd(-4, 3) * 2) / 2, tone: Math.random() < 0.35 ? rnd(0.55, 0.9) : 1, res: Math.random() < 0.3 ? rnd(0.05, 0.35) : 0,
        drive: Math.random() < (lane === 'guitar' || lane === 'bass' ? 0.5 : 0.2) ? rnd(0.05, 0.45) : 0, reverb: Math.random() < 0.5 ? rnd(0.05, 0.4) : 0, delay: !low && Math.random() < 0.4 ? rnd(0.05, 0.35) : 0, pan: low ? 0 : Math.round(rnd(-0.45, 0.45) * 20) / 20 };
      applyLayFx(lane);
    }
  }
  save(); renderSounds(); flash('🎲 ' + sndSummary());
}
function undoSounds() { if (!sndUndo) return; const u = sndUndo; sndUndo = null; for (const k of SND_KEYS) st[k] = u[k]; st.leads = u.leads; st.layFx = u.layFx; if (G && G.layStrip) for (const l of SOUND_LANES) applyLayFx(l); save(); renderSounds(); flash('Sounds put back'); }
function renderSoundTools() {
  const box = $('#soundTools'); if (!box) return; box.textContent = '';
  const mk = (label, fn, cls, dis) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (cls ? ' ' + cls : ''); b.textContent = label; if (dis) b.disabled = true; b.addEventListener('click', fn); box.appendChild(b); return b; };
  mk('🎲 Surprise me', () => randomiseSounds(false), 'hot'); mk('🎲 Surprise me (and shape them)', () => randomiseSounds(true), 'hot'); mk('↶ Undo', undoSounds, '', !sndUndo);
  const st2 = $('#soundStyles'); if (!st2) return; st2.textContent = '';
  const l = document.createElement('span'); l.className = 'note'; l.textContent = 'Or pick a style:'; st2.appendChild(l);
  for (const name in STYLES) { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn'; b.textContent = name; b.addEventListener('click', () => applyStyle(name)); st2.appendChild(b); }
}

function renderSounds() {
  renderSoundTools();
  const box = $('#soundGrid'); if (!box) return; box.textContent = '';
  for (const k of SOUND_LANES) {
    const b = document.createElement('button'); b.type = 'button'; b.className = 'sndbtn'; b.style.setProperty('--lc', LCOL[k]);
    const h = document.createElement('b'); h.textContent = LAYER_NAMES[k]; const sm = document.createElement('small'); sm.textContent = soundName(k);
    const fxOn = Object.keys(padFxDefault()).some((x) => x !== 'vol' && Math.abs((layFx(k)[x]) - padFxDefault()[x]) > 0.001); if (fxOn) { const m = document.createElement('i'); m.textContent = 'FX'; b.appendChild(m); }
    if (st.sndLock && st.sndLock[k]) { const lk = document.createElement('i'); lk.className = 'lk'; lk.textContent = '🔒'; b.appendChild(lk); }
    b.append(h, sm); b.addEventListener('click', () => openLaySheet(k)); box.appendChild(b);
  }
}
// hear a layer straight away with its current sound
function hearLayer(k) {
  if (!ac) buildGraph(); if (ac.state === 'suspended') ac.resume();
  const t0 = ac.currentTime + 0.05, sx = 60 / st.bpm / 4, chord = chordAt(state.bar || 0), K = st.key - (st.key > 6 ? 12 : 0), root = 36 + K + chord.tones[0];
  if (k === 'drums') { const kit = st.drumKit, kk = kit === 'industrial' ? [0, 3, 8, 11] : kit === 'brushes' ? [0, 6, 8, 14] : [0, 6, 8], ss = kit === 'brushes' ? [3, 6, 10, 13] : [4, 12];
    for (let s = 0; s < 32; s++) { const t = t0 + s * sx, q = s % 16; if (kk.includes(q)) kick(t, 0.9); if (ss.includes(q)) snare(t, kit === 'brushes' ? 0.6 : 0.85); if (q % 2 === 0) hat(t, q % 4 === 2 ? 1 : 0.6, q === 14 && s > 16); } return; }
  if (k === 'bass') { [0, 0, 7, 12, 0, 7, 10, 12].forEach((iv, i) => bassNote(t0 + i * sx * 2, root + iv, sx * 1.8, 1)); return; }
  if (k === 'pad') { for (const iv of chord.tones) padNote(t0, 60 + K + iv, sx * 24, 1); return; }
  if (k === 'arp') { const tones = [chord.tones[0], chord.tones[1], chord.tones[2], chord.tones[0] + 12]; for (let i = 0; i < 16; i++) { const g = ac.createGain(); g.gain.value = 1; g.connect(G.lay.arp); INST[st.arpInst in INST ? st.arpInst : 'square'](g, t0 + i * sx, 60 + K + tones[i % 4] + (i >= 8 ? 12 : 0), sx * 0.8, 0.8); } return; }
  if (k === 'guitar') { const r = st.rhythmInst, base = 48 + K + chord.tones[0];
    if (r === 'off') { flash('Rhythm guitar is off: pick a style first'); return; }
    if (r === 'bossa') { for (const s of [0, 3, 6, 10, 12, 16, 19, 22, 26, 28]) strum(t0 + s * sx, base, jazzTones(chord).slice(0, 4), sx * 2.4, s % 16 === 0 ? 0.9 : 0.7, 'nylon', G.lay.guitar); return; }
    if (r === 'twang') { for (let s = 0; s < 32; s++) { const q = s % 16, t = t0 + s * sx; if (q === 0 || q === 8) strum(t, base - 12 + (q === 8 ? chord.tones[2] - chord.tones[0] : 0), [0], sx * 3, 0.9, 'twang', G.lay.guitar); if ([4, 6, 12, 14].includes(q)) strum(t, base, [0, chord.tones[1] - chord.tones[0], chord.tones[2] - chord.tones[0], 12], sx * 1.4, q % 8 === 4 ? 0.8 : 0.55, 'twang', G.lay.guitar); } return; }
    const pat = r === 'sustain' ? [0, 8] : r === 'gallop' ? [0, 2, 3, 4, 6, 7, 8, 10, 11, 12, 14, 15] : [0, 1, 2, 3, 6, 8, 9, 10, 11, 14];
    for (let s = 0; s < 16; s++) if (pat.includes(s)) { const acc = s === 0 || s === 8; powerChord(t0 + s * sx, root + 12, sx * (r === 'sustain' ? 8 : acc ? 1.8 : 0.9), acc ? 1 : 0.8, r !== 'sustain' && !acc); } return; }
  if (k === 'lead' || k === 'rise') { const on = leadRotation(); const phrase = [0, 2, 4, 7, 4, 2, 0]; on.slice(0, 3).forEach((ins, j) => phrase.forEach((dg, i) => { const g = ac.createGain(); g.gain.value = 1; g.connect(G.lay[k]); const sc = scale(); INST[ins](g, t0 + (j * 8 + i) * sx * 2, 60 + K + sc[dg % 7] + 12 * Math.floor(dg / 7), sx * 1.8, 0.9); })); return; }
  if (k === 'acoustic') { const ins = st.acInst in INST ? st.acInst : 'pluck', pat = [0, 2, 1, 2, 3, 2, 1, 2], tones = [chord.tones[0], chord.tones[2], chord.tones[1] + 12, chord.tones[0] + 12]; for (let i = 0; i < 16; i++) { const g = ac.createGain(); g.connect(G.lay.acoustic); INST[ins](g, t0 + i * sx * 2, 52 + K + tones[pat[i % 8]], sx * 4, i % 4 === 0 ? 1 : 0.75); } }
}
function openLaySheet(k) {
  const sh = $('#padSheet'); sheetPad = -1; sh.textContent = ''; sh.hidden = false;
  const head = document.createElement('div'); head.className = 'sheethead';
  const tt = document.createElement('div'); const h = document.createElement('h2'); h.textContent = LAYER_NAMES[k] + ' sound'; const sub = document.createElement('div'); sub.className = 'note'; sub.textContent = 'Changes are heard straight away, in the band and in pads of this layer.'; tt.append(h, sub); head.appendChild(tt);
  const done = document.createElement('button'); done.type = 'button'; done.className = 'btn primary'; done.textContent = 'Done'; done.addEventListener('click', () => { sh.hidden = true; renderSounds(); syncMixer(); }); head.appendChild(done);
  sh.appendChild(head);
  // the instrument
  const pick = document.createElement('div'); pick.className = 'cbtns sndpick';
  if (k === 'lead' || k === 'rise') {
    const p = document.createElement('p'); p.className = 'note'; p.textContent = 'The melodies take turns on the voices you switch on (shared by the lead and the rising melody):'; sh.appendChild(p);
    for (const key in LEADS) { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn'; b.textContent = LEADS[key]; b.setAttribute('aria-pressed', String(!!st.leads[key])); b.addEventListener('click', () => { const on = !st.leads[key]; if (!on && leadRotation().length <= 1) { flash('Keep at least one voice on'); return; } st.leads[key] = on; save(); b.setAttribute('aria-pressed', String(on)); if (on) { voices[k === 'lead' ? 'lead' : 'rise'].inst = key; } }); pick.appendChild(b); }
  } else {
    const [key, opts] = SOUND_OPTS[k];
    for (const [v, lab] of opts) { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn'; b.textContent = lab; b.setAttribute('aria-pressed', String(st[key] === v)); b.addEventListener('click', () => { st[key] = v; save(); for (const x of pick.children) x.setAttribute('aria-pressed', String(x === b)); if (v !== 'off') hearLayer(k); }); pick.appendChild(b); }
  }
  sh.appendChild(pick);
  if (typeof gmPanel === 'function') gmPanel(k, sh, pick);   // real (sampled) instruments, 26-samples.js
  const hear = document.createElement('div'); hear.className = 'cbtns';
  const hb = document.createElement('button'); hb.type = 'button'; hb.className = 'btn hot'; hb.textContent = '▶ Hear it'; hb.addEventListener('click', () => hearLayer(k)); hear.appendChild(hb);
  const lb = document.createElement('button'); lb.type = 'button'; lb.className = 'btn'; const lockTxt = () => (st.sndLock && st.sndLock[k] ? '🔒 Kept when randomising' : '🔓 Keep this layer when randomising'); lb.textContent = lockTxt(); lb.setAttribute('aria-pressed', String(!!(st.sndLock && st.sndLock[k])));
  lb.addEventListener('click', () => { st.sndLock = st.sndLock || {}; st.sndLock[k] = !st.sndLock[k]; save(); lb.textContent = lockTxt(); lb.setAttribute('aria-pressed', String(st.sndLock[k])); }); hear.appendChild(lb);
  sh.appendChild(hear);
  // the shaping
  const rows = [
    ['vol', 'Volume (mixer)', 0, 1, 0.05, (v) => Math.round(v * 100) + '%'],
    ['low', 'Bass (low EQ)', -12, 12, 0.5, (v) => (v > 0 ? '+' : '') + v + ' dB'], ['mid', 'Middle (mid EQ)', -12, 12, 0.5, (v) => (v > 0 ? '+' : '') + v + ' dB'], ['high', 'Treble (high EQ)', -12, 12, 0.5, (v) => (v > 0 ? '+' : '') + v + ' dB'],
    ['tone', 'Tone (filter: darker ↔ open)', 0, 1, 0.01, (v) => v >= 0.99 ? 'open' : Math.round(toneHz(v)) + ' Hz'], ['res', 'Filter resonance', 0, 1, 0.01, (v) => Math.round(v * 100) + '%'],
    ['drive', 'Distortion', 0, 1, 0.01, (v) => Math.round(v * 100) + '%'], ['reverb', 'Extra reverb', 0, 1, 0.01, (v) => Math.round(v * 100) + '%'], ['delay', 'Extra echo', 0, 1, 0.01, (v) => Math.round(v * 100) + '%'],
    ['pan', 'Pan (left ↔ right)', -1, 1, 0.05, (v) => Math.abs(v) < 0.03 ? 'centre' : (v < 0 ? 'left ' : 'right ') + Math.round(Math.abs(v) * 100) + '%']
  ];
  st.layFx = st.layFx || {}; const f = layFx(k);
  const grid = document.createElement('div'); grid.className = 'sheetgrid';
  for (const [key, lab, mn, mx, stp, fmt] of rows) {
    const cur = key === 'vol' ? st.mix[k] : f[key];
    const row = document.createElement('div'); row.className = 'row';
    const rh = document.createElement('div'); rh.className = 'rh'; const l = document.createElement('label'); l.htmlFor = 'lfx-' + key; l.textContent = lab; const o = document.createElement('output'); o.textContent = fmt(cur); rh.append(l, o);
    const inp = document.createElement('input'); inp.type = 'range'; inp.id = 'lfx-' + key; inp.min = mn; inp.max = mx; inp.step = stp; inp.value = cur;
    inp.addEventListener('input', () => { const v = +inp.value; o.textContent = fmt(v); if (key === 'vol') { st.mix[k] = v; applyMix(); } else { st.layFx[k] = Object.assign(st.layFx[k] || {}, { [key]: v }); applyLayFx(k); } save(); });
    l.addEventListener('dblclick', () => { const v = key === 'vol' ? 0.8 : padFxDefault()[key]; inp.value = v; inp.dispatchEvent(new Event('input')); });
    row.append(rh, inp); grid.appendChild(row);
  }
  sh.appendChild(grid);
  const rs = document.createElement('div'); rs.className = 'cbtns';
  const rb = document.createElement('button'); rb.type = 'button'; rb.className = 'btn'; rb.textContent = 'Reset the shaping'; rb.addEventListener('click', () => { delete st.layFx[k]; save(); applyLayFx(k); openLaySheet(k); }); rs.appendChild(rb);
  sh.appendChild(rs);
  const tip = document.createElement('p'); tip.className = 'note'; tip.textContent = 'Catches remember the sound they were caught with, so changing it here won\'t change your pads (choose a pad\'s sound by holding the pad). The shaping above does apply to pads of this layer too. Double-tap a setting\'s name to put it back.'; sh.appendChild(tip);
}
function syncMixer() { for (const k in st.mix) { const el = $('#mx_' + k); if (el) { el.value = st.mix[k]; const o = $('#mx_' + k + 'V'); if (o) o.textContent = Math.round(st.mix[k] * 100) + '%'; } } }
// sound choices offered for a pad, by what's in it
function padSoundCats(p, c) {
  const lanes = p.lane ? [p.lane] : Object.keys(c.layers).filter((l) => c.keep[l] && c.layers[l].length); const cats = new Set();
  for (const l of lanes) for (const e of c.layers[l].slice(0, 40)) { const k = eventCat(e); if (k) cats.add(k); }
  return [...cats];
}
const CAT_OPTS = { mel: () => Object.entries(LEADS).concat([['pluck', 'Steel pluck'], ['square', 'Square']]).filter((x, i, a) => a.findIndex((y) => y[0] === x[0]) === i), pad: () => SOUND_OPTS.pad[1], bass: () => SOUND_OPTS.bass[1], drums: () => SOUND_OPTS.drums[1] };
const CAT_NAMES = { mel: 'Melody sound', pad: 'Pad sound', bass: 'Bass sound', drums: 'Drum kit' };
function padSoundPicker(i, c, box) {
  const p = PADS[i]; const cats = padSoundCats(p, c); if (!cats.length) return;
  const wrap = document.createElement('div'); wrap.className = 'skrow';
  for (const cat of cats) {
    const w = document.createElement('label'); w.className = 'sksel'; w.htmlFor = 'psnd-' + cat; const sp = document.createElement('span'); sp.textContent = CAT_NAMES[cat]; const s = document.createElement('select'); s.id = 'psnd-' + cat;
    for (const [v, t] of [['', 'As it was caught']].concat(CAT_OPTS[cat]())) { const o = document.createElement('option'); o.value = v; o.textContent = t; if ((p.snd && p.snd[cat] || '') === v) o.selected = true; s.appendChild(o); }
    if (typeof gmAddOptions === 'function') gmAddOptions(s, cat, (p.snd && p.snd[cat]) || '');
    s.addEventListener('change', () => { p.snd = Object.assign(p.snd || {}, { [cat]: s.value || null }); savePads(); padsDirty = true; });
    w.append(sp, s); wrap.appendChild(w);
  }
  box.appendChild(wrap);
}

function padEl(p, i, mini) {
  const c = p.clipId && clipById(p.clipId);
  const el = document.createElement('div'); el.setAttribute('role', 'button'); el.tabIndex = 0;
  const moving = padMove >= 0 && !mini;   // moving a pad (09-pads.js): every other pad is a place it can go
  if (!c) {
    el.className = 'pad empty' + (moving ? ' moveto' : ''); el.textContent = mini ? '' : 'Empty'; el.setAttribute('aria-label', 'Pad ' + (i + 1) + ', empty' + (moving ? ': tap to move pad ' + (padMove + 1) + ' here' : ''));
    if (mini) { const num = document.createElement('span'); num.className = 'num'; num.textContent = i + 1; el.appendChild(num); }
    if (moving) { el.addEventListener('pointerdown', (e) => padPointerDown(e, i, mini)); el.addEventListener('keydown', (e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); padMoveTo(i); } }); }
    return el;
  }
  el.className = 'pad' + (p.playing ? ' playing' : '') + (p.queued ? ' queued' : '') + (padClear && !mini ? ' clearing' : '') + (moving ? (padMove === i ? ' moving' : ' moveto') : '');
  const pc = document.createElement('span'); pc.className = 'pc'; pc.style.background = LCOL[padLane(c, p.lane)];
  const num = document.createElement('span'); num.className = 'num'; num.textContent = i + 1;
  const b = document.createElement('b'); b.textContent = mini ? (p.lane ? LAYER_NAMES[p.lane] : c.name) : c.name;
  const sm = document.createElement('small'); const PL = loopOf(c); sm.textContent = (p.lane ? LAYER_NAMES[p.lane] : 'All kept layers') + ' · ' + (PL.len % 16 ? PL.len / 4 + ' beats' : PL.len / 16 + ' bar' + (PL.len > 16 ? 's' : '')) + (p.queued === 'on' ? ' · waiting to come in' : p.queued === 'off' ? ' · finishing its loop' : '');
  const x = document.createElement('span'); x.className = 'x'; x.textContent = padSure === i ? 'Tap again to clear' : 'Tap to clear'; x.hidden = !padClear || mini;
  el.setAttribute('aria-label', 'Pad ' + (i + 1) + ': ' + c.name + (p.lane ? ', ' + LAYER_NAMES[p.lane] : '') + (p.playing ? ', playing' : ''));
  el.addEventListener('pointerdown', (e) => padPointerDown(e, i, mini));
  el.addEventListener('contextmenu', (e) => { e.preventDefault(); if (padPress) { clearTimeout(padPress.timer); padPress = null; } openPadSheet(i); });
  if (padFxOn(p)) { const fxm = document.createElement('span'); fxm.className = 'fxm'; fxm.textContent = 'FX'; el.appendChild(fxm); }
  if (p.turn) { const ev = p.turn === 'every', tm = document.createElement('span'); tm.className = 'turnm'; tm.textContent = ev ? '↻' : '↩'; tm.title = ev ? 'A turnaround at the end of every loop' : 'Ends with a turnaround when you stop it'; el.appendChild(tm); }
  if (sheetPad === i) el.classList.add('opened');
  el.addEventListener('keydown', (e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); if (moving) padMoveTo(i); else togglePad(i); } });
  if (moving) el.setAttribute('aria-label', padMove === i ? 'Pad ' + (i + 1) + ': being moved. Tap it again to leave it here' : 'Pad ' + (i + 1) + ': ' + c.name + '. Tap to swap it with pad ' + (padMove + 1));
  el.append(pc, num, b, sm, x); return el;
}
function renderLaunchQ(box) {
  if (!box) return; box.textContent = '';
  const l = document.createElement('span'); l.className = 'note'; l.textContent = 'Pads come in:'; box.appendChild(l);
  for (const [v, lab] of [['loop', 'At the next loop'], ['bar', 'Next bar'], ['now', 'Straight away']]) { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn'; b.textContent = lab; b.setAttribute('aria-pressed', String(st.launchQ === v)); b.addEventListener('click', () => { st.launchQ = v; save(); renderPads(); }); box.appendChild(b); }
}
function renderPads() {
  padsDirty = false; songDirty = true;
  for (const [id, mini] of [['#pads', false], ['#padsMini', true]]) { const box = $(id); if (!box) continue; box.textContent = ''; box.style.setProperty('--bpm', st.bpm); PADS.forEach((p, i) => box.appendChild(padEl(p, i, mini))); }
  const ctl = $('#padCtl'); ctl.textContent = '';
  const mk = (label, pressed, fn) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn'; b.textContent = label; if (pressed != null) b.setAttribute('aria-pressed', String(pressed)); b.addEventListener('click', fn); ctl.appendChild(b); };
  mk('Live band', bandWanted && state.bandOn, () => { bandWanted = !(bandWanted && state.bandOn); state.bandOn = bandWanted; if (bandWanted && !playing) startMusic(); renderPads(); flash(bandWanted ? 'Band in with your pads' : 'Band out: just your pads'); });
  if (padMove >= 0) mk('Cancel moving pad ' + (padMove + 1), true, () => { padMove = -1; renderPads(); });
  mk(padClear ? 'Done clearing' : 'Clear pads…', padClear, () => { padClear = !padClear; padSure = -1; renderPads(); });
  mk('Stop all pads', null, () => { const at = (state.bar + 1) * 16; for (const p of PADS) if (p.playing) { p.queued = 'off'; p.at = at; } padsDirty = true; });
  if (!document.activeElement || !document.activeElement.closest || !document.activeElement.closest('#skCtl')) renderSketchCtl();
  if (!KB.held.size) renderKeys();
  renderLaunchQ($('#padQ1')); renderLaunchQ($('#padQ2'));
}

