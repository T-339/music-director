# Device OS, sleep and the volume buttons

*Planning only, no code. Written 17 December for Terry, for after the whole build is finished and approved. Facts
come from `handheld/BRIEFING.md`, `handheld/app/README.md` (Builds 5.8 and 5.8.1) and `handheld/app/main.c`. Web
search found nothing specific to this chip's power daemon, so anything about it is a guess and marked so.*

## 1. The goal, plainly

Switch the RG280V on and it is the Music Director: no launcher, no emulator menu. Two ways to get there:

| | (a) Front-end on the stock system | (b) Own system image |
| --- | --- | --- |
| What it is | The current OpenDingux stays. `~/.autostart` starts the Music Director, which has its own menu for launching other apps and returns to itself | A custom image built by a script, with the Music Director as init's only programme (the `handheld/os` tree, phase 5) |
| Already done? | Largely. BRIEFING section 11: pointing `~/.autostart` at the `.opk` works; the app already handles Sleep and quit | Partly. `handheld/os` builds an update file for a spare card; tested on spare cards only |
| Effort | small to medium (a launcher screen in the app; a keep-a-copy-of-the-original switch) | large (boot and recovery testing, a build script, and each new firmware to track) |
| Risk | low: a one-file change back; the stock system isn't touched | higher: a bad image can strand the handheld; GPL obligations if an image is ever given out (BRIEFING section 8) |
| Start time | fast, a few seconds more than an image would take (unmeasured) | fastest possible, the goal of under 5 seconds |
| Other apps | easy: `opkrun` from the Music Director; return by restarting the app | needs the launcher written into the image |

**Recommendation: (a) now, grown into (b) later.** Make the Music Director a complete front-end first (it starts at
boot, launches apps, shows settings), using it on the stock system. Then take `handheld/os` on as the last step,
because it reuses the same app. Terry keeps the everyday card untouched throughout.

## 2. What "full functionality" needs

| Need | Realistic way | Effort | Note |
| --- | --- | --- | --- |
| Launch other apps and emulators | `opkrun` from inside the app, then the app waits or restarts | medium | Save first (`md-stop` already asks the app to save at power-off) |
| File browser and USB transfer | MTP already works on the stock firmware (BRIEFING section 11); the app can show the card's files too | small | Don't change the USB set-up |
| Settings: brightness | 13 backlight levels, through the kernel's backlight control (path to check on the device) | small | Guess until read on the device |
| Settings: volume | the system's sound mixer, set from the app | small | See section 4 |
| Settings: date and time | the system clock, with the battery-backed clock if there is one | medium | Needs care: a wrong clock stamps saves. Check first |
| Settings: storage | free space on each card (`statvfs`) | small | Already used for the WAV export |
| Battery | the level reading in the device description (BRIEFING section 2) | small | The path and its scale need checking on the device |
| Power off | save, then the system's power-off (`md-stop` path) | small | Already there |
| Updates | the update-file route on a spare card, opt-in and confirmed | medium | Never the everyday card |

## 3. Sleep and quick resume

