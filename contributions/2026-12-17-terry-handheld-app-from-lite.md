---
title: Bringing Lite's effects and instruments into the full app (a plan)
who: terry
ai: Claude Code
date: 2026-12-17
status: idea
files: handheld/app/FROM-LITE.md
idea-board:
---

## What changed
A write-up, `handheld/app/FROM-LITE.md`, of the two things Terry wants to keep from Music Director Lite (the
effects and the improved instruments): what each is, where it lives, and step by step how to add it to the full
app (Build 6.5). No code changed.

## Why
Terry prefers the full app's Compose, Pads and Band screens, and wants only Lite's effects and instruments there.

## How to try it
Read `handheld/app/FROM-LITE.md`; its three questions for Terry come first when the port starts.

## Technical notes (for people and AIs)
The effects' sound side is already in md-core, shared by both apps; the full app needs `md_fx_reserve` and a port of
`lite/effects.c`. The instruments need a merged pack (GeneralUser GS with five presets replaced) made by an extended
`tools/make_lite_pack.py`, all levelled to -20 LUFS, and the Salamander piano's credit shown in the app.

## Checked
- [x] Facts checked against the code (`app/main.c`, `lite/effects.c`, `core/md_core.h`, `core/md_song.c`, the packs)
- [ ] HANDOVER.md: not changed

## Open questions
In the write-up: a pad's effects (the pad's own or the catch's), where the Effects page opens, and confirming the
sample agreement for the full app.
