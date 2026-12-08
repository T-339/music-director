// 26-samples.js: real sampled instruments (piano, strings, guitars, basses, brass, drum kits and more).
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.
//
// The recordings are the GeneralUser GS 2.0.3 sound set by S. Christian Collins (see CREDITS.md), repacked into
// sounds/gm/ by tools/make_soundset.py: index.json says which recording plays for which note (with its tuning,
// loop and envelope), and each instrument family's recordings sit in one .json file. Nothing is downloaded until a
// sampled sound is chosen or used; then only that family's file comes down and only that instrument is decoded.
//
// Sampled sounds are named 'gm:<program>' (the 128 General MIDI instruments) and 'gmd:<program>' (drum kits). They
// go wherever a synth sound's name goes: INST (melodies, arps, pad melody overrides), st.padInst, st.bassInst,
// st.drumKit, st.arpInst, st.acInst, the drum programmer's kit, and st.gtrTone (the sound of the rhythm guitar's
// power chords). Until a sound has loaded, or if it can't be fetched (opened from a file, or offline), a similar
// synth sound stands in, so something always plays.

const GM_NAMES = ['Grand Piano', 'Bright Grand Piano', 'Electric Grand Piano', 'Honky-Tonk Piano', 'Tine Electric Piano', 'FM Electric Piano', 'Harpsichord', 'Clavinet', 'Celeste', 'Glockenspiel', 'Music Box', 'Vibraphone', 'Marimba', 'Xylophone', 'Tubular Bells', 'Dulcimer', 'Tonewheel Organ', 'Percussive Organ', 'Rock Organ', 'Pipe Organ', 'Reed Organ', 'Accordion', 'Harmonica', 'Bandoneon', 'Nylon Guitar', 'Steel Guitar', 'Jazz Guitar', 'Clean Guitar', 'Muted Guitar', 'Overdrive Guitar', 'Distortion Guitar', 'Guitar Harmonics', 'Acoustic Bass', 'Finger Bass', 'Pick Bass', 'Fretless Bass', 'Slap Bass 1', 'Slap Bass 2', 'Synth Bass 1', 'Synth Bass 2', 'Violin', 'Viola', 'Cello', 'Double Bass', 'Tremolo Strings', 'Pizzicato Strings', 'Orchestral Harp', 'Timpani', 'Fast Strings', 'Slow Strings', 'Synth Strings 1', 'Synth Strings 2', 'Concert Choir', 'Voice Oohs', 'Synth Voice', 'Orchestra Hit', 'Trumpet', 'Trombone', 'Tuba', 'Muted Trumpet', 'French Horns', 'Brass Section', 'Synth Brass 1', 'Synth Brass 2', 'Soprano Sax', 'Alto Sax', 'Tenor Sax', 'Baritone Sax', 'Oboe', 'English Horn', 'Bassoon', 'Clarinet', 'Piccolo', 'Flute', 'Recorder', 'Pan Flute', 'Bottle Blow', 'Shakuhachi', 'Whistle', 'Ocarina', 'Square Lead', 'Saw Lead', 'Synth Calliope', 'Chiffer Lead', 'Charang', 'Solo Vox', '5th Saw Wave', 'Bass & Lead', 'Fantasia', 'Warm Pad', 'Polysynth', 'Space Voice', 'Bowed Glass', 'Metal Pad', 'Halo Pad', 'Sweep Pad', 'Ice Rain', 'Soundtrack', 'Crystal', 'Atmosphere', 'Brightness', 'Goblin', 'Echo Drops', 'Star Theme', 'Sitar', 'Banjo', 'Shamisen', 'Koto', 'Kalimba', 'Bagpipes', 'Fiddle', 'Shenai', 'Tinker Bell', 'Agogo', 'Steel Drums', 'Wood Block', 'Taiko Drum', 'Melodic Tom', 'Synth Drum', 'Reverse Cymbal', 'Fret Noise', 'Breath Noise', 'Seashore', 'Birds', 'Telephone 1', 'Helicopter', 'Applause', 'Gun Shot'];
const GM_KITS = { 0: 'Standard', 8: 'Room', 16: 'Power', 24: 'Electronic', 25: '808/909', 26: 'Dance', 32: 'Jazz', 40: 'Brush', 48: 'Orchestral' };
// the short lists offered first, per layer (everything else is under "All instruments")
const GM_PICKS = {
  drums: [0, 8, 16, 24, 25, 26, 32, 40, 48],
  bass: [32, 33, 34, 35, 36, 38, 39, 43, 87],
  pad: [48, 49, 44, 50, 52, 53, 54, 89, 88, 91, 95, 19, 16, 61, 0, 4],
  arp: [0, 4, 5, 6, 8, 9, 10, 11, 12, 13, 46, 45, 24, 25, 108, 114, 80, 81],
  mel: [0, 4, 5, 7, 11, 12, 24, 25, 26, 27, 29, 30, 40, 56, 60, 61, 65, 66, 71, 73, 75, 79, 22, 80, 81, 84, 46, 108, 114],
  acoustic: [24, 25, 26, 27, 46, 105, 104, 107, 15],
  guitar: [29, 30, 27, 28, 26, 25, 24, 84]
};
const GM_BASE = 'sounds/gm/';
// sampled recordings come out quieter than the synths; these bring them into line (measured, see HANDOVER)
const GM_TRIM = { mel: 1.6, pad: 0.47, bass: 1.7, drums: 1.1, guitar: 3.2 };
const GM = { idx: null, idxLoad: null, byKey: {}, files: {}, fileLoad: {}, bufs: [], bufLoad: [], ready: {}, prep: {}, failedUntil: 0, warned: false, excl: {}, dec: null };

