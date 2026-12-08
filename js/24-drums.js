// 24-drums.js: The drum programmer, after the old Boss portastudios. Every drum style has six parts (Intro, Verse A, Verse B,
// Fill A, Fill B, Ending), and the Song tab's drum arrangement plays them under the song: a verse part per section, a fill
// on the last bar before each change, a crash after it, an intro before the song and an ending after it. Every bar can be
// changed by hand, and any part can be swapped for drums you caught and edited.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------- styles: step patterns, 16 steps a bar. X loud, x normal, - medium, g ghost, . nothing.
// k kick, s snare, h closed hat, o open hat, c crash, t toms (1 high … 4 floor)
const DRUM_STYLES = {
  rock: { name: 'Rock', kit: 'heavy', bpm: 118, intro: ['build', 2], end: ['tag', 2], fills: ['roll', 'toms'],
    A: [{ k: 'x.......x.x.....', s: '....X.......X...', h: 'x.x.x.x.x.x.x.x.' }],
    B: [{ k: 'x.....x.x.x.....', s: '....X.......X..g', h: '..x.x.x...x.x.x.', o: 'x.......x.......' }] },
  hard: { name: 'Hard rock', kit: 'heavy', bpm: 140, intro: ['hits', 2], end: ['big', 2], fills: ['kickSnare', 'toms'],
    A: [{ k: 'x.x...x.x.x...x.', s: '....X.......X...', h: 'x.x.x.x.x.x.x.x.' }],
    B: [{ k: 'x.x.x.x.x.x.x.x.', s: '....X.......X...', c: 'x.......x.......' }] },
  metal: { name: 'Metal', kit: 'heavy', bpm: 160, intro: ['count', 1], end: ['big', 2], fills: ['toms', 'roll'],
    A: [{ k: 'x-x-x-x-x-x-x-x-', s: '....X.......X...', h: 'x...x...x...x...' }],
    B: [{ k: 'x.x.x.x.x.x.x.x.', s: '..X...X...X...X.', h: 'x...x...x...x...', c: 'x...............' }] },
  synthwave: { name: 'Synthwave', kit: 'gated', bpm: 108, intro: ['build', 4], end: ['tag', 2], fills: ['toms', 'roll'],
    A: [{ k: 'x.......x.......', s: '....X.......X...', h: 'x.x.x.x.x.x.x.x.' }],
    B: [{ k: 'x.....x.x.......', s: '....X.......X...', h: 'xgxgxgxgxgxgxgxg' }] },
  pop: { name: 'Pop', kit: 'gated', bpm: 100, intro: ['count', 1], end: ['hit', 1], fills: ['snare8', 'roll'],
    A: [{ k: 'x......x.x......', s: '....X.......X...', h: 'x.x.x.x.x.x.x.x.' }],
    B: [{ k: 'x..x..x.x.x.....', s: '....X.......X...', h: 'x.x.x.x.x.x.x...', o: '..............x.' }] },
  dance: { name: 'Four on the floor', kit: 'tight', bpm: 126, intro: ['build', 4], end: ['hit', 1], fills: ['roll', 'stop'],
    A: [{ k: 'x...x...x...x...', s: '....x.......x...', o: '..x...x...x...x.' }],
    B: [{ k: 'x...x...x...x...', s: '....x.......x...', h: 'xg.gxg.gxg.gxg.g', o: '..x...x...x...x.' }] },
  industrial: { name: 'Industrial', kit: 'industrial', bpm: 112, intro: ['hits', 2], end: ['big', 1], fills: ['kickSnare', 'stop'],
    A: [{ k: 'x..x..x.x..x....', s: '....X.......X...', h: 'x.x.x.x.x.x.x.x.' }],
    B: [{ k: 'x.xx..x.x.xx..x.', s: '....X..g....X.g.', h: 'xxxxxxxxxxxxxxxx' }] },
  hiphop: { name: 'Hip hop', kit: 'tight', bpm: 90, shuffle: 0.35, intro: ['count', 1], end: ['hit', 1], fills: ['stop', 'snare8'],
    A: [{ k: 'x......x..x.....', s: '....X.......X...', h: 'x.x.x.x.x.x.x.x.' }, { k: 'x.x....x..x..x..', s: '....X.......X...', h: 'x.x.x.x.x.x.x.xx' }],
    B: [{ k: 'x..x...x..x.....', s: '....X..g....X..g', h: 'xgxgxgxgxgxgxgxg' }] },
  funk: { name: 'Funk', kit: 'heavy', bpm: 104, intro: ['count', 1], end: ['hit', 1], fills: ['snare8', 'toms'],
    A: [{ k: 'x.....x...x.....', s: '....X..g.g..X..g', h: 'xgxgxgxgxgxgxgxg' }],
    B: [{ k: 'x.x...x...x..x..', s: '.g..X..g.g..X.g.', h: 'xgxgxg.gxgxgxg.g', o: '......x.......x.' }] },
  bossa: { name: 'Bossa nova', kit: 'brushes', bpm: 130, intro: ['count', 1], end: ['tag', 2], fills: ['snare8', 'toms'],
    A: [{ k: 'x..-x..-x..-x..-', s: '-..-..-...-.-...', h: 'gggggggggggggggg' }],
    B: [{ k: 'x..-x..-x..-x..-', s: '..-.-...-..-..-.', h: 'gggggggggggggggg' }] },
  country: { name: 'Country train', kit: 'brushes', bpm: 118, intro: ['count', 1], end: ['tag', 2], fills: ['snare8', 'roll'],
    A: [{ k: 'x.......x.......', s: 'g-g-X-g-g-g-X-g-' }],
    B: [{ k: 'x.......x.......', s: '....X.......X...', h: 'x.x.x.x.x.x.x.x.' }] },
  shuffle: { name: 'Blues shuffle', kit: 'heavy', bpm: 96, shuffle: 0.66, intro: ['count', 1], end: ['tag', 2], fills: ['toms', 'snare8'],
    A: [{ k: 'x.......x.......', s: '....X.......X...', h: 'x.x.x.x.x.x.x.x.' }],
    B: [{ k: 'x.....x.x.......', s: '....X.....g.X...', h: 'x.x.x.x.x.x.x...', o: '..............x.' }] },
  ballad: { name: 'Half-time ballad', kit: 'gated', bpm: 80, intro: ['count', 1], end: ['hit', 1], fills: ['snare8', 'toms'],
    A: [{ k: 'x.......x.x.....', s: '........X.......', h: 'x.x.x.x.x.x.x.x.' }],
    B: [{ k: 'x.....x.x.......', s: '........X.......', h: 'x.x.x.x...x.x.x.', o: '........x.......' }] }
};
const DPART_NAMES = { I: 'Intro', A: 'Verse A', B: 'Verse B', FA: 'Fill A', FB: 'Fill B', E: 'Ending', none: 'No drums' };
const DPART_SHORT = { I: 'In', A: 'A', B: 'B', FA: 'F', FB: 'F2', E: 'End', none: '–' };
const TOM_M = { 1: 55, 2: 50, 3: 45, 4: 40 };
const VEL = { X: 1, x: 0.8, '-': 0.55, g: 0.3 };

