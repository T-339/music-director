# Media player for Music Director Lite

*Planning only, no code. Written 17 December for Terry. Costs are guesses unless marked "measured". Everything
here is checked against the full app's Build 4 (`handheld/app`, Media screen) and the Lite brief (`04-brief.md`).*

## 1. Where it goes

**Recommendation: a sixth tab, Player, at the end of the strip** (Chords · Band · Compose · Pads · Song · Player).
L2/R2 already move along the strip, so it needs no new button. Song gets a row "Play a file" that opens it, so
the route is obvious from the place people already work.

The Lite brief cut Media to keep the first run to nine minutes. This plan brings it back as a tab, but keeps it out
of the first-run cards: it's found by moving along, and Help lists it.

**Button map for Player** (the same meaning as everywhere else):

| Button | On Player |
| --- | --- |
| L2 / R2 | previous / next tab (as always) |
| Start | play / pause the file |
| Select | Help, plus this screen's options |
| L1 | catch a loop of the file (section 5) |
| D-pad | Up/down moves through the list; Left/right seeks in steps (Y held: big steps) |
| A | open a file or folder; choose an option |
| B | back up a folder; cancel |
| X | take away: remove from the queue (asks first) |
| Y | listen: the file alone, band muted (press again to hear the band) |
| R1 (held) | show the second layer: the visualiser's detail view and the position in the file |

No new meaning is introduced. "Y hears alone" matches Compose and Band.

## 2. Music files

| Format | Decoder (licence) | Cost on the RG280V | Notes |
| --- | --- | --- | --- |
| WAV (your own exports) | dr_wav (public domain or MIT-0) | cheapest; mostly reading from the card | First-class: the Song's Make WAV files land in `Music/` and show here at once |
| MP3 | dr_mp3 (public domain or MIT-0) | moderate (guess: a few percent of the chip for a 128 kbps stereo file) | Already in the full app |
| FLAC | dr_flac (public domain or MIT-0) | low to moderate in CPU; the cost is card reads | Big files: stream from the card, never load whole |
| Ogg Vorbis | stb_vorbis (public domain or MIT) | moderate (guess, similar to MP3) | Already in the full app |
| AAC, M4A, WMA, Opus | none here | not realistic on this chip without a GPL or patent question | Convert on the PC (section 7) |

