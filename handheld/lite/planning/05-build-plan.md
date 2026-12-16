# Build plan: milestones and cost

*Phase 4–5 plan, waiting for Terry's OK. Costs are estimates in **points of Terry's weekly usage**. Each milestone
ends with an OPK Terry can play, a commit and a push.*

**Where the building happens:** this PC has no compiler, make or WSL, and the OpenDingux toolchain is Linux-only, so
the code work runs in a **cloud Claude Code session** on branch `handheld-lite`, as Builds 5.9 to 6.5 did. Its OPKs
come back to one known place: `handheld/lite/opk/` on the branch, plus the session's file card.

| Milestone | What Terry gets | Checks | Estimate |
| --- | --- | --- | --- |
| **M0 Set-up** | Nothing to play yet: the toolchain and QEMU fetched; Build 6.5 built with all its tests passing as a baseline; an empty Lite app that opens, makes a sound and quits, as an OPK | Build 6.5 tests; OPK has no personal data | 4 |
| **M1 Play + measure** | The Play and Sound tabs: chords (the Build 6.4 layout), the band following them, styles and tempo. A **timing log** written to the card, which Terry sends back | Tests, ASan, QEMU pictures; log tested on PC | 8 |
| *Terry tests on the RG280V* | Decide: 32 or 64 ms buffer, band weight | — | — |
| **M2 Record + Song** | L1 takes with count-in; Start keeps; the Song tab (move, repeat, delete); autosave in the phone's format | + md-core tests for anything shared; save opens in the full app | 8 |
| **M3 Export + Help + first run** | Offline WAV export with estimate and cancel; Help overlay; the first-run cards; the scripted first-run test | + scripted run reaches a WAV | 8 |
| **M4 Fresh-user test** (Phase 5) | Fixes from the scripted run and a screenshot review; the friend checklist; a "how it works" page; the final OPK | All of the above | 5 |
| **Total** | | | **33** |
| Reserve for surprises | | | 10 |

**Running total:** planning (Phases 1–3) used under 1 point (12% → about 13%). With the build: about **46%**, or **56%**
if the reserve is used. The stop line is **75%**; the cap is 82%.

**The 5-hour limit is the tighter one.** Planning moved the weekly figure by 1 point but the 5-hour window by 10, so
the weekly estimates above are on the safe side, and the real limit is about **one milestone per 5-hour window**.
Expect M0–M4 to spread over several sittings.

**Before M0, Terry needs to:**
1. Say OK to the brief (or change it).
2. Sign in to GitHub once on this PC so the branch can be pushed (the cloud session starts from the pushed branch).
