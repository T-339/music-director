"""Compare md-core with the web app's own sound, case by case.

Renders every test case twice, with md-core (build/md_render) and with the web app's code in
headless Chromium (tools/web_render.js), then compares:
  level     overall loudness (RMS of the mono mix), dB difference
  envelope  how the loudness moves over time (20 ms steps), average dB difference
  spectrum  the tone (energy in octave bands), largest dB difference in the bands that matter

Run from handheld/:  python3 tools/compare.py [case-name-filter]
Needs numpy, Node with Playwright, and Chromium."""
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
BUILD = os.path.join(ROOT, 'build')
DRY = 'set reverb 0\nset delay 0\n'

INSTS = ['synth', 'guitar', 'square', 'brass', 'bell', 'pluck', 'supersaw', 'organ', 'nylon', 'twang', 'lofi', 'choir']
CASES = {}
for i in INSTS:
    CASES['inst-' + i] = DRY + f'length 2.5\ninst {i} lead 0 57 0.6 0.9\ninst {i} lead 0.8 64 0.4 0.7\n'
CASES['inst-synth-wet'] = 'length 3.5\ninst synth lead 0 57 0.6 0.9\n'
CASES['organ-verb'] = 'set delay 0\nlength 3\ninst organ lead 0 64 0.3 0.9\n'          # the reverb on a pure tone
CASES['synth-echo'] = 'set reverb 0\nlength 3\ninst synth lead 0 57 0.6 0.9\n'       # echo repeats that overlap
CASES['strum-nylon'] = DRY + 'length 3\nstrum 0 52 0,4,7,11,14 1 0.9 nylon acoustic\n'
CASES['strum-twang'] = DRY + 'length 3\nstrum 0 52 0,4,7,12 1 0.9 twang guitar\n'
for p in ['saw', 'choir', 'supersaw', 'drawbar', 'organ', 'strings']:
    CASES['pad-' + p] = DRY + f'set pad_inst {p}\nlength 4.5\npad 0 60 2 0.8\npad 0 64 2 0.8\npad 0 67 2 0.8\n'
for b in ['pulse', 'sub', 'pick', 'upright', 'grit']:
    CASES['bass-' + b] = DRY + f'set bass_inst {b}\nlength 2\nbass 0 36 0.4 1\nbass 0.5 43 0.25 0.8\n'
CASES['power-open'] = DRY + 'length 2\npower 0 40 0.5 1 0\n'
CASES['power-mute'] = DRY + 'length 1.5\npower 0 40 0.15 1 1\n'
for k in ['gated', 'tight', 'heavy', 'brushes', 'industrial']:
    CASES['kick-' + k] = DRY + f'set kit {k}\nset gate 0\nlength 1\nkick 0 1\n'
    CASES['snare-' + k] = DRY + f'set kit {k}\nset gate 0\nlength 1\nsnare 0 1\n'
    CASES['hat-' + k] = DRY + f'set kit {k}\nlength 1\nhat 0 1 0\n'
    CASES['openhat-' + k] = DRY + f'set kit {k}\nlength 1\nhat 0 1 1\n'
CASES['snare-gated-verb'] = 'set delay 0\nlength 1.5\nsnare 0 1\n'
CASES['crash'] = DRY + 'length 2.5\ncrash 0 1\n'
CASES['tom'] = DRY + 'length 1\ntom 0 45 1\n'
CASES['kick-duck-bass'] = DRY + 'length 2\nbass 0 36 1.5 1\nkick 0.5 1\n'


def band_demo():
    """Four bars of a full band at 118 bpm: notes fall between samples and voices overlap, which single-note
    cases miss (it caught a click at note starts and the softer noise of Chromium's in-between starts)."""
    b = 60 / 118
    s = b / 4
    lines = [f'length {16 * b + 2.5:.2f}', 'crash 0 0.8']
    for bar in range(4):
        t0, root = bar * 4 * b, [45, 41, 48, 43][bar]
        lines += [f'kick {t0 + k * b:.3f} 1' for k in range(4)]
        lines += [f'snare {t0 + k * b:.3f} 1' for k in (1, 3)]
        lines += [f'hat {t0 + k * s:.3f} {0.7 if k % 2 else 0.4} {1 if k == 14 else 0}' for k in range(16)]
        lines += [f'bass {t0 + k * 2 * s:.3f} {root - 12 + (12 if k % 4 == 3 else 0)} {s * 1.6:.3f} 0.9' for k in range(8)]
        lines += [f'pad {t0:.3f} {root + 12 + iv - (1 if iv == 4 and bar in (0, 3) else 0)} {4 * b:.3f} 0.7' for iv in (0, 4, 7)]
        lines += [f'inst synth lead {t0 + k * 2 * s:.3f} {m - (12 if bar % 2 else 0)} {s * 1.5:.3f} 0.8'
                  for k, m in enumerate([69, 72, 76, 74, 72, 69, 67, 69])]
    return '\n'.join(lines) + '\n'


