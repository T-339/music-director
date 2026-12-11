// web_song.js: play a Music Director backup with the whole web app, offline, and save it as a WAV.
// This is the reference md-core's song player is checked against: the real app (index.html and every
// js/ file) runs in headless Chromium with its audio going into an OfflineAudioContext, and the app's
// own scheduler is stepped along as the render goes, exactly as it would run in a browser.
//
//   node tools/web_song.js render backup.json out.wav [--what song|section:A] [--human X] [--seconds N] [--seed N]
//   node tools/web_song.js render backup.json out.wav --pads 0,3 --bars 8     pads started together
//   node tools/web_song.js render backup.json out.wav --what band --energy 0.7 --bars 32   the band in steady mode
//                                          (its notes per layer go in out.wav.json)
//   ... --eval 'G0.comp.ratio.value = 1'   for experiments: runs in the page once the sound is set up; anything it
//                                          puts in window.__dbg is printed after the render
//   node tools/web_song.js demo backup.json        make a test backup with the app's own band (see makeDemo)
//
// Run from handheld/. Needs Playwright with Chromium. The app runs with "Lighter sound" (the phone sounds
// md-core copies) and auto mix off (it rides levels in real time, which an offline render can't follow).
// The app is served over a local web server so its sampled instruments (sounds/gm) can be fetched; every sampled
// sound the settings and catches use is ready before the render starts (--no-samples: their stand-ins play).
const { chromium } = require('playwright');
const fs = require('fs');
const http = require('http');
const path = require('path');

const ROOT = path.resolve(__dirname, '..', '..');
function serve() {
  const types = { '.js': 'text/javascript', '.css': 'text/css', '.json': 'application/json', '.html': 'text/html', '.svg': 'image/svg+xml', '.png': 'image/png' };
  return http.createServer((q, r) => {
    let u = decodeURIComponent(q.url.split('?')[0]); if (u === '/') u = '/index.html';
    const f = path.join(ROOT, path.normalize(u));
    if (!f.startsWith(ROOT)) { r.writeHead(403); r.end(); return; }
    fs.readFile(f, (e, d) => { if (e) { r.writeHead(404); r.end(); return; } r.writeHead(200, { 'Content-Type': types[path.extname(f)] || 'application/octet-stream' }); r.end(d); });
  }).listen(0, '127.0.0.1');
}

function wavFloat(l, r, rate) {
  const n = l.length, data = Buffer.alloc(n * 8), h = Buffer.alloc(44);
  for (let i = 0; i < n; i++) { data.writeFloatLE(l[i], i * 8); data.writeFloatLE(r[i], i * 8 + 4); }
  h.write('RIFF', 0); h.writeUInt32LE(36 + data.length, 4); h.write('WAVEfmt ', 8);
  h.writeUInt32LE(16, 16); h.writeUInt16LE(3, 20); h.writeUInt16LE(2, 22); h.writeUInt32LE(rate, 24);
  h.writeUInt32LE(rate * 8, 28); h.writeUInt16LE(8, 32); h.writeUInt16LE(32, 34); h.write('data', 36); h.writeUInt32LE(data.length, 40);
  return Buffer.concat([h, data]);
}

// Runs in the page before any of the app's scripts: the app's audio goes into an offline context, its
// timers stay still (the render steps the scheduler itself), and localStorage holds the backup.
function initPage(data) {
  window.__off = { len: 44100, rate: 44100 };
  const OAC = window.OfflineAudioContext;
  window.AudioContext = function () { return new OAC(2, window.__off.len, window.__off.rate); };
  window.webkitAudioContext = window.AudioContext;
  window.setInterval = function () { return 0; };
  window.requestAnimationFrame = function () { return 0; };
  if (data) {
    localStorage.clear();
    for (const k in data) if (typeof data[k] === 'string') localStorage.setItem(k, data[k]);
    // the phone's sounds and no auto mix (see the top of this file)
    const s = JSON.parse(localStorage.getItem('music-director') || '{}');
    s.lite = true; s.automix = Object.assign({}, s.automix || {}, { on: false });
    localStorage.setItem('music-director', JSON.stringify(s));
  }
}

