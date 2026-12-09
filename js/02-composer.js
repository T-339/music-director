// 02-composer.js: The composer: chord progressions, melodies, bass and drum rules. No fixed score.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- the composer: rules, not a score
const state = { bandOn: true, bar: 0, step: 0, prog: PROGS[0], progIdx: 0, chordName: '', intensity: 0.5, filter: 0.5, acoustic: 0, halftime: false, releaseBars: 0, melt: 0, section: '' };
function scale() { return MODES[st.scale]; }
function chordAt(bar) {
  const n = state.prog.length, ix = state.progOff != null ? (((bar - state.progOff) % n) + n) % n : bar % n, e = state.prog[ix], harm = typeof e === 'string', deg = parseInt(e, 10), sc = harm ? HARM : scale();
  const pc = (i) => { const o = Math.floor(i / 7); return sc[((i % 7) + 7) % 7] + 12 * o; };
  return { deg, harm, tones: [pc(deg), pc(deg + 2), pc(deg + 4)], sc };
}
function chordLabel(c) { const root = (st.key + c.tones[0]) % 12, third = c.tones[1] - c.tones[0]; return NOTE[root] + (third === 3 ? 'm' : ''); }
// a melody is a motif of moves; anchors snap to the chord of the moment, so it always fits
const RHYTHMS = [
  [[0, 4], [4, 2], [6, 2], [8, 6], [14, 2], [16, 4], [20, 4], [24, 8]], [[0, 6], [6, 2], [8, 4], [12, 4], [16, 6], [22, 2], [24, 8]],
  [[0, 2], [2, 2], [4, 4], [8, 2], [10, 2], [12, 4], [16, 8], [24, 4], [28, 4]], [[0, 8], [8, 4], [12, 4], [16, 12], [28, 4]],
  [[0, 3], [3, 3], [6, 2], [8, 8], [16, 3], [19, 3], [22, 2], [24, 8]], [[2, 2], [4, 4], [8, 4], [12, 2], [14, 2], [16, 8], [26, 6]]
];
function newMotif(busy) {
  const im = typeof insMotif === 'function' && insMotif(busy); if (im) return im;
  let pool = RHYTHMS.slice(); if (busy === 'sparse') pool = [RHYTHMS[1], RHYTHMS[3], RHYTHMS[5]]; if (busy === 'busy') pool = [RHYTHMS[0], RHYTHMS[2], RHYTHMS[4]];
  const r = pick(pool), up = Math.random() < 0.5 ? 1 : -1;
  return r.map(([s, len], i) => ({ s, len, anchor: s % 4 === 0, move: i === 0 ? 0 : Math.round(rnd(-2, 2.4)) * (i % 3 === 0 ? up : 1) }));
}
function mutate(m, amount) {
  return m.map((n) => { const c = Object.assign({}, n); if (Math.random() < amount) c.move = clamp(c.move + pick([-2, -1, 1, 2]), -4, 4); if (Math.random() < amount * 0.4 && c.len >= 4) c.len = c.len / 2; return c; });
}
function busyness(m) { return m.length > 7 ? 'busy' : 'sparse'; }
function leadRotation() { const on = Object.keys(LEADS).filter((k) => st.leads[k]); return on.length ? on : ['synth']; }
let instTurn = 0;
function nextInst(not) { const r = leadRotation(); for (let i = 0; i < r.length; i++) { const k = r[(instTurn++) % r.length]; if (k !== not || r.length === 1) return k; } return r[0]; }
const voices = { lead: null, rise: null, out: null };
function startVoices() {
  voices.lead = { motif: newMotif(), inst: nextInst(), level: 1, deg: 9, oct: 0 };
  voices.rise = { motif: newMotif(busyness(voices.lead.motif) === 'busy' ? 'sparse' : 'busy'), inst: nextInst(voices.lead.inst), level: 0.12, age: 0, deg: 7, oct: -12 };
  voices.out = null;
}
function swapVoices() {
  voices.out = voices.lead; voices.out.fade = 1;
  voices.lead = voices.rise; voices.lead.level = 1; voices.lead.oct = 0;
  voices.rise = { motif: newMotif(busyness(voices.lead.motif) === 'busy' ? 'sparse' : 'busy'), inst: nextInst(voices.lead.inst), level: 0.1, age: 0, deg: 7, oct: -12 };
  flash('A new melody has risen to the top');
}
function playVoice(vc, t, stepInPhrase, chord, gainMul, dest, rollLane) {
  const sixteenth = 60 / st.bpm / 4, s32 = stepInPhrase % 32, half = Math.floor(stepInPhrase / 32) % 4, B = brainOn();
  const motif = half === 2 ? (vc.varB || (vc.varB = mutate(vc.motif, 0.5))) : half === 3 ? (vc.varC || (vc.varC = mutate(vc.motif, 0.3))) : vc.motif;
  if (B && stepInPhrase === 0) vc.seq = pick([0, 0, 2, -2, 1]);       // how the second statement answers the first
  // call and response: the rising melody steps back while the lead is talking, and answers when it breathes
  if (B && rollLane === 'rise' && vc !== voices.out) { const since = absStep() - (state.leadLastAbs || -99); gainMul *= since <= 2 ? 0.55 : state.leadBreath ? 1.3 : 1; }
  const phraseNo = Math.floor(absStep() / 128);
  for (const n of motif) {
    if (n.s !== s32) continue;
    let len = n.len, cadence = false, anchor = n.anchor;
    if (B && half === 3 && n.s >= 24) {                                 // the end of the phrase: one held note to land on, then a breath
      if (vc.cadDone === phraseNo) continue;
      cadence = true; anchor = true; vc.cadDone = phraseNo; len = Math.max(4, Math.min(8, 32 - n.s));
    }
    let target = vc.deg + n.move + (B && half === 1 ? (vc.seq || 0) : 0);
    if (anchor) { let best = target, bd = 99; for (let o = -2; o <= 3; o++) for (const ct of [chord.deg, chord.deg + 2, chord.deg + 4]) { const cand = ct + o * 7, dd = Math.abs(cand - target); if (dd < bd) { bd = dd; best = cand; } } target = best; }
    target = clamp(target, 4, 16); vc.deg = target;
    const o = Math.floor(target / 7), semi = chord.sc[((target % 7) + 7) % 7] + 12 * o;
    const m = 48 + st.key + semi + vc.oct + (st.key > 6 ? -12 : 0);
    // shape: a swell through the phrase, accents on the beat, short notes detached, held notes full
    const shape = B ? (0.86 + 0.22 * Math.sin(Math.PI * s32 / 32)) * (anchor ? 1.06 : len <= 2 ? 0.86 : 0.95) * [0.94, 0.98, 1.06, 0.96][half] * (1 + (Math.random() * 2 - 1) * 0.08 * feel().human) : 1;
    const d = len * sixteenth * (B ? (cadence ? 1 : len <= 2 ? 0.62 : anchor ? 1 : 0.88) : 0.95), v = clamp(gainMul * shape, 0, 1.2);
    if (v < 0.02) return;
    if (rollLane === 'lead' && vc === voices.lead) { state.leadLastAbs = absStep(); state.leadNotesBar = (state.leadNotesBar || 0) + 1; state.leadBreath = cadence; }
    if (B) t = humanT(t, rollLane, stepInPhrase % 16);
    const g = ac.createGain(); g.gain.value = v; g.connect(dest);
    const inst = state.acoustic > 0 && rollLane === 'lead' ? 'pluck' : vc.inst;
    if (vc.oct < 0) { const lp = ac.createBiquadFilter(); lp.type = 'lowpass'; lp.frequency.value = 900 + 3000 * vc.level; g.disconnect(); g.connect(lp); lp.connect(dest); }
    withLaneSends(rollLane, () => INST[inst](g, t, m, d, 0.9));   // reverb and echo follow the layer's fader (28-sends.js)
    roll(t, m, d, rollLane, v);
    rec(rollLane, 'mel', m, d / sixteenth, v, { inst, under: vc.oct < 0, lvl: vc.level });
  }
}
let flashMsg = '', flashT = 0, toastTimer = null; function flash(m) { flashMsg = m; flashT = performance.now(); const el = document.getElementById('toast'); if (!el) return; el.textContent = m; el.hidden = false; el.classList.remove('fade'); clearTimeout(toastTimer); toastTimer = setTimeout(() => el.classList.add('fade'), 2600); }