CASES['band-demo'] = band_demo()

# The plucked strings start from random noise, so one take of each is a coin toss: these cases are
# rendered several times with different seeds on both sides, and the takes are averaged.
RANDOM = ('inst-pluck', 'inst-nylon', 'inst-twang', 'strum-', 'bass-upright')
TAKES = 6


def read_wav(path):
    with open(path, 'rb') as f:
        b = f.read()
    fmt = int.from_bytes(b[20:22], 'little')
    pos = 12
    while pos < len(b):
        cid, size = b[pos:pos + 4], int.from_bytes(b[pos + 4:pos + 8], 'little')
        if cid == b'data':
            raw = b[pos + 8:pos + 8 + size]
            break
        pos += 8 + size
    a = np.frombuffer(raw, dtype='<f4') if fmt == 3 else np.frombuffer(raw, dtype='<i2') / 32768.0
    return a.reshape(-1, 2).astype(np.float64)


def db(x):
    return 20 * np.log10(np.maximum(x, 1e-9))


def measure(st, rate=44100):
    """Power figures for one take: mean square, per-20 ms mean squares, octave-band shares."""
    mono = st.mean(axis=1)
    hop = int(rate * 0.02)
    n = len(mono) // hop
    env = np.mean(mono[:n * hop].reshape(n, hop) ** 2, axis=1)
    spec = np.abs(np.fft.rfft(mono * np.hanning(len(mono)))) ** 2
    freqs = np.fft.rfftfreq(len(mono), 1 / rate)
    edges = [31.25 * 2 ** k for k in range(11)]   # octave bands 31 Hz to 16 kHz
    bands = np.array([spec[(freqs >= edges[k]) & (freqs < edges[k + 1])].sum() for k in range(10)])
    return np.mean(mono ** 2), env, bands / max(bands.sum(), 1e-20)


def measure_takes(takes):
    """Average the power figures of several takes, then turn them into dB."""
    ms = [measure(t) for t in takes]
    n = min(len(m[1]) for m in ms)
    level = np.mean([m[0] for m in ms])
    env = np.mean([m[1][:n] for m in ms], axis=0)
    bands = np.mean([m[2] for m in ms], axis=0)
    return db(np.sqrt(level)), db(np.sqrt(env)), 10 * np.log10(np.maximum(bands, 1e-12))


def compare(a, b):
    """a and b are lists of takes (usually one each)."""
    la, ea, ba = measure_takes(a)
    lb, eb, bb = measure_takes(b)
    n = min(len(ea), len(eb))
    ea, eb = ea[:n], eb[:n]
    top = max(ea.max(), eb.max())
    m = (ea > top - 40) | (eb > top - 40)
    env = float(np.mean(np.abs(np.clip(ea[m], top - 60, None) - np.clip(eb[m], top - 60, None)))) if m.any() else 0.0
    mb = (ba > -30) | (bb > -30)
    spec = float(np.max(np.abs(ba[mb] - bb[mb]))) if mb.any() else 0.0
    return la - lb, env, spec


# sampled sounds (js/26-samples.js): the phone's General MIDI instruments and kits, from the sample pack
for n, m in [(0, 60), (5, 67), (40, 72), (11, 72), (56, 65), (73, 79)]:
    CASES[f'gm-inst-{n}'] = DRY + f'length 3\ninst gm:{n} lead 0 {m} 0.6 0.9\ninst gm:{n} lead 0.8 {m - 7} 0.4 0.5\ninst gm:{n} lead 1.4 {m + 5} 1 1.1\n'
