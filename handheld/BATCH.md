# Batch: bugs and wishes waiting for the next build

Terry adds items with "add to batch"; they're fixed together in one build when Terry says go. Each item: what Terry
saw, what's known so far, and (once fixed) the build it went into. Crashes, lost work and "can't play" are fixed
straight away instead.

## Waiting

1. **Compose: save to an empty pad** (Terry, 17 December, on Build 6.6). Compose needs to be able to save to an empty
   pad. Known: Compose's options (R1) have **Save to a free pad**, which makes the piece a catch and puts it on the
   *first* empty pad by itself (`comp_save` → `md_song_add_catch` with `pad`), with effects; when every pad is full
   it goes to Catches only ("in Catches (no free pad)"). There's no choosing which empty pad, and nothing says which
   pads are empty before saving. Edit notes has "Write over pad N" for the pad it came from. Needs: saving from
   Compose to an empty pad of your choice. Think about: whether Terry missed the row (it's near the bottom of a long
   options list) or wants to pick the pad; a pad picker after "Save" (the eight pads, empty ones offered, full ones
   greyed or asking "Sure? Write over pad N" as Edit notes does); the first empty pad as the default so one press
   still works; what to do when every pad is full (Catches only, as now, or pick one to replace); saving again after
   more changes (a new catch each time, or update the one saved); the toast saying which pad; the README.

## Done

### Build 6.5 (16 December)

1. **Master without the drums starting** (Terry, 16 December, on Build 6.4). Terry wants the option to master (play
   the song, and save a mastered copy) without the drum machine coming in. Known: Master's "Play the song" and "Save a
   mastered copy" both call `md_player_song`, which plays the song line with the song's **drum arrangement**
   (`SONG.drums.on`, on unless a save says otherwise): the drum machine's style and kit (Drums) played over each
   section, with fills and an intro and ending (`drum_step` with `dr_on`). That's what sounds like the drum machine
   starting. The handheld has no way to turn it off (the phone's Song tab has one; md-core reads `drums.on` but has
   no setter). Drums recorded into a section from the drum machine (`dm` bars) are part of that section and are a
   different thing. Needs: a "Drums under the song" on/off (say a row on Master, and on Song too), heard at once,
   saved as `drums.on` so the phone agrees. Think about: whether off should also mute the drum machine's recorded
   bars in sections (probably not: they're what you played), or offer that as a third choice; the drum arrangement
   taking over from a section's own drums (`own`: keep, arrangement, both), which the phone also sets; that the
   mastered copy's name or the row should say the drums were off; the README.
   **Terry (16 December):** a plain on/off is fine.
   **Done in Build 6.5:** a "Drums under the song" row on Master (on or off, saved as `drums.on`;
   `md_song_set_drums_on`). Off is heard at once, on from the next play (the drum part is planned when the song
   starts). The mastered copy is named "... no drums" when they're off. Sections' recorded drum machine bars still
   play. On Terry's song (A and B both have recorded drums) it takes out the drum intro bar and the ending; the
   sections' own drums carry on.
   **Terry (16 December):** on/off is enough; no choice to mute the sections' recorded drums.

2. **Quantise in Compose (and Edit notes)** (Terry, 16 December, on Build 6.4). An option to pull notes into time.
   Known: Edit notes is Compose working on a pad's catch, so one option serves both. Notes are kept in whole
   sixteenths (`MdNote.rel`, `d` in steps), so nothing is between steps: step entry is always on the grid, and takes
   from Chords are already rounded to the nearest sixteenth (`tk_step`). Quantising here means pulling notes onto a
   coarser grid: eighths, quarters (beats), or half bars, and evening out lengths (to the grid, or to fill up to the
   next note). Needs: a Quantise row in Compose options (R1), picking the grid, then A to do it, with undo (L2), on
   this part or every part. Think about: what gets moved (this part, this bar, or the whole piece); strength (all the
   way, or halfway, so a feel survives); two notes landing on the same step (a melody part keeps one; Pad and drums
   can stack); drums (quantising the hats would kill a shuffle or a flam: perhaps skip drums, or offer them
   separately); swing as the opposite (pushing every second eighth late); lengths that would overlap the next
   note; whether a finer grid is wanted later (triplets or 32nds need the steps changed in md-core, a bigger job);
   Chords takes kept in free time, which might want quantising as they're kept; the README.
   **Terry (16 December):** everything inside a set boundary is quantised. So: set a range (a start and end bar,
   defaulting to the loop in Edit notes and the whole piece in Compose), pick the grid, and every note of every part
   inside it is pulled into time. Still to settle when it's built: whether drums are in "everything" (a shuffle or a
   flam would be flattened; perhaps they come along unless turned off), and how the range is shown on the screen.
   **Done in Build 6.5:** Quantise in Compose's and Edit notes' options: From bar, To bar (Compose: the whole piece;
   Edit notes: the loop's bars), Grid (1/8, 1/4, 1/2 bar, a bar), Strength (all the way or halfway), Lengths (as
   they are or to the grid), Drums (quantised too, or left as they are), then A on Quantise now. Every
   part's notes starting in the range move; two notes of a melody part on one step keep the one that was nearer
   (Pad chords and drums stack). L2 undoes it. Not yet: swing, triplets.
   **Terry (16 December):** drums quantised too is the right start.