function isGM(k) { return typeof k === 'string' && (k.startsWith('gm:') || k.startsWith('gmd:')); }
function isGMKit(k) { return typeof k === 'string' && k.startsWith('gmd:'); }
function gmNum(k) { return +String(k).split(':')[1]; }
function gmName(k, plain) {
  if (!isGM(k)) return null; const n = gmNum(k);
  if (isGMKit(k)) return (GM_KITS[n] || 'Kit ' + n) + (plain ? ' kit' : ' kit (sampled)');
  return (GM_NAMES[n] || 'Instrument ' + n) + (plain ? '' : ' (sampled)');
}

// ---------------------------------------------------------------- fetching and decoding
function gmFetch(name, json) {
  return fetch(GM_BASE + name).then((r) => { if (!r.ok) throw new Error(name + ': ' + r.status); return json ? r.json() : r.arrayBuffer(); });
}
function gmIndex() {
  if (!GM.idxLoad) GM.idxLoad = gmFetch('index.json', true).then((j) => { GM.idx = j; for (const p of j.presets) GM.byKey[(p.bank === 128 ? 'gmd:' : 'gm:') + p.prog] = p; return j; });
  return GM.idxLoad;
}
// each family's recordings are one block of bytes, stored as base64 in a JSON file (any static host serves JSON)
function gmFile(f) {
  return GM.fileLoad[f] || (GM.fileLoad[f] = gmFetch(f + '.json', true).then((j) => { const s = atob(j.data), u = new Uint8Array(s.length); for (let i = 0; i < s.length; i++) u[i] = s.charCodeAt(i); return (GM.files[f] = u.buffer); }));
}
// decoding happens in its own little offline context, so it works before the music has started
function gmDecoder() {
  if (!GM.dec) { const C = window.OfflineAudioContext || window.webkitOfflineAudioContext; GM.dec = new C(1, 1, (typeof ac !== 'undefined' && ac && ac.sampleRate) || 48000); }
  return GM.dec;
}
function gmBuf(id) {
  if (GM.bufLoad[id]) return GM.bufLoad[id];
  const s = GM.idx.samples[id];
  GM.bufLoad[id] = gmFile(s.f).then((file) => {
    if (s.c === 'p') {   // short recordings are kept as plain 16-bit
      const i16 = new Int16Array(file, s.o, s.len), b = gmDecoder().createBuffer(1, s.len, s.r), d = b.getChannelData(0);
      for (let i = 0; i < s.len; i++) d[i] = i16[i] / 32768;
      return (GM.bufs[id] = b);
    }
    return new Promise((res, rej) => gmDecoder().decodeAudioData(file.slice(s.o, s.o + s.n), res, rej)).then((b) => (GM.bufs[id] = b));
  });
  GM.bufLoad[id].catch(() => { GM.bufLoad[id] = null; });
  return GM.bufLoad[id];
}
// get a sound ready. tell = say so on screen (when you've just picked it)
function gmPrepare(key, tell) {
  if (!isGM(key)) return Promise.resolve(false);
  if (GM.ready[key]) { if (tell) flash(gmName(key, true) + ' is ready'); return Promise.resolve(true); }
  if (GM.prep[key]) return GM.prep[key];
  if (tell) flash('Fetching the ' + gmName(key, true) + ' recordings…');
  const pr = gmIndex().then(() => {
    const p = GM.byKey[key]; if (!p) throw new Error('no sound called ' + key);
    return Promise.all([...new Set(p.z.map((z) => z.s))].map(gmBuf));
  }).then(() => {
    GM.ready[key] = true; GM.prep[key] = null;
    if (tell) flash(gmName(key, true) + ' is ready');
    return true;
  }).catch((err) => {
    GM.prep[key] = null; GM.failedUntil = Date.now() + 30000;
    console.warn('Sampled sound not loaded:', err);
    if (tell || !GM.warned) flash('Couldn\'t fetch the ' + gmName(key, true) + ' recordings (they need the web version, online). A synth sound is standing in.');
    GM.warned = true;
    return false;
  });
  GM.prep[key] = pr; return pr;
}
// get every sampled sound that's in use ready, so the first notes after opening the app aren't stand-ins
function gmInUse() {
  const keys = new Set([st.padInst, st.bassInst, st.drumKit, st.arpInst, st.acInst, st.gtrTone]);
  for (const k in st.leads) if (st.leads[k]) keys.add(k);
  if (typeof PADS !== 'undefined') for (const p of PADS) if (p && p.snd) for (const c in p.snd) keys.add(p.snd[c]);
  if (typeof DR !== 'undefined' && DR) keys.add(DR.kit);
  return [...keys].filter(isGM);
}
function gmWarm() { const keys = gmInUse(); let i = 0; const next = () => { if (i < keys.length) gmPrepare(keys[i++], false).then(next); }; next(); }

