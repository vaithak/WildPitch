# WildPitch goalkeeper today: positioning, claiming, sweeping, and where a style vector would plug in

Code audit of commit `a1e8f20`, done read-only. Sources are repo paths with line numbers at that commit.
I measured with headless harnesses built against `build/libwp_sim.a`. The library was newer than every
`src/sim` file, so it matches HEAD. The harnesses lived in a scratch directory. Their definitions are written
out under "Measurement harnesses" below so they can be rebuilt.

Formats: the 7v7 game uses an 80 x 52 m pitch with a 5.6 x 2.1 m goal (`src/sim/sim.c:11-24`). The penalty
box is 15% of the length deep (12 m) and 24% of the width either side of centre (±12.5 m)
(`src/sim/sim_internal.h:164-168`).

## Q1. Where does the keeper stand, and when does he leave his line?

### Takeaway
The AI keeper stands on a small arc around his goal centre. Its radius is at most 3.0 m, or 3.5 m when an
opponent is carrying the ball within 16 m. He is pinned laterally inside the posts. As a carrier closes in,
the keeper backs towards his line, which is the opposite of a 1v1 rush. He leaves the arc for only one
reason: a slow loose ball (under 8 m/s, within 7 m of goal) that he can reach before any opponent.

In 40 AI-vs-AI 7v7 matches he spent 0.00% of play outside his box. He was 2-3 m off the line 85.7% of
the time, and never more than 6 m.

### Cited Findings
- **The code path.** A keeper who isn't on the ball always runs `keeper()` and returns
  (`src/sim/brain.c:556`: `if (p->role == WP_ROLE_KEEPER && !owner) { keeper(&x, out); return; }`). He never
  reaches the candidate/utility scoring, the aerial choice or `header_start`, which sit later at
  `brain.c:605-658`. `W[AI_KEEP]` is just `BIAS = 1.0` (`brain.c:50`), so the keeper is effectively
  hand-coded rules, not D-008 utility candidates. Source: `src/sim/brain.c:433-488`.
- **Base spot.** `out_d = clamp(0.12 * db, 0.6, 3.0)`, where `db` is the ball's distance from the goal
  centre. The spot is `at = goal + unit(ball - goal) * out_d`, with `at.y` clamped to ±goal_width/2 (±2.8 m in
  7v7). Source: `brain.c:439-445`.