// ---------- the drum arrangement's settings, saved with the song
SONG.drums = Object.assign({ on: true, style: 'rock', kit: null, intro: true, fills: true, end: true, phrase: false, own: 'keep', secPart: {}, edits: {}, mine: {} }, SONG.drums || {});
if (!DRUM_STYLES[SONG.drums.style]) SONG.drums.style = 'rock';
const DR = SONG.drums;

// ---------- building the parts
function parseBar(spec) {
  const ev = [];
  for (const line in spec) for (let i = 0; i < 16; i++) {
    const ch = spec[line][i]; if (!ch || ch === '.') continue;
    if (line === 't') { ev.push({ s: i, kind: 'tom', m: TOM_M[ch] || 45, v: 0.8 }); continue; }
    const v = VEL[ch] || 0.8, kind = { k: 'kick', s: 'snare', h: 'hat', o: 'hat', c: 'crash' }[line];
    ev.push(line === 'o' ? { s: i, kind, v, open: true } : { s: i, kind, v });
  }
  return ev;
}
const firstHalf = (bar) => bar.filter((e) => e.s < 8);
function fillBar(base, type) {
  const ev = firstHalf(base).filter((e) => e.kind !== 'crash');
  const add = (s, kind, v, extra) => ev.push(Object.assign({ s, kind, v }, extra || {}));
  if (type === 'roll') { add(8, 'kick', 0.9); for (let s = 8; s < 16; s++) add(s, 'snare', 0.35 + (s - 8) * 0.09); }
  else if (type === 'toms') { add(8, 'kick', 0.9); add(12, 'kick', 0.8); [1, 1, 2, 2, 3, 3, 4, 4].forEach((n, j) => add(8 + j, 'tom', 0.7 + j * 0.04, { m: TOM_M[n] })); }
  else if (type === 'kickSnare') { for (let s = 8; s < 16; s++) add(s, s % 2 ? 'snare' : 'kick', s % 2 ? 0.55 + (s - 8) * 0.06 : 0.85); }
  else if (type === 'snare8') { add(8, 'kick', 0.9); for (let s = 8; s < 16; s += 2) add(s, 'snare', 0.55 + (s - 8) * 0.06); add(15, 'snare', 0.5); }
  else if (type === 'stop') { add(8, 'kick', 1); add(8, 'crash', 0.9); add(14, 'snare', 0.4); add(15, 'snare', 0.7); }
  return ev;
}
function introBars(st0, type, n, A) {
  const bars = [];
  for (let b = 0; b < n; b++) {
    const last = b === n - 1;
    if (type === 'count') bars.push((last ? [0, 4, 8, 12] : [0, 8]).map((s) => ({ s, kind: 'hat', v: 0.75 })).concat(last ? [{ s: 14, kind: 'snare', v: 0.4 }, { s: 15, kind: 'snare', v: 0.6 }] : []));
    else if (type === 'hits') bars.push(last ? fillBar([{ s: 0, kind: 'kick', v: 1 }, { s: 0, kind: 'crash', v: 0.9 }], 'toms') : [{ s: 0, kind: 'kick', v: 1 }, { s: 0, kind: 'crash', v: 0.9 }, { s: 8, kind: 'kick', v: 0.9 }, { s: 8, kind: 'crash', v: 0.7 }]);
    else bars.push(last ? fillBar(A[b % A.length], 'roll') : A[b % A.length].filter((e) => e.kind !== 'snare'));   // build: kick and hats first, then a roll in
  }
  return bars;
}
function endingBars(type, n, A) {
  const hit = [{ s: 0, kind: 'kick', v: 1 }, { s: 0, kind: 'crash', v: 1 }, { s: 0, kind: 'snare', v: 0.9 }];
  if (type === 'hit') return [hit];
  const bars = [];
  for (let b = 0; b < n - 1; b++) {
    if (type === 'big') bars.push([{ s: 0, kind: 'crash', v: 0.9 }, { s: 0, kind: 'kick', v: 1 }].concat([1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4].map((t, s) => ({ s, kind: s % 4 === 0 ? 'kick' : 'tom', m: TOM_M[t], v: 0.6 + s * 0.02 }))));
    else bars.push(A[b % A.length].concat([{ s: 0, kind: 'crash', v: 0.85 }]));
  }
  bars.push(hit); return bars;
}
// drums from a catch, for "use my own" parts: the loop of its drum layer, bar by bar
function mineBars(m) { const n = Math.max(1, Math.ceil(m.len / 16)), bars = Array.from({ length: n }, () => []); for (const e of m.ev) { const b = Math.floor(e.rel / 16); if (bars[b]) bars[b].push(Object.assign({}, e, { s: e.rel % 16 })); } return bars; }
const PART_CACHE = new Map();
function partBars(part) {
  if (DR.mine[part]) return mineBars(DR.mine[part]);
  const S = DRUM_STYLES[DR.style], key = DR.style + '|' + part;
  if (PART_CACHE.has(key)) return PART_CACHE.get(key);
  const A = S.A.map(parseBar), B = S.B.map(parseBar);
  const out = part === 'A' ? A : part === 'B' ? B : part === 'FA' ? [fillBar(A[0], S.fills[0])] : part === 'FB' ? [fillBar(B[0], S.fills[1])] : part === 'I' ? introBars(0, S.intro[0], S.intro[1], A) : part === 'E' ? endingBars(S.end[0], S.end[1], A) : [[]];
  PART_CACHE.set(key, out); return out;
}
const drumKit = () => DR.kit || DRUM_STYLES[DR.style].kit;

