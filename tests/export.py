"""Tests Save your work: song, section and jam audio files, and a backup round trip with undo.
Needs Playwright. Run from the project folder: python3 tests/export.py"""
import json, wave, struct, sys
from playwright.sync_api import sync_playwright
import os, tempfile
OUT = tempfile.mkdtemp()
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
URL = sys.argv[1] if len(sys.argv) > 1 else 'file://' + os.path.join(ROOT, 'index.html')
M = "musicDirector"
def wavinfo(path):
    w = wave.open(path); n = w.getnframes(); ch = w.getnchannels(); sw = w.getsampwidth(); fr = w.getframerate()
    d = w.readframes(n); s = struct.unpack('<%dh' % (len(d)//2), d)
    peak = max(abs(x) for x in s) / 32768; rms = (sum(x*x for x in s[::7]) / max(1, len(s[::7]))) ** .5 / 32768
    return dict(secs=round(n/fr, 2), ch=ch, bits=sw*8, rate=fr, peak=round(peak, 3), rms=round(rms, 4))
with sync_playwright() as p:
    b = p.chromium.launch(args=['--autoplay-policy=no-user-gesture-required'])
    ctx = b.new_context(viewport={'width': 412, 'height': 860}, has_touch=True, is_mobile=True, accept_downloads=True)
    pg = ctx.new_page(); errs = []
    pg.on('pageerror', lambda e: errs.append(str(e))); pg.on('console', lambda m: errs.append(m.text) if m.type == 'error' else None)
    pg.goto(URL); pg.wait_for_timeout(400); pg.evaluate("localStorage.clear()"); pg.reload(); pg.wait_for_timeout(500)
    # build a 2-bar section A from a bass pad
    pg.tap('.tabbar >> text=Band'); pg.tap('#play'); pg.wait_for_timeout(8000); pg.evaluate(M + ".catchBars(2)"); pg.tap('#play'); pg.wait_for_timeout(300)
    pg.evaluate(f"{M}.assignPad({M}.clips[0],'bass')")
    pg.tap('.tabbar >> text=Pads'); pg.wait_for_timeout(300)
    pg.tap('#recBarPads >> text=● Record into A'); pg.tap('#pads .pad >> nth=0')
    while pg.evaluate(M + ".REC.on"): pg.wait_for_timeout(200)
    pg.tap('#stopAll'); pg.wait_for_timeout(300)
    print('section A bars', pg.evaluate(M + ".SONG.sections.A.bars.length"), 'order', pg.evaluate(M + ".SONG.order.join('')"), 'bpm', pg.evaluate(M + ".st.bpm"))
    # song as audio
    pg.tap('.tabbar >> text=Song'); pg.wait_for_timeout(300)
    card = '#exportCard'; pg.locator(card).scroll_into_view_if_needed()
    print('card buttons:', pg.locator('#expAudio button').all_inner_texts())
    pg.tap('#expAudio >> text=⬇ Save the song as audio'); pg.wait_for_timeout(1500)
    print('while recording:', pg.inner_text('#expAudio').replace('\n', ' | '))
    pg.screenshot(path=OUT + '/recording.png')
    pg.wait_for_function("document.querySelector('#expResult').innerText.includes('Ready')", timeout=30000)
    print('result:', pg.inner_text('#expResult').split('\n')[0], '| toast:', pg.inner_text('#toast'))
    with pg.expect_download() as d: pg.tap('#expResult >> text=⬇ Download')
    f = d.value; f.save_as(OUT + '/song.wav'); print('song file', f.suggested_filename, wavinfo(OUT + '/song.wav'))
    with pg.expect_download() as d2: pg.tap('#expResult >> text=Small file')
    d2.value.save_as(OUT + '/song.small'); import os as _o; print('small file', d2.value.suggested_filename, _o.path.getsize(OUT + '/song.small'), 'bytes'); import shutil; shutil.copy(OUT + '/song.small', '/tmp/song.small.webm')
    pg.locator(card).scroll_into_view_if_needed(); pg.screenshot(path=OUT + '/ready.png')
    # section as audio
    pg.tap('#expAudio >> text=Save section A as audio')
    pg.wait_for_function("document.querySelector('#expResult').innerText.includes('section-A')", timeout=30000)
    with pg.expect_download() as d: pg.tap('#expResult >> text=⬇ Download')
    d.value.save_as(OUT + '/sec.wav'); print('section file', d.value.suggested_filename, wavinfo(OUT + '/sec.wav'))
    # stop early
    pg.tap('#expAudio >> text=⬇ Save the song as audio'); pg.wait_for_timeout(1800); pg.tap('#expAudio >> text=■ Stop and save'); pg.wait_for_timeout(800)
    print('stopped early toast:', pg.inner_text('#toast'))
    pg.tap('#stopAll')
    # record what I hear from the Band tab
    pg.tap('.tabbar >> text=Band'); pg.tap('#play'); pg.wait_for_timeout(1000)
    pg.tap('#recHear'); pg.wait_for_timeout(3500); print('band button while recording:', pg.inner_text('#recHear'))
    pg.tap('#recHear'); pg.wait_for_timeout(800); pg.tap('#play')
    pg.tap('.tabbar >> text=Song'); pg.wait_for_timeout(400)
    with pg.expect_download() as d: pg.tap('#expResult >> text=⬇ Download')
    d.value.save_as(OUT + '/jam.wav'); print('jam file', d.value.suggested_filename, wavinfo(OUT + '/jam.wav'))
    # backup
    pg.evaluate(M + ".PADS[0].fx={vol:0.7}; localStorage.setItem('music-director-pads', JSON.stringify(musicDirector.PADS))")
    before = pg.evaluate("Object.keys(localStorage).filter(k=>k.startsWith('music-director')).sort()")
    print('backup msg:', pg.inner_text('#expBackupMsg'))
    with pg.expect_download() as d: pg.tap('#expBackup >> text=⬇ Save a backup file')
    d.value.save_as(OUT + '/backup.json'); bk = json.load(open(OUT + '/backup.json'))
    print('backup file', d.value.suggested_filename, 'keys', sorted(bk['data']), 'app', bk['app'])
    # wipe catches, pads and song, then load the backup
    pg.evaluate("['music-director-clips','music-director-pads','music-director-song2'].forEach(k=>localStorage.removeItem(k))"); pg.reload(); pg.wait_for_timeout(500)
    print('after wipe: catches', pg.evaluate(M + ".clips.length"), 'section A bars', pg.evaluate("(musicDirector.SONG.sections.A||{bars:[]}).bars.length"))
    pg.tap('.tabbar >> text=Song'); pg.wait_for_timeout(300)
    open(OUT + '/junk.json', 'w').write('{"hello":1}')
    pg.set_input_files('#expBackup input[type=file]', OUT + '/junk.json'); pg.wait_for_timeout(400); print('junk file toast:', pg.inner_text('#toast'))
    pg.set_input_files('#expBackup input[type=file]', OUT + '/backup.json'); pg.wait_for_timeout(500)
    print('pending:', pg.inner_text('#expBackupMsg .pending').replace('\n', ' | '))
    pg.locator(card).scroll_into_view_if_needed(); pg.screenshot(path=OUT + '/pending.png')
    pg.tap('#expBackupMsg >> text=Replace everything with this backup'); pg.wait_for_timeout(200)
    print('first tap:', pg.locator('#expBackupMsg .pending button').first.inner_text())
    with pg.expect_navigation(): pg.tap('#expBackupMsg >> text=Sure? Tap again to replace everything')
    pg.wait_for_timeout(900)
    print('after load: catches', pg.evaluate(M + ".clips.length"), 'section A bars', pg.evaluate(M + ".SONG.sections.A.bars.length"), 'pad0 vol', pg.evaluate(M + ".PADS[0].fx && musicDirector.PADS[0].fx.vol"), 'toast:', pg.inner_text('#toast'))
    print('keys match:', sorted(pg.evaluate("Object.keys(localStorage).filter(k=>k.startsWith('music-director'))")) == sorted(set(before) - {'music-director-tab'}) or sorted(pg.evaluate("Object.keys(localStorage).filter(k=>k.startsWith('music-director'))")))
    pg.tap('.tabbar >> text=Song'); pg.wait_for_timeout(300)
    pg.tap('#expBackupMsg >> text=↶ Undo loading the backup'); pg.wait_for_timeout(200)
    with pg.expect_navigation(): pg.tap('#expBackupMsg >> text=↶ Undo loading the backup')
    pg.wait_for_timeout(900)
    print('after undo: catches', pg.evaluate(M + ".clips.length"), 'section A', pg.evaluate("(musicDirector.SONG.sections.A||{bars:[]}).bars.length"), 'undo key gone', pg.evaluate("localStorage.getItem('md-undo-restore')===null"))
    print('ERRORS', errs); b.close()
