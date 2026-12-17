#!/usr/bin/env python3
"""Checks a scripted run of Music Director Lite (make test / make test-qemu).

    check_run.py <run dir> [<PC run dir to compare the pictures with>]

The run dir holds the pictures (frame-NNN.ppm, each new picture shown), the sound (sound.raw: SDL's disk sound
driver, 16-bit stereo at 32 kHz) and home/md-lite.log. Checks: the six pictures of the script (Band, Compose, Pads,
Compose, Help, Help with Quit chosen), the app quit through Help and closed, and the opening chord isn't silent.
With a second dir, every picture must be byte for byte the same as that run's."""
import array
import glob
import math
import os
import sys

EXPECTED_FRAMES = 6


def main():
    run = sys.argv[1]
    ref = sys.argv[2] if len(sys.argv) > 2 else None
    bad = []

    frames = sorted(glob.glob(os.path.join(run, "frame-*.ppm")))
    print(f"{run}: {len(frames)} pictures")
    if len(frames) != EXPECTED_FRAMES:
        bad.append(f"expected {EXPECTED_FRAMES} pictures, got {len(frames)}")

    log = open(os.path.join(run, "home", "md-lite.log"), encoding="utf-8", errors="replace").read()
    for want in ("auto: Select", "help: Quit", "quit: closed"):
        if want not in log:
            bad.append(f"the log has no '{want}'")
    if "stuck for 6 s" in log or "crashed" in log:
        bad.append("the log says it got stuck or crashed")

    raw = os.path.join(run, "sound.raw")
    if os.path.exists(raw):
        s = array.array("h")
        with open(raw, "rb") as f:
            s.frombytes(f.read())
        peak = max((abs(x) for x in s), default=0)
        rms = math.sqrt(sum(x * x for x in s) / len(s)) if len(s) else 0
        secs = len(s) / 2 / 32000
        print(f"sound: {secs:.1f} s, peak {20 * math.log10(max(peak, 1) / 32768):.1f} dBFS, "
              f"RMS {20 * math.log10(max(rms, 1) / 32768):.1f} dBFS")
        if peak < 300:
            bad.append("the opening chord is silent")
    else:
        bad.append("no sound.raw (SDL's disk sound driver)")

    if ref:
        rf = sorted(glob.glob(os.path.join(ref, "frame-*.ppm")))
        same = 0
        for a, b in zip(frames, rf):
            if open(a, "rb").read() == open(b, "rb").read():
                same += 1
            else:
                bad.append(f"{os.path.basename(a)} differs from {b}")
        if len(rf) != len(frames):
            bad.append(f"{len(frames)} pictures here, {len(rf)} in {ref}")
        print(f"pictures the same as {ref}: {same} of {len(rf)}")

    for b in bad:
        print("FAIL", b)
    print("ok" if not bad else f"{len(bad)} problems")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
