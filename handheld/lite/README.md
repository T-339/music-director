# Music Director Lite (RG280V)

A streamlined Music Director for the Anbernic RG280V: catch the band's best moments, shape their parts in Compose,
put them on pads, play the pads into a song, and save a WAV. Five tabs (**Chords · Band · Compose · Pads · Song**)
and one button map. The plan is in `planning/` (`04-brief.md` is the brief, `05-build-plan.md` the milestones).

It is its own app beside the full one (`../app`, Build 6.5), with its own sources, Makefile and OPK. It uses the
shared sound engine md-core (`../core`) and the drawing code (`../screentest/ui_draw.c`, fonts made by
`../tools/make_fonts.py`) unchanged.

## What's new in MS: the sound set (a candidate: Terry's ears decide)

- **A smaller set of instruments** in Lite's own pack, `sounds/md-lite.pack` (made by `../tools/make_lite_pack.py`;
  where each sound comes from and its licence: `sounds/SOURCES.md`). New: grand piano (Salamander Grand Piano V3, 4
  velocity layers), strings, brass and marimba (VSCO 2 CE), finger bass (Karoryfer Black And Blue Basses). Kept from
  GeneralUser GS: electric piano, organ, nylon, steel and clean electric guitars, upright bass, choir, and the drum
  and brush kits. Every sound is set to the same loudness (-20 LUFS over its test phrase), so switching doesn't jump.
- **This is a candidate set.** Listen to `audition/` first (each new sound beside today's). Which ones stay is
  Terry's choice, and anything turned down comes out of the pack.
- **Each Band part offers only the sounds that suit it**, plus the synth voices it had. Pick a part's row, then
  **A** for its next sound and **B** for the one before. The hint bar names the sound. Bass: synth bass, finger bass,
  upright bass, sub bass. Pad: warm pad, drawbar organ, grand piano, electric piano, organ, strings, choir. Arp:
  synth arp, pluck, marimba. Guitar: synth guitar, clean guitar, nylon guitar. Lead: the band's mix, synth lead, grand
  piano, brass, marimba. Rising: the band's mix, synth lead, strings, brass. Acoustic: pluck, nylon guitar, steel
  guitar. Drums: the Kit row (A/B on Drums changes it too), now with the sampled drum kit and brush kit as well.
  Lead and Rising take turns (a rising melody takes over as the lead), so their two sounds swap as the melodies pass.
  The Chords tab plays on the Pad's sound.
- A sampled sound is got ready the first time it's chosen, by a thread of its own: its synth stand-in plays for the
  few seconds that takes.
- **Help** carries the sounds' credits (Salamander's CC BY 3.0 credit among them; all of them in `../../CREDITS.md`).
- **Size and memory:** the pack is 8.7 MB. With every sound ready it takes **59.2 MB** of memory (measured by the
  test's sound check: md-core's `md_gm_bytes`). Only the sounds chosen are got ready, so it is usually much less.

