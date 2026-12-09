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
    check(pg.evaluate("PADS[0].turn==='end'"), 'a new pad has its turnaround set to "when it ends"')
    # every loop: the last bar of each loop is the turnaround
    pg.evaluate("PADS[0].turn='every'")
    T = pg.evaluate("""()=>{const c=musicDirector.clips[0],L=loopOf(c); CUR_PAD=0; const t0=L.st0+L.len-16;
      const U=turnFor(c,t0,L,1000), before=turnFor(c,t0-1,L,999); CUR_PAD=null; const T=U.T;
      const first=c.layers.bass.filter(e=>e.kind==='bass').sort((a,b)=>a.rel-b.rel)[0].m;
      return {len:L.len, beforeNull: before===null, bass:(T.bass||[]).map(e=>e.m), first, drums:(T.drums||[]).length, allInBar:Object.values(T).flat().every(e=>e.rel>=t0&&e.rel<t0+16)};}""")
    check(T['len'] == 64 and T['beforeNull'], 'every loop: only the last of the 4 bars is replaced')
    check(T['bass'] == [T['first'] - 5, T['first'] - 3, T['first'] - 2, T['first'] - 1], 'the bass walks up from the V into its first note')
    check(T['drums'] > 4 and T['allInBar'], 'drums fill, and everything sits in the last bar')
    pg.evaluate("PADS[0].turn='end'")
    # when it ends: plays as recorded while looping; stop it and the final bar is the turnaround
    pg.tap('.tabbar >> text=Pads'); pg.wait_for_timeout(300)
    pad = pg.locator('#pads .pad').first; pad.evaluate("e=>e.scrollIntoView({block:'center'})")
    check(pad.locator('.turnm').inner_text() == '↩', 'the pad shows the turnaround mark')
    walk = lambda: pg.evaluate("(()=>{const f=musicDirector.clips[0].layers.bass.filter(e=>e.kind==='bass').sort((a,b)=>a.rel-b.rel)[0].m+st.key-musicDirector.clips[0].key; return [f-5,f-3,f-2,f-1]})()")
    heardWalk = lambda since: pg.evaluate("(w)=>{const ns=notes.filter(n=>n.lane==='bass'&&n.t>=%f).map(n=>Math.round(n.m)); let k=0; for(const m of ns){ if(m===w[k]) k++; if(k===4) return true;} return false;}" % since, walk())
    pad.tap(); pg.wait_for_timeout(500)
    t_start = pg.evaluate("musicDirector.ac.currentTime")
    pg.wait_for_function("PADS[0].playing && absStep()>=PADS[0].start+70", timeout=30000)   # into its second pass
    check(not heardWalk(t_start), 'while it loops, no turnaround (plays as recorded)')
    # ask it to stop early in a loop: the loop's own last bar becomes the turnaround
    pg.wait_for_function("(absStep()-PADS[0].start)%64>=4 && (absStep()-PADS[0].start)%64<20", timeout=30000)
    t_stop = pg.evaluate("musicDirector.ac.currentTime"); pad.tap()
    at = pg.evaluate("[PADS[0].at, PADS[0].start]"); check((at[0] - at[1]) % 64 == 0, 'stopping early: it ends at the end of its loop')
    pg.wait_for_function("!PADS[0].playing", timeout=30000); pg.wait_for_timeout(400)
    check(heardWalk(t_stop), 'and its last bar is the turnaround')
    # stop it while it's already in the last bar: one extra bar for the turnaround
    pad.tap(); pg.wait_for_function("PADS[0].playing", timeout=30000)
    pg.wait_for_function("(absStep()-PADS[0].start)%64>=50 && (absStep()-PADS[0].start)%64<56", timeout=40000)
    t_stop = pg.evaluate("musicDirector.ac.currentTime"); pad.tap()
    at = pg.evaluate("[PADS[0].at, PADS[0].start]"); check((at[0] - at[1]) % 64 == 16, 'stopping in the last bar: it plays one more bar')
    pg.wait_for_function("!PADS[0].playing", timeout=30000); pg.wait_for_timeout(400)
    check(heardWalk(t_stop), 'and that bar is the turnaround')
    # the switch in the sheet: when it ends -> every loop -> off -> when it ends
    bx = pad.bounding_box(); pg.mouse.move(bx['x'] + 20, bx['y'] + 20); pg.mouse.down(); pg.wait_for_timeout(900); pg.mouse.up(); pg.wait_for_timeout(300)
    btn = pg.locator('#padSheet button', has_text='Turnaround'); seen = [btn.inner_text()]
    for _ in range(3): btn.click(); pg.wait_for_timeout(150); seen.append(btn.inner_text())
    print(seen)
    check(seen[0].endswith('when it ends') and seen[1].endswith('every loop') and seen[2].endswith('off') and seen[3].endswith('when it ends'), 'the switch goes: when it ends, every loop, off')
    btn.click(); btn.click()   # off
    check(pg.evaluate("JSON.parse(localStorage.getItem('music-director-pads'))[0].turn===false"), 'the setting is saved')
    btn.click(); pg.reload(); pg.wait_for_timeout(800)
    check(pg.evaluate("PADS[0].turn==='end'"), 'and comes back after a reload')
    check(not errs, 'no errors: %s' % errs[:3]); b.close()
srv.terminate(); print('PASS' if not fails else 'FAIL'); sys.exit(1 if fails else 0)
