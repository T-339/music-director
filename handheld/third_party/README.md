# Other people's code the handheld uses

Single-file decoders for the Media screen (Phase 4), kept exactly as downloaded on 10 December 2026, so they can
be swapped for newer copies. The app builds them in `app/media_dec.c` (which hushes their own compiler warnings).

| File | What it does | Where from | Licence |
|---|---|---|---|
| `dr_mp3.h` | MP3 | github.com/mackron/dr_libs (master; v0.7.5) | public domain or MIT-0, your choice |
| `dr_flac.h` | FLAC | github.com/mackron/dr_libs (master; v0.13.5) | public domain or MIT-0 |
| `dr_wav.h` | WAV | github.com/mackron/dr_libs (master; v0.14.7) | public domain or MIT-0 |
| `stb_vorbis.c` | Ogg Vorbis | github.com/nothings/stb (master; v1.25) | public domain or MIT |
| `pl_mpeg.h` | MPEG-1 video, MP2 sound, the .mpg container | github.com/phoboslab/pl_mpeg (master) | MIT (Dominic Szablewski) |

All of them can be bundled in the app without conditions beyond keeping the MIT notices (they're in each file).
See BRIEFING.md section 8.
