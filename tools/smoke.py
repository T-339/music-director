"""Quick check: the page loads at phone size, the band starts and plays, every tab opens, no errors.
Needs: pip install playwright && playwright install chromium
Run from the project folder: python3 tools/smoke.py   (or pass a URL)"""
import os, sys
from playwright.sync_api import sync_playwright
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
url = sys.argv[1] if len(sys.argv) > 1 else 'file://' + os.path.join(root, 'index.html')
with sync_playwright() as p:
    b = p.chromium.launch(args=['--autoplay-policy=no-user-gesture-required'])
    pg = b.new_page(viewport={'width': 390, 'height': 844})
    errs = []
    pg.on('pageerror', lambda e: errs.append(str(e)))
    pg.on('console', lambda m: m.type == 'error' and errs.append(m.text))
    pg.goto(url); pg.wait_for_timeout(800)
    pg.click('.tabbar button[data-tab=band]'); pg.click('#play'); pg.wait_for_timeout(4000)
    bar = pg.evaluate('musicDirector.state.bar')
    for t in ['capture', 'pads', 'song', 'band']:
        pg.click(f'.tabbar button[data-tab={t}]'); pg.wait_for_timeout(300)
    pg.click('#stopAll'); pg.wait_for_timeout(300)
    b.close()
ok = not errs and bar >= 1
print('band reached bar', bar, '| errors:', errs or 'none')
print('PASS' if ok else 'FAIL'); sys.exit(0 if ok else 1)