### Build 6.4 (13 December)

1. **Band catches shouldn't go on a pad** (Terry, 13 December, on Build 6.3). A catch from the Band screen should go
   to Catches only, to be worked on there first (picking out a part, keeping or leaving out layers, Edit notes), not
   straight onto a pad. Known: R2 on Band calls `md_player_band_catch`, which passes `pad` to `md_song_add_catch`.
   That puts the catch on the first empty pad, as the phone's Catch button does, and the toast says "Caught the last
   N bars, on pad N" (or "in Catches (no free pad)"). Catches already has Add to pads, and R2 on a layer puts one part
   on a pad. Needs: a band catch goes to Catches only (the toast says so), with no pad filled. Think about: whether
   the Chords take's "Keep it" and Compose's "Save to a free pad" should stay as they are (both are chosen on purpose,
   and Compose's says pad in its name); the Chords take kept while a section records (it goes into the section from a
   pad, or from its catch when every pad is full, so it can go from the catch); opening Catches on the new catch, or
   a quick way there; the README, BRIEFING and the test that checks a band catch lands on a pad.
   **Done in Build 6.4:** R2 on Band puts the catch in Catches only (`md_player_band_catch` with no pad), and picks
   it there; the toast says "Caught the last 4 bars: in Catches, picked". The Chords take's Keep and Compose's Save
   to a free pad are unchanged (both are chosen on purpose); the take kept while a section records still goes in.

2. **A volume control for the drum machine** (Terry, 13 December, on Build 6.3). Drums has Tempo, Style, Kit, Intro
   and Auto fill, but no level. Known: the drum machine plays its hits through the band's path as the Drums layer
   (`dm_step` → `drum_step` → `play_event` with `md_route_band`, lane drums), so the Band screen's Drums fader
   probably moves it too, along with the band's own drums. That isn't obvious from Drums, and it isn't checked. Needs:
   a Volume row on Drums (0 to 150%, in 5% steps, L2/R2 held to keep going, as Edit pad), heard at once, saved with
   the song. Think about: the drum machine's own level, separate from the band's drums, so the two can be balanced
   (it takes over from the band's drums while it plays); whether Auto mix should leave it alone; its level when
   recorded into a section (the section's `dm: true` bars play through the same path, so the same level should hold
   there); where to save it (with `st.drums` beside the style and kit); and the hints and README.
   **Done in Build 6.4:** a Volume row on Drums (0% to 150% in 5% steps, L2/R2 held to keep going), the drum
   machine's own level, apart from the band's drums and Auto mix. It scales every hit the drum machine plays,
   the song's drum arrangement and the drum machine's bars recorded into sections too. Saved with the song as
   `drums.vol` (beside the style and kit; the phone keeps it).

3. **Delete songs from the Songs list** (Terry, 13 December, on Build 6.3). Songs (R2 on Song) lists every song, and
   offers open and New song, but nothing removes one. Known: the list is every `.json` backup in Home (`app_songs`):
   the handheld's own (`music-director-backup-handheld.json` is Song 1, `music-director-song-N.json` the rest) and any
   backup copied over from the phone, shown with "saves as a copy" and never written over. A song is its whole file
   (pads, catches and song line), so deleting one deletes all of that. At start the app opens the newest backup.
   Needs: a delete on the Songs list (say X on a song, then A to be sure, as the other deletes ask), with a toast
   saying what went. Think about: not deleting the song you're in (open another first, or say so); whether a phone
   backup can be deleted too, or only the handheld's own (a phone backup may be the only copy of the phone's work, so
   at least a stronger "Sure?"); moving the file to a Deleted folder in Home instead of removing it, so a mistake can
   be undone from the PC; what happens to the numbering when Song 2 of 3 goes (keep the names, New song takes the next
   free number); the list's hints; the README.
   **Done in Build 6.4:** X on a song, then A, moves its file to a Deleted folder in Home (a second one with the same
   name is kept as "(2)"). The song that's open can't be deleted ("open another first"); a backup not made on the
   handheld asks twice ("A phone backup: delete it?", then "Sure? From the phone"). The names stay; New song takes
   the next free number. The list's hints say X delete, and B keeps it.

