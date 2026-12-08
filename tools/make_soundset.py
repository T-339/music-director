#!/usr/bin/env python3
"""Turn a SoundFont (.sf2) into the music director's own small sound set.

    python3 tools/make_soundset.py GeneralUser-GS.sf2 sounds/gm

Writes sounds/gm/index.json (the instruments: which recording plays for which
note, its tuning, loop and envelope) and one .json file per instrument family
(the recordings, squeezed with Ogg Vorbis; very short ones kept as plain
16-bit). The player in js/26-samples.js only downloads the family files an
instrument needs, the first time you pick it.

Only bank 0 (the 128 General MIDI instruments) and bank 128 (drum kits) are
kept. Needs ffmpeg with libvorbis.
"""
import base64, json, os, struct, subprocess, sys, tempfile

GEN_NAMES = {0: 'startAddrsOffset', 1: 'endAddrsOffset', 2: 'startloopAddrsOffset', 3: 'endloopAddrsOffset',
             4: 'startAddrsCoarseOffset', 8: 'initialFilterFc', 9: 'initialFilterQ', 11: 'modEnvToFilterFc',
             12: 'endAddrsCoarseOffset', 17: 'pan', 25: 'delayModEnv', 26: 'attackModEnv', 27: 'holdModEnv',
             28: 'decayModEnv', 29: 'sustainModEnv', 30: 'releaseModEnv', 33: 'delayVolEnv', 34: 'attackVolEnv',
             35: 'holdVolEnv', 36: 'decayVolEnv', 37: 'sustainVolEnv', 38: 'releaseVolEnv', 39: 'keynumToVolEnvHold',
             40: 'keynumToVolEnvDecay', 41: 'instrument', 43: 'keyRange', 44: 'velRange', 45: 'startloopAddrsCoarseOffset',
             48: 'initialAttenuation', 50: 'endloopAddrsCoarseOffset', 51: 'coarseTune', 52: 'fineTune', 53: 'sampleID',
             54: 'sampleModes', 56: 'scaleTuning', 57: 'exclusiveClass', 58: 'overridingRootKey'}
DEFAULTS = {8: 13500, 25: -12000, 26: -12000, 27: -12000, 28: -12000, 30: -12000, 33: -12000, 34: -12000,
            35: -12000, 36: -12000, 38: -12000, 56: 100, 58: -1}
# generators that only mean something at instrument level (a preset can't add to them)
INST_ONLY = {0, 1, 2, 3, 4, 12, 45, 50, 54, 57, 58, 53, 43, 44, 41}
FAMILIES = ['piano', 'chromatic', 'organ', 'guitar', 'bass', 'strings', 'ensemble', 'brass', 'reed', 'pipe',
            'synthlead', 'synthpad', 'synthfx', 'ethnic', 'percussive', 'sfx']
PAD = 1024     # frames added after each recording (see main)
SMALL = 6000   # recordings shorter than this many frames stay as plain 16-bit (Vorbis smears tiny loops)


def chunks(data, off, end):
    while off < end:
        cid, size = data[off:off + 4].decode('latin1'), struct.unpack_from('<I', data, off + 4)[0]
        yield cid, off + 8, size
        off += 8 + size + (size & 1)


