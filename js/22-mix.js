// 22-mix.js: Auto mix. Listens to every layer and every pad as it plays and rides their levels so the mix stays balanced:
// nothing overpowering, nothing lost. It also clears the low end for the bass and kick, makes room for the lead melody,
// and spreads parts across the stereo field. Presets set the character. Your mixer faders and pad volumes still count:
// auto mix balances around them, it doesn't undo them.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

const MIX_DEFAULT = { drums: 0.8, bass: 0.75, pad: 0.5, arp: 0.35, guitar: 0.55, lead: 0.7, rise: 0.7, acoustic: 0.7 };
const MIX_LANES = ['drums', 'bass', 'pad', 'arp', 'guitar', 'lead', 'rise', 'acoustic'];
// bal: where each layer sits (dB around the average). hp: low cut (Hz) so the bass and kick own the low end.
// pan: where it sits left/right. room: how far busy parts step back (dB) while the lead plays.
// bus: overall colour (low/high shelf dB, mid dip dB, trim dB) and glue (compressor threshold, ratio).
const MIX_PRESETS = {
  balanced: { name: 'Balanced', desc: 'Everything clear and even, lead a touch forward.', bal: { drums: 0, bass: -1, pad: -5, arp: -6, guitar: -3, lead: 1, rise: -3, acoustic: -2 }, hp: { pad: 150, arp: 220, guitar: 110, lead: 160, rise: 180, acoustic: 120 }, pan: { guitar: -0.3, acoustic: 0.3, arp: 0.2, rise: -0.15 }, room: 3, bus: { low: 0, high: 0, mid: 0, trim: 0, thr: -16, ratio: 4 } },
  lead: { name: 'Lead out front', desc: 'The melody leads; everything else makes space.', bal: { drums: -1, bass: -2, pad: -7, arp: -8, guitar: -5, lead: 3, rise: -5, acoustic: -4 }, hp: { pad: 180, arp: 250, guitar: 130, lead: 150, rise: 200, acoustic: 140 }, pan: { guitar: -0.35, acoustic: 0.35, arp: 0.3, rise: -0.25 }, room: 5, bus: { low: 0, high: 1, mid: 0, trim: 0, thr: -16, ratio: 4 } },
  heavy: { name: 'Heavy', desc: 'Big drums and guitars, solid bass, pads tucked away.', bal: { drums: 1, bass: 0, pad: -8, arp: -9, guitar: 0, lead: 0, rise: -4, acoustic: -3 }, hp: { pad: 200, arp: 250, guitar: 90, lead: 160, rise: 200, acoustic: 130 }, pan: { guitar: -0.2, acoustic: 0.4, arp: 0.35, rise: -0.3 }, room: 3, bus: { low: 2, high: 1.5, mid: -1, trim: -1, thr: -20, ratio: 5 } },
  club: { name: 'Club', desc: 'Kick and bass up front, bright top, tight and punchy.', bal: { drums: 2, bass: 1, pad: -6, arp: -4, guitar: -6, lead: -1, rise: -4, acoustic: -6 }, hp: { pad: 200, arp: 200, guitar: 150, lead: 180, rise: 220, acoustic: 160 }, pan: { guitar: -0.3, acoustic: 0.3, arp: 0.25, rise: -0.25 }, room: 3, bus: { low: 3, high: 2, mid: -1, trim: -1.5, thr: -18, ratio: 5 } },
  wide: { name: 'Wide and cinematic', desc: 'Pads and strings fill the room, parts spread wide.', bal: { drums: -2, bass: -1, pad: -2, arp: -5, guitar: -4, lead: 0, rise: -1, acoustic: -2 }, hp: { pad: 110, arp: 220, guitar: 120, lead: 150, rise: 160, acoustic: 120 }, pan: { guitar: -0.55, acoustic: 0.55, arp: 0.5, rise: -0.4 }, room: 2, bus: { low: 1, high: 1.5, mid: 0, trim: 0, thr: -14, ratio: 3 } },
  warm: { name: 'Warm and lo-fi', desc: 'Softer top, cosy and close, drums sit back.', bal: { drums: -2, bass: 0, pad: -4, arp: -6, guitar: -3, lead: 0, rise: -3, acoustic: -1 }, hp: { pad: 140, arp: 200, guitar: 110, lead: 150, rise: 170, acoustic: 110 }, pan: { guitar: -0.25, acoustic: 0.25, arp: 0.15, rise: -0.1 }, room: 2, bus: { low: 1.5, high: -4, mid: 0, trim: 0, thr: -14, ratio: 3 } },
  game: { name: 'Under the game', desc: 'Sits behind the action: quieter, with a gap in the middle so sound effects cut through.', bal: { drums: 0, bass: -1, pad: -4, arp: -6, guitar: -3, lead: -1, rise: -4, acoustic: -2 }, hp: { pad: 160, arp: 220, guitar: 120, lead: 170, rise: 190, acoustic: 130 }, pan: { guitar: -0.35, acoustic: 0.35, arp: 0.25, rise: -0.2 }, room: 3, bus: { low: 0, high: -1, mid: -4, trim: -6, thr: -16, ratio: 4 } },
  faders: { name: 'Just my faders', desc: 'Evens raw loudness, then your mixer faders decide the balance.', bal: { drums: 0, bass: 0, pad: 0, arp: 0, guitar: 0, lead: 0, rise: 0, acoustic: 0 }, hp: { pad: 120, arp: 160, guitar: 90, lead: 120, rise: 140, acoustic: 100 }, pan: {}, room: 0, bus: { low: 0, high: 0, mid: 0, trim: 0, thr: -16, ratio: 4 } }
};
const CARVE_LANES = ['pad', 'arp', 'guitar', 'rise', 'acoustic'];
st.automix = Object.assign({ on: true, preset: 'balanced', strength: 0.8, room: true, wide: true }, st.automix || {});   // defaults also in st (00-core.js), which restores them after a reload
if (!MIX_PRESETS[st.automix.preset]) st.automix.preset = 'balanced';