4. **Chords screen: new controls (HiChord style), single notes, and a choice of sounds** (Terry, 13 December, on
   Build 6.3). Known: the eight buttons (D-pad and Y, X, A, B) always play whole chords, I to vii° and I an octave up.
   R1 held opens a ring of changes (Up swap major/minor, Up-right dominant 7th, Right 7th, Down-right 9th, Down sus4,
   Down-left 6th, Left diminished, Up-left augmented). L2 gives inversions, R2 + Up/Down the octave, and R2 tapped (or
   Select) opens Chord settings. The only single note is the Bass sound, which plays each chord's root. There is
   already a choice of sounds, but it's tucked away in Chord settings: **Sound** picks one of six (Pad, Guitar,
   Acoustic, Lead, Bass, Arp), **Instrument** that sound's instrument (the synth ones, then the sampled ones,
   `ch_opts`).
   Terry's new layout (their follow-up), like the HiChord's joystick and buttons:
   - **The D-pad is the joystick**: held in a direction (diagonals too), it changes the chord, as R1's ring does now
     (Up swap major/minor, Up-right dominant 7th, and so on). Let go: the plain chord. The ring and R1 held for it go.
   - **The face buttons play the scale's degrees**: Y, X, A, B the first four (I, ii, iii, IV), and **holding R** shifts
     them to the other four (V, vi, vii°, I an octave up). R1 is the natural "R", as it's free once the ring goes.
   - **Chords mode and Notes mode** (Terry confirmed): set to Chords, each face button plays its degree's chord, as
     the HiChord's buttons do, with the D-pad changing it. Set to Notes, the same buttons (and R for the other four)
     play the scale's notes one at a time.
   - **Sounds**: a quick way to change the sound while playing, its name on the screen.
   Needs: the controls above. Chords and notes are recorded into a take as now. The screen redrawn: four face tiles
   that change while R is held, and the joystick's eight directions with the change each gives, lit while held.
   Think about:
   - how to switch between Chords and Notes (L2 tapped, say), and what L2's inversions move to.
   - R2 + Up/Down for the octave still, now the D-pad is the joystick: it works while R2 is held, but R2 + a diagonal
     must not change the chord.
   - a joystick direction held before or after the button (the HiChord takes either; a change while the chord sounds
     plays it again, as R1 + a direction does now).
   - in Notes mode, what the D-pad does: sharps and flats (Left/Right), or a second octave (Up/Down).
   - held notes ringing on while others are played, so a melody can overlap.
   - the band following: single notes aren't chords, so leave its chord alone, or work one out from the notes as
     with the pads.
   - the sounds to offer: all 128 sampled instruments as Compose's Sound does with X, and the band's synth leads.
     Change them on the screen (Select + Left/Right, say) without opening settings.
   - the Chord settings rows that stay (key, scale, octave, play mode, rate, voice leading); the README's Chords table
     rewritten; the screen shots.
   **Done in Build 6.4:** Y, X, A, B play I to IV, with R1 held V to I hi; the D-pad is the joystick (a change while
   held, diagonals too; moved while a chord sounds, it plays again changed once it settles, 60 ms, so a diagonal's
   two presses count once). The ring and the locked change are gone. L2 tapped swaps Chords and Notes; Notes plays
   the scale's notes (five for the pentatonic scales, six for the blues) from the key's root between C4 and B4, each
   held on while its button is, with the D-pad held for a sharp, flat or octave. The band leaves its chord alone for
   notes. L2 held + Up/Down changes the sound, + Left/Right its instrument (the synth ones, then all 128 sampled ones,
   held to keep going), named on the screen. R2 + Up/Down is still the octave, and R2 + Left/Right now the inversion;
   R2 with the D-pad never touches the joystick (Select opens the app's menu everywhere, so L2 does the sound,
   not Select). Chord settings gained "Buttons play". The screen: the joystick's
   eight tiles lit while held, four face tiles that change while R1 is held.