def parse(path):
    data = open(path, 'rb').read()
    assert data[0:4] == b'RIFF' and data[8:12] == b'sfbk', 'not a SoundFont'
    lists = {}
    for cid, o, size in chunks(data, 12, len(data)):
        if cid == 'LIST':
            lists[data[o:o + 4].decode()] = {c: (oo, s) for c, oo, s in chunks(data, o + 4, o + size)}
    smpl_off, smpl_size = lists['sdta']['smpl']
    pd = lists['pdta']

    def recs(name, fmt):
        o, size = pd[name]; n = struct.calcsize(fmt)
        return [struct.unpack_from(fmt, data, o + i * n) for i in range(size // n)]

    phdr = recs('phdr', '<20sHHHIII'); pbag = recs('pbag', '<HH'); pgen = recs('pgen', '<HH')
    inst = recs('inst', '<20sH'); ibag = recs('ibag', '<HH'); igen = recs('igen', '<HH')
    shdr = recs('shdr', '<20sIIIIIBbHH')
    return data, smpl_off, smpl_size, phdr, pbag, pgen, inst, ibag, igen, shdr


def gen_value(oper, raw):
    if oper in (43, 44):
        return (raw & 0xff, raw >> 8)
    if oper in (41, 53, 54, 56, 57, 58) and oper != 58:
        return raw
    return struct.unpack('<h', struct.pack('<H', raw))[0]


def zones(bags, gens, first, last, terminal):
    """Return (global_gens, [zone_gens]) for bags first..last-1."""
    out, glob = [], {}
    for b in range(first, last):
        g0, g1 = bags[b][0], bags[b + 1][0]
        z = {}
        for oper, raw in gens[g0:g1]:
            z[oper] = gen_value(oper, raw)
        if terminal in z:
            out.append(z)
        elif b == first:
            glob = z
    return glob, out


def flatten(sf):
    data, smpl_off, smpl_size, phdr, pbag, pgen, inst, ibag, igen, shdr = sf
    presets = []
    for i in range(len(phdr) - 1):
        name, prog, bank, bag0 = phdr[i][0].split(b'\0')[0].decode('latin1').strip(), phdr[i][1], phdr[i][2], phdr[i][3]
        if bank not in (0, 128):
            continue
        pglob, pz = zones(pbag, pgen, bag0, phdr[i + 1][3], 41)
        flat = []
        for p in pz:
            P = dict(pglob); P.update(p)
            ii = P[41]; iglob, iz = zones(ibag, igen, inst[ii][1], inst[ii + 1][1], 53)
            for z in iz:
                I = dict(DEFAULTS); I.update(iglob); I.update(z)
                klo, khi = I.get(43, (0, 127)); vlo, vhi = I.get(44, (0, 127))
                pk = P.get(43, (0, 127)); pv = P.get(44, (0, 127))
                klo, khi, vlo, vhi = max(klo, pk[0]), min(khi, pk[1]), max(vlo, pv[0]), min(vhi, pv[1])
                if klo > khi or vlo > vhi:
                    continue
                val = lambda g: I.get(g, DEFAULTS.get(g, 0)) + (0 if g in INST_ONLY else P.get(g, 0))
                s = I[53]; sh = shdr[s]
                s_start, s_end, s_ls, s_le, rate, opitch, pcorr = sh[1], sh[2], sh[3], sh[4], sh[5], sh[6], sh[7]
                start = val(0) + 32768 * val(4); end = (s_end - s_start) + val(1) + 32768 * val(12)
                ls = (s_ls - s_start) + val(2) + 32768 * val(45); le = (s_le - s_start) + val(3) + 32768 * val(50)
                root = I.get(58, -1)
                if root < 0:
                    root = opitch if opitch <= 127 else 60
                zone = {'k': [klo, khi], 'v': [vlo, vhi], 's': s, 'r': root,
                        't': val(51) * 100 + val(52) + pcorr, 'sc': val(56),
                        'lp': 1 if (I.get(54, 0) & 1) else 0,
                        'a': round(val(48) * 0.4, 1), 'p': round(max(-500, min(500, val(17))) / 500, 3),
                        'e': [val(33), val(34), val(35), val(36), max(0, min(1440, val(37))), val(38), val(39), val(40)]}
                if start: zone['o'] = start
                if end != s_end - s_start: zone['end'] = end
                if zone['lp']: zone['ls'], zone['le'] = ls, le
                fc, mfc = val(8), val(11)
                if fc < 13000 or mfc:
                    zone['f'] = [fc, val(9), mfc]
                    if mfc: zone['m'] = [val(25), val(26), val(27), val(28), max(0, min(1000, val(29))), val(30)]
                if I.get(57): zone['x'] = I[57]
                flat.append(zone)
        if flat:
            presets.append({'name': name, 'prog': prog, 'bank': bank, 'z': flat})
    return presets


def encode(pcm, rate, tmp):
    """Ogg Vorbis bytes for a mono 16-bit recording."""
    raw = os.path.join(tmp, 'in.raw'); out = os.path.join(tmp, 'out.ogg')
    open(raw, 'wb').write(pcm)
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(rate), '-ac', '1', '-i', raw,
                    '-c:a', 'libvorbis', '-q:a', '4', out], check=True)
    return open(out, 'rb').read()