const AM = { G: null, lanes: {}, pads: new Map(), bus: null, timer: null, leadOn: false, buf: null };
const dbToLin = (d) => Math.pow(10, d / 20);
const linToDb = (x) => 20 * Math.log10(Math.max(1e-9, x));
// a loudness tap: K-weighting (as used for LUFS) so bass isn't over-counted and presence isn't under-counted
function amTap(src) {
  const hp = ac.createBiquadFilter(); hp.type = 'highpass'; hp.frequency.value = 60; hp.Q.value = 0.5;
  const sh = ac.createBiquadFilter(); sh.type = 'highshelf'; sh.frequency.value = 1500; sh.gain.value = 4;
  const an = ac.createAnalyser(); an.fftSize = 4096; an.smoothingTimeConstant = 0;
  src.connect(hp); hp.connect(sh); sh.connect(an);
  return { an, L: null, last: 0, g: 0 };
}
function amRead(tap) {
  if (!AM.buf || AM.buf.length !== tap.an.fftSize) AM.buf = new Float32Array(tap.an.fftSize);
  tap.an.getFloatTimeDomainData(AM.buf); let s = 0; for (let i = 0; i < AM.buf.length; i++) s += AM.buf[i] * AM.buf[i];
  const p = s / AM.buf.length, now = performance.now();
  if (p > 2e-6) { tap.L = tap.L == null || now - tap.last > 1500 ? p : tap.L * 0.82 + p * 0.18; tap.last = now; }   // ignore silence (below about −57 dB)
  return now - tap.last < 1200;
}

