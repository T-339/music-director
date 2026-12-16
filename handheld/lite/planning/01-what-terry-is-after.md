# What Terry is after

*Phase 1 of the "lite" handheld app. Sources: handheld/BRIEFING.md, handheld/BATCH.md, handheld/app/README.md,
handheld/core/README.md, HANDOVER.md, contributions/, the git log, and Terry's two earlier Claude Code sessions about
the Chords screen. Ordinary claude.ai chats weren't available.*

## The core idea in one sentence

A band in your pocket that you play with your thumbs: it makes good-sounding chords and grooves from the first
press, with no music theory needed, and lets you catch the good bits, build them into a song and take it away,
all on the handheld with no PC or phone required.

## What Terry keeps coming back to (in their own words)

- **It's its own instrument, not a copy of the phone.** "why are we referring to phone settings so often? this is a
  stand alone build" (Build 5.5).
- **Sound comes first.** "the sound for the unit needs to be the best this unit can produce, not trying to stay true
  to the phone build", for headphones and for the speaker, "which may be miked up and recorded" (Build 5.5). From
  the Chords spec: "a chord must start within one audio buffer of the press."
- **Playing should turn into music you keep.** On Chords: "I can't loop or save anything" (Build 5.9). The spec asked
  for recording "so a jammed progression can become a song's backing."
- **No theory.** Chords exist so "you play whole chords from the current key without needing music theory."
- **Control over what you hear.** "take off that horrible reverb"; "the sliders are all at zero but there is still a
  part playing. All should be silent."
- **Simple choices over fine ones.** On the master drums: "on/off is enough". On quantise: "everything inside a set
  boundary is quantised."

## What they've loved

- **Chords as a pocket chord synth**: face buttons play the key's chords, the D-pad bends them (minor, 7th, sus and so
  on). It was asked for, then refined over four builds (5.9 to 6.4). This is the clearest "yes".
- **The Band screen**: the band that composes as it goes, with a column per part, energy and feel. Auto mix fixed
  the "guitar too loud" complaint.
- **Catching good bars** and keeping them on a 4×4 grid of pads.
- **Compose step entry**, held notes and copy/paste. **Sampled instruments** and the drum machine.
- **Plain fixes**: Sleep in the menu, renaming "Empty pad" to "Delete pad".

## What was a struggle

- **Finding things.** Deleting a pad was hidden; there was no way back from Edit notes; deleting a note other than the
  last one needed a new gesture; catches and songs couldn't be deleted at first.
- **Too many presses.** Knobs needed hold-to-repeat; the WAV export was buried at the bottom of Master.
- **Chords didn't record at all** in the first version.
- **Silence that wasn't.** Parts still played with every fader at zero.
- **Keeping track of the build itself.** They had to ask "where do we stand with the build" and couldn't download an
  OPK made in another session. That's a lesson for us: every milestone ends with an OPK in one known place.

## What the current build does that a newcomer would never find

Build 6.5 has **16 screens** (Pads, Edit pad, Fit, Band, Part sound, Band effects, Band style, Drums, Catches, Song,
Master, Songs, Compose, Chords, Media, Settings, plus the Select menu). The same button does different jobs on each:
B is "back" almost everywhere but plays a chord on Chords; L2 is record, undo, Master or "sound" depending on the screen.

The ten most hidden things:

1. **Exporting a WAV**: Song, then L2 for Master, then "Save a mastered copy". It's the only WAV route, three screens deep.
2. **Recording**: L2 on Pads, pick a section, A; L2 again stops.
3. **Getting around**: hold L1 for the screen picker, tap L1 to go back, L1 + X for Chords.
4. **Deleting a note**: hold R2 and press the note's button (Compose, Edit notes).
5. **Longer notes**: hold the face button; a tap uses R2's length.
6. **Moving a pad**: R2 picks it up, A puts it down.
7. **Chords' extra layers**: L2 tapped for Notes, L2 held + D-pad for the sound, R1 held for the upper four chords.
8. **Song section tools**: Down then A loops, Down then Y twice undoes a take, Down then X sets bars.
9. **Deleting a pad**: X on the pad, then A twice on "Delete pad".
10. **Saving for the phone**: Settings (or Select) → Save changes writes a backup file. Nothing on screen says that's
    how the phone gets your work.

**In short:** the sound engine and the two best ideas (Chords and the Band) are strong. What a newcomer can't see is how
to get from a sound to a finished, exported track. That's the gap the new app has to close.
