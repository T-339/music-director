#!/usr/bin/env python3
"""Checks a scripted run of Music Director Lite (make test / make test-qemu / make pictures).

    check_run.py <run dir> [<PC run dir to compare the pictures with>]
    check_run.py <run dir> --pictures <dir>     (also writes the pictures listed in KEEP there, as PNG)

The run dir holds the pictures (frame-NNN.ppm: each new picture shown once nothing on it is moving), the sound
(sound.raw: SDL's disk sound driver, 16-bit stereo at 32 kHz), home/md-lite.log and home/md-lite-timing.txt.
Checks: the script's pictures (PICTURES below), what the log says happened, that drawing only the changed areas gave
the same picture as drawing it whole, the timing log and its summary, the app quit through Help and closed, and the
band isn't silent. With a second dir, every picture must be byte for byte the same as that run's."""
import array
import glob
import math
import os
import sys

# What each picture of the script (the Makefile's SCRIPT) shows
PICTURES = [
    "Band as it opens (Energy picked)", "Energy up to 40%", "Style picked", "Tempo picked", "Key picked", "Kit picked",
    "Drums picked", "Bass picked", "Bass level down", "Bass alone", "Bass left out", "Bass back in",
    "A: Bass's next sound (Finger bass)", "L1 held: the screens around the middle", "Left: Chords picked",
    "Chords (picked with L1 and Left)", "Y: i (Am) sounding", "Am let go", "Right held: 7th lit",
    "A with Right held: III (Cmaj7) sounding", "Cmaj7 let go", "Right let go", "R1 held: the upper chords",
    "R1 let go", "Start: a take recording (REC)", "the take's message gone", "Y: Am in the take", "Am let go",
    "X: Bdim in the take", "Bdim let go", "Start: the take stopped, Start keeps it", "its message gone",
    "Start: kept as Chords 1, Caught!", "Caught! gone", "L1 tapped: back to Band", "R1: Catch 2 caught, Caught!",
    "Caught! gone", "Compose: Catch 2, its name picked", "Drums picked", "Bass picked", "Y: Bass alone, playing",
    "Y: all the kept parts", "Pad picked", "X: Pad left out", "Bass picked", "A: Bass's notes",
    "Right: the line on step 1", "Right: step 2", "B held and let go: a note, grown, the line moved on",
    "R1 held: the second layer", "R1 + X: undone", "Undone gone", "R1 let go", "R1 held again",
    "R1 + B: back to the parts", "Up: Drums picked", "Up: the name picked", "Right: Chords 1 (the older catch)",
    "Start: Chords 1 plays", "Start: it stops", "Left: Catch 2", "Down: Drums picked, FX on its row",
    "Down: Bass picked", "Right: Bass's effects, slot 1 empty", "A: the list of effects, Chorus first",
    "A: Chorus added (Classic), its message", "the message gone", "Right: Amount 55%",
    "R1 held: the second and third settings", "R1 + Right: Rate 40%", "R1 let go", "Down: slot 2 (empty) picked",
    "A: the list again", "Down: Flanger", "Down: Phaser", "Down: Drive", "Down: Filter", "Down: Echo",
    "Down: Ping-pong echo", "A: Ping-pong echo added, its message", "the message gone",
    "Y: Bass alone through its effects, playing", "Y: it stops", "Volume -: Bass level 95%, its message",
    "the message gone", "B: back to Compose, Bass has FX 2", "Up: Drums picked", "Up: the name picked", "R2: Pads",
    "A: Catch 2 on pad 1 (5 parts), its message", "the message gone", "L2: Compose", "Drums picked", "Bass picked",
    "X: Bass left out", "Pad picked", "Arp picked", "X: Arp left out", "Lead picked", "X: Lead left out",
    "Rising picked", "X: Rising left out (only Drums kept)", "R2: Pads", "Right: pad 2 picked",
    "A: pad 2 has only the drums, its message", "the message gone", "B: pad 2's effects (Drums)",
    "A: the list of effects", "Down: Flanger", "Down: Phaser", "A: Phaser added, its message", "the message gone",
    "B: back to Pads, pad 2's Drums has FX 1", "Left: pad 1 picked",
    "after the count-in: recording part A, pads 1 and 2 playing, the red border", "Left: pad 1 picked",
    "A: pad 1 stopped at the bar", "R1: the take kept, Song part A: 2 bars", "its message gone",
    "R2: Song, part A's two pads in their parts' colours, Make WAV", "Start: the song plays", "its playhead",
    "Start: it stops", "Down: Make WAV picked", "A: the WAV made, its waveform, Saved to SD card", "the message gone",
    "Y: the WAV plays", "Y: it stops", "L2: Pads", "L2: Compose", "B: the name picked", "Left: the blank page, 4 bars",
    "Up: 8 bars", "A: Blank 1 made, its message", "the message gone", "A: Drums' notes", "B: a kick",
    "Right: the line moved on", "Right: again", "Y: a snare", "R1 held: the second layer",
    "R1 + B: back to the parts, the kick and snare on Drums", "Help on Compose", "Help: Note length picked",
    "Help: Note length 1/4", "Help: Save picked", "Help: New song picked", "Help: Open picked", "Help: Motion picked",
    "Help: Motion calm", "Help: First-run tips picked", "Help: Sleep picked", "Help: Quit picked"
]
# The pictures kept in pictures/. The M1 and MS ones (m1-*.png, m-ms-*.png) stay as those builds made them.
KEEP = [
    (13, "radial-open.png"), (14, "radial-pick.png"), (24, "m2-chords-take.png"), (32, "m2-chords-kept.png"),
    (35, "m2-band-caught.png"), (37, "m2-compose.png"), (40, "m2-compose-alone.png"), (43, "m2-compose-out.png"),
    (45, "m2-notes.png"), (48, "m2-notes-placed.png"), (49, "m2-notes-r1.png"), (50, "m2-notes-undone.png"),
    (58, "m2-compose-take.png"), (62, "fx-compose-row.png"), (63, "fx-page.png"), (64, "fx-list.png"),
    (68, "fx-r1.png"), (80, "fx-two.png"), (81, "fx-listen.png"), (83, "fx-level.png"), (85, "fx-compose-back.png"),
    (89, "m3-pads-placed.png"), (101, "m3-compose-drums-kept.png"), (105, "m3-pads-drums.png"),
    (106, "fx-pads-page.png"), (109, "fx-pads-list.png"), (111, "fx-pads-phaser.png"), (112, "fx-pads-panel.png"),
    (114, "m3-pads-recording.png"), (117, "m3-pads-take-kept.png"), (119, "m4-song.png"), (121, "m4-song-playing.png"),
    (124, "m4-wav-saved.png"), (126, "m4-wav-playing.png"), (131, "blank-page.png"), (134, "blank-made.png"),
    (139, "blank-notes.png"), (142, "m4-help-compose.png"), (149, "m4-help-motion-calm.png"),
]
LOG_WANTS = ("band: on", "screens: Chords", "screens: back to Band", "compose: the blank page",
             "compose: new blank piece Blank 1, 8 bars", "compose: Drums note Snare at step 4", "band: Energy 40%", "band: Bass alone", "band: Bass left out", "tab: Chords",
             "chords: Am (i)", "chords: Cmaj7 (III)", "help: motion calm", "help: Quit", "quit: closed",
             "band: Bass sound Finger bass", "sound check: 14 of 14 sampled sounds play",
             "chords: take recording", "chords: take stopped, 2 chords", "chords: kept the take as Chords 1",
             "catch: Catch 2, 4 bars", "message: Caught!", "tab: Compose", "compose: playing Catch 2",
             "compose: Bass alone", "compose: Pad left out", "compose: Bass notes", "compose: Bass note A2 at step 2",
             "compose: undo", "compose: back to the parts", "compose: catch Chords 1", "help: note length 1/4",
             "pads: pad 1 has Catch 2, 5 parts (kept parts)", "compose: Rising left out",
             "pads: pad 2 has Catch 2, 1 part (only Drums)", "pads: pad 1 starts", "pads: pad 2 starts",
             "pads: counting in to record song part A", "pads: recording song part A", "pads: pad 1 stops",
             "pads: recorded song part A, 2 bars", "save: ",
             "song: playing from part 1 (A)", "song: stopped", "wav: saved Music/lite-001.wav", "wav: playing ",
             "wav: played back to", "song: a new song, to be saved as music-director-lite-1.json",
             # FX: effects in Compose and on Pads, heard in the WAV
             "effects: ready, 6 live at most", "effects: Bass on Catch 2", "effects: Bass slot 1 Chorus (Classic)",
             "effects: Bass slot 1 Chorus Amount 55%", "effects: Bass slot 2 Ping-pong echo (Classic)",
             "effects: Bass alone, with its 2 effects", "key: Volume - pressed", "effects: Bass level 95%",
             "effects: Drums on Pad 2", "effects: Drums slot 1 Phaser (Classic)", "wav: effects: up to 3 working at once, 0 left out")


