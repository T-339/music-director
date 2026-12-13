// 14-song.js: Sections (A, B, C...) and the song order. Recording pad passages into sections.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- sections and the song: record pad passages into sections (A, B, C…), then line them up
const SONG = { sections: { A: { bars: [], takes: [] } }, order: [], cur: 'A' };
try {
  const sv = JSON.parse(localStorage.getItem('music-director-song2') || 'null');
  if (sv && sv.sections) Object.assign(SONG, sv);
  else { const old = JSON.parse(localStorage.getItem('music-director-song') || 'null'); if (old && Array.isArray(old.bars) && old.bars.length) { SONG.sections.A = { bars: old.bars, takes: old.takes || [0] }; SONG.order = ['A']; } }
} catch (e) {}
if (!SONG.sections[SONG.cur]) SONG.cur = Object.keys(SONG.sections).sort()[0] || 'A';
if (!SONG.sections[SONG.cur]) SONG.sections[SONG.cur] = { bars: [], takes: [] };
const saveSong = () => { try { localStorage.setItem('music-director-song2', JSON.stringify(SONG)); } catch (e) {} };
const LETTERS = 'ABCDEFGH';
const REC = { on: false, from: 0, take: -1, sec: 'A' };
const SP = { on: false, start: 0, list: [], idx: -1, loop: false, what: '' };
let songSel = -1, structSel = -1, songDirty = true;
function secNames() { return Object.keys(SONG.sections).sort(); }
function curSec() { return SONG.sections[SONG.cur]; }
// sections keep their own copies of the tracks they recorded, so deleting pads or catches never breaks them
function inSong() { return false; }
function secClip(sec, id) { return (sec && sec.clips && sec.clips[id]) || clipById(id); }
function snapClip(c, lanes, sec) {
  sec.clips = sec.clips || {};
  const id = 'snap' + Date.now().toString(36) + Math.floor(Math.random() * 1e6).toString(36), layers = {}, keep = {};
  for (const l of lanes) if (c.layers[l]) { layers[l] = JSON.parse(JSON.stringify(c.layers[l])); keep[l] = true; }
  sec.clips[id] = { id, name: c.name, key: c.key, scale: c.scale, bpm: c.bpm, bars: c.bars, chords: (c.chords || []).slice(), loopStart: c.loopStart, loopLen: c.loopLen, layers, keep, snap: true };
  return id;
}
// after a take (or for old sections): copy each catch the bars use, once per catch, with just the layers it played
function snapshotBars(sec, bars) {
  const need = new Map();
  for (const b of bars) for (const x of b) { if (sec.clips && sec.clips[x.clipId]) continue; const c = clipById(x.clipId); if (!c) continue; const set = need.get(c.id) || new Set(); for (const l of (x.lane ? [x.lane] : Object.keys(c.layers).filter((l) => c.keep[l]))) set.add(l); need.set(c.id, set); }
  const map = {}; for (const [cid, lanes] of need) map[cid] = snapClip(clipById(cid), [...lanes], sec);
  for (const b of bars) for (const x of b) if (map[x.clipId]) { x.src = x.clipId; x.clipId = map[x.clipId]; }
}
function migrateSections() {
  let changed = false;
  for (const k of secNames()) { const sec = SONG.sections[k];
    for (const b of sec.bars) for (const x of b) if (x.fx === undefined && x.pad != null && PADS[x.pad] && PADS[x.pad].clipId === x.clipId) { x.fx = PADS[x.pad].fx ? Object.assign({}, PADS[x.pad].fx) : null; x.snd = PADS[x.pad].snd ? Object.assign({}, PADS[x.pad].snd) : null; changed = true; }
    const before = JSON.stringify(sec.bars).length; snapshotBars(sec, sec.bars); if (JSON.stringify(sec.bars).length !== before) changed = true; }
  if (changed) saveSong();
}
function songRecordStep(abs) {
  if (!REC.on || abs % 16 !== 0 || abs < REC.from) return;
  const sec = SONG.sections[REC.sec], entries = [];
  if (typeof DM !== 'undefined' && DM.on && DM.cur && DM.cur.bar === abs / 16) { const e = { dm: true, part: DM.cur.part, kit: drumKit(), style: DR.style, ev: DM.cur.ev }; DM.cur.rec = e; entries.push(e); }   // the drum machine, as played (a fill pressed mid-bar updates ev in place)
  for (const p of PADS) { if (!p.playing) continue; const c = clipById(p.clipId); if (!c) continue; const L = loopOf(c); entries.push({ pad: PADS.indexOf(p), fx: p.fx ? Object.assign({}, p.fx) : null, snd: p.snd ? Object.assign({}, p.snd) : null, clipId: c.id, lane: p.lane || null, off: (((abs - p.start) % L.len) + L.len) % L.len }); }
  if (!entries.length && sec.bars.length === REC.take) return; // the take begins at the first bar a pad plays
  if (sec.bars.length === REC.take) { const m = masterCycle(null, true); REC.limit = st.recLoops ? st.recLoops * Math.max(1, Math.round((m ? m.len : 16) / 16)) : 0; }
  sec.bars.push(entries); songDirty = true;
  if (REC.limit && sec.bars.length - REC.take >= REC.limit) { REC.limit = 0; setTimeout(stopRecording, 0); }
}
function songPlayStep(t) {
  if (!SP.on) return;
  const abs = absStep(); if (abs < SP.start) return;
  let i = Math.floor((abs - SP.start) / 16); const s = (abs - SP.start) % 16;
  if (i >= SP.list.length) { if (SP.loop && SP.list.length) { SP.start += SP.list.length * 16; i = 0; } else { SP.on = false; SP.idx = -1; songDirty = true; flash(SP.what === 'song' ? 'End of the song' : SP.what === 'drums' ? 'Done' : 'End of section ' + SONG.cur); return; } }
  if (i !== SP.idx) { SP.idx = i; songDirty = true; }
  const it = SP.list[i];
  if (typeof drumStep === 'function') drumStep(it, t, s);   // the drum arrangement (24-drums.js)
  const bar = it.sec && SONG.sections[it.sec] && SONG.sections[it.sec].bars[it.bar]; if (!bar) return;
  const muteDrums = typeof muteOwnDrums === 'function' && muteOwnDrums(it);
  for (const x of bar) {
    if (x.dm) { if (!muteDrums) { const sx = 60 / st.bpm / 4, S = DRUM_STYLES[x.style] || {}; for (const e of x.ev) if (e.s === s) { let tt = brainOn() ? humanT(t, e.kind, s) : t; if (S.shuffle && s % 4 === 2) tt += sx * S.shuffle; playClipEvent(Object.assign({ lane: 'drums', kit: x.kit }, e, { rel: s }), tt, 0); } } continue; }   // drum machine recorded with the section
    const c = secClip(SONG.sections[it.sec], x.clipId); if (!c) continue;
    const L = loopOf(c), shift = st.key - c.key; let rel = L.st0 + (x.off + s) % L.len, TR = null;
    if (x.turn && typeof turnEvents === 'function') { TR = turnEvents(c, L, L.st0 + L.len - 16); rel = L.st0 + L.len - 16 + s; }   // this bar is a turnaround (31-song-edit.js)
    const pi = x.fx !== undefined ? snapKey(x) : (x.pad != null && PADS[x.pad] && PADS[x.pad].clipId === x.clipId && (PADS[x.pad].lane || null) === (x.lane || null) ? x.pad : null);
    withPad(pi, () => { for (const lane in c.layers) { if (x.lane ? x.lane !== lane : !c.keep[lane]) continue; if (muteDrums && lane === 'drums') continue; for (const e of (TR ? TR[lane] || [] : c.layers[lane])) if (e.rel === rel) playClipEvent(e, brainOn() ? humanT(t, lane === 'drums' ? e.kind : lane, s) : t, isDrum(e) ? 0 : shift); } });
  }
}
function quietForSong() { bandWanted = false; state.bandOn = false; if (live.clip) stopClip(); }
function startRecording() {
  if (SP.on) stopSong();
  bandWanted = false; state.bandOn = false;
  if (!playing) startMusic();
  const sec = curSec();
  REC.on = true; REC.sec = SONG.cur; REC.take = sec.bars.length; REC.from = (state.bar + 1) * 16; sec.takes.push(REC.take);
  songDirty = true; padsDirty = true; flash('Recording into section ' + SONG.cur + ': play your pads. It starts at the first bar a pad plays.');
}
function stopRecording() {
  if (!REC.on) return; REC.on = false;
  const sec = SONG.sections[REC.sec];
  while (sec.bars.length > REC.take && !sec.bars[sec.bars.length - 1].length) sec.bars.pop();
  const n = sec.bars.length - REC.take;
  if (n <= 0) { sec.takes.pop(); flash('Nothing recorded: no pads played'); }
  else { snapshotBars(sec, sec.bars.slice(REC.take)); flash('Added ' + n + ' bar' + (n > 1 ? 's' : '') + ' to section ' + REC.sec); if (!SONG.order.includes(REC.sec)) SONG.order.push(REC.sec); }
  saveSong(); songDirty = true; padsDirty = true;
}
function songList(fromChip) { const out = []; SONG.order.forEach((k, ci) => { if (ci < (fromChip || 0)) return; const sec = SONG.sections[k]; if (sec) sec.bars.forEach((_, b) => out.push({ sec: k, bar: b, chip: ci })); }); return out; }
function playList(list, loop, what) {
  if (!list.length) { flash(what === 'song' ? 'The song is empty: add sections that have bars in them' : 'This section is empty: record some pads into it first'); return; }
  if (REC.on) stopRecording();
  quietForSong();
  for (const p of PADS) { p.playing = false; p.queued = null; } padsDirty = true;
  if (!playing) startMusic(); else rephaseClock(true);
  if (typeof drumPlan === 'function') list = drumPlan(list, what);   // adds the drum arrangement: parts, fills, intro and ending
  Object.assign(SP, { on: true, list, loop, what, start: absStep(), idx: -1 }); songDirty = true;
}
function stopSong() { SP.on = false; SP.idx = -1; songDirty = true; }
function songRows(bars) { const seen = new Map(); for (const b of bars) for (const x of b) { const k = x.dm ? 'dm' : x.clipId + '|' + (x.lane || ''); if (!seen.has(k)) seen.set(k, x); } return [...seen.entries()]; }
function padLane(c, lane) { return lane || (c && Object.keys(LANES).find((l) => c.layers[l] && c.keep[l])) || 'lead'; }
function renderRecBar(box) {
  if (!box) return; box.textContent = ''; box.className = 'recbar';
  const mk = (label, fn, cls, pressed) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn ' + (cls || ''); b.textContent = label; if (pressed != null) b.setAttribute('aria-pressed', String(pressed)); b.addEventListener('click', fn); box.appendChild(b); return b; };
  const l = document.createElement('span'); l.className = 'note'; l.textContent = 'Section:'; box.appendChild(l);
  for (const k of secNames()) { const n = SONG.sections[k].bars.length; mk(k + (n ? ' · ' + n : ''), () => { if (REC.on) return; SONG.cur = k; songSel = -1; saveSong(); songDirty = true; }, 'sec', k === SONG.cur).title = n + ' bars'; }
  if (secNames().length < LETTERS.length) mk('+ New', () => { if (REC.on) return; const k = [...LETTERS].find((x) => !SONG.sections[x]); SONG.sections[k] = { bars: [], takes: [] }; SONG.cur = k; songSel = -1; saveSong(); songDirty = true; flash('Section ' + k + ' made: record some pads into it'); }, 'sec');
  if (REC.on) mk('■ Stop recording ' + REC.sec, stopRecording, 'rec on'); else mk('● Record into ' + SONG.cur, startRecording, 'rec');
  recLenCtl(box);
}
function drawSong() {
  songDirty = false;
  renderRecBar($('#recBarPads')); renderRecBar($('#recBarSong'));
  const sec = curSec(), bars = sec.bars, cv = $('#songCv'), g = cv.getContext('2d'), rows = songRows(bars), CW = 34, RH = 26, TOP = 22;
  const W = Math.max(cv.parentElement.clientWidth - 2, bars.length * CW + 12), H = TOP + Math.max(1, rows.length) * RH + 6, dpr = Math.min(window.devicePixelRatio || 1, 2);
  cv.style.width = W + 'px'; cv.style.height = H + 'px'; cv.width = W * dpr; cv.height = H * dpr; g.setTransform(dpr, 0, 0, dpr, 0, 0);
  g.fillStyle = '#0a0d1b'; g.fillRect(0, 0, W, H);
  const playingBar = SP.on && SP.idx >= 0 && SP.list[SP.idx] && SP.list[SP.idx].sec === SONG.cur ? SP.list[SP.idx].bar : -1;
  if (!bars.length) { g.fillStyle = '#6d76a0'; g.font = "14px 'Chakra Petch', sans-serif"; g.fillText(REC.on && REC.sec === SONG.cur ? 'Recording… tap a pad to begin' : 'Section ' + SONG.cur + ' is empty. Press Record, then play your pads.', 10, TOP + 14); }
  for (let b = 0; b < bars.length; b++) {
    const x = b * CW;
    g.fillStyle = b === songSel ? '#2a3466' : b % 4 === 0 ? '#141a36' : '#10142b'; g.fillRect(x + 1, 0, CW - 2, H);
    if (sec.takes.includes(b) && b > 0) { g.fillStyle = '#ffd34d'; g.fillRect(x, 0, 2, H); }
    g.fillStyle = b % 4 === 0 ? '#e6e9f5' : '#6d76a0'; g.font = (b % 4 === 0 ? '700 ' : '') + "11px 'IBM Plex Mono', monospace"; g.fillText(String(b + 1), x + 4, 14);
    rows.forEach(([k, r], i) => { if (r.dm) { const x2 = bars[b].find((y) => y.dm); if (!x2) return; g.fillStyle = LCOL.drums; g.globalAlpha = /^F/.test(x2.part) ? 1 : 0.75; g.fillRect(x + 3, TOP + i * RH + 3, CW - 6, RH - 6); g.globalAlpha = 1; if (/^F|^E|^I/.test(x2.part)) { g.fillStyle = '#0a0d1b'; g.font = "700 10px 'IBM Plex Mono', monospace"; g.fillText(x2.part === 'I' ? 'In' : x2.part === 'E' ? 'End' : 'F', x + 6, TOP + i * RH + 17); } return; } if (!bars[b].some((x2) => x2.clipId === r.clipId && (x2.lane || null) === (r.lane || null))) return; const c = secClip(curSec(), r.clipId); g.fillStyle = LCOL[padLane(c, r.lane)]; g.globalAlpha = c ? 0.9 : 0.25; g.fillRect(x + 3, TOP + i * RH + 3, CW - 6, RH - 6); g.globalAlpha = 1; });
    if (b === playingBar) { g.strokeStyle = '#ffffff'; g.lineWidth = 3; g.strokeRect(x + 1.5, 1.5, CW - 3, H - 3); }
  }
  if (REC.on && REC.sec === SONG.cur) { g.fillStyle = '#ff4d73'; g.fillRect(bars.length * CW + 2, 0, 4, H); }
  if (typeof songEditDraw === 'function') songEditDraw(g, rows, bars, CW, RH, TOP);
  const key = $('#songKey'); key.textContent = '';
  rows.forEach(([k, r], i) => { if (r.dm) { const s = document.createElement('span'); s.innerHTML = '<i style="background:' + LCOL.drums + '"></i>'; s.append((i + 1) + '. Drum machine · ' + (((typeof DRUM_STYLES !== 'undefined' && DRUM_STYLES[r.style]) || {}).name || 'drums')); key.appendChild(s); return; } const c = secClip(curSec(), r.clipId), s = document.createElement('span'); s.innerHTML = '<i style="background:' + LCOL[padLane(c, r.lane)] + '"></i>'; s.append((i + 1) + '. ' + (c ? c.name : 'deleted catch') + ' · ' + (r.lane ? LAYER_NAMES[r.lane] : 'all kept layers')); key.appendChild(s); });
  if (typeof songEditKey === 'function') [...key.children].forEach((s, i) => songEditKey(s, rows[i][0]));
  renderSongCtl(); renderStruct();
}
function renderSongCtl() {
  const ctl = $('#songCtl'); ctl.textContent = '';
  const sec = curSec(), n = sec.bars.length;
  const mk = (label, fn, opts) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (opts && opts.cls ? ' ' + opts.cls : ''); b.textContent = label; if (opts && opts.disabled) b.disabled = true; b.addEventListener('click', fn); ctl.appendChild(b); return b; };
  const playingThis = SP.on && SP.what === 'section';
  if (playingThis) mk('■ Stop', stopSong, { cls: 'primary' });
  else { mk('▶ Loop section ' + SONG.cur, () => playList(sec.bars.map((_, b) => ({ sec: SONG.cur, bar: b })), true, 'section'), { disabled: !n }); mk('▶ From bar ' + (songSel >= 0 ? songSel + 1 : '…'), () => playList(sec.bars.map((_, b) => ({ sec: SONG.cur, bar: b })).slice(songSel), false, 'section'), { disabled: songSel < 0 }); }
  mk('Repeat bar ' + (songSel >= 0 ? songSel + 1 : '…'), () => { sec.bars.splice(songSel + 1, 0, JSON.parse(JSON.stringify(sec.bars[songSel]))); sec.takes = sec.takes.map((t) => t > songSel ? t + 1 : t); saveSong(); songDirty = true; }, { disabled: songSel < 0 || REC.on });
  mk('Delete bar ' + (songSel >= 0 ? songSel + 1 : '…'), () => { sec.bars.splice(songSel, 1); sec.takes = sec.takes.map((t) => t > songSel ? t - 1 : t).filter((t, i, a) => t < sec.bars.length && a.indexOf(t) === i); songSel = Math.min(songSel, sec.bars.length - 1); saveSong(); songDirty = true; }, { disabled: songSel < 0 || REC.on, cls: 'danger' });
  mk('Undo last take', () => { const t = sec.takes.pop(); if (t != null) sec.bars.length = t; songSel = -1; saveSong(); songDirty = true; flash('Last take removed from ' + SONG.cur); }, { disabled: !sec.takes.length || REC.on });
  const clr = mk('Clear section ' + SONG.cur, () => { if (clr.dataset.sure) { sec.bars = []; sec.takes = []; songSel = -1; stopSong(); saveSong(); songDirty = true; } else { clr.dataset.sure = '1'; clr.textContent = 'Sure? Tap again'; setTimeout(() => { clr.dataset.sure = ''; clr.textContent = 'Clear section ' + SONG.cur; }, 2500); } }, { disabled: !n || REC.on, cls: 'danger' });
  const secsTot = n * 16 * 60 / st.bpm / 4;
  const info = document.createElement('span'); info.className = 'note'; info.textContent = n ? 'Section ' + SONG.cur + ': ' + n + ' bar' + (n > 1 ? 's' : '') + ', about ' + Math.floor(secsTot / 60) + ':' + String(Math.round(secsTot % 60)).padStart(2, '0') + (songSel >= 0 ? ' · bar ' + (songSel + 1) + ' picked' : ' · tap a bar number to pick the bar, or a block to pick that pad') : ''; ctl.appendChild(info);
  if (typeof songEditCtl === 'function') songEditCtl();
}
function renderStruct() {
  const add = $('#structAdd'), line = $('#structLine'), ctl = $('#structCtl'); add.textContent = ''; line.textContent = ''; ctl.textContent = '';
  const mk = (box, label, fn, opts) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (opts && opts.cls ? ' ' + opts.cls : ''); b.textContent = label; if (opts && opts.disabled) b.disabled = true; b.addEventListener('click', fn); box.appendChild(b); return b; };
  for (const k of secNames()) mk(add, '+ ' + k, () => { SONG.order.splice(structSel >= 0 ? structSel + 1 : SONG.order.length, 0, k); if (structSel >= 0) structSel++; saveSong(); songDirty = true; });
  for (const pat of ['ABABCB', 'AABA', 'ABAB']) mk(add, pat, () => { for (const k of new Set(pat)) if (!SONG.sections[k]) SONG.sections[k] = { bars: [], takes: [] }; SONG.order = [...pat]; structSel = -1; saveSong(); songDirty = true; flash('Structure set to ' + pat.split('').join(' ') + '. Empty sections are skipped until you record into them.'); });
  const nowChip = SP.on && SP.what === 'song' && SP.idx >= 0 && SP.list[SP.idx] ? SP.list[SP.idx].chip : -1;
  if (!SONG.order.length) { const p = document.createElement('span'); p.className = 'note'; p.textContent = 'Empty: tap the letters above.'; line.appendChild(p); }
  SONG.order.forEach((k, i) => { const sec = SONG.sections[k], n = sec ? sec.bars.length : 0, b = document.createElement('button'); b.type = 'button'; b.className = (i === structSel ? 'sel ' : '') + (i === nowChip ? 'now ' : '') + (n ? '' : 'empty'); b.textContent = k; const sm = document.createElement('small'); sm.textContent = n + ' bar' + (n === 1 ? '' : 's'); b.appendChild(sm); b.setAttribute('aria-label', 'Section ' + k + ', ' + n + ' bars' + (i === structSel ? ', picked' : '')); b.addEventListener('click', () => { structSel = structSel === i ? -1 : i; songDirty = true; }); line.appendChild(b); });
  const total = songList(0).length, secsTot = total * 16 * 60 / st.bpm / 4;
  if (SP.on && SP.what === 'song') mk(ctl, '■ Stop the song', stopSong, { cls: 'primary' });
  else { mk(ctl, '▶ Play the song', () => playList(songList(0), false, 'song'), { disabled: !total }); mk(ctl, '▶ From the picked block', () => playList(songList(structSel), false, 'song'), { disabled: structSel < 0 }); }
  mk(ctl, 'Remove the picked block', () => { SONG.order.splice(structSel, 1); structSel = -1; saveSong(); songDirty = true; }, { disabled: structSel < 0, cls: 'danger' });
  mk(ctl, 'Clear the line', () => { SONG.order = []; structSel = -1; saveSong(); songDirty = true; }, { disabled: !SONG.order.length });
  const info = document.createElement('span'); info.className = 'note'; info.textContent = total ? total + ' bars, about ' + Math.floor(secsTot / 60) + ':' + String(Math.round(secsTot % 60)).padStart(2, '0') : ''; ctl.appendChild(info);
}
$('#songCv').addEventListener('click', (ev) => { const r = $('#songCv').getBoundingClientRect(), b = Math.floor((ev.clientX - r.left) / 34), y = ev.clientY - r.top;
  if (y >= 22 && typeof songCellTap === 'function' && b >= 0 && b < curSec().bars.length) { songCellTap(b, Math.floor((y - 22) / 26)); return; }   // a cell: one pad in one bar (31-song-edit.js)
  songSel = b >= 0 && b < curSec().bars.length && b !== songSel ? b : -1; songDirty = true; });

