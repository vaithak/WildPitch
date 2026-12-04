# Headless playtest harnesses (passing & reception, CP0.2b → CP0.2c)

Written by a playtesting agent that "played" WildPitch by scripting seat inputs (8-way keyboard stick values),
to find unnatural passing/receiving behaviour. Findings: `research_notes/Through ball and pass reception/
playtest_findings.md`; the fixes and acceptance tests are D-020 / `tests/test_reception.c`.

Build any of them against the current sim library and run:
```sh
cc -std=c17 -Isrc -Itests -Itools/playtest tools/playtest/recv3.c build/libwp_sim.a -lm -o /tmp/recv3 && /tmp/recv3
```
- reception with the stick pressed: `recv.c recv2.c recv3.c trace72.c ft.c ft2.c`
- live sequences: `live2b.c` (midfielder on the ball, striker running; arg `np` = opposition on the pitch),
  `live.c live2.c through.c` (kickoff setup)
- power/pace: `misc.c` (power vs J hold), `tapcurve.c` (tap pace vs distance)
- through-ball geometry: `geom.c behind.c neargoal.c ng1.c`
- regressions found in the re-test: `own.c own2.c` (back-pass to own keeper), `ng1.c` (runner predicted off pitch)
- other: `onetwo.c onetwo2.c dbg.c`, `summ.py` (summarises live output)
They are tools, not tests (not built by CMake); numbers they print are what the findings quote.

CP0.3 harnesses (all take a format flag, 1 = 7v7): `shots.c` (live shot outcomes), `icpt.c` (live taps to the ringed
mate: received / intercepted), `human.c` (dispossession standing/jogging/sprinting, kickoff race), `mirror.c`
(mirror-symmetry divergence; swaps the team plan too - first different decision ~tick 240 = rounding drift),
`aimatch.c [matches] [minutes] [seven]` (AI vs AI balance and rates), `aerial.c [matches] [minutes] [seven]` (AI vs AI
lob / cross completion, first aerial contact by height band, header passes; metrics in tests/aerial_metrics.h), `passfail.c [7|5]` (AI pass outcomes by length / source), `goals.c [7|5]` (what scores: shot distance,
pressure at the shot, own goals; found the breakaway / perfect-aim problem of D-030/D-031).

7v7 baselines (2026-11-15, before CP0.3b): shots 7-16 m: goal 19% / keeper 71% (catches weak, body-blocks firm);
taps to the ringed mate: 67% received, 21% intercepted (6% on clear lanes), launch 14.0 m/s; dispossessed standing,
jogging and sprinting; mirror divergence at tick 166 (rounding, same actions).

All match harnesses honour `WP_STATS=0|1|2` (neutral / mirrored / own squads, D-034).

CP0.5b: `switchrate.c [seeds] [minutes]` (D-050 acceptance): 7v7 seat 0 scripted (R = stick released, H = held at
the ball), switches per minute by reason (inferred from the state, so it runs on any sim version; build with
`-DWP_HAVE_SWITCH_MODE` to also print the sim's own WP_SW_* reasons and honour `WP_SWITCH=1|2|3`), A->B->A within
60 ticks. `WP_SW_TRACE=1|2` prints the ping-pongs / every switch.

CP0.5a stage 4: `duel.c [v]` (D-051) - scripted cross duels: AI crosser on the wing, receiver in the box, one marker on
a 0.5 m grid around him (72 setups); who makes the first contact. Baseline (stage 3) 70/72 to the attackers.

D-058: `corner_duel.c mode skip holdmin holdmax [t]` (a human's corner to a box runner; mode 0 no button, 1/2 SHOOT
early/late, 3 = `WP_PRESS`; skip 2 = A held from the flag; `WP_SEEDS`, `WP_JITTER`), `corner_ai.c` (AI-taken corners,
same setup), `corner_trace.c hold mode` (per tick), `corners_match.c [matches] [minutes] [seven]` (corners in AI vs AI
matches: first touch, shots, goals within 5 s).

CP0.7: `gk_audit.c [matches=240] [minutes=5] [jobs=8]` (keepers: depth by ball distance, at corners, crosses stopped,
actions outside the box per 90 keeper-minutes and per cross faced, 1v1s won, corner / open-play goals, keeper fouls,
plus aerial.c's lob numbers; definitions frozen in `tests/gk_metrics.h`; forks `jobs` processes; `WP_STATS`,
`WP_RULES`, `WP_SEED0`, `WP_GK_STYLE=line|balanced|sweeper|commander[,team 1's]`). 240 matches take ~14 s on 16 jobs.

D-064: `gk_audit.c` and `corners_match.c` no longer nudge the man on the ball after a reset (the restart taker was
pushed off it; ~17% of AI corners went over the line in the wind-up). `gk_audit` prints the corner delivery zones
(tests/gk_metrics.h). AI corners in src/sim/corner_ai.c have compile-time hooks CK_TRACE / CK_SKIP / CK_BIAS: a harness
can `#include "sim/corner_ai.c"` to dump candidate features, force a delivery or override the biases.