- **Narrowing the angle (D-035).** This applies only when an opponent owns the ball and `db < T_KEEPER_NARROW_D`
  (16 m): `out_d = clamp(db * T_KEEPER_NARROW_K (0.30), base, T_KEEPER_NARROW_MAX (3.5))`. Source:
  `brain.c:441-442`, `src/sim/tuning.h:68-70`, `docs/DECISIONS.md` D-035 ("comes off his line to 30% of the
  distance (max 3.5 m)").
- **Worked values of out_d against db.** The narrowed value never goes below the base, and it shrinks as the
  carrier approaches.

  | db (m) | base out_d | carrier within 16 m |
  |---|---|---|
  | 2 | 0.6 | 0.6 |
  | 5 | 0.6 | 1.5 |
  | 8 | 0.96 | 2.4 |
  | 10 | 1.2 | 3.0 |
  | 12 | 1.44 | 3.5 |
  | 15 | 1.8 | 3.5 |
  | 20 | 2.4 | n/a |
  | ≥25 | 3.0 | n/a |

  Computed from `brain.c:439-442`.
- **Movement.** `team_steer_speed(s, p, at, min(5*d, cap))`, where `cap` is his sprint top speed
  (`player_top_speed(…,1)`: 8 m/s × pace). While he is reading a shot the cap drops to `T_KEEPER_SHUFFLE`
  (5 m/s). Source: `brain.c:450,469,487`, `tuning.h:102,426`. D-054 makes him face the ball whichever way he
  moves, so he backpedals and shuffles. Source: `src/sim/player.c:573-575`, `docs/DECISIONS.md` D-054.
- **The only "come off the line" rule.** It needs all of: no shot coming, the ball loose, `db < 7.0` m, ball
  speed `< T_KEEPER_RUSH_V` (8 m/s). If his `meet_choose` time beats every opponent's (team-mates aren't
  considered), he goes to that meet point. Source: `brain.c:473-483`, `tuning.h:462` ("he only comes out for
  loose balls slower than this (never to cut out a shot)").
- **meet_choose skips high points.** It ignores path points the ball passes above 1.9 m (`MC.high`, z > 1.9).
  It reaches at 0.8125 × sprint speed after a 0.15 s start. So this rule can never send him for a ball in
  flight above head height. Source: `src/sim/seats.c:85-120`.
- **Box clamp.** He is clamped to his box only while holding the ball
  (`player.c:855-856` → `clamp_own_box`). Without the ball nothing clamps him, but the positioning rules
  never take him more than 3.5 m out, plus the 7 m loose-ball rush. Outside his box he has no hands
  (`keeper_hands`, `sim_internal.h:169-172`).
- **Hard-coded literals in `keeper()` that aren't in `tuning.h`.** This breaks the CLAUDE.md rule "all gameplay
  tunables in `src/sim/tuning.h`". Source: `brain.c:439-488`.
  - Base depth: 0.12, 0.6, 3.0.
  - Shot detection: speed toward goal `vin > 4.0`, time to his line `t < 1.5` s, crossing within
    `gw/2 + 1.0` m.
  - Shuffle target clamp: `gw/2 + 0.5`.
  - Dive gate: `|cy| < gw/2 + 0.3`.
  - Rush radius: 7.0 m.
  - Steering gain: 5.0.
  - "No meet" sentinel: 9.0 s.
- **Restarts.** At a penalty he stands on his line (`src/sim/restart.c:176-182`). Corners have no special spot:
  `keeper()` runs in OUT/SETUP too. With the ball at the flag, `unit(ball - goal)` points almost along the
  goal line, so `at` lands on the line at the near post (y clamped to 2.8).
- **D-008 itself** says: "The instinct layer scores candidate actions from an observation vector; Phase 1's
  learned brain adds to the same scores. No hard-coded state machines for decisions." Source:
  `docs/DECISIONS.md:32-34`.

Measured (harness `gk_audit`, 40 × 5 min of AI-vs-AI 7v7, OWN stats; keeper ticks in PLAY, excluding ticks
where he is on the ball or diving):

| Depth off his goal line | Share of ticks |
|---|---|
| < 1 m | 5.4% |
| 1-2 m | 8.8% |
| 2-3 m | 85.7% |
| 3-4 m | 0.1% |
| ≥ 4 m | ~0% |

- The maximum depth was 5.97 m with OWN stats and 3.83 m with NEUTRAL stats. He was outside his own box 0.00%
  of the time.

| Ball distance from his goal | Mean keeper depth |
|---|---|
| < 12 m | 1.15 m |
| 12-20 m | 1.56 m |
| 20-35 m | 2.26 m |
| > 35 m | 2.88 m |

  NEUTRAL stats give the same picture: 1.11, 1.54, 2.17 and 2.88 m.
- Measured at corner kicks (harness `gk_cpos`, 40 matches, 102 corner kicks): mean depth 0.67 m off the line
  (max 2.99). He stands on average +1.68 m towards the corner's side of the goal centre; the goal half-width
  is 2.8 m.

### Inferences
- The keeper behaves like a "line keeper" whose depth is tied to the ball's distance. He comes deepest when the
  ball is far away and is nearly on his line when it's close, which is the reverse of real sweeping.
- In a 1v1 the D-035 narrowing peaks at 3.5 m when the carrier is 12-16 m out, then retreats to 1.5 m by 5 m.
  A rush or smother is missing entirely.
- Corner positioning comes from the open-play formula: on the line, near-post biased. It is not a set-piece
  decision.

### Gaps
- Time-to-reach for the rush comes from `meet_choose`'s reach model, which is shared with outfielders. There is
  no keeper-specific acceleration or "set" model.

## Q2. Does he ever come for crosses or corners, rush a 1v1, or sweep a through ball?

### Takeaway
No. Over 240 AI-vs-AI matches (322 lofted deliveries into the box, 193 of them corners) the keeper touched
**0** first. Over 40 matches (426 opponent passes aimed to meet inside his box) he touched **0** first. In
1v1s he never comes beyond about 2.5 m on average. He is excluded by design from every aerial and
ball-winning mechanism.

### Cited Findings
**Structural exclusions:**
- He never runs the aerial AI or a header. `brain.c:556` returns before the aerial block at `brain.c:617-658`,
  which is the only place `header_start` is called for AI players.
- No aerial contact plan. `contact_update` plans only for `p->role != WP_ROLE_KEEPER`
  (`src/sim/contact.c:168`).
- Attackers ignore him when judging whether an aerial ball is contested.
  - `aerial_ai.c:128` skips the keeper when computing the opponents' earliest contact.
  - `header.c:285` (`header_attack_point`) does the same: "only when it is contested … role !=
    WP_ROLE_KEEPER".
  - So an attacker never treats a ball the keeper could claim as contested.
- He is never the team's ball-winner or the cover man (`src/sim/team_plan.c:94,131`).
- The human can never switch to him (`src/sim/switching.c:37`). Control jumps to him only when he gains the
  ball (D-029/D-022), and is handed back once he plays it (`switching.c:172-174`). So a human never controls
  keeper positioning.
- Team-mates never pass to him with a through ball or a lob (`player.c:85-88`, `pass_pick.c:48-64`; he is a
  last-resort ground-pass target within 25°).

**Hand-catch geometry.** He can only take a ball that comes to him.
- A standing gather (`gain_check`, `player.c:680-720`) needs:
  - `keeper_hands`: inside his own box, and the ball not under the back-pass flag;
  - ball height `z ≤ T_KEEPER_HANDS_Z` (1.45 m, equal to `WP_BAND_BODY_MAX`);
  - the swept distance within `T_KEEPER_REACH` (1.0 m);
  - relative speed `≤ T_KEEPER_CATCH_REL` (16 m/s);
  - the keeper on the ground (`p->z == 0`) and not mid-action.
- In body collisions a keeper's radius is `T_KEEPER_BODY_R` 0.36 m against 0.30 for outfielders. A ball at
  body height (≤ 1.45 m) and ≤ 16 m/s passes "through" him to the gather; anything else is reflected
  (`ball.c:97-113`).
- Source: `tuning.h:109-110,422-424`.

**The 1v1 rule** applies only to an owned ball (narrowing, Q1). A loose-ball rush needs `db < 7` m and a ball
under 8 m/s. A through ball is usually faster than 8 m/s when it enters the box and meets an attacker more
than 7 m from goal, so the rush almost never fires (`brain.c:474`, `tuning.h:462`).

**Docs.** D-058 lists the gap as open: "the keeper never claims a cross: in AI vs AI 62% of corners reach an
attacker first and 27% end in a goal … Needs keeper claims and/or a corner target rule - owner's call". A
corner target rule avoiding the keeper's area was tried and reverted: corner goals fell 27% → 5%, but all
goals fell 17% and lob completion fell to 60-63%. Source: `docs/DECISIONS.md:907-911`;
`docs/PLAYTEST_FEEDBACK.md:233-235`; `docs/STATUS.md:57`.

**Measured: crosses and corners** (harness `gk_cross`, 240 × 5 min AI-vs-AI 7v7, OWN stats, ±0.5 m reset
jitter as in `corners_match.c`; one episode per opponent outfield `WP_KICK_LOB` that enters the box above
0.3 m):

| | All deliveries (322) | Corners only (193) |
|---|---|---|
| Keeper first touch | 0 (hands 0, dive 0, body 0) | 0 |
| Defenders first | 83 (25.8%) | 54 |
| Attackers first | 234 (72.7%) | 139 (72.0%) |
| Nobody | 5 | 0 |
| Goal within ~5 s | 122 (37.9%) | 100 (51.8%) |

- The keeper came within 2 m of the ball (xy) in only 5 of the 322 deliveries.
- Without jitter: 386 deliveries, keeper 0, attackers 71.0%, corners 268 of which 70.9% reached an attacker.

**Where attackers make their first contact** (234 deliveries, jittered):

| Ball height | Count | Distance from goal centre | Count |
|---|---|---|---|
| < 1.45 m | 0 | < 6 m | 161 |
| 1.45-2.05 m | 18 | 6-9 m | 24 |
| > 2.05 m | 216 | 9-12 m | 17 |
| | | > 12 m | 32 |

So about 69% of attacking first contacts are headers above 2.05 m within 6 m of goal centre. That is exactly
the zone a claiming keeper would own.

**Cross-check against D-058's own harness** (`tools/playtest/corners_match.c`, 240 × 5 min): 341 corners;
attackers first 56% (144 of 192 were headers), defenders 146; goals within 5 s 90 (26.4%).
- On 40 matches it gave 48 corners, 52% to attackers and 22.9% goals.
- The denominators differ from `gk_cross`. `corners_match` counts every corner, including short ones played
  as ground passes and deliveries that never reach the box. `gk_cross` counts only lofted deliveries that
  enter the box in the air. The goal totals (90 vs 100) are consistent.
- D-058 quotes 62% and 27% on its own sample.

**Measured: through balls and passes into the box** (harness `gk_audit`, 40 × 5 min): 426 opponent passes
whose planned meet (`s.pass_meet`) was inside the box; 303 were on the ground at the kick. Keeper first 0,
defenders 280, attackers 145, none 1. NEUTRAL stats gave 475: keeper 0, defenders 278, attackers 197.

**Measured: 1v1s** (`gk_audit`): carrier within 20 m of goal with no outfield defender nearer the goal; 3 s
window.

| Stats | Episodes | Shots | Goals | Keeper touched | Mean of max keeper depth |
|---|---|---|---|---|---|
| OWN | 39 | 32 | 17 (43.6%) | 11 | 2.53 m |
| NEUTRAL | 68 | 59 | 41 (60.3%) | 13 | 1.95 m |

D-035 had already noted: "Still high from close range: 1v1 smothers are follow-up work" (`docs/DECISIONS.md`
D-035).

### Inferences
- Crosses and corners are free headers for attackers because three things combine:
  1. the keeper has no aerial candidate and no plan;
  2. his reach tops out at 1.45 m on the ground (2.2 m only when diving at a shot);
  3. attackers' contest logic treats him as absent.
- A claim behaviour needs a new keeper aerial path, which is a new contact kind (a jump-catch or punch). It also
  needs the keeper included in the `aerial_ai.c:128` and `header.c:285` contest checks. Otherwise attackers
  won't react to him and the claim rate will be all-or-nothing.
- The one-episode-per-delivery numbers (0 of 322) supersede an earlier draft metric of mine. That metric
  triggered on any loose ball above 1 m in the box, re-armed after each touch, and so counted shot and header
  saves as "cross" episodes.

### Gaps
- I didn't measure human-delivered crosses. `tools/playtest/corner_duel.c` covers human corners. The keeper
  exclusions are the same, so I'd expect 0 keeper claims there too, but I didn't verify it.
- I didn't instrument through balls on the ground into the space behind the defence separately from all passes
  into the box.

## Q3. How are dives and catches decided (reaction per difficulty, reach), and can he catch above head height?

### Takeaway
Dives are sideways along the line and only for a ball classified as a shot. The trigger comes after a reaction
delay of 26/20/15 ticks (Easy/Normal/Hard), minus up to about 8 ticks for the keeping stat. There is no
jump-catch. Hands work up to 1.45 m standing, or up to 2.2 m in a dive, but only as a parry above 1.45 m.
There is no punch or claim action.

### Cited Findings
- **Shot read.** A shot is: ball loose, speed toward his goal `vin > 4` m/s, `t = |bx - px| / vin < 1.5` s, and
  crossing `|cy| < gw/2 + 1.0`. Before reacting he keeps his previous goal (`ai_wait` counts up).
  - Reaction ticks are `T_KEEPER_REACT_BY_LEVEL {26, 20, 15}` minus `T_STAT_KEEP_REACT (8) × k`, where
    k = (keeping − 50)/50. The keeper template's keeping is 70 ± 10, so k ≈ 0.2-0.6, worth about 2-5 ticks.
  - After reacting he shuffles at 5 m/s towards `cy` (clamped to ±(gw/2 + 0.5)).
  - He dives when he isn't mid-action, is on the ground, `|gap| > T_DIVE_MIN_GAP (0.7)`,
    `t < T_DIVE_WHEN (0.55 s)` and `|cy| < gw/2 + 0.3`.
  - Source: `brain.c:446-469`, `tuning.h:58-59,383,425-437`; D-026, D-028, D-034.
- **Dive physics** (`src/sim/keeper.c:8-55`):
  - Sideways speed `T_DIVE_SPEED` 3 m/s; forward velocity cut to 0.3×; hop `T_DIVE_HOP` vz 1.6.
  - The body is a segment from his centre towards the dive side. It reaches `T_DIVE_REACH` 1.0 m ×
    (1 + 0.25k), stretching out over `T_DIVE_EXTEND` 15 ticks.
  - The ball must pass within `T_DIVE_HANDS` 0.25 m of the segment, at height ≤ `T_DIVE_TOP` 2.2 m, during
    the first `T_DIVE_LIVE` 30 ticks. Total downtime is `T_DIVE_TICKS` 54.
  - Catch if relative speed ≤ `T_DIVE_CATCH_REL` 18 m/s and z ≤ 1.45; otherwise parry. The parry sends it
    0.35× the speed back out from goal plus 0.25× round the dive side, with vz 1.5.
  - The back-pass flag blocks the save entirely: `no_hands == team+1` means return before contact.
- **No dive forward or up.** The dive direction is purely ±y (`dir = (0, ±1)`) and the dive only starts from
  the shot branch. There's no dive or smother at an attacker's feet, and no diving catch on a cross.
- **No jump-catch.** No keeper jump action exists. `gain_check` rejects `p->z > 0` and `b->z > 1.45` for
  hands (`player.c:681-688`). The body blocks only up to `p->z + T_BODY_H` (1.8 m) (`ball.c:96`). The bar is
  at 2.1 m, so a standing keeper can deflect a ball at 1.45-1.8 m only with his body, and can't touch one at
  1.8-2.1 m at all.
- **Distribution** (for context): he looks up for `T_AI_KEEPER_HOLD` 50 ticks, then makes one of three
  choices.
  - Roll (≤ `T_ROLL_MAX` 18 m) or throw (≤ `T_THROW_MAX` 32 m) to a free man: open ≥ 4 m, lane ≥ 2 m,
    5-32 m away.
  - Otherwise punt (`T_PUNT_SPEED` 21, `T_PUNT_VZ` 8) towards the furthest-forward mate.
  - The hold limit is `T_KEEPER_HOLD_MAX` 360 ticks.
  - Source: `brain.c:557-585`, `tuning.h:439-461`; D-029, D-038.
- **Measured: shots** (`gk_audit`, 40 × 5 min, OWN stats).

  | | Count |
  |---|---|
  | Shots | 172 |
  | Goals | 62 (36.0%) |
  | Keeper first touch while diving | 47 |
  | Keeper standing catch | 0 |
  | Keeper body/parry without a dive | 9 |
  | Other (wide, defenders, …) | 54 |
  | Dives started | 137 |

  - NEUTRAL stats: 207 shots, 88 goals (42.5%), 21 dive touches.
  - Keeper gains: 107 in total, 26 of them into his hands.
  - Zero standing catches is consistent with AI shot speeds above the 16 m/s gather limit. I inferred that
    and didn't measure shot speed.

### Inferences
- Shot-stopping is geometric and deterministic with no dice (D-026), and the difficulty dial is the reaction
  delay. A claim or rush behaviour can follow the same pattern: geometry plus a reaction delay per level and
  stat, rather than random success.

### Gaps
- I didn't measure shot speed at the keeper, which would confirm why standing catches never happen.

## Q4. Where would a per-keeper "style" vector plug in cleanly?

### Takeaway
The cleanest seam is a small set of keeper-specific tunables in `tuning.h`, scaled per player by a style vector
stored like `SimState.stats`. That vector would be generated in `stats.c`, unhashed when neutral, and read
through a `stat_k`-style helper inside `keeper()`. The design should also turn `keeper()` into a D-008
candidate-and-utility function, because it is currently hard-coded rules (`W[AI_KEEP]` is a constant bias).
The main hazards are RNG-stream shifts (goldens) and mirror fairness.

### Cited Findings
**Today's keeper knobs** are global constants with no per-keeper variation except the keeping stat (reaction
and dive reach). Source: `tuning.h:58-70,422-462`, `brain.c:439-488`.