def main(src, dest):
    sf = parse(src)
    data, smpl_off, smpl_size, shdr = sf[0], sf[1], sf[2], sf[9]
    presets = flatten(sf)
    owner = {}   # recording -> family file of the first instrument that uses it
    for p in sorted(presets, key=lambda p: (p['bank'], p['prog'])):
        fam = 'drums' if p['bank'] == 128 else FAMILIES[p['prog'] // 8]
        p['f'] = fam
        for z in p['z']:
            owner.setdefault(z['s'], fam)
    os.makedirs(dest, exist_ok=True)
    files, samples = {}, {}
    with tempfile.TemporaryDirectory() as tmp:
        for s in sorted(owner):
            sh = shdr[s]; start, end, rate = sh[1], sh[2], sh[5]
            pcm = data[smpl_off + start * 2: smpl_off + end * 2]
            # Vorbis decoders can drop a few frames at the very end, and loops often end within a few frames of the
            # end, so: after a loop, carry the loop on for PAD frames; after a one-shot, add PAD frames of silence.
            ls, le = sh[3] - start, sh[4] - start
            if 0 <= ls < le <= end - start and le - ls >= 8:
                loop = pcm[ls * 2: le * 2]; tail = loop * (PAD // (le - ls) + 1)
                pcm = pcm[:le * 2] + tail[:PAD * 2]
            else:
                pcm = pcm + bytes(PAD * 2)
            frames = len(pcm) // 2
            if frames < SMALL:
                blob, kind = pcm, 'p'
            else:
                blob, kind = encode(pcm, rate, tmp), 'v'
            fam = owner[s]; buf = files.setdefault(fam, bytearray())
            samples[s] = {'f': fam, 'o': len(buf), 'n': len(blob), 'c': kind, 'r': rate, 'len': frames}
            buf += blob
            while len(buf) % 4: buf += b'\0'   # keep 16-bit data aligned for the player
            sys.stderr.write('.' if kind == 'v' else ','); sys.stderr.flush()
    sys.stderr.write('\n')
    for fam, buf in files.items():   # base64 inside JSON, so any static host (GitHub Pages, claude.ai) serves it
        json.dump({'family': fam, 'data': base64.b64encode(bytes(buf)).decode()}, open(os.path.join(dest, fam + '.json'), 'w'))
    # renumber recordings 0..n so the index stays small
    ids = {s: i for i, s in enumerate(sorted(samples))}
    for p in presets:
        for z in p['z']:
            z['s'] = ids[z['s']]
    index = {'name': 'GeneralUser GS 2.0.3 (repacked for the Shmup Music Director)',
             'licence': 'See CREDITS.md. You may use GeneralUser GS without restriction for your own music creation, private or commercial.',
             'samples': [samples[s] for s in sorted(samples)],
             'presets': presets}
    json.dump(index, open(os.path.join(dest, 'index.json'), 'w'), separators=(',', ':'))
    total = sum(len(b) for b in files.values())
    print('presets', len(presets), 'recordings', len(samples), 'bytes', total)
    for fam, buf in sorted(files.items()):
        print(' ', fam, len(buf))


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