// ---------------------------------------------------------------- playing a note
const gmTc = (x) => Math.pow(2, x / 1200);   // SoundFont "timecents" to seconds
// play one note of a sampled sound. Returns false if it isn't ready yet (the caller plays a stand-in).
function gmNote(key, dest, t, m, d, v, o) {
  if (!GM.ready[key]) { if (!GM.prep[key] && Date.now() > GM.failedUntil) gmPrepare(key, false); return false; }
  o = o || {};
  const p = GM.byKey[key], drum = p.bank === 128, n = Math.round(m);
  const vel = clamp(Math.round(clamp(v, 0, 1.2) * 106), 1, 127);
  for (const z of p.z) {
    if (n < z.k[0] || n > z.k[1] || vel < z.v[0] || vel > z.v[1]) continue;
    const b = GM.bufs[z.s]; if (b) gmVoice(z, b, dest, t, m, d, vel, drum, o);
  }
  return true;
}
function gmVoice(z, b, dest, t, m, d, vel, drum, o) {
  const s = GM.idx.samples[z.s], rate = s.r, src = ac.createBufferSource(); src.buffer = b;
  const pr = Math.pow(2, ((m - z.r) * z.sc + z.t) / 1200); src.playbackRate.value = pr;
  const looped = z.lp && z.le > z.ls + 8;
  if (looped) { src.loop = true; src.loopStart = z.ls / rate; src.loopEnd = z.le / rate; }
  const e = z.e, kd = 60 - Math.round(m);
  const dly = gmTc(e[0]), att = gmTc(e[1]), hold = gmTc(e[2] + kd * e[6]), dec = gmTc(e[3] + kd * e[7]), sus = Math.pow(10, -e[4] / 200), rel = Math.min(gmTc(e[5]), drum ? 2.5 : 4);
  const peak = Math.pow(10, -z.a / 200) * Math.pow(vel / 127, 2) * (o.gain || 1);
  // when the note lets go: drums ring out their recording, everything else follows the note length
  const len = (b.duration - (z.o || 0) / rate) / pr;
  const end = drum ? t + (looped ? 1.2 : Math.min(len, 4)) : t + Math.max(d, 0.04);
  const stopAt = (looped || !drum ? end + rel : t + len) + 0.03;
  const g = ac.createGain(), gp = g.gain, t0 = t + dly, tA = t0 + Math.max(att, 0.002), tH = tA + hold;
  gp.setValueAtTime(0, t);
  if (t0 > t) gp.setValueAtTime(0, Math.min(t0, end));
  if (end > t0) {
    if (end <= tA) gp.linearRampToValueAtTime(peak * (end - t0) / (tA - t0), end);
    else {
      gp.linearRampToValueAtTime(peak, tA);
      if (end > tH) { gp.setValueAtTime(peak, tH); gp.setTargetAtTime(peak * sus, tH, Math.max(dec / 11, 0.003)); }
    }
  }
  gp.setTargetAtTime(0, end, Math.max(rel / 11, 0.008));
  // the instrument's own filter (darker recordings, filter sweeps), and the usual "softer is darker"
  let head = src;
  if (z.f && !(st.lite && !z.f[2] && z.f[0] > 11500)) {
    const [fc, q, mfc] = z.f, lp = ac.createBiquadFilter(); lp.type = 'lowpass';
    lp.frequency.value = Math.min(20000, 8.176 * gmTc(fc)); lp.Q.value = Math.max(0, q / 10);
    const vc = vel >= 64 ? -2400 * (1 - vel / 127) : 0, dp = lp.detune;
    dp.setValueAtTime(vc, t);
    if (mfc && z.m) {
      const me = z.m, m0 = t + gmTc(me[0]), mA = m0 + Math.max(gmTc(me[1]), 0.002), mH = mA + gmTc(me[2]), ms = 1 - me[4] / 1000;
      if (end > m0) {
        if (m0 > t) dp.setValueAtTime(vc, m0);
        if (end <= mA) dp.linearRampToValueAtTime(vc + mfc * (end - m0) / (mA - m0), end);
        else { dp.linearRampToValueAtTime(vc + mfc, mA); if (end > mH) { dp.setValueAtTime(vc + mfc, mH); dp.setTargetAtTime(vc + mfc * ms, mH, Math.max(gmTc(me[3]) / 4, 0.003)); } }
      }
      dp.setTargetAtTime(vc, end, Math.max(Math.min(gmTc(me[5]), 4) / 4, 0.005));
    }
    src.connect(lp); head = lp;
  }
  head.connect(g);
  g.connect(z.p && !st.lite ? pan(dest, z.p) : dest);
  if (o.verb) g.connect(G.verbIn);
  // choke groups: an open hi-hat is cut off by the next closed one, and so on
  if (z.x) {
    const ck = (o.kit || '') + ':' + z.x, list = (GM.excl[ck] || []).filter((x) => x.stop > ac.currentTime);
    for (const x of list) if (x.t < t) { try { x.g.gain.cancelScheduledValues(t); x.g.gain.setTargetAtTime(0, t, 0.01); x.src.stop(t + 0.08); } catch (err) {} }
    GM.excl[ck] = list.filter((x) => x.t >= t).concat([{ g, src, t, stop: stopAt }]);
  }
  src.start(t, (z.o || 0) / rate); src.stop(stopAt); VOICE_ENDS.push(stopAt);
}

