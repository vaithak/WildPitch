# Send the keeper out on a race

WildPitch's keeper should leave his line through **one decision rule: he goes when he can reach the ball first by a safe time margin, inside a zone his style lets him own.** The same rule covers a cross dropping into his box, a heavy touch in a 1v1, and a through ball behind his back line. Today the rule does not exist. In AI-vs-AI 7v7 the keeper touched **0 of 322 lofted deliveries** into his box and **0 of 426 opponent passes** aimed inside it, and he spent **0.00% of play outside his box**. The code shuts him out of every aerial and ball-winning path. `brain.c:556` returns before the aerial AI runs, `contact.c:168` never plans a contact for him, and `aerial_ai.c:128` and `header.c:285` leave him out of the contest checks.

Real keepers differ along independent axes. Emi Martínez stopped **12.4%** of crosses and De Gea **2.9%**. Alisson made **2.41** defensive actions outside the box per 90 and Travers **0.43**. So a keeper's "style" should be a vector of **six tendency bytes**: depth, sweep willingness, sweep range, claim, punch bias and rush. Each byte only moves a threshold in a D-008 utility. Speed, reach and reactions stay in the existing PACE and KEEPING stats. The bytes belong in a new per-player **tendency table**, stored as offsets from Balanced, so that a zeroed table means Balanced and is hashed only when it is non-zero.

The work ships in seven committable stages (0–6). The binding constraint is not the keeper but the goal budget. AI-taken corners convert **26–27%** of the time and supply about **17% of all goals**. Cutting that to the brief's 3–5% would use up almost the whole ±15% goals tolerance before sweeps and smothers take anything, so the owner has to decide how goals are budgeted.

Basis tags: **[S]** cited source. **[C]** WildPitch code at `a1e8f20` (`path:line`). **[M]** measured by the code-audit harnesses (AI vs AI, `sim_config_7v7`, 5-minute halves). **[D]** a design value to tune in playtest. Every parameter default below is [D].

## Real keepers stop few crosses, sweep rarely and lose most 1v1s

### Crosses and corners

Keepers touch only a small share of crosses. FBref's "Crosses Stopped %" is the share of crosses into the penalty area that the keeper claims or punches ([FBref Blog](https://fbref.com/fb-blog/?p=32)). Pooled over the 23 regular starters of the 2022-23 Premier League it was **6.6% (613 of 9,229)**, with a **range of 2.2% (Travers) to 12.4% (Martínez)**. A starter faces about 410 crosses a season, roughly 11 a match. The research note inferred the season from the rosters and computed these aggregates from a third-party mirror of FBref data ([ISAR/FBref mirror](https://rtelmore.r-universe.dev/ISAR/data/epl_gk_stats_2023/ndjson)).

Difficulty-adjusted data shows the same "claim more" axis. StatsBomb's xClaim-adjusted metric ranks Lunin highest at +7%, with about 2 attempts per 90 and 30 of 32 successful. It ranks Restes lowest, at about 0.5 attempts per 90 and 7 of 15 successful ([Hudl StatsBomb](https://www.hudl.com/blog/europes-football-goalkeepers-in-2023-24)). **Aggressive claimers also succeed more often**, so a claiming style should send the keeper for more balls he can reach, not make him a gambler. Style is partly coached, too. De Gea stopped as many crosses in his first 14 games under Ten Hag as in the whole previous season ([United in Focus](https://www.unitedinfocus.com/news/de-gea-has-cut-out-same-number-of-crosses-under-ten-hag-as-whole-of-2021-22-season/), a fan site quoting FBref). That supports the owner's plan to make style trainable through drills.

