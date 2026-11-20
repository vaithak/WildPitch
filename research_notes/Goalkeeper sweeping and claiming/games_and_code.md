# Goalkeeper AI for coming off the line: commercial games and open-source engines

Scope: how commercial football games (EA FC/FIFA, eFootball/PES, Football Manager) and open-source engines
(Google Research Football, YSoccer, Eat The Whistle) handle a keeper leaving the line: claiming crosses and corners,
rushing 1v1s, sweeping through balls, and per-keeper styles. Aim: design a parameterised, later trainable keeper
"style" for a deterministic fixed-point sim.

Source note: the open-source findings come from cloning each repo (shallow clone, Nov 2026) and reading the code.
File paths below are relative to each repo root. Commercial games ship no code, so for them the strongest evidence is
official EA/Konami text; fan-guide paraphrases are marked as such.

---

## 1. EA FC / FIFA: attributes, traits/PlayStyles, manual rush, complaints and patches

### Takeaway
EA's documented knobs come in three layers. The five GK attributes (Diving, Handling, Kicking, Reflexes, GK
Positioning) cover the basics. On top sit binary style modifiers: FIFA-era "traits" (Comes For Crosses, Cautious With
Crosses, Rushes Out Of Goal, Saves With Feet), and since FC 24 "PlayStyles" (Rush Out, Cross Claimer, Far Reach,
Footwork, Deflector, Far Throw). PlayStyles change concrete parameters: rush speed and acceleration, reaction time,
how well the keeper reads the ball's flight, punch reach. Patches tune those parameters directly, and Rush Out had to
be nerfed. FC 26 moved AI keeper *positioning* to a reinforcement-learning policy (see Q5).

