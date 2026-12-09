// 28-sends.js: two fixes found while chasing "the drum machine sounds hollow" (December 2026).
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.
//
// 1. Post-fader sends. Instruments send to the reverb, echo and gated reverb (G.verbIn, G.dlyIn, G.gateIn) straight
//    from the note, before the layer fader. So a layer turned to zero (or unticked) still left its reverb and gated-snare
//    tails behind: drums at zero sounded "hollow" instead of silent. Now every note from a pad, section, drum machine or
//    the band's drums sends through a per-layer send whose level follows the fader (and the tick box and solo).
// 2. Sliders and scrolling. On a phone, a finger swiping up or down the page over a slider grabbed it and moved it
//    (that's how the drums fader ended up at zero without anyone noticing). Now a mostly-vertical swipe that starts
//    on a slider scrolls the page and puts the slider back; drag sideways to move a slider.

// ---------- 1. post-fader sends
const SEND_KEYS = ['verbIn', 'dlyIn', 'gateIn'];
const LANE_SENDS = [];   // { g, k, base }
function sendLevel(k) { const d = (typeof MIX_DEFAULT !== 'undefined' && MIX_DEFAULT[k]) || 0.7; return Math.min(1.5, layerLevel(k) / d); }
function laneSend(base, k) {
  let x = LANE_SENDS.find((s) => s.base === base && s.k === k);
  if (!x) { const g = ac.createGain(); g.gain.value = sendLevel(k); g.connect(base); g._laneSend = true; x = { g, k, base }; LANE_SENDS.push(x); }
  return x.g;
}
function withLaneSends(k, fn) {
  if (PAD_CTX || !G || !ac || !k || !st.mix || !(k in st.mix)) return fn();   // pads have their own sends (29-padbus.js)
  const saved = {};
  for (const s of SEND_KEYS) { saved[s] = G[s]; if (G[s] && !G[s]._laneSend) G[s] = laneSend(G[s], k); }
  try { return fn(); } finally { Object.assign(G, saved); }
}
function updateLaneSends() {
  if (!ac) return; const t = ac.currentTime;
  for (let i = LANE_SENDS.length - 1; i >= 0; i--) { const x = LANE_SENDS[i]; if (x.g.context !== ac) { LANE_SENDS.splice(i, 1); continue; } x.g.gain.setTargetAtTime(sendLevel(x.k), t, 0.08); }
}
const scApplyMix0 = applyMix;
applyMix = function () { scApplyMix0(); updateLaneSends(); };
const scPlayClipEvent0 = playClipEvent;
playClipEvent = function (e, t, shift) { return withLaneSends(e && e.lane, () => scPlayClipEvent0(e, t, shift)); };
// the band's own drums (and anything else that calls the drum sounds directly)
{
  const k0 = kick, s0 = snare, h0 = hat, c0 = crash, t0 = tom;
  kick = function (t, v) { return withLaneSends('drums', () => k0(t, v)); };
  snare = function (t, v) { return withLaneSends('drums', () => s0(t, v)); };
  hat = function (t, v, open) { return withLaneSends('drums', () => h0(t, v, open)); };
  crash = function (t, v) { return withLaneSends('drums', () => c0(t, v)); };
  tom = function (t, m, v) { return withLaneSends('drums', () => t0(t, m, v)); };
}
// the band's other layers: each sound function belongs to one layer
{
  const p0 = padNote, b0 = bassNote, pc0 = powerChord, sm0 = strum;
  padNote = function (t, m, d, v) { return withLaneSends('pad', () => p0(t, m, d, v)); };
  bassNote = function (t, m, d, v) { return withLaneSends('bass', () => b0(t, m, d, v)); };
  powerChord = function (t, m, d, v, mute) { return withLaneSends('guitar', () => pc0(t, m, d, v, mute)); };
  strum = function (...a) { return withLaneSends('guitar', () => sm0(...a)); };
}
// say so when the drums can't be heard
const scDmStart0 = dmStart;
dmStart = function (verse) {
  const r = scDmStart0(verse);
  if (!st.mix.drums) setTimeout(() => flash('The Drums fader in the mixer (Band tab) is at zero, so the drum machine is silent. Turn it up to hear it.'), 900);
  else if (LAYER_OFF.drums) setTimeout(() => flash('Drums are unticked beside the Band graph, so the drum machine is silent.'), 900);
  return r;
};

// ---------- 2. sliders and scrolling
let SLD = null;
document.addEventListener('touchstart', (e) => {
  const r = e.target && e.target.closest && e.target.closest('input[type=range]');
  SLD = r && e.touches.length === 1 ? { r, v: r.value, x: e.touches[0].clientX, y: e.touches[0].clientY, decided: false, block: false } : null;
}, { passive: true, capture: true });
document.addEventListener('touchmove', (e) => {
  if (!SLD || SLD.decided || !e.touches.length) return;
  const dx = Math.abs(e.touches[0].clientX - SLD.x), dy = Math.abs(e.touches[0].clientY - SLD.y);
  if (dy > 8 && dy > dx) {   // a scroll, not a slide: put the slider back where it was
    SLD.decided = true; SLD.block = true;
    if (SLD.r.value !== SLD.v) { SLD.r.value = SLD.v; SLD.block = false; SLD.r.dispatchEvent(new Event('input', { bubbles: true })); SLD.r.dispatchEvent(new Event('change', { bubbles: true })); SLD.block = true; }
  } else if (dx > 8) SLD.decided = true;
}, { passive: true, capture: true });
const sldBlock = (e) => { if (SLD && SLD.block && e.target === SLD.r) { e.target.value = SLD.v; e.stopImmediatePropagation(); } };
document.addEventListener('input', sldBlock, true);
document.addEventListener('change', sldBlock, true);
document.addEventListener('touchend', () => { if (SLD && SLD.block) { const s = SLD; setTimeout(() => { if (SLD === s) SLD = null; }, 50); } else SLD = null; }, { passive: true, capture: true });
