// 21-fit.js: Make a pad fit another pad. Folds or trims its length to the other pad's loop, nudges its notes onto the other pad's
// chords, moves it an octave, and can borrow the other pad's tone, space and instrument. The original catch is never changed:
// the fitted version is a new catch, you hear it against the other pad before keeping it, and "Put the original back" undoes it.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

const FIT = { i: -1, ref: -1, tempId: null, opt: null, report: null, hearing: 'fitted' };

// ---------- music helpers ----------
const pcOf = (m, key) => (((m - key) % 12) + 12) % 12;
function chordInfo(label, key) {
  const ch = labelToChord(label, 'aeolian'); if (!ch || ch.root < 0) return null;
  const r = pcOf(ch.root, key), third = ch.minor ? 3 : 4;
  return { root: r, minor: ch.minor, tones: [r, (r + third) % 12, (r + 7) % 12], fifth: (r + 7) % 12 };
}
// nearest note to m whose pitch class (in the frame of `key`) is in pcs; tries down a semitone before up
function nearestIn(m, pcs, key) { for (const d of [0, -1, 1, -2, 2, -3, 3, -4, 4, -5, 5, -6, 6]) if (pcs.includes(pcOf(m + d, key))) return m + d; return m; }
const STRONG_KINDS = ['pad', 'arp', 'pluck'];
function isStrong(e, strict) { return strict || STRONG_KINDS.includes(e.kind) || e.rel % 4 === 0 || (e.d || 1) >= 4; }
function padLanes(p, c) { return p.lane ? [p.lane] : Object.keys(c.layers).filter((l) => c.keep[l] && c.layers[l].length); }
function lenAdj(steps) { return steps % 16 ? steps / 4 + '-beat' : steps / 16 + '-bar'; }
function lenLabel(steps) { return steps % 16 ? steps / 4 + ' beats' : steps / 16 + ' bar' + (steps > 16 ? 's' : ''); }

// the reference pad's chord at a step of the fitted loop
function refChordAt(ref, step) {
  const R = loopOf(ref), s = R.st0 + (((step % R.len) + R.len) % R.len), bar = Math.floor(s / 16);
  return chordInfo(ref.chords[bar] || ref.chords[0], ref.key);
}
// how well a bit of melody sits on the reference chords (higher is better)
function fitScore(evs, src, ref, at) {
  let sc = 0, n = 0; const pcsScale = MODES[ref.scale] || MODES.aeolian;
  for (const e of evs) {
    if (isDrum(e) || e.m == null) continue; n++;
    const ch = refChordAt(ref, at(e)); if (!ch) continue;
    const pc = pcOf(e.m, src.key);
    if (isStrong(e, false)) sc += ch.tones.includes(pc) ? 2 : pcsScale.includes(pc) ? -0.5 : -2;
    else sc += pcsScale.includes(pc) ? 0.3 : -1;
  }
  return { sc, n };
}

