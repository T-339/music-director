# MD Build 6.6: Music Director on the RG280V

The handheld app itself: a music instrument of its own. It makes, plays and saves songs on the RG280V, with sound
made for the RG280V's headphone socket and its speaker. A song can come from another device or go to one as a
backup file (`.json`); that's the only link it needs.

- **Pads** play your 16 pads, coming in on the loop. You can move pads, change each pad's sound, and **record what
  you play into a section of the song** (L2).
- **Band** makes up music in your song's key, scale and tempo (sections, fills, instruments that take turns). You set
  its energy, groove, feel, fills and each part's level; **R2 catches the last bars it played** into Catches. **X on
  a part opens its sound** (instrument, EQ, tone, drive, reverb, echo, pan) and the band's effects. **B opens Band
  style** (new in Build 6.3): blend in a style, have the band follow the chords you play, and set how much it
  surprises and how often old tunes come back.
- **Drums** (new in Build 5.5) is a drum machine: Start, verse A and B, fills and an ending, in 13 styles and any kit,
  at its own volume, keeping time with the pads and the band. Recording a section records the drums too.
- **Catches** shows your catches, starred first. Play one alone, keep or leave out its layers, put it on a pad.
- **Song** plays the song from the top or from any block, or loops a section; edit the song line and a section's bars
  (play from a bar, repeat, delete, swap single pads, turnarounds), with undo. **Master** (L2, new in Build 6.0) shapes
  the whole song's sound and saves a mastered copy as a WAV file; **Songs** (R2) opens another song, starts a new one
  or deletes one.