**D-008 and the Phase 1 learned brain.** The brain is "observation -> candidate actions -> per-candidate
FEATURES -> utility = W[action] · features". The learned per-player brain "adds its own score on exactly these
candidates and features". Source: `brain.c:1-17`; `docs/ROADMAP.md:104,135` ("Per-player brain: small
fixed-point net adding to instinct utility scores"). The keeper has no candidates today, so a learned keeper
brain would have nothing to score.

**Stats system (D-034).**
- `SimState.stats[WP_MAX_PLAYERS][WP_STAT_N]` holds uint8 values, 50 = neutral (`sim.h:205-206,294`).
- `stat_k()` returns 0 in NEUTRAL mode (`stats.c:57-60`).
- `gen_team` makes one RNG draw per player per stat, with deviations made zero-sum per stat over the whole
  squad. Source: `stats.c:25-45`. The keeper template is `{46,50,52,25,30,55,70}` (`stats.c:12`), with spread
  `T_STAT_SPREAD` 10.
- MIRRORED copies team 0's squad to team 1 (`stats.c:52`); OWN generates both.
- `sim_config_7v7` uses OWN (`sim.c:19`); `sim_default_config` (5v5 regression) is NEUTRAL.

**Hashing and size.**
- `sim_hash` hashes stats only when `stats_mode != 0` (`sim.c:264-267`).
- There is an established precedent that a default value carries nothing:
  - `rules` is hashed only if non-zero (`sim.c:215`);
  - `assist_level` only if any is set (`sim.c:242-246`);
  - switching only when not LEGACY (`sim.c:247-259`);
  - the clock only when `half_ticks` is set (`sim.c:260-263`).