**What is known (from Terry's device, Builds 5.8 and 5.8.1):**
- Select, then Sleep, works: the app saves, then writes `mem` to `/sys/power/state`, so the chip does suspend to
  memory and wakes. The screen goes off and the sound stops.
- A tap of the Power button **does nothing** on Terry's RG280V. The system's power daemon (pwswd) holds the buttons
  while Power is down, so the app sees Power go down but never come up. Terry is happy with the Select menu.
- Power with another button is the system's own shortcut (Power + X sleeps, Power + Up/Down is the volume), and a
  3-second hold switches off.

**How resume should work:** the app keeps running during sleep, so its state is still in memory when it wakes. Resume
is then instant in principle: the screen comes back, the sound restarts at the same place, and nothing is reloaded.
The app already saves before sleeping, in case the battery runs flat.

**Two ways to sleep, and the trade-off:**
- *Suspend to memory* (what Sleep does now): very low power, but the wake depends on the power daemon and the
  kernel's wake handling, which only the device can confirm.
- *Screen off, CPU throttled:* simple and always wakes, but uses far more battery. A fallback if suspend misbehaves.

**Quick resume target:** under about 2 seconds from wake to sound (a guess; measure with the app's log).

**Open items for the device:** does a single Power tap reach the app if pwswd is reconfigured (in the own-system
image only, since the stock daemon belongs to the firmware)? Does the wake need the Power key, or does any button
wake it? How long does the battery last asleep? All need a test on the device.

## 4. The volume buttons

**What the code shows:**
- The app's key map (`app/main.c` and `lite/main.c`) has no entry for Volume Up or Volume Down. So today the app
  does not use the Volume keys at all.
- The Volume keys are part of the system. Power + Up/Down is the volume in the system's daemon (app README, Build
  5.8.1), so the firmware is handling them.
- **Unknown:** whether a plain Volume press reaches the app's keyboard events at all. The Phase 0 key-name table
  lists Volume + and Volume -, so it was written to show them; no result in the repo says whether they arrived.
  **A test on the device is needed** (the key-echo screen in `handheld/phase0`).

**If they do reach the app, what each screen could do with them:**

| Screen | Volume +/- could | Verdict |
| --- | --- | --- |
| Band | the picked column's level (Left/Right picks, Up/Down sets already) | duplicates Up/Down |
| Pads | the selected pad's volume | useful; but the Pads volume is a single master for pads |
| Compose | the part's level (a listen level only) | confusing: Compose's sound isn't a mixer |
| Chords | two extra chords (on top of the Build 6.4 layout) | good, but R1 already does it |
| Song | nothing useful beyond master | master |
| Player | seek in big steps, or the file's volume | seek is better as D-pad (section 1 of 07) |
| Help | master volume | master |

**Recommendation: keep Volume +/- as master volume on every screen, and say so in the hint bar and Help.**

Reasons:
- The volume must work when the screen is off and during Sleep, where no face button does anything. Only the
  Volume keys (or Power + Up/Down) do that.
- The Lite brief's one-button-map rule: a button should mean the same kind of thing everywhere. Master volume is the
  same on every screen. Repurposing the keys per screen would break that.
- Sliders already have a clear control on the screen: D-pad, with Up/Down to pick and Left/Right to change.
  Adding Volume as a second slider control would duplicate it.
- Face buttons are scarce already (Chords and Compose use them all); the volume keys would only add two.

**How to change master volume:** the Volume keys, as now. **Select + Volume**, if it works on the device (test), as a
way to reach it from any screen. The Help screen also gets a Master volume row with the on-screen number, so it's
visible and reachable with the D-pad.

**If Terry prefers the other scheme,** the choice that fits best is Volume for the picked slider on Pads and Edit pad
(a fine step), with master moved to Help and Select + Volume. That gives up the always-on volume; say so before it's
built.

### Terry's decision (17 December): extra controls

Terry chose **the volume buttons as extra controls**, over the recommendation above. The scheme that keeps the
one-button-map rule: **Volume +/- always means "the level of the thing you're on"**, in fine steps.

| Screen | Volume +/- sets |
| --- | --- |
| Band | the picked part's level (on a setting row such as Energy or Tempo: that setting, one fine step) |
| Chords | the chords' own level |
| Compose | the picked part's level in the catch |
| Pads | the picked pad's level |
| Song | the picked part's level in the song mix |
| Player | the playback level |
| Help | master volume |

**Master volume** stays on **Power + Volume** (the system's own shortcut, which works with the screen off, so the
screen-off objection above is covered) and on a Master row in Help. The hint bar names what Volume does on each screen.

**First, on the device:** check that a plain Volume press reaches the app. The full app's button test can't show it
(it lists only the buttons the app maps, and Volume isn't one). The Phase 0 test app (`handheld/phase0`) names every
key it receives, Volume + and - included, so if it's still on the RG280V, press Volume there; otherwise the next Lite
build can note any Volume press in its timing log. If the presses don't arrive on the stock system, this waits for the own-system
image (section 2), where the power daemon's settings are ours.

## 5. Tests on the device before anything is built

| Test | Why |
| --- | --- |
| Key-echo screen: press Volume + and -, plain and with Select | Do the keys reach the app at all? |
| Select + Volume changes the level | Confirms the master route |
| Sleep and wake, five times, with the sound playing | Resume works and is steady |
| Power tap (stock) and Power + X | Known; re-confirm after any change to the daemon |
| Battery reading and backlight path | Read the real paths and scales |
| Time to sound after power-on in each option | The under-5-seconds target |

## Open questions for Terry

*Answered 17 December:*
- *1: yes, (a) first (Music Director starts at boot on the stock system, other apps still launch), (b) the own
  system image later.*
- *2: volume keys as extra controls (section 4, Terry's decision).*
- *3: a 2-second wake from sleep is fine.*
- *4: left to us. **Decision: the Music Director sets the clock**, from a "Date and time" row in Help (the dates on
  exported WAVs, saves and the sleep timer depend on it). On the stock system, setting it may need permissions an app
  doesn't have: test on the device; if refused, Help shows the time read-only and setting it arrives with the own
  image.*

1. Option (a) now and (b) later: is that the order you want?
2. Volume keys: keep them as master everywhere (recommended), or give them to the picked slider on Pads?
3. Is a 2-second wake from sleep good enough, or is instant (screen-off, not suspended) the priority?
4. Date and time: should the Music Director set the clock, or only read it?
5. OK to test the key echo and the Select + Volume route on the device? (It needs only the app, not a new image.)
