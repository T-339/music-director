---
title: Handheld Build 6.3, Band style (blend a style, follow your chords, surprise, memory)
who: Terry (T-339)
ai: Claude Code
date: 2026-12-13
status: trying it
files: handheld/core/md_band.c, handheld/core/md_band.h, handheld/core/md_song.c, handheld/core/README.md, handheld/app/screens.c, handheld/app/main.c, handheld/app/README.md, handheld/app/opk/default.gcw0.desktop, handheld/tools/md_song_test.c, handheld/BRIEFING.md
idea-board:
---

## What changed
The Band screen has a new **Band style** page (B on Band). On it:
- **Blend with a style:** mix one of eight styles into the band, by any amount.
- **Follow:** the band follows the chords you play on the Chords screen, and loops them when you stop. It can follow
  the pads' chords too.
- **Surprise:** how far the players stray from their tunes.
- **Memory:** how often an earlier tune comes back, changed.

## Why
Terry asked whether Google's Magenta RealTime could be used for the band.
- It can't run on the RG280V: even its smallest model needs an Apple Silicon Mac.
- It makes sound, not notes, so catches and Edit notes couldn't work on what it plays.

Its best ideas were made the band's own way instead:
- mixing styles by amount
- accompanying what you play
- a randomness control
- a memory of what came before

## How to try it
- **Follow:** start the band, then go to Chords and play a few chords, one a bar.
  - The band changes to each one from its next beat.
  - Stop playing and it loops your progression.
  - Back on Band, the chord box says "Your chords".
  - On Band style, A on Follow lets go of them.
- **Blend:** on Band style, pick a style under "Blend with" and turn up "Blend" (hold L2 or R2). At 100%, Metal makes
  the guitar gallop. Lower values drift between your band and the style.
- **Surprise and Memory:** turn Surprise up for leaps, rests and the odd different chord, or down to 0% for the same
  tune every time. Memory brings back old tunes, changed.

## Technical notes (for people and AIs)
- **The style blend** (md_band.c):
  - `MdBandSet` has `style`, `blend`, `follow`, `surprise` and `memory`.
  - The band keeps your settings (`set`) and plays with `pl`, which is `set` with the style blended in.
  - Feel, swing and fills are blended smoothly, and so is the groove's timing (the bias table).
  - The guitar's and bass's patterns follow the style in `blend` of 2-bar stretches (`blend_draw`).
- **Follow:**
  - `md_band_follow_chord(root, ivs, n)` keeps a chord per bar, up to 8 bars.
  - A chord played in the last three sixteenths of a bar counts for the next bar.
  - Once you stop, the band loops the progression, rounded up to 1, 2, 4 or 8 bars. A restart carries on from the top.
  - A chord change mid-bar strikes the pad chord again on the next beat. The old chord is let go by tag (`PAD_TAG`).
  - `chord_from` bends the scale so the melodies fit the chord.
  - Following the pads: the player works out each pad's notes for the coming bar by pitch class (`pads_pcs`, with bass
    counting more), then `md_band_follow_pads` picks the best major or minor chord.
- **Surprise:**
  - `sfac` is 1 at 35%, which is how the band played before. It scales how much motifs mutate and how often ornaments
    come.
  - Above 40%, the lead leaps. Above 50%, there are rests, and now and then another chord for a bar.
  - At 35% no new random numbers are drawn.
- **Memory:**
  - A bank holds the last 4 leading motifs.
  - With the memory's chance, a mutated one plays in the lead's third quarter, or becomes the next rising tune. The
    message then says "An earlier melody comes back, changed".
- **Saving:** settings are saved as `st.bandStyle` {style, blend, follow, surprise, memory}, written only once changed.
  The phone app keeps it as it is.
- **App:**
  - `screens.c` has pop 18 (`draw_bstyle_pop`, `press_bstyle_pop`).
  - `ch_play` passes each chord to the band.
  - `MdBandInfo` has `following` and `prog`.

## Checked
- [x] `make test` 75/75, `make test-api` 183/183, `md_song_test` 184/184 on Terry's song. The new checks cover:
  following within a beat, looping "D F#m" a bar each, following the pads, Metal blended in, surprise and memory at
  100%, and saving and loading.
- [x] The phone's own code loads a save with `st.bandStyle`, with no page errors.
- [x] Under AddressSanitizer (PC build):
  - Band style changed and saved.
  - Chords played on the Chords screen were followed ("D C Em").
  - The pads were followed ("Pads' chords").
- [x] The MIPS build's screens under QEMU are the same as the PC's, apart from the backup's file name and the home path.
- [ ] On the RG280V, and listened to

## Open questions
- Is one chord a bar right for following, or should it keep two (a half bar each)?
- A catch made while the band follows your chords is labelled with them, as the band played them (`chord_at`). One
  made while it follows the pads is labelled with the band's own chords for the bars before the current one. Is that
  good enough?
