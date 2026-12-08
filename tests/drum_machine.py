"""Tests the live drum machine: start with intro, fill now, switch verse (with a fill), ending then stop, the band's drums
standing aside, pads joining in time, recording a section with the drums (fills included) and playing it back.
Needs Playwright. Run from the project folder: python3 tests/drum_machine.py"""
import os, sys
from playwright.sync_api import sync_playwright
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
URL = sys.argv[1] if len(sys.argv) > 1 else 'file://' + os.path.join(ROOT, 'index.html')
HOOK = r"""()=>{ window.__dr=[]; const o=playClipEvent; window.playClipEvent=playClipEvent=function(e,t,sh){ if(e.lane==='drums') __dr.push([Math.floor(absStep()/16), e.rel, e.kind]); return o.apply(this, arguments); }; }"""
def bars(pg):
    out = {}
    for b, r, k in pg.evaluate('__dr'): out.setdefault(b, []).append((r, k))
    return out
with sync_playwright() as p:
    br = p.chromium.launch(args=['--autoplay-policy=no-user-gesture-required'])
    pg = br.new_page(viewport={'width': 412, 'height': 900}, has_touch=True, is_mobile=True)
    errs = []; pg.on('pageerror', lambda e: errs.append(str(e))); pg.on('console', lambda m: errs.append(m.text) if m.type == 'error' else None)
    pg.goto(URL); pg.wait_for_timeout(300); pg.evaluate('localStorage.clear()'); pg.reload(); pg.wait_for_timeout(400)
    pg.evaluate("st.bpm=170; save(); SONG.drums.style='synthwave'; saveSong()")
    pg.tap('.tabbar >> text=Pads'); pg.wait_for_timeout(300)
    pg.locator('#dmCard').scroll_into_view_if_needed(); pg.screenshot(path='/tmp/dm-stopped.png')
    pg.evaluate(HOOK)
    pg.tap('#dmCtl >> text=▶ Start drums'); pg.wait_for_timeout(200)
    print('started at bar', pg.evaluate('DM.startBar'), '| status:', pg.inner_text('#dmStatus'))
    pg.wait_for_function("DM.cur && DM.cur.part==='A'", timeout=20000)
    print('after the intro:', pg.inner_text('#dmStatus'), '| intro bars played', pg.evaluate('DM.cur.bar - DM.startBar'))
    pg.screenshot(path='/tmp/dm-playing.png')
    # fill pressed early in a bar becomes this bar's fill
    pg.wait_for_function("absStep()%16===1", timeout=5000, polling=5); pg.tap('#dmCtl >> text=Fill'); fb = pg.evaluate('Math.floor(absStep()/16)')
    print('fill now: this bar part =', pg.evaluate('DM.cur.part'), '(bar', fb, ')')
    pg.wait_for_function(f"Math.floor(absStep()/16)>{fb}", timeout=5000); pg.wait_for_timeout(250)
    print('next bar:', pg.evaluate('[DM.cur.part, DM.cur.crash]'))
    # switch verse: fill, then Verse B with a crash
    pg.tap('#dmCtl >> text=Verse B'); sb = pg.evaluate('Math.floor(absStep()/16)')
    pg.wait_for_function(f"DM.cur && DM.cur.bar>{sb}+1", timeout=8000)
    seq = pg.evaluate(f"[{sb}+1,{sb}+2]"); print('after tapping Verse B: status', pg.inner_text('#dmStatus'), '| part', pg.evaluate('DM.cur.part'))
    # the band starts: its own drums stay quiet while the machine plays
    pg.evaluate("CAP.ev=[]; bandWanted=true; state.bandOn=true"); pg.wait_for_timeout(2500)
    print('band drum hits while the machine plays:', pg.evaluate("CAP.ev.filter(e=>e.lane==='drums').length"), '| band layers heard:', pg.evaluate("[...new Set(CAP.ev.map(e=>e.lane))].join(',')"))
    pg.evaluate("bandWanted=false; state.bandOn=false")
    # a pad joins on the drum machine's loop
    pg.evaluate("musicDirector.clips.unshift({id:'pl',name:'Lead loop',key:8,scale:'aeolian',bpm:118,bars:1,chords:['G#m'],loopStart:0,loopLen:16,layers:{lead:[{lane:'lead',kind:'mel',m:68,d:4,v:0.8,inst:'synth',rel:0},{lane:'lead',kind:'mel',m:71,d:4,v:0.8,inst:'synth',rel:8}]},keep:{lead:true},saved:true,made:1}); saveClips(); musicDirector.assignPad(musicDirector.clips[0],'lead')")
    pg.wait_for_function("absStep()%16===5", timeout=5000, polling=5); pg.evaluate('togglePad(0)')
    print('pad waits until step', pg.evaluate('PADS[0].at'), '(drum loop bars start at', pg.evaluate('DM.startBar*16'), ', step now', pg.evaluate('absStep()'), ')')
    # record a section: drums and the pad, with a fill pressed during the take
    pg.tap('#recBarPads >> text=Until I stop') if pg.locator('#recBarPads >> text=Until I stop').count() else None
    pg.tap('#recBarPads >> text=● Record into A'); pg.wait_for_function("SONG.sections.A.bars.length>=2", timeout=10000)
    pg.wait_for_function("absStep()%16===1", timeout=5000, polling=5); pg.evaluate('dmFill()')
    pg.wait_for_function("SONG.sections.A.bars.length>=4", timeout=10000); pg.tap('#recBarPads >> text=■ Stop recording A'); pg.wait_for_timeout(300)
    print('section A bars:', pg.evaluate("SONG.sections.A.bars.map(b=>b.map(x=>x.dm?'DM:'+x.part:'pad').join('+')).join(' | ')"))
    print('recorded fill bar has a roll or toms in its second half:', pg.evaluate("SONG.sections.A.bars.some(b=>b.some(x=>x.dm&&/^F/.test(x.part)&&x.ev.filter(e=>e.s>=8&&(e.kind==='tom'||e.kind==='snare')).length>=4))"))
    # ending, then the machine stops itself
    pg.tap('#dmCtl >> text=Ending'); pg.wait_for_function("!DM.on", timeout=15000)
    print('after Ending: drum machine on =', pg.evaluate('DM.on'), '| toast:', pg.inner_text('#toast')[:60], '| ending bars played', pg.evaluate("Object.keys(__dr.reduce((a,[b,r,k])=>(a[b]=1,a),{})).length>0"))
    pg.tap('#stopAll'); pg.wait_for_timeout(300)
    # play the section back: the recorded drums (and its fill) come out
    pg.evaluate("__dr=[]; SONG.drums.on=false; saveSong()")
    pg.tap('.tabbar >> text=Song'); pg.wait_for_timeout(300); pg.screenshot(path='/tmp/dm-section.png')
    pg.evaluate("playList(curSec().bars.map((_,b)=>({sec:'A',bar:b})), false, 'section')"); pg.wait_for_function("!SP.on", timeout=20000)
    got = bars(pg); print('section playback: bars with drums', len(got), '| hits per bar', [len(v) for k, v in sorted(got.items())])
    print('song key shows:', pg.inner_text('#songKey').replace('\n', ' / ')[:120])
    # Stop all stops the machine
    pg.tap('.tabbar >> text=Pads'); pg.tap('#dmCtl >> text=▶ Start drums'); pg.wait_for_timeout(500); pg.tap('#stopAll'); pg.wait_for_timeout(200); print('stop all -> drum machine on =', pg.evaluate('DM.on'))
    print('ERRORS', errs); br.close()
