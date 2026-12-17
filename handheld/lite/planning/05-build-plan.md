# Build plan: milestones and cost

*Phase 4–5 plan, revised 17 December after Terry's answer (Compose and the pads loop are essential). Costs are
estimates in **points of Terry's weekly usage**. Each milestone ends with an OPK Terry can play, a commit and a push.*

**Where the building happens:** this PC has no compiler, make or WSL, and the OpenDingux toolchain is Linux-only, so
the code work runs in the **cloud** on branch `handheld-lite`, as Builds 5.9 to 6.5 did. OPKs go to one known place,
`handheld/lite/opk/` on the branch, and the manager session brings each one down to `C:\Games\music-director\handheld\lite\opk\`.

| Milestone | What Terry gets | Checks | Estimate |
| --- | --- | --- | --- |
| **M0 Set-up** | Toolchain and QEMU fetched; Build 6.5 built with all its tests passing as a baseline; an empty Lite app that opens, shows the tab strip, makes a sound and quits, as an OPK | Build 6.5 tests; OPK has no personal data | 4 |
| **M1 Band, Chords, measure** | The Band tab (columns, energy, style, tempo, key, drums) and the Chords tab. A **timing log** written to the card, which Terry sends back | Tests, ASan, QEMU pictures | 8 |
| *Terry tests on the RG280V* | Decide: 32 or 64 ms buffer, band weight | — | — |
| **M2 Catch and Compose** | L1 catches; Compose with the catch's parts (alone, leave out) and note editing (face buttons, R1 layer: delete, undo) | + md-core tests for anything shared | 10 |
| **M3 Pads and the song** | Catches onto pads with just the kept parts; pads started on the bar or at once; L1 records the pads into the song; autosave in the phone's format | + the save opens in the full app | 8 |
| **M4 Song, WAV, Help, first run** | The Song tab; offline WAV export with estimate and cancel; Help overlay; first-run cards; the scripted first-run test | + scripted run reaches a WAV | 8 |
| **M5 Fresh-user test** (Phase 5) | Fixes from the scripted run and a screenshot review; the friend checklist; a "how it works" page; the final OPK | All of the above | 5 |
| **Total** | | | **43** |
| Reserve for surprises | | | 10 |

**Running total:** planning (Phases 1–3) moved the week from 12% to 13%. With the build: about **56%**, or **66%**
with the reserve used. The stop line is **75%**; the cap is 82%.

**The 5-hour limit is the tighter one.** Planning moved the weekly figure by 1 point but the 5-hour window by 10, so
the weekly estimates above are on the safe side, and the real limit is about **one milestone per 5-hour window**.
Expect M0–M5 to spread over several sittings.