// ---------- planning: which part plays on every bar
function secPart(k) { if (DR.secPart[k]) return DR.secPart[k]; const seen = [...new Set(SONG.order)]; const i = seen.indexOf(k); return i % 2 === 1 ? 'B' : 'A'; }
function drumPlan(list, what) {
  const out = list.map((x) => Object.assign({}, x));
  if (!DR.on || !out.length || what === 'drums') return out;
  const song = what === 'song', blocks = [];
  for (const e of out) { const key = song ? e.chip : 0; if (!blocks.length || blocks[blocks.length - 1].key !== key) blocks.push({ key, sec: e.sec, items: [] }); blocks[blocks.length - 1].items.push(e); }
  const firstChip = out[0].chip || 0, lastChip = out[out.length - 1].chip, wholeEnd = !song || lastChip === SONG.order.length - 1;
  const ending = song && DR.end && wholeEnd, intro = song && DR.intro && firstChip === 0;
  let prev = intro ? 'I' : null;
  blocks.forEach((bl, bi) => {
    const verse = secPart(bl.sec), next = song ? blocks[bi + 1] : bl, into = next ? secPart(next.sec) : ending ? 'E' : null;
    bl.items.forEach((e, b) => {
      const last = b === bl.items.length - 1;
      let part = verse;
      if (DR.fills && last && into && verse !== 'none' && (!song || next || ending)) part = into === 'B' ? 'FB' : 'FA';
      else if (DR.phrase && (b + 1) % 8 === 0 && !last && verse !== 'none') part = 'FA';
      const ed = song ? DR.edits[e.chip + ':' + e.bar] : null; if (ed) part = ed;
      e.d = { part, i: b, crash: (prev === 'FA' || prev === 'FB' || prev === 'I') && (part === 'A' || part === 'B'), auto: !ed };
      prev = part;
    });
  });
  if (intro) out.unshift(...partBars('I').map((_, i) => ({ dr: true, d: { part: 'I', i, auto: true } })));
  if (ending) out.push(...partBars('E').map((_, i) => ({ dr: true, d: { part: 'E', i, auto: true } })));
  return out;
}
// play one step of the planned drums (called from songPlayStep)
function drumStep(it, t, s) {
  if (!it || !it.d) return;
  const d = it.d; if (d.part === 'none') return;
  if (!(it.dr || DR.on)) return;
  // a section that has its own drums keeps them in its verses, unless told otherwise
  if (!it.dr && (d.part === 'A' || d.part === 'B') && DR.own === 'keep' && barHasDrums(it)) return;
  const bars = partBars(d.part), bar = bars[d.i % bars.length] || [], S = DRUM_STYLES[DR.style], sx = 60 / st.bpm / 4, kit = drumKit();
  const evs = bar.filter((e) => e.s === s);
  if (d.crash && s === 0) { if (!evs.some((e) => e.kind === 'crash')) evs.push({ s: 0, kind: 'crash', v: 0.9 }); if (!evs.some((e) => e.kind === 'kick')) evs.push({ s: 0, kind: 'kick', v: 0.95 }); }   // land the change
  for (const e of evs) {
    let tt = brainOn() ? humanT(t, e.kind, s) : t;
    if (S.shuffle && s % 4 === 2 && !DR.mine[d.part]) tt += sx * S.shuffle;
    playClipEvent(Object.assign({ lane: 'drums', kit }, e, { rel: s }), tt, 0);
  }
}
function barHasDrums(it) {
  const sec = SONG.sections[it.sec], bar = sec && sec.bars[it.bar]; if (!bar) return false;
  return bar.some((x) => { if (x.dm) return true; const c = secClip(sec, x.clipId); return c && (x.lane ? x.lane === 'drums' : c.keep.drums && c.layers.drums && c.layers.drums.length); });
}
// should the section's own drums be silenced on this bar?
function muteOwnDrums(it) { if (!it || !it.d || !DR.on || it.d.part === 'none' && DR.own !== 'arr') return false; return DR.own === 'arr' || (DR.own === 'keep' && (it.d.part === 'FA' || it.d.part === 'FB')); }

