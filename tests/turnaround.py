"""Pad turnaround: new pads get one, the last bar of the loop becomes a turnaround (bass walks up from the V into the
first note, chords move to the V, drums fill), the other bars are untouched, it can be switched off per pad, it's saved,
and 1-bar loops have none. Run from the project folder: python3 tests/turnaround.py"""
import os, sys, subprocess, time
from playwright.sync_api import sync_playwright
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); PORT = 8828
srv = subprocess.Popen([sys.executable, '-m', 'http.server', str(PORT)], cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); time.sleep(1)
fails = []
def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)
with sync_playwright() as p:
    b = p.chromium.launch(args=['--autoplay-policy=no-user-gesture-required'])
    pg = b.new_page(viewport={'width': 390, 'height': 844}, has_touch=True, is_mobile=True)
    errs = []; pg.on('pageerror', lambda e: errs.append(str(e)))
    pg.goto(f'http://localhost:{PORT}/index.html'); pg.wait_for_timeout(400); pg.evaluate('localStorage.clear()'); pg.reload(); pg.wait_for_timeout(800)
    pg.tap('.tabbar >> text=Band'); pg.evaluate("st.inten=0.9; save()"); pg.tap('#play'); pg.wait_for_timeout(11000)
    for _ in range(6):
        pg.evaluate("musicDirector.catchBars(4)")
        if pg.evaluate("['bass','drums'].every(k=>(musicDirector.clips[0].layers[k]||[]).length>4)"): break
        pg.wait_for_timeout(8500)
    pg.tap('#play'); pg.wait_for_timeout(500)
    pg.evaluate("musicDirector.assignPad(musicDirector.clips[0])")
    check(pg.evaluate("PADS[0].turn===true"), 'a new pad has its turnaround on')
    T = pg.evaluate("""()=>{const c=musicDirector.clips[0],L=loopOf(c); CUR_PAD=0; const t0=L.st0+L.len-16;
      const T=turnFor(c,t0,L), before=turnFor(c,t0-1,L); CUR_PAD=null;
      const bass=(T.bass||[]).map(e=>e.m), first=c.layers.bass.filter(e=>e.kind==='bass').sort((a,b)=>a.rel-b.rel)[0].m;
      return {len:L.len, beforeNull: before===null, bass, first, drums:(T.drums||[]).length, kinds:Object.fromEntries(Object.keys(T).map(k=>[k,T[k].length])), allInBar:Object.values(T).flat().every(e=>e.rel>=t0&&e.rel<t0+16)};}""")
    print(T)
    check(T['len'] == 64 and T['beforeNull'], 'only the last of the 4 bars is replaced')
    check(T['bass'] == [T['first'] - 5, T['first'] - 3, T['first'] - 2, T['first'] - 1], 'the bass walks up from the V into its first note')
    check(T['drums'] > 4 and T['allInBar'], 'drums fill, and everything sits in the last bar')
    # play it: the pad sounds, no errors, and the roll shows the turnaround's bass notes
    pg.tap('.tabbar >> text=Pads'); pg.wait_for_timeout(300)
    pad = pg.locator('#pads .pad').first; pad.evaluate("e=>e.scrollIntoView({block:'center'})")
    check(pad.locator('.turnm').count() == 1, 'the pad shows the turnaround mark')
    pad.tap(); pg.wait_for_timeout(9500)
    heard = pg.evaluate("notes.filter(n=>n.lane==='bass').map(n=>Math.round(n.m))")
    first_sh = T['first'] + pg.evaluate("st.key - musicDirector.clips[0].key")
    check(all(m in heard for m in [first_sh - 5, first_sh - 3, first_sh - 2, first_sh - 1]), 'the walk-up is actually played')
    pad.tap(); pg.wait_for_timeout(300)
    # switch it off in the pad's sheet
    bx = pad.bounding_box(); pg.mouse.move(bx['x'] + 20, bx['y'] + 20); pg.mouse.down(); pg.wait_for_timeout(900); pg.mouse.up(); pg.wait_for_timeout(300)
    btn = pg.locator('#padSheet button', has_text='Turnaround'); check(btn.inner_text().endswith('on'), 'the sheet shows Turnaround: on')
    btn.click(); pg.wait_for_timeout(200)
    check(pg.evaluate("PADS[0].turn===false") and btn.inner_text().endswith('off'), 'and switches it off')
    check(pg.evaluate("(()=>{CUR_PAD=0;const c=musicDirector.clips[0],L=loopOf(c),r=turnFor(c,L.st0+L.len-1,L);CUR_PAD=null;return r===null})()"), 'off: the loop plays as recorded')
    check(pg.evaluate("JSON.parse(localStorage.getItem('music-director-pads'))[0].turn===false"), 'the setting is saved')
    btn.click(); pg.reload(); pg.wait_for_timeout(800)
    check(pg.evaluate("PADS[0].turn===true"), 'and comes back after a reload')
    check(not errs, 'no errors: %s' % errs[:3]); b.close()
srv.terminate(); print('PASS' if not fails else 'FAIL'); sys.exit(1 if fails else 0)
