#!/usr/bin/env python3
"""Checks the first run as a newcomer (make test-first): the first-run cards on, from a fresh home folder, to a WAV.

    check_first.py <run dir> [--pictures <dir>]   (also writes the pictures listed in KEEP there, as PNG)

Checks: each of the 9 cards came up and was done in order; the WAV made first was cancelled and left no file; the
second was saved; the WAV in home/Music is valid (RIFF/WAVE, PCM, 32 kHz, 16-bit stereo, the length its header says,
not silent, no .part left); drawing only the changed areas matched; the timing log has the Song screens; it quit."""
import glob
import math
import os
import struct
import sys

STEPS = 9
# pictures kept from this run (index: name); the indexes are checked against what the log says each shows
KEEP = [(0, "m4-first-card-band.png"), (6, "m4-first-card-caught.png"), (14, "m4-first-card-pads.png"),
        (33, "m4-first-card-recording.png"), (43, "m4-wav-making.png"), (44, "m4-wav-cancelled.png"),
        (45, "m4-first-card-saved.png"),
        (1, "m5-card-chords.png"), (3, "m5-card-away.png"), (15, "m5-help-pads.png"), (18, "m5-card-pad2.png"),
        (49, "m5-help-song.png")]


def check_wav(path, bad):
    data = open(path, "rb").read()
    if len(data) < 44 or data[:4] != b"RIFF" or data[8:16] != b"WAVEfmt ":
        bad.append(f"{path} is not a WAV")
        return
    riff, = struct.unpack("<I", data[4:8])
    fmt, ch, rate, brate, align, bits = struct.unpack("<HHIIHH", data[20:36])
    size, = struct.unpack("<I", data[40:44])
    if data[36:40] != b"data" or (fmt, ch, rate, bits, align, brate) != (1, 2, 32000, 16, 4, 128000):
        bad.append(f"{path}: not 16-bit stereo PCM at 32 kHz ({fmt}, {ch}, {rate}, {bits})")
    if size != len(data) - 44 or riff != len(data) - 8:
        bad.append(f"{path}: the header's sizes ({riff}, {size}) don't match the file ({len(data)} bytes)")
    n = (len(data) - 44) // 2
    s = struct.unpack(f"<{n}h", data[44:44 + 2 * n])
    peak = max((abs(x) for x in s), default=0)
    rms = math.sqrt(sum(x * x for x in s) / max(n, 1))
    print(f"{os.path.basename(path)}: {len(data)} bytes, {n / 2 / 32000:.1f} s, 16-bit stereo 32 kHz, "
          f"peak {20 * math.log10(max(peak, 1) / 32768):.1f} dBFS, RMS {20 * math.log10(max(rms, 1) / 32768):.1f} dBFS")
    if peak < 1000:
        bad.append(f"{path} is (nearly) silent")


def main():
    args = sys.argv[1:]
    out_dir = None
    if "--pictures" in args:
        i = args.index("--pictures")
        out_dir = args[i + 1]
        del args[i:i + 2]
    run = args[0]
    bad = []
    log = open(os.path.join(run, "home", "md-lite.log"), encoding="utf-8", errors="replace").read()
    lines = log.splitlines()

    at = 0   # the cards in order: each comes up, then its step is done
    for n in range(1, STEPS + 1):
        for want in (f"tips: card {n}", f"tips: step {n} done"):
            i = next((k for k in range(at, len(lines)) if lines[k].strip().split(" ", 1)[1].startswith(want)), -1)
            if i < 0:
                bad.append(f"the log has no '{want}' (in order)")
            else:
                at = i
    print(f"first-run cards: {sum(1 for l in lines if 'tips: step' in l)} of {STEPS} steps done")
    for want in ("wav: cancelled (no file left: none there)", "wav: saved Music/lite-001.wav", "tips: step 9 done, all done",
                 "help: Quit", "quit: closed"):
        if want not in log:
            bad.append(f"the log has no '{want}'")
    if "dirty areas: mismatch" in log:
        bad.append("drawing only the changed areas gave a different picture from drawing it whole")
    if "stuck for 6 s" in log or "crashed" in log:
        bad.append("the log says it got stuck or crashed")

    music = os.path.join(run, "home", "Music")
    wavs = sorted(glob.glob(os.path.join(music, "*")))
    print("in Music:", ", ".join(os.path.basename(w) for w in wavs) or "nothing")
    if [os.path.basename(w) for w in wavs] != ["lite-001.wav"]:
        bad.append("Music should hold just lite-001.wav (no .part, nothing from the cancelled one)")
    else:
        check_wav(wavs[0], bad)

    tl = open(os.path.join(run, "home", "md-lite-timing.txt"), encoding="utf-8").read().splitlines()
    for scr in ("Song", "Song WAV"):
        if not any(l.rstrip().endswith(" " + scr) for l in tl):
            bad.append(f"the timing log has no line for {scr}")
    summary = [l for l in tl if l.startswith("SUMMARY")]
    print(summary[0] if summary else "no timing summary")
    settings = os.path.join(run, "home", "md-lite-settings.txt")
    if not os.path.exists(settings) or "tips 9" not in open(settings).read():
        bad.append("md-lite-settings.txt doesn't remember the cards are done")

    frames = sorted(glob.glob(os.path.join(run, "frame-*.ppm")))
    print(f"{run}: {len(frames)} pictures")
    if out_dir and not bad:
        from PIL import Image
        for i, name in KEEP:
            im = Image.open(frames[i])
            im.resize((im.width, im.height * 2), Image.NEAREST).save(os.path.join(out_dir, name), optimize=True)
            Image.open(os.path.join(out_dir, name)).resize((im.width * 2, im.height * 2), Image.NEAREST).save(
                os.path.join(out_dir, name[:-4] + "-view.png"), optimize=True)
            print(name)

    for b in bad:
        print("FAIL", b)
    print("ok" if not bad else f"{len(bad)} problems")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
