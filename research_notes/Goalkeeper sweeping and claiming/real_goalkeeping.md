# Real-world goalkeeping: leaving the line (claiming, 1v1s, sweeping, positioning, styles)

Scope: when and how far real keepers leave their line, gathered as input for a game AI where a keeper's
"style" is a set of trainable parameters. Every number has a source. Inferences are marked. Sources range
from FIFA Technical Study Group (TSG) analysis and an FBref-derived dataset (strong) to coaching blogs (weak).

**Headline dataset (used throughout).** This is a mirror of FBref advanced goalkeeping data for the Premier
League, published as `epl_gk_stats_2023` in the ISAR R package
([rtelmore.r-universe.dev](https://rtelmore.r-universe.dev/ISAR/data/epl_gk_stats_2023/ndjson)). The season
is not labelled. *Inference:* it is **2022-23**, because the rosters fit only that season (Neto at Bournemouth,
Kepa as Chelsea's first choice, Navas at Forest, Bazunu at Southampton, Travers). It is third-party, so check
it against fbref.com before relying on it. I computed the aggregates below myself from its 23 regular
starters (keepers with 200 or more crosses faced).

---

## Q1. Crosses and corners: how often keepers claim or punch, where from, and what decides claim vs stay

### Takeaway
Keepers stop only a small share of crosses. In the 2022-23 Premier League the pooled rate was **about 6.6%**
(613 of 9,229 crosses). Regular starters ranged from **2.2% to 12.4%**, about a 4–5× spread between the most
passive keepers (De Gea, Travers, Pickford) and the most aggressive (Emi Martínez). Coaching doctrine is
zone-based: own the 6-yard box, treat the area out to about the penalty spot as a "decision zone", stay home
for anything beyond, and claim only when sure of a clean catch, otherwise punch. Traffic, ball flight and
inswing vs outswing move the starting position and the decision.

### Cited Findings
- **FBref definition.** "Crosses Stopped %" is crosses into the penalty area that the keeper successfully
  stopped (claimed or punched) divided by crosses faced. It appears next to the sweeper stats in the advanced
  GK table. — [FBref Blog](https://fbref.com/fb-blog/?p=32)
- **EPL 2022-23, per keeper (Stop% | crosses faced):**
  - Highest: Emi Martínez 12.4% (60/483), David Raya 8.9% (53/598), Nick Pope 8.3% (34/411),
    José Sá 8.0% (43/540), Meslier, Bazunu and Iversen 7.9%.
  - Middle: Leno 7.5%, Robert Sánchez 7.4%, Neto 6.9%, Henderson 6.9%, Ederson 6.6%, Guaita 6.3%, Lloris 6.2%,
    Alisson 5.8%, Ramsdale 5.8%, Fabiański 5.7%, Danny Ward 5.6%.
  - Lowest: Navas 4.7%, Kepa 4.5%, Pickford 3.9%, **De Gea 2.9% (15/526)**, Fraser Forster 2.6%,
    Travers 2.2% (5/229).
  - Source: [ISAR/FBref mirror](https://rtelmore.r-universe.dev/ISAR/data/epl_gk_stats_2023/ndjson)
- **Computed aggregates (23 regular starters, same data):** pooled stop rate 6.64%, median 6.6%,
  mean 6.5%. A regular starter faces a median of **about 410 crosses a season**, roughly 11 a match.
  — [ISAR/FBref mirror](https://rtelmore.r-universe.dev/ISAR/data/epl_gk_stats_2023/ndjson) (my calculation)
- **De Gea in other seasons.** He stopped 3.2% of crosses, the 3rd percentile among big-5-league keepers per
  FBref (fan-site citation, 2021-22 era). A later figure put him at 2.9%, the second lowest in the PL.
  Manchester United ranked 20th in the PL for high claims, with 3 in one season. — [United in Focus](https://www.unitedinfocus.com/news/david-de-geas-biggest-weakness-sees-manchester-united-rank-20th-in-the-league/); [United in Focus (Ten Hag)](https://www.unitedinfocus.com/news/de-gea-has-cut-out-same-number-of-crosses-under-ten-hag-as-whole-of-2021-22-season/) (fan sites; the figures say they come from FBref and the PL)
- **De Gea, a counterpoint.** He stopped 8 crosses in the first 14 games of 2022-23 under Ten Hag, the same
  number as in all 38 games of 2021-22. A keeper's claim rate is partly coached and system-driven. — [United in Focus](https://www.unitedinfocus.com/news/de-gea-has-cut-out-same-number-of-crosses-under-ten-hag-as-whole-of-2021-22-season/)
- **Claim aggressiveness adjusted for difficulty (StatsBomb/Hudl CCAA%, big-5, 2023-24):**
  - Method: every pass into the box gets an **xClaim** probability from its start location, end location,
    height and similar factors. CCAA% is actual claim attempts versus the attempts xClaim expects.
  - Most aggressive: **Andriy Lunin (Real Madrid), +7%**, with 32 attempts and 30 successes (94%), about 2 per 90.
  - Least aggressive: **Guillaume Restes (Toulouse, 19)**, about 0.5 attempts per 90 and 7/15 successes (47%).
  - Source: [Hudl StatsBomb: Europe's goalkeepers in 2023-24](https://www.hudl.com/blog/europes-football-goalkeepers-in-2023-24)
- **A different cross metric.** An academic Total Goalkeeper Performance metric uses cross-stopping =
  (claims + 0.5 × punches) / total crosses. It reports an **EPL 2023-24 league average of 0.83** (Pope 0.98,
  Trafford 0.95). The denominator is evidently "crosses the keeper engaged", not all crosses faced, so this
  is **not comparable** with FBref's roughly 6–7%. — [Marcolongo & Myers, The Sport Journal](https://thesportjournal.org/article/total-goalkeeper-performance-tgp-a-comprehensive-metric-for-evaluating-modern-soccer-goalkeepers/)
- **Success rate on aerial balls (corners into the box, FIFA U-17 Women's World Cup):**
  - Aerial control completion was 70.5% in 2024, against 64.3% in 2022.
  - Under direct pressure it was 70.5% in 2024, against 57.1% in 2022.
  - Technique mix in 2024 against 2022: punching +7.1 points, claiming +5.5, tipping −12.6.
  - Source: [FIFA Training Centre, U17 WWC 2024 dealing with crosses](https://www.fifatrainingcentre.com/en/game/tournaments/fu17wwcfu17wwc-24/2024/goalkeeping-dealing-with-crosses.php)
- **Claim vs punch doctrine.** Claim only when certain of a secure catch, especially under pressure, and
  otherwise punch. The decision should weigh match time and score. Read the trajectory for the highest contact
  point and delay the jump on looping balls. Use a two-handed punch when runners are arriving at the back
  post. — [FIFA Training Centre (U17 WWC 2024)](https://www.fifatrainingcentre.com/en/game/tournaments/fu17wwcfu17wwc-24/2024/goalkeeping-dealing-with-crosses.php)
- **Starting position at corners (FIFA TSG, U-20 WC 2025):**
  - The starting position does not change with the defensive setup. It depends only on the delivery: closer
    to the goal line for an **inswinger**, a little further out for an **outswinger**.
  - The keeper keeps an open body shape to see both the ball and the runners.
  - Keepers are "very assertive" in the first phase on balls into the six-yard-box space. They come out more
    "when it is feasible", because only a certain area allows a realistic first contact.
  - A tall attacker beside the keeper blocks the view.
  - Source: [FIFA Training Centre, GK considerations when defending corners](https://www.fifatrainingcentre.com/en/game/tournaments/fu20wc/2025/goalkeeper-considerations-when-defending-corners.php)
- **Marking scheme changes how often the keeper gets first contact (U-20 WC 2025 against 2023):** +7% with
  player marking, −4% with hybrid, +2% with zonal. Under hybrid, zonal players protect the front of the goal
  area and take balls the keeper might otherwise claim. — [FIFA Training Centre](https://www.fifatrainingcentre.com/en/game/tournaments/fu20wc/2025/goalkeeper-considerations-when-defending-corners.php)
- **Coaching zone model (drill level).** A "second six-yard box" is drawn outside the real one:
  - zone 1 (the 6-yard box) is the catching zone;
  - zone 2 (the ring out to about 12 yards, near the penalty spot) is the decision zone;
  - zone 3 (beyond) means stay on the line.
  The keeper comes if they can reach the ball before attackers and stays when several attackers crowd them.
  A crowded box or a near-post position pushes towards a punch. — [Soccer Coach Weekly, "the second six yards"](https://www.soccercoachweekly.net/practice-plans/smart-sessions-advanced-skills/the-second-six-yards) (drill-level source, weak)
- **Corner context.** In elite play, 26.0% of corners led to a shot, 9.8% to a shot on target and 2.2% to a
  goal (2015 review). The 2018 World Cup gave 1.6–3.2% goals per corner. — [Arda Suárez 2015 (UDC)](https://ruc.udc.es/dspace/bitstream/handle/2183/36164/Arda_Suarez_Antonio_2015_Analysis_Corner_Kick_Success_Elite_Football.pdf?sequence=3)

### Inferences
- *Inference:* A sensible style parameter is **claim aggressiveness**: a multiplier on the claim threshold,
  set so the share of crosses the AI stops lands in about **2–13%** (median about 6.5%). Attempt success rates
  run from about 47% for a passive youngster to about 94% for an aggressive keeper (Lunin). Aggressive keepers
  therefore attempt more and also succeed more often. They are not simply riskier.
- *Inference:* A workable decision rule from the doctrine: go if the predicted landing point is inside the
  6-yard box, or inside the "decision ring" out to about the penalty spot **and** the keeper's time-to-ball is
  shorter than the nearest attacker's by a margin, with the margin raised for each attacker within about 2 m
  of the landing point. Otherwise hold on the line. Catch if no attacker is within reach; otherwise punch.
- *Inference:* For the corner starting depth, put the keeper about 1 m off the line for inswingers and
  roughly 1–2 m further out for outswingers. FIFA gives the direction of the shift but not the distance.

### Gaps
- No source gave a measured claim-zone distribution (share of claims inside the 6-yard box, to the penalty
  spot, or beyond). The zone model is coaching doctrine, not data.
- No measured corner starting depth in metres, and no flight-time threshold (seconds) at which keepers commit.
- No public FBref league average was found directly. The 6.6% is my calculation from the mirror.
- The 2022-23 Stop% is missing for Neuer and Ter Stegen (they play outside the EPL).

---

## Q2. 1-on-1s: rush vs hold, set position, blocking technique, success rates

### Takeaway
Doctrine is **close the distance fast while the striker's ball is "loose", then stop and set before the
shot**. Advance when the attacker takes the final touch before shooting, or a heavy touch, not earlier. If the
attacker can still take another touch, wait. Set on about the 6-yard line with weight forward, then
spread-block (X-block) at close range. Keepers lose most 1v1s: FIFA measured a **save rate of about 31–35%**
(U-20 Women's World Cups).

### Cited Findings
- **Volume and success (FIFA U-20 WWC):**
  - 1.0 1v1s per 60 minutes of effective playing time in 2024, against 0.9 in 2022.
  - **Save rate on 1v1s: 34.7% in 2024**, against 30.6% in 2022.
  - Source: [FIFA Training Centre, U20 WWC 2024 defending 1v1s](https://fifatrainingcentre.com/en/game/tournaments/fu20wwc/2024/goalkeeping-defending-1v1s.php)
- **Timing doctrine (same source):**
  - The keeper commits once defenders can no longer intervene.
  - The keeper advances **when the attacker takes the final touch before opening up to shoot**. If the
    attacker can still take another touch, the situation is harder to read and the keeper can wait.
  - In one example the keeper held her set position until the striker entered the box.
  - Source: [FIFA Training Centre](https://fifatrainingcentre.com/en/game/tournaments/fu20wwc/2024/goalkeeping-defending-1v1s.php)
- **Set position and distance (same source):**
  - Set position on the **six-yard line, bodyweight forward**.
  - Get as close to the attacker as possible, because being closer makes the block bigger.
  - About **5 m from the shooter is "a little bit far for an X-block"**, which implies blocks are made from
    under about 5 m.
  - Shade towards the side the attack comes from.
  - Source: [FIFA Training Centre](https://fifatrainingcentre.com/en/game/tournaments/fu20wwc/2024/goalkeeping-defending-1v1s.php)
- **Narrow the angle, then slow down.** Sprint to narrow the angle, then switch to short balanced steps on
  approach, and stay set when the shot comes. Don't leave too early; force the attacker to make the first
  move. — [Dick's Sporting Goods ProTips](https://www.dickssportinggoods.com/protips/sports-and-activities/soccer/soccer-goalkeeper-tips-for-coming-off-your-line.html) (weak source, consistent with FIFA)
- **Heavy touch as the trigger.** A heavy touch that sends the ball further than the attacker intended is the
  classic cue to come. Coming off the line is the keeper's decision alone. — [Dick's ProTips](https://www.dickssportinggoods.com/protips/sports-and-activities/soccer/soccer-goalkeeper-tips-for-coming-off-your-line.html); [Kasper Schmeichel, FourFourTwo](https://www.fourfourtwo.com/performance/skills/kasper-schmeichel-how-charge-your-line)
- **Feinting.** A keeper who leaves the final decision too late can be beaten. A keeper can fake a low posture
  to invite the lob, then stand up and block. — [FIFA Training Centre, defending the goal or the space](https://www.fifatrainingcentre.com/en/practice/elite-sessions/goalkeeper/defending_the_goal_or_the_space.php) (from search snippet)
- **Striker's view.** For the attacker, hesitating and rushing are the two worst options, so the keeper wants
  to induce one of them. — [Nicky Maynard, FourFourTwo](https://www.fourfourtwo.com/performance/skills/nicky-maynard-fine-tune-your-finishing)
- **Spread block at close range.** When there is no time to react, spread the body to cover as much goal as
  possible. — [Skool GK community, "One vs one blocks"](https://www.skool.com/goalkeeper/one-vs-one-blocks?p=25ac71d4) (weak)
- **Bisector and depth decide close-range outcomes.** A 2025 notational study of top European leagues finds
  keeper effectiveness depends largely on position along the shot's angle bisector and on depth. Shots near
  the posts, where deviation from the bisector is largest, favour attackers. — [MDPI Applied Sciences 15(11):6002 (2025)](https://www.mdpi.com/2076-3417/15/11/6002) (from search snippet; the full text returned 403)

### Inferences
- *Inference:* Suggested trainable 1v1 parameters:
  - **rush trigger**: commit when ball-to-attacker separation exceeds a threshold, i.e. a heavy touch (the
    loose-ball moment);
  - **set distance**: where the keeper stops and sets, about at the 6-yard line (about 5.5 m) by default;
    aggressive styles set closer to the shooter;
  - **block range**: spread or X-block only when within about 3–5 m;
  - **patience**: delay before reacting to feints.
- *Inference:* Calibrate the AI to save roughly **30–35% of genuine 1v1s**. Big-chance save rates in senior
  men's football are probably in the same band, but I found no source for that.

### Gaps
- No academic 1v1 dataset (e.g. Lopes et al.) was retrievable. Senior men's 1v1 or big-chance save rates by
  keeper were not found.
- No quantitative split of "rush early vs hold" outcomes.

---

## Q3. Sweeping behind the defensive line

### Takeaway
FBref's **defensive actions outside the penalty area per 90 (#OPA/90)** for EPL regular starters had a
**median of about 1.2** in 2022-23. Values ran from about 0.4 (Travers) and 0.5 (Navas, Sánchez) up to
**about 2.4 (Alisson)**. **Average distance of those actions** had a median of about 15 yards from goal,
ranging from about 9 to 20. Elite sweepers (Alisson, Pope, Martínez, Neuer) sit at about 2 per 90 and
18–21 yards. Ederson is a **low-volume, mid-distance** sweeper (about 0.9–1.0 per 90, about 16 yards),
because City's possession gives him few through balls to sweep. Sweeping is driven by the team's line height.

### Cited Findings
- **EPL 2022-23 (#OPA/90 | AvgDist in yards):**
  - High sweepers: **Alisson 2.41 | 19.8**, Martínez 2.09 | 16.6, Pope 2.04 | 18.2, Meslier 1.94 | 15.8,
    Kepa 1.82 | 16.9, Danny Ward 1.62 | 15.9.
  - Middle: Henderson 1.50 | 15.6, Bazunu 1.50 | 15.1, Raya 1.42 | 15.7, Pickford 1.41 | 16.2,
    Leno 1.28 | 14.9, Lloris 1.18 | 13.7, Ramsdale 1.13 | 16.1.
  - Low: **Ederson 0.94 | 15.7**, Neto 0.94 | 12.1, Guaita 0.96 | 13.1, **De Gea 0.84 | 14.8**, Sá 0.78 | 12.6,
    Fabiański 0.72 | 13.0, Sánchez 0.57 | 12.3, Navas 0.53 | 9.0, Travers 0.43 | 10.5.
  - Source: [ISAR/FBref mirror](https://rtelmore.r-universe.dev/ISAR/data/epl_gk_stats_2023/ndjson)
- **Computed aggregates (23 starters):** #OPA/90 median 1.18 (mean 1.24). AvgDist median 15.1 yards
  (mean 14.5). — same source (my calculation)
- **Same season across the big 5 ("Top 20 Sweeper Keepers 2022-23", AvgDist yards | OPA/90):**
  - Pope 18.0 | 1.93, Alisson 19.3 | 2.09, Martínez 16.5 | 1.94, Milinković-Savić 17.0 | 1.94,
    Maignan 18.2 | 1.61, Unai Simón 18.4 | 1.36, Kobel 16.7 | 1.38, Courtois 15.1 | 1.27,
    Sommer (Bayern) 15.8 | 1.35, Ederson 16.2 | 1.00.
  - The site counts a keeper as a sweeper if they make **more than 1.1 OPA/90 or have an AvgDist over
    15 yards**. The "or" exists for possession-team keepers like Ederson.
  - Its figures differ slightly from the EPL-only mirror, e.g. Alisson 2.09 here against 2.41 (different
    competitions or cut-off date).
  - Source: [The Mastermind Site](https://themastermindsite.com/2023/05/09/top-20-sweeper-keepers-2022-23/)
- **EPL 2023-24 league average DAOP/90 = 1.29** (Pope 1.87, Trafford 1.54). This agrees with the 1.18–1.24
  computed above. — [Marcolongo & Myers, The Sport Journal](https://thesportjournal.org/article/total-goalkeeper-performance-tgp-a-comprehensive-metric-for-evaluating-modern-soccer-goalkeepers/)
- **Neuer:**
  - 2024-25 Bundesliga: **2.08 defensive actions outside the box per 90**, at an average of **20.6 yards**
    from goal. — [Sportmonks](https://sportmonks.com/blogs/how-can-goalkeeper-statistics-determine-match-outcomes)
  - 2018–2021: Neuer about 1.4 per game against Buffon's 0.7. — [Bruin Sports Analytics](https://www.bruinsportsanalytics.com/post/neuer_role_no1)
- **Big 5, 2023-24 (Hudl StatsBomb "Goalkeeper Aggressive Distance", actions outside the box only):**
  - Manuel Riemann (Bochum) came furthest off his line of any big-5 keeper and made the most
    sweeps/interceptions/recoveries outside the box, **2.4 per 90**.
  - About half of Bundesliga keepers sweep higher than Ligue 1's most aggressive sweeper (Brice Samba), so the
    league's style matters.
  - Source: [Hudl StatsBomb](https://www.hudl.com/blog/europes-football-goalkeepers-in-2023-24)
- **Opta "accurate keeper sweepings":**
  - Dean Henderson made **1.23 per 90 in 2020-21**, the highest of any regular PL keeper.
  - In 337 PL appearances for Manchester United, **De Gea made an accurate sweeping in only 3 games**.
  - Source: [Sky Sports](https://www.skysports.com/football/news/12040/12272977/dean-henderson-over-david-de-gea-manchester-united-goalkeepers-sweeping-might-give-him-the-edge)
- **Sweeping and line height (FIFA TSG, 2022 World Cup, open play):**
  - Average keeper distance from own goal line: **13.1 m in 2022, against 11.8 m in 2018**.
  - Average keeper-to-defensive-line gap: **20.4 m, against 21.4 m**.
  - With possession in the final third, keepers stood 3.6–3.8 m higher than in 2018. The highest were Unai
    Simón, Mathew Ryan and **Neuer**; the deepest were Beiranvand, Navas and Dahmen.
  - When losing: 14.2 m from the line against 12.8 m.
  - Source: [FIFA Training Centre, WC2022 GK height and connection with the defensive line](https://www.fifatrainingcentre.com/en/fwc2022/technical-and-tactical-analysis/goalkeeper-height-and-connection-with-the-defensive-line.php)

### Inferences
- *Inference:* Two separate parameters are needed: **sweep range** (how far the keeper will go, measured by
  AvgDist of about 9–21 yards) and **sweep willingness** (how readily they commit, measured by OPA/90 of about
  0.4–2.4). Ederson shows that range and volume come apart: he goes far but rarely, because his team concedes
  few through balls.
- *Inference:* The keeper's resting depth should follow the defensive line, keeping roughly a constant gap of
  about 20 m. A keeper with a high line therefore starts higher and sweeps more often without any change in
  "style".

### Gaps
- No verified FBref numbers for Ter Stegen or Ederson in the 2018-21 peak sweeper seasons. Some web pages
  (footballkit.lazada) give conflicting, unreliable figures and were excluded.
- No public success rate for sweeps (e.g. share of sweeps that end in a goal conceded or a foul).

---

## Q4. General positioning: depth off the line against ball position, and the angle bisector

### Takeaway
The keeper stands on the bisector of the angle formed by the ball and the two posts, and stands deeper the
closer the ball is.
- Ball in the opponent's half: about **13–14 m off the line** on average in open play, about **20 m behind the
  defensive line** (2022 World Cup); up to about 8 m for proactive keepers in particular phases.
- Ball in the defensive third in front of the line: around the **edge of the 6-yard box, about 5 m**.
- Shots from 25–26 m: close to the line, adjusting while the ball travels.

### Cited Findings
- **Open-play averages and examples (FIFA TSG, 2022 World Cup):**
  - Average 13.1 m from the goal line and 20.4 m from the defensive line in open play.
  - Moment-specific examples:
    - Pickford: about **8 m** off his line;
    - Emi Martínez: **7 m** off his line and 20 m from his defence at his last-minute save against France;
    - Lloris: **1 m** off his line and 11 m from his defence (deep block);
    - Livaković: 2 m off his line and 21 m from his defence;
    - Bounou: 11–12 m off his line and 18 m from his defence.
  - Source: [FIFA Training Centre, WC2022](https://www.fifatrainingcentre.com/en/fwc2022/technical-and-tactical-analysis/goalkeeper-height-and-connection-with-the-defensive-line.php)
- **Ball in the defensive third (FIFA, Monterrey, Club World Cup context):**
  - With the ball still in front of the defence, the line holds at the edge of the penalty area (16 m) and
    the keeper stands at the **edge of the six-yard box**.
  - Andrada (Monterrey) averaged **4.8 m** from his goal line while Monterrey's line averaged **17.4 m**,
    a gap of about 12.6 m.
  - When the ball goes beyond the 16 m line in wide areas, defenders drop into the box.
  - Source: [FIFA Training Centre, GK and defensive line distances in the final third](https://www.fifatrainingcentre.com/en/game/individual-qualities/goalkeeping/goalkeeper-and-defensive-line-distances-when-defending-in-the-final-third.php)
- **Long-range shots.** Keepers facing shots from **25–26 m** start close to the goal line and adjust their
  position while the ball travels. — [FIFA Training Centre, U20 WWC 2024](https://fifatrainingcentre.com/en/game/tournaments/fu20wwc/2024/post-6.php) (search snippet)
- **Bisector geometry.** The optimal point is on the bisector of the angle formed by the shooter and the two
  posts, so the keeper is equidistant from both sides of the shot cone. Stepping off the line along the
  bisector shrinks the area that must be covered. — [Barańska & Eckes, ejournals.eu](https://ejournals.eu/pliki_artykulu_czasopisma/pelny_tekst/ac1024df-c6ab-44fb-af2b-61f58325dbb5/pobierz)
- **Near-post shading.** Analysis of StatsBomb freeze-frames measures positioning error as the difference
  between the two angles to the posts. It suggests a slight near-post shift from the pure bisector.
  — [znstrider, "Analysing the Importance of Shot Angles"](https://znstrider.github.io/2018-11-08-Analysing-the-Importance-of-Shot-Angles)
- **Three options when the line is threatened:** come off the line, hold the line, or support a defender.
  — [FIFA Training Centre, WWC 2023 defending the space](https://www.fifatrainingcentre.com/en/game/tournaments/fifa-womens-world-cup/2023/post-tournament-analysis/defending-the-space.php)
- **"Defend the space or defend the goal."** The choice depends on reading the spacing between defenders and
  attackers. — [FIFA Training Centre, U20 WC 2023](https://fifatrainingcentre.com/en/game/tournaments/2023-u20-fwc/goalkeeping-defending-the-zone.php)

### Inferences
- *Inference:* A workable depth curve:
  - depth = clamp(defensive line depth − gap, minimum depth, maximum depth);
  - gap of about 12–13 m when the ball is in the defensive third (the Monterrey case) and about 20 m when
    play is further up the pitch (the World Cup averages);
  - minimum about 1 m once a shot or cross is imminent, or the ball is inside about 25 m;
  - maximum about 14 m, raised for sweeper styles (the World Cup "losing" average was 14.2 m).
  Lateral position is the bisector point at that depth, shaded slightly to the near post.

### Gaps
- No continuous empirical curve (depth against ball x/y) was found. The anchors above are discrete examples.

---

## Q5. Style dimensions and the measurable parameters that separate them

### Takeaway
Analysts separate keepers on four measurable axes:
1. **Shot-stopping**: post-shot expected goals minus goals allowed (PSxG−GA), or goals saved above expected.
2. **Cross claiming**: FBref Stop%, or StatsBomb CCAA% / xClaim.
3. **Sweeping**: FBref #OPA/90 and AvgDist, Opta sweepings, or StatsBomb aggressive distance.
4. **Distribution**: passes under pressure against xPass, and line-breaking passes.

The archetypes are:
- **Line keeper**: De Gea at United, low on claiming (about 3%) and sweeping (about 0.8 per 90, 3 career games
  with an accurate sweep), relying on shot-stopping.
- **Sweeper keeper**: Alisson, Neuer, Pope, about 2 per 90 at 18–21 yards.
- **Possession keeper**: Ederson, with low sweep volume but high distribution value.
- **Aggressive claimer**: Emi Martínez (12.4%), Lunin (+7% CCAA).

### Cited Findings
- **Shot-stopping spread.**
  - Within one league and season, the best and worst keepers typically differ by **10–20 goals**.
  - Big 5, 2023-24 leaders: Donnarumma +12.9 goals saved above expected, Di Gregorio +11.9, Onana +11.8.
    Donnarumma conceded 16% of the shots he faced against 30% expected.
  - Worst: Pau López at −6, with a 71% save rate against 77% expected.
  - Source: [Hudl StatsBomb](https://www.hudl.com/blog/europes-football-goalkeepers-in-2023-24)
- **Distribution:** pass completion under pressure against expected, e.g. Verbruggen 86% against 81%
  expected, Steele 76% against 76%. — [Hudl StatsBomb](https://www.hudl.com/blog/europes-football-goalkeepers-in-2023-24)
- **TGP composite metric:** combines shot-stopping (PSxG−GA/90), cross-stopping, sweeping (DAOP/90) and
  distribution. — [Marcolongo & Myers](https://thesportjournal.org/article/total-goalkeeper-performance-tgp-a-comprehensive-metric-for-evaluating-modern-soccer-goalkeepers/)
- **Sweeper qualification threshold:** more than 1.1 OPA/90 **or** AvgDist over 15 yards.
  — [The Mastermind Site](https://themastermindsite.com/2023/05/09/top-20-sweeper-keepers-2022-23/)
- **The two axes are largely independent (EPL 2022-23).**
  - Alisson is the top sweeper (2.41 per 90) but only mid-table on crosses (5.8%).
  - Martínez is high on both (2.09 per 90, 12.4%).
  - De Gea is low on both (0.84 per 90, 2.9%).
  - Pickford sweeps mid-table (1.41) but claims little (3.9%).
  - Source: [ISAR/FBref mirror](https://rtelmore.r-universe.dev/ISAR/data/epl_gk_stats_2023/ndjson)

### Inferences
- *Inference:* Suggested trainable style vector, with real-world ranges for each field:

  | Parameter | Real-world range | Reference keepers |
  |---|---|---|
  | `claim_aggr` | crosses stopped about 2–13% | De Gea / Travers low, Martínez high |
  | `sweep_range` | AvgDist about 9–21 yards | |
  | `sweep_willing` | about 0.4–2.4 OPA/90 | |
  | `rest_depth` | about 1–14 m | tied to line height |
  | `rush_trigger` | 1v1 commit threshold on attacker touch / ball separation | |
  | `set_distance` | 1v1 set point | about the 6-yard line |
  | `punch_bias` | catch vs punch under traffic | |
  | `shot_reflex` | the line-keeper compensating strength | |

- *Inference:* These axes should be independent rather than one "aggression" knob, because the data shows the
  claiming and sweeping rankings do not line up.
- *Inference:* De Gea's profile is extremely low on crosses (2.9%) and sweeping (0.84 per 90, AvgDist 14.8).
  Neuer and Alisson are at about 2.1–2.4 per 90 and 19.8–20.6 yards.

### Gaps
- Ter Stegen's figures and Neuer's peak-era (2013–2016) FBref numbers were not retrieved. FBref advanced GK
  data only begins in 2017-18.
- No source formally clusters keepers into archetypes. The four labels are common analyst shorthand, not
  outputs of a model.