### Build 6.2 (13 December)

1. **Compose: delete a note that isn't the last one** (Terry, 13 December, on Build 6.1). Undo (L2) only takes back
   the last change, and Terry wants to take out any note. Known: there's no delete button. In Compose, on Bass, Lead,
   Arp and Guitar a step holds one note, so a press there puts in a new note in its place. A drum or a Pad note
   pressed again at the same step comes out, and so does the same note again in Edit notes. Otherwise the only ways
   to remove notes are Clear this bar and Clear this part (options, R1). A long note that started earlier and is
   still sounding at the line can only be reached from its first step. Needs: a delete for the note at the line (or
   the one sounding there) in Compose and Edit notes, on every part, with undo. Think about: which button (L2 is undo,
   R2 the length, R1 the options; perhaps hold R2 and press the note's button, or Select); with several notes at a
   step (Pad chords, drums), which one goes; and the screen marking the note that would go.
   **Done in Build 6.2:** hold R2 and press B, Y, X or A in Compose or Edit notes: that button's note at the line
   goes (starting there or sounding over it); with one note there, any button. Drums: that drum on this step. L2
   brings it back. The bottom bar says "R2 held" while it's down, and R2's length change moved to its release.
   No marking of the note yet.
2. **Edit pad: hold L2/R2 to turn a knob** (Terry, 13 December, on Build 6.1). Each press moves the picked knob one
   step, so going from no reverb to lots takes many presses. Known: only the D-pad repeats when held (main.c skips
   the system's key repeats for every other button), and L2/R2 turn the knobs and the volume on Edit pad. Needs:
   holding L2 or R2 keeps turning, after a short wait, and speeds up the longer it's held. Think about: the same on
   Part sound and Band effects (they turn knobs with L2/R2 too), and the Master; places where L2/R2 must not repeat
   (Pads' L2 record, Compose's L2 undo and R2 length, the turnaround and other choices).
   **Done in Build 6.2:** holding L2 or R2 repeats after 0.35 s, about 11 steps a second, 25 after 1.2 s, on Edit
   pad's knobs and volume, Part sound's knobs and level, Band effects, the tempo (Settings and Drums) and Media's
   volume. Nowhere else, so record, undo, length and the choices still take one press each.
3. **Master: no way to apply it, as a baked-in copy** (Terry, 13 December, on Build 6.1). Known: the Master's
   settings are heard at once and saved with the song (`st.master`), but the song itself is notes, so the master
   can't be baked into it. The baked copy there is now is the last row, **Record to a file**: it plays the song from
   the top in real time and writes a WAV to `Music/` with the master in it; the toast says "m:ss saved as
   Music/<name>.wav" at the end. That row is at the bottom of the list, easy to miss, and its name doesn't say
   "master". Needs: a clear "Save a mastered copy" (or "Apply") on the Master, saying where the copy goes and when
   it's done. Think about: Terry's own words for it; whether the song should then play its mastered copy
   (Media plays it now); naming each copy (song, style, time) so takes don't overwrite; finding them (a Mastered
   list, or Media); faster than real time if the RG280V can render ahead; and whether "Record to a file" was tried
   on the RG and failed (check md-app.log for `bounce:`).
   **Done in Build 6.2:** **Save a mastered copy** is the second row, after Play the song. The file is "<song>
   mastered <style> <date time>.wav" in Music; the row counts the time while it plays through, then says when the
   last copy was saved, and the message names it. Still real time; Media plays the copies.

### Build 6.0 (13 December)

1. **The Chords screen doesn't record anywhere** (Terry, 13 December, on Build 5.9): "I can't loop or save anything
   to catches or pads". Known: the Chords screen (hold L1, press X) is Build 5.9, made in another session as PR #5
   (branch `claude/handheld-build-5-9-chords`, based on this branch at 41a51d0, open, not merged yet; it merges
   cleanly). Its Start records each chord played as a bar of Compose's own chords, and nothing else: no loop, no
   catch, no pad. Needs: PR #5 merged into this branch first (with Terry's OK), then from Chords: loop what was played
   (play it back round), keep it as a catch, and put it on a pad, as Band's R2 and Compose's "Save to a free pad" do.
   **Done in Build 6.0:** PR #5 merged. Start on Chords records a take: every note as played, in time with the clock
   when anything is playing. Stopping opens the take: Play it round, Keep it (a catch, "Chords N", on a free pad), Its
   chords into Compose, Record another take, Throw it away. Played while a section records, a take goes into that
   section where it was played (from its catch when every pad is full).
2. **The drum machine won't let you set the tempo** (Terry). Known: the handheld has no tempo control anywhere. The
   tempo is the song's (`st.bpm`, 142 in Terry's song), shown in the top bar. Each drum style's "about N bpm" is only
   a label. Needs: a tempo setting (Drums, and probably Band and Settings), saved as `st.bpm`, heard at once by the
   band, the pads and the drum machine.
   **Done in Build 6.0:** **Tempo** on Drums (the top row) and Settings: Left/Right by 1, L2/R2 by 5, 40 to 240.
   The band, the pads and the drum machine follow at once; saved as `st.bpm`.
