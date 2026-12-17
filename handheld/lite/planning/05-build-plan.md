# Build plan: milestones and cost

*Phase 4–5 plan, revised 17 December: first after Terry's answer (Compose and the pads loop are essential), then
to spend the budget that was left on look, motion and a curated instrument set (06-look-motion-sound.md). Costs are
estimates in **points of Terry's weekly usage**. Each milestone ends with an OPK Terry can play, a commit and a push.*

**Where the building happens:** this PC has no compiler, make or WSL, and the OpenDingux toolchain is Linux-only, so
the code work runs in the **cloud** on branch `handheld-lite`, as Builds 5.9 to 6.5 did. OPKs go to one known place,
`handheld/lite/opk/` on the branch, and the manager session brings each one down to `C:\Games\music-director\handheld\lite\opk\`.

| Milestone | What Terry gets | Checks | Estimate |
| --- | --- | --- | --- |
| **M0 Set-up** *(running)* | Toolchain and QEMU; Build 6.5's tests as a baseline; an empty Lite app with the tab strip that plays a chord, as an OPK | Build 6.5 tests; no personal data | 4 |
| **M1 Band, Chords, measure** | The Band and Chords tabs in the case style, with part colours, the gliding tab highlight, beat lights and smooth columns. A **timing log** Terry sends back | Tests, ASan, QEMU pictures | 8 + 1 motion |
| **MS The sound set** | Licences checked from the files; the curated instruments converted, trimmed and loudness-matched into a Lite pack; **an audition folder of WAVs for Terry to judge** against today's sounds; credits | Pack size and memory targets; every instrument plays in the test | 6 |
| *Terry tests and listens* | Decide: buffer, band weight, which instruments stay | — | — |
| **M2 Catch and Compose** | L1 catches (with the fly-in); Compose with parts and notes (playhead, pop-in, fade) | + md-core tests for anything shared | 10 + 1 motion |
| **M3 Pads and the song** | Pads with the kept parts; breathing, loop rings, the waiting blink, drop-in; L1 records the song (count-in, pulsing border); autosave | + the save opens in the full app | 8 + 1 motion |
| **M4 Song, WAV, Help, first run** | Song tab; offline WAV export with the drawing waveform; Help; sliding first-run cards; the scripted test | + scripted run reaches a WAV | 8 + 1 motion |
| **M5 Fresh-user test and polish** (Phase 5) | Fixes from the scripted run and a screenshot review; the calm-motion fallback tuned on the timing log; checklist; "how it works"; final OPK | All of the above, with motion on at the busiest moment | 5 + 2 polish |
| **Total** | | | **55** |
| Reserve for surprises | | | 5 |

**Running total:** the week is at **15%** now (planning plus M0 under way). With the build: about **70%**, or **75%**
with the reserve used. That's the stop line, with the 82% cap still 7 points above it. If a milestone runs over, I
stop and ask rather than cut checks. The weekly limit resets on 23 December, which would give room back if the build
runs past then.

**The 5-hour limit is the tighter one.** Planning moved the weekly figure by 1–2 points but the 5-hour window by 10–20,
so the weekly estimates are on the safe side, and the real limit is about **one milestone per 5-hour window**. Expect
the milestones to spread over several sittings.
