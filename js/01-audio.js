// 01-audio.js: Audio graph (buses, layer strips, sidechain) and every instrument voice, including the stage 3 sounds.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- audio graph
let ac = null, G = null;
function makeImpulse(sec, decay) {
  const n = Math.floor(ac.sampleRate * sec), b = ac.createBuffer(2, n, ac.sampleRate);
  for (let c = 0; c < 2; c++) { const d = b.getChannelData(c); for (let i = 0; i < n; i++) d[i] = (Math.random() * 2 - 1) * Math.pow(1 - i / n, decay); }
  return b;
}
// a light reverb for phones: four feedback delays with darkening in the loop, spread left and right. A tiny fraction
// of the work of a convolution reverb (which on a phone is the heaviest thing in the whole sound). Returns its input.
function cheapVerb(sec, dest, bright) {
  const input = ac.createGain(), out = ac.createGain(); out.gain.value = 0.55; out.connect(dest);
  const pre = ac.createBiquadFilter(); pre.type = 'lowpass'; pre.frequency.value = bright ? 7000 : 5200; input.connect(pre);
  [[0.0297, -0.7], [0.0371, 0.7], [0.0411, -0.35], [0.0437, 0.35]].forEach(([d, p]) => {
    const dl = ac.createDelay(0.1), lp = ac.createBiquadFilter(), fb = ac.createGain(), pn = ac.createStereoPanner();
    dl.delayTime.value = d; lp.type = 'lowpass'; lp.frequency.value = bright ? 6000 : 3800; lp.Q.value = -6;   // no resonant bump, or the loop gain tops 1 and it rings forever
    fb.gain.value = Math.min(0.85, Math.pow(10, -3 * d / sec));
    pre.connect(dl); dl.connect(lp); lp.connect(fb); fb.connect(dl); lp.connect(pn); pn.pan.value = p; pn.connect(out);
  });
  return input;
}
function driveCurve(k) { const n = 2048, c = new Float32Array(n); for (let i = 0; i < n; i++) { const x = i / (n - 1) * 2 - 1; c[i] = Math.tanh(x * (1 + k * 30)) / Math.tanh(1 + k * 30); } return c; }
let G0 = null;
let NODES_MADE = 0;   // audio nodes created so far (27-soundcheck.js logs the rate per second)
(() => { const P = (window.AudioContext || window.webkitAudioContext || function () {}).prototype; if (!P) return;
  for (const m of ['createGain', 'createOscillator', 'createBiquadFilter', 'createBufferSource', 'createWaveShaper', 'createStereoPanner', 'createAnalyser', 'createConvolver', 'createDelay', 'createDynamicsCompressor']) { const o = P[m]; if (o) P[m] = function () { NODES_MADE++; return o.apply(this, arguments); }; } })();