- The app already plays all four (Build 4), decoding on its own thread into a 4-second buffer, so the sound thread
  only mixes. **Measured: not yet on the RG280V** (the decoder's share is in `md-app.log`). Measure first.
- Tags (title, artist, album) are read by a small parser of our own: ID3v2 for MP3, Vorbis comments for Ogg and
  FLAC. Cheap. Keep the parser small and tolerant; a broken tag shows the file name.

## 3. Something on screen while music plays

Rules from `06-look-motion-sound.md`: at most about 20 frames a second, small areas only, and calm when the sound
load passes about 75%. Phase 0 and Test 1 showed that drawing every frame in software breaks the sound, and that
drawing only changed rows is cheap. So visualisers redraw only their own rectangle.

| # | Visualiser | How | Rough cost (guess) | Calm mode |
| --- | --- | --- | --- | --- |
| 1 | **Spectrum bars** | 256-point FFT on a copy of the last 512 output frames, about 8 to 24 bars, in the part colours | low (an FFT of 256 is small; a few percent of the drawing thread) | 8 bars, 10 frames a second |
| 2 | **Waveform ribbon** | the last 320 samples as one line, drawn once a frame | very low | a line that updates every 3rd frame |
| 3 | **Beat shapes** | reads the band's existing part meters (`md_meters`, Build 5.3), so no new analysis; shapes swell in each part's colour | almost free: the meters already exist | the beat lights only |
| 4 | **Album art** | `cover.jpg` or `folder.jpg` in the folder, scaled to 320 x 240 once when the file opens; a slow tint from the art's colours | low per frame; one-off decode cost, and the JPEG decoder would be a new library (check its licence) | static picture |
| 5 | **Stereo scope** | left against right, a small dot cloud | low | a still frame |
| 6 | **Position ring** | a ring that fills with the file's progress, with the A-B markers | very low | same |

- **Sound safety:** the sound thread only copies the last few hundred output frames into a small shared buffer
  (no locks, no drawing). The FFT and drawing run on the drawing thread at the same low priority the app already uses.
- **Video takes the screen** (section 6); visualisers do not run then.

## 4. Information on screen

- **Now:** title, artist, album (from tags; file name if none), format and bitrate, the time and the length, a bar
  of progress and the A-B markers.
- **Next up:** the next file in the queue, and "then stops" or "repeat" as set.
- **Bottom bar:** the battery level (a reading the device has, per BRIEFING section 2; the path needs checking), the
  sound load, and Sleep's countdown if a timer is set.
- **Sound load and clipping:** a small light that goes amber when the file's own sound clips.

## 5. Listening options

Cost key: **cheap** (a few lines, no measurable load), **moderate** (a filter or a second decoder for a moment),
**heavy** (time-stretching or several buffers).

| Option | Cost | Ship |
| --- | --- | --- |
| Resume where you left off (per file, saved as a small list) | cheap | 1 |
| Folder browsing, queue, shuffle, repeat one / all | cheap | 1 |
| A-B repeat | cheap | 1 |
| Sleep timer (15, 30, 60 minutes, then saves and sleeps; Help already has Sleep) | cheap | 1 |
| 3-band EQ (bass, mid, treble) with presets (Flat, Bass lift, Vocal, Bright, Late night) | cheap (md-core already has biquad filters) | 1 |
| Bass boost (a gentle low shelf, one setting) | cheap | 1 |
| ReplayGain (reads the tag's gain; falls back to a loudness setting) | cheap | 2 |
| Loudness normalise, on import into the queue | cheap | 2 |
| Stereo width (mid/side, as the master stage does) | cheap | 2 |
| Headphone crossfeed (two small filters, on when headphones are in) | moderate | 2 |
| 5-band EQ | moderate | 2 |
| Gapless playback (the decoder carries across the boundary) | moderate | 2 |
| Crossfade between files (short overlap; two decoders for a few seconds) | moderate | 3 |
| Playback speed, pitch kept (time-stretch) | heavy; probably not on this chip while the band plays | later, if ever |
| Playback speed, pitch changes with it (resampling) | cheap | 3 (a novelty; say so in the hint) |
| Bookmarks (saved positions in a file, A to name) | cheap | 3 |
| Playlists saved to the card (plain text lists of file paths) | cheap | 3 |

The master stage (`MdMaster`, from Build 6.0) can also take the player's sound, so the Song's loudness choice
applies to files too. That's the cheapest route to a "loudness" option.

## 6. Video

> **Terry's answer (17 December):** "make it play video smoothly, so i can watch a movie comfortably." So video is
> planned around watching a whole film: every picture on time, sound in step, and the comforts below. Dropping to
> 15 frames a second is off the table; the work goes into making full speed fit.

**The format:** MPEG-1 video with MP2 sound, decoded with pl_mpeg (MIT), the lightest format the chip can play. The
full app has played it since Build 4 (`app/video.c`); its log already counts pictures shown and skipped. **Not yet
measured on the RG280V with a full-length film**, so the first step is a measurement, not new code.

**How to make a film smooth on this chip:**
- **The film gets the whole chip.** While a film plays, the band, the pads and the visualisers stop, and the menus
  aren't drawn. Nothing else competes.
- **The film's own size, no bigger.** Most films are wide: the converter makes them 320 x 180 (16:9) or 320 x 136
  (2.39:1) with black bars drawn once, not 320 x 240. That's 25-45% fewer pixels to decode on every picture.
- **The film's own speed:** 24 or 25 pictures a second as the film was made, so there is no judder from changing it.
- **Pictures decoded ahead:** a decoder thread keeps a few pictures ready, so a hard scene can borrow time from an
  easy one. Each picture is shown when the sound reaches its time (the sound is the clock), so lip-sync holds.
- **Colour conversion on the graphics chip:** the decoder's pictures go to the screen as YUV and the graphics chip
  turns them into colours, instead of the main chip doing it pixel by pixel. *(Guess: needs checking that SDL's
  renderer on this device takes YUV; if not, a tuned conversion in C.)*
- **Converter settings chosen by measurement:** bitrate and picture-group settings tuned on the device so decoding
  stays well inside the time for one picture, at the best quality that fits. One drag-and-drop on the PC
  (`tools/to_handheld_video.bat`, ffmpeg on the PC only).
- **If full speed still doesn't fit:** the device has a hardware video unit with a kernel driver but nothing that uses
  it yet (BRIEFING.md). That's a larger research job, kept as the last resort.

**Comfort for a whole film:**
- Carries on where you left off, per film, even after Sleep or switching off.
- Skip 10 seconds and 1 minute; a position bar that appears on a press and fades.
- Subtitles from an `.srt` file next to the film, in the case font, with a size choice.
- Screen brightness (13 levels) and the playback level (the Volume buttons, per plan 08) without leaving the film.
- Fit, fill or zoom for films that don't match the screen.
- The screen never dims during a film; the battery level shows on pause; a sleep timer.

**Done when:** a two-hour converted film plays start to finish on the RG280V with fewer than 1 picture in 1,000
skipped, no gaps in the sound, and lip-sync that Terry is happy with, all from the log.

**H.264 on the handheld: not realistic.** There's no ready-made decoder that is both licence-clean and light enough
on a 996 MHz chip with no video hardware in use. The light options I know of are old, incomplete, or heavy, and I
haven't confirmed any licence in this session. Treat this as a guess until someone tests a candidate on the device.

**Convert on the PC (the route for everything else):** `tools/to_handheld_video.bat` (and `.sh`) already uses ffmpeg
on Terry's PC. ffmpeg is fine on the PC because it never ships; it's not bundled with the handheld. Any video
(MP4, MKV, MOV) becomes MPEG-1 at 320 x 240, 25 fps, MP2 at 32 kHz.

**Honest limits:** 320 x 240 is small; the handheld has no video out; the screen is 320 x 480 with tall pixels, so
the video is drawn at 320 x 240 and stretched, as everything else is. Lip-sync holds only while the sound doesn't
gap.

## 7. Working with the band and the song

| Idea | Feasible? | Notes |
| --- | --- | --- |
| Songs exported from Song appear in the player | **yes, cheap** | They're WAVs in `Music/`; the list shows them |
| Play a file under the band, the band muted or not | **yes, cheap** | Same mixer as the pads; Y listens alone |
| Catch a loop of a file (A-B) into Compose or a pad as a sample | **moderate to large** | Needs a "user sample" voice in md-core (none exists yet; the sampled instruments are fixed packs). Then one loop sits on a pad as a catch. **Personal use only:** a file made from someone else's music shouldn't be shared or sold |
| The band plays along with a file at its tempo | **large, uncertain** | Needs beat tracking to find the tempo; wrong tempos sound awful. Cheaper version: tap the tempo (or type it) and the band follows that tempo while the file plays. Tempo-finding can come later, only if Terry wants it |
| Shared settings: Help, colours, Sleep, the master stage | **yes** | One set of colours and the same Help |

**Licence and copyright:** the player is for files the user owns or is allowed to use. The app must not carry any
music, and any file that goes into the OPK is licence-checked (none in this plan).

## 8. Milestones

| # | What Terry gets | Effort | Checks |
| --- | --- | --- | --- |
| P1 | Player tab: folders, queue, play, pause, seek, resume, the four formats, tags, A-B | large | sound never gaps; ASan; QEMU pictures match the PC |
| P2 | Spectrum, waveform, beat shapes, album art, calm mode | medium | load meter at the busiest moment; no gaps with the band |
| P3 | The listening options: EQ, bass, sleep timer, ReplayGain, shuffle, bookmarks | medium | each option audible; A-B exact to the sample |
| P4 | Video for whole films: measure first, then the film-gets-the-chip mode, its own size and speed, pictures ahead, resume, subtitles, brightness, converter tuned | large | a two-hour film with under 1 in 1,000 pictures skipped and no sound gaps, from the log |
| P5 | Song to player, Y listen, loop catch to a pad, tap tempo | large | the scripted first run still passes; save opens in the full app |
| P6 | Crossfeed, gapless, crossfade, speed (if it fits) | medium | sound under load |

**Before every OPK:** `make test`, `make test-api`, md_song_test, ASan, QEMU pictures, and a check that **no personal
data is in the OPK** (no tags from Terry's files, no backups, no music, no video).

## Open questions for Terry

*Answered 17 December: 1, yes, a sixth tab, Player. 2, video must play smoothly enough to watch a film comfortably
(section 6).*

1. Is a sixth tab, Player, right, or would you rather it sit under Song?
2. Video: is 320 x 240 at 25 frames a second worth keeping if it takes most of the chip, or would 15 frames be fine?
3. Is a loop catch into a pad worth the work, and should it be personal-only?
4. Band along with a file: is tap-to-set tempo enough, or do you want the tempo found automatically?
5. Which listening options matter most? (The list above is in the order I'd ship them.)
6. Shall the player be in the first-run cards, or found by moving along?
