# Effects: a full chain on every part and pad

*Planning only, no code. Written 17 December after Terry asked: "are we going to have a full suite of effects? i want
the full chain of chorus, reverb, distortion, phase, flange, eq, modulation, pitch shifter, harmoniser and any common
effects i may have missed ... so i would have my line saved to a pad, edit the notes and be able to apply effects. so
it should be accessable from compose too". This changes the brief (04): "Edit pad knobs" was cut; effects now come
back, as one chain shared by Compose and Pads. Costs are guesses until measured on the RG280V.*

## 1. What md-core already has

- **Per pad and per band part, a channel strip** (`MdPadFx`): 3-band EQ (shelf 220 Hz, peak 1 kHz, shelf 3.5 kHz),
  tone (a low-pass with resonance), drive, pan, and sends to the echo and the reverb.
- **Shared**: one reverb (a feedback delay network, tuned for the handheld), the echo (dotted eighth, follows the
  tempo), a gated reverb for the snare, the sidechain duck, warmth, width.
- **The master stage**: EQ, a "glue" bus compressor, then the limiter.
- Filters already run in fixed point, which is much faster on this chip.

So EQ, drive, filter, echo and reverb exist. The rest is new.

## 2. The chain: one per part, the same in Compose and on Pads

- **Effects belong to the part's sound.** Open a part in Compose or a pad on Pads and you see the **same chain**.
  Change it in either place; a catch placed on a pad brings its chain with it.
- **Up to 4 effect slots in any order**, then the EQ and pan that are always there. Each effect has an **Amount**
  (wet/dry) and at most two more settings with plain names, plus three starting points: *Subtle, Classic, Wild*.
- **Buttons, following the one button map:** Up/Down picks a slot, Left/Right changes its main setting, **A** adds or
  swaps an effect, **X** takes it away, **Y** listens to this part alone through its effects, **R1 held** reaches the
  second setting, **Volume +/-** sets the part's level (plan 08). Where it opens: an **Effects** row on the part in
  Compose and on the pad in Pads.
- **Looks:** each slot a small tile in the part's colour with a live picture of what it does (a wobbling line for
  chorus, a sweeping notch for the phaser, a clipped wave for distortion), drawn under the motion rules (06).

## 3. The effects

| Effect | Kind | Cost on the chip (guess) | Notes |
| --- | --- | --- | --- |
| EQ (now 4 bands, with a sweepable middle) | tone | cheap | exists as 3 bands |
| Filter: low, high, band-pass, with resonance | tone | cheap | exists as "tone" |
| Auto-wah / envelope filter | tone | cheap | the filter follows how hard the part plays |
| Overdrive, distortion, fuzz | drive | cheap | exists as one drive; three characters |
| Bitcrusher / lo-fi | drive | cheap | |
| Chorus | modulation | cheap-moderate | one short delay line with a slow wobble |
| Flanger | modulation | cheap-moderate | the same with feedback |
| Phaser | modulation | cheap-moderate | 4 or 6 all-pass stages |
| Tremolo, auto-pan, vibrato | modulation | cheap | all can lock to the tempo |
| Ring modulator | modulation | cheap | |
| Rotary speaker | modulation | moderate | organ classic |
| Echo: straight, ping-pong, tape | time | cheap (memory) | exists as a send; becomes a slot too |
| Reverb: room, hall, plate, spring | space | moderate-heavy | the sends stay shared (2-3 reverbs for the whole song), so 20 pads don't mean 20 reverbs |
| Compressor, gate, limiter | dynamics | cheap-moderate | |
| Stereo widener | space | cheap | |
| Pitch shifter | notes | **free** | on a note part it moves the notes (octaves, semitones, fine), so it sounds perfect |
| Harmoniser | notes | one extra voice per harmony | adds 3rds, 5ths or octaves **in the song's key**, on the notes |
| Stutter, tape stop, reverse swell | performance | cheap-moderate | fun on pads, played live |
| Sidechain pump | dynamics | cheap | exists as the duck; can follow the kick on any part |

Pitch shift and harmony work on the notes, not the sound, because every part in Lite is notes played by md-core. That
is cleaner and far cheaper than shifting audio, which this chip couldn't do well live.

## 4. Keeping the sound safe

- **A load meter on the Effects page**; each new effect shows its cost as you add it.
- **A limit measured on the device**: the number of live effect slots across the whole song, set so the busiest song
  plays without gaps. Past it, the page says so plainly rather than letting the sound break.
- **The WAV export always renders every effect in full**, because it renders offline and has as long as it needs.
- **Effects ride the motion rules**: the tile pictures calm first when the load climbs.

## 5. The phone and the full app

Saves stay in the phone backup format. The phone already knows the channel strip (EQ, tone, drive, pan, sends), so
those carry across. **The new effects are handheld-only:** they're saved in an extra field the phone ignores, so on
the phone a pad plays without them. Adding them to the web app is a separate job, only if Terry wants it.

## 6. Building it

| Step | What | Effort | Checks |
| --- | --- | --- | --- |
| FX1 | md-core: the effect slot chain and the cheap effects (filter types, auto-wah, drive types, bitcrusher, chorus, flanger, phaser, tremolo, auto-pan, vibrato, ring mod, widener, compressor, gate) | large | md-core tests for each effect (a known input gives a known output), the 75 browser comparisons and `make test-api` unchanged, timing on QEMU |
| FX2 | Pitch shifter and harmoniser on the notes; echo and reverb types; rotary; stutter and tape stop | medium | tests; the voice pool never overflows |
| FX3 | The Effects page in Compose and Pads, the tiles, starting points, the load meter and limit | medium | ASan scripted run adds effects in both places; QEMU pictures |
| FX4 | Save and load (the phone format plus the extra field), the WAV export with effects | small | a save with effects opens in the full app and on the phone (dry); exported WAV checked |

Rough cost: **10-12 weekly-usage points** (estimates so far have come in at about a third of that).

## 7. Open questions for Terry

1. Build it now, as a milestone straight after M5 (before your check-in), or after the check-in?
2. Should the phone app learn the new effects too (a separate job), or are they a handheld special?
3. Anything missing from the list in section 3?