// ---------- build the fitted catch ----------
function buildFit(src, srcPad, ref, refPad, o) {
  const S = loopOf(src), R = loopOf(ref), N = S.len, L = R.len, lanes = padLanes(srcPad, src);
  const report = { moved: 0, notes: 0, picks: null };
  let parts = [];   // [{from, to, len}] source step ranges copied to the new loop
  let newLen = N;
  if (o.len === 'leave' || N === L) { parts = [{ from: S.st0, to: 0, len: N }]; newLen = N; }
  else if (o.len === 'repeat') { newLen = L; for (let t = 0; t < L; t += N) parts.push({ from: S.st0, to: t, len: Math.min(N, L - t) }); }
  else if (o.len.startsWith('win')) { const w = +o.len.slice(3); parts = [{ from: S.st0 + w * L, to: 0, len: L }]; newLen = L; }
  else if (o.len === 'fold') {
    // pick, bar by bar (or beat by beat for short loops), whichever part of the long pad sits best on the other pad's chords,
    // preferring to carry on from the same part so phrases hang together
    newLen = L; const U = L % 16 === 0 ? 16 : 4, k = Math.max(1, Math.floor(N / L)), all = lanes.flatMap((l) => src.layers[l] || []);
    let prev = -1; report.picks = [];
    for (let j = 0; j < L / U; j++) {
      let best = 0, bestSc = -1e9;
      for (let w = 0; w < k; w++) {
        const from = S.st0 + w * L + j * U, evs = all.filter((e) => e.rel >= from && e.rel < from + U);
        const r = fitScore(evs, src, ref, (e) => j * U + (e.rel - from));
        let sc = r.sc + (r.n ? 0 : -1.5) + (w === prev ? 1.5 : 0);
        if (sc > bestSc) { bestSc = sc; best = w; }
      }
      prev = best; report.picks.push(best);
      parts.push({ from: S.st0 + best * L + j * U, to: j * U, len: U });
    }
  }
  // fitting the notes moves the catch into the other pad's key and scale (it sounds the same until notes are nudged)
  const notesOn = o.notes !== 'leave', key = notesOn ? ref.key : src.key, shiftKey = key - src.key, scalePcs = MODES[notesOn ? ref.scale : src.scale] || MODES.aeolian;
  const layers = {};
  for (const lane of lanes) {
    const out = [];
    for (const pt of parts) for (const e0 of src.layers[lane] || []) {
      if (e0.rel < pt.from || e0.rel >= pt.from + pt.len) continue;
      const e = JSON.parse(JSON.stringify(e0)); e.rel = pt.to + (e0.rel - pt.from);
      if (e.d != null) e.d = Math.max(1, Math.min(e.d, newLen - e.rel));
      if (!isDrum(e) && e.m != null) {
        e.m += shiftKey;
        if (notesOn) {
          report.notes++;
          const ch = refChordAt(ref, e.rel), before = e.m, pc = pcOf(e.m, key), strict = o.notes === 'strict';
          if (ch) {
            const strong = isStrong(e, strict), inScale = scalePcs.includes(pc), onChord = ch.tones.includes(pc);
            const clash = !onChord && ch.tones.some((t) => Math.min((pc - t + 12) % 12, (t - pc + 12) % 12) === 1);
            if (e.kind === 'pc' || e.kind === 'strum') {
              if (strict || !onChord || clash) e.m = nearestIn(e.m, [ch.root], key);
              if (e.ivs) e.ivs = e.ivs.map((iv) => (iv % 12 === 3 || iv % 12 === 4) ? iv - (iv % 12) + (ch.minor ? 3 : 4) : iv);
            } else if (e.kind === 'bass') {
              if (strong && (strict || !onChord || clash)) e.m = nearestIn(e.m, [ch.root, ch.fifth], key);
              else if (!inScale) e.m = nearestIn(e.m, scalePcs, key);
            } else if (strong && (strict || clash || !inScale)) e.m = nearestIn(e.m, ch.tones, key);
            else if (!inScale) e.m = nearestIn(e.m, scalePcs, key);
          } else if (!scalePcs.includes(pc)) e.m = nearestIn(e.m, scalePcs, key);
          if (e.m !== before) report.moved++;
        }
        if (o.oct && !isDrum(e)) e.m += 12 * o.oct;
      }
      out.push(e);
    }
    out.sort((a, b) => a.rel - b.rel);
    if (out.length) layers[lane] = out;
  }
  // smooth the loop's join: if the last melody note leaps far from the first, try it an octave closer
  for (const lane in layers) {
    const mel = layers[lane].filter((e) => !isDrum(e) && e.m != null && e.kind !== 'pad'); if (mel.length < 3) continue;
    const a = mel[0], z = mel[mel.length - 1];
    if (Math.abs(z.m - a.m) > 9) { const alt = z.m + (z.m > a.m ? -12 : 12); if (Math.abs(alt - a.m) < Math.abs(z.m - a.m)) z.m = alt; }
  }
  const bars = Math.max(1, Math.ceil(newLen / 16)), chords = [];
  for (let b = 0; b < bars; b++) {
    if (notesOn) { const s = R.st0 + ((b * 16) % R.len); chords.push(ref.chords[Math.floor(s / 16)] || ref.chords[0]); }
    else { const p = parts.find((pt) => b * 16 >= pt.to && b * 16 < pt.to + pt.len) || parts[0]; chords.push(src.chords[Math.floor((p.from + (b * 16 - p.to)) / 16)] || src.chords[0]); }
  }
  const c = Object.assign({}, JSON.parse(JSON.stringify(src)), {
    layers, keep: Object.fromEntries(Object.keys(layers).map((l) => [l, true])), bars, chords, key, scale: notesOn ? ref.scale : src.scale,
    loopStart: 0, loopLen: newLen, saved: false, made: Date.now(), fitFrom: src.id, fitTo: ref.id
  });
  return { clip: c, report };
}

