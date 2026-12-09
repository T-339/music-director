// 05-capture.js: Catch and keep: every layer is recorded as notes so you can catch the last few bars.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- catch and keep: every layer is always being recorded as notes
const CAP = { ev: [], chords: [] };
function absStep() { return state.bar * 16 + (state.step % 16); }
function rec(lane, kind, m, d, v, extra) {
  const snd = lane === 'drums' ? { kit: st.drumKit } : kind === 'pad' ? { inst: st.padInst } : kind === 'arp' ? { inst: st.arpInst || 'square' } : kind === 'pluck' ? { inst: st.acInst || 'pluck' } : kind === 'pc' && st.gtrTone ? { tone: st.gtrTone } : {};
  CAP.ev.push(Object.assign({ abs: absStep(), lane, kind, m, d, v }, snd, extra || {}));
  if (lane === 'drums') roll(state.curT, kind === 'tom' ? m : DRUM_Y[kind], 0.06, 'drums', v);
  if (CAP.ev.length > 24000) CAP.ev.splice(0, 6000);
}
const LAYER_NAMES = { drums: 'Drums', bass: 'Bass', pad: 'Pad', arp: 'Arpeggio', guitar: 'Rhythm guitar', lead: 'Lead melody', rise: 'Rising melody', acoustic: 'Acoustic' };
let clips = [];
try { clips = JSON.parse(localStorage.getItem('music-director-clips') || '[]'); } catch (e) { clips = []; }
const saveClips = () => { try { localStorage.setItem('music-director-clips', JSON.stringify(clips)); } catch (e) { flash('Clip shelf is full'); } };
function catchBars(nBars) {
  if (!playing) return;
  const endBar = state.bar, startBar = Math.max(0, endBar - nBars);
  if (endBar - startBar < 1) { flash('Let it play a bar first'); return; }
  const a0 = startBar * 16, a1 = endBar * 16, layers = {};
  for (const e of CAP.ev) if (e.abs >= a0 && e.abs < a1) { const c = Object.assign({}, e); c.rel = e.abs - a0; delete c.abs; (layers[e.lane] = layers[e.lane] || []).push(c); }
  if (!Object.keys(layers).length) { flash('Nothing played in those bars'); return; }
  const chords = []; for (let b = startBar; b < endBar; b++) chords.push(chordLabel(chordAt(b)));
  const n = clips.filter((c) => !c.saved).length;
  clips.unshift({ id: Date.now() + '' + Math.floor(Math.random() * 1000), name: 'Catch ' + new Date().toLocaleTimeString('en-GB', { hour: '2-digit', minute: '2-digit', second: '2-digit' }), bars: endBar - startBar, key: st.key, scale: st.scale, bpm: st.bpm, chords, layers, keep: Object.fromEntries(Object.keys(layers).map((k) => [k, true])), stars: 0, saved: false, made: Date.now() });
  // unsaved catches are kept to the last 12 so the shelf doesn't overflow
  let unsaved = 0; clips = clips.filter((c) => c.saved || ++unsaved <= 12);
  saveClips(); renderShelf(); flash('Caught the last ' + (endBar - startBar) + ' bars. It\'s in the Capture tab.');
  if (curTab !== 'capture') { newCatches++; const bd = $('#capBadge'); bd.textContent = newCatches; bd.hidden = false; }
}
// clip playback: loops in time with the band, starting on the next bar
const live = { clip: null, start: 0, begin: 0, solo: null, hold: false, trail: [] };
function playClipEvent(e, t, shift) {
  const sx = 60 / st.bpm / 4, d = e.d * sx;
  let m = e.m + shift;
  if (CUR_PAD != null && CUR_PAD === SK.pad && !isDrum(e) && (SK.active || SK.hold) && !skPlayMode()) m = degShift(m, transposeDeg(skVal('transpose')));
  if (SK.rec && CUR_PAD != null && CUR_PAD === SK.pad) { const rel = absStep() - SK.recFrom; if (rel >= 0) SK.take.push(Object.assign({}, e, { m, rel })); }
  if (!voiceRoom(e)) return;   // note budget (01-audio.js): skip background notes when the phone is near its limit
  const ov = padSound(e), sv = { drumKit: st.drumKit, padInst: st.padInst, bassInst: st.bassInst, gtrTone: st.gtrTone };
  if (e.lane === 'drums') st.drumKit = ov || e.kit || st.drumKit; else if (e.kind === 'pad') st.padInst = ov || e.inst || st.padInst; else if (e.kind === 'bass') st.bassInst = ov || e.style || st.bassInst; else if (e.kind === 'pc') st.gtrTone = e.tone || '';
  try {
  switch (e.kind) {
    case 'kick': kick(t, e.v); break;
    case 'snare': snare(t, e.v); break;
    case 'hat': hat(t, e.v, e.open); break;
    case 'crash': crash(t, e.v); break;
    case 'tom': tom(t, e.m, e.v); break;
    case 'bass': bassNote(t, m, d, e.v); break;
    case 'pad': padNote(t, m, d, e.v); break;
    case 'arp': { const g = ac.createGain(); g.gain.value = e.v; g.connect(G.lay.arp); const ins = ov || e.inst; INST[ins in INST ? ins : 'square'](g, t, m, d, 0.8); break; }
    case 'strum': strum(t, m, e.ivs || [0], d, e.v, (ov && ov in INST) ? ov : (e.inst in INST ? e.inst : 'nylon'), G.lay.guitar); break;
    case 'pc': powerChord(t, m, d, e.v, e.mute); break;
    case 'pluck': { const g = ac.createGain(); g.connect(G.lay.acoustic); const ins = ov || e.inst; INST[ins in INST ? ins : 'pluck'](g, t, m, d, e.v); break; }
    case 'mel': { const g = ac.createGain(); g.gain.value = e.v; const dest = e.lane === 'lead' ? G.lay.lead : G.lay.rise; if (e.under) { const lp = ac.createBiquadFilter(); lp.type = 'lowpass'; lp.frequency.value = 900 + 3000 * (e.lvl || 0.3); g.connect(lp); lp.connect(dest); } else g.connect(dest); { const ins = (ov && ov in INST) ? ov : e.inst; INST[ins] ? INST[ins](g, t, m, d, 0.9) : INST.synth(g, t, m, d, 0.9); } break; }
  }
  } finally { Object.assign(st, sv); }
  roll(t, e.lane === 'drums' ? (e.kind === 'tom' ? e.m : DRUM_Y[e.kind]) : m, e.lane === 'drums' ? 0.06 : d, e.lane, e.v);
}
const DRUMKINDS = ['crash', 'hat', 'snare', 'tom', 'kick'];
function isDrum(e) { return DRUMKINDS.includes(e.kind); }
function loopOf(c) { const total = c.bars * 16, len = clamp(c.loopLen || total, 1, total), st0 = clamp(c.loopStart || 0, 0, total - len); return { st0, len, total }; }
function playEntry(c, start, solo, t, relOverride) {
  const abs = absStep(), isLive = c === live.clip && start === live.start;
  if (abs < (isLive ? live.begin : start)) return;
  if (isLive && live.hold) return;
  const L = loopOf(c), rel = relOverride != null ? relOverride : L.st0 + (abs - start) % L.len, shift = st.key - c.key;
  if (isLive) { live.trail.push({ t, rel }); if (live.trail.length > 40) live.trail.shift(); }
  const TU = typeof turnFor === 'function' ? turnFor(c, rel, L, abs) : null, TR = TU && TU.T, rr = TU ? TU.rel : rel;   // a pad's turnaround (30-turnaround.js)
  for (const lane in c.layers) {
    // a layer you've picked to hear always plays, even if it was dropped from the catch
    if (solo ? solo !== lane : !c.keep[lane]) continue;
    for (const e of (TR ? TR[lane] || [] : c.layers[lane])) if (e.rel === rr) playClipEvent(e, brainOn() ? humanT(t, lane === 'drums' ? e.kind : lane, abs % 16) : t, isDrum(e) ? 0 : shift);
  }
}
function clipStep(t) {
  if (live.clip) playEntry(live.clip, live.start, live.solo, t);
  const abs = absStep();
  PADS.forEach((p, i) => {
    if (!p.clipId) return;
    if (p.queued === 'on' && abs >= p.at) { p.playing = true; p.queued = null; p.start = p.at; padsDirty = true; }
    if (p.queued === 'off' && abs >= p.at) { p.playing = false; p.queued = null; padsDirty = true; }
    if (p.playing) { const c = clipById(p.clipId); if (c) { const ro = skRepeatRel(i, c, p, abs); withPad(i, () => playEntry(c, p.start, p.lane, t, ro)); } else p.playing = false; }
  });
  if (typeof dmStep === 'function') dmStep(abs, t);   // the live drum machine (25-drum-machine.js) decides its bar before a section records it
  songRecordStep(abs); songPlayStep(t); skStep(abs, t);
}
function livePos() {
  if (!live.clip || !playing || !ac) return null;
  const now = ac.currentTime, sxd = 60 / st.bpm / 4, tr = live.trail;
  for (let i = tr.length - 1; i >= 0; i--) if (tr[i].t <= now) return tr[i].rel + Math.min(1, (now - tr[i].t) / sxd);
  return null;
}
function clipById(id) { return clips.find((c) => c.id === id); }
// when nothing else is playing, move the clock to a bar line so whatever starts now sits on the bar
function rephaseClock(force) { if (!playing) return; if (!force && (state.bandOn || PADS.some((p) => p.playing || p.queued) || SP.on || REC.on)) return; state.bar += 1; state.step = state.bar * 16; }
function launchClip(c, soloLane, alone, fromRel) {
  if (alone) { bandWanted = false; state.bandOn = false; }
  if (!playing) startMusic();
  if (SP.on) stopSong();
  live.clip = c; live.solo = soloLane || null; live.hold = false; live.trail = [];
  const L = loopOf(c); let r = fromRel == null ? L.st0 : Math.round(fromRel); if (r < L.st0 || r >= L.st0 + L.len) r = L.st0;
  // anything else playing (pads, band): join it on the next bar; otherwise start straight away on a fresh bar
  const others = state.bandOn || PADS.some((p) => p.playing || p.queued) || REC.on;
  if (!others) rephaseClock(true);
  const begin = others ? launchPoint(null, true) : absStep();
  live.begin = begin; live.start = begin - (r - L.st0);
  if (alone && soloLayer) { soloLayer = null; applyMix(); }
  if (soloLane && st.mix[soloLane] === 0) setTimeout(() => flash('The ' + LAYER_NAMES[soloLane] + ' fader in the mixer is at zero, so you won\'t hear it'), 1600);
  if (!alone) { bandWanted = true; state.bandOn = true; }
  renderShelf();
  flash((alone ? 'Playing ' : 'Layering ') + (soloLane ? LAYER_NAMES[soloLane] + ' from ' : '') + '"' + c.name + '"' + (alone ? ' on its own' : ' over the band'));
}
function stopClip() { if (live.clip && live.clip === ED.clip && !live.hold) ED.pos = edPlayPos(); live.clip = null; live.solo = null; live.hold = false; live.trail = []; state.bandOn = bandWanted; renderShelf(); }

