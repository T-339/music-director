"""Song tab cell editing: pick blocks (one pad in one bar) by tapping, pick a whole row from its name, delete, add into
empty bars (the loop carries on), swap for another pad (same timing), make a bar a turnaround (and it plays), undo.
Run from the project folder: python3 tests/songedit.py"""
import os, sys, subprocess, time
from playwright.sync_api import sync_playwright
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); PORT = 8829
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
        if pg.evaluate("['bass','drums','lead'].every(k=>(musicDirector.clips[0].layers[k]||[]).length>3)"): break
        pg.wait_for_timeout(8500)
    pg.tap('#play'); pg.wait_for_timeout(500)
    for l in ['drums', 'bass', 'lead']: pg.evaluate(f"musicDirector.assignPad(musicDirector.clips[0],'{l}')")
    # a recorded section: 8 bars of drums and bass, lead in bars 1-4
    pg.evaluate("""()=>{const c=musicDirector.clips[0],sec=SONG.sections.A; sec.bars=[]; sec.takes=[0];
      for(let b=0;b<8;b++){ const bar=[]; for(const i of [0,1]) bar.push({pad:i,fx:null,snd:null,clipId:c.id,lane:PADS[i].lane,off:(b*16)%64}); if(b<4) bar.push({pad:2,fx:null,snd:null,clipId:c.id,lane:'lead',off:(b*16)%64}); sec.bars.push(bar);}
      snapshotBars(sec,sec.bars); SONG.order=['A']; saveSong(); songDirty=true;}""")
    pg.tap('.tabbar >> text=Song'); pg.wait_for_timeout(500)
    cv = pg.locator('#songCv'); cv.evaluate("e=>e.scrollIntoView({block:'center'})"); pg.wait_for_timeout(200)
    box = cv.bounding_box(); cell = lambda bb, i: (box['x'] + bb * 34 + 17, box['y'] + 22 + i * 26 + 13)
    rows = pg.evaluate("songRows(curSec().bars).map(r=>r[1].lane)"); print('rows', rows)
    ri = {l: rows.index(l) for l in rows}
    tap = lambda bb, i: (pg.mouse.click(*cell(bb, i)), pg.wait_for_timeout(150))
    # pick bass in bars 3 and 4, delete
    tap(2, ri['bass']); tap(3, ri['bass'])
    check('Picked: 2 blocks' in pg.inner_text('#cellCtl'), 'tapping two bass blocks picks them')
    pg.click('#cellCtl >> text=/^Delete/'); pg.wait_for_timeout(200)
    has = lambda bb, lane: pg.evaluate(f"curSec().bars[{bb}].some(x=>x.lane==='{lane}')")
    check(not has(2, 'bass') and not has(3, 'bass') and has(1, 'bass') and has(4, 'bass') and has(2, 'drums'), 'delete takes out just those two blocks')
    # undo
    pg.click('#cellCtl >> text=Undo'); pg.wait_for_timeout(200)
    check(has(2, 'bass') and has(3, 'bass'), 'undo puts them back')
    # add the lead into empty bars 5 and 6: its loop carries on
    tap(4, ri['lead']); tap(5, ri['lead'])
    check('2 empty' in pg.inner_text('#cellCtl'), 'empty spots can be picked too')
    pg.click('#cellCtl >> text=/^Add the pad/'); pg.wait_for_timeout(200)
    offs = pg.evaluate("[4,5].map(b=>curSec().bars[b].find(x=>x.lane==='lead').off)")
    check(offs == [0, 16], 'the lead is added to bars 5 and 6, carrying on its loop (offsets %s)' % offs)
    # pick the whole drums row from its name and swap it for the bass pad
    pg.locator('#songKey span').nth(ri['drums']).click(); pg.wait_for_timeout(200)
    check('Picked: 8 blocks' in pg.inner_text('#cellCtl'), 'tapping a name picks its whole row')
    pg.select_option('#cellCtl select', '1'); pg.wait_for_timeout(200)
    sw = pg.evaluate("curSec().bars.map(bar=>bar.filter(x=>x.lane==='bass').length)")
    check(all(n == 2 for n in sw) and pg.evaluate("curSec().bars.every(bar=>!bar.some(x=>x.lane==='drums'))"), 'swap: every drums block is now the bass pad')
    pg.click('#cellCtl >> text=Undo'); pg.wait_for_timeout(200)
    # turnaround in bar 8 for bass, and it plays the walk-up
    rows = pg.evaluate("songRows(curSec().bars).map(r=>r[1].lane)"); ri = {l: rows.index(l) for l in rows}
    tap(7, ri['bass']); pg.click('#cellCtl >> text=Make a turnaround'); pg.wait_for_timeout(200)
    check(pg.evaluate("curSec().bars[7].find(x=>x.lane==='bass').turn===true"), 'bar 8 of the bass is marked as a turnaround')
    pg.evaluate("playList(curSec().bars.map((_,b)=>({sec:'A',bar:b})).slice(6), false, 'section')")
    pg.wait_for_function("!SP.on", timeout=20000); pg.wait_for_timeout(300)
    walk = pg.evaluate("""()=>{const x=curSec().bars[7].find(x=>x.lane==='bass'),c=secClip(curSec(),x.clipId); const f=c.layers.bass.filter(e=>e.kind==='bass').sort((a,b)=>a.rel-b.rel)[0].m+st.key-c.key; const want=[f-5,f-3,f-2,f-1]; const ns=notes.filter(n=>n.lane==='bass').map(n=>Math.round(n.m)); let k=0; for(const m of ns){ if(m===want[k]) k++; if(k===4) return true;} return false;}""")
    check(walk, 'and plays the turnaround walk-up')
    pg.screenshot(path='/tmp/songedit.png', full_page=False)
    check(not errs, 'no errors: %s' % errs[:3]); b.close()
srv.terminate(); print('PASS' if not fails else 'FAIL'); sys.exit(1 if fails else 0)