// one sixteenth step of everything
function playStep(t) {
  state.curT = t;
  if (!state.bandOn) return;
  const step = state.step % 16, bar = state.bar, chord = chordAt(bar), sx = 60 / st.bpm / 4;
  // the conductor's arranged energy: parts and patterns only change on 2- or 4-bar lines
  const I = brainOn() && state.arrI != null ? state.arrI : state.intensity;
  const tt = (lane) => humanT(t, lane, step), vv = (lane, v) => humanV(lane, v, step), stopNow = stopTime(step);
  if (step === 0) { if (state.fades) for (const f of state.fades) if (f.bar === bar) fadeLayer(f.k, t, sx * 16); if (brainOn() && state.crashNext && !state.halftime && state.acoustic === 0) { crash(t, 0.85); rec('drums', 'crash', 0, 1, 0.85); } state.crashNext = false; state.kickNow = false; }
  const phraseStep = (bar % 8) * 16 + step, phraseEnd = bar % 8 === 7, ac0 = state.acoustic > 0, ht = state.halftime;
  const root = 36 + st.key + chord.tones[0] - (st.key > 6 ? 12 : 0);
  if (step === 0) {
    state.chordName = chordLabel(chord);
    // pad holds the chord for the bar
    if (st.mix.pad > 0) for (const iv of chord.tones) { const pm = 60 + st.key + iv - (st.key > 6 ? 12 : 0); padNote(t, pm, sx * 16, ac0 ? 0.8 : 1); rec('pad', 'pad', pm, 16, ac0 ? 0.8 : 1); }
    roll(t, 60 + st.key + chord.tones[0] - (st.key > 6 ? 12 : 0), sx * 16, 'pad', 0.6);
    if (bar % 8 === 0 && I > 0.6 && !ac0 && !ht && !brainOn()) { crash(t, 0.9); rec('drums', 'crash', 0, 1, 0.9); }
  }
  // drums
  state.kickNow = false;
  if (!ac0 && I > 0.18 && !held('drums') && !(typeof DM !== 'undefined' && DM.on) && !playFill(step, t, sx)) {   // the drum machine takes over the band's drums
    const kit = st.drumKit, heavy = I > 0.82;
    let kicks = I < 0.35 ? [0] : I < 0.6 ? [0, 8] : heavy ? (kit === 'heavy' ? [0, 2, 3, 8, 10, 11] : [0, 4, 8, 12, 14]) : [0, 6, 8];
    let snares = I < 0.35 ? [] : [4, 12];
    if (kit === 'industrial') { kicks = I < 0.35 ? [0, 8] : heavy ? [0, 2, 3, 6, 8, 10, 11, 14] : [0, 3, 8, 11]; }
    if (kit === 'brushes') { kicks = I < 0.35 ? [0] : [0, 6, 8, 14]; snares = I < 0.35 ? [] : [3, 6, 10, 13]; }
    if (ht) { kicks = [0]; snares = [8]; }
    const yours = !ht && insDrums(step, t);
    if (!yours && kicks.includes(step)) { const v = vv('kick', 0.9); kick(tt('kick'), v); rec('drums', 'kick', 0, 1, v); state.kickNow = true; }
    if (!yours && snares.includes(step)) { const v = vv('snare', 0.85); snare(tt('snare'), v); rec('drums', 'snare', 0, 1, v); }
    // ghost notes: soft snare touches between the beats
    if (!yours && brainOn() && snares.length && I > 0.45 && !ht && [7, 10, 15].includes(step) && !snares.includes(step) && Math.random() < feel().human * 0.3) { snare(tt('snare'), 0.16 + Math.random() * 0.08); rec('drums', 'snare', 0, 1, 0.2); }
    if (!yours && I > 0.4 && !ht) { if (I > 0.85 || state.overcharge) { const v = vv('hat', step % 2 ? 0.6 : 1); hat(tt('hat'), v); rec('drums', 'hat', 0, 1, v); } else if (step % 2 === 0) { const op = !!(step === 14 && bar % 2), v = vv('hat', step % 4 === 2 ? 1 : 0.6); hat(tt('hat'), v, op); rec('drums', 'hat', 0, 1, v, { open: op }); } }
    if (!brainOn() && phraseEnd && I > 0.5 && step >= 12) { tom(t, 52 - (step - 12) * 4, 0.8); rec('drums', 'tom', 52 - (step - 12) * 4, 1, 0.8); }
    if (state.lastWasAcoustic && step === 0) { crash(t, 1); rec('drums', 'crash', 0, 1, 1); state.lastWasAcoustic = false; }
  }
  // bass
  if (I > 0.12 && st.mix.bass > 0 && !held('bass') && !stopNow) {
    const k = st.bassInst, pat = ht ? [0] : ac0 ? [0, 8] : k === 'upright' ? [0, 6, 8, 14] : k === 'grit' ? (I > 0.6 ? [0, 2, 3, 6, 8, 10, 11, 14] : [0, 3, 8, 11]) : k === 'octave' ? [0, 2, 4, 6, 8, 10, 12, 14] : k === 'sub' ? [0, 8] : k === 'pick' ? [0, 3, 6, 8, 11, 14] : (I > 0.45 ? [0, 2, 4, 6, 8, 10, 12, 14] : [0, 4, 8, 12]);
    if (!ht && !ac0 && insBass(step, t, root, sx)) { /* your bass line */ }
    else if (pat.includes(step)) { const m = root + (k === 'octave' && step % 4 === 2 ? 12 : 0), bv = brainOn() ? vv('bass', 1) * (state.kickNow ? 1.08 : 0.9) : 1; bassNote(tt('bass'), m, sx * (k === 'sub' ? 7.5 : 1.8) * (brainOn() && k !== 'sub' && !state.kickNow ? 0.85 : 1), bv); roll(t, m, sx * 1.6, 'bass', 0.8); rec('bass', 'bass', m, k === 'sub' ? 7.5 : 1.8, 1, { style: k }); }
  }
  // arp
  if (I > 0.45 && !ht && st.mix.arp > 0 && !ac0 && !held('arp') && !stopNow) {
    const tones = [chord.tones[0], chord.tones[1], chord.tones[2], chord.tones[0] + 12, chord.tones[2] + 12, chord.tones[1] + 12];
    const busyLead = brainOn() && (state.leadNotesBar || 0) >= 4;
    const dens = (I > 0.75 || state.overcharge) && !busyLead ? 1 : 2;
    if (step % dens === 0) { const m = 60 + st.key + tones[(step / dens) % tones.length | 0] - (st.key > 6 ? 12 : 0); const g = ac.createGain(); g.gain.value = (0.6 + state.filter * 0.6) * (busyLead ? 0.7 : 1) * vv('arp', 1); g.connect(pan(G.lay.arp, step % 4 < 2 ? -0.5 : 0.5)); { const at = tt('arp'); withLaneSends('arp', () => INST[st.arpInst in INST ? st.arpInst : 'square'](g, at, m, sx * 0.8, 0.8)); } roll(t, m, sx * 0.8, 'arp', 0.5); rec('arp', 'arp', m, 0.8, 0.6 + state.filter * 0.6); }
  }
  // rhythm guitar
  if ((st.rhythmInst === 'bossa' || st.rhythmInst === 'twang') && I > 0.3 && !ac0 && !ht && !held('guitar') && !stopNow) {
    const k = st.rhythmInst, base = 48 + st.key + chord.tones[0] - (st.key > 6 ? 12 : 0);
    if (k === 'bossa' && [0, 3, 6, 10, 12].includes(step)) { const ivs = jazzTones(chord).slice(0, 4), v = step === 0 ? 0.9 : 0.7; strum(tt('guitar'), base, ivs, sx * 2.4, v, 'nylon', G.lay.guitar); roll(t, base, sx * 2, 'guitar', 0.6); rec('guitar', 'strum', base, 2.4, v, { inst: 'nylon', ivs }); }
    if (k === 'twang') {
      if (step === 0 || step === 8) { const bm = base - 12 + (step === 8 ? chord.tones[2] - chord.tones[0] : 0); strum(tt('guitar'), bm, [0], sx * 3, 0.9, 'twang', G.lay.guitar); rec('guitar', 'strum', bm, 3, 0.9, { inst: 'twang', ivs: [0] }); }
      if ([4, 6, 12, 14].includes(step)) { const ivs = [0, chord.tones[1] - chord.tones[0], chord.tones[2] - chord.tones[0], 12], v = step % 8 === 4 ? 0.8 : 0.55; strum(tt('guitar'), base, ivs, sx * 1.4, v, 'twang', G.lay.guitar); roll(t, base, sx, 'guitar', 0.5); rec('guitar', 'strum', base, 1.4, v, { inst: 'twang', ivs }); }
    }
  }
  if (I > 0.58 && st.rhythmInst !== 'off' && st.rhythmInst !== 'bossa' && st.rhythmInst !== 'twang' && !ac0 && !ht && !held('guitar') && !stopNow) {
    const k = st.rhythmInst, gal = [0, 2, 3, 4, 6, 7, 8, 10, 11, 12, 14, 15], chug = [0, 1, 2, 3, 6, 8, 9, 10, 11, 14];
    if (k === 'sustain') { if (step === 0 || (step === 8 && bar % 2)) { powerChord(tt('guitar'), root + 12, sx * 8, vv('guitar', 1), false); roll(t, root + 12, sx * 8, 'guitar', 0.8); rec('guitar', 'pc', root + 12, 8, 1, { mute: false }); } }
    else if ((k === 'gallop' ? gal : chug).includes(step)) { const accent = step === 0 || step === 8; powerChord(tt('guitar'), root + 12, sx * (accent ? 1.8 : 0.9), vv('guitar', accent ? 1 : 0.8), !accent); roll(t, root + 12, sx, 'guitar', 0.6); rec('guitar', 'pc', root + 12, accent ? 1.8 : 0.9, accent ? 1 : 0.8, { mute: !accent }); }
  }
  // acoustic fingerpicking during acoustic moments
  if (ac0 && step % 2 === 0) {
    const pat = [0, 2, 1, 2, 3, 2, 1, 2], tones = [chord.tones[0], chord.tones[2], chord.tones[1] + 12, chord.tones[0] + 12];
    const m = 52 + st.key + tones[pat[(step / 2) % 8]] - (st.key > 6 ? 12 : 0);
    const g = ac.createGain(); g.gain.value = 1; g.connect(G.lay.acoustic); { const at = tt('acoustic'); withLaneSends('acoustic', () => INST[st.acInst in INST ? st.acInst : 'pluck'](g, at, m, sx * 4, step % 8 === 0 ? 1 : 0.75)); } roll(t, m, sx * 3, 'acoustic', 0.7); rec('acoustic', 'pluck', m, 4, step % 8 === 0 ? 1 : 0.75);
    if (step === 0 && bar % 2 === 0) { const gb = ac.createGain(); gb.connect(G.lay.acoustic); INST.pluck(gb, t, 40 + st.key + chord.tones[0] - (st.key > 6 ? 12 : 0), sx * 8, 1); rec('acoustic', 'pluck', 40 + st.key + chord.tones[0] - (st.key > 6 ? 12 : 0), 8, 1); }
  }
  // melodies: the lead on top, the next one rising underneath, the old one fading out
  if ((I > 0.28 && !held('mel')) || ac0) {
    const lt = ac0 ? 0.8 : 1;
    playVoice(voices.lead, t, phraseStep, chord, lt, G.lay.lead, 'lead');
    if (!ac0) playVoice(voices.rise, t, phraseStep, chord, voices.rise.level, G.lay.rise, 'rise');
    if (voices.out && voices.out.fade > 0.03) playVoice(voices.out, t, phraseStep, chord, voices.out.fade * 0.6, G.lay.rise, 'rise');
  }
}
// once per bar: evolution, acoustic moments, chord journeys
function barTick() {
  const r = voices.rise; r.age++;
  r.level = clamp(0.1 + 0.9 * Math.pow(r.age / st.evo, 1.6), 0.1, 1);
  if (r.age % 2 === 0) { r.motif = mutate(r.motif, 0.25); r.varB = r.varC = null; }        // the rising melody keeps developing
  if (voices.out) { voices.out.fade *= 0.55; if (voices.out.fade < 0.03) voices.out = null; }
  const atPhrase = state.bar % 8 === 0;
  if (atPhrase && r.age >= st.evo) swapVoices();
  if (state.acoustic > 0) { state.acoustic--; if (state.acoustic === 0) { state.lastWasAcoustic = true; flash('Slamming back in'); } }
  else if (brainOn() ? state.acousticNext && atPhrase : atPhrase && state.bar > 0 && st.acFreq > 0 && Math.random() < st.acFreq * 0.35 && state.intensity < 0.9) { state.acousticNext = false; startAcoustic(); }
  else if (brainOn() && state.bar % 8 === 7 && st.acFreq > 0 && Math.random() < st.acFreq * 0.35 && state.intensity < 0.9) state.acousticNext = true;   // decided a bar early, so the band can drop out into it
  conductBar();
  insBarTick(state.bar);
  if (!(INS.on && INS.use.chords) && atPhrase && state.bar > 0 && Math.random() < st.progEvo) { state.progIdx = (state.progIdx + 1 + Math.floor(Math.random() * (PROGS.length - 1))) % PROGS.length; state.prog = PROGS[state.progIdx]; }
  if (state.releaseBars > 0) state.releaseBars--;
}
function startAcoustic() { state.acoustic = 8; flash('Acoustic moment'); }

