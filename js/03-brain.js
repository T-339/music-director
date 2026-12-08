// 03-brain.js: The band brain: groove feel, human timing, phrasing and the conductor (fills, entries, transitions).
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- the band brain: feel, phrasing and a conductor that listens
// Feel: each player sits slightly ahead of or behind the beat, swing, accents and ghost notes.
// Conductor: the arrangement only changes on 2- or 4-bar lines, the bar before a change gets a fill or a drop,
// new parts fade in (one or two at a time), and the parts leave room for each other.
const GROOVES = {
  straight: { name: 'Straight', swing: 0, bias: {} },
  laid: { name: 'Laid back', swing: 0.12, bias: { snare: 9, hat: 5, lead: 14, rise: 18, guitar: 6, bass: 3, arp: 4, acoustic: 8 } },
  push: { name: 'Pushing', swing: 0, bias: { hat: -6, kick: -2, lead: -9, rise: -6, arp: -5, guitar: -3 } },
  swung: { name: 'Swung', swing: 0.5, bias: { snare: 5, lead: 8 } },
  shuffle: { name: 'Shuffle', swing: 0.95, bias: { snare: 4, lead: 6 } }
};
const JITTER = { kick: 3, snare: 5, hat: 6, tom: 6, crash: 4, bass: 4, arp: 5, guitar: 7, acoustic: 9, lead: 12, rise: 14, pad: 15 };
const brainOn = () => st.brain !== false;
function feel() { return Object.assign({ groove: 'laid', swing: 0.12, human: 0.6, fills: 0.5 }, st.feel || {}); }
function humanT(t, lane, s) {
  if (!brainOn() || !ac) return t;
  const F = feel(), sx = 60 / st.bpm / 4, gr = GROOVES[F.groove] || GROOVES.straight;
  let off = 0;
  if (s % 2 === 1) off += sx * F.swing / 3;                       // swing: the off-beat sixteenths sit late (full = triplet shuffle)
  off += (gr.bias[lane] || 0) / 1000;                              // where this player sits against the beat
  off += (Math.random() * 2 - 1) * (JITTER[lane] || 6) / 1000 * F.human * 1.5;
  return Math.max(t + off, ac.currentTime + 0.002);
}
const ACC = { hat: [1, 0.58, 0.82, 0.62], kick: [1, 0.9, 0.9, 0.9], snare: [0.9, 0.85, 0.9, 0.85], bass: [1, 0.8, 0.88, 0.8], arp: [1, 0.78, 0.88, 0.8], guitar: [1, 0.85, 0.9, 0.85] };
function humanV(lane, v, s) {
  if (!brainOn()) return v;
  const F = feel(), acc = ACC[lane] ? ACC[lane][s % 4] : 1;
  let m = acc; if (lane === 'snare' && (s === 4 || s === 12)) m = 1; if (s === 0) m *= 1.05;
  m *= state.dyn || 1; m *= 1 + (Math.random() * 2 - 1) * 0.12 * F.human;
  return clamp(v * m, 0.08, 1.3);
}
// which parts a given energy brings in
function layersAt(I) { const r = st.rhythmInst; return { drums: I > 0.18, bass: I > 0.12, mel: I > 0.28, arp: I > 0.45, guitar: r === 'off' ? false : (r === 'bossa' || r === 'twang') ? I > 0.3 : I > 0.58 }; }
function fadeLayer(k, t, dur) {
  if (!G) return; const lanes = k === 'mel' ? ['lead', 'rise'] : [k];
  for (const l of lanes) { const gn = G.lay[l].gain, target = soloLayer && soloLayer !== l ? 0 : st.mix[l]; gn.cancelScheduledValues(t); gn.setValueAtTime(target * 0.3, t); gn.linearRampToValueAtTime(target, t + dur); }
}
const held = (k) => !!(brainOn() && state.hold && state.hold[k] > state.bar);
// once a bar: the conductor decides what the next bars do
function conductBar() {
  const b = state.bar, target = state.intensity;
  if (state.arrI == null || !brainOn()) { state.arrI = target; state.fill = null; return; }
  state.dyn = [0.94, 0.97, 1.0, 1.04][b % 4];                     // a gentle swell through every 4 bars
  const due = (bb, d) => (bb % 4 === 0 && Math.abs(d) > 0.06) || (bb % 2 === 0 && Math.abs(d) > 0.2) || state.melt > 0;
  if (due(b, target - state.arrI)) {
    const old = state.arrI; state.arrI = target;
    const A = layersAt(old), B = layersAt(target), order = ['drums', 'bass', 'mel', 'guitar', 'arp'];
    const entering = order.filter((k) => B[k] && !A[k]);
    state.hold = {}; state.fades = [];
    entering.forEach((k, i) => { const at = b + (i < 2 ? 0 : i - 1); if (at > b) state.hold[k] = at; state.fades.push({ k, bar: at }); });
    if (target > old + 0.06) state.crashNext = true;
  }
  // plan the end of this bar: is a change coming, or a phrase ending?
  state.fill = null;
  const nd = target - state.arrI, F = feel();
  if (state.acousticNext) state.fill = { type: 'drop', from: 12 };
  else if (state.acoustic === 1) state.fill = { type: 'roll', from: 8 };
  else if (due(b + 1, nd)) state.fill = nd > 0 ? { type: pick(['roll', 'toms', 'kickSnare']), from: 8 } : { type: 'drop', from: 12 };
  else if (b % 8 === 7 && state.arrI > 0.4 && Math.random() < 0.3 + 0.6 * F.fills) state.fill = { type: pick(['toms', 'roll', 'stop', 'kickSnare']), from: pick([8, 12]) };
  else if (b % 4 === 3 && state.arrI > 0.45 && Math.random() < 0.35 * F.fills) state.fill = { type: 'pickup', from: 12 };
  if (state.fill && (state.fill.type === 'roll' || state.fill.type === 'toms' || state.fill.type === 'kickSnare')) state.crashNext = true;
  state.leadNotesBar = 0;
}
// a fill for this step, if one's planned. Returns true when the fill replaces the normal beat.
function playFill(step, t, sx) {
  const f = state.fill; if (!brainOn() || !f || step < f.from) return false;
  const k = step - f.from, n = 16 - f.from, rise = (k + 1) / n;
  switch (f.type) {
    case 'roll': snare(humanT(t, 'snare', step), 0.3 + 0.7 * rise); if (step % 4 === 0) kick(t, 0.8); rec('drums', 'snare', 0, 1, 0.3 + 0.7 * rise); return true;
    case 'toms': if (step % 2 === 0 || k > n - 3) { const m = 56 - k * (24 / n); tom(humanT(t, 'tom', step), m, 0.75 + 0.25 * rise); rec('drums', 'tom', m, 1, 0.8); } if (step === 15) snare(t, 1); return true;
    case 'kickSnare': if (step % 2 === 0) { kick(t, 0.9); rec('drums', 'kick', 0, 1, 0.9); } else { snare(humanT(t, 'snare', step), 0.5 + 0.5 * rise); rec('drums', 'snare', 0, 1, 0.7); } return true;
    case 'pickup': if (step === 14 || step === 15) { snare(humanT(t, 'snare', step), step === 15 ? 0.9 : 0.55); rec('drums', 'snare', 0, 1, 0.7); } return step >= 14;
    case 'stop': if (step === f.from) { kick(t, 1); snare(t, 1); rec('drums', 'snare', 0, 1, 1); } return true;   // hit, then silence
    case 'drop': if (step === f.from) kick(t, 0.8); return true;
  }
  return false;
}
// stop-time: the whole rhythm section sits out after the hit
const stopTime = (step) => brainOn() && state.fill && state.fill.type === 'stop' && step > state.fill.from;
function nextBeatTime() { const sx = 60 / st.bpm / 4; return nextTime + ((4 - (state.step % 4)) % 4) * sx; }
// the "Band brain" card
function renderBrain() {
  const box = $('#brainCtl'); if (!box) return; box.textContent = '';
  const F = feel();
  const top = document.createElement('div'); top.className = 'cbtns';
  const on = document.createElement('button'); on.type = 'button'; on.className = 'btn ' + (brainOn() ? 'primary' : ''); on.textContent = brainOn() ? 'Band brain: on' : 'Band brain: off (robot band)'; on.setAttribute('aria-pressed', String(brainOn()));
  on.addEventListener('click', () => { st.brain = !brainOn(); if (!st.brain) state.fill = null; save(); renderBrain(); flash(st.brain ? 'Band brain on: feel, phrasing and a conductor' : 'Band brain off: the old robot band, for comparing'); }); top.appendChild(on);
  box.appendChild(top);
  const gr = document.createElement('div'); gr.className = 'cbtns';
  const l = document.createElement('span'); l.className = 'note'; l.textContent = 'Groove:'; gr.appendChild(l);
  for (const k in GROOVES) { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn'; b.textContent = GROOVES[k].name; b.setAttribute('aria-pressed', String(F.groove === k)); b.addEventListener('click', () => { st.feel = Object.assign(feel(), { groove: k, swing: GROOVES[k].swing }); save(); renderBrain(); }); gr.appendChild(b); }
  box.appendChild(gr);
  const rows = [['swing', 'Swing', (v) => v < 0.05 ? 'straight' : v > 0.85 ? Math.round(v * 100) + '% · full shuffle' : Math.round(v * 100) + '%'], ['human', 'Human feel (tight ↔ loose)', (v) => Math.round(v * 100) + '%'], ['fills', 'Fills (rare ↔ lots)', (v) => Math.round(v * 100) + '%']];
  for (const [key, lab, fmt] of rows) {
    const row = document.createElement('div'); row.className = 'row'; const rh = document.createElement('div'); rh.className = 'rh'; const lb = document.createElement('label'); lb.htmlFor = 'br-' + key; lb.textContent = lab; const o = document.createElement('output'); o.textContent = fmt(F[key]); rh.append(lb, o);
    const inp = document.createElement('input'); inp.type = 'range'; inp.id = 'br-' + key; inp.min = 0; inp.max = 1; inp.step = 0.01; inp.value = F[key];
    inp.addEventListener('input', () => { st.feel = Object.assign(feel(), { [key]: +inp.value }); o.textContent = fmt(+inp.value); save(); });
    row.append(rh, inp); box.appendChild(row);
  }
}