// ---------- wiring: one auto stage per layer, after its sound strip ----------
function mixAttach() {
  if (!G || !G.layStrip || AM.G === G) return;
  AM.G = G; AM.lanes = {}; AM.pads = new Map();
  for (const k of MIX_LANES) {
    const n = G.layStrip[k]; if (!n) continue;
    const a = { hp: ac.createBiquadFilter(), carve: ac.createBiquadFilter(), gain: ac.createGain(), pan: ac.createStereoPanner() };
    a.hp.type = 'highpass'; a.hp.Q.value = 0.6; a.hp.frequency.value = 10;
    a.carve.type = 'peaking'; a.carve.frequency.value = 2400; a.carve.Q.value = 0.8; a.carve.gain.value = 0;
    n.pan.disconnect(); n.pan.connect(a.hp); a.hp.connect(a.carve); a.carve.connect(a.gain); a.gain.connect(a.pan);
    a.pan.connect(G.bus); a.pan.connect(n.rev); a.pan.connect(n.del);
    a.tap = amTap(a.pan); AM.lanes[k] = a;
  }
  // the mix bus: overall colour and a trim, between the bus and the master tone
  const b = { low: ac.createBiquadFilter(), mid: ac.createBiquadFilter(), high: ac.createBiquadFilter(), trim: ac.createGain() };
  b.low.type = 'lowshelf'; b.low.frequency.value = 120; b.mid.type = 'peaking'; b.mid.frequency.value = 2500; b.mid.Q.value = 0.9; b.high.type = 'highshelf'; b.high.frequency.value = 5000;
  G.bus.disconnect(); G.bus.connect(b.low); b.low.connect(b.mid); b.mid.connect(b.high); b.high.connect(b.trim); b.trim.connect(G.tone);
  AM.bus = b;
  mixApplyPreset(true);
  if (!AM.timer) AM.timer = setInterval(mixTick, 100);
}
// pads: an auto gain inside each pad's strip, so two pads of the same kind sit evenly with each other
function mixPadStrip(i, key, n) {
  if (!key.startsWith('lay.')) return;
  const g = ac.createGain(); n.vol.disconnect(); n.vol.connect(g); g.connect(n.pan);
  const tap = amTap(g); tap.gain = g; tap.lane = key.slice(4); tap.pad = i; AM.pads.set(i + '|' + key, tap);
}
// pads without their own sound settings: a light route (a volume control and a level meter per layer, nothing else)
const LIGHT = new Map();
const LIGHT_LANE = { duck: 'bass', duckPad: 'pad', guitarIn: 'guitar' };
function lightRig(i) {
  let r = LIGHT.get(i); if (r && r.ac === ac) return r;
  r = { ac, n: {} };
  r.node = (key) => {
    if (r.n[key]) return r.n[key];
    const dest = key.startsWith('lay.') ? G0.lay[key.slice(4)] : G0[key], g = ac.createGain(); g.connect(dest);
    const an = ac.createAnalyser(); an.fftSize = 2048; an.smoothingTimeConstant = 0; g.connect(an);
    AM.pads.set('L' + i + '|' + key, { an, L: null, last: 0, g: 0, gain: g, lane: key.startsWith('lay.') ? key.slice(4) : LIGHT_LANE[key], pad: i, light: true });
    return (r.n[key] = g);
  };
  r.lay = {}; for (const k of Object.keys(G0.lay)) Object.defineProperty(r.lay, k, { get: () => r.node('lay.' + k) });
  LIGHT.set(i, r); return r;
}
function mixApplyPreset(quick) {
  if (!AM.G || AM.G !== G) return;
  const P = MIX_PRESETS[st.automix.preset], on = st.automix.on, t = ac.currentTime, tc = quick ? 0.02 : 0.25;
  for (const k in AM.lanes) {
    const a = AM.lanes[k];
    a.hp.frequency.setTargetAtTime(on && P.hp[k] ? P.hp[k] : 10, t, tc);
    a.pan.pan.setTargetAtTime(on && st.automix.wide ? (P.pan[k] || 0) : 0, t, tc);
    if (!on) { a.gain.gain.setTargetAtTime(1, t, tc); a.carve.gain.setTargetAtTime(0, t, tc); a.tap.g = 0; }
  }
  if (!on) for (const tap of AM.pads.values()) { tap.gain.gain.setTargetAtTime(1, t, tc); tap.g = 0; }
  const B = on ? P.bus : { low: 0, high: 0, mid: 0, trim: 0, thr: -16, ratio: 4 }, b = AM.bus;
  b.low.gain.setTargetAtTime(B.low, t, tc); b.mid.gain.setTargetAtTime(B.mid, t, tc); b.high.gain.setTargetAtTime(B.high, t, tc); b.trim.gain.setTargetAtTime(dbToLin(B.trim), t, tc);
  G.comp.threshold.setTargetAtTime(B.thr, t, tc); G.comp.ratio.setTargetAtTime(B.ratio, t, tc);
}