![A part's sound](pictures/m-ms-band-sound.png) ![Help with the credits](pictures/m-ms-help-credits.png)

## What's new in M1: Band, Chords and the timing log

- **Band** (the home tab) plays as soon as the app opens, softly (energy 35%), on md-core's band. On the left are
  Energy, Style, Tempo, Key, Kit and a row for each of the eight parts; **Up/Down** picks a row and **Left/Right**
  changes it (a part's row: its level). On a part's row **Y** plays it alone (Y again: everyone back) and **X** leaves
  it out (X again: back in). **Start** plays and stops the band, on any tab. On the right: the band's chord now and
  next with what it's doing, the energy lights (they fill like a level as the band's energy moves to your setting;
  the cream mark is the setting), and a column for each part that rises and falls with what you hear, with a cream
  peak that waits a moment and drifts down. A faint line in each column is its level setting.
- **One colour per part**, defined once (`LITE_PART` in `screens.c`), for every tab to use: drums orange, bass blue,
  pad violet, arp teal, guitar amber, lead rose, rising green, acoustic tan.
- **Chords**: **Y X A B** play the key's chords I, ii, iii, IV (in A minor: Am, Bdim, C, Dm); with **R1** held, the
  next four (V, vi, vii and I an octave up). Hold the **D-pad** to change the chord (up maj/min, up-right dom 7, right
  7th, down-right 9th, down sus4, down-left 6th, left dim, up-left aug); moving it while a chord sounds plays the
  chord again changed. The chord's name is big and blooms as it sounds, the D-pad's tile lights, a ripple spreads from
  the button, and the notes are listed under the name. Letting go of the button lets the chord go. **The band follows
  the chords you play** (from its next beat), and keeps looping the last ones you played. The chords play on the
  band's pad sound (organ), so the Pad part's level on Band sets their volume too.
- **Everywhere**: the tab highlight glides to the new tab (120 ms), and four **beat lights** at the right of the top
  bar pulse on each beat as you hear it (the first one bigger).
- **Motion rules**: the screen is drawn at most 20 times a second, only the areas that changed, and only when
  something changed; drawing runs below the sound. If the sound load passes 75% for a second, motion calms by
  itself (no glide, bloom or ripple; columns twice a second; the beat lights carry on) and comes back after 3 s
  below 60%. **Help** (Select) has **Motion: full / calm** to choose calm for good.
- **Not yet:** a Chords take (L1, then Start keeps it) needs the catch-making from M2, so Start on Chords plays and
  stops the band for now. Nothing is saved yet; Compose, Pads and Song are still placeholders.

![Band](pictures/m1-band.png) ![Bass alone](pictures/m1-band-alone.png) ![Help](pictures/m1-help.png)
![Chords](pictures/m1-chords.png) ![Chords, right held](pictures/m1-chords-change.png) ![Chords, R1 held](pictures/m1-chords-upper.png)

## The timing log

Every run writes **`md-lite-timing.txt`** in the handheld's home folder, beside `md-lite.log` (never in the OPK).
To get it: connect the RG280V to the PC with its cable, open the device in Windows, then **Home**, and copy
`md-lite-timing.txt` (on the device it's `/media/data/local/home/md-lite-timing.txt`). The run before stays as
`md-lite-timing-before.txt`, so quitting and starting again doesn't lose it.

One line a second: **sound** (the share of time spent making sound), **worst** (the slowest buffer against one
buffer's time, 64 ms: above 100% it can't keep up), **buffers**, **gaps** (buffers that came more than 1.5 buffers
late: heard as clicks or drop-outs), **fps** (pictures drawn), **draw** (time to draw and show one, and the worst),
**area** (the share of the screen drawn), **motion** (full or calm) and the tab. The last line, **SUMMARY**, has the
averages and worsts for the whole run. Quit through Help so the summary is written.

## M0, the skeleton

The sound opened as the full app does (32 kHz, a 2048-frame buffer, md-core with 64 voices); 320 x 240 drawn and
stretched 1 x 2 to the panel; the tab strip and hint bar; **L2 / R2** between the tabs; **Select** opens Help with
Quit, which follows the full app's Build 2.1-2.4 lessons (a watcher ends the app if quitting is stuck for 6 s, and on
the handheld the app never asks SDL to close the sound). Everything goes to `md-lite.log` in the home folder.

## Building

Set up the toolchain first (`TOOLCHAIN.md`, one script), then in this folder:

```sh
make desktop      # for this computer (SDL2 development files): ./md-lite-desktop
make asan         # the same with ASan and UBSan: ./md-lite-asan
make opk          # the RG280V build, packaged as opk/md-lite.opk
```

On a PC the RG280V's buttons are keys: arrows, A = Left Ctrl, B = Left Alt, X = Space, Y = Left Shift, L1 = Tab,
R1 = Backspace, L2 = Page Up, R2 = Page Down, Start = Return, Select = Escape.

## The scripted test

```sh
make test         # the ASan build runs the script: pictures, sound and logs in shots/pc, then checked
make test-qemu    # the RG280V build runs the same script under qemu-mipsel (shots/mips); pictures compared with the PC's
make pictures     # make test, then its pictures of Band, Chords and Help into pictures/ (m1-*.png, m-ms-*.png)
```

The script (`SCRIPT` in the Makefile) goes through Band (energy up, down to Bass, its level down, Bass alone, Bass
left out, back in, A: its next sound, Finger bass), Chords (Y; Right held and A; R1 held), back to Band, then Help (Motion to calm) and Quit. Both runs use
SDL's dummy video and disk sound drivers. A picture is saved each time the screen settles (nothing moving), and the
test runs with `MD_STILL=1`, which holds the live readings (meters, beat, the band's chord) steady so the PC and the
RG280V build draw the same. With `MD_SOUND_CHECK=1` the app first gets every sampled sound in the
set ready and plays a note of each (a kick and snare for the kits), logging each one's peak and the memory they all
take. `tools/check_run.py` checks the 27 pictures, that all 14 sampled sounds played, that the log shows each step (the band on,
Bass alone and left out, the chords Am and Cmaj7, Motion calm, Quit and "quit: closed") with nothing stuck or
crashed, that drawing only the changed areas gave the same picture as drawing it whole, that the timing log has its
lines and summary, that the band isn't silent, and for the QEMU run that every picture is byte for byte the PC's.
ASan reports would end the run with an error.

Settings for checking by hand: `MD_PRESS="wait:1,L2,+Right,Y,-Right"` presses buttons by itself (a name presses and
lets go 0.6 s later, `+name` holds, `-name` lets go), `MD_FRAMES=dir` saves each settled picture (PPM),
`MD_STILL=1` holds the live readings steady, `MD_TEST_SECONDS=n` quits after n seconds, `MD_FORCE_ABGR=1` draws in
the RG280V's colour order, and on the RG280V build `MD_FREE_AT_EXIT=1` quits the long way.

## Trying M1 on the RG280V

1. Copy `opk/md-lite.opk` into **Apps** (as below) and start **Music Director Lite**. The band should start at once,
   softly, with the columns moving and the beat lights stepping along in time.
2. On Band: Up/Down to **Energy**, Right a few times; the energy lights should climb towards the cream mark over a
   few bars and the band get busier. Try **Style** and **Tempo**.
3. Down to a part (say **Bass**): Y plays it alone, Y again brings everyone back; X leaves it out.
4. L2 to **Chords**: press Y, X, A, B; then hold Right and press Y (a 7th chord); hold R1 for the upper four. After
   a few chords the band's chord (Band tab, top right) should follow yours.
5. Select: Help, Motion. Quit through Help, then copy `md-lite-timing.txt` off **Home** and send it back. Listen
   especially for clicks or drop-outs while the columns move and while switching tabs.

## The OPK

`opk/md-lite.opk` holds only `md-lite`, `default.gcw0.desktop` ("Music Director Lite"), `icon.png` and the sound set
`md-lite.pack`. Connect the
RG280V to the PC, open **Apps**, copy `md-lite.opk` into it, unplug, and start **Music Director Lite** from the menu.
It sits beside the full app (a different file name) and doesn't use the full app's sample pack.
In MS it is about 7.9 MB (the sound set).
