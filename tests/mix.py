"""Tests auto mix: with a layer made much too loud and another too quiet, and two lead pads of very different loudness,
measures how far each part sits from its target with auto mix off, then on. Also presets, faders, no clipping, off = transparent.
Needs Playwright. Run from the project folder: python3 tests/mix.py"""
import os, sys
from playwright.sync_api import sync_playwright
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
URL = sys.argv[1] if len(sys.argv) > 1 else 'file://' + os.path.join(ROOT, 'index.html')
M = 'musicDirector'
DEV = r"""()=>{ // spread of each playing layer away from where the preset says it should sit (dB, root-mean-square)
 const P=MIX_PRESETS[st.automix.preset], act=[]; for(const k in AM.lanes){const a=AM.lanes[k]; if(a.active&&a.tap.L) act.push(k);}
 const off=k=>(P.bal[k]||0)+linToDb((st.mix[k]||1e-4)/MIX_DEFAULT[k])-(AM.leadOn&&st.automix.room&&CARVE_LANES.includes(k)?P.room*0.5:0);
 const v=act.map(k=>10*Math.log10(AM.lanes[k].tap.L)-off(k)), m=v.reduce((a,b)=>a+b,0)/v.length;
 const dev=Object.fromEntries(act.map((k,i)=>[k,+(v[i]-m).toFixed(1)]));
 return {rms:+Math.sqrt(v.reduce((a,b)=>a+(b-m)*(b-m),0)/v.length).toFixed(2), dev, gains:Object.fromEntries(act.map(k=>[k,+AM.lanes[k].tap.g.toFixed(1)]))};
}"""
PADS = r"""()=>{const out=[];for(const tp of AM.pads.values()){if(tp.L&&performance.now()-tp.last<1200)out.push([tp.pad+1,tp.lane,+(10*Math.log10(tp.L)).toFixed(1),+tp.g.toFixed(1)]);}return out;}"""
PEAK = r"""()=>new Promise(r=>{const a=musicDirector.ac.createAnalyser();a.fftSize=2048;musicDirector.G.lim.connect(a);const d=new Float32Array(2048);let pk=0,n=0,s=0,c=0;const iv=setInterval(()=>{a.getFloatTimeDomainData(d);for(const x of d){pk=Math.max(pk,Math.abs(x));s+=x*x;c++;}if(++n>30){clearInterval(iv);r([+pk.toFixed(3),+(10*Math.log10(s/c)).toFixed(1)])}},50)})"""
with sync_playwright() as p:
    b = p.chromium.launch(args=['--autoplay-policy=no-user-gesture-required'])
    pg = b.new_page(viewport={'width': 412, 'height': 860}, has_touch=True, is_mobile=True)
    errs = []; pg.on('pageerror', lambda e: errs.append(str(e))); pg.on('console', lambda m: errs.append(m.text) if m.type == 'error' else None)
    pg.goto(URL); pg.wait_for_timeout(300); pg.evaluate('localStorage.clear()'); pg.reload(); pg.wait_for_timeout(500)
    pg.tap('.tabbar >> text=Band')
    # catch 4 bars of a busy band, then put each layer on its own pad, so both runs hear exactly the same music
    pg.evaluate("st.inten=0.9; st.danger=0.85; st.automix.on=false; save(); mixApplyPreset && 0")
    pg.tap('#play'); pg.wait_for_timeout(12000)
    for tries in range(6):
        pg.evaluate(M + ".catchBars(4)")
        if pg.evaluate("(musicDirector.clips[0].layers.guitar||[]).filter(e=>e.rel<16).length>2 && (musicDirector.clips[0].layers.guitar||[]).length>12"): break
        pg.wait_for_timeout(8500)
    pg.tap('#play'); pg.wait_for_timeout(400)
    lanes = pg.evaluate("Object.keys(musicDirector.clips[0].layers).filter(k=>musicDirector.clips[0].layers[k].length && k!=='rise')")
    for l in lanes: pg.evaluate(f"{M}.assignPad({M}.clips[0],'{l}')")
    print('pads made for layers:', lanes)
    # a bad mix: guitar far too loud (+12 dB of EQ and drive), bass far too quiet (−14 dB)
    pg.evaluate("st.layFx.guitar={high:12,mid:9,low:6,drive:0.6}; st.layFx.bass={low:-14,mid:-10}; save()")
    pg.tap('.tabbar >> text=Pads'); pg.wait_for_timeout(300)
    for i in range(len(lanes)): pg.tap(f'#pads .pad >> nth={i}')
    pg.wait_for_timeout(1500); pg.evaluate("for(const k of SOUND_LANES) applyLayFx(k)"); pg.wait_for_timeout(7000)
    off = pg.evaluate(DEV); print('AUTO MIX OFF  spread', off['rms'], 'dB  per layer', off['dev'])
    print('   output peak / loudness', pg.evaluate(PEAK))
    pg.evaluate("st.automix.on=true; st.automix.preset='balanced'; save(); mixApplyPreset(); renderMix(true)")
    pg.wait_for_timeout(8000)
    on = pg.evaluate(DEV); print('AUTO MIX ON   spread', on['rms'], 'dB  per layer', on['dev'], '\n   gains applied', on['gains'])
    print('   output peak / loudness', pg.evaluate(PEAK))
    pg.tap('.tabbar >> text=Band'); pg.wait_for_timeout(300)
    print('   meters on screen:', pg.locator('#amMeters .amrow').count(), '| rows:', [x.replace('\n', ' ') for x in pg.locator('#amMeters .amrow').all_inner_texts()[:4]])
    pg.locator('#amCtl').scroll_into_view_if_needed(); pg.screenshot(path='/tmp/mix-card.png')
    # your fader still counts: halve the guitar fader (−6 dB) and it should settle about 6 dB lower against the drums
    rel = lambda: pg.evaluate(r"""()=>{const a=AM.lanes,lv=k=>10*Math.log10(a[k].tap.L);return +(lv('arp')-lv('drums')).toFixed(1)}""")
    r0 = rel(); pg.evaluate("st.mix.arp=st.mix.arp/2; applyMix()"); pg.wait_for_timeout(10000); r1 = rel()
    print('fader: arp vs drums', r0, '->', r1, 'dB after halving the arp fader (a -6 dB move; it should stay roughly 6 dB lower, not be undone)')
    pg.evaluate("st.mix.arp=st.mix.arp*2; applyMix()")
    # presets change the colour
    pg.tap('#amCtl >> text=Under the game'); pg.wait_for_timeout(400)
    print('preset Under the game: bus trim/mid', pg.evaluate("[+linToDb(AM.bus.trim.gain.value).toFixed(1), +AM.bus.mid.gain.value.toFixed(1), +G.comp.threshold.value.toFixed(1)]"), '| toast:', pg.inner_text('#toast')[:70])
    pg.tap('#amCtl >> text=Heavy'); pg.wait_for_timeout(400); print('preset Heavy: low/high/thr', pg.evaluate("[+AM.bus.low.gain.value.toFixed(1), +AM.bus.high.gain.value.toFixed(1), +G.comp.threshold.value.toFixed(1)]"), 'guitar pan', pg.evaluate("+AM.lanes.guitar.pan.pan.value.toFixed(2)"))
    pg.tap('#amCtl >> text=Balanced'); pg.wait_for_timeout(300)
    # off = transparent
    pg.tap('#amCtl >> text=Auto mix: on'); pg.wait_for_timeout(600)
    print('off: lane gains', pg.evaluate("[...Object.values(AM.lanes).map(a=>+a.gain.gain.value.toFixed(2))]"), 'hp', pg.evaluate("Math.max(...Object.values(AM.lanes).map(a=>a.hp.frequency.value)).toFixed(0)"), 'bus', pg.evaluate("[AM.bus.low.gain.value,AM.bus.high.gain.value,AM.bus.mid.gain.value,+AM.bus.trim.gain.value.toFixed(2)]"))
    pg.tap('#amCtl >> text=Auto mix: off'); pg.tap('#stopAll'); pg.wait_for_timeout(500)
    # pads: two lead pads, one loud instrument and one quiet one
    pg.evaluate("st.layFx={}; save(); for(const k of SOUND_LANES) applyLayFx(k); for(const p of musicDirector.PADS) Object.assign(p,{clipId:null,lane:null,fx:null,snd:null}); savePads()")
    plain = True
    pg.tap('.tabbar >> text=Band'); pg.tap('#play'); pg.wait_for_timeout(9000); pg.evaluate(M + ".catchBars(4)"); pg.wait_for_timeout(9000); pg.evaluate(M + ".catchBars(4)"); pg.tap('#play'); pg.wait_for_timeout(500)
    pg.evaluate(f"{M}.assignPad({M}.clips[0],'lead'); {M}.assignPad({M}.clips[1],'lead'); {M}.PADS[0].snd={{mel:'supersaw'}}; {M}.PADS[1].snd={{mel:'bell'}}; savePads()")
    pg.tap('.tabbar >> text=Pads'); pg.wait_for_timeout(300)
    print('quick mix row on Pads tab:', pg.locator('#amQuick button').count(), 'buttons')
    pg.evaluate("st.automix.on=false; mixApplyPreset()")
    pg.tap('#pads .pad >> nth=0'); pg.tap('#pads .pad >> nth=1'); pg.wait_for_timeout(9000)
    pv = pg.evaluate(PADS); print('PADS, AUTO MIX OFF:', pv, '-> gap', round(abs(pv[0][2] - pv[1][2]), 1) if len(pv) > 1 else pv)
    pg.evaluate("st.automix.on=true; mixApplyPreset()"); pg.wait_for_timeout(12000)
    pv = pg.evaluate(PADS); print('PADS, AUTO MIX ON: ', pv, '-> gap', round(abs(pv[0][2] - pv[1][2]), 1) if len(pv) > 1 else pv)
    pg.screenshot(path='/tmp/mix-pads.png')
    pg.tap('#stopAll'); pg.reload(); pg.wait_for_timeout(400); print('settings kept after reload:', pg.evaluate("JSON.stringify(st.automix)"))
    print('ERRORS', errs); b.close()
