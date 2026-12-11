---
title: Handheld Build 5.8.1, the power button's sleep, second try
who: Terry (T-339)
ai: Claude Code
date: 2026-12-11
status: trying it
files: handheld/app/main.c, handheld/app/README.md, handheld/app/opk/default.gcw0.desktop
idea-board:
---

## What changed
A tap of the power button should now put the handheld to sleep. The Select menu also has **Sleep**, which does the
same thing.

## Why
On Terry's RG280V, Build 5.8's tap did nothing. Its log showed the app saw Power go down but never come up.
OpenDingux's power daemon (pwswd) grabs the buttons while Power is held (`EVIOCGRAB`, found in its code). That's how
Power + Up is only the volume, but it means the app never sees Power being let go. Power + X (the system's own sleep)
didn't work either. So the system's sleep may itself be refusing, and the menu item helps tell the two apart.

## How to try it
- Tap Power on its own: the screen goes off. Press Power again to wake it.
- Or press Select, then Sleep, then A.
- Either way, send `md-app.log` from Home afterwards.

## Technical notes (for people and AIs)
- Once SDL reports Power down, repeats included (after pwswd's grab SDL still thinks Power is down), the app opens the
  gpio-keys device. Each time round the main loop it asks the device which keys are down (`EVIOCGKEY`), which works
  while another program holds the grab.
- Power up within 1.5 s with no other key down is a tap. Power with another key, or held longer, is left to pwswd.
- The log says whether pwswd is running and what `/sys/power/state` offers. If a sleep is refused or ends at once, it
  also gives the kernel's `suspend_stats`.

## Checked
- [x] `make test-api` (158/158)
- [x] On a PC and under QEMU: a tap sleeps, a press just after waking is ignored, Sleep in the menu works, a refusal
  is logged
- [ ] Asking the buttons (`EVIOCGKEY`) can only be checked on the RG280V

## Open questions
- Does the RG280V's sleep work on Terry's firmware at all? The next log will say.
