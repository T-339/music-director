// 17-shelf.js: The shelf of catches on the Capture tab.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- the shelf of catches
const LCOL = Object.fromEntries(Object.entries(LANES).map(([k, v]) => [k, v[1]]));
function thumb(c, cvs) {
  const r = cvs.getBoundingClientRect(), dpr = Math.min(window.devicePixelRatio || 1, 2), W = Math.max(10, Math.round(r.width * dpr)), H = Math.round(84 * dpr);
  cvs.width = W; cvs.height = H; const g = cvs.getContext('2d'); g.fillStyle = '#0a0d1b'; g.fillRect(0, 0, W, H);
  const order = Object.keys(LANES).filter((k) => c.layers[k]), lh = H / Math.max(1, order.length), total = c.bars * 16;
  for (let b = 0; b <= c.bars; b++) { g.fillStyle = 'rgba(255,255,255,.07)'; g.fillRect(b / c.bars * W, 0, 1, H); }
  order.forEach((k, i) => {
    const ev = c.layers[k]; let lo = 999, hi = -999; for (const e of ev) { const m = k === 'drums' ? (e.kind === 'tom' ? e.m : DRUM_Y[e.kind]) : e.m; lo = Math.min(lo, m); hi = Math.max(hi, m); }
    g.globalAlpha = c.keep[k] ? 1 : 0.22; g.fillStyle = LCOL[k];
    for (const e of ev) { const m = k === 'drums' ? (e.kind === 'tom' ? e.m : DRUM_Y[e.kind]) : e.m, y = i * lh + lh - 2 * dpr - (hi > lo ? (m - lo) / (hi - lo) : 0.5) * (lh - 4 * dpr); g.fillRect(e.rel / total * W, y - dpr, Math.max(dpr * 1.5, e.d / total * W), 2 * dpr); }
  });
  g.globalAlpha = 1;
  const L = loopOf(c); if (L.len < total) { g.fillStyle = 'rgba(5,7,16,.6)'; g.fillRect(0, 0, L.st0 / total * W, H); g.fillRect((L.st0 + L.len) / total * W, 0, (total - L.st0 - L.len) / total * W, H); g.fillStyle = '#35e6ff'; g.fillRect(L.st0 / total * W, 0, L.len / total * W, 2 * dpr); }
}
// a catch moves when its stars change: keep it in view
function shelfShow(c) { const el = [...$('#shelf').children].find((x) => x.dataset.id === c.id); if (el) el.scrollIntoView({ behavior: 'smooth', block: 'nearest', inline: 'nearest' }); }
function renderShelf() {
  const box = $('#shelf'); box.textContent = ''; $('#shelfEmpty').hidden = clips.length > 0;
  // starred catches first, most stars first (Terry, 10 December); otherwise as kept, newest first. Only the shelf is
  // in this order: `clips` itself stays newest first (keeping the newest unsaved catches relies on it)
  for (const c of clips.slice().sort((a, b) => (b.stars || 0) - (a.stars || 0))) {
    const el = document.createElement('article'); el.dataset.id = c.id; el.className = 'clip' + (live.clip === c ? ' playing' : '') + (c.saved ? ' saved' : '') + (ED.clip === c ? ' editing' : '');
    const name = document.createElement('input'); name.className = 'name'; name.value = c.name; name.setAttribute('aria-label', 'Clip name');
    name.addEventListener('change', () => { c.name = name.value.trim() || c.name; saveClips(); });
    const meta = document.createElement('div'); meta.className = 'meta';
    const LL = loopOf(c); meta.textContent = c.bars + ' bars' + (LL.len < LL.total ? ' (looping ' + (LL.len % 16 ? LL.len / 4 + ' beats' : LL.len / 16 + ' bar' + (LL.len > 16 ? 's' : '')) + ' from bar ' + (Math.floor(LL.st0 / 16) + 1) + ')' : '') + ' · ' + NOTE[c.key] + ' ' + MODE_NAMES[c.scale] + ' · ' + c.bpm + ' bpm · ' + c.chords.join(' ');
    const cvs = document.createElement('canvas'); cvs.setAttribute('aria-label', 'Notes in this clip, one row per layer');
    const lays = document.createElement('div'); lays.className = 'lays';
    for (const k of Object.keys(LANES).filter((k) => c.layers[k])) {
      const w = document.createElement('span'); w.className = 'lay' + (c.keep[k] ? '' : ' off');
      const tg = document.createElement('button'); tg.type = 'button'; tg.title = c.keep[k] ? 'Keep this layer (click to drop it)' : 'Dropped (click to keep it)';
      tg.innerHTML = '<span class="dot"></span>'; tg.firstChild.style.background = LCOL[k]; tg.append(LAYER_NAMES[k]);
      tg.addEventListener('click', () => { c.keep[k] = !c.keep[k]; saveClips(); renderShelf(); });
      const so = document.createElement('button'); so.type = 'button'; so.className = 'solo'; so.textContent = '▶'; so.title = 'Hear only this layer';
      so.setAttribute('aria-label', 'Hear only the ' + LAYER_NAMES[k] + ' layer'); so.setAttribute('aria-pressed', String(live.clip === c && live.solo === k));
      so.addEventListener('click', () => { if (live.clip === c && live.solo === k) stopClip(); else launchClip(c, k, true); });
      w.append(tg, so); lays.appendChild(w);
    }
    const stars = document.createElement('div'); stars.className = 'stars'; stars.setAttribute('aria-label', 'Rating');
    for (let i = 1; i <= 5; i++) { const b = document.createElement('button'); b.type = 'button'; b.textContent = '★'; b.className = i <= c.stars ? 'on' : ''; b.setAttribute('aria-label', i + ' stars'); b.addEventListener('click', () => { c.stars = c.stars === i ? 0 : i; c.saved = true; saveClips(); renderShelf(); shelfShow(c); }); stars.appendChild(b); }
    const btns = document.createElement('div'); btns.className = 'cbtns';
    const mk = (label, fn, cls) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (cls ? ' ' + cls : ''); b.textContent = label; b.addEventListener('click', fn); btns.appendChild(b); return b; };
    if (live.clip === c) mk('Stop', stopClip, 'primary');
    else { mk('Play alone', () => launchClip(c, null, true)); mk('Layer over band', () => launchClip(c, null, false)); }
    mk(c.saved ? 'Saved' : 'Keep', () => { c.saved = true; saveClips(); renderShelf(); }, c.saved ? '' : 'hot');
    mk('Edit notes', () => openEditor(c, null), 'primary');
    mk('Add to pads', () => assignPad(c, null));
    mk('Copy notes', async (e) => { const out = { name: c.name, bars: c.bars, key: NOTE[c.key], scale: c.scale, bpm: c.bpm, chords: c.chords, layers: Object.fromEntries(Object.entries(c.layers).filter(([k]) => c.keep[k])) };
      try { await navigator.clipboard.writeText(JSON.stringify(out)); e.target.textContent = 'Copied'; } catch (err) { e.target.textContent = 'Copy blocked'; } });
    const del = mk('Delete', () => { if (del.dataset.sure) { if (live.clip === c) stopClip(); if (ED.clip === c) { $('#editor').hidden = true; ED.clip = null; } for (const p of PADS) if (p.clipId === c.id) Object.assign(p, { clipId: null, lane: null, playing: false, queued: null }); savePads(); padsDirty = true; clips = clips.filter((x) => x !== c); saveClips(); renderShelf(); } else { del.dataset.sure = '1'; del.textContent = inSong(c.id) ? 'Sure? It\'s in your song' : 'Sure?'; setTimeout(() => { del.dataset.sure = ''; del.textContent = 'Delete'; }, 2500); } });
    el.append(name, meta, cvs, lays, stars, btns); box.appendChild(el);
    requestAnimationFrame(() => thumb(c, cvs));
  }
}
{ const cb = $('#catchBtns'); for (const n of [2, 4, 8, 16]) { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (n === 4 ? ' primary' : ''); b.textContent = 'Catch last ' + n + ' bars'; b.addEventListener('click', () => catchBars(n)); cb.appendChild(b); } }
renderShelf();
addEventListener('keydown', (e) => { const tg = e.target && e.target.tagName; if (tg === 'INPUT' || tg === 'SELECT' || tg === 'TEXTAREA') return; if (e.code === 'KeyC') catchBars(4); const dg = /^Digit(\d)$/.exec(e.code); if (dg && e.target !== edCv) { const n = dg[1] === '0' ? 9 : +dg[1] - 1; togglePad(n); } if (e.code === 'Space' && tg !== 'BUTTON') { e.preventDefault(); if (ED.clip && !$('#editor').hidden) edTogglePlay(); else $('#play').click(); } });

