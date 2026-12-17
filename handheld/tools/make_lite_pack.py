#!/usr/bin/env python3
"""make_lite_pack.py: Music Director Lite's sound set (handheld/lite/sounds) as one pack in the handheld's own format
(the 'MDGM' pack that make_gm_pack.py makes and core/md_gm.c reads, unchanged).

    python3 make_lite_pack.py build  SOURCES GM_DIR LEVELS OUT.pack   the pack
    python3 make_lite_pack.py levels PACK MD_RENDER LEVELS             measure each sound, write the level changes
    python3 make_lite_pack.py audition PACK GM_PACK MD_RENDER DIR      the audition pairs (name_new.wav, name_now.wav)
    python3 make_lite_pack.py phrase CODE                              print the test phrase for one sound (md_render)
    python3 make_lite_pack.py full GM_PACK LITE_PACK LEVELS OUT.pack   the full app's set (below)
    python3 make_lite_pack.py levels-all PACK MD_RENDER LEVELS         as levels, for every sound in the pack

The full app's set (full): every sound of GeneralUser GS (GM_PACK, md-gm.pack from make_gm_pack.py) with the five
new recordings taken from Lite's pack (LITE_PACK): grand piano (0), marimba (12), finger bass (33), strings (48)
and brass (61). Then LEVELS (made by levels-all on that pack, the same way as Lite's) brings each sound to
TARGET_LUFS. Key tracking read wrongly from the SoundFont (65546 cents a key for 10) is put right. Nothing is decoded or squeezed again: the recordings are copied as they are.

SOURCES is a folder with the downloaded recordings, never kept in the repository (handheld/lite/sounds/SOURCES.md
says where each came from): piano/ (Salamander Grand Piano V3, the FLACs), vsco/ (VSCO 2 CE, named
<section>__<file>.wav) and bass/ (Karoryfer Black And Blue Basses, darkblack plucks, <note>_<mp|f>.wav). GM_DIR is
sounds/gm (GeneralUser GS, for the sounds kept from it). LEVELS is levels.json: decibels added to each sound.

What it does to the new recordings (ffmpeg decodes them):
  - mixed to mono and made at 32 kHz, the handheld's own rate, so nothing is resampled when a sound is got ready;
  - each note's pitch checked against its file name (the octave is taken from the recording, not the name);
  - the silence before the note cut (5 ms kept), the tail cut where it has died away (55 dB under its peak) or at
    a length set per instrument, with a fade over its last part;
  - held sounds (strings, brass) get a loop: a stretch of the steady part whose ends match best, with the join
    crossfaded into the recording, which then ends at the loop's end;
  - each instrument raised so its loudest recording peaks at -1 dBFS, then squeezed with Ogg Vorbis (quality 4,
    piano 5).
Velocity layers: the piano keeps 4 of its 16 (v6, v9, v12, v15), brass and bass 2, strings and marimba 1. md-core
also makes softer notes quieter (velocity squared); each layer is lifted by half of that drop at its own middle, so
the recordings' own loudness differences are not doubled.

Loudness (levels): each sound plays its test phrase (`phrase`) through md_render at 32 kHz; ffmpeg's EBU R128 meter
gives its integrated loudness (LUFS), and levels.json gets the change that brings it to the target, TARGET_LUFS.
Run build, levels, build again: the second build applies them (all of a sound's zones move together).
"""
import json
import math
import os
import re
import struct
import subprocess
import sys
import tempfile
import base64

import numpy as np

RATE = 32000
TARGET_LUFS = -20.0
NAMES = {'c': 0, 'c#': 1, 'db': 1, 'd': 2, 'd#': 3, 'eb': 3, 'e': 4, 'f': 5, 'f#': 6, 'gb': 6, 'g': 7, 'g#': 8,
         'ab': 8, 'a': 9, 'a#': 10, 'bb': 10, 'b': 11}

