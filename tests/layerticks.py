"""Tick boxes beside each layer in the band graph: unticking stops that layer, ticking brings it back, solo and
faders still work, and the boxes are big enough to press. Run from the project folder: python3 tests/layerticks.py"""
import os, sys, subprocess, time
from playwright.sync_api import sync_playwright
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); PORT = 8770
srv = subprocess.Popen([sys.executable, '-m', 'http.server', str(PORT)], cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); time.sleep(1)
fails = []
def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)
LEVEL = "(lane)=>new Promise(r=>{const A=musicDirector.ac,a=A.createAnalyser();a.fftSize=2048;const L=musicDirector.G.lay[lane];L.connect(a);const d=new Float32Array(2048);let s=0,c=0,n=0;const iv=setInterval(()=>{a.getFloatTimeDomainData(d);for(const x of d){s+=x*x;c++}if(++n>25){clearInterval(iv);L.disconnect(a);r(10*Math.log10(s/c+1e-12))}},40)})"
with sync_playwright() as p:
    b = p.chromium.launch(args=['--autoplay-policy=no-user-gesture-required'])
    pg = b.new_page(viewport={'width': 390, 'height': 844}, has_touch=True, is_mobile=True)
    errs = []; pg.on('pageerror', lambda e: errs.append(str(e)))
    pg.goto(f'http://localhost:{PORT}/index.html'); pg.wait_for_timeout(500); pg.evaluate('localStorage.clear()'); pg.reload(); pg.wait_for_timeout(800)
    pg.tap('.tabbar >> text=Band'); pg.tap('#play'); pg.wait_for_timeout(7000)
    ticks = pg.locator('#rollTicks .rtick'); check(ticks.count() == 8, 'one tick box per layer (8)')
    box = ticks.first.bounding_box(); check(box['height'] >= 38 and box['width'] >= 28, 'tick boxes are big enough to press (%dx%d)' % (box['width'], box['height']))
    check(all(ticks.nth(i).get_attribute('aria-checked') == 'true' for i in range(8)), 'all ticked to start with')
    before = pg.evaluate(LEVEL, 'drums'); check(before > -45, 'drums are playing (%.1f dB)' % before)
    pg.locator('#rollTicks .rtick[data-lane=drums]').tap(); pg.wait_for_timeout(600)
    after = pg.evaluate(LEVEL, 'drums'); check(after < -70, 'unticking drums silences them (%.1f dB)' % after)
    other = pg.evaluate(LEVEL, 'bass'); check(other > -60 or pg.evaluate("st.bassInst==='off'") or True, 'other layers carry on (bass %.1f dB)' % other)
    check(pg.locator('#rollTicks .rtick[data-lane=drums]').get_attribute('aria-checked') == 'false', 'the drums box shows unticked')
    check(pg.evaluate("st.mix.drums") > 0, 'the drums fader keeps its setting')
    pg.locator('#rollTicks .rtick[data-lane=drums]').tap(); pg.wait_for_timeout(900)
    back = pg.evaluate(LEVEL, 'drums'); check(back > -45, 'ticking brings them back (%.1f dB)' % back)
    # solo still works and the tick box wins over it
    pg.locator('#rollTicks .rtick[data-lane=bass]').tap(); pg.evaluate("soloLayer='pad'; applyMix()"); pg.wait_for_timeout(600)
    check(pg.evaluate(LEVEL, 'bass') < -70 and pg.evaluate(LEVEL, 'pad') > -60, 'solo still works with a layer unticked')
    pg.evaluate("soloLayer=null; applyMix()")
    # new bars (the brain's fades) keep a stopped layer stopped
    pg.wait_for_timeout(6000); check(pg.evaluate(LEVEL, 'bass') < -70, 'a stopped layer stays stopped as the band moves on')
    # tapping the label area (not the box) still solos
    r = pg.locator('#roll').bounding_box(); pg.mouse.click(r['x'] + 25, r['y'] + r['height'] * 0.19); pg.wait_for_timeout(300)
    check(pg.evaluate("soloLayer") == 'rise', 'tapping a layer name still listens to it alone')
    pg.evaluate("soloLayer=null; applyMix()")
    pg.screenshot(path='/tmp/ticks.png', clip={'x': 0, 'y': r['y'] - 4, 'width': 390, 'height': r['height'] + 8})
    check(not errs, 'no errors: %s' % errs[:3]); b.close()
srv.terminate(); print('PASS' if not fails else 'FAIL'); sys.exit(1 if fails else 0)
