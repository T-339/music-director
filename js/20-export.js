// 20-export.js: Save your work. Audio files (the song, a section, or whatever you hear) and backup files (everything, to move between devices or keep safe).
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.
// This file loads after 19-start.js and wires up its own buttons, so the rest of the app doesn't depend on it.

// ---------- audio recording: taps the final output (G.lim) and writes a 16-bit stereo WAV ----------
const AREC = { on: false, what: '', node: null, sink: null, chunks: [], frames: 0, rate: 48000, t0: 0, timer: null, last: null, endPoll: null, tailUntil: 0, maxSec: 15 * 60 };
const AREC_WORKLET = `class MDRec extends AudioWorkletProcessor {
  constructor() { super(); this.buf = new Int16Array(8192); this.n = 0; this.on = true; this.port.onmessage = (e) => { if (e.data === 'stop') { this.flush(); this.on = false; this.port.postMessage('done'); } }; }
  flush() { if (this.n) { this.port.postMessage(this.buf.slice(0, this.n)); this.n = 0; } }
  process(inputs) {
    if (!this.on) return false;
    const inp = inputs[0], L = inp[0], R = inp[1] || inp[0];
    if (L) for (let i = 0; i < L.length; i++) {
      const l = Math.max(-1, Math.min(1, L[i])), r = Math.max(-1, Math.min(1, R[i]));
      this.buf[this.n++] = l < 0 ? l * 32768 : l * 32767; this.buf[this.n++] = r < 0 ? r * 32768 : r * 32767;
      if (this.n >= this.buf.length) this.flush();
    }
    return true;
  }
}
registerProcessor('md-rec', MDRec);`;
let arecWorkletReady = null;
function ensureAudio() { if (!ac) buildGraph(); if (ac.state === 'suspended') ac.resume(); }
async function makeRecNode() {
  ensureAudio();
  if (ac.audioWorklet) {
    try {
      if (!arecWorkletReady) arecWorkletReady = ac.audioWorklet.addModule(URL.createObjectURL(new Blob([AREC_WORKLET], { type: 'application/javascript' })));
      await arecWorkletReady;
      const n = new AudioWorkletNode(ac, 'md-rec', { numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2], channelCount: 2, channelCountMode: 'explicit' });
      n.port.onmessage = (e) => { if (e.data === 'done') return; AREC.chunks.push(e.data); AREC.frames += e.data.length / 2; };
      return n;
    } catch (e) { arecWorkletReady = null; }
  }
  // fallback for older browsers
  const n = ac.createScriptProcessor(4096, 2, 2);
  n.onaudioprocess = (ev) => {
    if (!AREC.on) return;
    const L = ev.inputBuffer.getChannelData(0), R = ev.inputBuffer.numberOfChannels > 1 ? ev.inputBuffer.getChannelData(1) : L, out = new Int16Array(L.length * 2);
    for (let i = 0; i < L.length; i++) { const l = Math.max(-1, Math.min(1, L[i])), r = Math.max(-1, Math.min(1, R[i])); out[i * 2] = l < 0 ? l * 32768 : l * 32767; out[i * 2 + 1] = r < 0 ? r * 32768 : r * 32767; }
    AREC.chunks.push(out); AREC.frames += L.length;
  };
  return n;
}
async function startAudioRec(what) {
  if (AREC.on) return;
  ensureAudio();
  const node = await makeRecNode();
  const sink = ac.createGain(); sink.gain.value = 0; node.connect(sink); sink.connect(ac.destination);
  G.lim.connect(node);
  Object.assign(AREC, { on: true, what, node, sink, chunks: [], frames: 0, rate: ac.sampleRate, t0: performance.now(), tailUntil: 0, mr: null, mrDest: null, mrParts: [], mrType: '' });
  // a small compressed copy at the same time (Opus in WebM, or AAC on Apple devices): good for Telegram, and allowed inside claude.ai
  try {
    const type = ['audio/webm;codecs=opus', 'audio/mp4', 'audio/webm'].find((t) => window.MediaRecorder && MediaRecorder.isTypeSupported(t));
    if (type) {
      const dest = ac.createMediaStreamDestination(); G.lim.connect(dest);
      const mr = new MediaRecorder(dest.stream, { mimeType: type, audioBitsPerSecond: 160000 });
      mr.ondataavailable = (e) => { if (e.data && e.data.size) AREC.mrParts.push(e.data); };
      mr.start(1000); Object.assign(AREC, { mr, mrDest: dest, mrType: type });
    }
  } catch (e) { AREC.mr = null; }
  clearInterval(AREC.timer); AREC.timer = setInterval(() => { exportDirty = true; if (AREC.frames / AREC.rate > AREC.maxSec) { flash('Recording reached 15 minutes, so it was stopped and saved'); stopAudioRec(); } }, 250);
  exportDirty = true;
}
function stopAudioRec(early) {
  if (!AREC.on) return;
  AREC.on = false; clearInterval(AREC.timer); clearInterval(AREC.endPoll); AREC.endPoll = null;
  const node = AREC.node, mr = AREC.mr; let waiting = mr && mr.state !== 'inactive' ? 2 : 1;
  const done = () => { if (--waiting === 0) finish(); };
  if (waiting === 2) { mr.onstop = done; try { mr.stop(); } catch (e) { done(); } }
  const finish = () => {
    try { G.lim.disconnect(node); } catch (e) {}
    try { node.disconnect(); AREC.sink.disconnect(); } catch (e) {}
    if (AREC.mrDest) { try { G.lim.disconnect(AREC.mrDest); } catch (e) {} AREC.mrDest = null; }
    const wav = makeWav(AREC.chunks, AREC.rate);
    AREC.chunks = [];
    if (!wav) { flash('Nothing was heard, so there was nothing to save'); exportDirty = true; return; }
    const label = AREC.what === 'song' ? 'song' : AREC.what === 'section' ? 'section-' + (AREC.sec || '') : 'jam';
    const name = 'music-director-' + label + '-' + stamp() + '.wav';
    if (AREC.last && AREC.last.url) URL.revokeObjectURL(AREC.last.url);
    AREC.last = { blob: wav.blob, url: URL.createObjectURL(wav.blob), name, secs: wav.secs, small: null };
    if (AREC.mrParts.length) { const ext = AREC.mrType.includes('mp4') ? 'm4a' : 'webm'; AREC.last.small = { blob: new Blob(AREC.mrParts, { type: AREC.mrType.split(';')[0] }), name: name.replace(/\.wav$/, '.' + ext) }; }
    AREC.mrParts = [];
    flash((early ? 'Stopped early. ' : '') + 'Audio ready: ' + fmtTime(wav.secs) + ', ' + fmtSize(wav.blob.size) + '. Use Download or Share in Save your work.');
    exportDirty = true;
  };
  if (node.port) { node.port.onmessage = (e) => { if (e.data === 'done') done(); else { AREC.chunks.push(e.data); AREC.frames += e.data.length / 2; } }; node.port.postMessage('stop'); }
  else done();
}
// interleaved Int16 chunks -> WAV blob, with leading silence trimmed (keeps 20ms) and capped trailing silence
function makeWav(chunks, rate) {
  let total = 0; for (const c of chunks) total += c.length;
  if (!total) return null;
  const all = new Int16Array(total); let o = 0; for (const c of chunks) { all.set(c, o); o += c.length; }
  const thr = 3; let a = 0, b = all.length;
  while (a < b && Math.abs(all[a]) <= thr) a++;
  while (b > a && Math.abs(all[b - 1]) <= thr) b--;
  if (a >= b) return null;
  a = Math.max(0, a - Math.round(rate * 0.02) * 2); a -= a % 2;
  b = Math.min(all.length, b + Math.round(rate * 0.3) * 2); b -= b % 2;
  const pcm = all.subarray(a, b), bytes = pcm.length * 2, buf = new ArrayBuffer(44 + bytes), v = new DataView(buf);
  const str = (off, s) => { for (let i = 0; i < s.length; i++) v.setUint8(off + i, s.charCodeAt(i)); };
  str(0, 'RIFF'); v.setUint32(4, 36 + bytes, true); str(8, 'WAVE'); str(12, 'fmt '); v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, 2, true);
  v.setUint32(24, rate, true); v.setUint32(28, rate * 4, true); v.setUint16(32, 4, true); v.setUint16(34, 16, true); str(36, 'data'); v.setUint32(40, bytes, true);
  new Int16Array(buf, 44).set(pcm);
  return { blob: new Blob([buf], { type: 'audio/wav' }), secs: pcm.length / 2 / rate };
}
// play the song (or the current section) once from the top and record it, stopping after the last bar plus a reverb tail
async function exportPlay(what) {
  if (AREC.on) return;
  const list = what === 'song' ? songList(0) : curSec().bars.map((_, b) => ({ sec: SONG.cur, bar: b }));
  if (!list.length) { flash(what === 'song' ? 'The song is empty: add sections that have bars in them' : 'This section is empty: record some pads into it first'); return; }
  ensureAudio();
  AREC.sec = SONG.cur;
  await startAudioRec(what);
  playList(list, false, what);
  if (!SP.on) { stopAudioRec(); return; }
  flash('Recording the ' + (what === 'song' ? 'song' : 'section ' + SONG.cur) + ' as audio. It plays through once; keep this page open.');
  AREC.endPoll = setInterval(() => {
    if (!AREC.on) return;
    if (SP.on) return;
    if (!AREC.tailUntil) AREC.tailUntil = performance.now() + 2500;   // let the echo and reverb ring out
    else if (performance.now() > AREC.tailUntil) stopAudioRec(false);
  }, 100);
}
function stamp() { const d = new Date(), p = (n) => String(n).padStart(2, '0'); return d.getFullYear() + '-' + p(d.getMonth() + 1) + '-' + p(d.getDate()) + '-' + p(d.getHours()) + p(d.getMinutes()); }
function fmtTime(s) { s = Math.round(s); return Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0'); }
function fmtSize(n) { return n > 1048576 ? (n / 1048576).toFixed(1) + ' MB' : Math.max(1, Math.round(n / 1024)) + ' KB'; }

// ---------- getting a file out: download, or the phone's share sheet ----------
// Inside claude.ai the page can't download directly: it asks Claude's save prompt, which allows some file types only (json, webm, m4a: yes; wav: no).
const IN_CLAUDE = !!(window.claude && typeof window.claude.use === 'function');
let HOSTDL = null;
if (IN_CLAUDE) Promise.resolve(window.claude.use('downloads')).then((d) => { HOSTDL = d; exportDirty = true; }).catch(() => {});
const GH_PAGE = 'https://t-339.github.io/music-director/';
function canSave(name) { return !IN_CLAUDE || (!!HOSTDL && /\.(json|webm|m4a)$/i.test(name)); }
async function saveFile(blob, name) {
  if (!IN_CLAUDE) { downloadBlob(blob, name); return; }
  if (!HOSTDL) { flash('Saving files isn\'t available here. Use the web version: ' + GH_PAGE); return; }
  try { await HOSTDL.save({ filename: name, data: blob }); flash('Saved ' + name); }
  catch (e) {
    const c = e && e.code;
    if (c === 'declined') return;
    if (c === 'rate_limited') { flash('Another save is still waiting. Try again in a moment.'); return; }
    if (c === 'host_unavailable') { flash('The Claude app can\'t save files. Open this in a browser, or use the web version: ' + GH_PAGE); return; }
    flash('Couldn\'t save here. Use the web version: ' + GH_PAGE);
  }
}
function downloadBlob(blob, name) {
  const a = document.createElement('a'); a.href = URL.createObjectURL(blob); a.download = name; document.body.appendChild(a); a.click();
  setTimeout(() => { URL.revokeObjectURL(a.href); a.remove(); }, 4000);
}
function canShareFile(blob, name) { if (IN_CLAUDE) return false; try { return !!(navigator.canShare && navigator.canShare({ files: [new File([blob], name, { type: blob.type })] })); } catch (e) { return false; } }
async function shareBlob(blob, name) {
  try { await navigator.share({ files: [new File([blob], name, { type: blob.type })], title: name }); }
  catch (e) { if (e && e.name !== 'AbortError') { flash('Sharing didn\'t work here, so it was downloaded instead'); downloadBlob(blob, name); } }
}

// ---------- backup files: every saved setting, catch, pad and section ----------
const BACKUP_SKIP = ['music-director-tab'];
const UNDO_KEY = 'md-undo-restore';
function backupKeys() { const out = []; for (let i = 0; i < localStorage.length; i++) { const k = localStorage.key(i); if (k && k.startsWith('music-director') && !BACKUP_SKIP.includes(k)) out.push(k); } return out.sort(); }
function makeBackup() {
  const data = {}; for (const k of backupKeys()) data[k] = localStorage.getItem(k);
  return { app: 'music-director', format: 1, saved: new Date().toISOString(), data };
}
function backupSummary(b) {
  const get = (k) => { try { return JSON.parse(b.data[k] || 'null'); } catch (e) { return null; } };
  const clips = get('music-director-clips'), pads = get('music-director-pads'), song = get('music-director-song2');
  const nc = Array.isArray(clips) ? clips.length : 0, np = Array.isArray(pads) ? pads.filter((p) => p && p.clipId).length : 0;
  const secs = song && song.sections ? Object.keys(song.sections).filter((k) => song.sections[k].bars && song.sections[k].bars.length) : [];
  return nc + ' catch' + (nc === 1 ? '' : 'es') + ', ' + np + ' pad' + (np === 1 ? '' : 's') + ', ' + (secs.length ? 'sections ' + secs.join(' ') : 'no sections') + (song && song.order && song.order.length ? ', song ' + song.order.join('') : '');
}
function saveBackupFile(share) {
  flushSaves();
  const b = makeBackup(), blob = new Blob([JSON.stringify(b)], { type: 'application/json' }), name = 'music-director-backup-' + stamp() + '.json';
  if (share && canShareFile(blob, name)) shareBlob(blob, name); else saveFile(blob, name);
  try { localStorage.setItem('md-last-backup', b.saved); } catch (e) {}
  flash('Backup saved: ' + backupSummary(b)); exportDirty = true;
}
function flushSaves() { try { save(); } catch (e) {} try { saveSong(); } catch (e) {} }
let pendingBackup = null;
function readBackupFile(file) {
  const r = new FileReader();
  r.onload = () => {
    let b = null; try { b = JSON.parse(r.result); } catch (e) {}
    if (!b || b.app !== 'music-director' || !b.data || typeof b.data !== 'object') { flash('That file isn\'t a Music Director backup'); return; }
    if ((b.format || 1) > 1) { flash('That backup was made by a newer version. Update the page first.'); return; }
    pendingBackup = b; exportDirty = true;
  };
  r.onerror = () => flash('Couldn\'t read that file');
  r.readAsText(file);
}
function applyBackup(b) {
  if (playing) stopMusic();
  const before = makeBackup();
  try {
    localStorage.setItem(UNDO_KEY, JSON.stringify(before));
    for (const k of backupKeys()) localStorage.removeItem(k);
    for (const k in b.data) if (k.startsWith('music-director') && typeof b.data[k] === 'string') localStorage.setItem(k, b.data[k]);
  } catch (e) {
    // put things back if storage filled up half way
    for (const k of backupKeys()) localStorage.removeItem(k);
    for (const k in before.data) try { localStorage.setItem(k, before.data[k]); } catch (e2) {}
    flash('Not enough space in this browser to load that backup. Nothing was changed.'); return;
  }
  location.reload();
}
function undoRestore() {
  let b = null; try { b = JSON.parse(localStorage.getItem(UNDO_KEY)); } catch (e) {}
  if (!b) return;
  if (playing) stopMusic();
  for (const k of backupKeys()) localStorage.removeItem(k);
  for (const k in b.data) localStorage.setItem(k, b.data[k]);
  localStorage.removeItem(UNDO_KEY);
  location.reload();
}

// ---------- the Save your work card (Song tab) and the Band tab record button ----------
let exportDirty = true, exportSure = '';
function renderExport() {
  if (!exportDirty) return; exportDirty = false;
  const box = $('#exportCard'); if (!box) return;
  const audio = $('#expAudio'), res = $('#expResult'), bk = $('#expBackup'), bkMsg = $('#expBackupMsg');
  audio.textContent = ''; res.textContent = ''; bk.textContent = ''; bkMsg.textContent = '';
  const mk = (into, label, fn, opts) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (opts && opts.cls ? ' ' + opts.cls : ''); b.textContent = label; if (opts && opts.disabled) b.disabled = true; b.addEventListener('click', fn); into.appendChild(b); return b; };
  const songBars = songList(0).length, secBars = curSec().bars.length;
  if (AREC.on) {
    const t = fmtTime(AREC.frames / AREC.rate);
    mk(audio, '■ Stop and save (' + t + ')', () => stopAudioRec(true), { cls: 'danger' });
    const n = document.createElement('span'); n.className = 'note rec'; n.textContent = '● Recording ' + (AREC.what === 'song' ? 'the song' : AREC.what === 'section' ? 'section ' + AREC.sec : 'what you hear') + '… ' + t; audio.appendChild(n);
  } else {
    mk(audio, '⬇ Save the song as audio', () => exportPlay('song'), { cls: 'primary', disabled: !songBars });
    mk(audio, 'Save section ' + SONG.cur + ' as audio', () => exportPlay('section'), { disabled: !secBars });
    mk(audio, '● Record what I hear', () => startAudioRec('jam').then(() => flash('Recording everything you hear. Press ■ Stop and save when you\'re done.')));
  }
  if (AREC.last) {
    const L = AREC.last;
    const n = document.createElement('div'); n.className = 'note'; n.textContent = 'Ready: ' + L.name + ' (' + fmtTime(L.secs) + ', ' + fmtSize(L.blob.size) + ')'; res.appendChild(n);
    const row = document.createElement('div'); row.className = 'cbtns'; res.appendChild(row);
    if (canSave(L.name)) mk(row, '⬇ Download WAV (best quality)', () => saveFile(L.blob, L.name), { cls: 'hot' });
    if (L.small && canSave(L.small.name)) mk(row, '⬇ Small file (' + L.small.name.split('.').pop() + ', ' + fmtSize(L.small.blob.size) + ')', () => saveFile(L.small.blob, L.small.name));
    if (canShareFile(L.small ? L.small.blob : L.blob, L.small ? L.small.name : L.name)) mk(row, 'Share…', () => shareBlob(L.small ? L.small.blob : L.blob, L.small ? L.small.name : L.name));
    if (IN_CLAUDE && !canSave(L.name)) { const w = document.createElement('div'); w.className = 'note'; w.textContent = 'Inside Claude only the small file can be saved. For the full-quality WAV, use the web version (' + GH_PAGE + '): save a backup here and load it there.'; res.appendChild(w); }
    const au = document.createElement('audio'); au.controls = true; au.src = L.url; au.preload = 'none'; au.className = 'listenback'; res.appendChild(au);
  }
  // backups
  const b0 = makeBackup();
  mk(bk, '⬇ Save a backup file', () => saveBackupFile(false), { cls: 'primary', disabled: IN_CLAUDE && !HOSTDL });
  if (canShareFile(new Blob(['{}'], { type: 'application/json' }), 'x.json')) mk(bk, 'Share a backup…', () => saveBackupFile(true));
  const inp = document.createElement('input'); inp.type = 'file'; inp.accept = '.json,application/json'; inp.hidden = true; inp.addEventListener('change', () => { if (inp.files[0]) readBackupFile(inp.files[0]); inp.value = ''; }); bk.appendChild(inp);
  mk(bk, 'Load a backup file…', () => inp.click());
  const last = localStorage.getItem('md-last-backup');
  const now = document.createElement('div'); now.className = 'note'; now.textContent = 'In this browser now: ' + backupSummary(b0) + '. ' + (last ? 'Last backup: ' + new Date(last).toLocaleString() + '.' : 'No backup saved yet.'); bkMsg.appendChild(now);
  if (pendingBackup) {
    const p = document.createElement('div'); p.className = 'pending'; bkMsg.appendChild(p);
    const t = document.createElement('div'); t.className = 'note'; t.textContent = 'Backup from ' + new Date(pendingBackup.saved).toLocaleString() + ': ' + backupSummary(pendingBackup) + '. Loading it replaces everything in this browser (you can undo).'; p.appendChild(t);
    const row = document.createElement('div'); row.className = 'cbtns'; p.appendChild(row);
    const go = mk(row, exportSure === 'load' ? 'Sure? Tap again to replace everything' : 'Replace everything with this backup', () => { if (exportSure === 'load') { exportSure = ''; applyBackup(pendingBackup); } else { exportSure = 'load'; exportDirty = true; setTimeout(() => { if (exportSure === 'load') { exportSure = ''; exportDirty = true; } }, 4000); } }, { cls: 'danger' });
    mk(row, 'Cancel', () => { pendingBackup = null; exportSure = ''; exportDirty = true; });
  }
  let undo = null; try { undo = JSON.parse(localStorage.getItem(UNDO_KEY) || 'null'); } catch (e) {}
  if (undo && !pendingBackup) {
    const row = document.createElement('div'); row.className = 'cbtns'; bkMsg.appendChild(row);
    mk(row, '↶ Undo loading the backup', () => { if (exportSure === 'undo') { exportSure = ''; undoRestore(); } else { exportSure = 'undo'; exportDirty = true; setTimeout(() => { if (exportSure === 'undo') { exportSure = ''; exportDirty = true; } }, 4000); } }, { cls: exportSure === 'undo' ? 'danger' : '' });
    if (exportSure === 'undo') { const s = document.createElement('span'); s.className = 'note'; s.textContent = 'Tap again: puts back what you had before (' + backupSummary(undo) + ')'; row.appendChild(s); }
    mk(row, 'Keep it (forget the undo)', () => { localStorage.removeItem(UNDO_KEY); exportDirty = true; });
  }
  // Band tab button mirrors the jam recording
  const bb = $('#recHear');
  if (bb) { bb.textContent = AREC.on ? '■ Stop and save (' + fmtTime(AREC.frames / AREC.rate) + ')' : '● Record what I hear'; bb.classList.toggle('danger', AREC.on); bb.setAttribute('aria-pressed', AREC.on ? 'true' : 'false'); }
}
$('#recHear').addEventListener('click', () => {
  if (AREC.on) stopAudioRec(true);
  else startAudioRec('jam').then(() => flash('Recording everything you hear. Press ■ Stop and save when you\'re done. The file appears on the Song tab under Save your work.'));
});
// keep the card in step with the rest of the app (sections, song changes, recording clock)
setInterval(() => {
  const sig = songList(0).length + '|' + curSec().bars.length + '|' + SONG.cur + '|' + SP.on;
  if (sig !== renderExport.sig) { renderExport.sig = sig; exportDirty = true; }
  renderExport();
}, 300);
if (localStorage.getItem(UNDO_KEY)) setTimeout(() => flash('Backup loaded. If it wasn\'t what you wanted, Undo is on the Song tab under Save your work.'), 600);
renderExport();