let PAD_CTX = false;   // true while a pad, section or the drum machine is playing a note (29-padbus.js): they have their own sound path
function duckNodes() { return PAD_CTX && G0 ? [G0.duck, G0.duckPad] : [G.duck, G.duckPad]; }
function buildGraph() {
  const AC = window.AudioContext || window.webkitAudioContext;
  // steady: ask for a bigger sound buffer (about 40 ms instead of the smallest possible), so a busy phone doesn't crackle
  try { ac = new AC({ latencyHint: st.steady ? 'playback' : 'interactive' }); } catch (e) { ac = new AC(); }
  const comp = ac.createDynamicsCompressor(); comp.threshold.value = -16; comp.ratio.value = 4; comp.attack.value = 0.004; comp.release.value = 0.2;
  const master = ac.createGain(); master.gain.value = 0.6;
  const tone = ac.createBiquadFilter(); tone.type = 'lowpass'; tone.frequency.value = 20000; tone.Q.value = 0.7;    // 'underwater' when the shield is offline
  const warm = ac.createBiquadFilter(); warm.type = 'highshelf'; warm.frequency.value = 6000;
  const bus = ac.createGain();
  const lim = ac.createDynamicsCompressor(); lim.threshold.value = -4; lim.knee.value = 0; lim.ratio.value = 20; lim.attack.value = 0.001; lim.release.value = 0.08;
  bus.connect(tone); tone.connect(warm); warm.connect(comp); comp.connect(master); master.connect(lim); lim.connect(ac.destination);
  // reverbs: convolution for full sound, the light kind on Lighter sound (phones)
  const conv = (sec, dec) => { const c = ac.createConvolver(); c.buffer = makeImpulse(sec, dec); c.connect(bus); return c; };
  const verb = st.lite ? cheapVerb(2.2, bus) : conv(2.6, 3); const verbIn = ac.createGain(); verbIn.connect(verb);
  const gateVerb = st.lite ? cheapVerb(0.4, bus, true) : conv(0.45, 0.6); const gateIn = ac.createGain(); gateIn.connect(gateVerb);
  const dly = ac.createDelay(2), fb = ac.createGain(), dlf = ac.createBiquadFilter(), dlyIn = ac.createGain();
  dlf.type = 'lowpass'; dlf.frequency.value = 3200; dlyIn.connect(dly); dly.connect(dlf); dlf.connect(fb); fb.connect(dly); dlf.connect(bus);
  const lay = {};
  for (const k of ['drums', 'bass', 'pad', 'arp', 'guitar', 'lead', 'rise', 'acoustic', 'fxhit', 'track']) { const g = ac.createGain(); g.connect(bus); lay[k] = g; }
  const duck = ac.createGain(); duck.connect(lay.bass); const duckPad = ac.createGain(); duckPad.connect(lay.pad);
  const drive = ac.createWaveShaper(); drive.curve = driveCurve(st.fx.drive); drive.oversample = st.lite ? 'none' : '2x';
  const cab = ac.createBiquadFilter(); cab.type = 'lowpass'; cab.frequency.value = 3800; cab.Q.value = 0.9;
  const cab2 = ac.createBiquadFilter(); cab2.type = 'peaking'; cab2.frequency.value = 1500; cab2.gain.value = 4;
  const guitarIn = ac.createGain(); guitarIn.connect(drive); drive.connect(cab); cab.connect(cab2); cab2.connect(lay.guitar);
  // overcharge tension: a shimmering drone and a noise riser, levels set every tick
  const tension = ac.createGain(); tension.gain.value = 0; tension.connect(bus); tension.connect(verbIn);
  const tOscs = [];
  for (const [semi, type] of [[0, 'sawtooth'], [1, 'sawtooth'], [12, 'triangle']]) { const o = ac.createOscillator(); o.type = type; o.frequency.value = 440; const f = ac.createBiquadFilter(); f.type = 'bandpass'; f.Q.value = 6; f.frequency.value = 1800; const g = ac.createGain(); g.gain.value = 0.05; o.connect(f); f.connect(g); g.connect(tension); o.start(); tOscs.push({ o, semi, f }); }
  const nb = ac.createBuffer(1, ac.sampleRate * 2, ac.sampleRate); { const d = nb.getChannelData(0); for (let i = 0; i < d.length; i++) d[i] = Math.random() * 2 - 1; }
  const riser = ac.createBufferSource(); riser.buffer = nb; riser.loop = true; const rf = ac.createBiquadFilter(); rf.type = 'bandpass'; rf.Q.value = 3; rf.frequency.value = 800; const rg = ac.createGain(); rg.gain.value = 0; riser.connect(rf); rf.connect(rg); rg.connect(bus); riser.start();
  G0 = { lay, duck, duckPad, guitarIn, verbIn, dlyIn, gateIn }; RIGS.clear();
  G = { verb, gateVerb, lim, comp, master, tone, warm, bus, verbIn, gateIn, dly, fb, dlyIn, lay, duck, duckPad, drive, guitarIn, leadCurve: driveCurve(st.fx.drive * 0.8), tension, tOscs, rf, rg, noise: nb };
  buildLayerStrips(); applyFx(); applyMix();
  if (typeof mixAttach === 'function') mixAttach();   // auto mix (22-mix.js) slots in after the layer strips
}
function applyFx() {
  if (!G) return;
  const t = ac.currentTime, f = st.fx;
  G.verbIn.gain.setTargetAtTime(f.reverb * 0.9, t, 0.1);
  G.dlyIn.gain.setTargetAtTime(f.delay * 0.7, t, 0.1);
  G.fb.gain.setTargetAtTime(f.feedback * 0.8, t, 0.1);
  G.dly.delayTime.setTargetAtTime(60 / st.bpm * 0.75, t, 0.05);       // dotted eighth
  G.drive.curve = driveCurve(f.drive); G.leadCurve = driveCurve(f.drive * 0.8);
  G.warm.gain.setTargetAtTime((0.5 - f.warmth) * 14, t, 0.1);
}
let soloLayer = null;
const LAYER_OFF = {};   // layers switched off with the tick boxes beside the graph (kept for this visit only, so nothing is silent after a reload)
const layerLevel = (k) => LAYER_OFF[k] || (soloLayer && soloLayer !== k) ? 0 : st.mix[k];
function applyMix() { if (!G) return; const t = ac.currentTime; for (const k in st.mix) G.lay[k].gain.setTargetAtTime(layerLevel(k), t, 0.08); G.lay.fxhit.gain.value = 0.8; G.lay.track.gain.setTargetAtTime(track.buf && st.trackOn ? st.trackVol : 0, t, 0.08); }

