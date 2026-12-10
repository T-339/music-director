// 19-start.js: Tabs, top bar buttons, and start-up. Files 20 onwards load after it; the screen loop waits for them.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.

// ---------------------------------------------------------------- tabs: one screen at a time, thumbs on the bar at the bottom
let curTab = 'band', newCatches = 0; const tabScroll = {};
function showTab(t) {
  tabScroll[curTab] = scrollY; curTab = t;
  for (const el of document.querySelectorAll('.tab')) el.hidden = el.id !== 'tab-' + t;
  for (const b of document.querySelectorAll('.tabbar button')) { if (b.dataset.tab === t) b.setAttribute('aria-current', 'page'); else b.removeAttribute('aria-current'); }
  try { localStorage.setItem('music-director-tab', t); } catch (e) {}
  if (t === 'pads' && ED.where !== 'pads') { $('#editor').hidden = true; }
  if (t === 'capture') { placeEditor('capture'); if (ED.clip) $('#editor').hidden = false; newCatches = 0; $('#capBadge').hidden = true; if (!ED.clip && clips.length) openEditor(clips[0], null, true); else if (ED.clip) requestAnimationFrame(() => { drawEditor(); renderStepArea(); }); }
  songDirty = true; padsDirty = true; renderShelf(); if (t === 'band') renderInspire();
  requestAnimationFrame(() => scrollTo(0, tabScroll[t] || 0));
}
for (const b of document.querySelectorAll('.tabbar button')) b.addEventListener('click', () => showTab(b.dataset.tab));
function statusText() {
  if (!playing) return REC.on ? '● Recording, waiting' : 'Stopped';
  const parts = [];
  if (REC.on) parts.push('● REC into ' + REC.sec);
  if (state.bandOn) parts.push(INS.on ? 'Band (learning your ' + (INS.src === 'song' ? 'song' : 'section ' + INS.src) + ')' : 'Band');
  if (live.clip) parts.push('Loop: ' + live.clip.name);
  const np = PADS.filter((p) => p.playing).length; if (np) parts.push(np + ' pad' + (np > 1 ? 's' : ''));
  if (SP.on) parts.push(SP.what === 'song' ? 'Song' : 'Section ' + SONG.cur);
  if (typeof DM !== 'undefined' && DM.on) parts.push('Drums');
  if (!parts.length) return 'Ready' + (typeof healthText === 'function' ? healthText() : '');
  parts.push('bar ' + (state.bar + 1));
  return parts.join(' · ') + (typeof healthText === 'function' ? healthText() : '');
}
let lastStatus = '';
function syncTop() { const t = statusText(); if (t !== lastStatus) { $('#status').textContent = t; lastStatus = t; } $('#topCatch').hidden = !(playing && state.bandOn); }
$('#feedBand').addEventListener('click', () => { INS.src = 'song'; saveINS(); showTab('band'); startInspire(); });
$('#feedSec').addEventListener('click', () => { INS.src = SONG.cur; saveINS(); showTab('band'); startInspire(); });
$('#stopAll').addEventListener('click', () => { if (REC.on) stopRecording(); stopSong(); bandWanted = false; state.bandOn = false; if (playing) stopMusic(); padsDirty = true; renderEdTools(); flash('Everything stopped'); });
$('#topCatch').addEventListener('click', () => catchBars(4));
// the top button is the band's own switch; catches and pads keep the clock running without it
function bandSounding() { return playing && state.bandOn; }
$('#play').addEventListener('click', () => {
  if (bandSounding()) { bandWanted = false; state.bandOn = false; if (!live.clip && !PADS.some((p) => p.playing || p.queued)) stopMusic(); }
  else { bandWanted = true; state.bandOn = true; if (!playing) startMusic(); }
  padsDirty = true; syncBandBtn();
});
function syncBandBtn() { const b = $('#play'), t = bandSounding() ? 'Stop the band' : 'Start the band'; if (b.textContent !== t) b.textContent = t; const g = $('#gamefx'), on = st.gameFx !== false; g.setAttribute('aria-pressed', String(on)); g.textContent = on ? 'Game effects on' : 'Game effects off'; }
$('#gamefx').addEventListener('click', () => { st.gameFx = st.gameFx === false; if (!st.gameFx) { st.autoplay = false; $('#autoplay').checked = false; st.nerf = false; if (st.meter > 100) st.meter = 90; syncGameUi(); } save(); syncBandBtn(); flash(st.gameFx ? 'Game effects back on' : 'Game effects off: no beam, drone or muffling'); });
$('#beam').addEventListener('click', () => { if (playing) fireBeam(); });
$('#melt').addEventListener('click', () => { if (playing) meltdown(); });
$('#newmel').addEventListener('click', () => { if (playing) swapVoices(); });
$('#acoustic').addEventListener('click', () => { if (playing) startAcoustic(); });
syncGameUi(); syncKeyUi();
try { migrateSections(); } catch (e) {}
{ let t0 = 'band'; try { t0 = localStorage.getItem('music-director-tab') || 'band'; } catch (e) {} if (!['band', 'capture', 'pads', 'song'].includes(t0)) t0 = 'band'; showTab(t0); }
window.musicDirector = { conductBar, humanT, humanV, layersAt, get voices() { return voices; }, LEADS, INS, buildModel, startInspire, stopInspire, KB, SK, liveFxOn, skOverrides, showTab, get curTab() { return curTab; }, addAtCursor, rephaseClock, SONG, REC, SP, startRecording, stopRecording, playList, songList, stopSong, live, edPlayPos, livePos, st, state, voices, CAP, PADS, ED, openEditor, assignPad, togglePad, drawEditor, edHit, edGeom, get clips() { return clips; }, catchBars, launchClip, stopClip, start: startMusic, stop: stopMusic, fireBeam, meltdown, analyseTrack, get ac() { return ac; }, get G() { return G; }, notes };
// Start the screen loop once every file has run. Files 20 onwards load after this one, and a phone can draw a frame
// while it fetches them: the Song tab then used DRUM_STYLES (24-drums.js) before it existed, and stopped half drawn.
// DOMContentLoaded comes after every script tag in the page has run.
if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', () => requestAnimationFrame(frame)); else requestAnimationFrame(frame);