### Cited Findings
- **PlayStyle text (paraphrased by FUTWIZ, not confirmed as EA's verbatim wording):**
  - **Rush Out:** "Rush speed is increased and has an improved reaction speed to shots in rushing situations."
    PlayStyle+: "Rush speed is greatly increased and has a faster reaction speed to shots in rushing situations."
  - **Cross Claimer:** "Comes out to claim crosses with increased pace, increased awareness of the ball trajectory…"
    PlayStyle+: "…greater pace, greater awareness of the ball trajectory, increased punch reach…"
  - **Far Reach:** "Performs diving saves with improved reach and has access to extended reach animations."
  - **Footwork:** "Performs foot saves faster and with extended reach."
  - **Deflector:** "Performs deflection saves into safer areas with increased ball speed control." The plus version
    also deflects "towards free teammates."
  - **Far Throw:** throws with greater speed and distance.
  — [FUTWIZ, Goalkeeper PlayStyles in FC25](https://futwiz.com/en/news/article/goalkeeper-playstyles-in-fc25/7620)
- An earlier EA description of Rush Out (FC 24, as relayed by a search summary, not fetched): "more aggressive when
  coming out of the box to gather over-the-top balls or long through balls." — [Sportskeeda FC25 PlayStyles](https://sportskeeda.com/esports/all-new-ea-fc-25-playstyles-explained); [GGRecon](https://ggrecon.com/guides/ea-fc-25-playstyles)
- **Official patch, FC 25 Season Finale Update** (EA text, verbatim):
  - "Significantly reduced effectiveness of goalkeepers rushing out with the Rush Out PlayStyle," and "slightly reduced
    that effectiveness for Rush Out PlayStyle+ players."
  - "Slightly reduced the rate of acceleration for goalkeepers with the Rush Out PlayStyle+."
  - "Significantly reduced the rate of acceleration for goalkeepers with the Rush Out PlayStyle."
  - Interpretation: the style is implemented at least partly as a keeper acceleration multiplier.
  — [EA Pitch Notes, FC25 Season Finale](https://www.ea.com/games/ea-sports-fc/fc-25/news/pitch-notes-fc25-season-finale-update?cid=84339)
- **Official FC 26 Gameplay Deep Dive** (EA text):
  - "Sweeper Keeper" is a reworked tactical role "focused on rushing and coming out to recover balls during defence"
    that "will not come out to support play as much."
  - Manual rush in 1v1s is "Rush: △ || Y." Rushing a dribbler lets you "attempt to smother the ball or attempt to make
    yourself big to block the incoming shot."
  - On crosses, "you have the ability to request either a catch or punch attempt, timing will matter."
  - AI positioning uses RL ("RL GK Positioning") and is "not active when making a save or performing a catch."
  - Competitive preset: "All GK deflections try to get away from danger."
  — [EA Pitch Notes, FC26 Gameplay Deep Dive](https://www.ea.com/en/games/ea-sports-fc/fc-26/news/pitch-notes-fc26-gameplay-deep-dive)
- **FC 26 Holiday Update** (from search-result summaries; the EA page itself was not fetched):
  - EA greatly reduced how far and how fast manual keeper movement carries the keeper in open play.
  - EA removed the "Goalkeeper Rush To Center" mechanic from open play as inauthentic.
  — [EA FC26 Holiday Update pitch notes](https://www.ea.com/id/games/ea-sports-fc/fc-26/news/pitch-notes-fc26-holiday-update); [Beebom summary](https://beebom.com/ea-fc-26-holiday-update-patch-notes-gk-movement-nerf-career-mode-improvements-and-more)
- **FC 26 v1.3.0** (search summary only; the EA forum page returned 403):
  - "Positioning assistance during cross-claiming actions was increased."
  - Keepers became more consistent at catching crosses.
  - Flicking the right stick up during a cross requests a punch.
  — [EA forums v1.3.0 notes](https://forums.ea.com/blog/ea-sports-fc-game-info-hub-en/ea-sports-fc-26-version-1-3-0-update-notes/12977359)
- **FIFA-era traits** (FIFA 19–23):
  - Traits included "GK Comes For Crosses", "GK Cautious With Crosses", "GK Save With Foot" and "Rushes Out Of Goal".
  - A fan glossary says Comes For Crosses makes the keeper try to intercept a cross only when it judges it can reach
    the ball well before an opponent. That is an arrival-time-margin rule (fan paraphrase).
  - No description of Cautious With Crosses was found.
  — [FIFPlay player traits glossary](https://www.fifplay.com/encyclopedia/player-traits/); [FIFAUTeam FIFA 20 traits](https://fifauteam.com/fifa-20-traits-specialities-guide/)

### Inferences
- EA's split maps cleanly onto a parameter vector:
  - **Style tendencies** (how willing the keeper is to come): Comes For / Cautious With Crosses, Rushes Out.
  - **Execution modifiers** (how well he does it once committed): rush speed and acceleration, reaction delay, how well
    he reads the ball's flight, punch reach.
- The Rush Out nerf, cutting acceleration rather than decision frequency, shows that a sweeper style is cheap to make
  overpowered through raw speed. Keep a style's "tendency" parameters apart from its physical "capability"
  parameters, and cap the capability ones.
- "Comes for crosses only when he arrives well before the opponent" maps to a deterministic rule:
  claim if `t_keeper_arrive + margin(style) < t_best_opp_arrive`.

### Gaps
- Could not retrieve EA's verbatim in-game text for FIFA traits, or numbers for any PlayStyle modifier (EA publishes
  only "slightly/significantly").
- Community complaints about AI keepers not claiming corners, or rushing out badly, were not captured from a primary
  thread. The FIFA 23 TU5 snippets covered cross nerfs but not keeper claims.
- EA's GK attribute definitions (GK Positioning, etc.) were not fetched from an official page.

---

## 2. eFootball / PES: GK Awareness, GK Reach, Offensive vs Defensive Goalkeeper

### Takeaway
PES/eFootball has a two-way style flag. **Offensive Goalkeeper** is officially documented to "aggressively rush
towards the ball when it penetrates the back line." **Defensive Goalkeeper** stays home. Separate attributes cover
reading the play and positioning (GK Awareness) and coverage (GK Reach). There is also a manual "Bring Out
Goalkeeper" button.

### Cited Findings
- **Official PES 2019 manual (Konami):**
  - "Bring Out Goalkeeper: hold [Triangle]", available only when the cursor is on another player: "The goalkeeper
    rushes out towards the ball and catches or clears it. If he fails to make contact with the ball, you run a high
    risk of conceding a goal."
  - "A player with the skill 'Offensive Goalkeeper' will aggressively rush towards the ball when it penetrates the back
    line."
  - "GK Tackle: [Cross] ×2 … the goalkeeper to rush towards the ball in an attempt to control it with his hands."
  - "If no buttons are pressed, the goalkeeper will react automatically according to his saving abilities."
  — [Konami PES 2019 manual, Keeper controls](https://dds.konami.com/games/manual/pes2019/PS4/en/control_keeper.html)
- **Fan guides, not official:**
  - Offensive Goalkeeper is described as a sweeper "who clears dangerous balls behind the defence lines".
  - Defensive Goalkeeper keepers "don't leave their positions and try to keep off attempts solely with their reflex,
    jump and reach".
  - GK Awareness governs how quickly the keeper responds to the ball and how he positions himself.
  - GK Reach governs coverage when diving or stretching.
  — [FIFPlay eFootball 2022 playstyles](https://fifplay.com/efootball-2022-players-playstyles); [FIFPlay eFootball 2026 attributes](https://www.fifplay.com/efootball-2026-attributes/); [GamingOnPhone attributes guide](https://gamingonphone.com/guides/efootball-2023-a-complete-guide-to-understanding-attributes)

### Inferences
- The official trigger, "when it penetrates the back line", defines a sweep: the ball gets past the last defender's
  line. That is a concrete, cheap event to test in a sim: projected ball position beyond the deepest defender's x.
- Konami's manual frames rushing as a gamble ("high risk of conceding") rather than a free win. A failed rush should
  carry a real cost.

### Gaps
- No official Konami numbers or definitions for GK Awareness or GK Reach. Guides disagree on which attributes matter
  for the Defensive Goalkeeper style.

---

## 3. Football Manager: roles, duties, attributes and how the match engine uses them

### Takeaway
FM splits the keeper into a **role** (Goalkeeper, or Sweeper Keeper on Defend/Support/Attack duty) plus tendency-style
attributes:
- Rushing Out (Tendency)
- Command of Area (willingness to claim aerial balls)
- Aerial Reach
- One on Ones
- Eccentricity (unpredictable actions)
- Punching (Tendency)

SI publishes almost no match-engine internals. Everything beyond the attribute names is community description.

### Cited Findings
- **Third-party definitions (FIFPlay FM tables):**
  - Rushing Out: "How inclined a goalkeeper is to leave their goal to deal with approaching attackers or loose balls."
  - Command of Area: "Ability to take control of situations inside the penalty area, especially when dealing with
    crosses."
  - FM24 version of Command of Area: "instinctively take charge of his penalty area by coming for crosses and
    commanding his defensive line."
  — [FIFPlay FM27 attributes](https://www.fifplay.com/football-manager-27-attributes/); [FIFPlay FM2024 attributes](https://www.fifplay.com/football-manager-2024-player-attributes/)
- **FM Scout (FM21-era):**
  - Command of Area is "How likely a goalkeeper is to attempt to claim aerial balls player into the box".
  - Rushing Out is "How well a goalkeeper can decide whether to run forward to try to claim loose balls and opposition
    passes close to his/her penalty area."
  — [FM Scout attributes guide](https://www.fmscout.com/a-understanding-player-attributes-fm-guide.html)
- A guide based on the community "Book of Roles" says success at claiming aerial balls "depends on his Aerial Ability,
  Handling, Anticipation, Decisions and Positioning." That separates **willingness** (Command of Area) from
  **success** (the other attributes). — [footballmanagerblog goalkeeping attributes](https://www.footballmanagerblog.org/2024/09/football-manager-goalkeeping-attributes-guide.html) (via search summary)
- A 2005-era forum post says Rushing Out is "not to do with frequency, this is how good his conviction is at rushing
  out". This contradicts the "tendency" wording; the attribute was renamed "Rushing Out (Tendency)" in later FM
  versions. — [SoccerGaming FM2005 thread](https://soccergaming.com/forums/threads/fm2005-attributes-explained.114387/)
- **Sweeper Keeper duties (FM Scout "Book of Roles", community):**
  - Defend: "more cautious".
  - Support: "will stray outside the penalty box".
  - Attack: "will travel some distance outside his area … it's the riskiest role of all keepers".
  - For Support and Attack "he needs decisions as well and eccentricity, rushing out and acceleration."
  - The author notes the role "doesn't seem to perform nearly as well as SI would have hoped."
  — [FM Scout Book of Roles: Goalkeepers](https://www.fmscout.com/a-book-of-roles-goalkeepers.html)
- **Passion4FM** calls Eccentricity "a goalkeepers tendency to do something unpredictable" and links it mainly to the
  Sweeper Keeper. Only the Communication definition there is attributed to SI. — [Passion4FM GK attributes](https://www.passion4fm.com/football-manager-goalkeeper-attributes/)

### Inferences
- FM's design gives a clean style template:
  - **role/duty** sets the baseline starting depth and how far outside the box he may go;
  - **tendency** attributes (Rushing Out, Command of Area, Punching) set willingness;
  - **ability** attributes (Aerial Reach, Handling, One on Ones, Anticipation, Decisions) set success, and also
    plausibly feed the decision as "how sure am I?".
  - **Eccentricity** acts as a noise or exploration term, which is well suited to a trainable policy.
    In a deterministic sim, draw that noise from `SimState.rng`.

### Gaps
- No SI-authored explanation of how the match engine combines these attributes, and no controlled community test
  isolating Rushing Out or Command of Area. fminside's attribute page returned 403.

---

## 4. Open-source code: actual heuristics

### Takeaway
None of the three engines has a real "claim the cross" decision. Each handles it implicitly:
- **Google Research Football:** the keeper goes for the ball when it becomes the team's fastest player to the ball
  (designated possession, with hysteresis). It uses hands only inside the box.
- **YSoccer:** the keeper switches to RECOVER_BALL when he is the nearest player of all and the ball is in the box.
- **Eat The Whistle:** the keeper charges when the ball sits in his area and an opponent has it or it is slow.

Google Research Football does have a sophisticated **1v1 "come out" heuristic**: it compares the opponent's distance
to a shooting threshold against the nearest teammate's distance, and a manual rush button overrides it for 300 ms.

### Cited Findings: Google Research Football (gfootball)
Source: [google-research/football](https://github.com/google-research/football), files under
`third_party/gfootball_engine/src/onthepitch/`.

**Base positioning** (`player/controller/strategies/offtheball/goalie_default.cpp`):
- The keeper looks ahead along a predicted ball position:
  `ballPos = GetBallPrediction(600 + timeNeededToGetToBall_ms * 0.2f)`.
- Default spot: `lineDistance = 10.0f` m in front of goal when the ball is in the other half.
- In its own half the keeper stands on the bisector of the angle ball→post1 / ball→post2 (posts at ±3.7 m).
  - That line is clipped 0.7 m in front of the goal line (`pitchHalfW - 0.7f`).
  - The keeper stands `awayFromGoalOffset_m` along it from goal:
    `clamp(distance * awayFromGoalBias, 0.7, pitchHalfW)`.
  - `awayFromGoalBias = 0.3f * NormalizedClamp(fadingTeamPossessionAmount, 1.0, 1.5)`: the keeper sits higher when
    his own team has the ball.

**"Come out, brave keeper!"** (verbatim comment). Only active when `GetFadingTeamPossessionAmount() < 1.0f`, i.e. the
opponents have the ball.
1. Predict the opponent 0.32 s ahead: `oppPos = pos + movement*0.32f`.
2. Shift the ball-to-goal line's anchor toward the opponent: `oppPos*0.6+ballPos*0.4` if the opponent doesn't control
   the ball, `0.4/0.6` if he does.
3. Variable shooting threshold, `shootThreshold = 20.0f` m:
   `oppToThresholdDistance = clamp(oppToGoal - 20*NormalizedClamp(oppToGoal, 0, 40), 0, pitchHalfW)`.
   The **shooting point** is the opponent's position moved that far toward goal.
4. Find the closest teammate (not the keeper) to the shooting point, predicted 0.24 s ahead.
5. **Rule:** `if (mateToThresholdDistance > oppToThresholdDistance + 1.0f)`, so no defender will get there first,
   set `awayFromGoalBias = 1.0f` and come all the way out, minus 0.5 m.
6. **Second-attacker damping:** repeat steps 3–4 for the opponent nearest goal (`helperShootThreshold = 24.0f`).
   ```
   secondaryDistanceDiff = NormalizedClamp(mateHelperToThr - oppHelperToThr, 0, 2)
   helperVSPrimaryDistanceRatio = 0.7 * (1 - NormalizedClamp(oppHelperToThr / oppToThr, 1.0, 1.5))
   awayFromGoalBias = clamp(1 - secondaryDistanceDiff * helperVSPrimaryDistanceRatio, 0, 1)
   ```
   The keeper rushes less if an unmarked second attacker could receive a square pass. The 0.7 factor means "always
   allow some coming out despite opp mate danger".
7. Return to goal at walking pace when retreating near the line, "to allow for proper body direction".
8. A disabled block tried a time-to-ball feasibility test (`CalculateBestAchievableTarget`), with the comment "just
   rush to ball even if we probably can't make it there. this stuff doesn't work good enough (yet?)".

**Manual rush button** (`player/controller/humancontroller.cpp`, `teamAIcontroller.cpp`):
- `ApplyKeeperRush()` sets `endApplyKeeperRush_ms = now + 300`.
- While it is active, `awayFromGoalBias = 1.0f`.
- The button only works when defending (`possessionContext < 0`) and is disabled in set pieces.

**Ball bound for goal** (`CalculateIfBallIsBoundForGoal`):
- Checked only if the 4 s prediction ends behind the line and the keeper is < 32 m from the 250 ms prediction.
- A 2D line from the ball now to its 800 ms prediction is intersected with the goal line.
- On target if `|y| <= 3.7 * panic`, with the attribute-driven
  `panic = 1.02 + (1 - (defensivepositioning*0.6 + vision*0.4)) * 0.5`.
  Worse keepers treat a wider mouth as "on target", so they react to more balls.
- If the ball is bound for goal, the keeper intercepts along the trajectory.
- If the predicted ball height on reaching him is > 2.5 m, he runs back toward the line point instead.

**Claiming / going for loose balls** (`player/controller/elizacontroller.cpp`, `match.cpp`, `team.cpp`):
- The keeper runs the goalie strategy every tick. Movement is overridden by "manual" (strategy) movement unless the
  keeper is `match->GetDesignatedPossessionPlayer()`, i.e. the player judged quickest to the ball:
  `if (CastPlayer() != match->GetDesignatedPossessionPlayer()) manualMovement = true;`.
  So the keeper goes to the ball purely on time-to-ball.
- **Cross-team hysteresis:** switch the designated player only if
  `(candidateTime+10)/(designatedTime+10) < 0.85` (`match.cpp`).
- **Within-team hysteresis:** `(best+500)/(designated+500)`, halved if the candidate has possession (`team.cpp`).
- **Deflect/catch command** `_KeeperDeflectCommand` (`playercontroller.cpp`) returns early (no action) if:
  - the 400 ms ball prediction is farther than `ballDistanceOptimizeThreshold + 10`;
  - it is a deliberate back-pass from a teammate;
  - someone already holds the ball;
  - the 160 ms prediction is outside the box (`|y| > 20.05` or more than 16.4 m out).
  - When the ball is not bound for goal and `possessionAmount > 1.3`, only "pickup" deflect animations are allowed.
- **Attribute use:** the only keeper-specific stat use found in the goalie strategy is the `panic` formula. Rush
  aggressiveness is not attribute-driven.

### Cited Findings: YSoccer (Java, Sensible-Soccer-like)
Source: [ysoccer/ysoccer](https://github.com/ysoccer/ysoccer),
`java/core/src/main/java/com/ygames/ysoccer/match/PlayerStateKeeperPositioning.java`.

**Three modes:** `DEFAULT`, `COVER_SHOOTING_ANGLE`, `RECOVER_BALL`.

**Transitions:**
- DEFAULT→RECOVER_BALL if the ball is in the box (or past the goal line) **and the keeper is `nearestOfAll`** (nearest
  player of either team to the ball).
- DEFAULT→COVER_SHOOTING_ANGLE if the nearest player is an opponent, the keeper is his team's `near1`, and the ball
  has an owner.
- RECOVER_BALL falls back to DEFAULT when the ball leaves the box.

**RECOVER_BALL:** the keeper targets the ball prediction at his own `frameDistance` (frames to reach it), clamped to
the penalty area:
`tx = clamp(ball.prediction[frameDistance].x, 0, ±PENALTY_AREA_W/2)`.

**COVER_SHOOTING_ANGLE:** re-targeted every 40 frames.
```
deltaX = ball.x * (GOAL_AREA_H - 20) / |ball.y - GOAL_LINE|
tx = clamp(deltaX, ±(GOAL_AREA_W/2 - 10))
ty = clamp(|ball.y|, GOAL_LINE - (GOAL_AREA_H - 20), GOAL_LINE)
```

**DEFAULT:** every 100 frames, depth `GOAL_LINE - 8` and `x` = ball.x scaled toward a reference point 22 units behind
the goal line, capped at ±50.

**Movement:** speed `(0.25 + 0.60*(dist>4)) * speed`.

**Reaction delay from skill:**
- `reactivity = (23 - 3*getSkillKeeper())/100 * SECOND`, with `getSkillKeeper() = (value+0.5)/7`.
- A save is only attempted after `dangerTime > reactivity` consecutive danger frames.
- Danger = the predicted ball passes within the goal-area width, below 2×crossbar height, and within 15 units in front
  of the keeper.

**Claim rule:** if `ballDistance <= 8` and the ball was > 8 away last frame and `ball.z < PLAYER_H`, the keeper
gathers it. This is a pure proximity-plus-height rule, not a decision.

**Save selection:**
- Catch if `|dx| < 4` and the ball arrives within 0.6 s.
- Dives are gated to 0.25–0.7 s windows.
- Contact results come from a pixel-mask lookup (`Player.keeperCollision`: REBOUND/CATCH/DEFLECT colours).

### Cited Findings: Eat The Whistle (C, Amiga-era)
Source: [ggreco/etw](https://github.com/ggreco/etw), `etw/goalkeeper.c`, `HandleKeeper()`.

**Attributes:** each keeper has two, `Parata` (saving) and `Attenzione` (attention), each 0–9 (`include/player.h`,
`specials.c`).

**Positioning:**
- Comes from a lookup table, `portieri[SNum][Possesso][sector]`, indexed by side, whether his team has possession, and
  the ball's pitch sector.
- The keeper re-targets when the countdown `Tick < Attenzione`. A higher attention value means more frequent
  re-targeting, i.e. quicker reactions.

**Rush/smother:** triggered when:
- an opponent has the ball, or the ball is loose and slow (`pl->velocita < 10`);
- and the keeper is inside the penalty-area band.

Behaviour once triggered:
- If farther than 120 units, he runs at the ball at speed 2 ("Tuffo sui piedi", diving at the feet).
- When close, success is `Parata + difficulty + 3 > dribbler->technique`. On success the attacker falls and the keeper
  takes the ball (`PORTIERE_TUFFO_USCITA_PRENDI`); otherwise he misses (`..._MANCA`).

**High-ball pickup:** chosen by ball height (`quota`):
- < 3: pick up;
- < 6: mid-air catch;
- < 14: jump catch;
- otherwise jump and miss.
This is a crude "claim the cross" rule: success depends only on height.

### Inferences
- Common pattern: keepers decide by **time-to-ball or nearest-player tests** rather than an explicit "should I claim?"
  utility. The one place "style" appears in gfootball (`awayFromGoalBias`) is a single scalar in [0,1] that is easy to
  parameterise.
- Directly reusable for a fixed-point sim, all of which are cheap with no sqrt-heavy maths:
  - the "shooting point vs nearest mate" race with a 1 m margin;
  - the second-attacker damping;
  - the 0.85 time-ratio hysteresis;
  - the box-only hands restriction.
- Natural style parameters suggested by the code:
  - `base_depth` (gfootball 0.3 bias, YSoccer -8);
  - `rush_margin` (the +1.0 m);
  - `shoot_threshold` (20/24 m);
  - `second_threat_weight` (0.7);
  - `claim_time_ratio` (0.85);
  - `reaction_delay` (YSoccer's skill→frames);
  - `max_sweep_extent` (box, or beyond for a sweeper);
  - `smother_success = f(keeper_skill - dribbler_skill)` (ETW).

### Gaps
- Cross and corner claiming is not explicitly modelled in any engine checked. No open-source "keeper comes for
  corner" decision code was found.
- Other open-source football games were not surveyed (e.g. OpenSWOS, Tux Football, RoboCup 2D keeper agents). RoboCup
  2D (e.g. HELIOS/agent2d `bhv_goalie_*`) likely has explicit intercept-or-stay goalie logic and would be a good next
  look.

---

## 5. Game-dev write-ups and talks on keeper AI

### Takeaway
The key recent primary source is EA SEED's FC 25/26 RL goalkeeper (arXiv paper plus GDC talk). It is directly
relevant because it shows a shipped game replacing hand-written keeper *positioning*, including stepping out in 1v1s
and corner rush decisions, with a trained policy whose action is just (target position, movement intensity). Saves
and catches stay scripted.

### Cited Findings
- **GDC session** "Reinforcement Learning in 'FC26': Shipping Human-Like Goalkeepers with a Designer-First Approach"
  (EA SEED):
  - It claims a "10% improvement in ball saving rate" over the legacy AI.
  - It claims 50% faster training than standard RL.
  - It uses "over 300 'unit-test' scenarios".
  — [GDC schedule](https://schedule.gdconf.com/session/reinforcement-learning-in-fc26-shipping-human-like-goalkeepers-with-a-designer-first-approach/914241)
- **Paper, "Human-Like Goalkeeping in a Realistic Football Simulation: a Sample-Efficient RL Approach"** (arXiv
  2510.23216):
  - **Output:** "The goalkeeper positioning system outputs a target position" plus a movement intensity; three
    continuous actions.
  - **Observations:** about 110 ego-centric features. The keeper block (33) covers ball, goal and own velocity;
    5 opponents nearest goal (13 each); 4 teammates nearest goal (3 each).
  - **Reward:**
    - a sparse save term;
    - a dense term for covering the goal area;
    - penalties for noisy movement, because "the agent has infinite stamina and can exploit this to move more and
      save more shots".
  - **Algorithm:** SAC with periodic network resets, plus built-in-AI demonstrations mixed 50/50 early on.
  - **Curriculum:** 11/18/25 scenarios. These include 1v1 vs a striker, corner kicks, 2v1 and 7v7; advancing needs
    90% success.
  - **Results:**
    - 73.46% vs 65.58% save rate over 2,000 shots.
    - In the 400-game human study, goals conceded 25.25% vs 29.10%.
    - Note: the abstract's "10%" does not exactly match the tables (≈7.9 and ≈6 points).
  - **Designer control:** comes from targeted fine-tuning on failing scenarios plus a 344-test regression suite, not
    from explicit style knobs. Fine-tuning raised average scenario success from 33.0% to 55.2% but caused some
    forgetting.
  - The paper discusses whether to rush on a corner (Fig. 13) and "close the space" of a striker in 1v1s.
  — [arXiv 2510.23216v3](https://arxiv.org/html/2510.23216v3)
- The FC 26 deep dive confirms RL positioning shipped and is disabled during saves and catches. — [EA FC26 Deep Dive](https://www.ea.com/en/games/ea-sports-fc/fc-26/news/pitch-notes-fc26-gameplay-deep-dive)

### Inferences
- The architecture validated in production is:
  1. a learned or utility-based **target-position + urgency** layer (where to stand, how hard to go);
  2. a scripted **contact/save/claim** layer underneath.
- That maps onto WildPitch's D-008 (candidate actions × utility scores). A keeper "style" could be the weight vector
  of the positioning/claim utility, trainable later, with execution kept deterministic.
- EA's need for a movement-noise penalty and "smoother behaviour is more important than pure performance" warns that
  trainable keepers will exploit infinite stamina or jitter. Bake movement-cost terms into any trainable style.

### Gaps
- No GDC talk or postmortem found on hand-written (non-RL) keeper AI from FIFA, PES or Sensible Soccer. No public
  details of EA's legacy keeper decision rules for crosses.