3. **Compose: hold a button for a longer note** (Terry's wish). The longer the button is held, the longer the note,
   instead of choosing the length with R2 first. Think about: steps counted at the song's tempo while held; what
   happens with the line moving on; a quick tap still giving the current length; chords (Pad part) and drums.
   **Done in Build 6.0:** holding B, Y, X or A in Compose (and Edit notes) writes the note at once, sounds it, and
   grows it a step at a time at the song's tempo while held; letting go moves the line on. A tap gives the R2 length.
   A held drum repeats at that length.
4. **Song: record into a new song** (Terry). Recording only offered A or B, and both already hold their own
   recordings. Known: the Record pop-up (L2 on Pads) lists the sections there are, then "New section C" (up to H),
   so a new section should have been offered below A and B. Check it shows and can be reached. A whole new song is
   bigger: the handheld, like the phone, has one song per backup. Needs: a way to start a new song (keeping the old
   one), perhaps a list of songs.
   **Done in Build 6.0:** "New section C" was there, below A and B. Now there are songs too: **Songs** (R2 on Song)
   lists the song files in Home and opens one (saving the one open first); **New song** keeps the pads and catches
   and starts an empty song line, saved as "Song N". A file not made on the handheld is never written over.

### Build 5.8 (11 December)

1. **Acoustic always says "resting"** (Build 5.7.1, Band screen, photo 11 December).
   Known: yes, left over from the phone. Acoustic only plays in the band's "acoustic moments", and how often those
   come is the song's `acFreq` setting, which is 0 in Terry's song (set on the phone), so they never come. The
   handheld has no way to change it. Fix: an "Acoustic moments" setting on the handheld (Band strip or Part sound),
   and perhaps a way to call one now.
   **Done in Build 5.8:** an **Acoustic** cell in Band's strip (never, rare, some, often; 5% steps), saved as `acFreq`. At 60% Terry's song played 136 acoustic notes in two minutes.

2. **The guitar overpowers everything else** (Build 5.7.1). In the photo Guitar is at 5% and still too loud, so this
   is about its sound or level, not the slider. Check the guitar's loudness against the other parts on the RG (the
   sampled guitar has a big trim, 3.2, in the phone's GM_TRIM), and what 5% does. The photo also shows LOAD at 92%.
   **Done in Build 5.8:** the phone's **Auto mix** (js/22-mix.js), in md-core and the app. The guitar's drive comes after its slider, so the slider hardly changed how loud it was. With Terry's song, Auto mix off: the guitar was the loudest part by 3 to 5 dB. On: it sits under drums, bass and lead. Style or Off on Band effects, saved with the song.

3. **Power button as sleep** (wish). A press of the power button sleeps the RG280V (screen off, sound stopped, low
   power); another press wakes it quickly where it was. Find out what OpenDingux does with the power key now and
   what suspend the RG280V supports.
   **Done in Build 5.8:** a tap of Power on its own saves and suspends (`mem` to `/sys/power/state`, which the `pm` group may write); another press wakes it, with the sound paused and resumed so the music carries on. Power + a button and holding Power for 3 s stay OpenDingux's (pwswd only watches the button). On the RG (Build 5.8.1) the tap still does nothing (pwswd holds the buttons), but **Sleep in the Select menu** works, and
   Terry prefers it: that's the way to sleep.

4. **No way to delete a catch** on the Catches screen. md-core has no "delete a catch" yet. Needs: delete from the
   catch's pop-up (A), twice for "Sure?"; what happens to pads, song sections and edited/fitted copies that use it
   (do as the phone does), and undo or at least a clear warning when a pad plays it.
   **Done in Build 5.8:** **Delete this catch** in Catch details, A twice; "Sure?" names the pads emptied. md-core: `md_song_delete_catch` (catch numbers stay; the shelf loses it at the next save), `md_song_catch_needed`. Sections keep their own copies; a fitted copy keeps playing, without Put original back.

5. **No way to delete pads** (Terry). There is one, but it's hard to find: X on a pad (Pad sound), down to the
   buttons, **Empty pad**, A twice. Terry's choice: rename it **Delete pad** (short label **Delete**, toasts and README
   to match), and say how in the Pads screen's hints.
   **Done in Build 5.8:** **Delete pad** ("Delete"), and the hints and toasts say how.

