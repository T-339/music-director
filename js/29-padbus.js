// 29-padbus.js: pads, sections and the drum machine get their own sound path, separate from the band.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.
//
// Before this, pads played through the band's layer channels, so the band's faders, tick boxes, per-layer sound
// settings and effect settings (reverb, echo, drive, pumping, gated snare) changed every pad, and tweaking the band
// "ruined" pads you'd made. Now G0 (where pad rigs and light routes connect, see 09-pads.js) is this pad graph:
// its own layer channels at the factory balance, its own reverb, gated reverb, echo and guitar drive at the default
// settings, its own compressor, and the Pads volume. It joins the band only at the master volume and limiter.
// withPad() runs every pad note in a pad context (PAD_CTX): the instruments' nodes point here and st.fx / st.gate
// read the pad graph's own settings for that moment.

const PAD_FX_DEFAULT = { reverb: 0.35, delay: 0.25, feedback: 0.35, drive: 0.6, sidechain: 0.6, width: 0.6, warmth: 0.5 };
function buildPadGraph() {
  const f = PAD_FX_DEFAULT;
  const bus = ac.createGain(); bus.gain.value = st.padVol == null ? 1 : st.padVol;
  const comp = ac.createDynamicsCompressor(); comp.threshold.value = -16; comp.ratio.value = 4; comp.attack.value = 0.004; comp.release.value = 0.2;
  if (st.lite) bus.connect(G.master); else { bus.connect(comp); comp.connect(G.master); }   // the limiter still catches peaks on phones
  // the reverbs are shared with the band (a convolution reverb is the heaviest thing on a phone); the pads' own send
  // levels keep them independent of the band's reverb setting
  const pv = st.padVol == null ? 1 : st.padVol, wetV = ac.createGain(), wetG = ac.createGain(); wetV.gain.value = wetG.gain.value = pv;   // the Pads volume reaches their reverb too
  const verbIn = ac.createGain(); verbIn.gain.value = f.reverb * 0.9; verbIn.connect(wetV); wetV.connect(G.verb);
  const gateIn = ac.createGain(); gateIn.connect(wetG); wetG.connect(G.gateVerb);
  const dly = ac.createDelay(2), fb = ac.createGain(), dlf = ac.createBiquadFilter(), dlyIn = ac.createGain();
  dlyIn.gain.value = f.delay * 0.7; fb.gain.value = f.feedback * 0.8; dly.delayTime.value = 60 / st.bpm * 0.75;
  dlf.type = 'lowpass'; dlf.frequency.value = 3200; dlyIn.connect(dly); dly.connect(dlf); dlf.connect(fb); fb.connect(dly); dlf.connect(bus);
  const lay = {};
  for (const k of Object.keys(G.lay)) { const g = ac.createGain(); g.gain.value = (typeof MIX_DEFAULT !== 'undefined' && MIX_DEFAULT[k]) || (k === 'fxhit' ? 0.8 : 0.7); g.connect(bus); lay[k] = g; }
  const duck = ac.createGain(); duck.connect(lay.bass); const duckPad = ac.createGain(); duckPad.connect(lay.pad);
  const drive = ac.createWaveShaper(); drive.curve = driveCurve(f.drive); drive.oversample = st.lite ? 'none' : '2x';
  const cab = ac.createBiquadFilter(); cab.type = 'lowpass'; cab.frequency.value = 3800; cab.Q.value = 0.9;
  const cab2 = ac.createBiquadFilter(); cab2.type = 'peaking'; cab2.frequency.value = 1500; cab2.gain.value = 4;
  const guitarIn = ac.createGain(); guitarIn.connect(drive); drive.connect(cab); cab.connect(cab2); cab2.connect(lay.guitar);
  G0 = { pad: true, wetV, wetG, bus, comp, lay, duck, duckPad, guitarIn, verbIn, dlyIn, gateIn, dly, fx: Object.assign({}, f), gate: true, leadCurve: driveCurve(f.drive * 0.8) };
  RIGS.clear(); if (typeof LIGHT !== 'undefined') LIGHT.clear();
}
const pbBuildGraph0 = buildGraph;
buildGraph = function () { pbBuildGraph0(); buildPadGraph(); };
// the echo follows the tempo, as the band's does
const pbApplyFx0 = applyFx;
applyFx = function () { pbApplyFx0(); if (G0 && G0.pad) G0.dly.delayTime.setTargetAtTime(60 / st.bpm * 0.75, ac.currentTime, 0.05); };
// the drum machine plays in the pads' world too
const pbDmStep0 = dmStep;
dmStep = function (abs, t) { if (!DM.on || !G0 || !G0.pad) return pbDmStep0(abs, t); return withPad(null, () => pbDmStep0(abs, t)); };
// the drum machine no longer follows the band's Drums fader, so its warning is only about... nothing: take it back off
if (typeof scDmStart0 === 'function') dmStart = scDmStart0;

// Pads volume (Pads tab, Mix card)
function applyPadVol() { if (!G0 || !G0.pad) return; const v = st.padVol == null ? 1 : st.padVol, t = ac.currentTime; for (const n of [G0.bus, G0.wetV, G0.wetG]) n.gain.setTargetAtTime(v, t, 0.05); }
{
  const inp = $('#padVol'), out = $('#padVolV'), show = () => { const v = st.padVol == null ? 1 : st.padVol; inp.value = v; out.textContent = Math.round(v * 100) + '%'; };
  show();
  inp.addEventListener('input', () => { st.padVol = +inp.value; show(); applyPadVol(); save(); });
  inp.previousElementSibling.querySelector('label').addEventListener('dblclick', () => { st.padVol = 1; show(); applyPadVol(); save(); });
}
// sound check: the pad graph's state
if (typeof scText === 'function') {
  const sc0 = scText;
  scText = function () { return sc0() + (G0 && G0.pad ? '\npadbus vol ' + G0.bus.gain.value.toFixed(2) + ' lanes ' + Object.keys(G0.lay).map((k) => k + ':' + G0.lay[k].gain.value.toFixed(2)).join(' ') : '\npadbus none'); };
}
