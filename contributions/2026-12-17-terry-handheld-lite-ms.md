---
title: Music Director Lite, milestone MS (the curated sound set)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-17
status: trying it
files: handheld/tools/make_lite_pack.py, handheld/lite/sounds/ (md-lite.pack, levels.json, SOURCES.md, sources-sha256.txt), handheld/lite/audition/, handheld/lite/main.c, handheld/lite/screens.c, handheld/lite/lite.h, handheld/lite/Makefile, handheld/lite/tools/check_run.py, handheld/lite/README.md, handheld/lite/pictures/m-ms-*.png, handheld/lite/opk/md-lite.opk, CREDITS.md
idea-board: handheld/lite/planning/06-look-motion-sound.md section 1, 05-build-plan.md (MS)
---

## What changed
Lite has its own, smaller set of instruments: a grand piano (Salamander), strings, brass and marimba (VSCO 2 CE), and a
finger bass (Karoryfer). The rest are kept from GeneralUser GS. All are set to the same loudness. There is an
audition folder of WAVs that pairs each new instrument with today's, and each Band part now offers only the sounds
that suit it, plus the synth voices.

## Why
Terry asked for "a smaller choice of really good sounding standard instruments than a wide range of jank, so pull
from the highest rated sources". **Agreement:** AGENTS.md says no samples beyond `sounds/gm/` unless Terry agrees.
Terry agreed on 17 December 2026 to the samples beyond `sounds/gm/` named in 06-look-motion-sound.md section 1, for
this set, each one only after its licence was checked from its own licence file. This entry logs that agreement. The
final set is Terry's choice after listening to `handheld/lite/audition/`.

## How to try it
1. Listen to `handheld/lite/audition/`: each `_new.wav` beside its `_now.wav` (README there says which is which).
2. On the RG280V: copy `handheld/lite/opk/md-lite.opk` into Apps, start Music Director Lite, go down to a part on
   Band and press A to step through its sounds (B steps back). The sound's name shows on the part's row.
3. Select (Help) shows the credits for the sounds.

## Technical notes (for people and AIs)
- `make_lite_pack.py` writes the same 'MDGM' pack as `make_gm_pack.py`. md-core reads it unchanged (no md-core
  change). Sounds keep General MIDI program numbers: 0 piano, 4 electric piano, 12 marimba, 16 organ, 24 nylon,
  25 steel, 27 clean guitar, 32 upright bass, 33 finger bass, 48 strings, 52 choir, 61 brass, kits 0 and 40.
- The downloaded recordings are not in the repository. `handheld/lite/sounds/SOURCES.md` says where each came from,
  with the commit and the licence, and `sources-sha256.txt` hashes every file used.
- Loudness: each sound's test phrase at -20 LUFS (EBU R128, ffmpeg), the changes in `levels.json`.

## Checked
- [x] Build 6.5 (`handheld/app`) untouched, and its desktop and RG280V builds still compile; in `handheld/`, `make test`
      75/75 and `make test-api` 193/193 on the PC and under QEMU (`-cpu XBurstR2`, MIPS builds of the same tools).
      A fresh checkout needs `mkdir -p build/song` before `make test-api` (as before this change).
- [x] Lite `make test` under ASan and UBSan: 27 pictures, no reports; the sound check plays all 14 sampled sounds
- [x] Lite `make test-qemu`: the 27 pictures byte for byte the PC's; the sound check passes there too
- [x] Pack 8.7 MB (target under 40 MB); 59.2 MB of memory with every sound ready (target under 120 MB)
- [x] Loudness: every sound -20.4 to -19.7 LUFS over its test phrase (target -20)
- [x] The OPK (7.9 MB) holds only md-lite, default.gcw0.desktop, icon.png and md-lite.pack: no personal data, no firmware
- [ ] Terry's ears: the audition set
- [ ] No console errors / `tools/smoke.py` (the web app wasn't changed)

## Open questions
Which instruments stay, after listening. The FreePats clean guitar and the Karoryfer drum and brush kits are only on
hosts this session's network didn't allow, so GeneralUser GS fills those slots for now.
