#!/usr/bin/env python3
"""make_gm_pack.py: the phone's sampled instruments (sounds/gm, GeneralUser GS 2.0.3 repacked by
tools/make_soundset.py) as one file the handheld reads quickly: md-gm.pack.

    python3 make_gm_pack.py ../../sounds/gm md-gm.pack

The recordings are copied as they are (Ogg Vorbis, or plain 16-bit for the short ones); only the index changes,
from JSON to fixed-size little-endian records, so the handheld needn't parse a megabyte of JSON. See core/md_gm.c.

Layout (every number 4 bytes, little-endian):
  header   'MDGM', version 1, samples, presets, zones, then the offsets of the three tables
  samples  offset in this file, bytes, frames, sample rate, kind (0 plain 16-bit, 1 Ogg Vorbis)
  presets  program, bank (128: drum kit), first zone, zones
  zones    32 words: keys lo/hi and velocities lo/hi (a byte each), sample, root key, tune (cents), scale tuning,
           loop on, attenuation (cB), pan, envelope [8], loop start, loop end, filter on, filter [3],
           mod envelope on, mod envelope [6], start offset, exclusive class, 0
"""
import json
import os
import struct
import sys
import base64


def main():
    src, out = sys.argv[1], sys.argv[2]
    idx = json.load(open(os.path.join(src, 'index.json')))
    fams = sorted({s['f'] for s in idx['samples']})
    blobs = {f: base64.b64decode(json.load(open(os.path.join(src, f + '.json')))['data']) for f in fams}

    ns, npr = len(idx['samples']), len(idx['presets'])
    nz = sum(len(p['z']) for p in idx['presets'])
    head = 9 * 4
    s_off = head
    p_off = s_off + ns * 5 * 4
    z_off = p_off + npr * 4 * 4
    d_off = z_off + nz * 32 * 4

    # the recordings, each family's bytes in turn
    data = bytearray()
    fam_at = {}
    for f in fams:
        while len(data) % 4: data.append(0)
        fam_at[f] = d_off + len(data)
        data += blobs[f]

    samples = bytearray()
    for s in idx['samples']:
        kind = 1 if s['c'] == 'v' else 0
        nb = s['n'] if kind else s['len'] * 2
        start = fam_at[s['f']] + s['o']
        if kind:
            b = blobs[s['f']][s['o']:s['o'] + 64]
            assert b[:4] == b'OggS', s
            i = b.find(b'\x01vorbis')
            rate = struct.unpack_from('<I', b, i + 12)[0]
            if rate != s['r']:
                print('note: a recording is stored at', rate, 'Hz, played as', s['r'], file=sys.stderr)
        else:
            assert s['o'] % 2 == 0, s
        samples += struct.pack('<5I', start, nb, s['len'], s['r'], kind)

    presets = bytearray()
    zones = bytearray()
    zi = 0
    for p in idx['presets']:
        presets += struct.pack('<4I', p['prog'], p['bank'], zi, len(p['z']))
        for z in p['z']:
            f = z.get('f')
            m = z.get('m')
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
            assert len(w) == 128, len(w)
            zones += w
            zi += 1

    with open(out, 'wb') as fo:
        fo.write(b'MDGM' + struct.pack('<8I', 1, ns, npr, nz, s_off, p_off, z_off, d_off))
        fo.write(samples)
        fo.write(presets)
        fo.write(zones)
        fo.write(data)
    print('%s: %d recordings, %d instruments and kits, %d zones, %d KB' % (out, ns, npr, nz, os.path.getsize(out) // 1024))


if __name__ == '__main__':
    main()
