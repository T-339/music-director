// 07-own-track.js: Load your own track: tempo and key detection so the band follows it.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- your own track: tempo and key detection, then the band follows
const track = { buf: null, src: null, bpm: 0, offset: 0, key: null };
function analyseTrack(buf) {
  const sr = buf.sampleRate, n = buf.length, ch = buf.numberOfChannels, mono = new Float32Array(n);
  for (let c = 0; c < ch; c++) { const d = buf.getChannelData(c); for (let i = 0; i < n; i++) mono[i] += d[i] / ch; }
  // onset strength from energy rises
  const hop = 512, frames = Math.floor(n / hop), en = new Float32Array(frames);
  for (let f = 0; f < frames; f++) { let s = 0; for (let i = f * hop; i < f * hop + hop; i++) s += mono[i] * mono[i]; en[f] = Math.log(1e-6 + s); }
  const flux = new Float32Array(frames); for (let f = 1; f < frames; f++) flux[f] = Math.max(0, en[f] - en[f - 1]);
  const fps = sr / hop; let best = 0, bestBpm = 120;
  for (let bpm = 70; bpm <= 180; bpm += 0.5) { const lag = fps * 60 / bpm, L = Math.round(lag); let s = 0; for (let f = L; f < frames; f++) s += flux[f] * flux[f - L]; s *= 1 + (bpm > 95 && bpm < 160 ? 0.08 : 0); if (s > best) { best = s; bestBpm = bpm; } }
  const lag = fps * 60 / bestBpm; let bp = 0, bestOff = 0;
  for (let p = 0; p < lag; p++) { let s = 0; for (let k = p; k < frames; k += lag) s += flux[Math.round(k)] || 0; if (s > bp) { bp = s; bestOff = p; } }
  // key: pitch-class energy with Goertzel filters, then match minor and major profiles
  const pcs = new Float64Array(12), win = 4096, stepF = Math.max(win, Math.floor(n / 240));
  const coef = []; for (let m = 36; m < 84; m++) coef.push([m % 12, 2 * Math.cos(2 * Math.PI * mtof(m) / sr)]);
  for (let st0 = 0; st0 + win < n; st0 += stepF) for (const [pc, c] of coef) { let s1 = 0, s2 = 0; for (let i = 0; i < win; i++) { const s0 = mono[st0 + i] + c * s1 - s2; s2 = s1; s1 = s0; } pcs[pc] += Math.sqrt(Math.max(0, s1 * s1 + s2 * s2 - c * s1 * s2)); }
  const MAJ = [6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88], MIN = [6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17];
  const corr = (a, b) => { const ma = a.reduce((x, y) => x + y) / 12, mb = b.reduce((x, y) => x + y) / 12; let num = 0, da = 0, db = 0; for (let i = 0; i < 12; i++) { num += (a[i] - ma) * (b[i] - mb); da += (a[i] - ma) ** 2; db += (b[i] - mb) ** 2; } return num / Math.sqrt(da * db); };
  let bm = -2, km = 0, bj = -2, kj = 0;
  for (let k = 0; k < 12; k++) { const rot = (p) => p.map((_, i) => p[(i - k + 12) % 12]); const cm = corr(Array.from(pcs), rot(MIN)), cj = corr(Array.from(pcs), rot(MAJ)); if (cm > bm) { bm = cm; km = k; } if (cj > bj) { bj = cj; kj = k; } }
  // the band plays minor modes: take the minor key unless major is clearly stronger, then use its relative minor
  let key = km, minor = true;
  if (bj - bm > 0.04) { minor = false; key = kj; }      // a clearly major track: same home note, heroic mixolydian band
  return { bpm: bestBpm, offset: bestOff / fps, key, minor, scores: { minor: [NOTE[km], +bm.toFixed(3)], major: [NOTE[kj], +bj.toFixed(3)] } };
}
function startTrack(at) { stopTrack(); if (!track.buf) return; const s = ac.createBufferSource(); s.buffer = track.buf; s.loop = true; s.connect(G.lay.track); s.start(at - track.offset < ac.currentTime ? ac.currentTime : at - track.offset); track.src = s; }
function stopTrack() { if (track.src) { try { track.src.stop(); } catch (e) {} track.src = null; } }
$('#file').addEventListener('change', async (e) => {
  const f = e.target.files && e.target.files[0]; if (!f) return;
  if (!ac) buildGraph();
  $('#trackInfo').textContent = 'Listening to ' + f.name + '…';
  try {
    const buf = await ac.decodeAudioData(await f.arrayBuffer());
    const a = analyseTrack(buf);
    Object.assign(track, { buf, bpm: a.bpm, offset: a.offset, key: a.key });
    st.bpm = Math.round(a.bpm); st.key = a.key; st.scale = a.minor ? (st.scale === 'mixolydian' || st.scale === 'ionian' ? 'aeolian' : st.scale) : 'mixolydian'; $('#mode').value = st.scale; syncKeyUi(); save();
    $('#trackInfo').textContent = f.name + ': about ' + a.bpm + ' beats a minute, ' + NOTE[a.key] + (a.minor ? ' minor' : ' major (band switched to mixolydian to match)') + '. First beat at ' + a.offset.toFixed(2) + ' s. Adjust the key or tempo if they sound off.';
    $('#trackBox').hidden = false; applyMix(); applyFx();
    if (playing) startMusic(ac.currentTime + 0.15);
  } catch (err) { $('#trackInfo').textContent = 'Could not read that file. Try a WAV or MP3.'; }
});

