// 25-drum-machine.js: the live drum machine on the Pads tab, played like a Boss drum machine. Start (with an intro if you
// like), Verse A / Verse B (switching plays a fill into the other verse), Fill (straight away if pressed early in the bar,
// otherwise on the next bar), Ending (then the drums stop) and Stop. It uses the drum style chosen in 24-drums.js, keeps in
// time with the pads, quiets the band's own drums while it plays, and records into sections along with the pads.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

const DM = { on: false, startBar: 0, verse: 'A', intro: true, autoFill: true, q: null, cur: null, dirty: true };
try { const s = JSON.parse(localStorage.getItem('music-director-dm') || 'null'); if (s) { DM.intro = s.intro !== false; DM.autoFill = s.autoFill !== false; DM.verse = s.verse === 'B' ? 'B' : 'A'; } } catch (e) {}
const saveDM = () => { try { localStorage.setItem('music-director-dm', JSON.stringify({ intro: DM.intro, autoFill: DM.autoFill, verse: DM.verse })); } catch (e) {} };
const fillInto = (v) => (v === 'B' ? 'FB' : 'FA');
function dmBarEvents(part, i, crash) {
  const bars = partBars(part), ev = (bars[i % bars.length] || []).map((e) => Object.assign({}, e));
  if (crash) { if (!ev.some((e) => e.s === 0 && e.kind === 'crash')) ev.push({ s: 0, kind: 'crash', v: 0.9 }); if (!ev.some((e) => e.s === 0 && e.kind === 'kick')) ev.push({ s: 0, kind: 'kick', v: 0.95 }); }
  return ev;
}
// decide what plays on a bar, once, at its first step
function dmDecide(bar) {
  if (!DM.on || bar < DM.startBar) return;
  const prev = DM.cur && DM.cur.bar === bar - 1 ? DM.cur : null;
  let part, i = 0, crash = false;
  if (bar === DM.startBar || !prev) part = DM.intro && bar === DM.startBar ? 'I' : DM.verse;
  else {
    const len = partBars(prev.part).length;
    if (DM.q === 'stop') { DM.on = false; DM.q = null; DM.cur = null; DM.dirty = true; return; }
    if (DM.q === 'end') { part = 'E'; DM.q = null; }
    else if (DM.q === 'fill') { part = fillInto(DM.verse); DM.q = null; }
    else if (DM.q === 'switch') { part = DM.verse; crash = true; DM.q = null; }
    else if (prev.part === 'E') { if (prev.i + 1 < len) { part = 'E'; i = prev.i + 1; } else { DM.on = false; DM.cur = null; DM.dirty = true; flash('Drum machine: ending done'); return; } }
    else if (prev.i + 1 < len) { part = prev.part; i = prev.i + 1; }
    else if (prev.part === 'I' || prev.part === 'FA' || prev.part === 'FB') { part = DM.verse; crash = true; }
    else { part = DM.verse; i = (prev.part === DM.verse ? (prev.i + 1) % Math.max(1, partBars(DM.verse).length) : 0); }
  }
  DM.cur = { bar, part, i, crash, ev: dmBarEvents(part, i, crash) }; DM.dirty = true;
}
function dmStep(abs, t) {
  if (!DM.on) return;
  const bar = Math.floor(abs / 16), s = abs % 16;
  if (s === 0) dmDecide(bar);
  const c = DM.cur; if (!c || c.bar !== bar) return;
  const S = DRUM_STYLES[DR.style], sx = 60 / st.bpm / 4, kit = drumKit();
  for (const e of c.ev) {
    if (e.s !== s) continue;
    let tt = brainOn() ? humanT(t, e.kind, s) : t;
    if (S.shuffle && s % 4 === 2 && !DR.mine[c.part]) tt += sx * S.shuffle;
    playClipEvent(Object.assign({ lane: 'drums', kit }, e, { rel: s }), tt, 0);
  }
}
// ---------- the buttons
function dmStart(verse) {
  if (verse) { DM.verse = verse; saveDM(); }
  if (SP.on) stopSong();
  let bar;
  if (!playing) { bandWanted = false; state.bandOn = false; startMusic(); bar = 0; }
  else if (nothingRunning()) { rephaseClock(true); bar = state.bar; }
  else bar = Math.ceil(launchPoint(null, false) / 16);
  Object.assign(DM, { on: true, startBar: bar, q: null, cur: null, dirty: true });
  padsDirty = true;
}
function dmVerse(v) {
  if (!DM.on) return dmStart(v);
  if (v === DM.verse && !DM.q) return;
  DM.verse = v; saveDM();
  DM.q = DM.autoFill ? 'fill' : 'switch'; DM.dirty = true;
  flash(DM.autoFill ? 'Fill, then ' + DPART_NAMES[v] : DPART_NAMES[v] + ' from the next bar');
}
function dmFill() {
  if (!DM.on) return;
  const abs = absStep(), bar = Math.floor(abs / 16), c = DM.cur;
  // early in a verse bar: turn this bar into the fill (its first half is the same groove, so it carries on seamlessly)
  if (c && c.bar === bar && abs % 16 < 8 && (c.part === 'A' || c.part === 'B')) {
    const fill = dmBarEvents(fillInto(DM.verse), 0, c.crash); c.ev.length = 0; c.ev.push(...fill); c.part = fillInto(DM.verse); c.i = 0; if (c.rec) { c.rec.part = c.part; songDirty = true; } DM.dirty = true;
  } else { DM.q = 'fill'; DM.dirty = true; }
}
function dmEnd() { if (DM.on) { DM.q = 'end'; DM.dirty = true; } }
function dmStop(now) { if (!DM.on) return; if (now || !DM.cur) { DM.on = false; DM.q = null; DM.cur = null; } else DM.q = 'stop'; DM.dirty = true; padsDirty = true; }

