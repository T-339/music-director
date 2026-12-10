# MD Build 1: your song on the RG280V

The first build of the handheld app itself. It plays your song from the phone with md-core:

- **Pads** play your 16 pads, coming in on the loop as on the phone. You can move pads and change each pad's sound.
- **Catches** shows your shelf, starred first, with stars you can change. You can play a catch on its own.
- **Song** plays the song from the top or from any block, or loops a section.
- **Settings** has the Pads volume, text size, slide length, saving, a button test and quit.

What you change on the handheld goes back to the phone. Saving writes a backup the phone loads with its own
"Load a backup file…" button. Everything else in the backup is written back exactly as it was.

**Band, Compose, Drums and Media are still the mock-up** from the screen tests. They're marked "mock-up" at the
top and play nothing; they come in later phases.

## Running it

1. Your backup should be in the handheld's **Home** folder from the earlier tests. To use a newer one, save a backup
   on the phone (Song tab, "Save a backup file") and copy the `.json` file there. The app loads the **newest**
   backup in Home when it starts.
2. Connect the RG280V to the PC, open **Apps**, and copy `md-app.opk` into it.
3. Unplug it, then find **MD Build 1** in the menu and start it. The screen tests can stay or go.

## Buttons

Hold **L1** for the screen picker, as in the screen tests. A quick tap of L1 goes back to the last screen.
**Select** opens a small menu: save changes, quit.

| Screen | Button | Does |
|---|---|---|
| Pads | D-pad | pick a pad |
| | A | start or stop it, on the loop (the phone's launch timing) |
| | Y | start or stop it straight away |
| | X | its sound settings (below) |
| | R2 | pick it up to move it. The D-pad moves it, A puts it down (it swaps with the pad there), B puts it back |
| | Start | stop all pads at the next bar (or stop the song if it's playing) |
| Pad settings | Up/Down, Left/Right | the phone's pad sheet: volume, bass, middle, treble, tone, reverb, echo and pan, in the phone's steps. Changes are heard from the pad's next notes |
| | A on "Move this pad" | move it, as with R2 |
| | A on "Put the sound back to normal" | all eight settings back to the start |
| | Y | start or stop the pad straight away, to hear the change |
| Catches | Up/Down | pick a catch |
| | X | one more star (0 to 5, then none). Starred catches move to the top, as on the phone |
| | Y | play it on its own, or stop it (the phone's "Play alone") |
| | A | its details: layers, stars, which pads it's on |
| Song | Left/Right | pick a block of the song line |
| | A | play the song from that block |
| | Start | play the song from the top, or stop |
| | Down, then A | loop a section |
| Settings | Up/Down, Left/Right, A | Pads volume, text, slides, save changes, button test, quit |

The Pads volume, text and slide settings are kept in `md-handheld.cfg` in Home.

## Saving, and going back to the phone

- **Settings → Save changes** (or Select → Save changes) writes `music-director-backup-handheld.json` in Home.
  Quitting saves first if anything changed.
- That file is now the newest, so the handheld loads it next time. If you copy a newer backup from the phone,
  that one wins.
- **To take the changes to the phone:** copy `music-director-backup-handheld.json` to the phone, then on the
  phone use Song tab → "Load a backup file…" → "Replace everything with this backup". Moved pads, pad sound
  settings and stars come across.
- Saved on the handheld: moved pads, each pad's eight sound settings, and stars. Starring a catch also marks it
  kept, as the phone does. Nothing else in the backup changes, down to the last digit of every number.
- The backup's "saved" time is moved on by how long the app ran, so the handheld's clock doesn't matter.
- The Pads volume isn't in the backup, because the phone doesn't keep it either (a known phone bug). The
  handheld keeps its own.

## What it writes to Home

| File | What |
|---|---|
| `music-director-backup-handheld.json` | your backup with the handheld's changes |
| `md-handheld.cfg` | the handheld's own settings |
| `md-app.log` | what happened: the backup loaded, saves, and every 30 s the frame rate, what drawing costs, the sound's load and any gaps |

## Building

```
make desktop        # for this computer (SDL2 development files): ./md-app-desktop
make opk CROSS=... SDL_INCLUDE=... SDL_LIBDIR=...   # for the RG280V, as for the screen test
make shots BACKUP=file.json   # pictures of every screen at every text size, in shots/
```

For checking on a PC: `MD_TEST_SECONDS=n` quits after n seconds. `MD_PRESS="wait:1,A,catches,X,..."` presses
buttons by itself: a screen name goes there, `wait:s` waits, and a button name presses it. `MD_FRAMES=dir` saves
the frames shown, and `MD_FORCE_ABGR=1` draws in the RG280V's colour order.

The engine calls the app uses are checked by `make test-api` in `handheld/` (`tools/md_song_test.c`). That
includes saving: an unchanged backup comes back byte for byte, on the PC and under the MIPS emulator.
`tools/save_check.js` lists what a handheld save changed. `tools/phone_load_check.js` loads a backup into the
phone app through its own restore button, in a headless browser.
