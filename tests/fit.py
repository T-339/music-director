"""Tests 'Make it fit another pad': fold 8 bars into 4, fit notes to the other pad's chords, octave, tone, preview, keep, put back, cancel.
Needs Playwright. Run from the project folder: python3 tests/fit.py"""
import os, sys, json
from playwright.sync_api import sync_playwright
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
URL = sys.argv[1] if len(sys.argv) > 1 else 'file://' + os.path.join(ROOT, 'index.html')
SETUP = r"""()=>{
 const mel=(rel,m,d)=>({lane:'lead',kind:'mel',m,d,v:0.8,inst:'brass',rel});
 // pad 2: 4 bars of lead in G# minor (key 8), chords G#m E F# G#m
 const ref={id:'ref1',name:'Ref lead',bars:4,key:8,scale:'aeolian',bpm:118,chords:['G#m','E','F#','G#m'],layers:{lead:[mel(0,68,4),mel(4,71,4),mel(8,75,8),mel(16,64,4),mel(20,68,4),mel(24,71,8),mel(32,66,4),mel(40,70,8),mel(48,68,16)]},keep:{lead:true},stars:0,saved:true,made:1};
 // pad 16: 8 bars caught in D# major (key 3), chords D# A# Cm G#..., some notes that will clash with pad 2's chords
 const L=[];for(let b=0;b<8;b++){const base=[63,65,67,70,72,74,62,69][b];L.push(mel(b*16,base,4),mel(b*16+4,base+2,2),mel(b*16+6,base+1,2),mel(b*16+8,base+4,4),mel(b*16+12,base-1,4));}
 const src={id:'src1',name:'Long lead',bars:8,key:3,scale:'ionian',bpm:118,chords:['D#','A#','Cm','G#','D#','A#','Cm','G#'],layers:{lead:L},keep:{lead:true},stars:0,saved:true,made:2};
 localStorage.setItem('music-director-clips',JSON.stringify([src,ref]));
 const pads=Array.from({length:16},()=>({clipId:null,lane:null,fx:null,snd:null}));
 pads[1]={clipId:'ref1',lane:'lead',fx:{vol:1,low:2,mid:0,high:-4,tone:0.55,res:0.1,drive:0,reverb:0.4,delay:0.2,pan:0},snd:{mel:'organ'}};
 pads[15]={clipId:'src1',lane:'lead',fx:{vol:0.9,low:0,mid:0,high:6,tone:1,res:0,drive:0,reverb:0,delay:0,pan:-0.3},snd:null};
 localStorage.setItem('music-director-pads',JSON.stringify(pads));
}"""
CHECK = r"""()=>{
 // every strong note of the fitted pad vs pad 2's chords: count chord-tone hits and semitone clashes
 const P=musicDirector.PADS[15], c=clips.find(x=>x.id===P.clipId), ref=clips.find(x=>x.id==='ref1');
 const L=loopOf(c); let strong=0,hit=0,clash=0,out=0; const sc=MODES[ref.scale];
 for(const e of c.layers.lead){const ch=refChordAt(ref,e.rel), pc=pcOf(e.m,c.key); if(!sc.includes(pc))out++; if(e.rel%4===0||e.d>=4){strong++; if(ch.tones.includes(pc))hit++; else if(ch.tones.some(t=>Math.min((pc-t+12)%12,(t-pc+12)%12)===1))clash++;}}
 return {id:c.id, len:L.len, key:c.key, scale:c.scale, notes:c.layers.lead.length, strong, hit, clash, outOfKey:out, maxRel:Math.max(...c.layers.lead.map(e=>e.rel+e.d))};
}"""
with sync_playwright() as p:
    b = p.chromium.launch(args=['--autoplay-policy=no-user-gesture-required'])
    pg = b.new_page(viewport={'width': 412, 'height': 860}, has_touch=True, is_mobile=True)
    errs = []; pg.on('pageerror', lambda e: errs.append(str(e))); pg.on('console', lambda m: errs.append(m.text) if m.type == 'error' else None)
    pg.goto(URL); pg.wait_for_timeout(300); pg.evaluate('localStorage.clear()'); pg.evaluate(SETUP); pg.reload(); pg.wait_for_timeout(500)
    pg.tap('.tabbar >> text=Pads'); pg.wait_for_timeout(200)
    pg.evaluate('openPadSheet(15)'); pg.wait_for_timeout(200)
    print('pad sheet has fit button:', pg.locator('#padSheet >> text=⇄ Make it fit another pad…').count())
    pg.tap('#padSheet >> text=⇄ Make it fit another pad…'); pg.wait_for_timeout(200)
    print('pick list:', pg.locator('#padSheet .fitpads button').all_inner_texts())
    pg.tap('#padSheet .fitpads button >> nth=0'); pg.wait_for_timeout(300)
    print('options:', FIT := pg.evaluate('JSON.stringify(FIT.opt)'))
    print('length note:', pg.locator('#padSheet p.note >> nth=0').inner_text()[:260])
    print('fitted (fold, gentle):', pg.evaluate(CHECK))
    print('saved pads still original during preview:', json.loads(pg.evaluate("localStorage.getItem('music-director-pads')"))[15]['clipId'])
    pg.screenshot(path='/tmp/fit1.png', full_page=False)
    # the original, unfitted: how did it sit?
    orig = pg.evaluate(r"""()=>{const c=clips.find(x=>x.id==='src1'),ref=clips.find(x=>x.id==='ref1');let s=0,h=0,cl=0;for(const e of c.layers.lead){if(e.rel>=64)continue;const ch=refChordAt(ref,e.rel),pc=pcOf(e.m+ref.key-c.key,ref.key);if(e.rel%4===0||e.d>=4){s++;if(ch.tones.includes(pc))h++;else if(ch.tones.some(t=>Math.min((pc-t+12)%12,(t-pc+12)%12)===1))cl++;}}return {strong:s,hit:h,clash:cl}}""")
    print('original bars 1-4 against pad 2 chords:', orig)
    # strict, then octave up, then other lengths
    pg.tap('#padSheet >> text=Strictly fit its chords'); pg.wait_for_timeout(150); print('strict:', pg.evaluate(CHECK))
    m0 = pg.evaluate("clips.find(x=>x.id===musicDirector.PADS[15].clipId).layers.lead[0].m")
    pg.tap('#padSheet >> text=▲ Octave up'); pg.wait_for_timeout(150); print('octave up moves first note', m0, '->', pg.evaluate("clips.find(x=>x.id===musicDirector.PADS[15].clipId).layers.lead[0].m"))
    pg.tap('#padSheet >> text=▼ Octave down'); pg.wait_for_timeout(150)
    pg.tap('#padSheet >> text=Use bars 5–8'); pg.wait_for_timeout(150); print('bars 5-8:', pg.evaluate(CHECK)['len'], 'first rel/m', pg.evaluate("(()=>{const e=clips.find(x=>x.id===musicDirector.PADS[15].clipId).layers.lead[0];return [e.rel,e.m]})()"))
    pg.tap('#padSheet >> text=Leave it 8 bars'); pg.wait_for_timeout(150); print('leave length:', pg.evaluate(CHECK)['len'])
    pg.tap('#padSheet >> text=Leave the notes'); pg.wait_for_timeout(150)
    print('leave notes: key', pg.evaluate(CHECK)['key'], 'same notes as original:', pg.evaluate("JSON.stringify(clips.find(x=>x.id===musicDirector.PADS[15].clipId).layers.lead.map(e=>[e.rel,e.m]))===JSON.stringify(clips.find(x=>x.id==='src1').layers.lead.map(e=>[e.rel,e.m]))"))
    pg.tap('#padSheet >> text=Fold into 4 bars'); pg.tap('#padSheet >> text=Gently fit its chords'); pg.wait_for_timeout(150)
    print('tone matched: pad16 fx', pg.evaluate("JSON.stringify(musicDirector.PADS[15].fx)"))
    pg.tap('#padSheet >> text=✓ Match its tone and space'); pg.wait_for_timeout(150); print('tone off: pad16 fx', pg.evaluate("JSON.stringify(musicDirector.PADS[15].fx)"))
    pg.tap('#padSheet >> text=Match its tone and space'); pg.wait_for_timeout(100)
    pg.tap('#padSheet >> text=Use its instrument'); pg.wait_for_timeout(100); print('instrument:', pg.evaluate("JSON.stringify(musicDirector.PADS[15].snd)"))
    # play both together and check they line up
    pg.tap('#padSheet >> text=▶ Play both together'); pg.wait_for_timeout(2500)
    pg.evaluate("""()=>{const a=musicDirector.ac.createAnalyser();a.fftSize=2048;musicDirector.G.lim.connect(a);window.__a=a}""")
    lvl = pg.evaluate("""()=>new Promise(r=>{let mx=0;const d=new Float32Array(2048);let n=0;const iv=setInterval(()=>{window.__a.getFloatTimeDomainData(d);let s=0;for(const x of d)s+=x*x;mx=Math.max(mx,Math.sqrt(s/2048));if(++n>15){clearInterval(iv);r(mx)}},60)})""")
    print('both playing:', pg.evaluate("[musicDirector.PADS[1].playing,musicDirector.PADS[15].playing]"), 'level', round(lvl, 3), 'starts', pg.evaluate("[musicDirector.PADS[1].start,musicDirector.PADS[15].start]"))
    pg.tap('#padSheet >> text=Hearing: original'); pg.wait_for_timeout(150); print('A/B original ->', pg.evaluate("musicDirector.PADS[15].clipId"))
    pg.tap('#padSheet >> text=Hearing: fitted'); pg.wait_for_timeout(150); print('A/B fitted ->', pg.evaluate("musicDirector.PADS[15].clipId").startswith('fit'))
    pg.screenshot(path='/tmp/fit2.png')
    # keep it
    pg.tap('#padSheet >> text=Keep it on pad 16'); pg.wait_for_timeout(300)
    k = pg.evaluate("(()=>{const P=musicDirector.PADS[15],c=clips.find(x=>x.id===P.clipId);return {name:c.name,saved:c.saved,len:loopOf(c).len,fitFrom:c.fitFrom,origStill:!!clips.find(x=>x.id==='src1'),snd:P.snd,playing:P.playing}})()")
    print('kept:', k, '| toast:', pg.inner_text('#toast'))
    print('pad sheet now offers put back:', pg.locator('#padSheet >> text=↶ Put the original back').count())
    pg.tap('#stopAll'); pg.wait_for_timeout(200)
    pg.reload(); pg.wait_for_timeout(500); print('after reload pad 16:', pg.evaluate("(()=>{const P=musicDirector.PADS[15];return clips.find(x=>x.id===P.clipId).name})()"))
    pg.tap('.tabbar >> text=Pads'); pg.evaluate('openPadSheet(15)'); pg.wait_for_timeout(150)
    pg.tap('#padSheet >> text=↶ Put the original back'); pg.wait_for_timeout(200)
    print('put back:', pg.evaluate("(()=>{const P=musicDirector.PADS[15];return [P.clipId, JSON.stringify(P.fx)]})()"), '| toast:', pg.inner_text('#toast'))
    # free pad, then cancel
    pg.tap('#padSheet >> text=⇄ Make it fit another pad…'); pg.tap('#padSheet .fitpads button >> nth=0'); pg.wait_for_timeout(200)
    pg.tap('#padSheet >> text=Put it on a free pad'); pg.wait_for_timeout(200)
    print('free pad:', pg.evaluate("musicDirector.PADS.map((p,i)=>p.clipId?(i+1)+':'+clips.find(x=>x.id===p.clipId).name:null).filter(Boolean)"))
    pg.evaluate('openPadSheet(15)'); pg.tap('#padSheet >> text=⇄ Make it fit another pad…'); pg.tap('#padSheet .fitpads button >> text=/^2 ·/'); pg.wait_for_timeout(200)
    n0 = pg.evaluate("clips.length"); pg.tap('#padSheet >> text=Cancel'); pg.wait_for_timeout(200)
    print('cancel: pad 16', pg.evaluate("musicDirector.PADS[15].clipId"), 'temp removed', pg.evaluate("clips.length") == n0 - 1, 'sheet back on options', pg.locator('#padSheet >> text=Reset sound').count())
    # closing mid-preview and reloading mid-preview
    pg.tap('#padSheet >> text=⇄ Make it fit another pad…'); pg.tap('#padSheet .fitpads button >> text=/^2 ·/'); pg.wait_for_timeout(200)
    pg.evaluate('savePads()'); pg.evaluate('saveClips()'); pg.reload(); pg.wait_for_timeout(500)
    print('reload mid-preview: pad 16', pg.evaluate("musicDirector.PADS[15].clipId"), 'leftover fitting catches', pg.evaluate("clips.filter(c=>String(c.id).startsWith('fit')&&!c.saved).length"))
    print('ERRORS', errs); b.close()