// ---------- the Drum machine card (Pads tab)
let dmShown = '';
function renderDM() {
  const box = $('#dmCtl'); if (!box) return;
  const abs = playing ? absStep() : 0, c = DM.cur;
  const sig = JSON.stringify([DM.on, DM.verse, DM.q, DM.intro, DM.autoFill, c && [c.part, c.i, c.bar], DM.startBar > Math.floor(abs / 16), DR.style, DR.kit]);
  if (sig === dmShown && !DM.dirty) { updateDMStatus(); return; }
  dmShown = sig; DM.dirty = false; box.textContent = '';
  const mk = (into, label, fn, opts) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (opts && opts.cls ? ' ' + opts.cls : ''); b.textContent = label; if (opts && opts.on != null) b.setAttribute('aria-pressed', opts.on ? 'true' : 'false'); if (opts && opts.disabled) b.disabled = true; b.addEventListener('pointerdown', (e) => { e.preventDefault(); fn(); renderDM(); }); b.addEventListener('keydown', (e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); fn(); renderDM(); } }); into.appendChild(b); return b; };
  const row = (cls) => { const d = document.createElement('div'); d.className = 'cbtns' + (cls ? ' ' + cls : ''); box.appendChild(d); return d; };
  const r1 = row();
  if (DM.on) mk(r1, DM.q === 'stop' ? 'Stopping at bar end… (tap: now)' : '■ Stop at bar end', () => dmStop(DM.q === 'stop'), { cls: 'primary' });
  else mk(r1, '▶ Start drums', () => dmStart(), { cls: 'hot' });
  const sl = document.createElement('label'); sl.className = 'sksel'; const ss = document.createElement('span'); ss.textContent = 'Style'; const sel = document.createElement('select'); sel.id = 'dmStyle';
  for (const k in DRUM_STYLES) { const o = document.createElement('option'); o.value = k; o.textContent = DRUM_STYLES[k].name; if (k === DR.style) o.selected = true; sel.appendChild(o); }
  sel.addEventListener('change', () => { DR.style = sel.value; saveSong(); drumsDirty = true; DM.dirty = true; flash('Drum style: ' + DRUM_STYLES[sel.value].name + ' (suits about ' + DRUM_STYLES[sel.value].bpm + ' bpm). It changes from the next bar.'); });
  sl.append(ss, sel); r1.appendChild(sl);
  const r2 = row('dmbig');
  const playingPart = DM.on && c ? c.part : null;
  for (const v of ['A', 'B']) mk(r2, DPART_NAMES[v], () => dmVerse(v), { on: DM.verse === v, cls: DM.verse === v ? (playingPart === v ? 'primary' : 'hot') : '' });
  mk(r2, DM.q === 'fill' ? 'Fill (next bar)' : 'Fill', () => dmFill(), { disabled: !DM.on, cls: playingPart === 'FA' || playingPart === 'FB' ? 'primary' : DM.q === 'fill' ? 'hot' : '' });
  mk(r2, DM.q === 'end' ? 'Ending (next bar)' : 'Ending', () => dmEnd(), { disabled: !DM.on, cls: playingPart === 'E' ? 'primary' : DM.q === 'end' ? 'hot' : '' });
  const r3 = row();
  mk(r3, (DM.intro ? '✓ ' : '') + 'Start with the intro', () => { DM.intro = !DM.intro; saveDM(); DM.dirty = true; }, { on: DM.intro, cls: DM.intro ? 'primary' : '' });
  mk(r3, (DM.autoFill ? '✓ ' : '') + 'Fill when switching verse', () => { DM.autoFill = !DM.autoFill; saveDM(); DM.dirty = true; }, { on: DM.autoFill, cls: DM.autoFill ? 'primary' : '' });
  const st0 = document.createElement('p'); st0.className = 'note'; st0.id = 'dmStatus'; box.appendChild(st0);
  updateDMStatus();
}
function updateDMStatus() {
  const p = $('#dmStatus'); if (!p) return;
  const abs = playing ? absStep() : 0, c = DM.cur;
  let txt;
  if (!DM.on) txt = 'Stopped. ' + DRUM_STYLES[DR.style].name + ' on the ' + ((SOUND_OPTS.drums[1].find((x) => x[0] === drumKit()) || ['', (typeof gmName === 'function' && gmName(drumKit(), true)) || drumKit()])[1]) + ' kit. Recording a section records the drums too, fills and all.';
  else if (!c || DM.startBar * 16 > abs) { const beats = Math.max(1, Math.ceil((DM.startBar * 16 - abs) / 4)); txt = 'Starts in ' + beats + ' beat' + (beats > 1 ? 's' : '') + (DM.intro ? ', with the intro' : ''); }
  else { const n = partBars(c.part).length; txt = 'Playing ' + DPART_NAMES[c.part] + (n > 1 ? ' (bar ' + (c.i + 1) + ' of ' + n + ')' : '') + (DM.q ? ' · next: ' + { fill: 'Fill into ' + DPART_NAMES[DM.verse], switch: DPART_NAMES[DM.verse], end: 'Ending', stop: 'stop' }[DM.q] : ''); }
  if (p.textContent !== txt) p.textContent = txt;
}
setInterval(renderDM, 150);
renderDM();