Coaching doctrine supplies the rule. A keeper claims only when he is sure of a clean catch, punches otherwise, and uses a two-handed punch when runners are arriving at the back post ([FIFA Training Centre, U17 WWC 2024](https://www.fifatrainingcentre.com/en/game/tournaments/fu17wwcfu17wwc-24/2024/goalkeeping-dealing-with-crosses.php)). At corners, FIFA's technical study group found that the start position depends only on the delivery: **closer to the line for an inswinger, a little further out for an outswinger**. Keepers are "very assertive" on balls into the six-yard space and come out only "when it is feasible" ([FIFA TSG, U-20 WC 2025](https://www.fifatrainingcentre.com/en/game/tournaments/fu20wc/2025/goalkeeper-considerations-when-defending-corners.php)).

A drill-level source splits the box into three zones ([Soccer Coach Weekly](https://www.soccercoachweekly.net/practice-plans/smart-sessions-advanced-skills/the-second-six-yards), weak). The six-yard box is the catching zone. The ring out to about the penalty spot is a decision zone, where the keeper comes only if he gets there before the attackers. Beyond that he stays home. No source measures where claims actually happen or the flight time at which keepers commit, so every zone radius below is [D].

Corners are rarely decisive in real play. In elite football **26.0% of corners lead to a shot and 2.2% to a goal**, and the 2018 World Cup gave **1.6–3.2%** goals per corner ([Arda Suárez 2015, UDC](https://ruc.udc.es/dspace/bitstream/handle/2183/36164/Arda_Suarez_Antonio_2015_Analysis_Corner_Kick_Success_Elite_Football.pdf?sequence=3)). The brief's 3–5% target sits a little above that. That is reasonable for 7v7, but the figure comes from the brief, not from a source.

### 1v1s

Keepers lose most of them. FIFA measured a **1v1 save rate of 34.7% in 2024 and 30.6% in 2022** at the U-20 Women's World Cups. The same analysis gives the timing doctrine:
- Commit once defenders can no longer intervene.
- Advance as the attacker takes the final touch before shooting.
- Wait while he can still take another touch.
- Set on about the six-yard line with the weight forward. Five metres from the shooter is "a little bit far for an X-block".

([FIFA Training Centre, U20 WWC 2024](https://fifatrainingcentre.com/en/game/tournaments/fu20wwc/2024/goalkeeping-defending-1v1s.php)). A heavy touch is the classic cue to rush ([Kasper Schmeichel, FourFourTwo](https://www.fourfourtwo.com/performance/skills/kasper-schmeichel-how-charge-your-line)).

### Sweeping

FBref counts a keeper's defensive actions outside the penalty area per 90 (#OPA/90). Among 2022-23 EPL starters the **median was 1.18, ranging from 0.43 (Travers) to 2.41 (Alisson)**. FBref's AvgDist, the average distance from goal of a keeper's defensive actions, had a median of about **15 yards, ranging from 9 to 20** ([ISAR/FBref mirror](https://rtelmore.r-universe.dev/ISAR/data/epl_gk_stats_2023/ndjson)). Navas's 9.0 yards shows that AvgDist must cover actions inside the box too, since anything outside it is at least 18 yards out. The research note's gloss of it as the distance of the outside-box actions should be read with that in mind. Neuer recorded **2.08 actions per 90 at 20.6 yards** in 2024-25 ([Sportmonks](https://sportmonks.com/blogs/how-can-goalkeeper-statistics-determine-match-outcomes)).

Volume and range come apart. Ederson ranges about 16 yards but makes only about 0.94 actions per 90, because City concede few through balls. Sweeping is also independent of claiming. Alisson tops the sweeping table yet sits mid-table on crosses at 5.8%. Pickford sweeps at a mid-table rate but claims only 3.9%. So willingness, range and claiming need separate knobs, not one "aggression" dial.

### Resting depth

Resting depth follows the team. At the 2022 World Cup keepers averaged **13.1 m off the line and 20.4 m behind their defensive line** in open play, and **14.2 m when losing**. They stood 3.6–3.8 m higher when their own team had the ball in the final third ([FIFA TSG, WC 2022](https://www.fifatrainingcentre.com/en/fwc2022/technical-and-tactical-analysis/goalkeeper-height-and-connection-with-the-defensive-line.php)). With the ball in the defensive third the keeper drops to the edge of the six-yard box. Monterrey's keeper averaged **4.8 m** behind a line at 17.4 m ([FIFA Training Centre](https://www.fifatrainingcentre.com/en/game/individual-qualities/goalkeeping/goalkeeper-and-defensive-line-distances-when-defending-in-the-final-third.php)). Laterally the keeper stands on the bisector of the angle between the ball and the two posts ([Barańska & Eckes](https://ejournals.eu/pliki_artykulu_czasopisma/pelny_tekst/ac1024df-c6ab-44fb-af2b-61f58325dbb5/pobierz)).

### Scaling real distances to the 7v7 pitch

The 7v7 pitch is 80 × 52 m with a 5.6 m goal, a 12 m deep box and a penalty mark at 8.4 m [C `sim.c:11-24`, `sim_internal.h:164-168`, `tuning.h:450`]. Length (80/105) and goal width (5.6/7.32) both scale by about **0.76**, so:

| Real distance | Value | WildPitch 7v7 |
|---|---|---|
| Six-yard line | 5.5 m | 4.2 m |
| Penalty spot | 11 m | 8.4 m |
| Open-play depth | 13.1 m | 10 m |
| Monterrey depth | 4.8 m | 3.6 m |
| Median AvgDist | 15 yd (13.7 m) | 10.4 m |

Every metre in this report is a 7v7 metre. In code, each radius and depth should be written as a fraction of pitch length, as `T_PENALTY_FRAC` already is, so that the 5v5 pitch and the regression pitch scale with it.

## Games split willingness from ability, and the open-source engines race for the ball

Commercial games keep tendency apart from capability, and EA's patch history shows why. The FC 25 Season Finale update "significantly reduced the rate of acceleration for goalkeepers with the Rush Out PlayStyle" ([EA Pitch Notes](https://www.ea.com/games/ea-sports-fc/fc-25/news/pitch-notes-fc25-season-finale-update?cid=84339)). The sweeper style had been overpowered through raw speed, and the fix cut the capability multiplier, not the decision. A WildPitch style byte should therefore never touch speed, reach or reaction time.

Konami's official manual gives the cleanest trigger for a sweep. An "Offensive Goalkeeper" will "aggressively rush towards the ball **when it penetrates the back line**". The same manual warns that a failed manual rush carries a "high risk of conceding" ([Konami PES 2019 manual](https://dds.konami.com/games/manual/pes2019/PS4/en/control_keeper.html)). Football Manager also separates willingness attributes (Command of Area, Rushing Out) from success attributes (Aerial Reach, Handling), but SI publishes no engine internals, and the definitions come from community guides ([FM Scout](https://www.fmscout.com/a-understanding-player-attributes-fm-guide.html)).

EA SEED's FC 26 goalkeeper is the production precedent for the architecture. A reinforcement-learned policy outputs only a **target position plus a movement intensity**; saves and catches stay scripted. It reached a 73.5% save rate against the legacy AI's 65.6%, and it needed movement-noise penalties because the agent "has infinite stamina and can exploit this" ([arXiv 2510.23216](https://arxiv.org/html/2510.23216v3); [EA FC 26 deep dive](https://www.ea.com/en/games/ea-sports-fc/fc-26/news/pitch-notes-fc26-gameplay-deep-dive)). WildPitch can use the same split. Positioning becomes D-008 candidates, while the dive in `keeper.c` and the new claim and smother contacts stay geometric.

The open-source code supplies cheap, deterministic heuristics. Google Research Football's "come out, brave keeper!" rule races the nearest team-mate to a shooting point 20 m from goal. The keeper comes all the way out only if `mateToThreshold > oppToThreshold + 1.0 m`, and he holds back when an unmarked second attacker could take a square pass. Possession hysteresis switches the designated player only when `(t_new+10)/(t_cur+10) < 0.85`. Hands work only inside the box ([google-research/football](https://github.com/google-research/football), `goalie_default.cpp`, `match.cpp`). YSoccer sends its keeper for the ball when he is the nearest player of either team and the ball is in his box. Eat The Whistle resolves smothers from keeper skill against dribbler technique ([ysoccer](https://github.com/ysoccer/ysoccer); [ggreco/etw](https://github.com/ggreco/etw)). **None of the engines read has an explicit "claim the cross" decision.** WildPitch's contact ring, which predicts the ball with the real integrator [C `contact.c:1-20`], is a better base than any of them.

## WildPitch's keeper is a line keeper by construction

The AI keeper runs hand-coded rules, not utility candidates. `W[AI_KEEP]` is a constant bias [C `brain.c:50`]. He stands at `goal + unit(ball − goal)·clamp(0.12·db, 0.6, 3.0)`, clamped inside the posts, where db is the ball's distance from goal. D-035's narrowing reaches 3.5 m at most and retreats as the carrier closes in [C `brain.c:439-442`, `tuning.h:68-70`]. That is the reverse of real behaviour.

The measurements bear this out [M]:
- Mean depth was 1.15 m with the ball inside 12 m and 2.88 m with it beyond 35 m.
- He stood 2–3 m off the line 85.7% of the time.
- At corners he stood 0.67 m off the line, 1.68 m toward the near post, because the open-play formula keeps running at set pieces.

He has exactly one way to come off his line: a loose ball within 7 m of goal moving at under 8 m/s [C `brain.c:473-483`, `tuning.h:462`]. A through ball almost never meets both conditions.

He has no hands above head height. A standing gather stops at 1.45 m. His body blocks up to 1.8 m. A dive reaches 2.2 m, but only sideways and only at a ball classified as a shot. The crossbar is at 2.1 m [C `player.c:680-720`, `ball.c:96`, `keeper.c:8-55`]. Meanwhile **69% of attackers' first contacts on lofted deliveries are headers above 2.05 m within 6 m of goal centre** [M `gk_cross`], which is the keeper's own zone. The literals in `keeper()` (0.12, 0.6, 3.0, 4.0 m/s, 1.5 s, 7.0 m, 5.0, and the 9.0 s sentinel) also break the rule that tunables live in `tuning.h`.

The 1v1 baseline brackets the real band, depending on the denominator [M `gk_audit`]. An episode is a carrier within 20 m of goal with no outfield defender nearer the goal, tracked for 3 s.

| Stats | Episodes | Keeper touched | Shots | Not scored, per shot | Mean max depth |
|---|---|---|---|---|---|
| OWN | 39 | 11 (28%) | 32 | 15 (47%) | 2.53 m |
| NEUTRAL | 68 | 13 (19%) | 59 | 18 (31%) | 1.95 m |

A keeper touch is not the same as winning the duel, and these samples are small. Still, real keepers save 31–35%, and WildPitch already sits between 19% and 47% depending on how it is counted. **The 1v1 work is mainly about how the keeper looks doing it (narrowing, setting, blocking, smothering), not about saving more.** The acceptance gate holds the outcome in band rather than pushing it up.

## Recommendations: six candidates, six style bytes, three new actions

### The decision: one race, gated by zone and style

`keeper()` should become a new module, `src/sim/keeper_ai.c`, that holds only the decision. The physics of the dive, jump-catch, punch and smother stay in `keeper.c`. The candidates are scored every tick:

| Candidate | Valid when | Utility (points) |
|---|---|---|
| `HOLD` | always | 0, the baseline: walk to the depth-curve spot |
| `SHOT` | a shot is read after the reaction delay | reflex override, never outscored: today's shuffle and dive |
| `SET` | a 1v1: no outfield team-mate reaches GRF's shooting point within the carrier's time + 1 m, and the carrier is within 25 m | 1, so it replaces `HOLD`. Advance along the bisector to `min(set_depth, 0.5·db)`. Sprint until 6 m from the carrier, then at most `T_KEEPER_SHUFFLE` (5 m/s). Block stance within 5 m. |
| `CLAIM` | an airborne ball whose earliest hands contact is in his box at z ≤ claim top | `W_M·(m_opp − M_claim − 0.05·crowd·(1 + p)) − W_Z·max(0, zone − R_claim) − W_D·max(0, −m_def − 0.1)` |
| `SWEEP` | a loose ball whose meet point is behind the deepest outfield defender and within sweep range | `W_M·(m_opp − M_sweep) − W_R·max(0, dist − R_sweep) − W_D·max(0, −m_def − 0.15)` |
| `RUSH` | `SET` is valid and the carrier's ball is loose (separation beyond his control radius) | `1 + W_M·(m_opp − M_rush)·(1 − 0.7·second)` |

The features are built from functions that already exist:
- **Arrival times.** `m_opp = t_opp − t_gk` and `m_def = t_def − t_gk`, in seconds. The keeper's own arrival comes from `contact_earliest` with his hands band for a ball in the air, or from `meet_choose` on the ground. The opponents' arrival comes from the same scan as `aerial_ai.c:128`.
- **`crowd`** is the number of opponents within 2 m of the contact point, from 0 to 3.
- **`zone`** is the contact point's distance from goal centre.
- **`dist`** is the meet point's distance from the goal line.
- **`p`** is the punch byte, scaled to 0–1.
- **`second`** is GRF's free-second-attacker damping, from 0 to 1.

The weights are **W_M = 10 per second, W_Z = 1 per metre, W_D = 10 per second and W_R = 1 per metre** [D]. One point therefore equals 0.1 s of margin or 1 m outside the zone.

A candidate takes over when it beats the current choice by **H = 0.5 points (0.05 s)**. Once he is committed, H is 0. The commitment is written into the existing hashed fields `ai_act`, `ai_goal` and `plan`, so the decision adds no per-player bytes. Before take-off or a dive he aborts only if `m_opp` drops below −0.15 s, meaning he is beaten. He then retreats to the bisector point on his line.

A committed `CLAIM` or `SWEEP` makes the keeper his team's `winner` in `team_plan.c`. That lifts the `role != KEEPER` exclusion at `team_plan.c:94` for this case. His defenders stop contesting the ball and mark the runners instead: the in-game "keeper's ball!" call.

Decisions use **no RNG draws**. As with shots (D-026), difficulty enters only through the reaction delay. The keeper may first read a lofted delivery `T_KEEPER_REACT_BY_LEVEL` {26, 20, 15} ticks after the kick, less the KEEPING-stat bonus [C `tuning.h:383`]. A later learned brain adds its own score to these same candidates [C `ROADMAP.md:104,135`].

### The style vector, its ranges and presets

Each byte runs from 0 to 100 and maps piecewise-linearly through three points: its value at 0, Balanced at 50, and its value at 100. The Line keeper preset (the De Gea profile) sits at about 15, and the Sweeper preset (the Neuer/Alisson profile) at about 85.

| Byte | Parameter | At 0 | Line (15) | Balanced (50) | Sweeper (85) | At 100 | Real anchor |
|---|---|---|---|---|---|---|---|
| `depth` | slope k of depth on ball distance / maximum depth | 0.05 / 3 m | 0.07 / 4 m | 0.135 / 8 m | 0.20 / 12 m | 0.24 / 14 m | 13.1 m open play, 4.8 m in the defensive third (→ 10 / 3.6 m) |
| `sweep` | `M_sweep`, the margin needed over an attacker | 0.60 s | 0.45 s | 0.25 s | 0.08 s | 0.0 s | OPA/90 from 0.43 to 2.41 |
| `range` | `R_sweep`, the furthest meet point from the goal line | 12 m (box) | 12 m | 20 m | 30 m | 34 m | AvgDist 9–21 yd |
| `claim` | `M_claim` / `R_claim` | 0.40 s / 3.5 m | 0.30 s / 4.2 m | 0.15 s / 6.5 m | 0.14 s / 6.5 m | 0.05 s / 9.5 m | stop% 2.2–12.4%; six-yard line 4.2 m, penalty mark 8.4 m |
| `punch` | catch only if no opponent is within this distance of the hands point | 0.6 m | 1.0 m | 1.6 m | 1.6 m | 3.0 m | FIFA: claim only when sure |
| `rush` | set depth / `M_rush` | 2.0 m / 0.40 s | 2.5 m / 0.30 s | 4.2 m / 0.15 s | 6.0 m / 0.05 s | 7.0 m / 0.0 s | the six-yard-line set position (→ 4.2 m) |

The Sweeper preset deliberately keeps a near-Balanced `claim`, as Alisson does. A fourth preset, **Commander** (`claim` 90, i.e. 0.08 s and 8.4 m, with everything else at 50; the Martínez profile), shows that claiming is a separate axis.

Capability stays where it is. PACE sets sprint speed and acceleration. KEEPING sets the reaction ticks and the dive reach, and it should also scale the claim reach by (1 + 0.05k) and the smother's catch speed. No style byte changes any of these.

### The resting depth curve

Under `HOLD` the keeper stands on the bisector at

`d = clamp(k·db, 0.6 m, d_max)`

The terms are:
- **db** is the ball's distance from goal centre.
- **k and d_max** come from the `depth` byte.
- **Possession lift:** add 1.3 m while his team has the ball, which is the World Cup's 3.6–3.8 m higher scaled to the pitch and blended by `plan.poss_fade`, as GRF does with its possession bias.

Three adjustments follow, in this order. First, **line connection**: d is at most `x_line − 4 m`, where `x_line` is the back line's distance from his goal line, from `formation.c`'s block `clamp(ball_x − back_off, back_min, back_max)` scaled by the pitch and exported as a helper. Second, D-035's narrowing becomes a **floor**: when an opponent carries the ball within 16 m, d is at least `min(0.30·db, 3.5 m)`, or the `rush` set depth in a 1v1. Third, a **chip-safe cap**: when an opponent owns the ball within 30 m, d is at most 3.5, 5 or 7 m for Line, Balanced and Sweeper.

In the 7v7 out-of-possession block (pitch scale 80/55), the back line sits at about `clamp(D − 14.5, 8.0, 42.9)` m from goal. The curve then gives:

| db (m) | 5 | 12 | 20 | 27 | 40 | 60 |
|---|---|---|---|---|---|---|
| Back line from goal (approx.) | 8 | 8 | 8 | 12.5 | 25.5 | 42.9 |
| Line: ball loose / carrier | 0.6 / 1.5 | 0.8 / 2.5 | 1.4 | 1.9 | 2.8 | 4.0 |
| Balanced: ball loose / carrier | 0.7 / 1.5 | 1.6 / 3.5 | 2.7 | 3.6 | 5.4 | 8.0 |
| Sweeper: ball loose / carrier | 1.0 / 1.5 | 2.4 / 3.5 | 4.0 (line cap) | 5.4 | 8.0 | 12.0 |

Balanced matches the scaled Monterrey anchor (3.6 m at 27 m) and keeps today's 0.12 slope near goal. With the lift it reaches the scaled World Cup average (about 9–10 m) only when the ball is far upfield.

At corners, during `WP_PHASE_SETUP`, the keeper takes a dedicated spot at the goal centre, 1.0 m off the line, instead of the near-post bias he has today. If the delivery's swing is known, the spot should follow FIFA's rule, using 1.0 m for an inswinger and 1.6 m for an outswinger. The audit found no inswing/outswing distinction in the restart code, so this split depends on one existing.

### The new contacts

Two contacts are new `WP_ACT_*` actions with geometric resolution modelled on the dive. The third is a stance, not an action. The claim kinds become new `WP_CK_*` rows in the contact planner. Because `WP_LT_*` mirrors the `WP_CK_*` values, both enums must be extended together. The keeper exclusion at `contact.c:168` is lifted whenever `ai_act` is `CLAIM` or `SWEEP`.

| Contact | Geometry [D] | Outcome |
|---|---|---|
| **`WP_ACT_KEEPER_JUMP`**: catch or punch, inside his box only | The hands point is at 2.30 m standing, arms up. He jumps with `WP_JUMP_VZ` 3.4 (+0.59 m), giving a **claim top of 2.90 m × (1 + 0.05k)**, above `T_CB_JUMP` (2.6 m) and above a jumping header's head (1.70 + 0.59 m). Take-off timing comes from the D-058 ring. The ball must pass within 0.35 m of the hands point during a 12-tick live window, with 0.6 m of sideways stretch. A punch reaches 0.15 m further, after EA's "increased punch reach" (paraphrased by [FUTWIZ](https://futwiz.com/en/news/article/goalkeeper-playstyles-in-fc25/7620)). | **Catch** when he chose to catch and the 3-D relative speed is at most 18 m/s: the ball is held, and no settle phase is needed. **Punch** otherwise: speed 12 m/s + 0.3·\|r\|, vz 4. A two-fist punch sends the ball back out from goal when it comes from in front (within 60°); a one-fist punch carries it on across. A punch gets one readable angle error, from one RNG draw in its own statement, only under pressure, as headers do. A late arrival fumbles the ball, which is resolved like a dive parry. |
| **`WP_ACT_KEEPER_SMOTHER`**: at the feet | A forward ground dive toward the ball, triggered inside `RUSH` within 2.0 m of a loose ball. The body is a 1.6 m segment that extends over 8 ticks, is live for 18 and keeps him down for 50. | **Catch** when the ball is at z ≤ 0.55 m, the relative speed is at most 10 m/s and he is in his box. **Block** otherwise, with body restitution 0.3. If the segment meets the carrier before the ball, `tackle.c`'s foul path runs. |
| **Block stance**: not an action | While `SET` with the carrier within 5 m, his body radius grows from 0.36 to 0.55 m for balls at z ≤ 1.0 m, and his speed is capped at 2 m/s. | The shot read and the dive still run. |

Outside his box the keeper has no hands. A sweep there uses the outfield rows: a first-time LOB clearance, or a CONTROL touch when no opponent is within 4 m (the Ederson option). Inside the box a ground ball is still gathered by `gain_check`.

Attackers must see him as a contester. `aerial_ai.c:128` and `header.c:285` should include the keeper, using his hands band, inside his box. Otherwise no attacker ever treats a ball the keeper can claim as contested, and claims become all or nothing. When the keeper and a jumping attacker reach the ball on the same tick, the keeper resolves first.

### Storing the style: a per-player tendency table

| Option | For | Against |
|---|---|---|
| New stats (`WP_STAT_CLAIM`, …) | Reuses the mode, hashing and mirror machinery | `gen_team` makes more RNG draws, which re-baselines every OWN seed. Zero-sum squad generation treats a tendency as talent. NEUTRAL mode switches it off. It mixes style into capability, which the owner wants kept apart. |
| Per-team `gk_style[2][6]` | 12 bytes; only two keepers are ever on the pitch | Ties style to the slot, not the person. Outfield tendencies (pressing, run depth) would need a second structure. |
| **Per-player `tend[WP_MAX_PLAYERS][WP_TEND_N]` (recommended)** | Belongs to the keeper himself. Extends to outfield tendencies. A natural target for drills. | 22 × 6 = 132 bytes |

Each byte is stored as an **`int8_t` offset from Balanced**, so a zero-initialised state is Balanced. `sim_hash()` covers the table only when some byte is non-zero, following the `rules` and `assist_level` precedent [C `sim.c:215, 242-246`]. `WP_SIMSTATE_SIZE_EXPECTED` grows from 3224.

The keepers' presets travel in `WpMatchConfig`. Headless harnesses can set them through an environment variable, e.g. `WP_GK_STYLE=line,sweeper`. The MIRRORED path in `stats.c` must copy team 0's tendencies to team 1.

Later, a drill outcome such as "held, and the attacker headed in from 3 m" can nudge `claim` in a keeper profile saved outside the sim and loaded through the config at kick-off. The sim itself never learns at run time. There is no legacy keeper path: both goldens change on purpose at stages 2–5, as D-058's did.

### Acceptance targets: realistic per zone, honest about the goal budget

**The goal budget.** At HEAD, AI vs AI scores **170–185 goals per 80 five-minute matches, about 0.44–0.46 per minute** [C D-058]. Over 240 matches the corner harness counts 341 corners and 90 goals within 5 s of them [M]. That is about 0.375 corner goals per match out of about 2.2 in total, so **corners supply about 17% of all goals**. Cutting conversion from 26% to 4–5% removes about 13–14% of all goals, which is inside ±15% but leaves almost no room for sweeps and smothers. D-058's reverted corner-target rule agrees: it reached 5% corner goals and cost 17% of all goals.

The recommended reading of the tolerance is therefore ±15% on **open-play goals per minute** (all goals except those within 5 s of a corner), plus a floor of **0.37 total goals per minute**. The owner should confirm that reading.

**Cross stopping.** The real 6.6% is spread over every cross, and most crosses land outside the keeper's zone. WildPitch's AI deliveries are concentrated 6 m from goal, and no real source gives claim rates by zone. The in-game stop% will therefore sit in the top half of the real band. **Claims can only dent corner goals.** The rest has to come from attackers contesting with the keeper (headers already scatter under pressure, `T_HEADER_PRESS_DEG`), from his jump-catch on headed balls, and from header conversion. Header conversion is aerial work beyond the keeper: a pre-D-058 measurement had 84–86 header shots producing 39 goals [C `STATUS.md:266`].

**Human corners.** These need a guard of their own. D-058 exists because the owner's runner never won the header. With the Balanced claim radius of 6.5 m, his penalty-spot delivery (8.4 m) stays outside the keeper's zone, while near-post balls become contested. The guard rail is `tools/playtest/corner_duel.c`: with A held from the flag and D pressed in flight, attackers still head first on at least 30% of corners and score at least 8% (today 37–47% and 11–15%). `test_corner` #5 must keep passing.

| Metric (harness definition; sample) | Line | Balanced | Sweeper | Real anchor |
|---|---|---|---|---|
| Cross stop%: keeper's first touch (claim or punch) ÷ lofted deliveries entering the box above 0.3 m (`gk_cross`; 240 matches) | 2–5% | 7–12% | 7–13% (Commander 10–16%) | 6.6%, range 2.2–12.4% [S] |
| Claims ending in a catch, or a punch clear of the six-yard zone | ≥ 75% | ≥ 80% | ≥ 80% | 47–94% [S] |
| Goals within 5 s per corner (`corners_match`; 240 matches) | n/a | ≤ 12% at stage 3; 3–5% end state | n/a | 2.2%, 1.6–3.2% [S]; 3–5% is the brief's figure |
| Keeper actions outside the box (12 m) per opponent cross faced (240 matches) | ≤ 0.05 | 0.08–0.15 | 0.18–0.25 | 1.18 OPA/90 ÷ ~10.8 crosses/match ≈ 0.11; range ≈ 0.04–0.22 [S, derived] |
| Mean distance from the goal line of the keeper's `CLAIM` and `SWEEP` first touches (excludes shots and gathers) | 4–7 m | 7–10 m | 10–14 m | AvgDist 9–21 yd × 0.76 [S, scaled; different action set] |
| 1v1 episodes won: keeper touches first, no goal within 3 s (`gk_audit`; 240 matches ≈ 230 episodes, SE ≈ 3 points) | 28–38%, within ±5 points of Balanced | 28–38% | 28–38%, within ±5 points of Balanced | 30.6–34.7% [S] |
| Mean depth with the ball beyond 35 m | 2.5–4 m | 5.5–8 m | 8.5–11 m | 13.1 m × 0.76 [S] |
| Mean depth at corner kicks | 0.8–1.6 m | 0.8–1.6 m | 0.8–1.6 m | inswinger closer, outswinger further out [S] |
| Goals from shots beyond 20 m | baseline +1 per 100 shots at most | same | same | [D] |
| Human corner (`corner_duel`; 240 corners) | n/a | attacker first ≥ 30%, goals ≥ 8% | n/a | owner's D-058 feel |
| Open-play goals per minute / total goals per minute | ±15% of HEAD / ≥ 0.37 | same | same | owner tolerance |

The sweeping row uses crosses faced as a pace conversion. A WildPitch keeper faces about 0.13 lofted deliveries per minute [M: 322 over 2,400 keeper-minutes], close to the real 0.12 per minute (11 per 90 minutes). So a ratio per cross transfers between real football and WildPitch where a per-90 rate does not.

The standing guard rails stay in place: ctest green, `tools/check_determinism.sh` passing, `test_ai_match` under MIRRORED stats with both keepers on the same non-Balanced preset meeting its shot-difference gate, no divergence in `tools/playtest/mirror.c`, and `bench_sim` within +10% of its current ~10.6 µs/tick.

### Staged implementation plan

Each stage ends the CLAUDE.md way: tests, the determinism check, a screenshot, a STATUS playtest guide, and a commit that names any golden change.

| Stage | Scope | Golden | Tests and acceptance |
|---|---|---|---|
| **0. Refactor and measure** | Move every `keeper()` literal into `tuning.h` as `T_GK_*`. Move the logic into `keeper_ai.c` as candidates (`HOLD`, `SHOT`, and the old loose-ball rush expressed as `SWEEP`) that reproduce today's behaviour exactly. Add the `gk_audit`/`gk_cross` counters as `tests/gk_metrics.h` (event-driven, nothing in `SimState`). Record the baselines in STATUS. | unchanged | Bit-identical goldens prove the refactor. |
| **1. Style storage** | Add the `tend` table with offset encoding, conditional hashing and the size constant. Add the presets, the config and environment-variable plumbing, and the MIRRORED copy. Nothing reads the table yet except a mapping function. | unchanged (table is zero) | `test_gk_style`: the mapping is monotonic and hits the table values; a non-zero table changes the hash; MIRRORED copies it. |
| **2. Depth** | Depth curve, narrowing floor, line connection, chip-safe cap, possession lift, corner spot. Express every radius as a fraction of pitch length. | changes | Depth targets per preset; the chip-goal guard; open-play goals within ±10%; `test_keeper_face` passes. |
| **3. Claims** | `WP_ACT_KEEPER_JUMP` catch and punch; the `CLAIM` candidate; keeper planning in `contact.c`; the keeper as a contester in `aerial_ai.c` and `header.c`; defenders yielding in `team_plan.c`; new `WP_CK`/`WP_LT` kinds and poses. **`test_lob`'s 66% gate moves here**: re-gate it on deliveries the keeper did not claim, or lower it by the measured claim share, and say so in the commit. | changes | New `test_keeper_claim`, scripted: an uncontested ball dropping 3 m from goal is claimed in ≥ 95% of runs; with an attacker 0.3 s earlier he holds; the claim share orders Line < Balanced < Commander. Plus the cross stop%, claim success, corner goals ≤ 12%, the human-corner guard, the goal budget, and `--check-kick-pose` extended to the hands point. |
| **4. Sweeping** | `SWEEP` for balls beyond the back line, replacing the 7 m / 8 m/s gate. Outside the box: a clearance or a control touch. | changes | `test_keeper_sweep`: a ground through ball 6 m behind the line with the attacker 0.5 s behind is swept by Balanced and Sweeper but not by Line. Plus outside-box actions per cross, mean action distance, and goals within 5 s of a failed sweep (reported). |
| **5. 1v1** | `SET`, the block stance, `RUSH`, `WP_ACT_KEEPER_SMOTHER`, second-attacker damping, smother fouls. | changes | `test_keeper_1v1`: a heavy touch (ball 1.5 m ahead of the carrier) leads to a smother; close control leads to a set with no early dive. Plus the 1v1 band and penalties per match (reported), and the smother pose. |
| **6. Calibrate and playtest** | Tune the presets against the targets table. Run 240 matches per preset pair plus the MIRRORED fairness check. Decide on Commander. Record a new D-0xx. | possibly | All targets met; owner playtest. |

Stages 3, 4 and 5 each add a behaviour the owner can feel on its own.

### Decisions that are the owner's

| Decision | Recommended default | Alternative |
|---|---|---|
| Goal budget | ±15% on open-play goals; total ≥ 0.37 per minute | Hold total goals within ±15% and add attack elsewhere |
| Corner end state | ≤ 12% after claims; 3–5% later through header conversion | Accept about 10% for a 7v7 arcade feel |
| Human corners vs claiming keepers | The penalty-spot delivery stays outside the Balanced zone; near-post balls are contested | Lower the human-side guard below 30% / 8% |
| Style storage | Per-player `tend` table, stored as offsets from Balanced | Per-team table, or new stats |
| Presets and names | Line / Balanced / Sweeper / Commander; AI teams Balanced | Varied presets per AI team |
| Human control of the keeper | None: the AI decides, as now | A PES/FC-style rush or claim button while defending |
| Keeper in the air | He resolves first on a shared tick; no foul either way | A foul on an attacker who impedes a jumping keeper |
| Smother | A penalty when his body meets the carrier first (rules on) | Smothers never foul |
| Capability stats | Keep PACE and KEEPING; KEEPING scales claim reach | Add an AERIAL or HANDLING stat |
| Showing style | Hidden for now | Shown on the team screen or HUD |
| Exploration noise (FM's "eccentricity") | None: deterministic decisions with no RNG | A small RNG term, one draw per statement |

## Conclusion

Every way a keeper leaves his line comes down to **one race and one zone**. The race is his arrival time against the attackers' and his own defenders'. The zone is how far from goal his style lets him contest. The contact ring built for aerial play already computes that race for every player except the keeper. So the biggest gain, claims, comes mostly from removing four exclusions and adding one hands contact that reaches above a jumping head. Expressing style as biases on the race, never as multipliers on speed, avoids EA's Rush Out mistake. It also gives drills something legible to train: "come for balls you beat the striker to by 0.1 s, not 0.3 s" is a coachable sentence and a single byte.

The data also redefines "realistic" for this game. WildPitch's keeper already loses 1v1s at roughly the real rate, so rushing is about how the duel looks, not the scoreline. Corner goals are mainly an attacking-header problem that claims can only dent. Reaching the brief's 3–5% corner rate while holding total goals within ±15% leaves essentially no room for anything else that saves goals. The owner has to decide which of the two numbers gives way.
