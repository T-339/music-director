// 00-core.js: Shared helpers, scales and saved settings (st). Everything else builds on these.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

const $ = (s) => document.querySelector(s);
const NOTE = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const MODES = { aeolian: [0, 2, 3, 5, 7, 8, 10], harmonic: [0, 2, 3, 5, 7, 8, 11], phrygian: [0, 1, 3, 5, 7, 8, 10], dorian: [0, 2, 3, 5, 7, 9, 10], mixolydian: [0, 2, 4, 5, 7, 9, 10], ionian: [0, 2, 4, 5, 7, 9, 11] };
const MODE_NAMES = { aeolian: 'minor', harmonic: 'harmonic minor', phrygian: 'phrygian', dorian: 'dorian', mixolydian: 'mixolydian', ionian: 'major' };
const HARM = [0, 2, 3, 5, 7, 8, 11];
// chord loops in scale degrees (0 = i); 'H' borrows the major V from harmonic minor. First one is the Flow track's journey.
const PROGS = [
  [0, 0, 6, 6, 5, 0, 3, '4H'], [0, 0, 5, 5, 2, 2, 6, 6], [0, 6, 5, 6, 0, 6, 5, '4H'], [5, 5, 6, 6, 0, 0, 0, 0],
  [0, 0, 3, 3, 5, 5, '4H', '4H'], [0, 5, 3, 6, 0, 5, 3, 6], [3, 3, 0, 0, 5, 5, 6, 6]
];
const LEADS = { synth: 'Saw synth lead', guitar: 'Overdriven guitar', square: 'Square lead', brass: 'Synth brass', pluck: 'Acoustic pluck', bell: 'Glass bell' };
const st = {
  mode: 'reactive', meter: 30, danger: 0.3, nerf: false, autoplay: false, gameFx: true, launchQ: 'loop', recLoops: 1, lite: !!(window.matchMedia && matchMedia('(pointer: coarse)').matches), steady: false, steadyV: 2, inten: 0.5,
  evo: 16, acFreq: 0.25, progEvo: 0.4, leads: { synth: true, guitar: true, square: false, brass: true, pluck: false, bell: false },
  rhythmInst: 'chug', bassInst: 'pulse', padInst: 'saw', drumKit: 'gated', arpInst: 'square', acInst: 'pluck', gtrTone: '', layFx: {}, brain: true, feel: { groove: 'laid', swing: 0.12, human: 0.6, fills: 0.5 },
  key: 8, scale: 'aeolian', bpm: 118, gate: true,
  mix: { drums: 0.8, bass: 0.75, pad: 0.5, arp: 0.35, guitar: 0.55, lead: 0.7, rise: 0.7, acoustic: 0.7 },
  fx: { reverb: 0.35, delay: 0.25, feedback: 0.35, drive: 0.6, sidechain: 0.6, width: 0.6, warmth: 0.5 },
  trackVol: 0.85, trackOn: true,
  // these three must be listed here, or the loader below drops them when the app reloads
  padVol: 1, turnNew: true,   // Pads volume (29-padbus.js); new pads get a turnaround (09-pads.js, 30-turnaround.js)
  automix: { on: true, preset: 'balanced', strength: 0.8, room: true, wide: true }   // auto mix (22-mix.js)
};
// only names st already has are read back; objects are merged into st's defaults, so a setting added later gets its default
try { const s = JSON.parse(localStorage.getItem('music-director') || '{}'); for (const k in s) if (k in st && typeof s[k] === typeof st[k]) st[k] = (typeof s[k] === 'object') ? Object.assign(st[k], s[k]) : s[k]; } catch (e) {}
if (st.steadyV !== 2) { st.steady = false; st.steadyV = 2; }   // steady sound briefly defaulted to on (Dec 2026) and made things worse
const save = () => { try { localStorage.setItem('music-director', JSON.stringify(st)); } catch (e) {} };
const mtof = (m) => 440 * Math.pow(2, (m - 69) / 12);
const rnd = (a, b) => a + Math.random() * (b - a);
const pick = (a) => a[Math.floor(Math.random() * a.length)];
const clamp = (v, a, b) => Math.max(a, Math.min(b, v));

