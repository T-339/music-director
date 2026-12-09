// 18-controls.js: Band tab sliders and switches.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- controls
function slider(id, get, set, fmt, after) { const el = $('#' + id), out = $('#' + id + 'V'); el.value = get(); if (out) out.textContent = fmt(get()); el.addEventListener('input', () => { set(+el.value); if (out) out.textContent = fmt(get()); if (after) after(); save(); }); return el; }
function syncGameUi() { $('#meter').value = st.meter; $('#meterV').textContent = Math.round(st.meter) + '%'; $('#danger').value = st.danger; $('#dangerV').textContent = Math.round(st.danger * 100) + '%'; $('#nerf').checked = st.nerf; }
function syncKeyUi() { $('#key').value = st.key; $('#bpm').value = st.bpm; $('#bpmV').textContent = st.bpm + ' bpm'; applyFx(); }
slider('meter', () => st.meter, (v) => st.meter = v, (v) => Math.round(v) + '%');
slider('danger', () => st.danger, (v) => st.danger = v, (v) => Math.round(v * 100) + '%');
slider('inten', () => st.inten, (v) => st.inten = v, (v) => Math.round(v * 100) + '%');
slider('evo', () => st.evo, (v) => st.evo = v, (v) => v + ' bars');
slider('acFreq', () => st.acFreq, (v) => st.acFreq = v, (v) => v === 0 ? 'never' : v < 0.3 ? 'rare' : v < 0.6 ? 'sometimes' : 'often');
slider('progEvo', () => st.progEvo, (v) => st.progEvo = v, (v) => v === 0 ? 'fixed' : Math.round(v * 100) + '%');
slider('bpm', () => st.bpm, (v) => st.bpm = v, (v) => v + ' bpm', applyFx);
slider('trackVol', () => st.trackVol, (v) => st.trackVol = v, (v) => Math.round(v * 100) + '%', applyMix);
$('#nerf').checked = st.nerf; $('#nerf').addEventListener('change', (e) => { st.nerf = e.target.checked; });
$('#lite').checked = st.lite; $('#lite').addEventListener('change', (e) => { st.lite = e.target.checked; save(); if (ac && typeof audioRescue === 'function') audioRescue('lighter sound changed'); flash(st.lite ? 'Lighter sound on: easier on your phone' : 'Full sound on: richer, but heavier on a phone'); });
$('#steady').checked = !!st.steady; $('#steady').addEventListener('change', (e) => {
  st.steady = e.target.checked; save();
  // the buffer size is fixed when the sound starts, so restart the sound (whatever was playing carries on)
  if (ac && typeof audioRescue === 'function') audioRescue('buffer size changed');
  flash(st.steady ? 'Steady sound on: bigger buffer, fewer crackles' : 'Steady sound off: quickest response, more chance of crackles');
});
$('#autoplay').checked = st.autoplay; $('#autoplay').addEventListener('change', (e) => { st.autoplay = e.target.checked; save(); });
$('#gate').checked = st.gate; $('#gate').addEventListener('change', (e) => { st.gate = e.target.checked; save(); });
$('#trackOn').checked = st.trackOn; $('#trackOn').addEventListener('change', (e) => { st.trackOn = e.target.checked; save(); applyMix(); if (playing) { if (st.trackOn) startTrack(nextStepTime()); else stopTrack(); } });
renderSounds(); renderBrain();
const keySel = $('#key'); NOTE.forEach((n, i) => { const o = document.createElement('option'); o.value = i; o.textContent = n; keySel.appendChild(o); }); keySel.value = st.key; keySel.addEventListener('change', () => { st.key = +keySel.value; save(); });
$('#mode').value = st.scale; $('#mode').addEventListener('change', (e) => { st.scale = e.target.value; save(); });
// lead voices are chosen in the Sounds panel
const MIXN = { drums: 'Drums', bass: 'Bass', pad: 'Pad', arp: 'Arpeggio', guitar: 'Rhythm guitar', lead: 'Lead melody', rise: 'Rising melody', acoustic: 'Acoustic' };
const mixer = $('#mixer'); for (const k in MIXN) { const d = document.createElement('div'); d.className = 'row'; d.innerHTML = '<div class="rh"><label for="mx_' + k + '"></label><output id="mx_' + k + 'V"></output></div><input type="range" id="mx_' + k + '" min="0" max="1" step="0.05">'; d.querySelector('label').textContent = MIXN[k]; mixer.appendChild(d); slider('mx_' + k, () => st.mix[k], (v) => st.mix[k] = v, (v) => v === 0 ? 'muted' : Math.round(v * 100) + '%', applyMix); }
const FXN = { reverb: 'Reverb', delay: 'Echo (dotted eighth)', feedback: 'Echo repeats', drive: 'Guitar drive', sidechain: 'Pumping (sidechain)', width: 'Stereo width', warmth: 'Warmth (darker tops)' };
const fx = $('#fx'); for (const k in FXN) { const d = document.createElement('div'); d.className = 'row'; d.innerHTML = '<div class="rh"><label for="fx_' + k + '"></label><output id="fx_' + k + 'V"></output></div><input type="range" id="fx_' + k + '" min="0" max="1" step="0.05">'; d.querySelector('label').textContent = FXN[k]; fx.appendChild(d); slider('fx_' + k, () => st.fx[k], (v) => st.fx[k] = v, (v) => Math.round(v * 100) + '%', applyFx); }
function buildModes() {
  const m = $('#modes'); m.textContent = '';
  for (const [k, label] of [['reactive', 'The game (reactive)'], ['director', 'You (director)']]) { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn'; b.textContent = label; b.setAttribute('aria-pressed', String(st.mode === k)); b.addEventListener('click', () => { st.mode = k; save(); buildModes(); }); m.appendChild(b); }
  $('#gameBox').hidden = st.mode !== 'reactive'; $('#dirBox').hidden = st.mode !== 'director';
  $('#modeNote').textContent = st.mode === 'reactive' ? 'The music follows these stand-ins for the game: charge builds it, danger drives the drums, overcharge adds tension, the beam is a release, and an offline shield sounds muffled and half-time.' : 'You set the intensity and sections by hand, like conducting it. Beam, meltdown and acoustic buttons still work.';
}
buildModes();
const secs = $('#sections'); for (const [lab, v] of [['Calm', 0.2], ['Build', 0.45], ['Battle', 0.72], ['Full assault', 0.95]]) { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn'; b.textContent = lab; b.addEventListener('click', () => { st.inten = v; $('#inten').value = v; $('#intenV').textContent = Math.round(v * 100) + '%'; save(); }); secs.appendChild(b); }
