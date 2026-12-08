// 11-keys.js: The piano keyboard under the sketch pad.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- the keyboard under the sketch pad
// Real piano layout, labels above the keys, every finger its own note. Hold keys with one hand and work the square with the other.
const KB = { held: new Map(), base: null, octaves: 2 };
function kbBase() { if (KB.base != null) return KB.base; const src = skSource(); const c = src ? src.centre : 60; return Math.floor((c - 6) / 12) * 12; }
function kbLabel(m) { return NOTE[((m % 12) + 12) % 12] + (Math.floor(m / 12) - 1); }
const isBlack = (m) => [1, 3, 6, 8, 10].includes(((m % 12) + 12) % 12);
function renderKeys() {
  const box = $('#kbKeys'); if (!box) return; box.textContent = '';
  const lo = kbBase(), hi = lo + 12 * KB.octaves, whites = []; for (let m = lo; m <= hi; m++) if (!isBlack(m)) whites.push(m);
  const pcs = (MODES[st.scale] || MODES.aeolian).map((x) => (st.key + x) % 12), inKey = (m) => pcs.includes(((m % 12) + 12) % 12);
  box.style.setProperty('--wn', whites.length);
  whites.forEach((m, i) => {
    const k = document.createElement('div'); k.className = 'key white' + (inKey(m) ? ' inkey' : '') + (((m % 12) + 12) % 12 === st.key ? ' home' : ''); k.dataset.m = m; k.style.left = 'calc(' + i + ' * var(--kw))';
    const l = document.createElement('span'); l.className = 'kl'; l.textContent = ((m % 12) + 12) % 12 === 0 ? kbLabel(m) : NOTE[((m % 12) + 12) % 12]; k.appendChild(l); box.appendChild(k);
  });
  whites.forEach((m, i) => { const b = m + 1; if (b > hi || !isBlack(b)) return;
    const k = document.createElement('div'); k.className = 'key black' + (inKey(b) ? ' inkey' : '') + (((b % 12) + 12) % 12 === st.key ? ' home' : ''); k.dataset.m = b; k.style.left = 'calc(' + (i + 1) + ' * var(--kw) - var(--bw) / 2)';
    const l = document.createElement('span'); l.className = 'kl'; l.textContent = NOTE[((b % 12) + 12) % 12]; k.appendChild(l); box.appendChild(k); });
  for (const n of KB.held.values()) { const el = box.querySelector('.key[data-m="' + n.m + '"]'); if (el) el.classList.add('down'); }
  const lab = $('#kbRange'); if (lab) lab.textContent = kbLabel(lo) + ' – ' + kbLabel(hi);
}
function keyAt(x, y) { const el = document.elementFromPoint(x, y); const k = el && el.closest && el.closest('#kbKeys .key'); return k ? +k.dataset.m : null; }
function kbNoteOn(id, m) {
  const src = skSource(); if (!src) { flash('Pick a pad above the sketch pad first: the keys play with its sound'); return; }
  if (!ac) buildGraph(); if (ac.state === 'suspended') ac.resume();
  kbNoteOff(id);
  const t = ac.currentTime;
  const ev = Object.assign({}, src.tpl, { lane: src.drums ? 'lead' : src.lane, rel: 0, d: 64, v: 0.95, under: false, m: m });
  if (src.drums) { ev.kind = 'mel'; ev.inst = st.lead; }
  const gates = playLive(ev, t);
  KB.held.set(id, { m, gates, ev, pos: SK.rec ? stepPos(t) : null });
  const el = $('#kbKeys .key[data-m="' + m + '"]'); if (el) el.classList.add('down');
  skApply(); skDirty = true;
}
function kbNoteOff(id, t) {
  const n = KB.held.get(id); if (!n) return; KB.held.delete(id);
  t = t || ac.currentTime;
  for (const g of n.gates) { g.gain.setValueAtTime(1, t); g.gain.setTargetAtTime(0, t, 0.03); }
  if (SK.rec && n.pos != null) { const start = Math.round(n.pos) - SK.recFrom; if (start >= 0) SK.take.push(Object.assign({}, n.ev, { rel: start, d: Math.max(1, Math.round(stepPos(t) - n.pos)) })); }
  if (![...KB.held.values()].some((x) => x.m === n.m)) { const el = $('#kbKeys .key[data-m="' + n.m + '"]'); if (el) el.classList.remove('down'); }
  skApply(); skDirty = true;
}
// note repeat from the square also rolls the keys you're holding
function kbRepeat(t) { for (const [id, n] of [...KB.held]) { kbNoteOff(id, t); const ev = n.ev; const gates = playLive(ev, t); KB.held.set(id, { m: n.m, gates, ev, pos: SK.rec ? stepPos(t) : null }); } }
(function wireKeys() {
  const box = $('#kbKeys'); if (!box) return;
  box.addEventListener('pointerdown', (e) => { e.preventDefault(); const m = keyAt(e.clientX, e.clientY); if (m == null) return; try { box.setPointerCapture(e.pointerId); } catch (x) {} kbNoteOn(e.pointerId, m); });
  box.addEventListener('pointermove', (e) => { const n = KB.held.get(e.pointerId); if (!n) return; const m = keyAt(e.clientX, e.clientY); if (m != null && m !== n.m) kbNoteOn(e.pointerId, m); });
  const up = (e) => kbNoteOff(e.pointerId);
  box.addEventListener('pointerup', up); box.addEventListener('pointercancel', up); box.addEventListener('lostpointercapture', up);
  box.addEventListener('contextmenu', (e) => e.preventDefault());
  $('#kbDown').addEventListener('click', () => { KB.base = kbBase() - 12; renderKeys(); });
  $('#kbUp').addEventListener('click', () => { KB.base = kbBase() + 12; renderKeys(); });
  $('#kbFit').addEventListener('click', () => { KB.base = null; renderKeys(); });
  $('#kbOct').addEventListener('click', () => { KB.octaves = KB.octaves === 2 ? 1 : 2; $('#kbOct').textContent = KB.octaves === 2 ? '2 octaves' : '1 octave (bigger keys)'; renderKeys(); });
})();

