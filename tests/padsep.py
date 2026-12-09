"""Pads, sections and the drum machine are separate from the band: band faders, tick boxes, layer sound settings and
effect settings don't change how they sound; the Pads volume does. Run from the project folder: python3 tests/padsep.py"""
import os, sys, subprocess, time
from playwright.sync_api import sync_playwright
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); PORT = 8825
srv = subprocess.Popen([sys.executable, '-m', 'http.server', str(PORT)], cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); time.sleep(1)
fails = []
def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)
# render the same pad loop offline-ish: measure 2 loops of output, level and low/high balance
OUT = """(ms)=>new Promise(r=>{const A=musicDirector.ac,a=A.createAnalyser();a.fftSize=4096;musicDirector.G.lim.connect(a);const d=new Float32Array(4096),f=new Float32Array(2048);let s=0,c=0,n=0,lo=0,hi=0;const bw=A.sampleRate/4096;
const iv=setInterval(()=>{a.getFloatTimeDomainData(d);for(const x of d){s+=x*x;c++}a.getFloatFrequencyData(f);for(let i=1;i<2048;i++){const p=Math.pow(10,f[i]/10);if(i*bw<300)lo+=p;else if(i*bw>3000)hi+=p}if(++n>ms/50){clearInterval(iv);r([+(10*Math.log10(s/c+1e-12)).toFixed(1),+(10*Math.log10(lo/(hi+1e-20))).toFixed(1)])}},50)})"""
BREAK = """()=>{for(const k in st.mix){st.mix[k]=0.05;LAYER_OFF[k]=true}
 st.layFx={drums:{low:-15,high:12,tone:0.2,drive:1,reverb:1},bass:{low:-15,drive:1},lead:{tone:0.1,drive:1},guitar:{tone:0.1},arp:{high:-15},pad:{low:-15}};
 st.fx={reverb:1,delay:1,feedback:0.95,drive:1,sidechain:1,width:1,warmth:1}; st.gate=false; st.automix.on=false;
 applyMix(); applyFx(); for(const k of SOUND_LANES) applyLayFx(k); save();}"""
with sync_playwright() as p:
    b = p.chromium.launch(args=['--autoplay-policy=no-user-gesture-required'])
    pg = b.new_page(viewport={'width': 390, 'height': 844}, has_touch=True, is_mobile=True)
    errs = []; pg.on('pageerror', lambda e: errs.append(str(e)))
    pg.goto(f'http://localhost:{PORT}/index.html'); pg.wait_for_timeout(400); pg.evaluate('localStorage.clear()'); pg.reload(); pg.wait_for_timeout(800)
    pg.tap('.tabbar >> text=Band'); pg.evaluate("st.inten=0.9; st.automix.on=false; save()"); pg.tap('#play'); pg.wait_for_timeout(11000)
    for _ in range(6):
        pg.evaluate("musicDirector.catchBars(2)")
        if pg.evaluate("(musicDirector.clips[0].layers.drums||[]).length>8 && (musicDirector.clips[0].layers.bass||[]).length>4"): break
        pg.wait_for_timeout(8500)
    pg.tap('#play'); pg.wait_for_timeout(1500)
    pg.evaluate("musicDirector.assignPad(musicDirector.clips[0])"); pg.tap('.tabbar >> text=Pads'); pg.wait_for_timeout(300)
    pad = lambda: pg.locator('#pads .pad').first
    pad().evaluate("e=>e.scrollIntoView({block:'center'})"); pad().tap(); pg.wait_for_timeout(2500)
    before = pg.evaluate(OUT, 4000); print('pad before', before)
    pg.evaluate(BREAK); pg.wait_for_timeout(2500)
    after = pg.evaluate(OUT, 4000); print('pad after wrecking the band settings', after)
    check(abs(after[0] - before[0]) < 1.5 and abs(after[1] - before[1]) < 3, 'the pad sounds the same after every band setting is changed (%s vs %s)' % (after, before))
    pg.evaluate("st.padVol=0; applyPadVol()"); pg.wait_for_timeout(3500)
    z = pg.evaluate(OUT, 2500); check(z[0] < -80, 'Pads volume at zero silences the pads (%.1f dB)' % z[0])
    pg.evaluate("st.padVol=1; applyPadVol()"); pad().tap(); pg.wait_for_timeout(3000)
    # the drum machine too
    pg.locator('#dmCard >> text=Start drums').tap(); pg.wait_for_timeout(8000)
    dm = pg.evaluate(OUT, 3000); check(dm[0] > -40, 'the drum machine plays at full strength with the band faders down (%.1f dB)' % dm[0])
    pg.evaluate("localStorage.clear()")
    check(not errs, 'no errors: %s' % errs[:3]); b.close()
srv.terminate(); print('PASS' if not fails else 'FAIL'); sys.exit(1 if fails else 0)
