// 23-guard.js: the safety net. If the phone's audio engine gives up (it can when far too much plays at once: crackle,
// then silence while the screen carries on), this notices within a few seconds, rebuilds the sound engine and brings
// back what was playing: the band, the pads and the song or section.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

const GUARD = { lastT: -1, lastWall: 0, silentSince: 0, an: null, anG: null, buf: new Float32Array(2048), rescues: 0, busy: false };
function somethingPlaying() { return playing && (state.bandOn || PADS.some((p) => p.playing) || SP.on || !!live.clip || (typeof DM !== 'undefined' && DM.on)); }
// sound health: is the phone keeping up? speed = how fast the audio clock really runs (100% = on time; lower = the sound
// is slowed down and crackly because the phone can't work it out fast enough), late = notes that came out late
const HEALTH = { pts: [], speed: null, late: 0, warnedAt: 0, crk: 0, crkTotal: 0 };
// crackles: the browser counts the moments the sound card ran dry (audible as a crackle or a dropout), where it can
function underruns() { try { const s = ac && ac.playbackStats; return s ? s.underrunEvents : null; } catch (e) { return null; } }
function healthTick() {
  if (!ac || !playing || document.hidden || ac.state !== 'running') { HEALTH.pts = []; HEALTH.speed = null; return; }
  const now = performance.now(); HEALTH.pts.push([now, ac.currentTime, LATE_STEPS, underruns()]);
  while (HEALTH.pts.length > 2 && now - HEALTH.pts[0][0] > 4000) HEALTH.pts.shift();
  const a = HEALTH.pts[0], b = HEALTH.pts[HEALTH.pts.length - 1];
  if (b[0] - a[0] < 2500) return;
  HEALTH.speed = Math.min(100, Math.round(100 * (b[1] - a[1]) / ((b[0] - a[0]) / 1000))); HEALTH.late = b[2] - a[2];
  HEALTH.crk = b[3] == null || a[3] == null ? null : b[3] - a[3]; HEALTH.crkTotal = b[3];
  if ((HEALTH.speed < 95 || HEALTH.late > 3) && now - HEALTH.warnedAt > 60000) {
    HEALTH.warnedAt = now;
    flash('Your phone is struggling to keep up (sound running at ' + HEALTH.speed + '% speed' + (HEALTH.late ? ', ' + HEALTH.late + ' late notes' : '') + '). Try Lighter sound on, fewer pads with effects, battery saver off, or close other apps.');
  }
}
function healthText() { return HEALTH.speed == null ? '' : ' · sound ' + HEALTH.speed + '%' + (HEALTH.crk ? ' · ' + HEALTH.crk + ' crackle' + (HEALTH.crk > 1 ? 's' : '') : '') + (HEALTH.late ? ' ⚠' : ''); }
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
  if (GUARD.busy) return; if (typeof diagCrash === 'function') try { diagCrash(why); } catch (e) {} GUARD.busy = true; GUARD.rescues++;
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
setInterval(healthTick, 500);