- **Compose** writes bass, lead, drums, pad, arp and guitar a step at a time on the face buttons, up to 16 bars, and
  saves the result as a new catch. Copy and paste bars, pick each bar's chord, or start from a catch (Build 5.7).
  **Edit notes** (new in Build 5.6, on a pad's sound screen) opens a pad's catch in Compose: set its loop, change
  its notes, and write it back over the pad, with the original kept.
- **Chords** (new in Build 5.9, new controls in Build 6.4) plays whole chords of a key with no music theory needed,
  as a pocket chord synth does: Y, X, A, B are I, ii, iii, IV, and with R1 held V, vi, vii° and I an octave up. The
  **D-pad is the joystick**: hold a direction for a change (7th, 9th, sus4, minor/major ...). **L2 tapped swaps to
  Notes**, where the same buttons play the scale's notes one at a time; **L2 held + the D-pad changes the sound** (all
  the band's voices and all 128 sampled instruments). R2 + Up/Down is the octave. **Start records** a take, to keep as
  a catch or give its chords to Compose. With the band playing, the band follows the chords you play and loops them
  when you stop (Build 6.3; Band style, B on Band).
- **Media** plays music (MP3, FLAC, WAV, Ogg) and videos from the storage card, under the pads and the song if you like.
- **Settings** has the Pads volume, **Sound out** (new in Build 5.5), text size, slide length, saving, a button test
  and quit.

With no backup in Home, the app starts a new, empty song (A minor, 100 bpm): catch from the Band, write in Compose,
and play the drums from there. It's saved as `music-director-backup-handheld.json` once there's something to save.

## Running it

1. Connect the RG280V to the PC, open **Apps**, and copy `md-app.opk` into it.
2. Unplug it, then find **MD Build 6.6** in the menu and start it. It replaces the earlier builds (the same file name).
3. The app loads the **newest** backup (`.json`) in the handheld's **Home** folder, or starts a new song if there's none.

## Buttons

Hold **L1** for the screen picker, as in the screen tests. A quick tap of L1 goes back to the last screen. While L1 is
held, **X** goes straight to **Chords** (it has no direction of its own).
**Select** opens a small menu: save changes, sleep, quit. **Sleep** saves, then puts the handheld to sleep (screen off,
sound stopped); a press of the power button wakes it where it was, the music carrying on from the same place.

| Screen | Button | Does |
|---|---|---|
| Pads | D-pad | pick a pad |
| | A | start or stop it, on the loop (the phone's launch timing) |
| | Y | start or stop it straight away |
| | X | edit it (the Edit pad screen, below) |
| | R2 | pick it up to move it. The D-pad moves it, A puts it down (it swaps with the pad there), B puts it back |
| | Start | stop all pads at the next bar (or stop the song if it's playing) |
| | L2 | record into a section (below); while recording, L2 stops |
| Edit pad | D-pad | pick a knob, the turnaround, the volume fader or a button, in the direction pressed |
| | L2 / R2 | turn the picked knob or the volume down or up, in the phone's steps (bass, middle, treble, tone, reverb, echo, pan; volume up to 150%). **Hold it to keep turning** (new in Build 6.2): a short wait, then about 11 steps a second, faster after a second, so no reverb to full takes under 2 seconds. The knob's name shows its value. Changes are heard from the pad's next notes |
| | L2 / R2 or A on "Turnaround" | off, at the end, or every loop (only for pads 32 steps long or more), as the phone's turnaround button |
| | A on "Move pad" | move it, as with R2 on Pads |
| | A on "Fit to a pad" | the Fit sheet (below). Not while recording |
| | A on "Delete pad" ("Delete"), twice | the pad is emptied (the phone's "Empty this pad"). The catch stays on the shelf; a playing pad stops |
| | A on "Reset sound", twice | all eight settings back to the start |
| | A on "Notes" | edit its notes in Compose. A quick tap of L1 there comes back to Edit pad, on this pad |
| | A on "Effects" | new in Build 6.6: the Effects page (below) for the parts this pad plays. The first change gives the pad its own copy of its catch ("... (edited)"), so other pads with that catch keep theirs; "Put original back" still returns it |
| | A on "Put original back" | only for a pad playing a fitted catch: it goes back to the catch it was fitted from, with the settings it had then |
| | Y | start or stop the pad straight away, to hear it |
| | B | back to Pads |
| Fit sheet | Left/Right on "Fit it to" | the pad to fit to. The pad plays the fitted version at once (nothing is kept until you keep it) |
| | Left/Right on the rest | as the phone's Fit sheet: **Length** (fold, repeat, a window, or leave), **Notes** (gently fit, strictly fit, leave them), **Octave**, **Match its tone and space**, **Use its instrument**, **Hearing** fitted or original |
| | A on "Play both together" | play the two pads together, or stop both |
| | A on "Keep it on pad n" | the pad plays the fitted catch, named "… (fits pad n)" on the shelf |
| | A on "Put it on a free pad" | the fitted catch goes on the first empty pad; this pad is unchanged |
| | B, or A on "Cancel" | nothing changes |
| | Y | start or stop the pad straight away, to hear the change |
| Catches | Up/Down | pick a catch |
| | X | one more star (0 to 5, then none). Starred catches move to the top, as on the phone |
| | Y | play it on its own, or stop it (the phone's "Play alone") |
| | A | its details (below) |
| Catch details | A on a layer | keep it or leave it out (the phone's layer buttons). Pads and "play alone" play only the kept layers |
| | R2 on a layer | just that layer, on the first empty pad ("Just the lead on pad 9"): a part lifted out of a catch, to play on its own or edit (X on the pad, then Notes). The catch itself is unchanged |
| | A on "Add to pads" | put it on the first empty pad, as the phone's "Add to pads": no settings of its own, a turnaround at the end (unless that's off on the phone). The row shows which pads it's on |
| | A on "Listen to it alone", or Y | play it on its own; X adds a star |
| | A on "Delete this catch", twice | it goes from the Catches list. Pads playing it keep playing it (new in Build 6.1): it's kept for them, out of sight, and goes for good once no pad plays it. The song's sections keep their own copies and play on |
| Song | Left/Right | pick a block of the song line |
| | A | play the song from that block |
| | Start | play the song from the top, or stop |
| | L2 | the Master (below): the whole song's sound, and saving a mastered copy |
| | R2 | Songs (below): open another song, or start a new one |
| | X | add a block after the picked one: pick the section and press A (the phone's "+ A"). Below the sections are the phone's ready-made lines ("Make it A B A B C B", "A A B A", "A B A B") and "Clear the line": A twice. A ready-made line makes any section it needs that isn't there yet, empty; empty sections are skipped when the song plays |
| | Y | take the picked block out of the song line (the phone's "Remove the picked block") |
| | Down, then A | loop a section |
| | Down, then Y twice | undo that section's last take: its bars go back to before the take (the phone's "Undo last take"). Not while recording into it |
| | Down, then X | the section's bars (below) |
| Master | Up/Down | pick a row. The two things to do come first, then the settings |
| | A on "Play the song" | play the song from the top (or stop it), to hear the master |
| | A on "Save a mastered copy" | the song with the master baked in, as a WAV in **Music** on the card ("Song 1 mastered Loud 2026-12-13 17.04.46.wav": the song, the style, the date and time, so no copy is written over). The song plays through once from the top while it saves (it can't go faster than playing yet); the row counts the time ("0:05 of 0:13") and it stops by itself at the end, reverb tail included. A again stops it sooner. The row then says when the last copy was saved. Media plays it back |
| | Left/Right or A on "Drums under the song" | on or off (new in Build 6.5): the drum part the song plays over its sections in the Drums style, with its intro bar and ending. Off takes it out at once (on comes back from the next play), for playing and for the mastered copy (named "... no drums"). Drums recorded into a section from the drum machine are part of the section and still play. Saved with the song, as the phone's Song tab saves it |
| | Left/Right on "Style" | ready-made settings: Flat (none), Gentle, Punchy, Loud, Warm, Bright, Wide |
| | Left/Right on the rest | **Low**, **Middle**, **High** (±12 dB at 120 Hz, 1 kHz and 6 kHz), **Glue** (a gentle compressor that holds the mix together), **Loudness** (louder into the limiter), **Width** (0% mono to 200%). Heard at once, saved with the song |
| | B | close |
| Songs | Up/Down, A | open a song: the one open is saved first. Each song is a backup file in Home; a file not made on the handheld is never written over (its changes save as a copy, Song 1) |
| | A on "New song" | a new, empty song line with the same pads and catches, saved as the next "Song N" |
| | X on a song, then A | delete it (Build 6.4): its file moves to the **Deleted** folder in Home, so it can be put back by moving it out again. Not the song that's open. A backup that came from elsewhere (the phone) asks twice. The other songs keep their numbers. B keeps it |
| Section's bars | Left/Right | pick a bar (L2/R2: 8 bars at a time). The row shows how many pads play in it |
| | A on "Edit pads bar by bar" | the section's grid (below), at that bar |
| | A on "Play from this bar" | play the section once from that bar |
| | A on "Repeat this bar" | a copy of the bar goes in after it (the phone's "Repeat") |
| | A on "Delete this bar", twice | the bar is taken out (the phone's "Delete") |
| | A on "Undo last take", twice | as Y twice on the Song screen |
| | A on "Clear section", twice | all its bars and takes go (the phone's "Clear section"). Unlike the phone, a song playing isn't stopped: it plays on, and the cleared section plays nothing |
| | B | close. None of these work while recording into that section |
| Grid | D-pad | move round the grid: a column for each bar, a row for each pad that played in the section (and the drum machine), as on the phone's Song tab. The top line names the row and says if the bar plays, is empty or plays a turnaround (a dark line in the cell) |
| | L2/R2 | 8 bars at a time |
| | A | pick the cell, or unpick it (a white frame; dashed for an empty cell) |
| | Y | pick every bar the row plays in (the phone's tap on a row's name); again to unpick them |
| | X | what to do with the picks: **Delete them**, **Add the pad to empty bars** (the row's pad goes into the picked empty bars, its loop carrying on from the nearest bar it plays in), **Swap for a pad…** (pick a pad: the picked cells play it instead, with its settings, at the same point in its loop), **Make a turnaround** or **No turnaround**, **Clear the picks**, **Undo the last change**. The picks are cleared after each change |
| | Start | play the section once from the picked bar, or stop. The bar playing is lit |
| | B | back to the section's bars |
| Compose | B, Y, X, A | put a note at the amber line (lowest B, then Y, X, A): the notes of the bar's chord (or four notes of the scale), or for drums B kick, Y snare, X hat, A open hat (Up: low, mid and high tom and crash). A drum pressed again comes out. The line moves on by the note's length; on the Pad part it stays, so notes stack into chords, and the same note again comes out |
| | Hold B, Y, X or A | a longer note: it grows while you hold it, at the song's tempo, and the line moves on when you let go. A quick tap gives the length set with R2. A drum held repeats at that length |
| | Left/Right | move the line a step |
| | Up/Down | an octave up or down (with scale notes: along the scale); for drums, the toms and crash or the kit |
| | R2 (tap) | the note's length (1/16 to a bar); for drums, how far the line moves. It changes when you let go |
| | Hold R2, then B, Y, X or A | **delete a note** (new in Build 6.2): the note of that button that starts at the line or sounds over it, anywhere in the piece, not just the last one. If only one note is there, any button deletes it. For drums, that drum on this step. L2 brings it back. While R2 is held the bottom bar says so. Edit notes works the same way |
| | L2 | undo |
| | Start | play it round, or stop (with the pad picked in "Play along with", if any) |
| | R1 | the options (below) |
| Compose options | Left/Right or A | **Part** (bass, lead, drums, pad, arp, guitar), **Notes** (chord or scale), **Length** (1, 2, 4, 8 or 16 bars), **Go to bar**, **Chords** (ready-made ones, your own, or any pad's), **This bar's chord** (the key's chords first, then all 24), **Play along with** (a pad), **Sound** (the part's instrument; X goes to the sampled ones, then to all 128), **Effects** (A: the Effects page, below), **Copy from this bar** (1, 2, 4 or 8 bars, this part or every part; A copies), **Paste at this bar** (A), **Quantise** (A: below), **Clear this bar**, **Clear this part** (twice), **Start from a catch** (pick one; A, twice if not saved), **Save to a free pad**, **Start again** (twice if not saved). B or R1 closes |
| Effects page (Edit pad, Compose and Edit notes options) | Up/Down | new in Build 6.6: the part (the top row) or one of its 4 slots |
| | Left/Right | on the top row, the part; on a slot, which of its three settings L2/R2 turn (1 is the main one) |
| | L2 / R2 | turn it (hold to keep turning); on the top row, the part's level (0 to 150%) |
| | A | add an effect, or swap it: the list of 30, Left/Right for Subtle, Classic or Wild, A to choose |
| | X, Y, B | X takes the effect away; Y hears the part alone through its effects (again stops); B goes back |
| Quantise (Compose and Edit notes options) | Up/Down, Left/Right | new in Build 6.5: **From bar** and **To bar** (the range: in Compose the whole piece to start with, in Edit notes the loop's bars), **Grid** (1/8, 1/4 a beat, 1/2 bar, a bar), **Strength** (all the way, or halfway so some feel stays), **Lengths** (as they are, or to the grid), **Drums** (quantised too, or left as they are, for shuffles and flams) |
| | A | quantise every note of every part that starts inside the range. Where two notes of a melody part land on one step, the one that was nearer stays (chords and drums can stack). L2 afterwards undoes it. B goes back to the options |
| Media | Up/Down | pick a file (music, then videos, by folder) |
| | A | play it; on the one playing, pause or carry on. A track that ends goes on to the next music file |
| | Y | stop |
| | Left/Right | back or forward 10 seconds |
| | L2/R2 | quieter or louder (0 to 150%; hold to keep going) |
| | X | **under the band** on (it plays on under the pads and the song wherever you go) or off (it waits when you leave this screen) |
| | R1 | look on the card again (after copying files over USB) |
| Video (full screen) | A or Start | pause or carry on |
| | Left/Right | back or forward 10 seconds |
| | L2/R2 | quieter or louder |
| | B or Y | stop, back to the list. The bar along the bottom shows for a moment after each button, and while paused |
| Band | Start | start or stop the band. It plays with the pads; playing the song or a catch alone stops it, as on the phone |
| | Left/Right | pick a part's column (Lead, Rising, Guitar, Arp, Acoustic, Pad, Bass, Drums) |
| | Up/Down | its level, in steps of 5% (the cream line). The column lights as high as the part is sounding, up to that line; "resting" means the band has left it out of this part of the arrangement (Acoustic plays only in acoustic moments) |
| | A | turn the part off or on |
| | X | the part's sound (the Part sound screen, below). Playing a part alone has moved there (Y) |
| | R1 | move between the parts and the energy and the strip under them; R1 again goes back |
| | Left/Right, Up/Down (after R1) | pick Energy, Groove, Feel, Fills, Acoustic or Brain, and change it: the energy slider in 5% steps (Calm, Build, Battle, Full assault are the phone's names); Straight, Laid back, Pushing, Swung, Shuffle; the phone's feel and fills sliders; how often the band has acoustic moments (never, rare, some, often, in 5% steps); the band brain on or off (A too) |
| | X (after R1) | the band's effects (the Band effects screen, below) |
| | Y | the next energy: 20%, 45%, 72%, 95% |
| | R2 | catch the last 4 bars (L2 changes this: 1, 2, 4, 8 or 16). The catch goes in **Catches**, picked there, and not on a pad (Build 6.4): listen to it, choose its layers, then put it on a pad from Catches |
| | B | **Band style** (below) |
| Band style | Up/Down | pick a row. Everything is heard at once and saved with the song |
| | Left/Right on "Blend with" | the style to mix in: Rock, Metal, Funk, Bossa nova, Country, Blues, Ambient, Electro |
| | Left/Right on "Blend" (L2/R2, hold to keep going) | how much of it, in 5% steps: 0% is just your band as you set it, 100% all the style. In between, the feel, swing and fills move part of the way, the groove's timing too, and the guitar's and bass's patterns are the style's in that share of 2-bar stretches, so the band drifts between the two. Your own settings stay underneath |
| | Left/Right on "Follow" | **Your chords** (the start): chords played on the Chords screen while the band plays lead it. The band takes a chord from its next beat; each bar keeps the last chord played in it; once you stop, the band loops what you played (up to 8 bars) until you play again. **Chords and pads**: the same, and when you haven't played any, the band follows the pads' chord, worked out from their notes each bar. **Off**: the band's own chord loops |
| | A on "Follow" | let go of your chords: the band's own again (the row shows the chords it's looping, "D C Em") |
| | Left/Right on "Surprise" (L2/R2) | how far the players stray from their tunes: 0% the same every time, 35% as before, more for bigger changes, ornaments, leaps, rests, and now and then another chord for a bar |
| | Left/Right on "Memory" (L2/R2) | how often a tune that led before comes back, changed: in the middle of the lead's phrase, and as the next tune to rise. 0% never |
| | Start | start or stop the band |
| | B | back to Band |
| Part sound | D-pad | pick the instrument, a knob, Part, the level fader or a button, in the direction pressed |
| | L2 / R2 on the instrument | the next or last sound: the part's synth sounds, then the phone's sampled ones for it ("Real instruments", or "Real drum kits" for the drums) |
| | A on the instrument | the whole list, with all 128 sampled instruments after those (not for drums). A chooses one, B goes back. For Lead and Rising it's the voices that take turns (shared by both, as on the phone): A turns each on or off, and one has to stay on |
| | (Guitar) | two tiles: how it plays (chugs, gallop, power chords, bossa, boom-chick, off) and what it's played on (the synth guitar or a sampled guitar) |
| | L2 / R2 on a knob | Bass, Middle, Treble (±12 dB in half steps), Tone, Res (filter resonance), Drive (distortion), Reverb and Echo (extra, for this part), Pan. Hold to keep turning. The knob's name shows its value |
| | L2 / R2 on the level | the part's level, as Up/Down on Band (hold to keep turning) |
| | A on Part | turn it off or on |
| | Y, or A on "Alone" | hear it alone; again for everything |
| | A on "Reset shaping" | the nine knobs back to the start (the instrument and level stay) |
| | A on "Band effects" | the Band effects screen; B comes back here |
| | Start | start or stop the band, to hear what you change |
| Band effects | D-pad, L2 / R2 | pick and turn Reverb, Echo, Repeats (echo repeats), Drive (the rhythm guitar's), Pumping (the bass and pad ducking under the kick), Width and Warmth (darker tops), in 5% steps (hold L2 or R2 to keep turning); the top says what each does |
| | A on "Gated reverb" | the 80s gated reverb on the snare, on or off |
| | A on "Defaults" | the starting effects (reverb 35%, echo 25%, repeats 35%, drive 60%, pumping 60%, width 60%, warmth 50%, gated reverb on) |
| | A on "Put back" | the effects as they were when the song loaded |
| | A or R2 on "Auto mix" (L2 goes back) | its style: Balanced, Lead (out front), Heavy, Club, Wide, Warm, Game (under the game), Faders (just my faders), then Off. It's saved with the song |
| Drums | Up/Down, Left/Right | the rows: **Tempo** (L2/R2 by 5), **Style**, **Kit**, **Volume** (new in Build 6.4: the drum machine's own level, 0% to 150% in 5% steps, L2/R2 held to keep going; it's apart from the band's drums, also sets the drums recorded into sections from the drum machine, and is saved with the song), **Intro**, **Auto fill** |
| Settings | Up/Down, Left/Right, A | **Tempo** (Left/Right by 1, L2/R2 by 5, held to keep going; also on Drums), Pads volume, text, slides, save changes, sound credits, button test, quit |
| Chords | Y, X, A, B | chords I, ii, iii, IV of the key and scale (the tiles show which, in this key). A press plays it at once; holding keeps it sounding, letting go lets it fade (or as the play mode says) |
| | R1 held + Y, X, A, B | chords V, vi, vii° and I an octave up (the tiles change while R1 is held) |
| | D-pad held (the joystick) | the chord changed while it's held, the diagonals too: Up swap major/minor, Up-right dominant 7th, Right 7th (maj7 on a major chord, m7 on a minor one), Down-right 9th, Down sus4, Down-left 6th (sus2 on a minor chord), Left diminished, Up-left augmented. Let go: the plain chord. Hold it before the button, or move it while a chord sounds and the chord plays again changed. The joystick's eight tiles light while held |
| | L2 tapped | swap between **Chords** and **Notes**. In Notes, Y, X, A, B (and R1 + them) play the scale's notes one at a time from the key's root (1st to 8th; the pentatonic scales have five notes, the blues six), each held on while its button is held, so notes overlap. The D-pad held then gives Right a sharp, Left a flat, Up an octave up, Down an octave down (and the diagonals both). The band leaves its chord alone for single notes |
| | L2 held + Up/Down | the sound: Pad, Guitar, Acoustic, Lead, Bass, Arp (the band's own voices) |
| | L2 held + Left/Right | that sound's instrument: its synth ones, then all 128 sampled ones (held to keep going). The name shows on the screen |
| | R2 held + Up/Down | an octave up or down (-2 to +2) |
| | R2 held + Left/Right | the inversion: root position, 1st, 2nd (when Voice leading is off; when it's on, it picks the inversion closest to the last chord). R2 with the D-pad never changes the chord |
| | R2 tapped on its own | the Chord settings (below); also Select → Chord settings |
| | Start | record a take, or stop. Every note is kept as played (in time with the clock if the pads, band or drums are going), chords or notes. Stopping opens the take: **Play it round**, **Keep it** (a catch named "Chords N", on the first empty pad), **Its chords into Compose** (a bar each, as before; Compose's L2 undoes it), **Record another take**, **Throw it away**. Leaving the screen while recording keeps the take. While a section is being recorded (L2 on Pads), a take goes into that section where you played it |
| Chord settings | Up/Down, Left/Right | **Key** (12), **Scale** (major, minor, harmonic minor, dorian, mixolydian, lydian, major and minor pentatonic, blues, phrygian; the pentatonic scales and the blues use their parent scale's chords), **Octave**, **Buttons play** (Chords or Notes, as L2 tapped), **Sound** (Pad, Guitar, Acoustic, Lead, Bass, Arp: the band's own voices), **Instrument** (that sound's synth ones, then the sampled ones), **Play mode** (Play, Strum slow, medium or fast, Arp up, down, up-down or random, Repeat, Drone), **Arp and repeat speed** (1/8 or 1/16, in time with the song's BPM), **Voice leading** (on or off) |
| | A on "Back to the song's key" | key and scale as the song's (they start as the song's) |
| | Y | hear chord I (or the 1st note) |
| | B or R2 | back to Chords |

The Pads volume, text and slide settings are kept in `md-handheld.cfg` in Home.

## Recording a section

As on the phone: press **L2** on Pads, pick a section and press **A**.

- The list has the sections you have (with their bars) and a **new section** (the next letter). The one chosen
  last is picked to start with. **Length** (Left/Right) is how much it takes: 1, 2 or 4 loops, or "until I stop".
  It starts from your phone's setting; changing it here is just for the handheld.
- Recording starts at the next bar line, and the take begins at the first bar a pad plays, so you can press
  Record and then start pads in your own time. The top bar shows **REC** in red with the section and the bars
  kept so far.
- Each bar keeps which pads are playing, where they are in their loops, and each pad's sound settings, as the
  phone does. Pads you start, stop, move or change while recording are recorded that way.
- It stops after the length you chose (counted in the longest loop playing when the take began, as the phone
  does), or when you press **L2** again. Playing the song or a section stops it too. Empty bars at the end are
  left off.
- The bars go on the end of the section. A new section joins the end of the song line. Each section keeps its
  own copy of the catches it uses, so it still plays after the pads change.
- It's in the song straight away (Song screen), and it's saved with the other changes, so the phone gets it.

## Saving, and sharing a song

- **Settings → Save changes** (or Select → Save changes) writes `music-director-backup-handheld.json` in Home.
  Quitting saves first if anything changed.
- That file is now the newest, so the handheld loads it next time. A newer backup copied into Home wins.
- **To share a song**, copy `music-director-backup-handheld.json` off the card. It's an ordinary Music Director
  backup: the phone app loads it with "Load a backup file…". Everything the handheld doesn't change is written back
  exactly as it was loaded, down to the last digit of every number.
- The backup's "saved" time is moved on by how long the app ran, so the handheld's clock doesn't matter.
- The Pads volume and Sound out are the handheld's own settings (`md-handheld.cfg`), not part of the song.

## What it writes to Home

| File | What |
|---|---|
| `music-director-backup-handheld.json` | your backup with the handheld's changes |
| `md-handheld.cfg` | the handheld's own settings |
| `md-app.log` | if the app ever crashes, its last line says so and what it was doing (`crashed (signal 11) while: ...`). A normal quit ends with `quit: closed`. What happened: the backup loaded, recordings, saves, and every 30 s the frame rate, what drawing costs, the sound's load and any gaps |

## Build 3: pads, catches and the song line

Terry asked for the next build after Build 2.4 quit cleanly. Build 3 brings the phone features Build 1 left out:

- **Putting catches on pads and emptying pads.** "Add to pads" puts the catch on the first empty pad, as the
  phone's `assignPad` does (`clipId`, no lane, no settings, a turnaround at the end unless `st.turnNew` is
  false), and marks the catch kept. "Empty this pad" clears the catch and its settings and keeps the turnaround
  setting, as the phone does. Both are saved as the phone's `savePads` writes a pad.
- **Keeping or leaving out a catch's layers** (`c.keep`), heard from the next notes on pads and "play alone".
  Sections recorded earlier keep their own copies, so they don't change, as on the phone.
- **The song line**: add a section as a block after the picked one, or take a block out. A song playing carries
  on as it started; the new line plays from the next start, as on the phone.
- **Undo last take**: the section goes back to its bars before the take (`sec.bars.length = t`). Needs a second
  press of Y, as the phone asks "Sure?" before clearing things. The section's copies of catches stay, as on the
  phone.

Everything on the phone's Song tab is now on the handheld too.

## What's new: Build 6.6, effects and better instruments from Lite

Two things come over from Music Director Lite; the full app's own screens stay as they are. Built in three steps.

**Step 1: the effects switched on.** Up to four effects on each part of a catch (30 to choose from: filters,
drives, chorus, echoes, reverbs, stutter and more), saved with the catch as `hhFx`. A song made in Lite now plays
here with its effects. At most 6 effects work at once across every pad (the handheld's live limit); past that, the
extra ones play dry so the sound never breaks. A mastered copy (Master on Song) is the live mix, so it has the same
limit, and its message says when some effects played dry. The phone plays the parts without effects.
- Try it: copy a song saved by Lite into Home as the backup, open it, play its pads and the song: the parts have
  their effects. (The page to set them comes in step 2.)

**Step 2: the Effects page.** Opens from Edit pad ("Effects", beside "Notes"), and from Compose's options (R1,
"Effects", under "Sound") in Compose and in Edit notes. Each slot shows a small moving picture of what its effect does;
the panel on the right shows the sound's load, what this part's effects cost and how many effects are in use against
the live limit. On a pad, the first change gives that pad its own copy of its catch, so other pads using the catch
keep theirs. In Compose the effects are heard as you write and saved with the piece; in Edit notes they're written
with the notes ("Write over pad N"), and leaving without saving leaves them as they were.
- Try it: Pads, pick a pad, X (Edit pad), the D-pad down to "Effects", A. A on slot 1, pick Chorus, A. L2/R2 turn its
  amount; Left/Right for its other settings; Y to hear the part alone. B back.
- In Compose: write a few notes, R1, down to "Effects", A, and add one the same way. Y plays the part alone through it.
  "Save to a free pad" keeps them with the piece.

**Step 3: the better instruments.** The sound pack is now `md-full.pack` (15.4 MB, in the OPK): every one of the 141
GeneralUser GS sounds the app had, with five new recordings in place of the old ones, the same as Lite's: **grand
piano** (Salamander Grand Piano), **finger bass** (Karoryfer Black And Blue Basses), and **strings**, **brass** and
**marimba** (VSCO 2 CE). Every sound is levelled to the same loudness (-20 LUFS), so changing a part's sound no longer
jumps the volume: each was played through the same test phrase and measured, and its level set from that.
- The sounds keep their numbers, so songs, catches and the phone are unchanged: a part on "Grand Piano" simply plays
  the new piano.
- Fixed on the way: applause and two drum kits' sound effects carried a wrong setting that made their high notes
  play as loud noise. They're right in the new pack.
- **Sound credits** is a new row on Settings (A opens it): the Salamander piano's licence (CC BY 3.0) asks for its
  credit where people can see it. All the credits are in `CREDITS.md`.
- Memory: a song gets ready only the sounds it uses. The new grand piano is the big one, about 40 MB once ready
  (Lite's piano, the same recordings); Terry's song with it takes 42 MB of sounds, against 4 MB before. Getting
  them ready took 19 s under the MIPS emulator (6 s before); the synth stand-ins play meanwhile. The RG280V's own
  time is in `md-app.log` ("sampled sounds: 4 ready, ...").
- Try it: open a song with a piano part (or put "Grand Piano" on a part on Band) and play it; the first few seconds
  play the synth stand-in while the piano gets ready. Then try the strings ("Fast Strings"), brass ("Brass Section"),
  finger bass and marimba. Settings, down to "Sound credits", A, to see the credits; A or B to close.
- To build it: `make opk` in `handheld/app` makes the pack from `../build/md-gm.pack`, `../lite/sounds/md-lite.pack`
  and `sounds/levels.json` (`../tools/make_lite_pack.py full`). `make levels` measures every sound again.
  `MD_SOUND_CHECK=1` plays each of the 141 sounds once at start and stops with an error if one is silent.

## Build 6.5: master without the drums, and quantise

- **Drums under the song** on or off, on Master (L2 on Song). The song plays a drum part over its sections in the
  Drums style, with an intro bar before it and an ending: off takes that out, for playing the song and for the
  mastered copy ("... no drums" in its name). Drums recorded into a section from the drum machine belong to the
  section and still play. Saved with the song as `drums.on`.
- **Quantise** in Compose and in Edit notes (R1, Quantise): pick a range of bars, a grid (1/8 to a bar), all the
  way or halfway, lengths kept or to the grid, drums in or out, then A. Every part inside the range is pulled into
  time; L2 undoes it.

## Build 6.4: Chords like a pocket chord synth, and the batch

Terry's batch after Build 6.3:

- **Chords has new controls**, as the HiChord has: the face buttons play I to IV (R1 held: V to I an octave up), and
  the D-pad is the joystick, changing the chord while it's held (7th, sus4, diminished ...). The ring R1 opened is
  gone. **Notes mode** (L2 tapped): the same buttons play the scale's notes one at a time, held notes ringing on, with
  the D-pad for sharps, flats and octaves. **L2 held + the D-pad changes the sound** without opening the settings:
  the band's voices and all 128 sampled instruments, named on the screen. Inversions moved to R2 + Left/Right.
- **Band catches go to Catches** (R2 on Band), picked there, and no longer straight onto a pad, so you can listen to
  them and pick their layers first.
- **The drum machine has its own Volume** (a row on Drums, 0% to 150%), apart from the band's drums. It also sets
  the drum machine's bars recorded into sections, and is saved with the song (`drums.vol`, which the phone keeps).
- **Delete a song** on the Songs list (R2 on Song): X, then A. The file moves to a **Deleted** folder in Home rather
  than being removed. Not the song that's open; a backup from the phone asks twice.

## Build 6.3: Band style

Ideas taken from Google's Magenta RealTime (which makes music as sound on a big computer, too much for the RG280V),
made the band's own way, as notes, so catches and Edit notes still work. **B on Band** opens Band style:

- **Blend with a style**: mix one of eight styles into the band's own settings, by any amount, so it drifts between
  them instead of jumping. Your settings stay underneath.
- **Follow your chords**: play chords on the Chords screen while the band plays and it follows them from the next
  beat, then loops your progression (a chord a bar, up to 8 bars) once you stop. "Chords and pads" also follows the
  pads' chord when you aren't playing. The Band screen says "Your chords" or "Pads' chords" under the chord.
- **Surprise**: how far the players stray from their tunes (35% is how it played before).
- **Memory**: how often a tune that led before comes back, changed, so the band develops its themes.

Saved with the song as `st.bandStyle` (the phone app keeps it and doesn't use it). Songs saved before start at:
no style blended in, following your chords, surprise 35%, memory 50%.

## Build 6.2: delete any note, hold to turn, a mastered copy

Terry's three batch items:

- **Delete a note that isn't the last one** (Compose and Edit notes). L2 only took back the last note put in. Now
  hold R2 and press B, Y, X or A: the note of that button at the amber line goes (it can start there or be sounding
  over it). With one note at the line any button deletes it; with several and none of them that button's, it says
  so. Drums delete that drum on this step. L2 brings a deleted note back. R2's tap for the note length now acts when
  R2 is let go, so holding it doesn't change the length.
- **Hold L2 or R2 to turn a knob** on Edit pad, Part sound and Band effects, and the tempo on Settings and Drums.
  It waits 0.35 s (a tap is still one step), then steps about 11 times a second, then 25 a second after 1.2 s.
- **Save a mastered copy** on Master (it was "Record to a file", lower down). It's now the second row, after "Play
  the song", and names the file after the song, the style and the time. The song still plays through once in real
  time while it saves: writing it faster than it plays is for later.

## Build 6.1: deleting a catch leaves its pads alone

Terry: once a part has been lifted out of a catch and put on pads, the catch should be able to go, to tidy the
Catches list, without the pads losing it. Before, Delete emptied every pad playing the catch (as the phone does).
Now a catch on pads goes off the list but stays in the song file for those pads (marked `"shelf": false`). It goes
for good at the next save once no pad plays it (Delete pad, or another catch put there). A catch on no pad goes at
once, as before. The phone app hides these catches from its shelf too, and its pads play them as usual.

## Build 6.0: the second batch, and the whole way through

Terry's way of working: listen to the band, catch what it plays, pick out the parts he likes (the lead, say), edit
them or put them straight on pads, play the pads into an arrangement with the drums going, play Chords over the top,
record it all live into the song, then finish and master the song as a whole. Build 6.0 is the batch (1 to 4 in
`BATCH.md`) and what going through that way of working found missing.

From the batch:
- **Chords records takes** (Start): every note as you played it, in time with the clock. Play it round, keep it as a
  catch (and on a free pad), give its chords to Compose, record another, or throw it away.
- **Tempo** on Drums and Settings: the song's tempo, heard by everything at once and saved with the song.
- **Compose: hold a button for a longer note.** The note grows while it's held; a tap still gives the set length.
- **Songs** (R2 on Song): open another song or start a new one. A new song keeps the pads and catches and starts an
  empty song line, so recording offers a fresh section A.

From going through the way of working:
- **The band plays with more life.** Each melody's notes now have their own weight (some leaned on, some lighter),
  and now and then the lead adds a grace note, a turn, a triplet, or a passing note into the next note. The bass
  sometimes steps into the next chord, the hi-hats sometimes play a triplet into a new bar, and the snare sometimes
  flams. How much is the band's **Feel** (at Terry's 76%, about one lead ornament every two bars; at 0%, none). A
  catch keeps them on the nearest sixteenth, since catches (on the phone too) are in sixteenths. A grace note is too
  quick to keep.
- **One part of a catch on a pad**: R2 on a layer in Catch details ("Just the lead on pad 9").
- **Chords played into a section recording**: with a section recording (L2 on Pads) and the pads and drums going,
  go to Chords and play. Each take goes into the section at the bar you played it, beside the pads and drums. With
  every pad full (as in Terry's song), it goes in straight from its catch, with no pad needed.
- **Master** (L2 on Song), for the song as a whole, after the BR-80's mastering: three-band EQ, glue, loudness into
  the limiter, and width, with ready-made styles. Saved with the song.
- **Record the song to a file**: the whole song, mastered, to a WAV in Music on the card (16-bit stereo), with a soft
  ceiling so it never clips. The Media screen plays it back.

## Build 5.9: Chords

Terry's idea, after the HiChord pocket synth: play whole chords of a key without needing music theory, and change them
with a ring of choices, then keep what you jammed as a song's chords.

- **Eight chords on eight buttons**, from the key and scale chosen on Chord settings (the song's to start with). The
  tiles show each button's chord in this key and its numeral (capitals for major, small letters for minor, ° for
  diminished). The chord playing is lit, and its name is shown large with its numeral and inversion.
- **Sound comes first.** A chord starts in the sound's next buffer after the press: it uses the band's own voices
  (the pad, the guitar strummed, the acoustic, the lead, the bass's root, the arp), each chord's notes marked so that
  letting go of its button fades just those (`md_note_tag`, `md_release_tag`, new in md-core). A quick tap still
  sounds for a tenth of a second. Playing a new chord lets the last one go.
- **Play modes**: Play (all at once; a guitar always strums, quickly), Strum slow, medium or fast, Arp up, down,
  up-down or random, Repeat (the whole chord again and again), all at 1/8 or 1/16 of the song's tempo, and Drone (the
  chord keeps sounding after you let go, until the next chord, or its own button again).
- **Voice leading** (on to start with) picks the inversion nearest the last chord, so the chords move smoothly; turn
  it off to choose the inversion with L2.
- **Recording** (Start): each chord you press is a bar of Compose's own chords (`CP.chords` "your own"), so the
  progression is there for writing a bass or a lead over it in Compose. Compose's chords are major or minor, so a
  7th or sus chord goes in as its major or minor triad (Am7 as Am, Csus4 as C). The whole take is one undo in Compose.
- Leaving the screen stops the chords. Chords plays through the band's part levels (Band's columns), so a part
  turned right down on Band is quiet here too.

## Build 5.8.1: the power button, second try

**Result (Terry, 11 December):** Sleep in the Select menu works and is the way to sleep. A tap of the power button on
its own still does nothing on Terry's RG280V, and Power + X doesn't either; Terry is happy with the menu. The app's
power-button code is left in (it does no harm and logs what it sees) in case it's looked at again.

Terry: "power button isn't doing anything, neither is power+x". The log showed the app saw Power go down but never
come up. OpenDingux's power daemon (pwswd) grabs the buttons while Power is held, so Power + Up is only the volume,
and the app missed the let-go. Now, once Power is down, the app asks the buttons themselves whether it's still held
and whether another button joined it. That works even while pwswd has them. The **Select** menu has **Sleep** too.
It sleeps the same way, so we can tell a button problem from a sleep problem. Power + X not sleeping either suggests the system's sleep itself may be
refusing, so the log now says what the system offers at start, whether pwswd is running, and, if a sleep is refused
or ends at once, what the kernel says went wrong.

## Build 5.8: the first batch

Eight things Terry found while using it, done together.

- **The guitar no longer drowns everything.** Terry's song has the phone's **Auto mix** on, and the handheld didn't
  have it. The guitar's drive comes after its slider, so turning the slider down barely makes it quieter (alone at 5%
  it was still louder than the bass at 65%). Auto mix listens to each band part ten times a second and rides its
  level so that none overpowers the rest, as the phone does: each part goes toward the others' average, plus its
  style's offset, plus your slider. It moves about 2 dB a second, quicker when a part is far off. It can cut a part by
  up to 18 dB or lift it by 12. While the lead plays, the busy parts step back a little. With Terry's
  song the guitar was the loudest part by 3 to 5 dB; with Auto mix it sits under the drums, bass and lead, as its 10%
  slider asks. It's on the Band effects screen (A changes the style, down to Off), and saved with the song.
- **Acoustic moments.** "Resting" on Acoustic was right: Terry's song has acoustic moments set to never (on the
  phone). The strip under Band's columns now has **Acoustic** (never, rare, some, often), Up/Down in 5% steps, saved
  with the song. At 60% the band played 136 acoustic notes in two minutes of Terry's song.
- **Delete a catch.** Catch details (A on a catch) has **Delete this catch**: A twice. "Sure?" says which pads are
  emptied. The song's sections keep their own copies, so the song plays on. A pad fitted from it keeps its fitted
  catch, without "Put original back".
- **Delete pad.** "Empty pad" is now **Delete pad** ("Delete" on its button). It still leaves the catch on the shelf.
- **X edit.** Pads says **X edit**, and the Pad sound screen is now **Edit pad**.
- **Reset sound asks first**: A twice.
- **Back from Edit notes.** A quick tap of L1 in Compose (after "Notes" on Edit pad) comes back to Edit pad, on the
  same pad, with the notes still open to carry on. The hints say "L1 back", and the option "Back to Pads" is now
  "Back to Edit pad".
- **The power button sleeps.** A tap of the power button on its own saves, then puts the handheld to sleep: screen
  off, sound stopped, very little power. Another press wakes it in a second or two, where it was, and the music carries
  on from the same place. OpenDingux's own shortcuts still work: Power with another button (Power + X is its own sleep,
  Power + Up/Down the volume), and holding it for 3 seconds switches off. The log says "power button: seen" the first
  time; if a tap does nothing, Power + X sleeps as before.

## Build 5.7.1: Rising gets its own column on Band

Terry: "the sliders are all at zero but there is still a part playing. All should be silent. I suspect I'm hearing
the emerging melody as it isn't included on this screen". Right: the rising melody's level was in the strip under the
columns ("Rising 60%"), so with every column at zero it went on playing. Rising is now a column of its own, next to
Lead, with its level, on/off (A) and sound (X) like the others, and the strip is Groove, Feel, Fills and Brain. With
all eight columns at zero the band is silent.

## Build 5.7: Compose grows

Terry, after Build 5.6: "we will want to expand the composition later", then, of longer pieces, more parts, copying
bars, picking your own chords and starting from something the band played: "ok, all that and the ability to copy and
paste".

- **Six parts**: Bass, Lead and Drums as before, and now **Pad**, **Arp** and **Guitar** (R1, **Part**, or the menu).
  Each has its own sounds (R1, **Sound**): the pad's six synth pads, the arp's twelve instruments, the synth guitar's
  power chords, and with the sample pack each part's sampled list and then all 128. The pad and guitar start with the
  song's own pad sound and guitar tone. The other parts show faintly behind the one you're writing.
- **The pad stacks notes**: on Pad, a button adds its note at the line without moving on, so B Y X makes a chord; the
  same note again comes out. Guitar notes are power chords on that root; arp notes play one at a time.
- **Drums have six rows** as in Edit notes: ▲ gives low, mid and high tom and crash on B Y X A, ▼ goes back.
- **Longer pieces**: Length goes to 8 and 16 bars (4096 notes). **Go to bar** moves the line a bar at a time.
- **Your own chords**: R1, **This bar's chord** sets the chord of the bar the line is in, ◀▶ through the key's chords
  first and then the other major and minor ones. The first change copies the chords you had to every bar, so only
  this bar changes. **Chords** then shows "yours" and can go back to a ready-made set or a pad's, and back to yours.
- **Copy and paste**: R1, **Copy from this bar**: ◀▶ picks 1, 2, 4 or 8 bars of this part or of every part, A copies
  from the bar the line is in. Move the line, R1, **Paste at this bar**, A: it goes over what was there (L2 undoes).
  Pasting past the end makes the piece longer, up to 16 bars. One part's bars go into whichever part you're on (drums
  only into drums), moved by whole octaves to sit where that part plays; every part's go back to their own parts.
- **Edit notes copies and pastes too**, and shares what was copied with Compose: bars of a pad's catch go into a
  composition and the other way. There, Copy can also take **the loop**, which pastes at the same step in the bar.
  Pasted notes take the layer's sound from its first note. Edit notes has **Go to bar** as well.
- **Start from a catch**: R1, pick a catch with ◀▶, A. Its notes come in to build on, in the song's key, with its
  chords as your own and the sounds its layers play; its length is rounded up to 1, 2, 4, 8 or 16 bars. Rising and
  acoustic go to the Lead. L2 undoes it.
- **Undo** (L2) now also puts back the length and the chords where a change made them (paste, start from a catch).

## Build 5.6: a pad's notes edited in Compose

Terry asked, after Build 5.3: "I go into the pad sound, and maybe an option to open up into compose ... its notes are
in the compose screen, and in here I want the ability to set the loop ... the loop starts here ... the loop stops there,
and then I want to be able to edit the notes in between, and then from there that option to overwrite the existing pad."

- **Edit notes** is a new button on Pad sound (X on a pad; the short name is **Notes** when the row is full). It opens
  Compose with that pad's catch: the top bar says **EDIT NOTES** and which pad and catch.
- **The layer**: a pad that plays one layer edits that layer. A pad that plays the catch's kept layers can edit any
  of them, or a layer the catch doesn't have yet (R1, **Layer**); a new layer is kept, so the pad plays it.
- **Notes as the pad plays them**: pitched notes are shown in the song's key, as the pad moves them, and the buttons
  give the notes of each bar's own chord (or of the scale; R1, **Notes**). ▲▼ moves an octave, R2 sets the length.
  A button puts its note in **at the cursor**; the same button again takes it out. The cursor stays put, so several
  buttons make a chord. ◀▶ moves the cursor a step.
- **Drums**: six rows (kick, snare, hat, open hat, toms, crash). B Y X A are kick, snare, hat and open hat; ▲ gives
  low, mid and high tom and crash, ▼ goes back.
- **The loop**: teal markers show where it starts and ends; steps outside it are darker, and so are notes there
  (they stay in the catch but the pad doesn't play them). R1, **Loop starts** or **Loop ends**: A puts the marker at
  the cursor, ◀▶ moves it a beat. The loop is at least a beat long.
- **Start** hears the loop as the pad plays it (its one layer or its kept layers, its sound settings and strip); every
  change is heard straight away. If the pad was playing it stops, so it isn't heard twice.
- **L2** undoes (24 steps, loop changes too). R1, **Clear this step** takes out this layer's notes that start here. R1, **Quantise** pulls notes into time (from the loop's bars to start with; see Quantise above). R1, **Effects** (Build 6.6) sets each layer's effects, written with the notes.
- **Write over pad N** (A twice) puts the edited version on the pad as a new catch, "<name> (edited)", with the pad's
  sound settings. The original stays in Catches, and **Put original back** on Pad sound returns to it (edit an edited
  catch again and it still goes back to the first). You stay in the editor, on the new catch, and can write again.
- **Back to Pads** (or **Leave without saving** if something changed, A twice) returns to Pads with that pad picked.
- Notes that were already in the catch keep everything about them (velocity, sound, articulation); only what you
  changed is rewritten. New notes take the layer's sound from its first note, as the phone's editor does.

## Build 5.5: the drum machine, sound made for the RG280V, and a handheld of its own

Terry asked: "can we get the drum machine working", "why are we referring to phone settings so often? this is a
stand alone build", and "the sound for the unit needs to be the best this unit can produce, not trying to stay true
to the phone build", for headphones and for the built-in speaker, which may be miked up and recorded.

- **Drums plays.** Start begins (with a lead-in bar if Intro is on); A and Y switch between verse A and verse B at the
  next bar (with a fill between them if Auto fill is on); X plays a fill; B plays the ending and stops. Start again
  stops at the end of the bar (twice: at once). It keeps time with the pads, the band and the song, and while it plays
  the band's own drums rest. The NOW panel shows the part, what's next and the 16 steps. Style (13, each with its
  usual tempo) and Kit (the style's, five synth kits, or a sampled kit) are the song's and saved with it.
  Recording a section (L2 on Pads) records the drum machine's bars as well, fills and all.
- **Sound made for the RG280V**, on whatever plays:
  - **A new reverb**: eight loops feeding one another through a mixing matrix, after four diffusers, with the top end
    dying away first and two loops drifting slowly. The old one was four plain loops, which rang on certain notes
    (metallic) and came back as separate repeats. The new tail is smooth and dense from the first moment, wide in
    headphones and whole on one speaker, at about the same level, so the Reverb setting means the same. Measured:
    its ringing peaks are 14 dB above the tail around them, down from 22 dB.
  - **Smoother sampled instruments**: recordings are read along a curve through four samples instead of a straight
    line between two. The grit this reading adds (tones that weren't in the recording) is about 17 dB quieter:
    measured on a tone played a fifth higher than it was recorded, from 43 dB below the tone to 60 dB below.
  - **No more hard clipping.** The old sound went over full scale and was cut off flat: 426 samples in 40 seconds of
    Terry's song at its settings, each one a click (part of the "scratchy" sound). Now the very tops are rounded off
    smoothly and never reach full scale, and the last step to 16 bits adds dither, so quiet tails fade out smoothly.
  - **Sound out** (Settings): **Auto** (the default) follows the headphone socket; or choose **Headphones** or
    **Speaker**. The speaker gets one channel (both sides added, so nothing panned is lost), the deep bass it can't
    play taken out (below 170 Hz, steeply: it only used up loudness and made the speaker buzz), then levelled, so it
    is about 5 dB louder in the middle of the range with nothing clipping. If Auto can't find the socket it assumes
    headphones; choose Speaker by hand then.
  - Cost: the new reverb is cheaper than the old one; the output stage adds about 1% (headphones) or 6% (speaker) to
    the sound's work.
- **A handheld of its own.** With no backup in Home it starts a new song. The screens no longer talk about the
  phone: effects have "Defaults", things are "saved with the song", and the Catches screen says how to catch on the
  handheld. Sharing a song is still a backup file, which the phone app can load.
- **Screens without sound** say "No sound" (and why to look in `md-app.log`) instead of "No song".

## Build 5.4: each band part's sound, and the band's effects

Terry asked for the band's instruments and effects on the handheld ("I can't go into the lead part and change its
sound", "take off that horrible reverb"), and said Acoustic, Pad and Bass didn't light on Band though they were on.

- **Part sound** (X on a Band column) is the phone's sound panel for that part: its instrument (the synth sounds,
  then the sampled ones), nine knobs for its shaping (the phone's layer strip: bass, middle and treble EQ, tone,
  resonance, drive, extra reverb, extra echo, pan), its level, on/off and alone. Lead and Rising share their list of
  voices that take turns, as on the phone. A sampled sound you choose gets ready in the background, as in Compose.
- **Band effects** (X on the energy or the strip, or the button on Part sound): the phone's effects on the whole band,
  with buttons for the phone's defaults and for putting back what was loaded.
- **Saved for the phone**: the instruments (`st.drumKit`, `bassInst`, `padInst`, `arpInst`, `acInst`, `rhythmInst`,
  `gtrTone`, `leads`), each changed part's shaping (`st.layFx`), and the effects (`st.fx`, `st.gate`). Only what you
  changed is written; everything else stays as it was, in its place.
- **Band's columns**: the Bass and Pad parts go through the pumping (the sidechain), and their meters were missed
  there, so they never lit. Fixed. The columns now also light relative to each part's setting, so a part at 10%
  still shows when it plays, and a part the band has left out of this part of the arrangement says "resting".
  Acoustic plays only in acoustic moments, so it rests most of the time; that's the phone's band too.

## Build 5.3: the new look

Terry had the screens drawn up to match the RG280V's case, and asked for them, then for the whole app in the same style.

- **Every screen** has a gold top bar with the screen's name in a maroon tab, the tempo and key (or the pad on Pad
  sound) and the sound load as 10 segments, and a maroon bottom bar with the buttons in small black badges. Panels
  have thin edges and small rounded corners; what's picked has a cream outline. The text is Barlow Semi Condensed
  (SIL Open Font License, in `handheld/fonts`), baked into bitmaps at build time like the other fonts. The pixel
  style and the text sizes in Settings still apply to the lists.
- **Pads**: 4 by 4 tiles, each with its part's colour, name, number and loop length, a level meter of the last
  half second and a line for how far through its loop it is, lit while it plays. Empty pads are dashed. Pads with
  several layers have a gold stripe.
- **Band**: an energy panel of 24 lights, the chord now and next and who has the lead, a column for each of the
  seven parts showing its level as you hear it with a cream line at its setting, and a strip with Groove, Feel,
  Fills, Rising (the rising melody, which had its own row before) and Brain. The buttons are in the table above:
  Left/Right picks a part and Up/Down sets it; R1 moves to the energy and the strip. The rolling notes are gone:
  the meters show the same thing; the band's messages still come up at the bottom.
- **Pad sound** (X on a pad) replaces the list of pad settings: a picture of the pad's loop as heard, with its bars
  and where it's playing, seven knobs, the turnaround, a volume fader, and buttons for Move, Fit, Empty, Reset sound
  and (for a fitted catch) Put original back. Everything the list did is there.
- **Catches, Song, Compose, Settings, Media, Drums**, the menu, the screen picker, the pop-ups, the grid, the Fit
  sheet and the video bar all have the same colours, panels, tabs and badges. Stars are gold.
- **The meters** come from the sound engine (`md_meters`): each part's and each pad's loudest level since the screen
  last looked, read 20 times a second. On the sound side they cost nothing measurable: playing the band and three
  pads for 37 s under the MIPS emulator took 25.35 s before and 25.25 s after (the same within its noise), and the
  sound is byte for byte the same. On a PC the sound load with pads, the band and Pad sound was the same before and
  after (0.8%, 1.4%, 1.7%). The screens with meters now redraw about 21 times a second while playing (8 to 15
  before), so the drawing thread does about twice the work there; it runs below the sound, which is never held up.
  `md-app.log` shows both every 30 seconds on the RG280V.

## Build 5.2: the sampled sounds in Compose

Terry asked for the sampled sounds in Compose.

- **Sound** in Compose's options (R1) now goes on from the part's synth sounds to the phone's sampled ones: first
  the phone's short list for that part ("Real instruments": 9 basses, 29 lead instruments, 9 drum kits), then,
  for bass and lead, all 128 instruments, as the phone's "All instruments". Left and Right step through them (hold
  to run), and **X jumps to the next list** (synth, sampled, all); the bottom line says so while Sound is picked.
  A sampled sound shows as "Sampled" with its name, e.g. "Finger Bass".
- A sampled sound you stop on gets ready in the background, and says "(loading)" until it is; its synth stand-in
  plays meanwhile. Sounds you only pass on the way aren't loaded (it waits 0.6 s). On a PC each takes well under a
  second; the RG280V's time is in `md-app.log` ("sampled sounds: getting Finger Bass ready", then "1 more ready").
  Every one of them at once would take 30 MB.
- Compose starts with the song's own bass and kit, sampled ones included.
- A composition saved to a pad names its sounds as the phone does ("gm:33", "gmd:8"), so the phone plays it with the
  same sampled instruments. Checked: the saved backup loads in the phone app, and only the new catch changed.

## Build 5.1: the phone's sampled instruments, and the band's settings saved

Terry asked for the phone's General MIDI sounds and for band settings to be saved.

- **Sampled instruments.** Every sampled sound your backup uses (a lead in the lead list, the pad, bass or arp
  sound, the drum kit, the acoustic part, the guitar's tone, and any catch or pad sound that uses one) plays from
  the same recordings the phone uses (GeneralUser GS). They come in one file, `md-gm.pack` (8 MB), in the OPK and
  in the Music Director system. The app finds it next to itself, in `/usr/share/music-director`, or where
  `MD_GM` says (`MD_GM=none` turns them off).
- **They get ready after the app starts**, in the background: until each one is ready, its synth stand-in plays,
  as on the phone while a sound downloads. The log says when: `sampled sounds: 9 ready, 9.9 MB, in 0.32 s` on a PC.
  Under the MIPS emulator that took 11 s for a backup with seven sampled sounds; the RG280V's own time will show in
  `md-app.log`. While they play they cost the chip about what the synth band does.
- **Names**: the Band screen shows a sampled lead by its name ("Violin", not "gm:40").
- **The band's settings are saved for the phone.** The energy, band brain, groove (with its swing), feel, fills and
  each part's level go into the save, where the phone keeps them (`st.inten`, `st.brain`, `st.feel`, `st.mix`),
  and the handheld starts with them next time. Every other phone setting stays as it was, in its place. Parts
  switched off (A) or played alone (X) aren't saved, as on the phone ("for this visit only"). Quitting saves
  them too.
- Checked against the phone in Chromium: each sampled instrument and kit, alone, matches the phone (20 cases in
  `tools/compare.py`); the band's sampled parts are within about 1.5 dB of the phone's on average, part by part
  (the band's choices drift apart after a bar or two, with the synth sounds too, so only averages compare). A
  save with changed band settings loads in the phone app, and the phone shows those settings.
- Found and fixed on the way, for every sound: each band part now ends in the phone mixer's 10 Hz low cut (a
  distorted part had an offset without it); a filter right at the top of the range no longer rings (a sampled
  hi-hat's filter goes up to 21.9 kHz); and a released sampled note ends once it's silent, so the 64 voices are
  enough (a full sampled band needed 85 and had notes cut short, with clicks; now 72 at most, and with 64 it sounds
  the same).
- Compose didn't offer the sampled sounds in Build 5.1; Build 5.2 does (below).

## Build 5: the band (Phase 3)

The Band screen plays the phone's band: md-core has a port of the phone's composer, its band brain and its catch
(`core/md_band.c`). It uses your song's key, scale, tempo, chords, lead list, instruments and mix, and the band's
own channel strips (each part's EQ, drive, tone, pan, reverb and echo), all from the backup.

- The top shows the last two bars as the band played them, a line per part, and under it the chord, the section
  the band is in (Calm, Build, Battle, Full assault, or an acoustic moment), which instrument has the lead and which is coming in.
- What you change on this screen is saved for the phone (from Build 5.1): see Build 5.1 below. Parts switched off
  or played alone aren't, as on the phone. Catches are saved like any other change.
- Catches made here are named by the time ("Catch 21:04:15") and go on the first empty pad, as on the phone. If
  every pad is full, the catch is only on the shelf; put it on a pad from Catches.
- Checked against the phone in Chromium on your backup: the notes match (the parts that don't depend on chance
  match exactly), and the sound is within about 1 dB, part by part. What's different:
  - (Until Build 5.1, the phone's sampled instruments played as synth stand-ins here.)
  - At low energy, when only the kick is left, the drums are about 3 dB quieter than on the phone.
  - The phone's game mode isn't here.
- The band costs about as much as your song does (the sound thread, at full energy with every part). It plays
  under the media player too.

## Build 4: the media player (Phase 4)

**Music.** MP3, FLAC, WAV and Ogg Vorbis files anywhere on the storage card (the second card; the app finds it by its
device, `/dev/mmcblk1`, wherever the firmware mounts it), plus `Music` and `Videos` folders in Home. A decoder runs on
its own thread and keeps about 4 seconds ready in a buffer; the sound thread only adds that buffer in as one more
channel, so music under the pads costs the pads almost nothing. Files stream from the card, never loaded whole.
Other sample rates (22, 44.1, 48 kHz) are changed to the sound's 32 kHz as they play. Starting, skipping and pausing
fade over 8 ms so they don't click.

**Video.** MPEG-1 `.mpg` files, made on the PC with `tools/to_handheld_video.bat` (Windows: drag videos onto it) or
`tools/to_handheld_video.sh`; both need ffmpeg. They make 320 x 240 pictures at 25 a second with MP2 sound at 32 kHz,
the lightest kind the chip can play. The video's sound goes through the same buffer, and each picture is shown when
the sound reaches its time. When a video stops, the log (`md-app.log`) says how many pictures were shown and how many
were skipped because the drawing fell behind: that's the number to watch on the RG280V.

Not yet: a playlist or shuffle, and video while the pads play (it works, but the chip may be too busy: try it and
check the log for sound gaps).

## Build 3.3: Fit, and composing

Terry asked for the phone's Fit on Pads and a start on composing.

**Fit** (`js/21-fit.js`) is done in md-core exactly as the phone does it: the length (fold, repeat, a window or
leave), the notes moved to the other pad's chords (gently or strictly), the octave, smoothing the loop's join, the
other pad's tone and space (EQ, tone, reverb and echo) and, if wanted, its instrument. While the sheet is open the
pad plays the fitted version; Cancel leaves everything as it was. Keeping it puts a new catch on the shelf, "… (fits
pad n)", which remembers where it came from, so **Put the original back** works on it as on the phone. With a full
grid, "a free pad" is the pad itself. `tools/fit_check.js` runs a list of Fit steps in the phone app and checks
md-core made the same catches and pads (`tools/fit_run.c`, `tools/fit_ops_demo.json`); on Terry's backup and the
demo they're the same.

**Compose** is step entry on the face buttons, as planned: the buttons play the notes of each bar's chord, B the
lowest, and each press puts the note on the timeline and moves on. There are three parts (bass, lead, drums), up to
4 bars, chords from a ready-made list or from any pad, and it plays round on its own or with a pad. "Save to a free
pad" makes it a catch the phone loads ("Composed 1", with the song's key and tempo, its chords and its layers in the
phone's own shapes), on the first empty pad, or on the shelf if the grid is full. New catches go on the front of the
shelf, as on the phone.

## Build 3.2: the grid (editing single pads in the bars)

Terry asked for the phone's cell editor (`js/31-song-edit.js`) next. On the Song screen, Down to a section, X, then
"Edit pads bar by bar". It does what the phone's grid does:

- **Rows** are each pad (a catch and its layer) that played in the section, and the drum machine, in the order the
  bars first use them (`songRows`); **columns** are bars.
- **Delete** takes the picked cells out. **Add the pad** puts the row's pad into picked empty cells: a copy of its
  first bar, no turnaround, its loop carrying on from the nearest bar it plays in (`carryOff`). **Swap** puts another
  pad in the picked cells (not the drum machine), with the pad's settings and a copy of its catch kept by the
  section, at the same point in the loop, keeping a turnaround. **Make a turnaround** marks the picked cells (or
  takes the marks off if they all have one).
- **Undo the last change** puts the section back as it was before the last edit. Unlike the phone, the undo is
  forgotten when the section's bars change another way (a take, repeat or delete a bar, undo take, clear), so it
  can't bring back bars that have gone.
- Edits wait while recording (as on the phone). A section playing carries on with the change.

Also fixed: a take recorded with a pad that plays all its catch's kept layers copied the layers the backup said were
kept, not the ones changed on the handheld since (Catches, A on a layer). It now copies the layers kept now, as the
phone does.

`tools/cell_check.js` does a list of edits in the phone app itself and checks md-core made the same song
(`tools/cell_run.c` with the same list; `tools/cell_ops_demo.json` for the demo backup).

## Build 3.1: turnarounds, single bars and ready-made song lines

Terry asked for all of the phone-only features left after Build 3 ("that kind of versatility is vital"):

- **A pad's turnaround** (the phone's `turnButton`): off → when the pad ends → every loop (only if the pad is
  32 steps long or more) → off. Saved as the phone writes `turn` (`false`, `'end'`, `'every'`), on empty pads too.
- **Single bars** of a section: play from a bar (once), repeat a bar (a copy goes in after it; later takes move up
  one), delete a bar (later takes move down one; takes past the end go). The section's copies of catches stay.
- **Clear section**: `bars` and `takes` emptied. The phone also stops the song; the handheld lets it play on, and
  the empty section plays nothing.
- **Ready-made song lines** (`ABABCB`, `AABA`, `ABAB`) and **Clear the line**, as the phone's buttons: missing
  sections are made empty (`{bars: [], takes: []}`).

All are saved as the phone writes them and checked by `tools/save_check.js` and `tools/phone_load_check.js`.

## The sound's load (Build 2)

Build 1's log showed the sound's load jumping to over 100% of a buffer now and then while pads played, with no
gaps and nothing heard. The engine test (Phase 1) had shown why: in those moments the sound's own work was
about half of it, and the rest was the sound waiting while the drawing or the system ran. So in Build 2:

- The sound asks to go first (real-time priority). If the system refuses, it asks for a higher ordinary
  priority instead. The log says which (`sound thread: ...`). On Terry's RG280V both were refused (apps don't
  have the rights), so in Build 2.1 the drawing steps further back instead: niceness 19, up from 10. It still
  gets all the time the sound doesn't need.
- The log line every 30 s gives the sound's own work beside the time it took, and the most voices used:
  `sound 34% (worst 107%; its own work 28%, worst 55%; voices at most 64, ...)`. If "its own work" stays
  well under 100% while the worst goes over, the waiting is the cause, not the sound.
- Finishing a recording does the slow part (copying catches, making the section again) while the sound plays
  on; the sound waits only for the swap at the end, about a millisecond.

Most of the sound's work with your pads is the choir pad sound (about two thirds of it on the PC): each choir
note is two voices, and they ring for 2.6 s after they end, so eight pads fill all 64 voices.

## Quitting (Build 2.1)

Build 2 crashed on quitting on Terry's RG280V, after saving (the save was complete). It didn't on the PC, under
the memory checker or in the emulator. So on the handheld, quitting no longer gives memory back piece by piece (the
system takes it all back when the app ends); a PC check still does it, under the memory checker. If it ever crashes
again, the log says which step it was on.

Terry then said it didn't crash, it froze. So in Build 2.2 each step of quitting is written to the log as it
starts, and once the save is done a 6-second timer runs: if quitting is still stuck when it goes off, the app
writes "stuck for 6 s while: (the step)" to the log and closes itself. The save is finished before the timer
starts, so nothing is lost. A normal quit still ends with "quit: closed". (All the places that hold the sound
still while changing it let go again on every path, so that isn't the cause.)

Build 2.2 froze again, and the log stopped at "quit: closing the sound" with no "stuck" line: the timer signal
never reached the app. So Build 2.3 drops the signal. A separate thread watches the quitting, and after 6 s it
writes the step and one line for each of the app's threads (its name, its state, what it's waiting in inside the
system, and which system call), then ends the app. State D means stuck inside the system itself (most likely the
sound driver), which no app can break out of. Pausing the sound is now its own step before closing it, the log's
"sound:" line names SDL's sound driver, and a "signals:" line says whether the app started with the timer signal
blocked. Checked on the PC with a copy of the app made to hang while pausing, and started with that signal
blocked: the watcher still wrote the step and the threads, and ended it.

Terry's Build 2.3 log after 3.5 minutes of pads caught it: the watcher found the app's main thread had ended
(state Z) inside SDL's "close the sound" call, with the sound thread gone and SDL's other threads still waiting, so
nothing was left to end the app (a quick quit before that went through). So in Build 2.4 the handheld no longer
asks SDL to close the sound: once everything is saved it pauses the sound, closes the screen properly (the launcher
needs it back), and ends the app straight away, and the system closes the sound device as it does for any app that
ends. The log's last line is "quit: closed (the system closes the sound)". The watcher stays, in case. A PC check
still closes everything one by one.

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
includes saving (an unchanged backup comes back byte for byte, on the PC and under the MIPS emulator) and
recording (a new section, adding to one, a set number of loops, nothing played, and what's saved).
`tools/save_check.js` lists what a handheld save changed. `tools/phone_load_check.js` loads a backup into the
phone app through its own restore button, in a headless browser.
