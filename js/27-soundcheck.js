// 27-soundcheck.js: "Sound check" on the Pads tab: a live readout of everything that shapes the sound, so two copies
// (for example the Claude app and a browser) can be compared side by side when one sounds wrong.
// Part of the Shmup Music Director. Read HANDOVER.md first. All files share one global scope and load in number order.
const SC = { timer: null };
function scText() {
  const r = (x, n) => (x == null || isNaN(x) ? '-' : (+x).toFixed(n == null ? 2 : n));
  const L = [];
  L.push('ua ' + navigator.userAgent.replace(/Mozilla\/5.0 |\(KHTML, like Gecko\) /g, '').slice(0, 150));
  if (ac) L.push('audio ' + ac.state + ' ' + ac.sampleRate + 'Hz base ' + r(ac.baseLatency, 3) + ' out ' + r(ac.outputLatency, 3) + ' ch ' + ac.destination.channelCount + '/' + ac.destination.maxChannelCount + ' t ' + r(ac.currentTime, 1));
  else L.push('audio not started');
  L.push('health ' + (HEALTH.speed == null ? '-' : HEALTH.speed + '%') + ' late ' + HEALTH.late + ' lateTotal ' + LATE_STEPS + ' voices ' + voicesAlive() + '/' + voiceCap() + ' skips ' + VOICE_SKIPS + ' rescues ' + GUARD.rescues);
  L.push('lite ' + st.lite + ' bpm ' + st.bpm + ' key ' + st.key + ' kit ' + st.drumKit + ' gate ' + st.gate + ' brain ' + brainOn() + ' playing ' + playing + ' band ' + state.bandOn);
  L.push('DR ' + JSON.stringify({ style: DR.style, kit: DR.kit }) + ' drumKit() ' + drumKit() + ' DM ' + JSON.stringify({ on: DM.on, verse: DM.verse, part: DM.cur && DM.cur.part }));
  L.push('mix ' + JSON.stringify(st.mix));
  L.push('fx ' + JSON.stringify(st.fx));
  L.push('layFx ' + JSON.stringify(st.layFx || {}));
  L.push('automix ' + JSON.stringify(st.automix));
  L.push('off ' + JSON.stringify(LAYER_OFF) + ' solo ' + soloLayer + ' trackOn ' + st.trackOn);
  if (G) {
    L.push('bus ' + r(G.bus.gain.value) + ' tone ' + (G.tone && G.tone.frequency ? r(G.tone.frequency.value, 0) : '-') + ' comp ' + r(G.comp.threshold.value, 1) + '/' + r(G.comp.ratio.value, 1) + ' reduct ' + r(G.comp.reduction, 1));
    L.push('lay gains ' + Object.keys(G.lay).map((k) => k + ':' + r(G.lay[k].gain.value)).join(' '));
    if (typeof AM !== 'undefined' && AM.lanes) L.push('auto ' + Object.keys(AM.lanes).map((k) => k + ':' + r(AM.lanes[k].tap.g, 1) + (AM.lanes[k].tap.L ? '@' + r(10 * Math.log10(AM.lanes[k].tap.L), 0) : '')).join(' '));
    if (typeof AM !== 'undefined' && AM.bus) L.push('busEq ' + r(AM.bus.low.gain.value, 1) + '/' + r(AM.bus.mid.gain.value, 1) + '/' + r(AM.bus.high.gain.value, 1) + ' trim ' + r(AM.bus.trim.gain.value));
    const ds = G.layStrip && G.layStrip.drums;
    if (ds) L.push('drumStrip eq ' + r(ds.low.gain.value, 1) + '/' + r(ds.mid.gain.value, 1) + '/' + r(ds.high.gain.value, 1) + ' tone ' + r(ds.tone.frequency.value, 0) + ' drv ' + ds.drvAmt + ' pan ' + r(ds.pan.pan.value) + ' rev ' + r(ds.rev.gain.value) + ' del ' + r(ds.del.gain.value));
  }
  L.push('pads ' + PADS.filter((p) => p.clipId).length + ' playing ' + PADS.filter((p) => p.playing).length + ' rigs ' + RIGS.size + ' light ' + (typeof LIGHT !== 'undefined' ? LIGHT.size : '-'));
  L.push('keys ' + Object.keys(localStorage).filter((k) => k.startsWith('music-director')).map((k) => k.replace('music-director', 'md') + ':' + localStorage.getItem(k).length).join(' '));
  return L.join('\n');
}
function scShow() { const el = $('#sndCheck'); if (!el.hidden) el.textContent = scText(); }
$('#sndCheckBtn').addEventListener('click', () => {
  const el = $('#sndCheck'); el.hidden = !el.hidden; $('#sndCheckBtn').textContent = el.hidden ? 'Sound check' : 'Hide sound check';
  clearInterval(SC.timer); if (!el.hidden) { scShow(); SC.timer = setInterval(scShow, 1000); }
});