// the reference pad's sound for a category (its own choice, else what it was caught with)
function refInst(refPad, ref, cat) {
  if (refPad.snd && refPad.snd[cat]) return refPad.snd[cat];
  for (const l of padLanes(refPad, ref)) for (const e of ref.layers[l]) if (eventCat(e) === cat) { const v = cat === 'drums' ? e.kit : cat === 'bass' ? e.style : e.inst; if (v) return v; }
  return null;
}
const FIT_TONE_KEYS = ['low', 'mid', 'high', 'tone', 'res'];
// reverb and echo aren't copied whole: copying a pad drowned in 100% reverb and echo onto a bass or pad made it hollow
// and washed out (and spread from pad to pad as fits were chained). The fitted pad meets the reference halfway, capped,
// and bass and drums stay nearly dry.
function fitSpace(own, ref, lane) { const cap = lane === 'bass' || lane === 'drums' ? 0.12 : 0.4; return Math.min(cap, ((own || 0) + (ref || 0)) / 2); }
function fitSound(i, o) {
  const P = PADS[i], pv = P.fitPreview, ref = clipById(PADS[FIT.ref].clipId), rp = PADS[FIT.ref];
  let fx = pv.fx ? Object.assign({}, pv.fx) : null, snd = pv.snd ? Object.assign({}, pv.snd) : null;
  if (o.tone) { fx = Object.assign(padFxDefault(), fx || {}); const rf = Object.assign(padFxDefault(), rp.fx || {}); for (const k of FIT_TONE_KEYS) fx[k] = rf[k]; const ln = P.lane || null; fx.reverb = fitSpace(fx.reverb, rf.reverb, ln); fx.delay = fitSpace(fx.delay, rf.delay, ln); }
  if (o.inst) for (const cat of sharedCats()) { const v = refInst(rp, ref, cat); if (v) snd = Object.assign(snd || {}, { [cat]: v }); }
  return { fx, snd };
}
function sharedCats() {
  const P = PADS[FIT.i], src = clipById(P.fitPreview ? P.fitPreview.clipId : P.clipId), rp = PADS[FIT.ref], ref = clipById(rp.clipId);
  if (!src || !ref) return [];
  const a = padSoundCats({ lane: P.lane }, src), b = padSoundCats(rp, ref); return a.filter((x) => b.includes(x));
}

