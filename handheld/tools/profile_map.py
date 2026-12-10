#!/usr/bin/env python3
"""Read md-bench-profile.txt from the RG280V and say where the time went.

    python3 tools/profile_map.py md-bench-profile.txt bench/md-bench.full [ADDR2LINE]

The engine test (bench/md_bench.c, version 4 on) samples where the program is about every millisecond of CPU time
while it times a song. This matches the addresses to functions and source lines, using the same build with its
symbols kept (bench/md-bench.full; `make opk` makes it). ADDR2LINE is the toolchain's addr2line (the OpenDingux
one, mipsel-gcw0-linux-uclibc-addr2line); by default it looks for one beside `mipsel-gcw0-linux-uclibc-gcc` on PATH.
Time spent in a library (libm's powf, libc's memcpy) is put down to the engine function that called it.
"""
import collections
import os
import shutil
import subprocess
import sys


def load(path):
    maps, pcs, ras, head = [], [], [], []
    with open(path) as f:
        for line in f:
            p = line.split()
            if not p:
                continue
            if p[0] == '#':
                head.append(line.strip())
            elif p[0] == 'map':
                lo, hi = (int(x, 16) for x in p[1].split('-'))
                maps.append((lo, hi, p[-1] if len(p) > 6 else '(anonymous)'))
            elif p[0] in ('pc', 'ra'):
                (pcs if p[0] == 'pc' else ras).append((int(p[1], 16), int(p[2])))
    return head, maps, pcs, ras


def where(maps, a):
    for lo, hi, name in maps:
        if lo <= a < hi:
            return os.path.basename(name)
    return '(kernel or unknown)'


def symbolise(addr2line, binary, addrs):
    """address -> (source function, file:line, compiled function). The source function is where the code was written
    (an inlined helper's own name); the compiled function is the symbol it ended up in, from the symbol table."""
    if not addrs:
        return {}
    nm = addr2line[:-len('addr2line')] + 'nm' if addr2line.endswith('addr2line') else 'nm'
    syms = []
    for line in subprocess.run([nm, '-n', binary], capture_output=True, text=True, check=True).stdout.splitlines():
        p = line.split()
        if len(p) == 3 and p[1] in 'tTwW':
            syms.append((int(p[0], 16), p[2]))
    out = subprocess.run([addr2line, '-f', '-e', binary] + ['%x' % a for a in addrs],
                         capture_output=True, text=True, check=True).stdout.splitlines()
    res = {}
    for k, a in enumerate(addrs):
        fn, loc = out[2 * k], out[2 * k + 1]
        outer = '?'
        for sa, name in syms:
            if sa > a:
                break
            outer = name
        res[a] = (fn, os.path.basename(loc.split(' ')[0]), outer)
    return res


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    prof, binary = sys.argv[1], sys.argv[2]
    a2l = sys.argv[3] if len(sys.argv) > 3 else None
    if not a2l:
        gcc = shutil.which('mipsel-gcw0-linux-uclibc-gcc')
        a2l = gcc[:-3] + 'addr2line' if gcc else 'addr2line'
    head, maps, pcs, ras = load(prof)
    prog = maps[0] if maps else (0, 0, '')
    total = sum(c for _, c in pcs)
    inside = [(a, c) for a, c in pcs if prog[0] <= a < prog[1]]
    sym = symbolise(a2l, binary, sorted({a for a, _ in inside} | {a for a, _ in ras if prog[0] <= a < prog[1]}))
    for h in head:
        print(h)
    print('%d samples\n' % total)

    by_fn, by_outer, by_line, libs = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter()
    for a, c in inside:
        fn, loc, outer = sym[a]
        by_fn[fn] += c
        by_outer[outer] += c
        by_line[(fn, loc)] += c
    for a, c in pcs:
        if not prog[0] <= a < prog[1]:
            libs[where(maps, a)] += c
    callers = collections.Counter()
    for a, c in ras:
        callers[sym[a][2] if a in sym else where(maps, a)] += c

    def show(title, counter, n, fmt=lambda k: k):
        print(title)
        for k, c in counter.most_common(n):
            print('  %5.1f%%  %s' % (100.0 * c / total, fmt(k)))
        print()
    show('By function (as compiled: inlined code counts in the function it was inlined into)', by_outer, 25)
    show('By source function (inlined code counted in its own function)', by_fn, 30)
    show('By source line', by_line, 40, lambda k: '%s  %s' % (k[1], k[0]))
    show('Outside the program, by library', libs, 10)
    show('...and who called into the libraries', callers, 15)
    return 0


if __name__ == '__main__':
    sys.exit(main())
