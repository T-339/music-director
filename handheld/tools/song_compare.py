"""Compare md-core's song player with the web app, from a backup.

Plays the same backup both ways: with md-core (build/md_play) and with the whole web app in headless
Chromium (tools/web_song.js). It plays the song, each section, and each pad on its own for 4 bars, then
compares them with the measures in compare.py (level, envelope, spectrum).

The plucked strings start from random noise, so each case is played with several seeds on both sides
and the takes are averaged. The strings also carry a little DC (a constant offset), which says nothing
about how they sound, so it is filtered out first. Timing feel is off (human 0), so notes land in the
same places both sides.

Run from handheld/:
  python3 tools/song_compare.py [backup.json] [case-name-filter] [--takes N]
With no backup it uses build/song/demo-backup.json, making it first if needed (web_song.js demo).
Needs numpy, Node with Playwright, and Chromium."""
import concurrent.futures
import json
import os
import subprocess
import sys

import numpy as np

import compare

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
BUILD = os.path.join(ROOT, 'build')
OUT = os.path.join(BUILD, 'song-cmp')
SEEDS = (1, 2, 3, 4, 5, 6)   # the plucked strings need about this many takes to average out
LIMITS = (1.5, 3.0, 4.0)   # level dB, envelope dB, spectrum dB (a whole song moves more than one note)


def cases(backup):
    """The cases a backup has: the song, its sections, its pads."""
    with open(backup) as f:
        data = json.load(f)['data']
    song = json.loads(data.get('music-director-song2') or '{}')
    pads = json.loads(data.get('music-director-pads') or '[]')
    out = []
    if song.get('order'):
        out.append(('song', []))
    for k in sorted(song.get('sections') or {}):
        if (song['sections'][k] or {}).get('bars'):
            out.append(('section-' + k, ['section:' + k]))
    for i, p in enumerate(pads):
        if p and p.get('clipId'):
            out.append((f'pad-{i}', [str(i)]))
    return out


def highpass(st, rate=44100):
    """Take out the DC with a gentle high-pass (one pole at 5 Hz)."""
    try:
        from scipy.signal import lfilter
    except ImportError:   # no scipy: take out each second's mean instead
        out = st.copy()
        for i in range(0, len(st), rate):
            out[i:i + rate] -= out[i:i + rate].mean(axis=0)
        return out
    a = np.exp(-2 * np.pi * 5 / rate)
    return lfilter([(1 + a) / 2, -(1 + a) / 2], [1, -a], st, axis=0)


def render(backup, name, args, seed):
    """Both renders of one take; returns the two file names."""
    md = os.path.join(OUT, f'{name}@{seed}-md.wav')
    web = os.path.join(OUT, f'{name}@{seed}-web.wav')
    if name.startswith('pad-'):
        m_args, w_args = ['-pads', args[0], '-bars', '4'], ['--pads', args[0], '--bars', '4']
    elif args:
        m_args, w_args = ['-what', args[0]], ['--what', args[0]]
    else:
        m_args, w_args = [], []
    subprocess.run([os.path.join(BUILD, 'md_play'), backup, md, '-human', '0', '-seed', str(seed), '-voices', '64'] + m_args,
                   check=True, stdout=subprocess.DEVNULL)
    subprocess.run(['node', os.path.join(HERE, 'web_song.js'), 'render', backup, web, '--human', '0', '--seed', str(seed)] + w_args,
                   check=True, stdout=subprocess.DEVNULL)
    return md, web


def main():
    global SEEDS
    args = sys.argv[1:]
    if '--takes' in args:
        i = args.index('--takes')
        SEEDS = tuple(range(1, int(args[i + 1]) + 1))
        del args[i:i + 2]
    backup = args.pop(0) if args and args[0].endswith('.json') else os.path.join(BUILD, 'song', 'demo-backup.json')
    flt = args[0] if args else ''
    os.makedirs(OUT, exist_ok=True)
    if not os.path.exists(backup):
        os.makedirs(os.path.dirname(backup), exist_ok=True)
        subprocess.run(['node', os.path.join(HERE, 'web_song.js'), 'demo', backup], check=True)
    todo = [(n, a) for n, a in cases(backup) if flt in n]
    jobs = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as ex:
        for n, a in todo:
            for s in SEEDS:
                jobs[(n, s)] = ex.submit(render, backup, n, a, s)
    fails = 0
    print(f'{"case":24} {"level":>7} {"envelope":>9} {"spectrum":>9}')
    for n, _ in todo:
        md, web = [], []
        for s in SEEDS:
            fm, fw = jobs[(n, s)].result()
            md.append(highpass(compare.read_wav(fm)))
            web.append(highpass(compare.read_wav(fw)))
        k = min(min(len(x) for x in md), min(len(x) for x in web))
        if max(np.abs(x[:k]).max() for x in web) < 1e-4 and max(np.abs(x[:k]).max() for x in md) < 1e-4:
            print(f'{n:24} {"silent both ways":>27}')
            continue
        dl, de, ds = compare.compare([x[:k] for x in md], [x[:k] for x in web])
        bad = abs(dl) > LIMITS[0] or de > LIMITS[1] or ds > LIMITS[2]
        fails += bad
        print(f'{n:24} {dl:+6.1f}dB {de:8.1f}dB {ds:8.1f}dB {"  <-- differs" if bad else ""}')
    print(f'\n{len(todo) - fails} of {len(todo)} cases match the web version, {len(SEEDS)} takes each '
          f'(level within {LIMITS[0]} dB, envelope {LIMITS[1]} dB, spectrum {LIMITS[2]} dB)')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