// ---------------------------------------------------------------- instruments (each plays one note at time t)
function pan(dest, p) { if (!ac.createStereoPanner) return dest; const n = ac.createStereoPanner(); n.pan.value = clamp(p * st.fx.width, -1, 1); n.connect(dest); return n; }
let LIVE_FAST = false;
function env(g, t, a, peak, d, sus, rel, end) { if (LIVE_FAST) a = Math.min(a, 0.008); g.gain.setValueAtTime(0.0001, t); g.gain.linearRampToValueAtTime(peak, t + a); g.gain.setTargetAtTime(peak * sus, t + a, d); g.gain.setTargetAtTime(0.0001, end, rel); }
// tail: how long the oscillator keeps running after the note ends, long enough for its release to fade right out (so no clicks), short enough to keep the load down
let OSC_TAIL = 0.3;
function osc(type, f, t, end, det) { const o = ac.createOscillator(); o.type = type; o.frequency.value = f; if (det) o.detune.value = det; o.start(t); o.stop(end + OSC_TAIL); VOICE_ENDS.push(end + OSC_TAIL); return o; }
// ---------- note budget: phones run out of audio headroom if too much sounds at once (crackle, then the sound stops).
// Every oscillator's end time is kept; when the count gets near the limit, background notes from pads and sections are
// skipped first (pad chords, arpeggios, strums, quiet notes). Kick, snare, bass and lead keep playing until well past it.
const VOICE_ENDS = [];
let voiceWarned = 0, VOICE_SKIPS = 0;
function voicesAlive() { if (!ac) return 0; const now = ac.currentTime; let w = 0; for (let i = 0; i < VOICE_ENDS.length; i++) if (VOICE_ENDS[i] > now) VOICE_ENDS[w++] = VOICE_ENDS[i]; VOICE_ENDS.length = w; return w; }
function voiceCap() { return st.lite ? 100 : 220; }
function voiceRoom(e) {
  const n = voicesAlive(), cap = voiceCap(); if (n < cap * 0.75) return true;
  const key = e.kind === 'kick' || e.kind === 'snare' || e.kind === 'bass' || (e.kind === 'mel' && e.lane === 'lead');
  const ok = key ? n < cap * 1.3 : n < cap && (e.v == null || e.v >= 0.55) && !['pad', 'arp', 'strum', 'pluck'].includes(e.kind);
  if (ok) return true;
  VOICE_SKIPS++;
  if (performance.now() - voiceWarned > 30000) { voiceWarned = performance.now(); flash('Lots playing at once: some background notes are being skipped so the sound doesn\'t break up.'); }
  return false;
}
const INST = {
  synth(dest, t, m, d, v) { OSC_TAIL = 0.65;  const g = ac.createGain(), lp = ac.createBiquadFilter(); lp.type = 'lowpass'; lp.Q.value = 4; lp.frequency.setValueAtTime(900, t); lp.frequency.exponentialRampToValueAtTime(4200 + v * 2500, t + 0.06); lp.frequency.setTargetAtTime(1800, t + 0.08, 0.3);
    const vib = osc('sine', 5.5, t, t + d), vg = ac.createGain(); vg.gain.setValueAtTime(0, t); vg.gain.linearRampToValueAtTime(8, t + Math.min(d, 0.6)); vib.connect(vg);
    for (const det of st.lite ? [0] : [-9, 9]) { const o = osc('sawtooth', mtof(m), t, t + d, det); vg.connect(o.detune); o.connect(lp); }
    lp.connect(g); env(g, t, 0.012, 0.22 * v, 0.25, 0.7, 0.12, t + d); g.connect(dest); g.connect(G.dlyIn); g.connect(G.verbIn); },
  guitar(dest, t, m, d, v) { OSC_TAIL = 0.55; 
    const pre = ac.createGain(); pre.gain.value = 0.55;
    const vib = osc('sine', 5.2, t, t + d), vg = ac.createGain(); vg.gain.setValueAtTime(0, t); vg.gain.linearRampToValueAtTime(14, t + Math.min(d, 0.5)); vib.connect(vg);
    for (const det of st.lite ? [0] : [-6, 7]) { const o = osc('sawtooth', mtof(m), t, t + d, det); o.frequency.setValueAtTime(mtof(m) * 0.985, t); o.frequency.linearRampToValueAtTime(mtof(m), t + 0.05); vg.connect(o.detune); o.connect(pre); }
    const sh = ac.createWaveShaper(); sh.curve = G.leadCurve; const cab = ac.createBiquadFilter(); cab.type = 'lowpass'; cab.frequency.value = 4200; cab.Q.value = 0.8;
    const g = ac.createGain(); pre.connect(sh); sh.connect(cab); cab.connect(g);
    env(g, t, 0.006, 0.34 * v, 0.4, 0.8, 0.1, t + d); g.connect(dest); g.connect(G.verbIn); g.connect(G.dlyIn); },
  square(dest, t, m, d, v) { OSC_TAIL = 0.45;  const g = ac.createGain(), lp = ac.createBiquadFilter(); lp.type = 'lowpass'; lp.frequency.value = 3000; const o = osc('square', mtof(m), t, t + d); const o2 = st.lite ? null : osc('square', mtof(m) * 2.003, t, t + d); const g2 = ac.createGain(); g2.gain.value = 0.25; if (o2) { o2.connect(g2); g2.connect(lp); } o.connect(lp); lp.connect(g); env(g, t, 0.005, 0.13 * v, 0.2, 0.6, 0.08, t + d); g.connect(dest); g.connect(G.dlyIn); },
  brass(dest, t, m, d, v) { OSC_TAIL = 0.8;  const g = ac.createGain(), lp = ac.createBiquadFilter(); lp.type = 'lowpass'; lp.Q.value = 2; lp.frequency.setValueAtTime(500, t); lp.frequency.linearRampToValueAtTime(3000, t + 0.09); lp.frequency.setTargetAtTime(1600, t + 0.1, 0.4);
    for (const det of st.lite ? [-8, 8] : [-12, 0, 12]) osc('sawtooth', mtof(m), t, t + d, det).connect(lp); lp.connect(g); env(g, t, 0.05, 0.16 * v, 0.3, 0.8, 0.15, t + d); g.connect(dest); g.connect(G.verbIn); },
  bell(dest, t, m, d, v) { OSC_TAIL = Math.max(0.05, 1.85 - d);  const g = ac.createGain(); for (const [mul, a] of [[1, 1], [2.76, 0.4], [5.4, 0.15]]) { const o = osc('sine', mtof(m + 12) * mul, t, t + d); const og = ac.createGain(); og.gain.value = a; o.connect(og); og.connect(g); } g.gain.setValueAtTime(0.0001, t); g.gain.linearRampToValueAtTime(0.12 * v, t + 0.005); g.gain.exponentialRampToValueAtTime(0.0001, t + 1.8); g.connect(dest); g.connect(G.verbIn); g.connect(G.dlyIn); },
  pluck(dest, t, m, d, v) { const b = ksBuffer(m), s = ac.createBufferSource(); s.buffer = b; const g = ac.createGain(); g.gain.value = 0.55 * v; s.connect(g); g.connect(pan(dest, rnd(-0.4, 0.4))); g.connect(G.verbIn); s.start(t); }
};
// ---------------------------------------------------------------- stage 3: more sounds (from Terry's listening: trance, organ, bossa, twang, lo-fi, choir, industrial)
// plucked strings with a choice of character: 'soft' nylon, 'bright' twangy steel
const ksCacheV = new Map();
function ksBufferV(m, variant) {
  const key = m + variant; if (ksCacheV.has(key)) return ksCacheV.get(key);
  const sr = ac.sampleRate, len = Math.floor(sr * (variant === 'soft' ? 2.6 : 1.8)), b = ac.createBuffer(1, len, sr), d = b.getChannelData(0);
  const p = Math.max(2, Math.round(sr / mtof(m))), ring = new Float32Array(p);
  for (let i = 0; i < p; i++) ring[i] = variant === 'soft' ? (Math.random() * 2 - 1) * 0.6 + (i < p / 2 ? 0.4 : -0.4) : Math.random() * 2 - 1;
  let idx = 0, last = 0; const damp = variant === 'soft' ? 0.997 - (m - 40) * 0.0002 : 0.9975 - (m - 40) * 0.00025, mix = variant === 'soft' ? 0.5 : 0.5;
  for (let i = 0; i < len; i++) { const cur = ring[idx]; const nxt = variant === 'soft' ? (cur * 0.45 + last * 0.55) * damp : (cur * mix + last * (1 - mix)) * damp; last = cur; ring[idx] = nxt; d[i] = cur * (i < 30 ? i / 30 : 1); idx = (idx + 1) % p; }
  let lp = 0; const k = variant === 'soft' ? 0.18 : 0.6; for (let i = 0; i < len; i++) { lp += (d[i] - lp) * k; d[i] = variant === 'soft' ? lp * 1.1 : d[i] * 0.75 + lp * 0.35; }
  ksCacheV.set(key, b); return b;
}
function crushCurve(steps) { const n = 1024, c = new Float32Array(n); for (let i = 0; i < n; i++) { const x = i / (n - 1) * 2 - 1; c[i] = Math.round(x * steps) / steps; } return c; }
let CRUSH = null;
Object.assign(INST, {
  // trance supersaw: a wall of detuned saws
  supersaw(dest, t, m, d, v) { OSC_TAIL = 0.7; const g = ac.createGain(), lp = ac.createBiquadFilter(), hp = ac.createBiquadFilter(); lp.type = 'lowpass'; lp.frequency.value = 5200; lp.Q.value = 0.7; hp.type = 'highpass'; hp.frequency.value = 160;
    const dets = st.lite ? [-18, 0, 18] : [-28, -17, -8, 0, 8, 17, 28]; for (const det of dets) osc('sawtooth', mtof(m), t, t + d, det + rnd(-2, 2)).connect(hp);
    hp.connect(lp); lp.connect(g); env(g, t, 0.01, (0.5 / Math.sqrt(dets.length)) * 0.42 * v, 0.3, 0.75, 0.13, t + d); g.connect(dest); g.connect(G.verbIn); g.connect(G.dlyIn); },
  // drawbar organ with a spinning-speaker wobble and a little key click
  organ(dest, t, m, d, v) { OSC_TAIL = 0.15; const g = ac.createGain(), trem = ac.createGain(); trem.gain.value = 1;
    const bars = st.lite ? [[1, 1], [2, 0.6], [3, 0.35], [0.5, 0.5]] : [[0.5, 0.55], [1, 1], [1.5, 0.45], [2, 0.6], [3, 0.3], [4, 0.25], [6, 0.12]];
    for (const [mul, a] of bars) { const o = osc('sine', mtof(m) * mul, t, t + d), og = ac.createGain(); og.gain.value = a; o.connect(og); og.connect(trem); }
    const lfo = osc('sine', 6.3, t, t + d), lg = ac.createGain(); lg.gain.value = 0.18; lfo.connect(lg); lg.connect(trem.gain);
    trem.connect(g); env(g, t, 0.006, 0.12 * v, 0.05, 0.95, 0.04, t + d);
    noiseHit(t, dest, 'bandpass', 2500, 1.5, 0.05 * v, 0.012);
    g.connect(dest); g.connect(G.verbIn); },
  // nylon-string guitar: soft and warm
  nylon(dest, t, m, d, v) { const s = ac.createBufferSource(); s.buffer = ksBufferV(m, 'soft'); const g = ac.createGain(); g.gain.setValueAtTime(0.42 * v, t); g.gain.setTargetAtTime(0, t + Math.max(d, 0.25), 0.12); s.connect(g); g.connect(pan(dest, rnd(-0.25, 0.25))); g.connect(G.verbIn); s.start(t); s.stop(t + Math.max(d, 0.25) + 0.7); },
  // twangy slide guitar: bright steel string that slides up into the note
  twang(dest, t, m, d, v) { const s = ac.createBufferSource(); s.buffer = ksBufferV(m, 'bright'); s.playbackRate.setValueAtTime(0.94, t); s.playbackRate.setTargetAtTime(1, t, 0.05);
    const pk = ac.createBiquadFilter(); pk.type = 'peaking'; pk.frequency.value = 2600; pk.gain.value = 7; pk.Q.value = 1.2;
    const g = ac.createGain(); g.gain.setValueAtTime(0.42 * v, t); g.gain.setTargetAtTime(0, t + Math.max(d, 0.2), 0.1); s.connect(pk); pk.connect(g); g.connect(dest); g.connect(G.dlyIn); g.connect(G.verbIn); s.start(t); s.stop(t + Math.max(d, 0.2) + 0.6); },
  // lo-fi pocket synth: crunchy and a bit wobbly
  lofi(dest, t, m, d, v) { OSC_TAIL = 0.3; if (!CRUSH) CRUSH = crushCurve(6);
    const g = ac.createGain(), lp = ac.createBiquadFilter(), cr = ac.createWaveShaper(); cr.curve = CRUSH; lp.type = 'lowpass'; lp.frequency.value = 2400;
    const wow = osc('sine', 0.8, t, t + d), wg = ac.createGain(); wg.gain.value = 14; wow.connect(wg);
    for (const [type, mul, a] of [['triangle', 1, 1], ['square', 2, 0.25]]) { const o = osc(type, mtof(m) * mul, t, t + d), og = ac.createGain(); og.gain.value = a; wg.connect(o.detune); o.connect(og); og.connect(cr); }
    cr.connect(lp); lp.connect(g); env(g, t, 0.004, 0.2 * v, 0.2, 0.6, 0.05, t + d); g.connect(dest); g.connect(G.dlyIn); },
  // cinematic choir: an "aah" made from voice-like resonances
  choir(dest, t, m, d, v) { OSC_TAIL = 0.9; const g = ac.createGain(), mixIn = ac.createGain();
    const vib = osc('sine', 5, t, t + d), vg = ac.createGain(); vg.gain.value = 9; vib.connect(vg);
    for (const det of st.lite ? [0] : [-7, 6]) { const o = osc('sawtooth', mtof(m), t, t + d, det); vg.connect(o.detune); o.connect(mixIn); }
    for (const [f, q, a] of [[780, 7, 1], [1150, 8, 0.6], [2850, 10, 0.25]]) { const bp = ac.createBiquadFilter(); bp.type = 'bandpass'; bp.frequency.value = f; bp.Q.value = q; const bg = ac.createGain(); bg.gain.value = a; mixIn.connect(bp); bp.connect(bg); bg.connect(g); }
    env(g, t, 0.18, 0.85 * v, 0.4, 0.85, 0.25, t + d); g.connect(dest); g.connect(G.verbIn); }
});
Object.assign(LEADS, { supersaw: 'Trance supersaw', organ: 'Drawbar organ', nylon: 'Nylon guitar', twang: 'Twangy slide guitar', lofi: 'Lo-fi pocket synth', choir: 'Cinematic choir' });
// metallic hits for the industrial kit: inharmonic square waves, like struck metal
function metalHit(t, dest, v, dec, base) { const g = ac.createGain(), hp = ac.createBiquadFilter(); hp.type = 'highpass'; hp.frequency.value = 5000;
  for (const r of st.lite ? [1, 1.48, 2.21] : [1, 1.34, 1.48, 1.83, 2.21, 2.67]) osc('square', base * r, t, t + dec + 0.05).connect(hp);
  hp.connect(g); g.gain.setValueAtTime(0.06 * v, t); g.gain.exponentialRampToValueAtTime(0.0001, t + dec); g.connect(dest); return g; }