// ---------- the balancing loop (10 times a second) ----------
// For the parts that are playing, it works out where each should sit (the average, plus the preset's offset, plus your fader),
// and moves each one's gain toward that: about 2 dB a second for small drifts, quicker when something is far off,
// so a part that jumps in too loud is caught within a few seconds without audible pumping. Cuts go to 18 dB, boosts to 12.
function mixTick() {
  if (!AM.G || AM.G !== G || !ac) { if (G && G.layStrip && AM.G !== G) mixAttach(); return; }
  const on = st.automix.on, P = MIX_PRESETS[st.automix.preset], S = st.automix.strength, t = ac.currentTime, step = 0.2;   // at least 2 dB a second, faster when far off
  const active = [];
  for (const k in AM.lanes) { const a = AM.lanes[k]; a.active = amRead(a.tap); if (a.active && a.tap.L) active.push(k); }
  AM.leadOn = !!(AM.lanes.lead && AM.lanes.lead.active);
  const groups = {};
  for (const [id, tap] of AM.pads) {
    const rig = (tap.light ? LIGHT : RIGS).get(tap.pad); if (!rig || rig.ac !== ac) { AM.pads.delete(id); continue; }
    if (amRead(tap) && tap.L) (groups[tap.lane] = groups[tap.lane] || []).push(tap);
  }
  if (on) {
    // raw loudness = what we measure minus the gain we've already applied; offsets include your fader moves
    const off = (k) => (P.bal[k] || 0) + linToDb((st.mix[k] || 0.0001) / MIX_DEFAULT[k]) - (AM.leadOn && st.automix.room && CARVE_LANES.includes(k) ? P.room * 0.5 : 0);
    const raw = (k) => 10 * Math.log10(AM.lanes[k].tap.L) - AM.lanes[k].tap.g;
    let M = 0; for (const k of active) M += raw(k) - off(k); M /= Math.max(1, active.length);
    for (const k of active) {
      const a = AM.lanes[k], want = Math.max(-18, Math.min(12, (M + off(k) - raw(k)) * S)), err = want - a.tap.g, rate = step + Math.abs(err) * 0.04;
      a.tap.g += Math.max(-rate, Math.min(rate, err));
      a.gain.gain.setTargetAtTime(dbToLin(a.tap.g), t, 0.12);
    }
    // make room for the lead: a gentle dip around 2.4 kHz in the busy parts while the lead plays
    for (const k of CARVE_LANES) { const a = AM.lanes[k]; if (a) a.carve.gain.setTargetAtTime(st.automix.room && AM.leadOn ? -P.room : 0, t, 0.25); }
    // pads of the same kind: even them out with each other (your pad volumes still count)
    for (const lane in groups) {
      const g = groups[lane]; if (g.length < 2) continue;
      const poff = (tp) => linToDb(Math.max(0.0001, fxFor(tp.pad).vol));
      const praw = (tp) => 10 * Math.log10(tp.L) - tp.g;
      let m = 0; for (const tp of g) m += praw(tp) - poff(tp); m /= g.length;
      for (const tp of g) { const want = Math.max(-10, Math.min(8, (m + poff(tp) - praw(tp)) * S)), err = want - tp.g, rate = step + Math.abs(err) * 0.04; tp.g += Math.max(-rate, Math.min(rate, err)); tp.gain.gain.setTargetAtTime(dbToLin(tp.g), t, 0.12); }
    }
  }
  mixDirty = true;
}

