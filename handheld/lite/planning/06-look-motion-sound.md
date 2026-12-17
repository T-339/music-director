# Look, motion and sound: the refinement

*Added 17 December at Terry's request: "focus on UX, so visually pleasing and interesting animations and a useful
suite of instruments, nothing that sounds odd or would generally be redundant, I'd rather have a smaller choice of
really good sounding standard instruments than a wide range of jank, so pull from the highest rated sources."
This page sits beside the brief (04) and changes its instrument rows.*

## 1. The instruments: fewer, better

**The rule:** every instrument earns its place. No 128-instrument list. Each band part offers only the instruments that
suit it, all of them loudness-matched so switching never jumps in volume. Terry's ears approve the set before it ships.

| Slot | Pick (source, licence) | Used by |
| --- | --- | --- |
| Grand piano | Salamander Grand Piano (CC-BY 3.0), cut to 3–4 velocity layers | Chords, Pad, Lead |
| Electric piano | GeneralUser GS (kept: no free one is clearly better and licence-clean) | Chords, Pad |
| Organ | GeneralUser GS, or drawbars made by md-core (no licence question, light on the chip) | Chords, Pad |
| Nylon guitar | GeneralUser GS (kept) | Guitar, Acoustic, Chords |
| Steel acoustic guitar | GeneralUser GS (an SFZ guitar if its CC0 licence file checks out) | Acoustic, Chords |
| Clean electric guitar | FreePats Clean Electric Guitar (CC0) | Guitar, Chords |
| Finger bass | Karoryfer bass (CC0, licence file to be checked) | Bass |
| Upright bass | GeneralUser GS (kept) | Bass |
| String ensemble | VSCO 2 Community Edition (CC0), one looped ensemble | Pad, Rising |
| Brass | VSCO 2 Community Edition (CC0), trimmed | Lead, Rising |
| Mallets (vibes or marimba) | VSCO 2 Community Edition (CC0) | Arp, Lead |
| Choir "aahs" | GeneralUser GS (kept) | Pad |
| Acoustic drum kit | Karoryfer Big Rusty or Swirly Drums (CC0), cut right down | Drums |
| Brush kit | Karoryfer Swirly Drums brushes (CC0) | Drums |
| **Synth voices** (md-core, already tuned for the RG280V) | Warm pad, synth lead, synth bass, arp pluck, electronic kit | Every part, as today |

**Not used, and why:** anything non-commercial (e.g. jRhodes), share-alike (AVL drums, parts of Virtual Playing
Orchestra), "no redistribution" freebies (Spitfire LABS, most pianobook), or with unclear origins.

**How the set is made (milestone MS):**
1. **Licences checked from each source's own licence file**, not catalogue pages. Anything unclear is dropped.
2. A new tool turns the SFZ sources into the handheld's own pack format (which already follows SoundFont rules):
   fewer velocity layers, every few notes rather than every note, tidy loops, Ogg at a sensible quality.
   **Targets:** the pack under 40 MB, and under 120 MB in memory once prepared.
3. **Loudness-matched**: every instrument at the same level, so switching sounds never jumps.
4. **An audition set for Terry:** the same 8-bar phrase rendered as a WAV for each instrument, next to the current
   GeneralUser GS version. Terry listens and picks. Nothing goes in without Terry's ears.
5. **Credits:** Salamander needs a credit line (CC-BY) in CREDITS.md and on the Help screen. The CC0 sources get one
   anyway, as thanks.
6. AGENTS.md says no new samples unless Terry agrees: this request is that agreement, logged in contributions/.

**What it does to sound on the chip:** sampled voices cost less than synth voices per note, but take memory. Fewer,
better instruments means less memory than the full GM bank, so this should help rather than hurt. M1's timing log
checks it.

## 2. The look

- **Terry's own style carries on:** the RG280V case colours from Build 5.3 (gold top bar, maroon tabs, cream
  highlight, small black button badges), Barlow Semi Condensed text, panels with small rounded corners.
- **Each part has one colour everywhere**: the bass is the same colour as a Band column, a row in Compose, a pad tile,
  and a stripe in the Song. You can follow a part through the whole loop by its colour.
- **Big where it matters:** the chord name on Chords, the count-in numbers and REC, the "Saved" message. Small text
  only for details.
- **Each instrument has a small drawn icon** (piano keys, a guitar, a drum), made for this app, so the picker reads at a
  glance.

## 3. Motion: lively, but never at the sound's expense

**Rules:** drawing runs below the sound (as now), small areas only, at most about 20 frames a second. Full-screen moves
last a few frames and only when you press something. If the sound load passes about 75%, motion calms down by
itself to the essentials (beat lights and playheads). Help has a **Motion: full / calm** choice.

| Where | What moves | Why it helps |
| --- | --- | --- |
| Everywhere | The tab strip's highlight glides to the new tab (about 120 ms); the beat lights in the top bar pulse on each beat | You always know where you are and that the music is in time |
| Band | Columns rise and fall smoothly, with a peak that drifts down; the energy lights fill like a level | You see who's playing before you catch |
| Catch (L1) | The last 4 bars flash and fly into the Compose tab; "Caught!" | You see where your catch went |
| Compose | A playhead sweeps the notes; a placed note pops in, a deleted one fades | Edits feel solid; you see what's playing |
| Pads | Playing pads breathe on the beat; a ring shows each loop's progress; a pad waiting for the bar blinks on the beat until it starts; a new pad drops in | The most useful one: you see a press was heard and when it will start |
| Recording | Big 4-3-2-1 count-in; the red border pulses on each bar | No doubt about when you're recording |
| Chords | The chord name blooms as it sounds; the D-pad ring tile lights; a ripple from the pressed button | It feels like an instrument |
| Song and WAV | The song's waveform draws left to right as the WAV renders, then a tick and the path | Waiting is something to watch, and it shows the song |
| First run | Cards slide up gently and slide away when their step is done | Guidance without pop-up shocks |

Every animation is checked in the timing log: no gaps in the sound with motion on, at the busiest moment.
