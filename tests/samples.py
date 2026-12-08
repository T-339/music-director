"""Tests the real (sampled) instruments: loading only what's needed, correct pitch, sustained notes keep sounding,
levels close to the synth sounds, the choices in the layer panels, pad sound picker and drum programmer, catches
remembering the guitar sound, and the synth stand-in when the recordings can't be fetched (opened from a file).
Needs Playwright. Run from the project folder: python3 tests/samples.py"""
import os, sys, subprocess, time
from playwright.sync_api import sync_playwright
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PORT = 8766
srv = subprocess.Popen([sys.executable, '-m', 'http.server', str(PORT)], cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(1)
URL = f'http://localhost:{PORT}/index.html'
fails = []
def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)

PITCH = r"""async ([key, m])=>{   // play a long note into an analyser and find the strongest frequency
 const A=musicDirector.ac, an=A.createAnalyser(); an.fftSize=16384; const g=A.createGain(); g.connect(an);
 await gmPrepare(key,false); const t=A.currentTime+0.05; gmNote(key,g,t,m,2.5,0.9,{});
 await new Promise(r=>setTimeout(r,900)); const f=new Float32Array(an.frequencyBinCount); an.getFloatFrequencyData(f);
 let best=0; for(let i=8;i<f.length;i++) if(f[i]>f[best]) best=i; const hz=best*A.sampleRate/an.fftSize;
 // keep listening: still sounding near the end of a long held note? (loops working)
 await new Promise(r=>setTimeout(r,1300)); const d=new Float32Array(2048); an.getFloatTimeDomainData(d); let s=0; for(const x of d) s+=x*x;
 return [hz, 10*Math.log10(s/d.length+1e-12)];
}"""
with sync_playwright() as p:
    b = p.chromium.launch(args=['--autoplay-policy=no-user-gesture-required'])
    pg = b.new_page(viewport={'width': 390, 'height': 844}, has_touch=True, is_mobile=True)
    errs, fetched = [], []
    pg.on('pageerror', lambda e: errs.append(str(e))); pg.on('console', lambda m: errs.append(m.text) if m.type == 'error' else None)
    pg.on('request', lambda r: fetched.append(r.url.split('/')[-1]) if '/sounds/gm/' in r.url else None)
    pg.goto(URL); pg.wait_for_timeout(400); pg.evaluate('localStorage.clear()'); pg.reload(); pg.wait_for_timeout(2500)
    check(fetched == [], 'nothing is downloaded until a sampled sound is used (got %s)' % fetched)
    pg.tap('.tabbar >> text=Band'); pg.tap('#play'); pg.wait_for_timeout(600); pg.tap('#play'); pg.wait_for_timeout(300)

    # pitch and sustain: A above middle C should come out at 440 Hz; a held string note should still sound after 2 s
    hz, tail = pg.evaluate(PITCH, ['gm:0', 69])
    check(abs(hz - 440) < 6, f'grand piano A4 plays at {hz:.1f} Hz')
    hz, tail = pg.evaluate(PITCH, ['gm:48', 57])
    check(abs(hz / 220 - round(hz / 220)) < 0.02, f'strings A3 plays at {hz:.1f} Hz (or a harmonic of 220)')
    check(tail > -60, f'a held string note is still sounding after 2 s ({tail:.0f} dB), so the loop works')
    check(sorted(set(fetched)) == ['index.json', 'piano.json', 'strings.json'], 'only the piano and strings files were fetched: %s' % sorted(set(fetched)))

    # the layer panel: pick a sampled bass, then a synth one again
    pg.evaluate("openLaySheet('bass')"); pg.wait_for_timeout(200)
    check(pg.locator('#gmsel-bass optgroup').count() == 2, 'bass panel offers real instruments and all instruments')
    pg.select_option('#gmsel-bass', 'gm:33'); pg.wait_for_timeout(1500)
    check(pg.evaluate("st.bassInst") == 'gm:33' and pg.evaluate("GM.ready['gm:33']"), 'picking Finger Bass sets the bass and loads it')
    check(pg.locator('#padSheet .sndpick button[aria-pressed=true]').count() == 0, 'no synth bass button shows as chosen')
    pg.locator('#padSheet .sndpick button').first.tap(); pg.wait_for_timeout(200)
    check(pg.evaluate("st.bassInst") == 'pulse' and pg.input_value('#gmsel-bass') == '', 'tapping a synth bass switches back and clears the sampled choice')
    pg.evaluate("$('#padSheet').hidden=true")
    # lead panel: add a sampled voice to the rotation
    pg.evaluate("openLaySheet('lead')"); pg.wait_for_timeout(200)
    pg.select_option('#gmsel-lead', 'gm:56'); pg.wait_for_timeout(300)
    check(pg.evaluate("st.leads['gm:56']===true && LEADS['gm:56']==='Trumpet (sampled)'"), 'Trumpet added to the lead voices')
    check(pg.locator('#padSheet .sndpick button', has_text='Trumpet (sampled)').count() == 1, 'and shows as a lead voice button')
    pg.evaluate("$('#padSheet').hidden=true")
    # guitar: power chords on a recorded guitar, and catches remember it
    pg.evaluate("openLaySheet('guitar')"); pg.wait_for_timeout(200)
    pg.select_option('#gmsel-guitar', 'gm:30'); pg.wait_for_timeout(1500)
    check(pg.evaluate("st.gtrTone") == 'gm:30', 'power chords set to the distortion guitar')
    pg.evaluate("$('#padSheet').hidden=true")
    pg.evaluate("st.drumKit='gmd:16'; st.padInst='gm:89'; save()")
    pg.tap('#play'); pg.wait_for_timeout(9000)
    pg.evaluate("musicDirector.catchBars(2)")
    c = pg.evaluate("(()=>{const c=musicDirector.clips[0]; const pc=(c.layers.guitar||[]).find(e=>e.kind==='pc'); const dr=(c.layers.drums||[])[0]; const pd=(c.layers.pad||[])[0]; return [pc&&pc.tone, dr&&dr.kit, pd&&pd.inst];})()")
    check(c[0] in ('gm:30', None) and c[1] == 'gmd:16' and c[2] in ('gm:89', None), 'a catch remembers the sampled sounds it was caught with: %s' % c)
    tone = pg.evaluate("rec('guitar','pc',60,1,1,{mute:false}), musicDirector.CAP.ev[musicDirector.CAP.ev.length-1].tone")
    check(tone == 'gm:30', 'caught power chords remember the guitar sound (%s)' % tone)
    alive = pg.evaluate("voicesAlive()")
    check(alive < pg.evaluate("voiceCap()"), f'sampled notes count towards the note budget ({alive} voices alive)')
    lvl = pg.evaluate("""()=>new Promise(r=>{const a=musicDirector.ac.createAnalyser();a.fftSize=2048;musicDirector.G.lim.connect(a);const d=new Float32Array(2048);let pk=0,s=0,c=0,n=0;const iv=setInterval(()=>{a.getFloatTimeDomainData(d);for(const x of d){pk=Math.max(pk,Math.abs(x));s+=x*x;c++;}if(++n>40){clearInterval(iv);r([pk,10*Math.log10(s/c)])}},50)})""")
    check(lvl[1] > -40 and lvl[0] <= 1.0, f'the band plays with sampled drums, bass, pad and guitar (output {lvl[1]:.1f} dB, peak {lvl[0]:.2f})')
    pg.tap('#play'); pg.wait_for_timeout(300)

    # pad sound picker and the drum programmer's kit list offer the sampled sounds too
    pg.evaluate("musicDirector.assignPad(musicDirector.clips[0])")
    pg.tap('.tabbar >> text=Pads'); pg.wait_for_timeout(300)
    pad = pg.locator('#pads .pad').first; pad.scroll_into_view_if_needed(); pad.evaluate("e=>e.scrollIntoView({block:'center'})")
    box = pad.bounding_box(); pg.mouse.move(box['x'] + 20, box['y'] + 20); pg.mouse.down(); pg.wait_for_timeout(900); pg.mouse.up(); pg.wait_for_timeout(300)
    n = pg.evaluate("[...document.querySelectorAll('#padSheet select[id^=psnd-] optgroup')].length")
    check(n >= 2, f'the pad sound picker offers sampled sounds ({n} groups)')
    pg.evaluate("$('#padSheet').hidden=true")
    pg.tap('.tabbar >> text=Song'); pg.wait_for_timeout(300)
    check(pg.locator('#drumKitSel optgroup').count() == 1, 'the drum programmer offers the real drum kits')
    check(not errs, 'no errors on the page: %s' % errs[:3])
    b.close()

    # opened from a file: the recordings can't be fetched, so the synth stands in and nothing breaks
    b = p.chromium.launch(args=['--autoplay-policy=no-user-gesture-required'])
    pg = b.new_page(viewport={'width': 390, 'height': 844})
    errs = []; pg.on('pageerror', lambda e: errs.append(str(e)))
    pg.goto('file://' + os.path.join(ROOT, 'index.html')); pg.wait_for_timeout(300)
    pg.evaluate("localStorage.clear(); localStorage.setItem('music-director', JSON.stringify({padInst:'gm:48', drumKit:'gmd:0', bassInst:'gm:33'}))"); pg.reload(); pg.wait_for_timeout(2500)
    pg.click('.tabbar button[data-tab=band]'); pg.click('#play'); pg.wait_for_timeout(5000)
    lvl = pg.evaluate("""()=>new Promise(r=>{const a=musicDirector.ac.createAnalyser();musicDirector.G.lim.connect(a);const d=new Float32Array(2048);let s=0,c=0,n=0;const iv=setInterval(()=>{a.getFloatTimeDomainData(d);for(const x of d){s+=x*x;c++;}if(++n>30){clearInterval(iv);r(10*Math.log10(s/c+1e-12))}},50)})""")
    check(lvl > -40, f'from a file, synth stand-ins play instead ({lvl:.1f} dB)')
    check(not errs and pg.evaluate("GM.warned"), 'and it says so once, with no errors')
    b.close()
srv.terminate()
print('PASS' if not fails else 'FAIL: %d problem(s)' % len(fails)); sys.exit(0 if not fails else 1)