def main():
    args = sys.argv[1:]
    out_dir = None
    if "--pictures" in args:
        i = args.index("--pictures")
        out_dir = args[i + 1]
        del args[i:i + 2]
    run = args[0]
    ref = args[1] if len(args) > 1 else None
    bad = []

    frames = sorted(glob.glob(os.path.join(run, "frame-*.ppm")))
    print(f"{run}: {len(frames)} pictures")
    if len(frames) != len(PICTURES):
        bad.append(f"expected {len(PICTURES)} pictures, got {len(frames)}")

    log = open(os.path.join(run, "home", "md-lite.log"), encoding="utf-8", errors="replace").read()
    for want in LOG_WANTS:
        if want not in log:
            bad.append(f"the log has no '{want}'")
    for line in log.splitlines():   # the sound set: every sampled sound played a note, and the memory they take
        if "sound check:" in line and ("of 14" in line or "SILENT" in line or "isn't" in line):
            print(line.strip())
    if "is SILENT" in log:
        bad.append("a sampled sound was silent in the sound check")
    if "stuck for 6 s" in log or "crashed" in log:
        bad.append("the log says it got stuck or crashed")
    if "dirty areas: mismatch" in log:
        bad.append("drawing only the changed areas gave a different picture from drawing it whole")

    try:   # what was written in the blank piece is in the saved song (its catch keeps its notes)
        import json
        data = json.load(open(os.path.join(run, "home", "music-director-lite-1.json"), encoding="utf-8"))["data"]
        clips = data["music-director-clips"]
        clips = json.loads(clips) if isinstance(clips, str) else clips
        blank = [c for c in clips if c.get("name") == "Blank 1"]
        drums = len(blank[0].get("layers", {}).get("drums", [])) if blank else -1
        print(f"saved: Blank 1 has {drums} drum notes")
        if drums != 2:
            bad.append(f"the saved song's Blank 1 has {drums} drum notes, not 2")
    except (OSError, ValueError, KeyError) as e:
        bad.append(f"couldn't read the saved song: {e}")

    tpath = os.path.join(run, "home", "md-lite-timing.txt")
    if os.path.exists(tpath):
        tl = open(tpath, encoding="utf-8").read().splitlines()
        secs = [l for l in tl if l.strip().endswith(("Band", "Chords", "Compose", "Pads", "Song", "Help", "notes", "take",
                                                       "count-in", "recording", "Effects"))]
        for scr in ("Compose", "Compose notes", "Chords take", "Pads", "Pads count-in", "Pads recording", "Song", "Effects"):   # the new screens are in the log too
            if not any(l.strip().endswith(scr) for l in secs):
                bad.append(f"the timing log has no line for {scr}")
        if not any("Volume - pressed" in l for l in tl):
            bad.append("the timing log has no line for the Volume key")
        summary = [l for l in tl if l.startswith("SUMMARY")]
        print(f"timing log: {len(secs)} lines a second; {summary[0] if summary else 'no summary'}")
        if not secs or not summary:
            bad.append("the timing log has no per-second lines or no summary")
    else:
        bad.append("no md-lite-timing.txt")

    wav = os.path.join(run, "home", "Music", "lite-001.wav")   # M4: the WAV made on the Song tab
    if os.path.exists(wav):
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        from check_first import check_wav
        check_wav(wav, bad)
    else:
        bad.append("no Music/lite-001.wav")
    if glob.glob(os.path.join(run, "home", "Music", "*.part")):
        bad.append("a .part file was left in Music")

    raw = os.path.join(run, "sound.raw")
    if os.path.exists(raw):
        s = array.array("h")
        with open(raw, "rb") as f:
            s.frombytes(f.read())
        peak = max((abs(x) for x in s), default=0)
        rms = math.sqrt(sum(x * x for x in s) / len(s)) if len(s) else 0
        print(f"sound: {len(s) / 2 / 32000:.1f} s, peak {20 * math.log10(max(peak, 1) / 32768):.1f} dBFS, "
              f"RMS {20 * math.log10(max(rms, 1) / 32768):.1f} dBFS")
        if peak < 300:
            bad.append("the band is silent")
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

    if out_dir and not bad:
        from PIL import Image
        for i, name in KEEP:   # as the panel takes them: 320 x 480, each row doubled (tall pixels)
            im = Image.open(frames[i])
            im.resize((im.width, im.height * 2), Image.NEAREST).save(os.path.join(out_dir, name), optimize=True)
            print(f"{name}: {PICTURES[i]}")
        # and as they look on the device: the panel's pixels are twice as tall as wide, so a PC shows the 320 x 480
        # picture as a portrait. The -view copy doubles each column too (640 x 480), the 4:3 landscape the RG280V shows.
        for path in sorted(glob.glob(os.path.join(out_dir, "*.png"))):
            if path.endswith("-view.png"):
                continue
            im = Image.open(path)
            view = path[:-4] + "-view.png"
            im.resize((im.width * 2, im.height), Image.NEAREST).save(view, optimize=True)
        print("-view copies (640 x 480) of every picture made")

    for b in bad:
        print("FAIL", b)
    print("ok" if not bad else f"{len(bad)} problems")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