// Runs in the page once the app has loaded. Plays a song (or a section) and returns the audio.
async function renderInPage(opts) {
  const rate = 44100, PRE = 0.5, Q = 128 / rate;
  const seedRandom = (a) => { a = a >>> 0; Math.random = () => { a = (a + 0x6D2B79F5) >>> 0; let x = Math.imul(a ^ (a >>> 15), 1 | a); x = (x + Math.imul(x ^ (x >>> 7), 61 | x)) ^ x; return ((x ^ (x >>> 14)) >>> 0) / 4294967296; }; };
  if (opts.samples && typeof gmPrepare === 'function') {   // every sampled sound in use, catches included, ready first
    const keys = new Set(gmInUse());
    for (const c of (typeof clips !== 'undefined' ? clips : [])) for (const e of Object.values(c.layers || {}).flat()) for (const k of [e.inst, e.kit, e.tone]) if (isGM(k)) keys.add(k);
    const ok = await Promise.all([...keys].map((k) => gmPrepare(k, false)));
    window.__dbg = Object.assign(window.__dbg || {}, { samples: [...keys].filter((k, i) => ok[i]) });
  }
  seedRandom(opts.seed || 12345);
  if (opts.human != null) st.feel = Object.assign(feel(), { human: opts.human });
  let list, what = 'song';
  const band = opts.what === 'band';
  const pads = opts.pads ? opts.pads.split(',').map(Number) : band ? [] : null;
  if (band) {   // steady mode: the energy set by hand; the app's updateState runs once a step (its timer is still here)
    st.mode = 'steady'; st.inten = opts.energy; st.gameFx = false;
    const ps = playStep; playStep = function (t) { updateState(60 / st.bpm / 4); ps(t); };
  }
  if (pads) list = [];
  else if (opts.what && opts.what.startsWith('section:')) {
    const k = opts.what.slice(8); what = 'section'; SONG.cur = k;
    list = (SONG.sections[k] ? SONG.sections[k].bars : []).map((_, b) => ({ sec: k, bar: b }));
  } else list = songList(0);
  const bars = pads ? (opts.bars || 4) : drumPlan(list, what).length, sx = 60 / st.bpm / 4;
  const secs = opts.seconds || PRE + 0.12 + bars * 16 * sx + 4;
  window.__off = { len: Math.ceil(secs * rate), rate };
  // md-core starts at its settings; the app fades each one in from the node's default over about 0.1 s.
  // Snap those fades (when the graph is built, and when a pad's own channel strip is set up).
  const sta = AudioParam.prototype.setTargetAtTime;
  const snapping = (fn) => function () {
    const snaps = [];
    AudioParam.prototype.setTargetAtTime = function (v, t, tc) { snaps.push([this, v]); return sta.call(this, v, t, tc); };
    try { return fn.apply(this, arguments); } finally { AudioParam.prototype.setTargetAtTime = sta; for (const [p, v] of snaps) { p.cancelScheduledValues(0); p.value = v; } }
  };
  // auto mix off, as md-core has none: the app doesn't restore it from the save (00-core.js), so set it here
  if (st.automix) st.automix.on = false;
  snapping(buildGraph)();
  if (typeof mixAttach === 'function') { mixAttach(); snapping(mixApplyPreset)(true); }
  if (opts.evalAfterBuild) (0, eval)(opts.evalAfterBuild);   // a test hook: run code once the graph is built
  applyPadFx = snapping(applyPadFx);
  const realResume = OfflineAudioContext.prototype.resume;
  ac.resume = () => Promise.resolve();   // the app resumes a suspended context; the render does that itself
  const at = (t) => Math.round(t / Q) * Q;
  let started = false;
  if (pads) { const cs = clipStep; clipStep = function (t) { if (absStep() < bars * 16) cs(t); }; }   // the pads play for that many bars
  ac.suspend(at(PRE)).then(() => {
    if (band) { bandWanted = true; state.bandOn = true; startMusic(at(PRE)); clearInterval(timer); }
    else if (pads) for (const i of pads) togglePad(i); else playList(list, false, what);
    started = true;
    clearInterval(timer); scheduler(); realResume.call(ac);
  });
  for (let t = at(PRE) + 8 * Q; t < secs - 0.05; t += 8 * Q) {   // the app's scheduler runs every 25 ms; this is every 23
    ac.suspend(at(t)).then(() => { if (started && playing && (SP.on || pads) && (!band || absStep() < bars * 16)) scheduler(); realResume.call(ac); });
  }
  const full = await ac.startRendering();
  const skip = Math.round(PRE * rate);
  const enc = (a) => { const u = new Uint8Array(a.buffer, a.byteOffset, a.byteLength); let s = ''; for (let i = 0; i < u.length; i += 32768) s += String.fromCharCode.apply(null, u.subarray(i, i + 32768)); return btoa(s); };
  if (band) {
    const n = {}, mel = {};
    for (const e of CAP.ev) if (e.abs < bars * 16) {
      const k = e.lane + '/' + e.kind; n[k] = (n[k] || 0) + 1;
      if (e.kind === 'mel') { const q = mel[e.lane + ' ' + e.inst] = mel[e.lane + ' ' + e.inst] || { n: 0, m: 0, v: 0, lo: 999, hi: 0 }; q.n++; q.m += e.m; q.v += e.v; q.lo = Math.min(q.lo, e.m); q.hi = Math.max(q.hi, e.m); }
    }
    for (const k in mel) { mel[k].m = +(mel[k].m / mel[k].n).toFixed(1); mel[k].v = +(mel[k].v / mel[k].n).toFixed(2); }
    const kicks = CAP.ev.filter((e) => e.kind === 'kick' && e.abs >= 64).slice(0, 10).map((e) => [e.abs, +e.v.toFixed(3)]);
    window.__dbg = Object.assign(window.__dbg || {}, { notes: n, mel, bars, kicks });
  }
  return { dbg: window.__dbg, rate, bars, l: enc(full.getChannelData(0).subarray(skip)), r: enc(full.getChannelData(1).subarray(skip)) };
}