- `_Static_assert(sizeof(SimState) == WP_SIMSTATE_SIZE_EXPECTED)`, currently 3224 bytes (`sim.c:7,195`).
- Per-player `WpPlayer` fields are hashed one by one (`sim.c:268-283`). CLAUDE.md: "Adding a field to
  SimState/WpPlayer/WpBall? Hash it in `sim_hash()` and update `WP_SIMSTATE_SIZE_EXPECTED`".

**Mirror-fairness tooling.**
- `tests/test_ai_match.c` runs MIRRORED squads and checks possession > 40% each, plus shot difference
  ≤ 2.5·sqrt(sum) + 4 (`test_ai_match.c:61,118-133`).
- `tools/playtest/mirror.c` steps a state and its 180°-rotated, team-swapped mirror side by side and reports
  the first divergence. It honours `WP_STATS` (`mirror.c:1-14`).
- Goldens: `tests/test_determinism.c` 5v5 (NEUTRAL default config) and 7v7 (`sim_config_7v7`, OWN)
  (`test_determinism.c:44-124`). `tools/check_determinism.sh` covers gcc/clang × -O0/-O2.
- Other keeper-touching tests: `test_keeper_face`, `test_scoring`, `test_corner`, `test_lob` (gates AI lob
  completion at 66% over 40 matches; claiming keepers will move this), `test_ai_match`, `test_stats`.

