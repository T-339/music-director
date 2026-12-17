---
title: Handheld lite: planning (what Terry is after, the market, the brief)
who: Terry
ai: Claude Code
date: 2026-12-16
status: trying it
files: handheld/lite/planning/01-what-terry-is-after.md, handheld/lite/planning/02-market-notes.md, handheld/lite/planning/03-panel.md, handheld/lite/planning/04-brief.md, handheld/lite/planning/05-build-plan.md
idea-board:
---

## What changed
Planning pages for a new, streamlined music app for the RG280V ("lite"), kept apart from the current handheld app.
No code changed. Build 6.5 is untouched.

## Why
The current handheld app (Build 6.5) has strong sound and ideas, but a newcomer can't find their way from a sound to
an exported track. These pages record what Terry is after, what other pocket music machines do well, and a short
brief for the new app.

## How to try it
Read the three pages in handheld/lite/planning/ in number order.

## Technical notes (for people and AIs)
Branch handheld-lite, made from handheld-phase1. The new app will live in handheld/lite/ as its own app and OPK, on
md-core. Nothing in handheld/app or handheld/core changes in this step.

## Checked
- [x] No code changed, so no tests needed for this step
- [x] No personal data, backups or firmware files added

## Revised 17 December
Terry's answer: the catch, shape in Compose, play-the-pads-into-a-song loop is essential; Chords is an extra. The
brief and build plan were revised to match.

Later on 17 December Terry asked for the leftover budget to go on look, motion and "a smaller choice of really good
sounding standard instruments ... from the highest rated sources". That is Terry agreeing to samples beyond
`sounds/gm/` (AGENTS.md asks for that agreement). Added 06-look-motion-sound.md; the build plan and brief follow it.

## Open questions
Whether the new app's songs should also load in the phone app (see the brief).