// ---------- the Drums card (Song tab)
let drumSel = null, drumsDirty = true;
function hearPart(part) {
  const n = partBars(part).length, list = [];
  if (part === 'FA' || part === 'FB') { for (let i = 0; i < 3; i++) list.push({ dr: true, d: { part: part === 'FA' ? 'A' : 'B', i, crash: i === 0 } }); list.push({ dr: true, d: { part, i: 0 } }); }
  else for (let i = 0; i < n; i++) list.push({ dr: true, d: { part, i, crash: false } });
  playList(list, true, 'drums'); flash('Playing ' + DPART_NAMES[part] + (part[0] === 'F' ? ' (three bars of verse, then the fill)' : '') + '. Press ■ Stop to finish.');
}
function renderDrums() {
  if (!drumsDirty) return; drumsDirty = false;
  const box = $('#drumCard'); if (!box) return;
  const ctl = $('#drumCtl'), lane = $('#drumLane'), pick = $('#drumPick'), own = $('#drumOwn');
  ctl.textContent = ''; lane.textContent = ''; pick.textContent = ''; own.textContent = '';
  const mk = (into, label, fn, opts) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (opts && opts.cls ? ' ' + opts.cls : ''); b.textContent = label; if (opts && opts.on != null) b.setAttribute('aria-pressed', opts.on ? 'true' : 'false'); if (opts && opts.disabled) b.disabled = true; b.addEventListener('click', fn); into.appendChild(b); return b; };
  const row = (into) => { const d = document.createElement('div'); d.className = 'cbtns'; into.appendChild(d); return d; };
  const note = (into, txt) => { const p = document.createElement('p'); p.className = 'note'; p.textContent = txt; into.appendChild(p); return p; };
  const set = (k, v) => { DR[k] = v; saveSong(); drumsDirty = true; songDirty = true; };
  const S = DRUM_STYLES[DR.style];
  // on/off, style, kit, tempo
  const r1 = row(ctl);
  mk(r1, DR.on ? 'Drums: on' : 'Drums: off', () => { set('on', !DR.on); flash(DR.on ? 'Drum arrangement on: it plays under the song and sections' : 'Drum arrangement off'); }, { on: DR.on, cls: DR.on ? 'primary' : '' });
  const sl = document.createElement('label'); sl.className = 'sksel'; const ss = document.createElement('span'); ss.textContent = 'Style'; const sel = document.createElement('select'); sel.id = 'drumStyle';
  for (const k in DRUM_STYLES) { const o = document.createElement('option'); o.value = k; o.textContent = DRUM_STYLES[k].name; if (k === DR.style) o.selected = true; sel.appendChild(o); }
  sel.addEventListener('change', () => { set('style', sel.value); flash('Drum style: ' + DRUM_STYLES[sel.value].name + ' (suits about ' + DRUM_STYLES[sel.value].bpm + ' bpm)'); });
  sl.append(ss, sel); r1.appendChild(sl);
  const kl = document.createElement('label'); kl.className = 'sksel'; const ks = document.createElement('span'); ks.textContent = 'Kit'; const ksel = document.createElement('select'); ksel.id = 'drumKitSel';
  for (const [v, t] of [['', 'Style\'s own (' + (SOUND_OPTS.drums[1].find((x) => x[0] === S.kit) || ['', S.kit])[1] + ')']].concat(SOUND_OPTS.drums[1])) { const o = document.createElement('option'); o.value = v; o.textContent = t; if ((DR.kit || '') === v) o.selected = true; ksel.appendChild(o); }
  if (typeof gmAddOptions === 'function') gmAddOptions(ksel, 'drums', DR.kit || '');
  ksel.addEventListener('change', () => set('kit', ksel.value || null));
  kl.append(ks, ksel); r1.appendChild(kl);
  mk(r1, 'Use its tempo (' + S.bpm + ')', () => { st.bpm = S.bpm; save(); const b = $('#bpm'); if (b) { b.value = S.bpm; b.dispatchEvent(new Event('input')); } flash('Tempo set to ' + S.bpm); drumsDirty = true; }, { disabled: st.bpm === S.bpm });
  // what the arrangement adds
  const r2 = row(ctl);
  mk(r2, (DR.intro ? '✓ ' : '') + 'Intro', () => set('intro', !DR.intro), { on: DR.intro, cls: DR.intro ? 'primary' : '' });
  mk(r2, (DR.fills ? '✓ ' : '') + 'Fill before each change', () => set('fills', !DR.fills), { on: DR.fills, cls: DR.fills ? 'primary' : '' });
  mk(r2, (DR.phrase ? '✓ ' : '') + 'Small fill every 8 bars', () => set('phrase', !DR.phrase), { on: DR.phrase, cls: DR.phrase ? 'primary' : '' });
  mk(r2, (DR.end ? '✓ ' : '') + 'Ending', () => set('end', !DR.end), { on: DR.end, cls: DR.end ? 'primary' : '' });
  // each section's verse part
  const secs = [...new Set(SONG.order)].filter((k) => SONG.sections[k]);
  if (secs.length) {
    const r3 = row(ctl); const l = document.createElement('span'); l.className = 'note'; l.textContent = 'Sections:'; r3.appendChild(l);
    for (const k of secs) { const p = secPart(k); mk(r3, k + ': ' + DPART_NAMES[p], () => { const nx = { A: 'B', B: 'none', none: 'A' }[p]; DR.secPart[k] = nx; saveSong(); drumsDirty = true; songDirty = true; }, { cls: p === 'none' ? '' : 'hot' }).title = 'Tap to change: Verse A, Verse B or no drums'; }
  }
  const r4 = row(ctl); const l4 = document.createElement('span'); l4.className = 'note'; l4.textContent = 'Where a section has drums of its own:'; r4.appendChild(l4);
  for (const [v, t] of [['keep', 'Keep them, add fills'], ['arr', 'Use the arrangement'], ['both', 'Play both']]) mk(r4, t, () => set('own', v), { on: DR.own === v, cls: DR.own === v ? 'primary' : '' });
  // the lane: every bar of the song with its drum part
  const plan = drumPlan(songList(0), 'song'), nowIdx = SP.on && SP.what === 'song' ? SP.idx : -1;
  if (!plan.length) note(lane, 'Put sections in the song line above to see the drum arrangement here.');
  let lastChip = null;
  plan.forEach((e, i) => {
    if (e.chip !== lastChip && !e.dr) { const lb = document.createElement('span'); lb.className = 'dlab'; lb.textContent = e.sec; lane.appendChild(lb); lastChip = e.chip; }
    if (e.dr && (i === 0 || !plan[i - 1].dr || plan[i - 1].d.part !== e.d.part)) { const lb = document.createElement('span'); lb.className = 'dlab'; lb.textContent = e.d.part === 'I' ? 'Intro' : 'End'; lane.appendChild(lb); }
    const b = document.createElement('button'); b.type = 'button'; const p = e.d ? e.d.part : 'none';
    b.className = 'dcell p' + p + (e.d && !e.d.auto ? ' edited' : '') + (i === nowIdx ? ' now' : '') + (drumSel && !e.dr && drumSel === e.chip + ':' + e.bar ? ' sel' : '');
    b.textContent = DPART_SHORT[p] + (e.d && e.d.crash ? '*' : '');
    b.setAttribute('aria-label', (e.dr ? (p === 'I' ? 'Intro' : 'Ending') + ' bar ' + (e.d.i + 1) : 'Section ' + e.sec + ' bar ' + (e.bar + 1)) + ': ' + DPART_NAMES[p] + (e.d && !e.d.auto ? ', changed by hand' : ''));
    if (!e.dr) b.addEventListener('click', () => { const k = e.chip + ':' + e.bar; drumSel = drumSel === k ? null : k; drumsDirty = true; });
    else b.disabled = true;
    lane.appendChild(b);
  });
  if (drumSel) {
    const [chip, bar] = drumSel.split(':').map(Number), cur = DR.edits[drumSel];
    const l = document.createElement('span'); l.className = 'note'; l.textContent = 'Block ' + (chip + 1) + ' (' + SONG.order[chip] + ') bar ' + (bar + 1) + ':'; pick.appendChild(l);
    for (const p of ['A', 'B', 'FA', 'FB', 'none']) mk(pick, DPART_NAMES[p], () => { DR.edits[drumSel] = p; saveSong(); drumsDirty = true; }, { on: cur === p, cls: cur === p ? 'primary' : '' });
    mk(pick, 'Automatic', () => { delete DR.edits[drumSel]; saveSong(); drumsDirty = true; }, { on: !cur, cls: !cur ? 'primary' : '' });
  }
  // hear each part, and swap any part for drums you caught
  const hr = row(own); const hl = document.createElement('span'); hl.className = 'note'; hl.textContent = 'Hear a part:'; hr.appendChild(hl);
  const auditioning = SP.on && SP.what === 'drums';
  if (auditioning) mk(hr, '■ Stop', stopSong, { cls: 'primary' });
  for (const p of ['I', 'A', 'B', 'FA', 'FB', 'E']) mk(hr, '▶ ' + DPART_NAMES[p] + ' · ' + partBars(p).length, () => hearPart(p));
  const drumCatches = clips.filter((c) => c.layers.drums && c.layers.drums.length && !String(c.id).startsWith('fit'));
  const or = row(own); const ol = document.createElement('span'); ol.className = 'note'; ol.textContent = 'Use your own drums for:'; or.appendChild(ol);
  for (const p of ['I', 'A', 'B', 'FA', 'FB', 'E']) {
    const lab = document.createElement('label'); lab.className = 'sksel'; const sp = document.createElement('span'); sp.textContent = DPART_NAMES[p]; const s = document.createElement('select'); s.id = 'drumMine' + p;
    const o0 = document.createElement('option'); o0.value = ''; o0.textContent = 'Style\'s own'; s.appendChild(o0);
    if (DR.mine[p] && !drumCatches.some((c) => c.id === DR.mine[p].from)) { const o = document.createElement('option'); o.value = '__kept'; o.textContent = DR.mine[p].name + ' (kept)'; o.selected = true; s.appendChild(o); }
    for (const c of drumCatches) { const o = document.createElement('option'); o.value = c.id; o.textContent = c.name + ' · ' + lenOf(c); if (DR.mine[p] && DR.mine[p].from === c.id) o.selected = true; s.appendChild(o); }
    s.addEventListener('change', () => {
      if (s.value === '__kept') return;
      if (!s.value) { delete DR.mine[p]; } else { const c = clipById(s.value), L = loopOf(c); DR.mine[p] = { from: c.id, name: c.name, len: L.len, ev: c.layers.drums.filter((e) => e.rel >= L.st0 && e.rel < L.st0 + L.len).map((e) => ({ rel: e.rel - L.st0, kind: e.kind, v: e.v, open: e.open, m: e.m })) }; }
      saveSong(); drumsDirty = true; flash(s.value ? DPART_NAMES[p] + ' now uses your drums from "' + DR.mine[p].name + '"' : DPART_NAMES[p] + ' back to the style\'s own');
    });
    lab.append(sp, s); or.appendChild(lab);
  }
  if (!drumCatches.length) note(own, 'Catch some bars with drums in them (or edit a catch\'s drums) and they can stand in for any part.');
}
function lenOf(c) { const n = loopOf(c).len; return n % 16 ? n / 4 + ' beats' : n / 16 + ' bar' + (n > 16 ? 's' : ''); }
// redraw when the song changes, and as the song plays
let drumSig = '';
setInterval(() => {
  const sig = JSON.stringify([SONG.order, secNames().map((k) => SONG.sections[k].bars.length), SP.on && SP.idx, SP.what, clips.length, st.bpm]);
  if (sig !== drumSig) { drumSig = sig; drumsDirty = true; }
  renderDrums();
}, 250);
renderDrums();