### Inferences
**Option A — style as new stats.** Add e.g. `WP_STAT_SWEEP`, `WP_STAT_CLAIM` and `WP_STAT_RUSH` to the enum,
with keeper-only templates (outfield 50 or 15).
- What you get: the existing mode, hashing and MIRRORED/OWN machinery for free. NEUTRAL stays bit-identical as
  long as every effect is multiplied by `stat_k` (which is 0 in NEUTRAL) and makes no new RNG draw.
- Costs:
  - `WP_STAT_N` grows, which changes `sizeof(SimState)` (update the size constant).
  - `gen_team` makes more draws, which shifts the RNG stream. That changes the 7v7 golden and every OWN or
    MIRRORED squad/seed (`test_lob`, `test_ai_match` samples), so expect re-baselining.
  - Squad-wide zero-sum means two OWN squads have equal totals but not equal keepers. Fairness tests should
    use MIRRORED.
  - The HUD shows stats (`src/game/hud.c`), which needs a decision.
- Draw ordering: generating the new stats after the existing loop would keep the existing per-stat
  deviations. They'd still change if any later draw depends on rng state, and the golden still changes because
  the rng state is hashed.

**Option B — a separate style table.** Something like `SimState.gk_style[2][K]`, or a per-team field in
`WpMatchConfig` copied into SimState.
- Hash it only when non-default, following the `rules`/`assist_level` precedent, so both goldens stay
  unchanged until it's switched on.