CASES['gm-inst-0-low'] = DRY + 'length 3\ninst gm:0 lead 0 36 0.6 0.9\ninst gm:0 lead 0.5 31 1 0.3\n'
CASES['gm-verb'] = 'set delay 0\nlength 4\ninst gm:40 lead 0 69 0.8 0.9\n'
CASES['gm-strum-25'] = DRY + 'length 3\nstrum 0 52 0,4,7,12 1 0.9 gm:25 acoustic\n'
CASES['gm-pad-48'] = DRY + 'set pad_inst gm:48\nlength 4.5\npad 0 60 2 0.8\npad 0 64 2 0.8\npad 0 67 2 0.8\n'
CASES['gm-pad-89'] = DRY + 'set pad_inst gm:89\nlength 4.5\npad 0 60 2 0.8\npad 0 67 2 0.8\n'
CASES['gm-bass-33'] = DRY + 'set bass_inst gm:33\nlength 2\nbass 0 36 0.4 1\nbass 0.5 43 0.25 0.8\n'
CASES['gm-bass-38'] = DRY + 'set bass_inst gm:38\nlength 2\nbass 0 36 0.4 1\nbass 0.5 43 0.25 0.8\n'
CASES['gm-power-open'] = DRY + 'set gtr_tone gm:30\nlength 2\npower 0 40 0.5 1 0\n'
CASES['gm-power-mute'] = DRY + 'set gtr_tone gm:30\nlength 1.5\npower 0 40 0.15 1 1\npower 0.25 40 0.15 1 1\n'
for k in [0, 16, 25, 40]:
    CASES[f'gm-kit-{k}'] = DRY + f'set kit gmd:{k}\nset gate 0\nlength 2.5\nkick 0 1\nsnare 0.25 0.9\nhat 0.5 0.8 1\nhat 0.625 0.8 0\ntom 0.75 50 0.8\ncrash 1 0.9\n'
CASES['gm-kit-gate'] = 'set delay 0\nset kit gmd:0\nset gate 1\nlength 2\nsnare 0 1\n'
def takes(name):
    """The file names of a case's takes."""
    return [f'{name}@{s}' for s in range(1, TAKES + 1)] if name.startswith(RANDOM) else [name]


LIMITS = (1.5, 2.5, 4.0)   # level dB, envelope dB, spectrum dB


def main():
    flt = sys.argv[1] if len(sys.argv) > 1 else ''
    names = [k for k in CASES if flt in k]
    sdir = os.path.join(BUILD, 'scores')
    os.makedirs(sdir, exist_ok=True)
    for d in ('md', 'web'):
        os.makedirs(os.path.join(BUILD, d), exist_ok=True)
    paths = []
    for k in names:
        for tk in takes(k):
            p = os.path.join(sdir, tk + '.txt')
            seed = tk.split('@')[1] if '@' in tk else '12345'
            with open(p, 'w') as f:
                f.write(f'seed {seed}\n' + CASES[k])
            paths.append(p)
            subprocess.run([os.path.join(BUILD, 'md_render'), p, os.path.join(BUILD, 'md', tk + '.wav')], check=True)
    subprocess.run(['node', os.path.join(HERE, 'web_render.js'), os.path.join(BUILD, 'web')] + paths, check=True)
    fails = 0
    print(f'{"case":24} {"level":>7} {"envelope":>9} {"spectrum":>9}')
    for k in names:
        md = [read_wav(os.path.join(BUILD, 'md', tk + '.wav')) for tk in takes(k)]
        web = [read_wav(os.path.join(BUILD, 'web', tk + '.wav')) for tk in takes(k)]
        dl, de, ds = compare(md, web)
        bad = abs(dl) > LIMITS[0] or de > LIMITS[1] or ds > LIMITS[2]
        fails += bad
        note = f'  ({len(md)} takes)' if len(md) > 1 else ''
        print(f'{k:24} {dl:+6.1f}dB {de:8.1f}dB {ds:8.1f}dB {"  <-- differs" if bad else ""}{note}')
    print(f'\n{len(names) - fails} of {len(names)} cases match the web version '
          f'(level within {LIMITS[0]} dB, envelope {LIMITS[1]} dB, spectrum {LIMITS[2]} dB)')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