// Runs in the page: make a test backup with the app's own band, the way a person would. It plays the band
// with a few different sound settings and catches 4 bars each time, puts the catches on pads (some with
// their own sound settings), records sections by playing pads, and lines the sections up into a song.
async function makeDemoInPage() {
  const seedRandom = (a) => { a = a >>> 0; Math.random = () => { a = (a + 0x6D2B79F5) >>> 0; let x = Math.imul(a ^ (a >>> 15), 1 | a); x = (x + Math.imul(x ^ (x >>> 7), 61 | x)) ^ x; return ((x ^ (x >>> 14)) >>> 0) / 4294967296; }; };
  seedRandom(777);
  window.__off = { len: 44100 * 2, rate: 44100 };
  buildGraph();
  ac.resume = () => Promise.resolve();
  // play the band (no audio needed: only what it plays) and catch bars from it
  const run = (nBars) => { const end = state.bar + nBars; while (state.bar < end) { playStep(nextTime); clipStep(nextTime); nextTime += 60 / st.bpm / 4; state.step++; if (state.step % 16 === 0) { state.bar++; barTick(); } } };
  st.bpm = 118; st.key = 8; st.scale = 'aeolian';
  startMusic(); clearInterval(timer); state.bandOn = true; state.intensity = 0.8; state.arrI = 0.8;
  const looks = [
    { padInst: 'saw', bassInst: 'pulse', drumKit: 'gated', arpInst: 'square', rhythmInst: 'chug' },
    { padInst: 'strings', bassInst: 'pick', drumKit: 'heavy', arpInst: 'pluck', rhythmInst: 'sustain' },
    { padInst: 'choir', bassInst: 'upright', drumKit: 'brushes', arpInst: 'bell', rhythmInst: 'bossa', acInst: 'nylon' },
    { padInst: 'organ', bassInst: 'grit', drumKit: 'industrial', arpInst: 'supersaw', rhythmInst: 'gallop' }
  ];
  const caught = [];
  for (const L of looks) { Object.assign(st, L); state.acoustic = 1; run(8); catchBars(4); caught.push(clips[0]); }
  // pads: whole catches, single layers, and some with their own sound settings
  const pad = (c, lane, fx, turn) => { assignPad(c, lane); const i = PADS.findIndex((p) => p.clipId === c.id && (p.lane || null) === (lane || null)); if (fx) PADS[i].fx = Object.assign(padFxDefault(), fx); PADS[i].turn = turn || false; return i; };
  const p0 = pad(caught[0], 'drums'), p1 = pad(caught[0], 'bass'), p2 = pad(caught[0], 'pad', { tone: 0.7, res: 0.2, reverb: 0.4, pan: -0.3 });
  const p3 = pad(caught[1], null, null, 'every'), p4 = pad(caught[2], 'acoustic', { vol: 0.8, low: 3, high: -4, delay: 0.5 });
  const p5 = pad(caught[3], 'lead', { drive: 0.5, mid: 4, pan: 0.4 }), p6 = pad(caught[2], 'drums'), p7 = pad(caught[1], 'arp');
  savePads();
  // record sections: start pads together, play 4 or 8 bars
  stopMusic(); state.bandOn = false;
  const record = (k, pads, nBars, dm) => {
    if (!SONG.sections[k]) SONG.sections[k] = { bars: [], takes: [] };
    SONG.cur = k; startRecording(); clearInterval(timer);
    for (const i of pads) { const p = PADS[i]; p.playing = true; p.queued = null; p.start = REC.from; }
    if (dm) { DM.on = true; DM.startBar = REC.from / 16; DM.q = null; DM.cur = null; DM.intro = false; DM.verse = dm; }
    run(REC.from / 16 + nBars - state.bar);
    for (const p of PADS) { p.playing = false; p.queued = null; } DM.on = false;
    stopRecording();
  };
  startMusic(); clearInterval(timer); state.bandOn = false;
  record('A', [p0, p1, p2], 4);
  record('B', [p3, p4], 4);
  record('C', [p5, p7], 4, 'B');
  record('D', [p6, p4, p2], 4);
  // a turnaround made in the song editor, a section's own drum part, the arrangement's drums
  SONG.sections.B.bars[3].forEach((x) => { x.turn = true; });
  SONG.order = ['A', 'B', 'A', 'C', 'D'];
  Object.assign(SONG.drums, { on: true, style: 'rock', intro: true, fills: true, end: true, phrase: false, own: 'keep' });
  SONG.drums.secPart.D = 'B';
  stopMusic(); saveSong(); saveClips(); savePads(); save();
  return makeBackup();
}

