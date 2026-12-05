/* CP1.0, the Phase 1 gate proxy (ROADMAP: "after a week of a pressing drill, testers see the squad press differently,
 * untold"). The real pipeline: train the pressing drill (Midfield / Normal, 300 reps, every outfielder), then play
 * AI-vs-AI 7v7 matches (MIRRORED stats: only the tendencies differ, 3 min, rules on, kick-off alternating):
 *   A: the trained squad as team 0 vs an untrained twin;  B: the same with the sides swapped (cancels side bias);
 *   C: untrained vs untrained (mirror fairness).
 * Pass: over A + B the trained side starts clearly more presses in the opponent's half and has more men pressing there
 * than its twin; in C the two sides stay within the noise floor (24-match runs of C on 5 seed blocks: +-13% on presses
 * high, measured with tools/playtest/press_audit.c; 36 matches here). Metrics: tests/press_metrics.h. */
#include <stdio.h>
#include <string.h>
#include "test_util.h"
#include "press_metrics.h"
#include "train/train.h"

static WpTrain T;
#define MATCHES 36

/* matches with team `trained` (0/1, or -1: nobody) given the bytes; returns the stats */
static void play(int trained, const uint8_t tend[WP_MAX_PER_SIDE][WP_TEND_N], PressStats *out) {
    static SimState s;
    memset(out, 0, sizeof *out);
    for (int m = 0; m < MATCHES; m++) {
        WpMatchConfig cfg = sim_config_7v7();
        cfg.stats_mode = WP_STATS_MIRRORED;
        cfg.half_ticks = 0;
        cfg.seed = (uint64_t)(m + 1);
        if (trained >= 0) {
            cfg.squad_on[trained] = 1;                    /* tendencies only: the stats stay the mirrored pair */
            memcpy(cfg.squad_tend[trained], tend, sizeof cfg.squad_tend[trained]);
        }
        sim_init(&s, &cfg);
        for (int k = 0; k < WP_MAX_SEATS; k++) s.seat_player[k] = -1;
        s.kickoff_team = (uint8_t)(m & 1);
        sim_kickoff_setpiece(&s);
        WpInput in;
        memset(&in, 0, sizeof in);
        PressTrack pt;
        press_reset(&pt);
        for (long t = 0; t < 60L * 60 * 3; t++) { sim_step(&s, &in); press_update(out, &pt, &s); }
    }
}

static double per_min(long v, const PressStats *a) { return (double)v * 3600.0 / (double)a->ticks; }

int main(void) {
    /* train */
    WpDrill d;
    drill_default(&d, WP_DRILL_PRESSING);
    d.knob[0] = 1; d.knob[1] = 1;                          /* they build from midfield, normal passing */
    WpMatchConfig c = sim_config_7v7();
    c.squad_on[0] = 1; c.squad_stats_on[0] = 1;
    wp_squad_default(c.squad_stats[0], c.squad_tend[0]);
    wp_train_begin(&T, &d, &c, 300, 2);                   /* (seeds 1-6: height 44-86, bite 31-99; D-070) */
    while (!wp_train_run(&T, 6000)) {}
    static uint8_t tend[WP_MAX_PER_SIDE][WP_TEND_N];
    wp_train_result(&T, tend);
    printf("pressing drill (300 reps): press height %d, press bite %d (every outfielder)\n",
           tend[1][WP_TEND_PRESS_HEIGHT], tend[1][WP_TEND_PRESS_BITE]);
    for (int m = 0; m < T.n_tr; m++) printf("  %s\n", T.res[m].why);
    CHECK(tend[1][WP_TEND_PRESS_HEIGHT] > 60 || tend[1][WP_TEND_PRESS_BITE] > 60);

    /* play */
    static PressStats A, B, C;
    play(0, tend, &A);
    play(1, tend, &B);
    play(-1, tend, &C);
    long tr_hi = A.press_starts_high[0] + B.press_starts_high[1], tw_hi = A.press_starts_high[1] + B.press_starts_high[0];
    long tr_all = A.press_starts[0] + B.press_starts[1], tw_all = A.press_starts[1] + B.press_starts[0];
    long tr_men = A.press_ticks_high[0] + B.press_ticks_high[1], tw_men = A.press_ticks_high[1] + B.press_ticks_high[0];
    long tr_reg = A.regains_high[0] + B.regains_high[1], tw_reg = A.regains_high[1] + B.regains_high[0];
    double r_hi = (double)tr_hi / (double)tw_hi, r_all = (double)tr_all / (double)tw_all, r_men = (double)tr_men / (double)tw_men;
    printf("trained vs twin (%d + %d matches): presses started high %.2f vs %.2f /min (x%.2f), all presses x%.2f, "
           "men pressing high x%.2f, regains high %.2f vs %.2f /min\n", MATCHES, MATCHES,
           per_min(tr_hi, &A) / 2, per_min(tw_hi, &A) / 2, r_hi, r_all, r_men, per_min(tr_reg, &A) / 2, per_min(tw_reg, &A) / 2);
    CHECKF(r_hi > 1.12, "trained presses high x%.2f", r_hi);           /* noise floor at 36 + 36: ~+-8% */
    CHECKF(r_all > 1.10, "trained presses x%.2f", r_all);
    CHECKF(r_men > 1.04, "trained men pressing high x%.2f", r_men);
    double c_hi = (double)C.press_starts_high[0] / (double)C.press_starts_high[1];
    double c_all = (double)C.press_starts[0] / (double)C.press_starts[1];
    printf("untrained vs untrained (%d matches): presses started high %.2f vs %.2f /min (x%.2f), all x%.2f, goals %ld-%ld\n",
           MATCHES, per_min(C.press_starts_high[0], &C), per_min(C.press_starts_high[1], &C), c_hi, c_all, C.goals[0], C.goals[1]);
    CHECKF(c_hi > 0.85 && c_hi < 1.15 && c_all > 0.88 && c_all < 1.12, "mirror: x%.2f high, x%.2f all", c_hi, c_all);
    return TEST_DONE();
}
