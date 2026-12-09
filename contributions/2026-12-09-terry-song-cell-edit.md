---
title: Edit a recorded section pad by pad
who: Terry (T-339)
ai: Claude Opus 5.5
date: 2026-12-09
status: ready
files: js/31-song-edit.js, js/14-song.js, index.html, css/style.css, tests/songedit.py, HANDOVER.md
idea-board:
---

## What changed
On the Song tab, tap blocks in the grid (one pad in one bar), or a row's name to pick the whole row. Then delete them, add the row's pad into empty bars (its loop carries on), swap them for another pad, or make those bars a turnaround. One-step undo.

## Why
Terry: after recording a song he could pick a bar but not the elements in it.

## Checked
- [x] tests/songedit.py, smoke and other tests pass
