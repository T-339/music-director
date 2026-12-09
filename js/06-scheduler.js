// 06-scheduler.js: The lookahead scheduler: plays 16th-note steps slightly ahead of time.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- scheduler
let playing = false, nextTime = 0, timer = null;
function nextStepTime() { return Math.max(ac.currentTime + 0.01, nextTime); }
let LATE_STEPS = 0;   // steps that were already due when the scheduler got to them (the phone is falling behind); 23-guard.js reports it
function scheduler() {
  const ahead = st.lite ? 0.25 : 0.15;   // plan a little further ahead on phones, so a busy moment doesn't make notes late (clicks)
  while (nextTime < ac.currentTime + ahead) {
    if (nextTime < ac.currentTime - 0.005) LATE_STEPS++;
    playStep(nextTime);
    clipStep(nextTime);
    nextTime += 60 / st.bpm / 4;
    state.step++; if (state.step % 16 === 0) { state.bar++; barTick(); }
  }
}
function startMusic(at) {
  if (!ac) buildGraph();
  if (ac.state === 'suspended') ac.resume();
  { const t = ac.currentTime; G.bus.gain.cancelScheduledValues(t); G.bus.gain.setValueAtTime(G.bus.gain.value, t); G.bus.gain.setTargetAtTime(1, t, 0.02); } // undo a recent stop's fade-out
  state.step = 0; state.bar = 0; state.arrI = state.intensity; state.fill = null; state.hold = {}; state.fades = []; state.acousticNext = false; CAP.ev = []; CAP.chords = []; startVoices(); // the bar count restarts, so old recordings would be mixed in by mistake
  nextTime = at || ac.currentTime + 0.12;
  playing = true; clearInterval(timer); timer = setInterval(scheduler, 25);
  if (track.buf && st.trackOn) startTrack(nextTime);

}
function stopMusic() { if (typeof DM !== 'undefined') { DM.on = false; DM.q = null; DM.cur = null; DM.dirty = true; } stopClip(); for (const p of PADS) { p.playing = false; p.queued = null; } padsDirty = true; playing = false; clearInterval(timer); stopTrack(); if (G) { const t = ac.currentTime; G.bus.gain.setTargetAtTime(0, t, 0.15); setTimeout(() => { if (!playing && G) G.bus.gain.setValueAtTime(1, ac.currentTime); }, 900); } }