// ---------- preview: the pad plays the fitted version while you decide; its saved settings stay the original's ----------
function fitStartPreview(i) {
  const P = PADS[i];
  if (!P.fitPreview) P.fitPreview = { clipId: P.clipId, fx: P.fx ? JSON.parse(JSON.stringify(P.fx)) : null, snd: P.snd ? JSON.parse(JSON.stringify(P.snd)) : null };
}
function fitApply() {
  const P = PADS[FIT.i], pv = P.fitPreview, src = clipById(pv.clipId), rp = PADS[FIT.ref], ref = rp && clipById(rp.clipId);
  if (!src || !ref) return;
  const { clip, report } = buildFit(src, { lane: P.lane, clipId: pv.clipId, keep: src.keep }, ref, rp, FIT.opt);
  FIT.report = report;
  let tmp = FIT.tempId && clipById(FIT.tempId);
  if (tmp) { const keepId = tmp.id; Object.keys(tmp).forEach((k) => delete tmp[k]); Object.assign(tmp, clip, { id: keepId }); }
  else { clip.id = 'fit' + Date.now() + Math.floor(Math.random() * 1000); clip.name = src.name + ' (fitting…)'; clips.push(clip); FIT.tempId = clip.id; tmp = clip; }
  tmp.name = src.name + ' (fitting…)';
  const snd = fitSound(FIT.i, FIT.opt);
  if (FIT.hearing === 'fitted') Object.assign(P, { clipId: tmp.id, fx: snd.fx, snd: snd.snd });
  else Object.assign(P, { clipId: pv.clipId, fx: pv.fx, snd: pv.snd });
  if (ac && G0) { try { padRig(FIT.i); applyPadFx(FIT.i); } catch (e) {} }
  padsDirty = true;
}
function fitEnd(keep, where) {
  const i = FIT.i, P = PADS[i]; if (i < 0 || !P || !P.fitPreview) { FIT.i = -1; return; }
  const pv = P.fitPreview, tmp = FIT.tempId && clipById(FIT.tempId), src = clipById(pv.clipId), ref = clipById(PADS[FIT.ref] ? PADS[FIT.ref].clipId : null);
  const snd = keep ? fitSound(i, FIT.opt) : null;
  delete P.fitPreview;
  Object.assign(P, { clipId: pv.clipId, fx: pv.fx, snd: pv.snd });
  if (keep && tmp && src) {
    tmp.name = src.name + ' (fits ' + (ref ? 'pad ' + (FIT.ref + 1) : 'another pad') + ')'; tmp.saved = true; tmp.fitOrig = { fx: pv.fx, snd: pv.snd };
    if (!src.saved) src.saved = true;
    if (where === 'free') {
      const j = PADS.findIndex((q, k) => k !== i && (!q.clipId || !clipById(q.clipId)));
      if (j < 0) { flash('The pad grid is full, so it went on pad ' + (i + 1) + ' instead'); where = 'here'; }
      else { Object.assign(PADS[j], { clipId: tmp.id, lane: P.lane, playing: false, queued: null, fx: snd.fx, snd: snd.snd }); flash('Fitted version is on pad ' + (j + 1) + '. Pad ' + (i + 1) + ' still has the original.'); }
    }
    if (where !== 'free') { const was = P.playing; Object.assign(P, { clipId: tmp.id, fx: snd.fx, snd: snd.snd }); P.playing = was; flash('Pad ' + (i + 1) + ' now plays the fitted version. The original is safe in Capture, and "Put the original back" is in this pad\'s options.'); }
    clips = clips.filter((c) => c !== tmp); clips.unshift(tmp);
  } else if (tmp) clips = clips.filter((c) => c !== tmp);
  FIT.tempId = null; FIT.i = -1; FIT.ref = -1;
  saveClips(); savePads(); padsDirty = true; renderShelf();
  if (ac && G0) { try { padRig(i); applyPadFx(i); } catch (e) {} }
}
// called from the pad sheet when a fitted pad's options are open
function putOriginalBack(i) {
  const P = PADS[i], c = clipById(P.clipId), o = c && c.fitFrom && clipById(c.fitFrom); if (!o) return false;
  Object.assign(P, { clipId: o.id, fx: c.fitOrig ? c.fitOrig.fx : P.fx, snd: c.fitOrig ? c.fitOrig.snd : P.snd });
  savePads(); padsDirty = true; if (ac && G0) { try { padRig(i); applyPadFx(i); } catch (e) {} }
  flash('Pad ' + (i + 1) + ' is back to "' + o.name + '". The fitted version is still in Capture.'); return true;
}