// bossa and country comping: chord shapes strummed across the strings
function jazzTones(chord, m0) { const sc = chord.sc, d = chord.deg, pc = (i) => { const o = Math.floor(i / 7); return sc[((i % 7) + 7) % 7] + 12 * o; }; const r = pc(d); return [0, pc(d + 2) - r, pc(d + 4) - r, pc(d + 6) - r, pc(d + 8) - r + (pc(d + 8) - r < 12 ? 12 : 0)]; }
function strum(t, m, ivs, d, v, inst, dest) { const gap = inst === 'twang' ? 0.012 : 0.022; ivs.forEach((iv, k) => { const g = ac.createGain(); g.gain.value = inst === 'nylon' ? 1.4 : 0.9; g.connect(dest); INST[inst](g, t + k * gap, m + iv, d, v * (k === 0 ? 1 : 0.8)); }); }
// Karplus–Strong plucked string, cached per note: the acoustic guitar
const ksCache = new Map();
function ksBuffer(m) {
  if (ksCache.has(m)) return ksCache.get(m);
  const sr = ac.sampleRate, len = Math.floor(sr * 2.2), b = ac.createBuffer(1, len, sr), d = b.getChannelData(0);
  const p = Math.max(2, Math.round(sr / mtof(m))), ring = new Float32Array(p);
  for (let i = 0; i < p; i++) ring[i] = Math.random() * 2 - 1;
  let idx = 0, last = 0; const damp = 0.996 - (m - 40) * 0.0003;
  for (let i = 0; i < len; i++) { const cur = ring[idx]; const nxt = (cur + last) * 0.5 * damp; last = cur; ring[idx] = nxt; d[i] = cur * (i < 40 ? i / 40 : 1); idx = (idx + 1) % p; }
  // body resonance: a little low warmth
  let lp = 0; for (let i = 0; i < len; i++) { lp += (d[i] - lp) * 0.35; d[i] = d[i] * 0.6 + lp * 0.7; }
  ksCache.set(m, b); return b;
}
function padNote(t, m, d, v) { OSC_TAIL = st.padInst === 'organ' ? 2.6 : 2.6; 
  const g = ac.createGain(), lp = ac.createBiquadFilter(); lp.type = 'lowpass';
  const kind = st.padInst, open = 700 + 3200 * clamp(state.filter, 0, 1);
  lp.frequency.setTargetAtTime(open, t, 0.4);
  if (kind === 'saw') for (const det of st.lite ? [-10, 10] : [-14, -4, 6, 15]) osc('sawtooth', mtof(m), t, t + d, det).connect(lp);
  else if (kind === 'choir') { lp.Q.value = 8; lp.frequency.value = 900; for (const det of [-8, 8]) osc('triangle', mtof(m), t, t + d, det).connect(lp); const f2 = ac.createBiquadFilter(); f2.type = 'bandpass'; f2.frequency.value = 2400; f2.Q.value = 5; osc('sawtooth', mtof(m), t, t + d, 3).connect(f2); f2.connect(lp); }
  else if (kind === 'supersaw') { for (const det of st.lite ? [-15, 0, 15] : [-25, -12, -4, 4, 12, 25]) osc('sawtooth', mtof(m), t, t + d, det).connect(lp); }
  else if (kind === 'drawbar') { const trem = ac.createGain(); for (const [mul, a] of [[0.5, 0.5], [1, 1], [2, 0.6], [3, 0.3]]) { const o = osc('sine', mtof(m) * mul, t, t + d), og = ac.createGain(); og.gain.value = a * 0.8; o.connect(og); og.connect(trem); } const lf = osc('sine', 6.3, t, t + d), lg = ac.createGain(); lg.gain.value = 0.2; lf.connect(lg); lg.connect(trem.gain); trem.connect(lp); lp.frequency.value = 6000; }
  else if (kind === 'organ') { for (const mul of [1, 2, 3]) { const o = osc('sine', mtof(m) * mul, t, t + d); const og = ac.createGain(); og.gain.value = 1 / mul; o.connect(og); og.connect(lp); } }
  else { const vib = osc('sine', 4.8 + Math.random(), t, t + d), vg = ac.createGain(); vg.gain.value = 6; vib.connect(vg); for (const det of st.lite ? [-8, 8] : [-10, 0, 10]) { const o = osc('sawtooth', mtof(m), t, t + d, det); vg.connect(o.detune); o.connect(lp); } lp.Q.value = 1; }
  lp.connect(g); env(g, t, kind === 'organ' || kind === 'drawbar' ? 0.06 : 0.6, (kind === 'supersaw' ? 0.045 : 0.06) * v, 0.6, 0.85, 0.5, t + d);
  g.connect(pan(G.duckPad, rnd(-0.7, 0.7))); g.connect(G.verbIn);
}
function bassNote(t, m, d, v) { OSC_TAIL = 0.25; 
  const g = ac.createGain(), lp = ac.createBiquadFilter(); lp.type = 'lowpass'; lp.Q.value = 5;
  const k = st.bassInst;
  if (k === 'upright') { const s = ac.createBufferSource(); s.buffer = ksBufferV(m, 'soft'); const ug = ac.createGain(); ug.gain.setValueAtTime(0.7 * v, t); ug.gain.setTargetAtTime(0, t + Math.max(d, 0.15), 0.07); const sub = osc('sine', mtof(m), t, t + d), sg = ac.createGain(); sg.gain.setValueAtTime(0.0001, t); sg.gain.linearRampToValueAtTime(0.22 * v, t + 0.01); sg.gain.setTargetAtTime(0, t + Math.max(d, 0.15), 0.06); sub.connect(sg); sg.connect(G.duck); s.connect(ug); ug.connect(G.duck); s.start(t); s.stop(t + Math.max(d, 0.15) + 0.5); return; }
  if (k === 'grit') { const sh = ac.createWaveShaper(); sh.curve = driveCurve(0.85); const bp = ac.createBiquadFilter(); bp.type = 'lowpass'; bp.frequency.value = 1400; bp.Q.value = 3; for (const [ty, det] of [['sawtooth', -6], ['square', 5]]) osc(ty, mtof(m), t, t + d, det).connect(sh); const sub = osc('sine', mtof(m), t, t + d), sg = ac.createGain(); sg.gain.value = 0.7; sub.connect(sg); sg.connect(g); sh.connect(bp); const pg = ac.createGain(); pg.gain.value = 0.35; bp.connect(pg); pg.connect(g); env(g, t, 0.003, 0.48 * v, 0.12, 0.7, 0.03, t + d); g.connect(G.duck); return; }
  lp.frequency.setValueAtTime(k === 'sub' ? 300 : 260, t); lp.frequency.exponentialRampToValueAtTime(k === 'sub' ? 400 : 1100 + state.filter * 900, t + 0.015); lp.frequency.setTargetAtTime(k === 'sub' ? 300 : 380, t + 0.02, 0.09);
  if (k !== 'sub') osc(k === 'pick' ? 'square' : 'sawtooth', mtof(m), t, t + d, -4).connect(lp);
  const sub = osc('sine', mtof(m), t, t + d); const sg = ac.createGain(); sg.gain.value = k === 'sub' ? 1.4 : 0.8; sub.connect(sg); sg.connect(g);
  lp.connect(g); env(g, t, 0.004, 0.32 * v, 0.15, k === 'pick' ? 0.5 : 0.8, 0.04, t + d); g.connect(G.duck);
}
function powerChord(t, m, d, v, mute) { OSC_TAIL = 0.2; 
  const g = ac.createGain();
  for (const [iv, det] of st.lite ? [[0, -4], [7, 3]] : [[0, -5], [0, 6], [7, -3], [12, 4]]) osc('sawtooth', mtof(m + iv), t, t + d, det).connect(g);
  const lp = ac.createBiquadFilter(); lp.type = 'lowpass'; lp.frequency.value = mute ? 900 : 5000;
  g.connect(lp); lp.connect(G.guitarIn);
  env(g, t, 0.003, (mute ? 0.12 : 0.15) * v, mute ? 0.04 : 0.6, mute ? 0.25 : 0.8, 0.03, t + d);
}
// drums
function noiseHit(t, dest, type, f, q, peak, dec, offsetSec) { const s = ac.createBufferSource(); s.buffer = G.noise; const fl = ac.createBiquadFilter(); fl.type = type; fl.frequency.value = f; fl.Q.value = q; const g = ac.createGain(); g.gain.setValueAtTime(peak, t); g.gain.exponentialRampToValueAtTime(0.0001, t + dec); s.connect(fl); fl.connect(g); g.connect(dest); s.start(t, offsetSec || Math.random()); s.stop(t + dec + 0.05); return g; }
function kick(t, v) { OSC_TAIL = 0.02; 
  const kit = st.drumKit, brush = kit === 'brushes', ind = kit === 'industrial';
  const o = osc('sine', 150, t, t + 0.5); o.frequency.setValueAtTime(kit === 'heavy' ? 120 : ind ? 190 : brush ? 110 : 160, t); o.frequency.exponentialRampToValueAtTime(ind ? 36 : 42, t + (ind ? 0.09 : 0.12));
  const g = ac.createGain(); g.gain.setValueAtTime((brush ? 0.4 : 0.9) * v, t); g.gain.exponentialRampToValueAtTime(0.0001, t + (kit === 'tight' || brush ? 0.25 : 0.42));
  if (ind) { const sh = ac.createWaveShaper(); sh.curve = driveCurve(0.9); const lv = ac.createGain(); lv.gain.value = 0.38; o.connect(g); g.connect(sh); sh.connect(lv); lv.connect(G.lay.drums); } else { o.connect(g); g.connect(G.lay.drums); }
  if (!brush) noiseHit(t, G.lay.drums, 'highpass', 3000, 0.7, (ind ? 0.3 : 0.18) * v, ind ? 0.03 : 0.02);
  // sidechain: the bass and pad duck under every kick
  const sc = st.fx.sidechain, now = ac.currentTime;
  for (const d of duckNodes()) { d.gain.cancelScheduledValues(Math.max(now, t - 0.001)); d.gain.setTargetAtTime(1 - sc * 0.8, t, 0.004); d.gain.setTargetAtTime(1, t + 0.03, 0.09); }
}
function snare(t, v) { OSC_TAIL = 0.02; 
  if (st.drumKit === 'brushes') { const s = ac.createBufferSource(); s.buffer = G.noise; const f = ac.createBiquadFilter(); f.type = 'bandpass'; f.frequency.value = 3200; f.Q.value = 0.6; const bg = ac.createGain(); bg.gain.setValueAtTime(0.0001, t); bg.gain.linearRampToValueAtTime(0.2 * v, t + 0.025); bg.gain.exponentialRampToValueAtTime(0.0001, t + 0.24); s.connect(f); f.connect(bg); bg.connect(pan(G.lay.drums, -0.15)); bg.connect(G.verbIn); s.start(t, Math.random()); s.stop(t + 0.3); return; }
  if (st.drumKit === 'industrial') { metalHit(t, G.lay.drums, v * 1.5, 0.22, 380); const n2 = noiseHit(t, G.lay.drums, 'bandpass', 1800, 1.8, 0.55 * v, 0.16); n2.connect(G.verbIn); OSC_TAIL = 0.02; }
  const o = osc('triangle', 190, t, t + 0.2); o.frequency.exponentialRampToValueAtTime(150, t + 0.08); const og = ac.createGain(); og.gain.setValueAtTime(0.35 * v, t); og.gain.exponentialRampToValueAtTime(0.0001, t + 0.12); o.connect(og); og.connect(G.lay.drums);
  const n = noiseHit(t, G.lay.drums, 'bandpass', st.drumKit === 'tight' ? 3500 : 2200, 0.8, 0.5 * v, st.drumKit === 'heavy' ? 0.28 : 0.2);
  if (st.gate && st.drumKit !== 'tight') { const gs = ac.createGain(); gs.gain.setValueAtTime(0.9 * v, t); gs.gain.setValueAtTime(0.9 * v, t + 0.22); gs.gain.linearRampToValueAtTime(0, t + 0.26); n.connect(gs); og.connect(gs); gs.connect(G.gateIn); }
  else n.connect(G.verbIn);
}
function hat(t, v, open) {
  if (st.drumKit === 'industrial') { metalHit(t, pan(G.lay.drums, 0.35), v, open ? 0.3 : 0.05, 330); return; }
  if (st.drumKit === 'brushes') { const s = ac.createBufferSource(); s.buffer = G.noise; const f = ac.createBiquadFilter(); f.type = 'highpass'; f.frequency.value = 6500; const hg = ac.createGain(); hg.gain.setValueAtTime(0.0001, t); hg.gain.linearRampToValueAtTime(0.06 * v, t + 0.015); hg.gain.exponentialRampToValueAtTime(0.0001, t + (open ? 0.16 : 0.07)); s.connect(f); f.connect(hg); hg.connect(pan(G.lay.drums, 0.4)); s.start(t, Math.random()); s.stop(t + 0.2); return; }
  noiseHit(t, pan(G.lay.drums, 0.35), 'highpass', 8000, 0.7, (open ? 0.12 : 0.08) * v, open ? 0.22 : 0.035); }
function crash(t, v) { const g = noiseHit(t, pan(G.lay.drums, -0.3), 'highpass', 4500, 0.5, 0.3 * v, 1.8); g.connect(G.verbIn); }
function tom(t, m, v) { OSC_TAIL = 0.02;  const o = osc('sine', mtof(m), t, t + 0.5); o.frequency.exponentialRampToValueAtTime(mtof(m) * 0.6, t + 0.25); const g = ac.createGain(); g.gain.setValueAtTime(0.55 * v, t); g.gain.exponentialRampToValueAtTime(0.0001, t + 0.35); o.connect(g); g.connect(pan(G.lay.drums, (m - 48) / 20)); g.connect(G.verbIn); }

