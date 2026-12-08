"""Tests the drum programmer: parts per style, the song's drum arrangement (intro, verse parts, fills before changes,
crash after fills, ending), editing a bar, sections with their own drums, hearing parts and using your own drums.
Needs Playwright. Run from the project folder: python3 tests/drums.py"""
import os, sys, json
from playwright.sync_api import sync_playwright
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
URL = sys.argv[1] if len(sys.argv) > 1 else 'file://' + os.path.join(ROOT, 'index.html')
SETUP = r"""()=>{
 const mk=(id,lane,notes,extra)=>({id,name:id,key:8,scale:'aeolian',bpm:118,bars:4,chords:['G#m','E','F#','G#m'],loopStart:0,loopLen:64,layers:{[lane]:notes},keep:{[lane]:true},snap:true});
 const lead=[];for(let b=0;b<4;b++)for(const s of [0,4,8,12])lead.push({lane:'lead',kind:'mel',m:68+(s%8),d:3,v:0.7,inst:'synth',rel:b*16+s});
 const bass=[];for(let b=0;b<4;b++)for(const s of [0,8])bass.push({lane:'bass',kind:'bass',m:44,d:6,v:0.8,rel:b*16+s});
 const drums=[];for(let b=0;b<4;b++){drums.push({lane:'drums',kind:'kick',v:0.9,rel:b*16});drums.push({lane:'drums',kind:'snare',v:0.9,rel:b*16+8});}
 const sec=(clip,lane)=>({clips:{[clip.id]:clip},takes:[0],bars:[0,1,2,3].map(b=>[{clipId:clip.id,lane,off:b*16,fx:null,snd:null}])});
 const A=sec(mk('cA','lead',lead),'lead'), B=sec(mk('cB','bass',bass),'bass'), C=sec(mk('cC','drums',drums),'drums');
 localStorage.setItem('music-director-song2',JSON.stringify({sections:{A,B,C},order:['A','B','A','B'],cur:'A'}));
}"""
HOOK = r"""()=>{ window.__dr=[]; const o=playClipEvent; window.playClipEvent=playClipEvent=function(e,t,sh){ if(e.lane==='drums') __dr.push([SP.idx, e.rel, e.kind, e.kit||'', +(e.v||0).toFixed(2)]); return o.apply(this, arguments); }; }"""
with sync_playwright() as p:
    b = p.chromium.launch(args=['--autoplay-policy=no-user-gesture-required'])
    pg = b.new_page(viewport={'width': 412, 'height': 900}, has_touch=True, is_mobile=True)
    errs = []; pg.on('pageerror', lambda e: errs.append(str(e))); pg.on('console', lambda m: errs.append(m.text) if m.type == 'error' else None)
    pg.goto(URL); pg.wait_for_timeout(300); pg.evaluate('localStorage.clear()'); pg.evaluate(SETUP); pg.reload(); pg.wait_for_timeout(500)
    pg.evaluate("st.bpm=160; save()")   # fast, so the test is quick
    pg.tap('.tabbar >> text=Song'); pg.wait_for_timeout(400)
    cells = pg.locator('#drumLane .dcell').all_inner_texts()
    labels = pg.locator('#drumLane .dlab').all_inner_texts()
    print('lane labels:', labels); print('lane cells :', ' '.join(cells), '| count', len(cells))
    pg.locator('#drumCard').scroll_into_view_if_needed(); pg.screenshot(path='/tmp/drums-card.png')
    # play the song and log every drum hit
    pg.evaluate(HOOK)
    pg.tap('#structCtl >> text=▶ Play the song')
    pg.wait_for_function("!SP.on", timeout=60000); pg.wait_for_timeout(300)
    hits = pg.evaluate('__dr'); per = {}
    for idx, rel, kind, kit, v in hits: per.setdefault(idx, []).append((rel, kind))
    plan = pg.evaluate("drumPlan(songList(0),'song').map(e=>e.d.part+(e.d.crash?'*':''))")
    print('plan:', ' '.join(plan))
    def show(i): return ' '.join(f"{r}{k[0]}" for r, k in sorted(per.get(i, [])))
    for i in [0, 1, 2, 5, 6, len(plan) - 3, len(plan) - 2, len(plan) - 1]: print(f'  bar {i+1:2d} {plan[i]:4s}:', show(i))
    print('kit used:', sorted(set(h[3] for h in hits)), '| bars with drums', len(per), 'of', len(plan))
    # a fill bar must have a snare roll or toms in steps 8-15; the bar after it a crash on step 0
    fills = [i for i, x in enumerate(plan) if x.startswith('F')]
    print('fills at bars', [f + 1 for f in fills], '| each has 4+ hits in the second half:', all(sum(1 for r, k in per.get(i, []) if r >= 8) >= 4 for i in fills), '| crash after each:', all(any(k == 'crash' and r == 0 for r, k in per.get(i + 1, [])) for i in fills if i + 1 < len(plan)))
    # edit a bar by hand
    pg.locator('#drumLane .dcell').nth(3).tap(); pg.wait_for_timeout(300)
    print('picker:', pg.locator('#drumPick').inner_text().replace('\n', ' | ')[:160])
    pg.tap('#drumPick >> text=Fill B'); pg.wait_for_timeout(350)
    print('after edit cell 4:', pg.locator('#drumLane .dcell').nth(3).inner_text(), 'class', pg.locator('#drumLane .dcell').nth(3).get_attribute('class'), '| saved:', pg.evaluate("JSON.stringify(SONG.drums.edits)"))
    pg.tap('#drumPick >> text=Automatic'); pg.wait_for_timeout(350); print('automatic again:', pg.evaluate("JSON.stringify(SONG.drums.edits)"))
    # section B to verse A, section A to no drums
    pg.tap('#drumCtl >> text=B: Verse B'); pg.wait_for_timeout(300); print('B tapped ->', pg.evaluate("secPart('B')"))
    pg.evaluate("SONG.drums.secPart={}; saveSong(); drumsDirty=true")
    # a section with its own drums: keep mode plays theirs in verses, the arrangement only adds fills (and mutes theirs there)
    pg.evaluate("SONG.order=['C','A']; saveSong(); drumsDirty=true; songDirty=true"); pg.wait_for_timeout(400)
    pg.evaluate("__dr=[]"); pg.tap('#structCtl >> text=▶ Play the song'); pg.wait_for_function("!SP.on", timeout=60000)
    hits = pg.evaluate('__dr'); plan = pg.evaluate("drumPlan(songList(0),'song').map(e=>e.d.part)"); per = {}
    for idx, rel, kind, kit, v in hits: per.setdefault(idx, []).append((rel, kind, kit))
    ci = plan.index('A') if 'A' in plan else 2
    print('own-drums song plan:', ' '.join(plan))
    print('  section C verse bar (its own kick/snare only, no hats):', sorted((r, k) for r, k, kit in per.get(ci, [])))
    fc = [i for i, x in enumerate(plan) if x.startswith('F')][0]
    print('  section C fill bar: own drums muted (no snare on 8 from it alone)?', sorted((r, k) for r, k, kit in per.get(fc, []))[:12])
    # hear a part and use your own drums
    pg.tap('#drumOwn >> text=▶ Fill A · 1'); pg.wait_for_timeout(600); print('hearing:', pg.evaluate("[SP.on, SP.what, SP.list.length]"), '| toast:', pg.inner_text('#toast')[:70])
    pg.tap('#drumOwn >> text=■ Stop'); pg.wait_for_timeout(200)
    pg.evaluate("clips.unshift({id:'myd',name:'My groove',key:8,scale:'aeolian',bpm:118,bars:1,chords:['G#m'],loopStart:0,loopLen:16,layers:{drums:[{lane:'drums',kind:'kick',v:1,rel:0},{lane:'drums',kind:'tom',m:50,v:0.8,rel:6},{lane:'drums',kind:'snare',v:1,rel:8}]},keep:{drums:true},saved:true,made:3}); saveClips(); drumsDirty=true")
    pg.wait_for_timeout(400); pg.select_option('#drumMineA', 'myd'); pg.wait_for_timeout(300)
    print('own Verse A bars:', pg.evaluate("JSON.stringify(partBars('A'))"), '| toast:', pg.inner_text('#toast')[:70])
    # styles: every part of every style builds, with sensible lengths
    print('styles:', pg.evaluate("Object.keys(DRUM_STYLES).map(k=>{SONG.drums.style=k;const sav=SONG.drums.mine;SONG.drums.mine={};const r=k+':'+['I','A','B','FA','FB','E'].map(p=>partBars(p).length).join('');SONG.drums.mine=sav;return r}).join(' ')"))
    pg.evaluate("SONG.drums.style='rock'; saveSong()")
    pg.select_option('#drumStyle', 'metal'); pg.wait_for_timeout(300); pg.tap('#drumCtl >> text=Use its tempo (160)') if pg.locator('#drumCtl >> text=Use its tempo (160)').is_enabled() else None
    print('metal tempo:', pg.evaluate('st.bpm'), '| kit label:', pg.locator('#drumKitSel option').first.inner_text())
    pg.reload(); pg.wait_for_timeout(400); print('kept after reload:', pg.evaluate("[SONG.drums.style, SONG.drums.mine.A&&SONG.drums.mine.A.name]"))
    # the song export plays the drums too (intro and ending included)
    pg.evaluate("SONG.order=['A','B']; saveSong()"); print('export list includes intro/ending:', pg.evaluate("drumPlan(songList(0),'song').length"), 'vs song bars', pg.evaluate("songList(0).length"))
    print('ERRORS', errs); b.close()