- Only two keepers exist, so a per-team array is enough and smaller than a per-player one.

**Where it plugs in, in either option.**
- `keeper()` (`brain.c:433-488`) is the single decision site. Style terms would scale:
  - base depth (0.12 / 3.0) → sweeping depth;
  - narrowing (`T_KEEPER_NARROW_*`) → 1v1 rush aggressiveness;
  - the rush radius (7 m) and `T_KEEPER_RUSH_V` → sweeping through balls;
  - a new claim branch → cross claiming.
- Following D-008, these would be candidates (HOLD_LINE, NARROW, RUSH, SWEEP, CLAIM, PUNCH) with features
  (time-to-ball margin versus the nearest opponent, ball height at the meet point, distance from goal, box
  crowding). Style would be per-keeper weights or biases added to the utility. The Phase 1 learned brain could
  then score the same candidates.
- First move all the `keeper()` literals into `tuning.h` (`T_KEEPER_*`), per CLAUDE.md.
- Style must stay in attack-direction terms, as `keeper()` already is (`x->sg`, `own_goal`), to remain
  mirror-fair. Validate with `mirror.c` and `test_ai_match` under MIRRORED.
- A claim also needs these exclusions revisited: `contact.c:168` (keeper aerial plan), `aerial_ai.c:128` and
  `header.c:285` (attackers see the keeper as a contester), plus a keeper hand-contact above 1.45 m in his box,
  e.g. `T_KEEPER_CLAIM_Z` using reach plus a jump. Every new byte of per-tick keeper state (a claim commit, a
  jump timer) on `WpPlayer` must be hashed and counted in the size constant.

