/* D-064: AI-taken corners (corner_ai.c). AI vs AI 7v7 matches (WP_STATS mirrored, rules on, both keepers Balanced,
 * gk_audit's setup: everyone but the man on the ball nudged +-0.5 m after every reset), fixed seeds:
 *  1. variety - the deliveries (tests/gk_metrics.h corner zones) spread over at least 3 zones with >= 10% each; none
 *     over 45%; the keeper's six-yard area <= 20% (was 75% at CP0.7: the man nearest goal);
 *  2. the corner goal rate (a goal within 5 s) over >= 120 corners stays under 16% (HEAD before D-064: 24% on this
 *     harness; the 720-match figure is in DECISIONS D-064) and the attackers win a contested share of first touches
 *     (15-60% of corner crosses into the box);
 *  3. arriving runs - on the tick each AI corner is struck at least one of its box runners is already moving at
 *     > 2 m/s (they go on the taker's cue, not when the ball lands);
 *  4. 5v5: AI corners are still taken (two runners: SPOT, FAR) and reach the box or a team-mate. */
#include <stdio.h>
#include <stdlib.h>
#include "test_util.h"
#include "sim_test_helpers.h"
#include "gk_metrics.h"
#include "sim/brain_internal.h"

static SimState s;

static void match(int m, int seven, GkStats *a, int *struck, int *moving) {
    WpMatchConfig cfg = seven ? sim_config_7v7() : sim_config_5v5();
    cfg.stats_mode = WP_STATS_MIRRORED;
    cfg.rules = 3;
    cfg.seed = (uint64_t)(m + 1);
    sim_init(&s, &cfg);
    for (int k = 0; k < WP_MAX_SEATS; k++) s.seat_player[k] = -1;
    s.kickoff_team = (uint8_t)(m & 1);
    s.ball.pos = fv2_make(FX_INT((m % 5) - 2), FX_INT((m % 3) - 1));
    WpInput in; memset(&in, 0, sizeof in);
    WpRng hr; wp_rng_seed(&hr, (uint64_t)(1000 + m), 7);
    GkTrack gt; gk_reset(&gt, &s);
    for (long t = 0; t < 60L * 60 * 5; t++) {
        int tk = s.restart_kind == WP_RS_CORNER ? s.restart_taker : -1;
        int was = tk >= 0 && s.players[tk].action != WP_ACT_KICK;
        sim_step(&s, &in);
        if (was && s.players[tk].action == WP_ACT_KICK) {   /* he strikes it: are his runners running? */
            int any = 0;
            for (int j = 0; j < 2 * s.n_per_side; j++)
                if (s.players[j].team == s.players[tk].team && s.players[j].ai_act == AI_CK_RUN &&
                    fv2_len(s.players[j].vel) > FX(2.0)) any = 1;
            (*struck)++;
            *moving += any;
        }
        if (s.events & WP_EV_RESET)
            for (int i = 0; i < 2 * s.n_per_side; i++) {
                fx dx = (fx)wp_rng_range(&hr, (uint32_t)FX(1.0)) - FX(0.5);
                fx dy = (fx)wp_rng_range(&hr, (uint32_t)FX(1.0)) - FX(0.5);
                if (i != s.ball.owner) s.players[i].pos = fv2_add(s.players[i].pos, fv2_make(dx, dy));
            }
        gk_update(a, &gt, &s);
    }
}

int main(void) {
    static GkStats a;
    int struck = 0, moving = 0;
    for (int m = 0; m < 96; m++) match(m, 1, &a, &struck, &moving);
    long n = a.corners;
    printf("7v7: %ld corners, goals %ld (%.1f%%); zones:", n, a.corner_goals, gk_pct(a.corner_goals, n));
    int big = 0, over = 0;
    for (int z = 0; z < 6; z++) {
        printf(" %s %.1f%%", GK_Z_NAME[z], gk_pct(a.ck_zone[z], n));
        if (a.ck_zone[z] * 10 >= n) big++;
        if (a.ck_zone[z] * 100 > n * 45) over++;
    }
    long cc = a.cross_corner[0] + a.cross_corner[1];
    long cr = a.cross[0] + a.cross[1], att = a.cross_att[0] + a.cross_att[1];
    printf("\ncrosses into the box %ld: attackers first %ld (%.1f%%), corners %ld; runners moving at the strike %d / %d\n",
           cr, att, gk_pct(att, cr), cc, moving, struck);
    CHECKF(n >= 120, "only %ld corners", n);
    CHECKF(big >= 3 && !over, "delivery mix: %d zones >= 10%%, %d over 45%%", big, over);
    CHECKF(a.ck_zone[GK_Z_SIX] * 5 <= n, "six-yard deliveries %ld of %ld", a.ck_zone[GK_Z_SIX], n);
    CHECKF(a.corner_goals * 100 < n * 16, "corner goals %ld of %ld", a.corner_goals, n);
    CHECKF(att * 100 >= cr * 15 && att * 100 <= cr * 60, "attackers first %ld of %ld", att, cr);
    CHECKF(struck > 0 && moving * 10 >= struck * 8, "runners moving at the strike %d / %d", moving, struck);
    /* 4. 5v5 */
    static GkStats b;
    int s5 = 0, m5 = 0;
    for (int m = 0; m < 24; m++) match(m, 0, &b, &s5, &m5);
    long lofted = b.corners - b.ck_zone[GK_Z_SHORT];
    printf("5v5: %ld corners (lofted into the box %ld, short %ld), goals %ld; runners moving %d / %d\n", b.corners, lofted,
           b.ck_zone[GK_Z_SHORT], b.corner_goals, m5, s5);
    CHECKF(b.corners >= 10 && lofted * 2 >= b.corners, "5v5 corners %ld, lofted %ld", b.corners, lofted);
    return TEST_DONE();
}