// ---------------------------------------------------------------- stand-ins while loading, and the hooks into the synths
const GM_FAM_MEL = ['bell', 'bell', 'organ', 'pluck', 'pluck', 'brass', 'choir', 'brass', 'synth', 'synth', 'square', 'supersaw', 'synth', 'pluck', 'bell', 'synth'];
function gmStandIn(k, lane) {
  const n = gmNum(k), fam = Math.floor(n / 8);
  if (lane === 'pad') return fam === 2 ? 'organ' : fam === 6 && n >= 52 ? 'choir' : fam === 11 ? 'saw' : 'strings';
  if (lane === 'bass') return n === 38 || n === 39 || n === 87 ? 'pulse' : n === 32 || n === 43 ? 'upright' : 'pick';
  if (lane === 'drums') return [24, 25, 26].includes(n) ? 'tight' : n === 40 || n === 32 ? 'brushes' : n === 16 ? 'heavy' : 'gated';
  return GM_FAM_MEL[fam] || 'synth';
}
// melodies, arps, pad melody overrides, the lead rotation and the acoustic layer all play through INST
for (let n = 0; n < 128; n++) {
  const key = 'gm:' + n;
  INST[key] = function (dest, t, m, d, v) { if (!gmNote(key, dest, t, m, d, v, { verb: true, gain: GM_TRIM.mel })) INST[gmStandIn(key, 'mel')](dest, t, m, d, v); };
}
// swap a synth setting for a moment (to play a stand-in), then put it back
function gmWith(k, v, fn) { const was = st[k]; st[k] = v; try { fn(); } finally { st[k] = was; } }
const gmPadNote0 = padNote;
padNote = function (t, m, d, v) {
  const k = st.padInst; if (!isGM(k)) return gmPadNote0(t, m, d, v);
  if (gmNote(k, G.duckPad, t, m, d, v, { verb: true, gain: GM_TRIM.pad })) return;
  gmWith('padInst', gmStandIn(k, 'pad'), () => gmPadNote0(t, m, d, v));
};
const gmBassNote0 = bassNote;
bassNote = function (t, m, d, v) {
  const k = st.bassInst; if (!isGM(k)) return gmBassNote0(t, m, d, v);
  if (gmNote(k, G.duck, t, m, d, v, { gain: GM_TRIM.bass })) return;
  gmWith('bassInst', gmStandIn(k, 'bass'), () => gmBassNote0(t, m, d, v));
};
// the rhythm guitar's power chords: root, fifth and octave on a real guitar
const gmPowerChord0 = powerChord;
powerChord = function (t, m, d, v, mute) {
  const k = st.gtrTone; if (!isGM(k) || !GM.ready[k]) { if (isGM(k)) gmNote(k, G.lay.guitar, t, m, 0, 0); return gmPowerChord0(t, m, d, v, mute); }
  const dd = mute ? Math.min(d, 0.11) : d, vv = (mute ? 0.75 : 1) * v;
  for (const iv of st.lite ? [0, 7] : [0, 7, 12]) gmNote(k, G.lay.guitar, t + iv * 0.0006, m + iv, dd, vv * (iv ? 0.8 : 1), { gain: GM_TRIM.guitar });
};
// drums: General MIDI drum notes
function gmKitOn() { return isGMKit(st.drumKit); }
function gmDrum(n, t, v, dest) { return gmNote(st.drumKit, dest || G.lay.drums, t, n, 0.1, v, { kit: st.drumKit, gain: GM_TRIM.drums }); }
function gmDuck(t) {   // the same sidechain the synth kick does: bass and pad dip under every kick
  const sc = st.fx.sidechain, now = ac.currentTime;
  for (const d of [G0 ? G0.duck : G.duck, G0 ? G0.duckPad : G.duckPad]) { d.gain.cancelScheduledValues(Math.max(now, t - 0.001)); d.gain.setTargetAtTime(1 - sc * 0.8, t, 0.004); d.gain.setTargetAtTime(1, t + 0.03, 0.09); }
}
const gmKick0 = kick, gmSnare0 = snare, gmHat0 = hat, gmCrash0 = crash, gmTom0 = tom;
kick = function (t, v) { if (gmKitOn() && gmDrum(36, t, v)) return gmDuck(t); return gmKitOn() ? gmWith('drumKit', gmStandIn(st.drumKit, 'drums'), () => gmKick0(t, v)) : gmKick0(t, v); };
snare = function (t, v) {
  if (gmKitOn() && GM.ready[st.drumKit]) {
    const sg = ac.createGain(); sg.connect(G.lay.drums);
    if (st.gate) { const gs = ac.createGain(); gs.gain.setValueAtTime(0.9, t); gs.gain.setValueAtTime(0.9, t + 0.22); gs.gain.linearRampToValueAtTime(0, t + 0.26); sg.connect(gs); gs.connect(G.gateIn); }
    gmDrum(38, t, v, sg); return;
  }
  return gmKitOn() ? gmWith('drumKit', gmStandIn(st.drumKit, 'drums'), () => gmSnare0(t, v)) : gmSnare0(t, v);
};
hat = function (t, v, open) { if (gmKitOn() && gmDrum(open ? 46 : 42, t, v)) return; return gmKitOn() ? gmWith('drumKit', gmStandIn(st.drumKit, 'drums'), () => gmHat0(t, v, open)) : gmHat0(t, v, open); };
crash = function (t, v) { if (gmKitOn() && gmDrum(49, t, v)) return; return gmKitOn() ? gmWith('drumKit', gmStandIn(st.drumKit, 'drums'), () => gmCrash0(t, v)) : gmCrash0(t, v); };
tom = function (t, m, v) {
  const n = m >= 53 ? 50 : m >= 49 ? 48 : m >= 46 ? 47 : m >= 43 ? 45 : m >= 41 ? 43 : 41;
  if (gmKitOn() && gmDrum(n, t, v)) return; return gmKitOn() ? gmWith('drumKit', gmStandIn(st.drumKit, 'drums'), () => gmTom0(t, m, v)) : gmTom0(t, m, v);
};
// sampled lead voices you've added stay in the lead rotation after a reload
for (const k in st.leads) if (k.startsWith('gm:') && !(k in LEADS)) LEADS[k] = gmName(k);