### Gaps
- No D-0xx decision mentions a keeper "style" or "personality". This is a new design area and the choice is
  the owner's (CLAUDE.md: feel/scope choices are the owner's).
- I didn't check how `src/game/hud.c` would display extra stats, or whether `settings.cfg` or the quick-match
  setup would need a UI for style.

## Measurement harnesses (definitions, so they can be rebuilt)

All harnesses:
- AI vs AI, `sim_config_7v7()` (OWN stats, fouls and offside on);
- seed = match + 1;
- all seats set to −1;
- one 5-minute half per match;
- built with `gcc -std=c17 -O2 -fwrapv -Isrc -Itests X.c build/libwp_sim.a -lm`.

**`gk_audit [40] [5]`**
- Depth: each PLAY tick, both keepers (when not on the ball and not diving), distance of x from their own goal
  line (`team_dir`-aware), plus `in_own_box`.
- Passes into the box: on a new `s.pass_target` by team A where `s.pass_meet` is inside B's box and the target
  isn't a keeper, the first player other than the passer to own or touch it within 4 s.
- 1v1: a carrier within 20 m of goal centre with no outfield defender nearer the goal centre; 3 s window,
  tracking shot (`WP_KICK_SHOT`), goal, keeper touch and the keeper's maximum depth.
- Shots: on `WP_EV_KICK` with kind SHOT by an outfielder, the first touch by another player or a goal within
  3 s. Keeper touches are split into dive (keeper in `WP_ACT_KEEPER_DIVE`), standing catch, and other.

**`gk_cross [240] [5]`** (env `JIT=1` adds the `corners_match.c` ±0.5 m jitter on every `WP_EV_RESET`)
- An episode starts on `WP_EV_KICK` with `kick.kind == WP_KICK_LOB` by an outfielder (ball not held). It
  doesn't re-arm until it ends and a 5 s goal window has passed.
- It counts only if the ball enters the defending box above 0.3 m.
- It records the first other player to touch or own the ball within 4 s. A keeper touch is split into dive,
  hands (owner) and body.
- For attackers it also records the ball's z and its distance from goal centre at that contact.
- `corner` = `s.corner_ball != 0` at the kick.

**`gk_cpos`**: on `WP_EV_KICK` while `s.corner_ball` is set, the defending keeper's depth off his line and his
y towards the corner's side. 40 matches.

**`tools/playtest/corners_match.c`** was run unchanged at 240 × 5 × 7v7.

Runtime: about 0.4 s per 5-minute match per harness (single core).
