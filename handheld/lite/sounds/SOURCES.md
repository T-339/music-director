# Where Lite's sounds come from

`md-lite.pack` is made by `../../tools/make_lite_pack.py` (see its header for what it does) from the recordings below
and from GeneralUser GS (`sounds/gm/`, already in the repository). The downloaded recordings are **not** in the
repository; `sources-sha256.txt` lists the SHA-256 of every file used, as downloaded. Checked 17 December 2026.

Each source was fetched with git from its public GitHub repository, file by file (only the files the pack uses), so
there is no downloaded archive to hash: the commit below pins the exact files, and `sources-sha256.txt` hashes each one.

## Used

| Slot | Source | Where, version | Licence, from its own file |
| --- | --- | --- | --- |
| Grand piano | **Salamander Grand Piano V3**, Alexander Holm (SFZ/FLAC remap by kinwie) | https://github.com/sfzinstruments/SalamanderGrandPiano, commit `3382bf9496bba2486f5ab0de55a264d1dfc38404` (2022-01-03). 120 files: `Samples/*v6/v9/v12/v15.flac` | `LICENSE` is the full text of **Creative Commons Attribution 3.0 Unported**; `README.md` says the same. Use, change and share for any purpose, commercial included, **with credit**. The README also asks that anything made from this SFZ says it came from that repository. Credit: CREDITS.md and Lite's Help. |
| Finger bass | **Black And Blue Basses** 1.002, Karoryfer Samples ("darkblack": Washburn AB-95, played with the fingers, neck pickup, per its user guide) | https://github.com/sfzinstruments/karoryfer.black-and-blue-basses, commit `6e7d674cdb41be7a54dbccb15472401ad01099b9` (2024-12-04). 26 files: `Samples/darkblack/reg/darkblack_<note>_<mp,f>_rr1.wav`, 13 notes | `license` is the full text of **CC0 1.0 Universal** (public domain dedication); the user guide says "free and open-source, with a CC 0 license". No conditions. |
| String ensemble, brass, marimba | **VSCO 2: Community Edition** 1.1.0, Versilian Studios (Sam Gossner, Simon Dalzell) | https://github.com/sgossner/VSCO-2-CE, commit `440300901dfe9275fd84e0b7763af1f8443ae62e` (2020-08-04). 87 files: violin, viola and cello section `susvib` (v1), trumpet `sus` (v1, v3, rr1), tenor trombone `sus` (v1, v3), marimba (all 10) | `LICENSE` is the full text of **CC0 1.0 Universal**. `Readme.txt` adds: "You are permitted to use these samples for ANY purpose. We ask that you do not sell the samples directly", asks for credit to Versilian Studios / Sam Gossner, and encourages sharing improvements. These are requests, not conditions; we keep them: the samples are never sold on their own, the credit is in CREDITS.md and Help, and this tool is public. |
| Electric piano, organ, nylon guitar, steel guitar, clean electric guitar, upright bass, choir, drum kit, brush kit | **GeneralUser GS v2.0.3**, S. Christian Collins | `sounds/gm/` (already in the repository; its caveat is in CREDITS.md) | GeneralUser GS licence v2.0, as CREDITS.md describes. |

## Not used, and why

| Wanted for | Source | Why not |
| --- | --- | --- |
| Clean electric guitar | FreePats Clean Electric Guitar (CC0) | Its only home is freepats.zenvoid.org, which this session's network doesn't allow. GeneralUser GS's clean guitar stays. |
| Acoustic drum kit | Karoryfer Big Rusty Drums (CC0 per the sfzinstruments list) | Only on karoryfer.com (blocked here), and 2.3 GB. Licence not read from its own file, so not used. GeneralUser GS's standard kit stays. |
| Brush kit | Karoryfer Swirly Drums (CC0 per the sfzinstruments list) | The same: karoryfer.com only (blocked), 1.6 GB. GeneralUser GS's brush kit stays. |
| Steel acoustic guitar | An SFZ guitar with a CC0 licence file | None found on a reachable host in this pass. GeneralUser GS's stays. |

The rules from `../planning/06-look-motion-sound.md` still apply. Nothing non-commercial (e.g. jRhodes),
share-alike (AVL drums, parts of Virtual Playing Orchestra), "no redistribution" (Spitfire LABS, most pianobook),
or of unclear origin.

## Loudness

Every sound plays its own test phrase (`make_lite_pack.py phrase gm:N`: 4 bars at 100 bpm in A minor, Am F C G,
chords and a line suited to the part; the kits play a beat with a fill). md_render renders it at 32 kHz with no
handheld output stage, and ffmpeg's EBU R128 meter measures its integrated loudness. `levels.json` holds the decibels
that bring each sound to **-20 LUFS**. After they are applied, every sound measures -20.4 to -19.7 LUFS.

## Size

`md-lite.pack`: 8.7 MB, 358 recordings, 14 sounds, 813 zones, all Ogg Vorbis, mono. The new recordings are stored at
32 kHz. Memory once every sound is prepared: see `../README.md` (measured in the scripted test).
