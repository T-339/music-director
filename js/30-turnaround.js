// 30-turnaround.js: a blues-style turnaround at the end of a pad's loop.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.
//
// In a blues the last bar swaps the home chord for the V (five) chord, usually with a walking line, and that pull is
// what carries you back to the top. Here a pad with its turnaround on plays its loop's last bar as a turnaround
// instead: a 4-bar loop is 3 bars of the recording plus 1 bar of turnaround, 8 bars is 7 + 1. Loops of 1 bar have
// none. It's worked out from the loop itself (nothing in the recording changes) and set per pad (p.turn): 'end' plays
// it only as the pad's final bar when you stop it (the default), 'every' at the end of every loop, false never.
// Each part does what a band would:
//   bass      walks up from the V into its first note (V, VI, flat VII, VII, then home)
//   chords    the V chord (pad chords, strums, power chords), arpeggio a V7 arpeggio
//   melody    a falling V7 line that lands a half-step under the loop's first note
//   drums     the groove's first half, then a fill
// The parts take their sound, loudness and range from the loop's own notes, so the turnaround sounds like the pad.

const TURN_CACHE = new Map();
function turnPad() { return typeof CUR_PAD === 'number' ? padOf(CUR_PAD) : null; }
// p.turn: false (off), 'end' (only the pad's final bar when you stop it) or 'every' (the last bar of every loop)
function turnMode(p) { return p.turn === true ? 'end' : p.turn || false; }
function turnEvents(c, L, t0) {
  const sig = c.id + '|' + L.st0 + '|' + L.len + '|' + Object.keys(c.layers).map((k) => k + c.layers[k].length + ':' + (c.layers[k][0] ? c.layers[k][0].m + '/' + c.layers[k][0].rel : '')).join(',');
  let T = TURN_CACHE.get(sig); if (!T) { T = makeTurn(c, L, t0); TURN_CACHE.set(sig, T); if (TURN_CACHE.size > 64) TURN_CACHE.delete(TURN_CACHE.keys().next().value); }
  return T;
}
// the turnaround for this step, as { T: events by lane, rel: which of its steps } or null when this step isn't one
function turnFor(c, rel, L, abs) {
  const p = turnPad(); if (!p || p.clipId !== c.id) return null;
  const mode = turnMode(p); if (!mode) return null;
  const t0 = L.st0 + L.len - 16;
  if (mode === 'end') {
    // the bar just before the pad drops out (togglePad makes sure there's a whole bar for it)
    if (p.queued !== 'off' || abs == null || L.len < 16 || abs < p.at - 16 || abs >= p.at) return null;
    return { T: turnEvents(c, L, t0), rel: t0 + (abs - (p.at - 16)) };
  }
  if (L.len < 32 || rel < t0) return null;
  return { T: turnEvents(c, L, t0), rel };
}
function makeTurn(c, L, t0) {
  const inLoop = (e) => e.rel >= L.st0 && e.rel < L.st0 + L.len;
  const T = {}, avg = (a, f) => a.reduce((s, e) => s + f(e), 0) / Math.max(1, a.length);
  // where "home" is: the bass's first note if there is one, otherwise the key the loop was caught in
  const bassEv = (c.layers.bass || []).filter((e) => e.kind === 'bass' && inLoop(e)).sort((a, b) => a.rel - b.rel);
  const homePc = ((bassEv.length ? bassEv[0].m : (c.key || 0)) % 12 + 12) % 12;
  const near = (pc, around) => { let m = Math.round(around / 12) * 12 + pc; while (m - around > 6) m -= 12; while (around - m > 6) m += 12; return m; };
  for (const lane in c.layers) {
    const ev = c.layers[lane].filter(inLoop); if (!ev.length) continue;
    const out = []; T[lane] = out;
    const tpl = ev[0], v = Math.min(1, avg(ev, (e) => e.v == null ? 0.8 : e.v)) || 0.8;
    const put = (s, extra) => out.push(Object.assign({}, tpl, { rel: t0 + s, v }, extra));
    if (lane === 'drums') {
      // the groove's first bar as the base, then a fill (toms if the loop uses toms, else a snare roll)
      const first = ev.filter((e) => e.rel < L.st0 + 16).map((e) => Object.assign({}, e, { s: e.rel - L.st0 }));
      const kit = (ev.find((e) => e.kit) || {}).kit;
      const fill = typeof fillBar === 'function' ? fillBar(first, ev.some((e) => e.kind === 'tom') ? 'toms' : 'roll') : first;
      for (const e of fill) { const x = Object.assign({}, e, { rel: t0 + e.s, lane: 'drums' }); if (kit && !x.kit) x.kit = kit; delete x.s; out.push(x); }
      continue;
    }
    const byKind = {}; for (const e of ev) (byKind[e.kind] = byKind[e.kind] || []).push(e);
    const kind = Object.keys(byKind).sort((a, b) => byKind[b].length - byKind[a].length)[0], kev = byKind[kind];
    const first = kev.slice().sort((a, b) => a.rel - b.rel)[0], mid = avg(kev, (e) => e.m);
    const tplK = Object.assign({}, first); const putK = (s, extra) => out.push(Object.assign({}, tplK, { rel: t0 + s, v }, extra));
    if (kind === 'bass') {
      const home = first.m;   // walk up from the V below into the loop's first note
      [[0, -5], [4, -3], [8, -2], [12, -1]].forEach(([s, iv]) => putK(s, { m: home + iv, d: 3.6 }));
    } else if (kind === 'pad') {
      const V = near((homePc + 7) % 12, mid);   // the V chord, major (with the leading tone), as one held chord
      for (const iv of [0, 4, 7]) putK(0, { m: V + iv, d: 15.5 });
    } else if (kind === 'strum') {
      const V = near((homePc + 7) % 12, mid);
      putK(0, { m: V, ivs: [0, 4, 7, 12], d: 6 }); putK(8, { m: V, ivs: [0, 4, 7, 12], d: 6, v: v * 0.85 });
    } else if (kind === 'pc') {
      const V = near((homePc + 7) % 12, mid);   // power chord on the V: a hit, chugs, then a push into the top
      [[0, 4, false], [4, 1, true], [6, 1, true], [8, 4, false], [12, 1, true], [14, 2, false]].forEach(([s, d, mute]) => putK(s, { m: V, d, mute, v: v * (mute ? 0.8 : 1) }));
    } else if (kind === 'arp') {
      const V = near((homePc + 7) % 12, mid), seq = [0, 4, 7, 10, 12, 10, 7, 4];
      for (let s = 0; s < 16; s += 2) putK(s, { m: V + seq[(s / 2) % seq.length], d: 1.6 });
    } else {
      // melody (lead, rising, acoustic plucks): fall through the V7 to a half-step under the loop's first note
      const home = first.m;
      [[0, 7, 3.6], [4, 5, 3.6], [8, 2, 3.6], [12, -1, 3.8]].forEach(([s, iv, d]) => putK(s, { m: home + iv, d }));
    }
  }
  return T;
}
// the switch in the pad's options sheet (09-pads.js calls this)
function turnButton(i, c, mk) {
  const p = PADS[i], L = loopOf(c), long = L.len >= 32;
  const label = { end: '↩ Turnaround: when it ends', every: '↻ Turnaround: every loop' }, say = () => label[turnMode(p)] || '↩ Turnaround: off';
  const b = mk(say(), () => {
    const m = turnMode(p), next = m === 'end' ? (long ? 'every' : false) : m === 'every' ? false : 'end';
    p.turn = next; savePads(); padsDirty = true; b.textContent = say(); b.classList.toggle('primary', !!next);
    flash(next === 'end' ? 'Turnaround when it ends: the pad loops as recorded, and its last bar walks home when you stop it'
      : next === 'every' ? 'Turnaround every loop: the last bar of each loop walks back to the top' : 'Turnaround off: the loop plays as recorded');
  }, turnMode(p) ? 'primary' : '');
  b.title = 'Tap to change: a blues-style turnaround (to the V chord and back) when the pad ends, at the end of every loop, or off';
}
