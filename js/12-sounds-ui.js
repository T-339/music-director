// 12-sounds-ui.js: Sound panels for each band layer and sound choices per pad.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- stage 3: a sound panel for every layer, and a sound choice for every pad
const SOUND_OPTS = {
  drums: ['drumKit', [['gated', '80s gated'], ['heavy', 'Heavy rock'], ['tight', 'Tight electronic'], ['industrial', 'Industrial metal'], ['brushes', 'Brushes (bossa, jazz)']]],
  bass: ['bassInst', [['pulse', 'Synthwave 8th pulse'], ['octave', 'Octave bounce'], ['sub', 'Deep sub'], ['pick', 'Picked rock bass'], ['upright', 'Upright (plucked)'], ['grit', 'Industrial grind']]],
  pad: ['padInst', [['saw', 'Wide saw pad'], ['choir', 'Airy choir'], ['organ', 'Dark organ'], ['strings', 'Strings'], ['supersaw', 'Trance supersaw'], ['drawbar', 'Drawbar organ (wobbly)']]],
  arp: ['arpInst', [['square', 'Square'], ['pluck', 'Steel pluck'], ['nylon', 'Nylon pluck'], ['bell', 'Glass bell'], ['supersaw', 'Trance supersaw'], ['lofi', 'Lo-fi pocket synth'], ['organ', 'Drawbar organ']]],
  guitar: ['rhythmInst', [['chug', 'Palm-muted chugs'], ['gallop', 'Gallop'], ['sustain', 'Big power chords'], ['bossa', 'Bossa nova (nylon, jazzy chords)'], ['twang', 'Country boom-chick (twang)'], ['off', 'Off']]],
  acoustic: ['acInst', [['pluck', 'Steel-string fingerpicking'], ['nylon', 'Nylon fingerpicking']]]
};
const SOUND_LANES = ['drums', 'bass', 'pad', 'arp', 'guitar', 'lead', 'rise', 'acoustic'];
// the pad's own sound choice, by kind of note
function eventCat(e) { return e.lane === 'drums' ? 'drums' : e.kind === 'pad' ? 'pad' : e.kind === 'bass' ? 'bass' : ['mel', 'arp', 'pluck', 'strum'].includes(e.kind) ? 'mel' : null; }
function padSound(e) { const i = CUR_PAD === 'live' ? SK.pad : CUR_PAD, P = padOf(i); if (!P || !P.snd) return null; const c = eventCat(e); return (c && P.snd[c]) || null; }
// one channel strip per band layer: EQ, distortion, filter, pan, reverb and echo (volume stays on the mixer)
function buildLayerStrips() {
  G.layStrip = {};
  for (const k of SOUND_LANES) {
    const n = { low: ac.createBiquadFilter(), mid: ac.createBiquadFilter(), high: ac.createBiquadFilter(), drv: ac.createWaveShaper(), drvAmt: 0, tone: ac.createBiquadFilter(), pan: ac.createStereoPanner(), rev: ac.createGain(), del: ac.createGain() };
    n.low.type = 'lowshelf'; n.low.frequency.value = 220; n.mid.type = 'peaking'; n.mid.frequency.value = 1000; n.mid.Q.value = 0.9; n.high.type = 'highshelf'; n.high.frequency.value = 3500; n.tone.type = 'lowpass'; n.tone.Q.value = 0.7; n.tone.frequency.value = 20000;
    G.lay[k].disconnect(); G.lay[k].connect(n.low); n.low.connect(n.mid); n.mid.connect(n.high); n.high.connect(n.drv); n.drv.connect(n.tone); n.tone.connect(n.pan); n.pan.connect(G.bus);
    n.pan.connect(n.rev); n.rev.connect(G.verbIn); n.pan.connect(n.del); n.del.connect(G.dlyIn); n.rev.gain.value = 0; n.del.gain.value = 0;
    G.layStrip[k] = n; applyLayFx(k);
  }
}
function layFx(k) { return Object.assign(padFxDefault(), (st.layFx || {})[k] || {}); }
function applyLayFx(k) {
  if (!G || !G.layStrip) return; const n = G.layStrip[k], f = layFx(k), t = ac.currentTime;
  n.low.gain.setTargetAtTime(f.low, t, 0.03); n.mid.gain.setTargetAtTime(f.mid, t, 0.03); n.high.gain.setTargetAtTime(f.high, t, 0.03);
  n.tone.frequency.setTargetAtTime(Math.min(20000, toneHz(f.tone)), t, 0.03); n.tone.Q.setTargetAtTime(0.7 + f.res * 16, t, 0.03); n.pan.pan.setTargetAtTime(f.pan, t, 0.03);
  n.rev.gain.setTargetAtTime(f.reverb * 0.9, t, 0.03); n.del.gain.setTargetAtTime(f.delay * 0.8, t, 0.03);
  const da = Math.round(f.drive * 20) / 20; if (da !== n.drvAmt) { n.drvAmt = da; n.drv.curve = da > 0 ? driveCurve(da * 0.6) : null; }
}
function soundName(k) {
  if (k === 'lead' || k === 'rise') { const on = leadRotation(); return on.length === 1 ? LEADS[on[0]] : on.length + ' voices taking turns'; }
  const [key, opts] = SOUND_OPTS[k]; const o = opts.find((x) => x[0] === st[key]); const nm = o ? o[1] : ((typeof gmName === 'function' && gmName(st[key])) || st[key]);
  return k === 'guitar' && st.gtrTone && o && st[key] !== 'off' && typeof gmName === 'function' ? nm + ', ' + gmName(st.gtrTone, true) : nm;
}
