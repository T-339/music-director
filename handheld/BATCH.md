# Batch: bugs and wishes waiting for the next build

Terry adds items with "add to batch"; they're fixed together in one build when Terry says go. Each item: what Terry
saw, what's known so far, and (once fixed) the build it went into. Crashes, lost work and "can't play" are fixed
straight away instead.

## Waiting

1. **Acoustic always says "resting"** (Build 5.7.1, Band screen, photo 11 December).
   Known: yes, left over from the phone. Acoustic only plays in the band's "acoustic moments", and how often those
   come is the song's `acFreq` setting, which is 0 in Terry's song (set on the phone), so they never come. The
   handheld has no way to change it. Fix: an "Acoustic moments" setting on the handheld (Band strip or Part sound),
   and perhaps a way to call one now.
2. **The guitar overpowers everything else** (Build 5.7.1). In the photo Guitar is at 5% and still too loud, so this
   is about its sound or level, not the slider. Check the guitar's loudness against the other parts on the RG (the
   sampled guitar has a big trim, 3.2, in the phone's GM_TRIM), and what 5% does. The photo also shows LOAD at 92%.
3. **Power button as sleep** (wish). A press of the power button sleeps the RG280V (screen off, sound stopped, low
   power); another press wakes it quickly where it was. Find out what OpenDingux does with the power key now and
   what suspend the RG280V supports.

4. **No way to delete a catch** on the Catches screen. md-core has no "delete a catch" yet. Needs: delete from the
   catch's pop-up (A), twice for "Sure?"; what happens to pads, song sections and edited/fitted copies that use it
   (do as the phone does), and undo or at least a clear warning when a pad plays it.

5. **No way to delete pads** (Terry). There is one, but it's hard to find: X on a pad (Pad sound), down to the
   buttons, **Empty pad**, A twice. Terry's choice: rename it **Delete pad** (short label **Delete**, toasts and README
   to match), and say how in the Pads screen's hints.

6. **Pads: "X sound" becomes "X edit"** (Terry: clearer). X on a pad opens what is now Pad sound, which also has
   Move, Fit, Delete, Reset, Original back and Edit notes. Change the Pads hint to "X edit"; probably also call the
   screen **Edit pad** (top bar and README) so the two match. Check the menu and README for other "Pad sound" names.

7. **Reset sound asks "Sure?" first** (Terry). On Pad sound (Edit pad, item 6), Reset sound puts the pad's knobs and
   volume back to the start on one press of A, with no undo. Make it A twice, like Delete pad, with "Sure? Press A
   again" on the button.

8. **A way back from Edit notes to Pad sound, and "back" in general** (Terry). Edit notes opens in Compose, which
   Terry likes, but there's no visible way back: R1's last row goes to Pads, not Pad sound, and B Y X A are note
   buttons there. Terry held L1 and went round by Pads. Wanted: from any screen opened from another (Edit notes from
   Pad sound, Part sound from Band, and so on), an obvious way back to where you came from, like leaving a menu.
   Ideas: a quick tap of L1 goes back to the screen you came from (it already goes to the last screen, so make Edit
   notes count Pad sound as that); the hints say "L1 back"; R1's "Back to Pads" becomes "Back to Pad sound" (Edit
   pad, item 6), with the pad still picked, still asking first if there are unwritten changes. Check every screen
   and pop-up opened from another for the same.

## Done