# The set. code: (program, bank) in the pack, as General MIDI numbers so md-core's names and codes still fit.
# 'gm' sounds are copied from GeneralUser GS as they are; the others are made here.
SET = [
    # program, bank, kind, what
    (0, 0, 'piano', 'Grand piano: Salamander Grand Piano V3'),
    (4, 0, 'gm', 'Electric piano: GeneralUser GS'),
    (16, 0, 'gm', 'Organ: GeneralUser GS'),
    (24, 0, 'gm', 'Nylon guitar: GeneralUser GS'),
    (25, 0, 'gm', 'Steel acoustic guitar: GeneralUser GS'),
    (27, 0, 'gm', 'Clean electric guitar: GeneralUser GS'),
    (33, 0, 'bass', 'Finger bass: Karoryfer Black And Blue Basses (darkblack)'),
    (32, 0, 'gm', 'Upright bass: GeneralUser GS'),
    (48, 0, 'strings', 'String ensemble: VSCO 2 CE'),
    (61, 0, 'brass', 'Brass: VSCO 2 CE (trumpet, tenor trombone)'),
    (12, 0, 'marimba', 'Marimba: VSCO 2 CE'),
    (52, 0, 'gm', 'Choir: GeneralUser GS'),
    (0, 128, 'gm', 'Drum kit: GeneralUser GS standard kit'),
    (40, 128, 'gm', 'Brush kit: GeneralUser GS brush kit'),
]

# envelopes, in the pack's units (timecents; sustain in centibels under the peak)
def tc(sec):
    return 1200.0 * math.log2(sec) if sec > 0.001 else -12000.0

def env(attack, release, hold=0.0):
    return [-12000.0, tc(attack), tc(hold), -12000.0, 0.0, tc(release), 0.0, 0.0]


# ---- reading and shaping recordings ----

def decode(path):
    out = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ac', '1', '-ar', str(RATE), '-f', 'f32le', '-'],
                         check=True, capture_output=True).stdout
    return np.frombuffer(out, dtype='<f4').astype(np.float64)


def pitch_root(x, pc, octave_guess):
    """The MIDI note of the recording: pitch class from the name, octave from the sound. Over a steady stretch, how
    well the waveform matches itself one period later, for the name's note in each octave; a note an octave too low
    matches as well as the right one (two periods), so the highest octave that matches nearly as well as the best wins."""
    a = int(0.2 * RATE)
    seg = x[a:a + 12000] if len(x) > a + 12000 else x[-12000:]
    n = 6000
    score = {}
    for octv in range(octave_guess - 2, octave_guess + 3):
        m = 12 * (octv + 1) + pc
        if m < 12 or m > 120:
            continue
        tau = RATE / (440.0 * 2 ** ((m - 69) / 12.0))
        i = np.arange(n, dtype=np.float64)
        y = np.interp(i + tau, np.arange(len(seg)), seg)
        u = seg[:n]
        score[m] = float(np.dot(u, y) / (np.sqrt(np.dot(u, u) * np.dot(y, y)) + 1e-12))
    best = max(score.values())
    return max(m for m, r in score.items() if r > best - 0.08)


def trim(x, max_sec, fade_frac=0.15, floor_db=-55.0):
    peak = np.max(np.abs(x)) or 1.0
    above = np.nonzero(np.abs(x) > peak * 10 ** (-40 / 20.0))[0]
    start = max(int(above[0]) - int(0.005 * RATE), 0) if len(above) else 0
    x = x[start:]
    # the tail: where a 50 ms window's level falls under the floor for good
    w = int(0.05 * RATE)
    n = len(x) // w
    lv = np.sqrt(np.mean(x[:n * w].reshape(n, w) ** 2, axis=1) + 1e-20)
    loud = np.nonzero(20 * np.log10(lv / peak) > floor_db)[0]
    end = min(len(x), (int(loud[-1]) + 1) * w if len(loud) else len(x), int(max_sec * RATE))
    x = x[:end].copy()
    f = max(int(len(x) * fade_frac), int(0.05 * RATE))
    f = min(f, len(x))
    x[-f:] *= 0.5 + 0.5 * np.cos(np.linspace(0, math.pi, f))
    fi = min(int(0.002 * RATE), len(x))
    x[:fi] *= np.linspace(0, 1, fi)
    return x


