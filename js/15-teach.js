// 15-teach.js: Teach the band: a section or the song steers what the band plays.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- teach the band: your song or a section steers what it plays
// The band reads your recording bar by bar and borrows its chords, melodies, bass lines and drum grooves.
// "How closely" sets how often it uses your ideas instead of its own, and how much it varies them.
const INS = { on: false, src: 'song', f: 0.7, use: { chords: true, mel: true, bass: true, drums: true, match: true }, model: null, barPlan: null };
try { const sv = JSON.parse(localStorage.getItem('music-director-inspire') || 'null'); if (sv) { INS.src = sv.src || 'song'; INS.f = sv.f ?? 0.7; Object.assign(INS.use, sv.use || {}); } } catch (e) {}
const saveINS = () => { try { localStorage.setItem('music-director-inspire', JSON.stringify({ src: INS.src, f: INS.f, use: INS.use })); } catch (e) {} };
function insList(src) { if (src === 'song') return songList(0); const sec = SONG.sections[src]; return sec ? sec.bars.map((_, b) => ({ sec: src, bar: b })) : []; }
function labelToChord(label, scaleName) {
  const mm = /^([A-G]#?)(m?)/.exec(label || ''); if (!mm) return null;
  const sc = MODES[scaleName] || MODES.aeolian;
  return { root: NOTE.indexOf(mm[1]), minor: mm[2] === 'm', sc };
}
// read the recording into a plan the band can use
function buildModel(src) {
  const list = insList(src); if (!list.length) return null;
  let key = null, scaleName = null, bpm = null;
  const bars = list.map((it) => {
    const bar = SONG.sections[it.sec].bars[it.bar], out = { chord: null, notes: { mel: [], bass: [], drums: [] }, inst: null };
    for (const x of bar) {
      const c = secClip(SONG.sections[it.sec], x.clipId); if (!c) continue;
      if (key == null) { key = c.key; scaleName = c.scale || st.scale; bpm = c.bpm || st.bpm; }
      const L = loopOf(c);
      for (let s = 0; s < 16; s++) {
        const rel = L.st0 + (x.off + s) % L.len;
        if (s === 0 && !out.chord && c.chords && c.chords.length) { const lab = c.chords[Math.floor(rel / 16) % c.chords.length]; const ch = labelToChord(lab, c.scale || scaleName); if (ch) out.chord = { semi: ((ch.root - c.key) % 12 + 12) % 12, minor: ch.minor }; }
        for (const lane in c.layers) {
          if (x.lane ? x.lane !== lane : !c.keep[lane]) continue;
          for (const e of c.layers[lane]) {
            if (e.rel !== rel) continue;
            if (lane === 'drums') out.notes.drums.push({ s, kind: e.kind, v: e.v, open: e.open, m: e.m });
            else if (lane === 'bass') out.notes.bass.push({ s, semi: e.m - c.key, d: e.d, v: e.v, style: e.style });
            else if (lane === 'lead' || lane === 'rise' || e.kind === 'mel') { out.notes.mel.push({ s, semi: e.m - c.key, d: e.d, v: e.v }); if (e.inst && !out.inst) out.inst = e.inst; }
          }
        }
      }
    }
    return out;
  });
  if (key == null) return null;
  const sc = MODES[scaleName] || MODES.aeolian;
  // chords → the band's chord degrees ("4H" is the major five in a minor key)
  let last = 0;
  const prog = bars.map((b) => {
    if (!b.chord) return last;
    const idx = sc.findIndex((x) => x % 12 === b.chord.semi);
    if (idx < 0) { const near = sc.reduce((bi, x, i) => Math.abs(x - b.chord.semi) < Math.abs(sc[bi] - b.chord.semi) ? i : bi, 0); last = near; return near; }
    last = idx; const third = (sc[(idx + 2) % 7] - sc[idx] + 12) % 12;
    return idx === 4 && !b.chord.minor && third === 3 ? '4H' : idx;
  });
  // melodies → motifs (two bars at a time, as moves in the scale)
  const toDeg = (semi) => { const o = Math.floor(semi / 12), pc = ((semi % 12) + 12) % 12; let bi = 0; for (let i = 0; i < 7; i++) if (Math.abs(sc[i] - pc) < Math.abs(sc[bi] - pc)) bi = i; return bi + 7 * o; };
  const motifs = [];
  for (let j = 0; j + 1 < bars.length || j === 0 && bars.length === 1; j += 2) {
    const ns = bars[j].notes.mel.map((n) => ({ ...n, s: n.s })).concat((bars[j + 1] ? bars[j + 1].notes.mel : []).map((n) => ({ ...n, s: n.s + 16 })));
    const mono = []; for (const n of ns.sort((a, b) => a.s - b.s || b.semi - a.semi)) if (!mono.length || mono[mono.length - 1].s !== n.s) mono.push(n);
    if (mono.length < 3) { if (bars.length === 1) break; continue; }
    let prev = null; motifs.push(mono.map((n, i) => { const d = toDeg(n.semi), mv = prev == null ? 0 : clamp(d - prev, -4, 4); prev = d; return { s: n.s, len: clamp(Math.round(n.d) || 2, 1, 12), anchor: n.s % 4 === 0, move: mv }; }));
    if (bars.length === 1) break;
  }
  const inst = bars.map((b) => b.inst).find(Boolean) || null;
  return { src, bars, prog, motifs, inst, key, scale: scaleName, bpm, hasBass: bars.some((b) => b.notes.bass.length), hasDrums: bars.some((b) => b.notes.drums.length), hasChords: bars.some((b) => b.chord) };
}
function insChance() { return INS.f; }
// once a bar: decide which of your ideas the band uses for the coming bar
function insBarTick(bar) {
  if (!INS.on || !INS.model) return;
  const M = INS.model, f = INS.f, j = ((bar - (INS.bar0 || 0)) % M.bars.length + M.bars.length) % M.bars.length;
  INS.barPlan = { j, drums: INS.use.drums && M.hasDrums && Math.random() < f, bass: INS.use.bass && M.hasBass && Math.random() < f };
  // chords: at each 8-bar phrase, follow your chords (or the band's own, now and then)
  if (bar % 8 === 0 && INS.use.chords && M.hasChords) { if (Math.random() < 0.35 + 0.65 * f) { state.prog = M.prog; state.progOff = INS.bar0 || 0; } else { state.prog = PROGS[state.progIdx]; state.progOff = null; } }
}
function insMotif(busy) {
  const M = INS.model;
  if (!INS.on || !M || !INS.use.mel || !M.motifs.length || Math.random() >= INS.f) return null;
  return mutate(pick(M.motifs), (1 - INS.f) * 0.55);
}
// drums and bass for one step, from your recording
function insDrums(step, t) {
  const p = INS.barPlan; if (!INS.on || !p || !p.drums) return false;
  const loose = 1 - INS.f;
  for (const h of INS.model.bars[p.j].notes.drums) {
    if (h.s !== step || Math.random() < loose * 0.15) continue;
    if (h.kind === 'kick') { kick(t, h.v); rec('drums', 'kick', 0, 1, h.v); }
    else if (h.kind === 'snare') { snare(t, h.v); rec('drums', 'snare', 0, 1, h.v); }
    else if (h.kind === 'hat') { hat(t, h.v, h.open); rec('drums', 'hat', 0, 1, h.v, { open: h.open }); }
    else if (h.kind === 'tom') { tom(t, h.m || 48, h.v); rec('drums', 'tom', h.m || 48, 1, h.v); }
    else if (h.kind === 'crash') { crash(t, h.v); rec('drums', 'crash', 0, 1, h.v); }
  }
  if (step % 2 === 0 && Math.random() < loose * 0.12) { hat(t, 0.5); rec('drums', 'hat', 0, 1, 0.5); }
  return true;
}
function insBass(step, t, root, sx) {
  const p = INS.barPlan; if (!INS.on || !p || !p.bass) return false;
  const M = INS.model, b = M.bars[p.j], srcRoot = b.chord ? b.chord.semi : 0;
  for (const n of b.notes.bass) {
    if (n.s !== step) continue;
    let iv = n.semi - srcRoot; while (iv < -5) iv += 12; while (iv > 19) iv -= 12;
    if (Math.random() < (1 - INS.f) * 0.2) iv = pick([0, 7, 12]);
    const m = root + iv; bassNote(t, m, sx * Math.max(0.5, n.d), n.v || 1); roll(t, m, sx * n.d, 'bass', 0.8); rec('bass', 'bass', m, n.d, n.v || 1, { style: n.style });
  }
  return true;
}
function startInspire() {
  const M = buildModel(INS.src);
  if (!M) { flash(INS.src === 'song' ? 'Your song is empty: record some sections and line them up first' : 'Section ' + INS.src + ' is empty'); return; }
  INS.model = M; INS.on = true;
  if (INS.use.match) { st.bpm = Math.round(M.bpm); st.key = M.key; st.scale = M.scale; $('#mode').value = st.scale; syncKeyUi(); save(); }
  bandWanted = true; state.bandOn = true;
  if (!playing) startMusic();
  INS.bar0 = state.bar + 1;
  if (INS.use.chords && M.hasChords) { state.prog = M.prog; state.progOff = INS.bar0; }
  if (INS.use.mel && M.motifs.length) { voices.lead.motif = mutate(pick(M.motifs), (1 - INS.f) * 0.4); voices.lead.varB = voices.lead.varC = null; voices.rise.motif = mutate(pick(M.motifs), 0.2 + (1 - INS.f) * 0.5); voices.rise.varB = voices.rise.varC = null; if (M.inst && LEADS[M.inst]) voices.lead.inst = M.inst; }
  renderInspire();
  flash('The band is playing your ' + (INS.src === 'song' ? 'song' : 'section ' + INS.src) + ' its own way. Catch anything good!');
}
function stopInspire() { INS.on = false; INS.barPlan = null; state.progOff = null; state.prog = PROGS[state.progIdx]; renderInspire(); flash('The band is back to its own ideas'); }
function renderInspire() {
  const box = $('#insCtl'); if (!box) return; box.textContent = '';
  const row = document.createElement('div'); row.className = 'skrow';
  const w = document.createElement('label'); w.className = 'sksel'; w.htmlFor = 'insSrc'; const sp = document.createElement('span'); sp.textContent = 'Learn from'; const s = document.createElement('select'); s.id = 'insSrc';
  const tot = songList(0).length; const opts = [['song', 'The whole song (' + tot + ' bars)']].concat(secNames().map((k) => [k, 'Section ' + k + ' (' + SONG.sections[k].bars.length + ' bars)']));
  for (const [v, t] of opts) { const o = document.createElement('option'); o.value = v; o.textContent = t; if (v === INS.src) o.selected = true; s.appendChild(o); }
  s.addEventListener('change', () => { INS.src = s.value; saveINS(); if (INS.on) startInspire(); });
  w.append(sp, s); row.appendChild(w); box.appendChild(row);
  const r2 = document.createElement('div'); r2.className = 'row';
  const rh = document.createElement('div'); rh.className = 'rh'; const l = document.createElement('label'); l.htmlFor = 'insF'; l.textContent = 'How closely the band follows it'; const o = document.createElement('output'); const word = (v) => v < 0.35 ? 'loosely: lots of surprises' : v < 0.7 ? 'a good mix' : v < 0.9 ? 'closely' : 'very closely'; o.textContent = Math.round(INS.f * 100) + '% · ' + word(INS.f); rh.append(l, o);
  const inp = document.createElement('input'); inp.type = 'range'; inp.id = 'insF'; inp.min = 0; inp.max = 1; inp.step = 0.05; inp.value = INS.f; inp.addEventListener('input', () => { INS.f = +inp.value; o.textContent = Math.round(INS.f * 100) + '% · ' + word(INS.f); saveINS(); });
  r2.append(rh, inp); box.appendChild(r2);
  const chips = document.createElement('div'); chips.className = 'cbtns';
  for (const [k, t] of [['chords', 'Chords'], ['mel', 'Melodies'], ['bass', 'Bass lines'], ['drums', 'Drum grooves'], ['match', 'Match its tempo and key']]) { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn'; b.textContent = t; b.setAttribute('aria-pressed', String(!!INS.use[k])); b.addEventListener('click', () => { INS.use[k] = !INS.use[k]; saveINS(); renderInspire(); }); chips.appendChild(b); }
  box.appendChild(chips);
  const go = document.createElement('div'); go.className = 'cbtns';
  const b = document.createElement('button'); b.type = 'button'; b.className = 'btn ' + (INS.on ? 'primary' : 'hot'); b.textContent = INS.on ? '■ Back to the band\'s own ideas' : '▶ Play it to the band'; b.addEventListener('click', () => INS.on ? stopInspire() : startInspire()); go.appendChild(b);
  if (INS.on && INS.model) { const n = document.createElement('span'); n.className = 'note'; const M = INS.model; n.textContent = 'Learnt ' + M.bars.length + ' bars: ' + [M.hasChords && 'chords', M.motifs.length && M.motifs.length + ' melody idea' + (M.motifs.length > 1 ? 's' : ''), M.hasBass && 'a bass line', M.hasDrums && 'drum grooves'].filter(Boolean).join(', ') + '.'; go.appendChild(n); }
  box.appendChild(go);
}