// ---------------------------------------------------------------- choosing sampled sounds
// add "Real instruments" choices to a select. cat: drums, bass, pad, arp, mel, acoustic or guitar
function gmAddOptions(sel, cat, cur) {
  const have = new Set([...sel.options].map((o) => o.value));
  const grp = (label, nums, kit) => {
    const g = document.createElement('optgroup'); g.label = label;
    for (const n of nums) { const v = (kit ? 'gmd:' : 'gm:') + n; if (have.has(v)) continue; have.add(v); const o = document.createElement('option'); o.value = v; o.textContent = gmName(v, true); if (cur === v) o.selected = true; g.appendChild(o); }
    if (g.children.length) sel.appendChild(g);
  };
  if (cat === 'drums') grp('Real drum kits (sampled)', GM_PICKS.drums, true);
  else { grp('Real instruments (sampled)', GM_PICKS[cat] || GM_PICKS.mel); grp('All instruments (sampled)', GM_NAMES.map((x, i) => i)); }
  sel.addEventListener('change', () => { if (isGM(sel.value)) gmPrepare(sel.value, true); });
}
// the "Real instrument" row in a layer's sound panel (13-dice.js calls this)
function gmPanel(k, sh, pick) {
  const wrap = document.createElement('div'); wrap.className = 'skrow gmrow';
  const w = document.createElement('label'); w.className = 'sksel'; w.htmlFor = 'gmsel-' + k;
  const sp = document.createElement('span'); const s = document.createElement('select'); s.id = 'gmsel-' + k;
  const lead = k === 'lead' || k === 'rise', key = k === 'guitar' ? 'gtrTone' : lead ? null : SOUND_OPTS[k][0];
  const cat = k === 'drums' ? 'drums' : lead ? 'mel' : k;
  sp.textContent = lead ? 'Add a real instrument voice' : k === 'guitar' ? 'Power chords played on' : 'Real instrument (sampled)';
  const none = document.createElement('option'); none.value = '';
  none.textContent = lead ? 'Choose one to add…' : k === 'guitar' ? 'The synth guitar' : 'None: use a synth sound above';
  s.appendChild(none); gmAddOptions(s, cat, lead ? '' : st[key]);
  s.addEventListener('change', () => {
    const v = s.value;
    if (lead) { if (!v) return; LEADS[v] = gmName(v); st.leads[v] = true; save(); voices[k === 'lead' ? 'lead' : 'rise'].inst = v; openLaySheet(k); return; }
    if (k === 'guitar') { st.gtrTone = v; save(); if (!v) hearLayer(k); else gmPrepare(v, false).then((ok) => { if (ok) hearLayer(k); }); return; }
    if (!v) { st[key] = SOUND_OPTS[k][1][0][0]; save(); openLaySheet(k); return; }
    st[key] = v; save(); for (const x of pick.children) x.setAttribute('aria-pressed', 'false');
    gmPrepare(v, false).then((ok) => { if (ok) hearLayer(k); });
  });
  if (!lead && k !== 'guitar') pick.addEventListener('click', (ev) => { if (ev.target.closest('button')) s.value = ''; });
  w.append(sp, s); wrap.appendChild(w);
  const note = document.createElement('p'); note.className = 'note';
  note.textContent = lead ? 'Adds a recorded instrument to the voices above. Switch it off with its button.' : k === 'guitar' ? 'Chugs, gallops and big power chords on a recorded guitar instead of the synth one.' : 'Recordings of real instruments. The first time you pick one it downloads (a few hundred KB).';
  sh.appendChild(wrap); sh.appendChild(note);
}

setTimeout(gmWarm, 1500);
