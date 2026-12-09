// 08-roll.js: The scrolling piano roll on the Band tab.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- piano roll
const LANES = { lead: ['Lead', '#ff4fa3'], rise: ['Rising', '#c58cff'], guitar: ['Guitar', '#ff8a1f'], arp: ['Arp', '#35e6ff'], acoustic: ['Acoustic', '#e9d29a'], pad: ['Pad', '#6f86c9'], bass: ['Bass', '#7dd9a8'], drums: ['Drums', '#b7bfd9'] };
const DRUM_Y = { kick: 30, snare: 50, hat: 76, crash: 84, tom: 0 };
const notes = [];
function roll(t, m, d, lane, v) { notes.push({ t, m, d, lane, v }); if (notes.length > 1500) notes.splice(0, 300); }
const cv = $('#roll'), g2 = cv.getContext('2d');
function fit() { const r = cv.getBoundingClientRect(), dpr = Math.min(window.devicePixelRatio || 1, 2); cv.width = Math.round(r.width * dpr); cv.height = Math.round(r.height * dpr); }
cv.addEventListener('click', (e) => { const r = cv.getBoundingClientRect(); if (e.clientX - r.left > 100 || e.target.closest('.rtick')) return; const lanes = Object.keys(LANES), k = lanes[Math.floor((e.clientY - r.top) / (r.height / lanes.length))]; soloLayer = soloLayer === k ? null : k; applyMix(); flash(soloLayer ? 'Listening to ' + LAYER_NAMES[k] + ' alone' : 'Whole band back'); });
fit(); if (window.ResizeObserver) new ResizeObserver(fit).observe(cv);
// a tick box beside each layer: ticked = it plays, unticked = it's stopped (the notes still scroll, dimmed, so you can see what you're missing)
const ticks = $('#rollTicks');
for (const k in LANES) {
  const b = document.createElement('button'); b.type = 'button'; b.className = 'rtick'; b.dataset.lane = k; b.setAttribute('role', 'checkbox'); b.setAttribute('aria-checked', 'true'); b.setAttribute('aria-label', 'Play ' + LANES[k][0]); b.title = 'Tick to play ' + LANES[k][0] + ', untick to stop it'; b.style.setProperty('--c', LANES[k][1]);
  b.addEventListener('click', () => { LAYER_OFF[k] = !LAYER_OFF[k]; syncTicks(); if (G) applyMix(); flash(LAYER_OFF[k] ? LANES[k][0] + ' stopped' : LANES[k][0] + ' back in'); });
  ticks.appendChild(b);
}
function syncTicks() { for (const b of ticks.children) { const on = !LAYER_OFF[b.dataset.lane]; b.setAttribute('aria-checked', String(on)); b.textContent = on ? '✓' : ''; } }
syncTicks();
function drawRoll() {
  const W = cv.width, H = cv.height, dpr = W / cv.getBoundingClientRect().width || 1;
  g2.setTransform(1, 0, 0, 1, 0, 0); g2.fillStyle = '#0a0d1b'; g2.fillRect(0, 0, W, H);
  const lanes = Object.keys(LANES), lh = H / lanes.length, labelW = 100 * dpr, now = ac ? ac.currentTime : 0, span = 8, x0 = labelW, pxs = (W - x0) / span, playX = x0 + (W - x0) * 0.75;
  const short = (v) => v ? { synth: 'saw synth', guitar: 'guitar', square: 'square', brass: 'brass', pluck: 'pluck', bell: 'bell' }[v.inst] : '';
  lanes.forEach((k, i) => { g2.fillStyle = soloLayer === k ? '#1a2650' : i % 2 ? '#0d1124' : '#0b0f20'; g2.fillRect(0, i * lh, W, lh); g2.globalAlpha = LAYER_OFF[k] || !st.mix[k] ? 0.35 : 1; g2.fillStyle = LANES[k][1]; g2.font = 600 * 1 + ' ' + 12 * dpr + "px 'Chakra Petch', sans-serif"; g2.textBaseline = 'middle';
    const sub = k === 'lead' ? short(voices.lead) : k === 'rise' ? short(voices.rise) : '';
    g2.fillText(LANES[k][0], 10 * dpr, i * lh + lh / 2 - (sub || !st.mix[k] ? 7 * dpr : 0)); if (!st.mix[k] && !sub) { g2.fillStyle = '#ff8a8a'; g2.font = 11 * dpr + "px 'IBM Plex Mono', monospace"; g2.fillText('fader 0', 10 * dpr, i * lh + lh / 2 + 7 * dpr); }
    if (sub) { g2.fillStyle = '#9aa3c2'; g2.font = 11 * dpr + "px 'IBM Plex Mono', monospace"; g2.fillText(sub, 10 * dpr, i * lh + lh / 2 + 7 * dpr); } g2.globalAlpha = 1; });
  // beat lines
  if (ac && playing) { const beat = 60 / st.bpm; let b0 = Math.ceil((now - span * 0.75) / beat) * beat; for (let tt = b0; tt < now + span * 0.25; tt += beat) { const x = playX + (tt - now) * pxs; g2.fillStyle = 'rgba(255,255,255,.05)'; g2.fillRect(x, 0, 1, H); } }
  for (const n of notes) {
    const x = playX + (n.t - now) * pxs, w = Math.max(2 * dpr, n.d * pxs); if (x + w < x0 || x > W) continue;
    const li = lanes.indexOf(n.lane); if (li < 0) continue; const rng = n.lane === 'bass' ? [28, 52] : n.lane === 'pad' ? [44, 72] : n.lane === 'drums' ? [26, 88] : [40, 88];
    const y = li * lh + lh - 4 * dpr - (clamp((n.m - rng[0]) / (rng[1] - rng[0]), 0, 1)) * (lh - 10 * dpr);
    const c = LANES[n.lane][1]; g2.globalAlpha = clamp(0.25 + n.v * 0.75, 0, 1) * (n.t > now ? 0.45 : 1) * (LAYER_OFF[n.lane] || !st.mix[n.lane] ? 0.18 : 1); g2.fillStyle = c; g2.fillRect(Math.max(x, x0), y - 2.5 * dpr, w, 5 * dpr);
  }
  g2.globalAlpha = 1; g2.fillStyle = 'rgba(53,230,255,.8)'; g2.fillRect(playX, 0, 1.5 * dpr, H);
  // rising melody level meter beside its lane
  if (voices.rise) { const li = lanes.indexOf('rise'), bw = 70 * dpr, y = li * lh + lh - 5 * dpr; g2.fillStyle = '#1c2342'; g2.fillRect(10 * dpr, y, bw, 3 * dpr); g2.fillStyle = '#c58cff'; g2.fillRect(10 * dpr, y, bw * voices.rise.level, 3 * dpr); }
  // messages now show as a toast above the tab bar
  if (!playing) { g2.fillStyle = 'rgba(230,233,245,.75)'; g2.font = 600 + ' ' + 16 * dpr + "px 'Chakra Petch', sans-serif"; g2.textAlign = 'center'; g2.fillText('Press Start the band. Best with headphones or decent speakers.', W / 2 + x0 / 2, H / 2); g2.textAlign = 'left'; }
}
let lastF = 0;
function frame(now) { requestAnimationFrame(frame); if (st.lite && now - lastF < 30) return; const dt = Math.min(0.1, (now - lastF) / 1000 || 0); lastF = now; updateState(dt); syncBandBtn(); syncTop(); drawRoll(); if (padsDirty) renderPads(); if (ED.clip && live.clip === ED.clip && playing) { drawEditor(); stepsTick(); } if (songDirty) drawSong(); if (curTab === 'pads') { const dirty = skDirty; if (dirty || SK.active || SK.trail.length || SK.rec || KB.held.size) drawSketch(); if (playing || dirty || SK.rec) drawSkTime(); } $('#rChord').textContent = playing ? state.chordName : '–'; $('#rSec').textContent = playing ? state.section : '–'; $('#rBpm').textContent = st.bpm; $('#rKey').textContent = NOTE[st.key] + ' ' + MODE_NAMES[st.scale]; }
// (the animation loop is started in 19-start.js, once every file has loaded)

