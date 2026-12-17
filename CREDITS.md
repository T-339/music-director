# Credits

- **Terry (T-339)**: idea, design, direction, ears.
- **Claude (Anthropic)**: built the engine and the interface with Terry.

## Sounds

The sampled instruments (`sounds/gm/`) are **GeneralUser GS v2.0.3** by S. Christian Collins, https://www.schristiancollins.com, repacked into this app's own format by `tools/make_soundset.py` (only the General MIDI instruments and drum kits are kept; recordings are squeezed with Ogg Vorbis).

Its licence (v2.0) says: you may use GeneralUser GS without restriction for your own music creation, private or commercial; you may use it in software projects and modify the bank or its packaging; and please don't link straight to the author's download files (we keep our own copy). Music made with it can be sold.

Note from the author's licence: most samples are original, some came from other freely available banks, and he can't be 100% sure where every sample originated (none came from commercial packs). **Before selling software that includes these recordings** (for example a game), check this again or swap in recordings with fully traced rights.

### Music Director Lite's sound set, and the full handheld app's (handheld)

Lite (`handheld/lite`) uses a smaller set: some of the GeneralUser GS instruments above, and these (sources and
licence checks in `handheld/lite/sounds/SOURCES.md`). The full handheld app (`handheld/app`, from Build 6.6) uses
all the GeneralUser GS instruments with these five in place of its grand piano, finger bass, strings, brass and
marimba, every sound's level changed to the same loudness (`md-full.pack`); its credits are on Settings, "Sound
credits".

- **Salamander Grand Piano V3** by Alexander Holm, licensed under CC BY 3.0 (https://creativecommons.org/licenses/by/3.0/); SFZ version by kinwie, https://github.com/sfzinstruments/SalamanderGrandPiano. Changed: cut to 4 velocity layers, mixed to mono, shortened, squeezed with Ogg Vorbis.
- **VSCO 2: Community Edition** by Versilian Studios (Sam Gossner, Simon Dalzell), https://github.com/sgossner/VSCO-2-CE, CC0: the strings, brass and marimba. With thanks.
- **Black And Blue Basses** by Karoryfer Samples, https://github.com/sfzinstruments/karoryfer.black-and-blue-basses, CC0: the finger bass. With thanks.

## Fonts (the handheld app)

The handheld app's text uses **Barlow Semi Condensed** (The Barlow Project Authors) and **Pixelify Sans** (The Pixelify Sans Project Authors), both under the SIL Open Font License 1.1 (the licences are in `handheld/fonts`), and a few symbols from **DejaVu Sans** (free licence, from the system's fonts). They are turned into bitmaps when the app is built.

Contributors are added here when their changes are merged.