(async () => {
  const [cmd, ...args] = process.argv.slice(2);
  const opt = (name, def) => { const i = args.indexOf('--' + name); return i >= 0 ? args[i + 1] : def; };
  if (cmd !== 'render' && cmd !== 'demo') { console.error('usage: node web_song.js render backup.json out.wav [--what song|section:A] [--human X] | demo backup.json'); process.exit(2); }
  const server = serve(); await new Promise((res) => server.on('listening', res));
  const APP = 'http://127.0.0.1:' + server.address().port + '/index.html';
  const browser = await chromium.launch();
  const page = await browser.newPage();
  const errors = [];
  page.on('pageerror', (e) => errors.push(String(e)));
  if (cmd === 'demo') {
    await page.addInitScript(initPage, {});
    await page.goto(APP);
    const b = await page.evaluate(makeDemoInPage);
    fs.writeFileSync(args[0], JSON.stringify(b, null, 1));
  } else {
    const b = JSON.parse(fs.readFileSync(args[0], 'utf8'));
    if (!b || b.app !== 'music-director' || !b.data) { console.error('not a Music Director backup: ' + args[0]); process.exit(1); }
    await page.addInitScript(initPage, b.data);
    await page.goto(APP);
    const human = opt('human'), seconds = opt('seconds');
    const res = await page.evaluate(renderInPage, { what: opt('what', 'song'), pads: opt('pads'), bars: +opt('bars', 4), energy: +opt('energy', 0.5), human: human == null ? null : +human, seconds: seconds ? +seconds : 0, seed: +opt('seed', 12345), evalAfterBuild: opt('eval'), samples: !args.includes('--no-samples') });
    const dec = (b64) => { const x = Buffer.from(b64, 'base64'); return new Float32Array(x.buffer, x.byteOffset, x.length / 4); };
    fs.writeFileSync(args[1], wavFloat(dec(res.l), dec(res.r), res.rate));
    console.log(args[1] + ': ' + res.bars + ' bars, ' + (dec(res.l).length / res.rate).toFixed(1) + ' s');
    if (res.dbg !== undefined) console.log('debug: ' + JSON.stringify(res.dbg));
  }
  await browser.close();
  server.close();
  if (errors.length) { console.error('page errors:', errors.slice(0, 10)); process.exit(1); }
})();
