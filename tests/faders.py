"""A layer at zero (or unticked) is truly silent, reverb and gated-snare tails included; faders at their usual level
sound the same as before; a vertical swipe over a slider scrolls and leaves the slider alone, a sideways drag moves it.
Run from the project folder: python3 tests/faders.py"""
import os, sys, subprocess, time
from playwright.sync_api import sync_playwright
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); PORT = 8823
srv = subprocess.Popen([sys.executable, '-m', 'http.server', str(PORT)], cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); time.sleep(1)
fails = []
def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)
OUT = "(ms)=>new Promise(r=>{const A=musicDirector.ac,a=A.createAnalyser();a.fftSize=2048;musicDirector.G.lim.connect(a);const d=new Float32Array(2048);let s=0,c=0,n=0;const iv=setInterval(()=>{a.getFloatTimeDomainData(d);for(const x of d){s+=x*x;c++}if(++n>ms/50){clearInterval(iv);r(10*Math.log10(s/c+1e-12))}},50)})"
with sync_playwright() as p:
    b = p.chromium.launch(args=['--autoplay-policy=no-user-gesture-required'])
    pg = b.new_page(viewport={'width': 390, 'height': 844}, has_touch=True, is_mobile=True)
    errs = []; pg.on('pageerror', lambda e: errs.append(str(e)))
    pg.goto(f'http://localhost:{PORT}/index.html'); pg.wait_for_timeout(400); pg.evaluate('localStorage.clear()'); pg.reload(); pg.wait_for_timeout(800)
    pg.tap('.tabbar >> text=Pads'); pg.evaluate("DR.style='synthwave'; saveSong(); st.gate=true")
    pg.locator('#dmCard >> text=Start drums').tap(); pg.wait_for_timeout(9000)
    on = pg.evaluate(OUT, 3000); check(on > -40, 'drum machine plays (%.1f dB)' % on)
    pg.evaluate("st.mix.drums=0; applyMix()"); pg.wait_for_timeout(3500)
    zero = pg.evaluate(OUT, 3000); check(zero < -80, 'drums fader at zero: silent, tails included (%.1f dB)' % zero)
    pg.evaluate("st.mix.drums=0.8; applyMix()"); pg.wait_for_timeout(1500)
    back = pg.evaluate(OUT, 3000); check(abs(back - on) < 3, 'back to normal at the usual level (%.1f vs %.1f dB)' % (back, on))
    pg.evaluate("LAYER_OFF.drums=true; applyMix()"); pg.wait_for_timeout(3500)
    off = pg.evaluate(OUT, 3000); check(off < -80, 'drums unticked: silent too (%.1f dB)' % off)
    pg.evaluate("LAYER_OFF.drums=false; applyMix(); st.mix.drums=0; dmStop && dmStop()"); pg.wait_for_timeout(300)
    pg.locator('#dmCard >> text=Start drums').tap(); pg.wait_for_timeout(1400)
    check('fader' in (pg.evaluate("(document.querySelector('.toast')||document.querySelector('#toast')||{}).textContent") or '').lower() or pg.evaluate("[...document.querySelectorAll('*')].some(e=>e.childElementCount===0&&/Drums fader/.test(e.textContent))"), 'starting the drum machine with the drums fader at zero says so')
    pg.evaluate("st.mix.drums=0.8; applyMix(); save()")
    # slider vs scroll, with real touch events through CDP
    pg.tap('.tabbar >> text=Band'); pg.wait_for_timeout(300)
    sl = pg.locator('#mx_drums'); sl.evaluate("e=>e.scrollIntoView({block:'center'})"); pg.wait_for_timeout(200)
    bx = sl.bounding_box(); cdp = pg.context.new_cdp_session(pg)
    def touch(points, step=12):
        cdp.send('Input.dispatchTouchEvent', {'type': 'touchStart', 'touchPoints': [{'x': points[0][0], 'y': points[0][1]}]})
        for (x, y) in points[1:]:
            cdp.send('Input.dispatchTouchEvent', {'type': 'touchMove', 'touchPoints': [{'x': x, 'y': y}]}); pg.wait_for_timeout(16)
        cdp.send('Input.dispatchTouchEvent', {'type': 'touchEnd', 'touchPoints': []}); pg.wait_for_timeout(300)
    x0, y0 = bx['x'] + bx['width'] * 0.1, bx['y'] + bx['height'] / 2
    touch([(x0, y0)] + [(x0, y0 - k * 15) for k in range(1, 15)])
    check(abs(pg.evaluate("st.mix.drums") - 0.8) < 0.001, 'a swipe up the page over the drums slider leaves it at 80%% (now %s)' % pg.evaluate("st.mix.drums"))
    sl.evaluate("e=>e.scrollIntoView({block:'center'})"); pg.wait_for_timeout(300); bx = sl.bounding_box(); y0 = bx['y'] + bx['height'] / 2   # the swipe scrolled the page
    xs = bx['x'] + bx['width'] * 0.8
    touch([(xs, y0)] + [(xs - k * 12, y0) for k in range(1, 15)])
    v = pg.evaluate("st.mix.drums"); check(v < 0.7, 'a sideways drag still moves it (now %s)' % v)
    pg.evaluate("st.mix.drums=0; applyMix()"); pg.wait_for_timeout(200)
    check(not errs, 'no errors: %s' % errs[:3]); b.close()
srv.terminate(); print('PASS' if not fails else 'FAIL'); sys.exit(1 if fails else 0)
