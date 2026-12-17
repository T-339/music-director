# Audition: the new sounds beside today's

The same short phrase is played on each new instrument (`_new`) and on the GeneralUser GS instrument the app uses
for that slot today (`_now`). Listen to each pair and decide which stays. **Nothing is final until you've listened.**

| Pair | `_new` is | `_now` is |
| --- | --- | --- |
| `piano_new.wav` / `piano_now.wav` | Salamander Grand Piano V3 (4 velocity layers, a note every 3 semitones) | GeneralUser GS Grand Piano |
| `finger_bass_new.wav` / `finger_bass_now.wav` | Karoryfer Black And Blue Basses, the fingered bass (2 layers) | GeneralUser GS Finger Bass |
| `strings_new.wav` / `strings_now.wav` | VSCO 2 CE violin, viola and cello sections (looped) | GeneralUser GS String Ensemble |
| `brass_new.wav` / `brass_now.wav` | VSCO 2 CE trumpet and tenor trombone (2 layers, looped) | GeneralUser GS Brass Section |
| `marimba_new.wav` / `marimba_now.wav` | VSCO 2 CE marimba | GeneralUser GS Marimba |

The other sounds in Lite's set (electric piano, organ, nylon, steel and clean electric guitars, upright bass, choir,
the drum and brush kits) are GeneralUser GS, the same as today. Only their level changes, to match the rest.

**The phrase:** 4 bars at 100 bpm in A minor (Am, F, C, G), about 10 seconds plus the ring-out (12 s in all).
Piano: chords on the beat and a tune on top. Strings: held chords and the tune. Brass: chords and the tune.
Bass: a bass line. Marimba: broken chords and the tune an octave up.

**How they were made:** md-core rendered them (`handheld/tools/make_lite_pack.py audition`) with the handheld's own
headphone sound. Then each file was set to **-20 LUFS**, so both files in a pair are equally loud. 16-bit stereo,
32 kHz (the RG280V's rate), 12 seconds each, about 1.5 MB each.

Where the sounds come from, and their licences: `../sounds/SOURCES.md`.
