// 23-guard.js: the safety net. If the phone's audio engine gives up (it can when far too much plays at once: crackle,
// then silence while the screen carries on), this notices within a few seconds, rebuilds the sound engine and brings
// back what was playing: the band, the pads and the song or section.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

const GUARD = { lastT: -1, lastWall: 0, silentSince: 0, an: null, anG: null, buf: new Float32Array(2048), rescues: 0, busy: false };
function somethingPlaying() { return playing && (state.bandOn || PADS.some((p) => p.playing) || SP.on || !!live.clip); }
function guardTick() {
  if (GUARD.busy || !ac || !G || document.hidden || !somethingPlaying()) { GUARD.lastT = -1; GUARD.silentSince = 0; return; }
  const now = performance.now();
  if (ac.state === 'suspended' || ac.state === 'interrupted') { ac.resume().catch(() => {}); GUARD.lastT = -1; return; }
  if (ac.state === 'closed') return audioRescue('closed');
  // the audio clock has stopped moving
  if (GUARD.lastT >= 0 && ac.currentTime === GUARD.lastT) { if (now - GUARD.lastWall > 2000) return audioRescue('stalled'); }
  else { GUARD.lastT = ac.currentTime; GUARD.lastWall = now; }
  // the output is broken (not-a-number) or dead silent while plenty should be sounding
  if (GUARD.anG !== G) { GUARD.an = ac.createAnalyser(); GUARD.an.fftSize = 2048; G.lim.connect(GUARD.an); GUARD.anG = G; }
  GUARD.an.getFloatTimeDomainData(GUARD.buf);
  let s = 0; for (let i = 0; i < GUARD.buf.length; i++) { const x = GUARD.buf[i]; if (x !== x) return audioRescue('broken'); s += x * x; }
  if (s === 0 && voicesAlive() > 8) { if (!GUARD.silentSince) GUARD.silentSince = now; else if (now - GUARD.silentSince > 2500) return audioRescue('silent'); }
  else GUARD.silentSince = 0;
}
function audioRescue(why) {
  if (GUARD.busy) return; GUARD.busy = true; GUARD.rescues++;
  const dm = typeof DM !== 'undefined' && DM.on ? DM.verse : null, pads = PADS.map((p) => !!(p.playing || p.queued === 'on')), band = !!(bandWanted && state.bandOn), song = SP.on ? { list: SP.list, loop: SP.loop, what: SP.what } : null;
  if (typeof AREC !== 'undefined' && AREC.on) { try { stopAudioRec(true); } catch (e) {} }
  if (REC.on) { try { stopRecording(); } catch (e) {} }
  try { stopMusic(); } catch (e) {}
  const old = ac; ac = null; G = null; G0 = null; RIGS.clear(); GUARD.anG = null; VOICE_ENDS.length = 0;
  try { old.close(); } catch (e) {}
  flash('The sound engine got overloaded and stopped, so it has been restarted. Fewer pads at once keeps it smooth.');
  setTimeout(() => {
    try {
      if (band) { bandWanted = true; state.bandOn = true; startMusic(); }
      if (song) playList(song.list, song.loop, song.what);
      else pads.forEach((on, i) => { if (on) togglePad(i); });
      if (dm && !song) { const intro = DM.intro; DM.intro = false; dmStart(dm); DM.intro = intro; }
      padsDirty = true; if (typeof syncBandBtn === 'function') syncBandBtn();
    } finally { GUARD.busy = false; GUARD.lastT = -1; GUARD.silentSince = 0; }
  }, 400);
}
setInterval(guardTick, 500);