6. **Pads: "X sound" becomes "X edit"** (Terry: clearer). X on a pad opens what is now Pad sound, which also has
   Move, Fit, Delete, Reset, Original back and Edit notes. Change the Pads hint to "X edit"; probably also call the
   screen **Edit pad** (top bar and README) so the two match. Check the menu and README for other "Pad sound" names.
   **Done in Build 5.8:** Pads says **X edit**; the screen is **Edit pad**.

7. **Reset sound asks "Sure?" first** (Terry). On Pad sound (Edit pad, item 6), Reset sound puts the pad's knobs and
   volume back to the start on one press of A, with no undo. Make it A twice, like Delete pad, with "Sure? Press A
   again" on the button.
   **Done in Build 5.8:** **Reset sound** asks "Sure? A again".

8. **A way back from Edit notes to Pad sound, and "back" in general** (Terry). Edit notes opens in Compose, which
   Terry likes, but there's no visible way back. Terry found that a quick tap of L1 goes back to the last screen
   (works everywhere, "works perfectly already"), so this is about showing it and landing in the right place:
   from Edit notes a tap of L1 should open Pad sound (Edit pad, item 6) on that pad, not just Pads; the hints say
   "L1 back" where it helps; R1's "Back to Pads" becomes "Back to Pad sound", still asking first if there are
   unwritten changes. Check other screens opened from a pop-up land back in it too.
   **Done in Build 5.8:** a quick L1 tap in Compose goes back to Edit pad on that pad, the notes still open; hints end "L1 back"; "Back to Edit pad".