// ---------- the fitting sheet ----------
function defaultFitOpt(src, srcPad, ref) {
  const N = loopOf(src).len, L = loopOf(ref).len;
  return { len: N > L ? 'fold' : N < L && L % N ? 'repeat' : 'leave', notes: 'gentle', oct: 0, tone: true, inst: false };
}
function openFit(i) {
  if (FIT.i >= 0 && FIT.i !== i) fitEnd(false);
  FIT.i = i; FIT.hearing = 'fitted'; renderFit();
}
function fitChooseRef(r) {
  const i = FIT.i, P = PADS[i]; FIT.ref = r; fitStartPreview(i);
  const src = clipById(P.fitPreview.clipId), ref = clipById(PADS[r].clipId);
  FIT.opt = defaultFitOpt(src, P, ref); FIT.hearing = 'fitted'; fitApply(); renderFit();
}
function renderFit() {
  const i = FIT.i, P = PADS[i]; if (i < 0 || !P) return;
  const srcId = P.fitPreview ? P.fitPreview.clipId : P.clipId, src = clipById(srcId); if (!src) return;
  const sh = $('#padSheet'); sh.textContent = ''; sh.hidden = false; sheetPad = i; sh.classList.add('fitting');
  const mk = (into, label, fn, opts) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (opts && opts.cls ? ' ' + opts.cls : ''); b.textContent = label; if (opts && opts.on != null) b.setAttribute('aria-pressed', opts.on ? 'true' : 'false'); if (opts && opts.disabled) b.disabled = true; b.addEventListener('click', fn); into.appendChild(b); return b; };
  const row = (into) => { const d = document.createElement('div'); d.className = 'cbtns'; into.appendChild(d); return d; };
  const note = (into, txt) => { const n = document.createElement('p'); n.className = 'note'; n.textContent = txt; into.appendChild(n); return n; };
  const head = document.createElement('div'); head.className = 'sheethead';
  const h = document.createElement('h2'); h.textContent = 'Make pad ' + (i + 1) + ' fit another pad'; const sub = document.createElement('div'); sub.className = 'note'; sub.textContent = src.name + ' · ' + (P.lane ? LAYER_NAMES[P.lane] : 'all kept layers') + ' · ' + lenLabel(loopOf(src).len);
  const tt = document.createElement('div'); tt.append(h, sub); head.appendChild(tt);
  mk(head, 'Back', () => { fitEnd(false); sh.classList.remove('fitting'); openPadSheet(i); });
  sh.appendChild(head);
  // 1. pick the pad to fit to
  const h3 = (txt) => { const x = document.createElement('h3'); x.textContent = txt; sh.appendChild(x); };
  h3('Fit it to');
  const pr = row(sh); pr.classList.add('fitpads');
  PADS.forEach((q, k) => {
    const c = k !== i && q.clipId && clipById(q.clipId); if (!c) return;
    const b = mk(pr, (k + 1) + ' · ' + (q.lane ? LAYER_NAMES[q.lane] : c.name) + ' · ' + lenLabel(loopOf(c).len), () => fitChooseRef(k), { on: FIT.ref === k, cls: FIT.ref === k ? 'primary' : '' });
    b.title = c.name;
  });
  if (!pr.children.length) { note(sh, 'There are no other pads yet. Put something on another pad first.'); return; }
  if (FIT.ref < 0) { note(sh, 'Pick the pad this one should sit with. Nothing changes until you choose "Keep".'); return; }
  const rp = PADS[FIT.ref], ref = clipById(rp.clipId), o = FIT.opt, N = loopOf(src).len, L = loopOf(ref).len;
  const set = (k, v) => { o[k] = v; fitApply(); renderFit(); };
  // 2. length
  h3('Length');
  const lr = row(sh);
  if (N === L) note(sh, 'Both are ' + lenLabel(L) + ', so they already line up.');
  else if (N > L) {
    mk(lr, 'Fold into ' + lenLabel(L), () => set('len', 'fold'), { on: o.len === 'fold', cls: o.len === 'fold' ? 'primary' : '' });
    const k = Math.min(4, Math.floor(N / L));
    for (let w = 0; w < k; w++) { const a = w * L, txt = L % 16 ? 'Beats ' + (a / 4 + 1) + '–' + ((a + L) / 4) : 'Bars ' + (a / 16 + 1) + '–' + ((a + L) / 16); mk(lr, 'Use ' + txt.toLowerCase().replace(/^b/, 'b'), () => set('len', 'win' + w), { on: o.len === 'win' + w, cls: o.len === 'win' + w ? 'primary' : '' }); }
    mk(lr, 'Leave it ' + lenLabel(N), () => set('len', 'leave'), { on: o.len === 'leave', cls: o.len === 'leave' ? 'primary' : '' });
    const n = note(sh, o.len === 'fold' ? 'Fold: for each ' + (L % 16 ? 'beat' : 'bar') + ' of the ' + lenAdj(L) + ' loop, it keeps whichever part of your ' + lenAdj(N) + ' pad sits best on pad ' + (FIT.ref + 1) + '\'s chords, and stays with the same part where it can so phrases hang together.' : o.len === 'leave' ? 'Left at ' + lenLabel(N) + ': it plays across ' + (N / L) + ' of pad ' + (FIT.ref + 1) + '\'s loops.' : 'Uses just that part, as a ' + lenAdj(L) + ' loop.');
    if (o.len === 'fold' && FIT.report && FIT.report.picks) { const unit = L % 16 ? 'beat' : 'bar'; n.textContent += ' Picked: ' + FIT.report.picks.map((w, j) => unit + ' ' + (j + 1) + ' from part ' + (w + 1)).join(', ') + '.'; }
  } else {
    if (L % N) { mk(lr, 'Make it ' + lenLabel(L) + ' (repeat, then trim)', () => set('len', 'repeat'), { on: o.len === 'repeat', cls: o.len === 'repeat' ? 'primary' : '' }); mk(lr, 'Leave it ' + lenLabel(N), () => set('len', 'leave'), { on: o.len === 'leave', cls: o.len === 'leave' ? 'primary' : '' }); note(sh, lenLabel(N) + ' doesn\'t divide into ' + lenLabel(L) + ', so left alone it drifts against pad ' + (FIT.ref + 1) + '.'); }
    else note(sh, 'It\'s ' + lenLabel(N) + ', so it repeats ' + (L / N) + ' times under pad ' + (FIT.ref + 1) + '\'s ' + lenLabel(L) + '. That lines up already.');
  }
  // 3. notes
  const melodic = padLanes({ lane: P.lane }, src).some((l) => l !== 'drums');
  if (melodic) {
    h3('Notes');
    const nr = row(sh);
    mk(nr, 'Gently fit its chords', () => set('notes', 'gentle'), { on: o.notes === 'gentle', cls: o.notes === 'gentle' ? 'primary' : '' });
    mk(nr, 'Strictly fit its chords', () => set('notes', 'strict'), { on: o.notes === 'strict', cls: o.notes === 'strict' ? 'primary' : '' });
    mk(nr, 'Leave the notes', () => set('notes', 'leave'), { on: o.notes === 'leave', cls: o.notes === 'leave' ? 'primary' : '' });
    const chs = []; const R = loopOf(ref); for (let s = R.st0; s < R.st0 + R.len; s += 16) chs.push(ref.chords[Math.floor(s / 16)]);
    const ns = (k) => NOTE[(((k % 12) + 12) % 12)] + ' ' + (MODE_NAMES[ref.scale] || ref.scale);
    note(sh, (o.notes === 'leave' ? 'Notes untouched.' : (o.notes === 'gentle' ? 'Gently: moves notes that are out of key or a semitone off the chord, and lands strong notes on chord notes.' : 'Strictly: every strong note lands on a chord note, and the rest stay in key.') + (FIT.report ? ' ' + FIT.report.moved + ' of ' + FIT.report.notes + ' notes moved.' : '')) + ' Pad ' + (FIT.ref + 1) + ': ' + ns(ref.key) + ', chords ' + chs.join(' ') + '.');
    h3('Octave');
    const orow = row(sh);
    mk(orow, '▼ Octave down', () => set('oct', o.oct - 1), { disabled: o.oct <= -2 });
    const os = document.createElement('span'); os.className = 'note'; os.style.alignSelf = 'center'; os.textContent = o.oct ? (o.oct > 0 ? '+' : '') + o.oct + ' octave' + (Math.abs(o.oct) > 1 ? 's' : '') : 'as it is'; orow.appendChild(os);
    mk(orow, '▲ Octave up', () => set('oct', o.oct + 1), { disabled: o.oct >= 2 });
  }
  // 4. sound
  h3('Sound');
  const sr = row(sh);
  mk(sr, (o.tone ? '✓ ' : '') + 'Match its tone and space', () => set('tone', !o.tone), { on: o.tone, cls: o.tone ? 'primary' : '' });
  const cats = sharedCats(), insts = cats.map((c) => refInst(rp, ref, c)).filter(Boolean);
  if (insts.length) mk(sr, (o.inst ? '✓ ' : '') + 'Use its instrument (' + insts.join(', ') + ')', () => set('inst', !o.inst), { on: o.inst, cls: o.inst ? 'primary' : '' });
  note(sh, 'Tone and space copies pad ' + (FIT.ref + 1) + '\'s EQ, tone filter, resonance, reverb and echo. Volume and pan stay yours.');
  // 5. listen and decide
  h3('Listen');
  const lrw = row(sh);
  const both = P.playing && rp.playing;
  mk(lrw, both ? '■ Stop both' : '▶ Play both together', () => {
    if (both) { if (P.playing) togglePad(i); if (rp.playing) togglePad(FIT.ref); }
    else { if (!P.playing && P.queued !== 'on') togglePad(i); if (!rp.playing && rp.queued !== 'on') togglePad(FIT.ref); }
    setTimeout(renderFit, 60);
  }, { cls: both ? '' : 'hot' });
  mk(lrw, 'Hearing: fitted', () => { FIT.hearing = 'fitted'; fitApply(); renderFit(); }, { on: FIT.hearing === 'fitted', cls: FIT.hearing === 'fitted' ? 'primary' : '' });
  mk(lrw, 'Hearing: original', () => { FIT.hearing = 'original'; fitApply(); renderFit(); }, { on: FIT.hearing === 'original', cls: FIT.hearing === 'original' ? 'primary' : '' });
  h3('Keep it?');
  const kr = row(sh);
  mk(kr, 'Keep it on pad ' + (i + 1), () => { fitEnd(true, 'here'); sh.classList.remove('fitting'); openPadSheet(i); }, { cls: 'hot' });
  mk(kr, 'Put it on a free pad', () => { fitEnd(true, 'free'); sh.classList.remove('fitting'); closePadSheet(); });
  mk(kr, 'Cancel', () => { fitEnd(false); sh.classList.remove('fitting'); openPadSheet(i); });
  note(sh, 'Your original catch is never changed. The fitted version is saved as a new catch, and "Put the original back" appears in this pad\'s options.');
}

// a fitting that was still open when the page closed leaves nothing behind
{ const before = clips.length; clips = clips.filter((c) => !(String(c.id).startsWith('fit') && !c.saved)); if (clips.length !== before) saveClips(); }
