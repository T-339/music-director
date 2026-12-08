// 04-game.js: Game-state reactions: beam, meltdown, danger, shield, simulated play.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- game-state reactions
let simT = 0, simPhase = 'fill';
function gameLive() { return st.mode === 'reactive' && st.gameFx !== false && playing && state.bandOn; }
function updateState(dt) {
  if (gameLive() && st.autoplay) {
    simT += dt;
    if (simPhase === 'fill') { st.meter = clamp(st.meter + dt * rnd(4, 9), 0, 150); st.danger = clamp(0.3 + 0.5 * Math.sin(simT * 0.15) ** 2, 0, 1); if (st.meter > 92 + Math.random() * 40 && Math.random() < dt * 0.4) { fireBeam(); simPhase = 'nerf'; simT = 0; } }
    else if (simPhase === 'nerf') { st.nerf = true; st.meter = 0; if (simT > 2.5) { st.nerf = false; simPhase = 'fill'; } }
    syncGameUi();
  }
  let I, filt;
  if (st.mode === 'reactive') {
    const m = st.meter / 100;
    I = clamp(0.15 + 0.45 * Math.min(m, 1) + 0.4 * st.danger, 0, 1);
    filt = clamp(0.25 + 0.75 * Math.min(m, 1), 0, 1);
    state.overcharge = st.meter > 100;
    state.halftime = st.nerf;
  } else { I = st.inten; filt = 0.3 + 0.7 * st.inten; state.overcharge = false; state.halftime = false; }
  if (state.releaseBars > 0) { I = clamp(I + 0.25, 0, 1); filt = 1; }
  if (state.melt > 0) { I = 0.1; state.melt -= dt; }
  state.intensity += (I - state.intensity) * Math.min(1, dt * 1.5);
  state.filter += (filt - state.filter) * Math.min(1, dt * 2);
  if (G) {
    const t = ac.currentTime, gl = gameLive(), oc = gl ? clamp((st.meter - 100) / 50, 0, 1) : 0;
    G.tone.frequency.setTargetAtTime(gl && st.nerf ? 650 : 20000, t, 0.12);
    G.lay.track.gain.setTargetAtTime(track.buf && st.trackOn && state.bandOn ? st.trackVol : 0, t, 0.08);
    G.tension.gain.setTargetAtTime(oc * 0.5, t, 0.2);
    for (const o of G.tOscs) { o.o.frequency.setTargetAtTime(mtof(72 + st.key + o.semi) * (1 + oc * 0.01), t, 0.3); o.f.frequency.setTargetAtTime(1200 + oc * 3000, t, 0.3); }
    G.rg.gain.setTargetAtTime(oc * 0.07, t, 0.2); G.rf.frequency.setTargetAtTime(600 + oc * 5000, t, 0.3);
  }
  state.section = state.melt > 0 ? 'Meltdown' : state.acoustic > 0 ? 'Acoustic moment' : st.mode === 'reactive' && st.nerf ? 'Shield offline' : state.overcharge ? 'Overcharge!' : state.releaseBars > 0 ? 'Release' : state.intensity < 0.3 ? 'Calm' : state.intensity < 0.55 ? 'Build' : state.intensity < 0.8 ? 'Battle' : 'Full assault';
}
function fireBeam() { OSC_TAIL = 0.3; 
  if (!G) return;
  if (!gameLive()) { flash(st.gameFx === false ? 'Game effects are off' : 'The beam only sounds while the band is playing'); return; } const t = brainOn() ? nextBeatTime() : nextStepTime(); state.releaseBars = 2;
  crash(t, 1.2); kick(t, 1.2);
  const chord = chordAt(state.bar), g = ac.createGain(); g.gain.value = 1; g.connect(G.lay.fxhit);
  for (const iv of chord.tones) for (const o of [0, 12]) INST.brass(g, t, 48 + st.key + iv + o - (st.key > 6 ? 12 : 0), 1.6, 1);
  powerChord(t, 36 + st.key + chord.tones[0] - (st.key > 6 ? 12 : 0) + 12, 1.8, 1.2, false);
  const sw = osc('sawtooth', 1200, t, t + 0.9); sw.frequency.exponentialRampToValueAtTime(60, t + 0.9); const sg = ac.createGain(); sg.gain.setValueAtTime(0.15, t); sg.gain.exponentialRampToValueAtTime(0.0001, t + 0.9); sw.connect(sg); sg.connect(G.lay.fxhit); sg.connect(G.verbIn);
  if (st.mode === 'reactive') { st.meter = 0; st.nerf = true; syncGameUi(); if (!st.autoplay) setTimeout(() => { st.nerf = false; syncGameUi(); }, 2500); }
  flash('Beam! Release');
}
function meltdown() { OSC_TAIL = 0.3; 
  if (!G) return;
  if (!gameLive()) { flash(st.gameFx === false ? 'Game effects are off' : 'Meltdown only sounds while the band is playing'); return; } const t = brainOn() ? nextBeatTime() : ac.currentTime + 0.02;
  G.bus.gain.cancelScheduledValues(t); G.bus.gain.setValueAtTime(1, t); G.bus.gain.linearRampToValueAtTime(0.15, t + 0.05); G.bus.gain.linearRampToValueAtTime(1, t + 5);
  const o = osc('sine', 90, t, t + 2); o.frequency.exponentialRampToValueAtTime(25, t + 1.8); const g = ac.createGain(); g.gain.setValueAtTime(1.2, t); g.gain.exponentialRampToValueAtTime(0.0001, t + 2); o.connect(g); g.connect(G.master);
  const n = noiseHit(t, G.master, 'lowpass', 1200, 0.7, 0.8, 2.2); n.connect(G.verbIn);
  state.melt = 4; if (st.mode === 'reactive') { st.meter = 0; syncGameUi(); }
  flash('Meltdown');
}