// ---------- the Auto mix card (Band tab) and the quick row (Pads tab) ----------
let mixDirty = true, mixLast = 0;
function renderMix(force) {
  const now = performance.now(); if (!force && (!mixDirty || now - mixLast < 180)) return; mixDirty = false; mixLast = now;
  const A = st.automix, P = MIX_PRESETS[A.preset];
  for (const box of [$('#amCtl'), $('#amQuick')]) {
    if (!box) continue; const quick = box.id === 'amQuick';
    if (!box.dataset.built || box.dataset.built !== A.preset + A.on + A.room + A.wide + A.strength) {
      box.dataset.built = A.preset + A.on + A.room + A.wide + A.strength; box.textContent = '';
      const r1 = document.createElement('div'); r1.className = 'cbtns'; box.appendChild(r1);
      const tog = document.createElement('button'); tog.type = 'button'; tog.className = 'btn' + (A.on ? ' primary' : ''); tog.textContent = A.on ? 'Auto mix: on' : 'Auto mix: off'; tog.setAttribute('aria-pressed', A.on ? 'true' : 'false');
      tog.addEventListener('click', () => { A.on = !A.on; save(); mixApplyPreset(); renderMix(true); flash(A.on ? 'Auto mix on: ' + MIX_PRESETS[A.preset].name : 'Auto mix off: your faders only'); }); r1.appendChild(tog);
      const r2 = document.createElement('div'); r2.className = 'cbtns ampresets'; box.appendChild(r2);
      for (const k in MIX_PRESETS) {
        const b = document.createElement('button'); b.type = 'button'; b.className = 'btn' + (A.preset === k && A.on ? ' hot' : ''); b.textContent = MIX_PRESETS[k].name; b.title = MIX_PRESETS[k].desc; b.setAttribute('aria-pressed', A.preset === k ? 'true' : 'false');
        b.addEventListener('click', () => { A.preset = k; A.on = true; save(); mixApplyPreset(); renderMix(true); flash('Mix: ' + MIX_PRESETS[k].name + '. ' + MIX_PRESETS[k].desc); }); r2.appendChild(b);
      }
      const d = document.createElement('p'); d.className = 'note'; d.textContent = A.on ? P.name + ': ' + P.desc : 'Off: levels are exactly as your mixer and pad volumes set them.'; box.appendChild(d);
      if (!quick) {
        const r3 = document.createElement('div'); r3.className = 'row'; box.appendChild(r3);
        const rh = document.createElement('div'); rh.className = 'rh'; const l = document.createElement('label'); l.htmlFor = 'amStrength'; l.textContent = 'How firmly it evens things out'; const o = document.createElement('output'); o.textContent = Math.round(A.strength * 100) + '%'; rh.append(l, o);
        const inp = document.createElement('input'); inp.type = 'range'; inp.id = 'amStrength'; inp.min = 0; inp.max = 1; inp.step = 0.05; inp.value = A.strength;
        inp.addEventListener('input', () => { A.strength = +inp.value; o.textContent = Math.round(A.strength * 100) + '%'; save(); });
        inp.addEventListener('change', () => renderMix(true));
        r3.append(rh, inp);
        const r4 = document.createElement('div'); r4.className = 'cbtns'; box.appendChild(r4);
        const t1 = document.createElement('button'); t1.type = 'button'; t1.className = 'btn' + (A.room ? ' primary' : ''); t1.textContent = (A.room ? '✓ ' : '') + 'Make room for the lead'; t1.addEventListener('click', () => { A.room = !A.room; save(); renderMix(true); }); r4.appendChild(t1);
        const t2 = document.createElement('button'); t2.type = 'button'; t2.className = 'btn' + (A.wide ? ' primary' : ''); t2.textContent = (A.wide ? '✓ ' : '') + 'Spread parts left and right'; t2.addEventListener('click', () => { A.wide = !A.wide; save(); mixApplyPreset(); renderMix(true); }); r4.appendChild(t2);
        const mt = document.createElement('div'); mt.id = 'amMeters'; mt.className = 'ammeters'; box.appendChild(mt);
      }
    }
  }
  // meters: what each playing part is doing and how much auto mix is moving it
  const mt = $('#amMeters'); if (!mt) return;
  const rows = [];
  if (AM.G === G && G) {
    for (const k of MIX_LANES) { const a = AM.lanes[k]; if (!a || !a.active || !a.tap.L) continue; rows.push([MIXN[k] || k, 10 * Math.log10(a.tap.L), a.tap.g, k === 'lead' && AM.leadOn && A.room]); }
    for (const tap of AM.pads.values()) { if (!tap.L || performance.now() - tap.last > 1200) continue; const nm = typeof tap.pad === 'number' ? 'Pad ' + (tap.pad + 1) : 'Section part'; rows.push([nm + ' (' + (MIXN[tap.lane] || tap.lane) + ')', 10 * Math.log10(tap.L), tap.g, false, true]); }
  }
  mt.textContent = '';
  if (!rows.length) { const p = document.createElement('p'); p.className = 'note'; p.textContent = 'Play the band or some pads to see the levels here.'; mt.appendChild(p); return; }
  for (const [nm, db, g, lead, pad] of rows) {
    const r = document.createElement('div'); r.className = 'amrow' + (pad ? ' ampad' : '');
    const n = document.createElement('span'); n.className = 'amname'; n.textContent = nm + (lead ? ' ★' : '');
    const bar = document.createElement('span'); bar.className = 'ambar'; const fill = document.createElement('i'); fill.style.width = Math.max(2, Math.min(100, (db + 60) / 60 * 100)) + '%'; bar.appendChild(fill);
    const v = document.createElement('span'); v.className = 'amadj'; v.textContent = A.on ? (Math.abs(g) < 0.25 ? '±0 dB' : (g > 0 ? '+' : '−') + Math.abs(g).toFixed(1) + ' dB') : '';
    r.append(n, bar, v); mt.appendChild(r);
  }
}
setInterval(() => renderMix(false), 200);
renderMix(true);
if (G && G.layStrip) mixAttach();