def make_loop(x, max_sec=3.0, min_loop=0.6, max_loop=1.6, xfade=0.12):
    """A loop in the steady part: its end at 85% of the held part (or max_sec), its start where the waveform best
    matches the end's; the join crossfaded in. Returns the shortened recording and (loop start, loop end)."""
    peak = np.max(np.abs(x)) or 1.0
    above = np.nonzero(np.abs(x) > peak * 10 ** (-40 / 20.0))[0]
    start = max(int(above[0]) - int(0.005 * RATE), 0) if len(above) else 0
    x = x[start:].copy()
    fi = int(0.002 * RATE)
    x[:fi] *= np.linspace(0, 1, fi)
    # the held part ends where the level drops 12 dB under its median (the player letting go)
    w = int(0.05 * RATE)
    n = len(x) // w
    lv = np.sqrt(np.mean(x[:n * w].reshape(n, w) ** 2, axis=1) + 1e-20)
    med = np.median(lv[: max(n * 3 // 4, 1)])
    held = n
    for i in range(n - 1, 0, -1):
        if lv[i] > med * 10 ** (-12 / 20.0):
            held = i + 1
            break
    le = min(int(held * w * 0.85), int(max_sec * RATE))
    le = max(le, int((min_loop + xfade + 0.3) * RATE))
    le = min(le, len(x) - 1)
    win = 512
    ref = x[le - win:le]
    best, ls = None, None
    lo = max(le - int(max_loop * RATE), int((xfade + 0.25) * RATE))
    hi = le - int(min_loop * RATE)
    for cand in range(lo, max(hi, lo + 1)):
        seg = x[cand - win:cand]
        d = np.dot(seg, ref) / (np.sqrt(np.dot(seg, seg) * np.dot(ref, ref)) + 1e-12)
        if best is None or d > best:
            best, ls = d, cand
    xf = min(int(xfade * RATE), ls, (le - ls) // 2)
    t = np.linspace(0, 1, xf)
    x[le - xf:le] = x[le - xf:le] * np.sqrt(1 - t) + x[ls - xf:ls] * np.sqrt(t)
    return x[:le], (ls, le), best


def to_ogg(x, q):
    pcm = (np.clip(x, -1, 1) * 32767).astype('<i2').tobytes()
    out = subprocess.run(['ffmpeg', '-v', 'error', '-f', 's16le', '-ar', str(RATE), '-ac', '1', '-i', '-',
                          '-c:a', 'libvorbis', '-q:a', str(q), '-f', 'ogg', '-'], input=pcm, check=True,
                         capture_output=True).stdout
    assert out[:4] == b'OggS'
    return out


def vel_lift(vlo, vhi):
    """centibels to take off a layer's attenuation: half of md-core's velocity-squared drop at the layer's middle"""
    vc = (vlo + vhi) / 2.0
    return -0.5 * 10 * 20 * math.log10((vc / 127.0) ** 2)


# ---- the new instruments ----

def zone(k0, k1, v0, v1, s, root, e, a=0.0, lp=0, ls=-1, le=-1):
    return {'k': [k0, k1], 'v': [v0, v1], 's': s, 'r': root, 't': 0, 'sc': 100, 'lp': lp, 'a': a, 'p': 0, 'e': e,
            'ls': ls, 'le': le}


def spread(roots):
    """key ranges: each sampled note covers the keys nearest it"""
    roots = sorted(roots)
    out = []
    for i, r in enumerate(roots):
        lo = 0 if i == 0 else (roots[i - 1] + r) // 2 + 1
        hi = 127 if i == len(roots) - 1 else (r + roots[i + 1]) // 2
        out.append((lo, hi))
    return out


class Maker:
    def __init__(self):
        self.recs = []   # (bytes, frames)
        self.log = []

    def add(self, x, q):
        self.recs.append((x, q))     # squeezed in build(), once the instrument's level is set
        return len(self.recs) - 1

    def note(self, path, x):
        m = re.search(r'(?:^|_)([A-Ga-g][#b]?)(\d)(?=_|\.)', os.path.basename(path).split('__')[-1])
        pc, octv = NAMES[m.group(1).lower()], int(m.group(2))
        root = pitch_root(x, pc, octv)
        named = 12 * (octv + 1) + pc
        if root != named:
            self.log.append('%s: named %d, sounds %d' % (os.path.basename(path), named, root))
        return root


def piano(src, mk):
    layers = [('v6', 1, 55), ('v9', 56, 79), ('v12', 80, 100), ('v15', 101, 127)]
    files = sorted(f for f in os.listdir(os.path.join(src, 'piano')) if f.endswith('.flac'))
    zones = []
    for tag, v0, v1 in layers:
        notes = []
        for f in files:
            m = re.match(r'([A-G]#?)(\d)(v\d+)\.flac', f)
            if m.group(3) != tag:
                continue
            p = os.path.join(src, 'piano', f)
            x = decode(p)
            root = 12 * (int(m.group(2)) + 1) + NAMES[m.group(1).lower()]   # Salamander's own map (A0 = 21)
            secs = 8.0 - 5.0 * (root - 21) / (108 - 21)                      # 8 s at the bottom, 3 s at the top
            notes.append((root, mk.add(trim(x, secs), 5)))
        for (root, s), (k0, k1) in zip(sorted(notes), spread([r for r, _ in notes])):
            zones.append(zone(k0, k1, v0, v1, s, root, env(0.001, 0.35), a=-vel_lift(v0, v1)))
    return zones


def bass(src, mk):
    zones = []
    for tag, v0, v1 in [('mp', 1, 80), ('f', 81, 127)]:
        notes = []
        for f in sorted(os.listdir(os.path.join(src, 'bass'))):
            if not f.endswith('_%s.wav' % tag):
                continue
            p = os.path.join(src, 'bass', f)
            x = decode(p)
            root = mk.note(p, x)
            notes.append((root, mk.add(trim(x, 3.0, fade_frac=0.2), 4)))
        for (root, s), (k0, k1) in zip(sorted(notes), spread([r for r, _ in notes])):
            zones.append(zone(k0, k1, v0, v1, s, root, env(0.002, 0.12), a=-vel_lift(v0, v1)))
    return zones


def held(src, mk, sections, layers, attack, release, q=4):
    """strings and brass: sections split the keyboard (each section's own range), looped"""
    zones = []
    vdir = os.path.join(src, 'vsco')
    for tag, v0, v1 in layers:
        notes = []
        for sec, lo, hi, pat in sections:
            for f in sorted(os.listdir(vdir)):
                if not f.startswith(sec + '__') or not re.search(pat % tag, f):
                    continue
                p = os.path.join(vdir, f)
                x = decode(p)
                root = mk.note(p, x)
                if root < lo or root > hi:
                    continue
                y, (ls, le), match = make_loop(x)
                mk.log.append('%s: loop %.2f-%.2f s (match %.2f)' % (f, ls / RATE, le / RATE, match))
                notes.append((root, mk.add(y, q), ls, le))
        notes.sort()
        for (root, s, ls, le), (k0, k1) in zip(notes, spread([n[0] for n in notes])):
            zones.append(zone(k0, k1, v0, v1, s, root, env(attack, release), a=-vel_lift(v0, v1), lp=1, ls=ls, le=le))
    return zones


def strings(src, mk):
    sections = [('Cello_Section', 0, 52, r'susvib_[A-G]#?\d_%s_1'), ('Viola_Section', 53, 64, r'susvib_[A-G]#?\d_%s_1'),
                ('Violin_Section', 65, 127, r'susVib_[A-G]#?\d_%s\.wav')]
    return held(src, mk, sections, [('v1', 1, 127)], 0.12, 0.45)


def brass(src, mk):
    sections = [('Tenor_Trombone', 0, 57, r'sus_[A-G]#?\d_%s_1'), ('Trumpet', 58, 127, r'sus_[A-G]#?\d_%s_rr1')]
    return held(src, mk, sections, [('v1', 1, 84), ('v3', 85, 127)], 0.03, 0.25)


def marimba(src, mk):
    notes = []
    vdir = os.path.join(src, 'vsco')
    for f in sorted(os.listdir(vdir)):
        if f.startswith('Marimba__'):
            p = os.path.join(vdir, f)
            x = decode(p)
            root = mk.note(p, x)
            notes.append((root, mk.add(trim(x, 2.5, fade_frac=0.3), 4)))
    notes.sort()
    return [zone(k0, k1, 1, 127, s, root, env(0.001, 0.6)) for (root, s), (k0, k1) in zip(notes, spread([n[0] for n in notes]))]


MAKERS = {'piano': piano, 'bass': bass, 'strings': strings, 'brass': brass, 'marimba': marimba}


# ---- the pack ----

def gm_presets(gm_dir, wanted):
    idx = json.load(open(os.path.join(gm_dir, 'index.json')))
    fams = sorted({s['f'] for s in idx['samples']})
    blobs = {f: base64.b64decode(json.load(open(os.path.join(gm_dir, f + '.json')))['data']) for f in fams}
    out = {}
    for p in idx['presets']:
        if (p['prog'], p['bank']) in wanted:
            out[(p['prog'], p['bank'])] = p
    return idx['samples'], blobs, out


def build(src, gm_dir, levels_path, out_path):
    levels = json.load(open(levels_path)) if levels_path and os.path.exists(levels_path) else {}
    mk = Maker()
    gsamples, gblobs, gpre = gm_presets(gm_dir, {(p, b) for p, b, k, _ in SET if k == 'gm'})
    samples = []   # (bytes, frames, rate, kind)
    presets = []   # (prog, bank, zones)
    gmap = {}
    for prog, bank, kind, what in SET:
        key = 'gmd:%d' % prog if bank == 128 else 'gm:%d' % prog
        db = float(levels.get(key, 0.0))
        if kind == 'gm':
            zs = []
            for z in gpre[(prog, bank)]['z']:
                z = dict(z)
                si = z['s']
                if si not in gmap:
                    s = gsamples[si]
                    kindv = 1 if s['c'] == 'v' else 0
                    nb = s['n'] if kindv else s['len'] * 2
                    samples.append((gblobs[s['f']][s['o']:s['o'] + nb], s['len'], s['r'], kindv))
                    gmap[si] = len(samples) - 1
                z['s'] = gmap[si]
                zs.append(z)
        else:
            first = len(mk.recs)
            zs = MAKERS[kind](src, mk)
            base = len(samples)
            # the instrument's loudest recording peaks at -1 dBFS (the others keep their level against it)
            g = 0.891 / max(np.max(np.abs(x)) for x, _ in mk.recs[first:])
            for x, q in mk.recs[first:]:
                samples.append((to_ogg(x * g, q), len(x), RATE, 1))
            for z in zs:
                z['s'] = base + (z['s'] - first)
        for z in zs:
            z['a'] = z['a'] - 10.0 * db     # +1 dB is 10 cB less attenuation
        presets.append((prog, bank, zs))
        print('%-8s %-60s %3d zones %+.1f dB' % (key, what, len(zs), db))

    ns, npr = len(samples), len(presets)
    nz = sum(len(z) for _, _, z in presets)
    s_off = 9 * 4
    p_off = s_off + ns * 5 * 4
    z_off = p_off + npr * 4 * 4
    d_off = z_off + nz * 32 * 4
    data = bytearray()
    stab = bytearray()
    for b, n, r, k in samples:
        while len(data) % 4:
            data.append(0)
        stab += struct.pack('<5I', d_off + len(data), len(b), n, r, k)
        data += b
    ptab = bytearray()
    ztab = bytearray()
    zi = 0
    for prog, bank, zs in presets:
        ptab += struct.pack('<4I', prog, bank, zi, len(zs))
        for z in zs:
            f, m = z.get('f'), z.get('m')
            w = struct.pack('<4B', z['k'][0], z['k'][1], z['v'][0], z['v'][1])
            w += struct.pack('<3i', z['s'], z['r'], z['t'])
            w += struct.pack('<f', z['sc'])
            w += struct.pack('<i', 1 if z.get('lp') else 0)
            w += struct.pack('<2f', z['a'], z['p'])
            w += struct.pack('<8f', *z['e'])
            w += struct.pack('<2i', z.get('ls', -1), z.get('le', -1))
            w += struct.pack('<i3f', 1 if f else 0, *(f or [0, 0, 0]))
            w += struct.pack('<i6f', 1 if m else 0, *(m or [0] * 6))
            w += struct.pack('<3i', z.get('o', 0), z.get('x') or 0, 0)
            assert len(w) == 128
            ztab += w
            zi += 1
    with open(out_path, 'wb') as fo:
        fo.write(b'MDGM' + struct.pack('<8I', 1, ns, npr, nz, s_off, p_off, z_off, d_off))
        fo.write(stab)
        fo.write(ptab)
        fo.write(ztab)
        fo.write(data)
    pcm = sum(n * 2 * (RATE / r if k or r > RATE else 1) for _, n, r, k in samples)   # 16-bit, Ogg made at 32 kHz
    for line in mk.log:
        print('  ' + line)
    print('%s: %d recordings, %d sounds, %d zones, %.1f MB; about %.1f MB once every sound is prepared'
          % (out_path, ns, npr, nz, os.path.getsize(out_path) / 1e6, pcm / 1e6))


# ---- the test phrase and the loudness ----

# 4 bars at 100 bpm (2.4 s a bar) in A minor: Am F C G.
CHORDS = [[57, 60, 64], [53, 57, 60], [55, 60, 64], [55, 59, 62]]
ROOTS = [45, 41, 48, 43]
LINE = [(0, 76, 1), (1, 74, 0.5), (1.5, 72, 0.5), (2, 72, 1.5), (3.5, 71, 0.5),
        (4, 69, 1), (5, 72, 1), (6, 76, 2), (8, 79, 1), (9, 77, 0.5), (9.5, 76, 0.5), (10, 74, 1.5), (11.5, 71, 0.5),
        (12, 74, 2), (14, 71, 2)]
BEAT = 0.6


def phrase(code):
    """the md_render score for one sound: chords and a line suited to its part"""
    lines = ['rate %d' % RATE, 'length 12']
    prog = None if code.startswith('gmd:') else int(code.split(':')[1])
    if prog is None:
        lines.append('set kit %s' % code)
        for bar in range(4):
            for b in range(8):
                t = bar * 2.4 + b * 0.3
                if b in (0, 3, 4):
                    lines.append('kick %.3f 0.9' % t)
                if b in (2, 6):
                    lines.append('snare %.3f 0.85' % t)
                lines.append('hat %.3f %.2f 0' % (t, 0.5 if b % 2 else 0.7))
            if bar == 3:
                for i, m in enumerate([50, 47, 45, 43]):
                    lines.append('tom %.3f %d 0.8' % (bar * 2.4 + 1.2 + i * 0.3, m))
        lines.append('crash 0 0.8')
        return '\n'.join(lines) + '\n'
    inst = 'gm:%d' % prog
    if prog in (32, 33):   # bass: a line
        for bar, r in enumerate(ROOTS):
            for i, (o, d) in enumerate([(0, 0.55), (0, 0.25), (7, 0.55), (12, 0.25), (7, 0.55), (0, 0.55)]):
                t = bar * 2.4 + [0, 0.6, 0.9, 1.5, 1.8, 2.1][i]
                lines.append('inst %s bass %.3f %d %.2f %.2f' % (inst, t, r + o - (12 if r > 44 else 0), d, 0.85 if i == 0 else 0.7))
        return '\n'.join(lines) + '\n'
    if prog == 12:         # marimba: broken chords and the line an octave up
        for bar, ch in enumerate(CHORDS):
            for i in range(8):
                m = ch[[0, 1, 2, 1][i % 4]] + (12 if i >= 4 else 0)
                lines.append('inst %s arp %.3f %d 0.28 0.75' % (inst, bar * 2.4 + i * 0.3, m))
        for b, m, d in LINE[::2]:
            lines.append('inst %s arp %.3f %d %.2f 0.85' % (inst, b * BEAT, m + 12, d * BEAT))
        return '\n'.join(lines) + '\n'
    held_chords = prog in (16, 48, 52)
    for bar, ch in enumerate(CHORDS):
        if held_chords:
            for m in ch:
                lines.append('inst %s pad %.3f %d 2.35 0.7' % (inst, bar * 2.4, m))
        else:
            for k in (0, 1.2):
                for m in ch:
                    lines.append('inst %s pad %.3f %d 1.1 0.7' % (inst, bar * 2.4 + k, m))
    for b, m, d in LINE:
        lines.append('inst %s lead %.3f %d %.2f 0.85' % (inst, b * BEAT, m, d * BEAT * 0.95))
    return '\n'.join(lines) + '\n'


def render(md_render, pack, code, wav, output=None):
    with tempfile.NamedTemporaryFile('w', suffix='.txt', delete=False) as f:
        f.write(phrase(code))
        score = f.name
    env_ = dict(os.environ, MD_GM=pack)
    if output:
        env_['MD_OUTPUT'] = output
    subprocess.run([md_render, score, wav], check=True, env=env_, capture_output=True)
    os.unlink(score)


def lufs(wav):
    r = subprocess.run(['ffmpeg', '-v', 'info', '-nostats', '-i', wav, '-af', 'ebur128', '-f', 'null', '-'],
                       capture_output=True, text=True).stderr
    m = re.findall(r'I:\s+(-?[\d.]+) LUFS', r)
    return float(m[-1])


def levels(pack, md_render, out):
    old = json.load(open(out)) if os.path.exists(out) else {}
    new = {}
    with tempfile.TemporaryDirectory() as d:
        for prog, bank, kind, what in SET:
            key = 'gmd:%d' % prog if bank == 128 else 'gm:%d' % prog
            wav = os.path.join(d, 'x.wav')
            render(md_render, pack, key, wav)
            l = lufs(wav)
            new[key] = round(old.get(key, 0.0) + TARGET_LUFS - l, 1)
            print('%-8s %6.1f LUFS -> %+.1f dB' % (key, l, new[key]))
    json.dump(new, open(out, 'w'), indent=1, sort_keys=True)


AUDITION = [('piano', 'gm:0'), ('finger_bass', 'gm:33'), ('strings', 'gm:48'), ('brass', 'gm:61'), ('marimba', 'gm:12')]


def audition(lite_pack, gm_pack, md_render, out_dir):
    """name_new.wav (the Lite pack) beside name_now.wav (today's GeneralUser GS pack, md-gm.pack): the same phrase,
    the handheld's own headphone sound (MD_OUTPUT=handheld), both then set to -20 LUFS, 16-bit stereo at 32 kHz"""
    os.makedirs(out_dir, exist_ok=True)
    with tempfile.TemporaryDirectory() as d:
        for name, code in AUDITION:
            for tag, pack in (('new', lite_pack), ('now', gm_pack)):
                raw = os.path.join(d, 'raw.wav')
                render(md_render, pack, code, raw, 'handheld')
                gain = TARGET_LUFS - lufs(raw)
                out = os.path.join(out_dir, '%s_%s.wav' % (name, tag))
                subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', raw, '-af', 'volume=%.2fdB' % gain, '-c:a', 'pcm_s16le', out],
                               check=True)
                peak = re.findall(r'Peak level dB:\s+(-?[\d.inf]+)', subprocess.run(
                    ['ffmpeg', '-v', 'info', '-i', out, '-af', 'astats', '-f', 'null', '-'], capture_output=True, text=True).stderr)
                print('%-20s %s %+5.1f dB to %.1f LUFS, peak %s dBFS, %.1f s' % (os.path.basename(out), code, gain, lufs(out),
                      peak[-1] if peak else '?', os.path.getsize(out) / (RATE * 4.0)))


# ---- the full app's set: GeneralUser GS with Lite's five new recordings ----

FULL_SWAP = [0, 12, 33, 48, 61]   # bank 0 programs taken from Lite's pack


def read_pack(path):
    b = open(path, 'rb').read()
    assert b[:4] == b'MDGM', path
    _, ns, npr, nz, s_off, p_off, z_off, d_off = struct.unpack('<8I', b[4:36])
    samples = []
    for i in range(ns):
        off, n, frames, rate, kind = struct.unpack('<5I', b[s_off + 20 * i:s_off + 20 * i + 20])
        samples.append((b[off:off + n], frames, rate, kind))   # off: from the file's start
    presets = []
    for i in range(npr):
        prog, bank, z0, zn = struct.unpack('<4I', b[p_off + 16 * i:p_off + 16 * i + 16])
        presets.append((prog, bank, [bytearray(b[z_off + 128 * j:z_off + 128 * j + 128]) for j in range(z0, z0 + zn)]))
    return samples, presets


def full(gm_pack, lite_pack, levels_path, out_path):
    gs, gp = read_pack(gm_pack)
    ls, lp = read_pack(lite_pack)
    lite = {(prog, bank): zs for prog, bank, zs in lp}
    lv = json.load(open(levels_path)) if os.path.exists(levels_path) else {}
    for prog in FULL_SWAP:
        assert (prog, 0) in lite, 'Lite pack has no program %d' % prog
    samples, smap, presets = [], {}, []
    for prog, bank, zs in gp:
        src, sset = (lite[(prog, bank)], ls) if bank == 0 and prog in FULL_SWAP else (zs, gs)
        key = 'gmd:%d' % prog if bank == 128 else 'gm:%d' % prog
        db = lv.get(key, 0.0)
        out = []
        for z in src:
            z = bytearray(z)
            si = struct.unpack('<i', z[4:8])[0]
            k = (id(sset), si)
            if k not in smap:
                smap[k] = len(samples)
                samples.append(sset[si])
            z[4:8] = struct.pack('<i', smap[k])
            sc = struct.unpack('<f', z[16:20])[0]
            if sc > 1200 and 0 <= sc - 65536 <= 1200:   # 6 zones (applause, 2 kits' sound effects) carry 65546, a
                z[16:20] = struct.pack('<f', sc - 65536)  # misread 10: high notes then play far too fast, as noise
            a = struct.unpack('<f', z[24:28])[0]
            z[24:28] = struct.pack('<f', a - 10.0 * db)   # attenuation in centibels: a louder sound has less
            out.append(bytes(z))
        presets.append((prog, bank, out))
    ns, npr, nz = len(samples), len(presets), sum(len(zs) for _, _, zs in presets)
    s_off = 36
    p_off = s_off + 20 * ns
    z_off = p_off + 16 * npr
    d_off = z_off + 128 * nz
    stab, ptab, ztab, data = b'', b'', b'', b''
    for blob, frames, rate, kind in samples:
        stab += struct.pack('<5I', d_off + len(data), len(blob), frames, rate, kind)
        data += blob
    zi = 0
    for prog, bank, zs in presets:
        ptab += struct.pack('<4I', prog, bank, zi, len(zs))
        ztab += b''.join(zs)
        zi += len(zs)
    with open(out_path, 'wb') as fo:
        fo.write(b'MDGM' + struct.pack('<8I', 1, ns, npr, nz, s_off, p_off, z_off, d_off) + stab + ptab + ztab + data)
    print('%s: %d recordings, %d sounds (%d from Lite), %d zones, %.1f MB'
          % (out_path, ns, npr, len(FULL_SWAP), nz, os.path.getsize(out_path) / 1e6))


def levels_all(pack, md_render, out):
    """levels for every sound in the pack; one that makes no sound in its phrase keeps its old change"""
    old = json.load(open(out)) if os.path.exists(out) else {}
    new = {}
    _, presets = read_pack(pack)
    with tempfile.TemporaryDirectory() as d:
        for prog, bank, _ in presets:
            key = 'gmd:%d' % prog if bank == 128 else 'gm:%d' % prog
            wav = os.path.join(d, 'x.wav')
            render(md_render, pack, key, wav)
            try:
                l = lufs(wav)
            except IndexError:
                l = None
            if l is None or l < -60:
                new[key] = old.get(key, 0.0)
                print('%-8s  quiet: kept %+.1f dB' % (key, new[key]))
                continue
            new[key] = round(old.get(key, 0.0) + TARGET_LUFS - l, 1)
            print('%-8s %6.1f LUFS -> %+.1f dB' % (key, l, new[key]))
    json.dump(new, open(out, 'w'), indent=1, sort_keys=True)


if __name__ == '__main__':
    a = sys.argv[1:]
    if a[:1] == ['build'] and len(a) == 5:
        build(a[1], a[2], a[3], a[4])
    elif a[:1] == ['levels'] and len(a) == 4:
        levels(a[1], a[2], a[3])
    elif a[:1] == ['audition'] and len(a) == 5:
        audition(a[1], a[2], a[3], a[4])
    elif a[:1] == ['full'] and len(a) == 5:
        full(a[1], a[2], a[3], a[4])
    elif a[:1] == ['levels-all'] and len(a) == 4:
        levels_all(a[1], a[2], a[3])
    elif a[:1] == ['phrase'] and len(a) == 2:
        sys.stdout.write(phrase(a[1]))
    else:
        sys.exit(__doc__)
