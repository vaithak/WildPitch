/* CP0.7 stage 4 (D-061): the keeper sweeps through balls. Scripted (tests/gk_scene.h; team 1's keeper defends +x, his
 * two defenders held on a back line 20 m out): the keeper settles at his resting depth while team 0 has the ball far
 * away, then a ground through ball is played in behind the back line that dies 7-9 m on (11-13 m from goal) with an
 * attacker chasing it from 8 m behind. Balanced and Sweeper keepers come out and get there first; a Line keeper stays home (the attacker gets it).
 * In AI-vs-AI matches his commitments to SWEEP order Line < Balanced < Sweeper. */
#include <stdio.h>
#include "test_util.h"
#include "sim_test_helpers.h"
#include "gk_scene.h"
#include "gk_metrics.h"
#include "sim/brain_internal.h"

static GkScene G;

/* 1 = the keeper touched it first, 0 = someone else / nobody; *went = he committed to SWEEP */
static int through(int preset, fx lane_y, fx roll, int *went) {
    gk_scene_init(&G, preset, 0);
    int n = G.s.n_per_side, gk = n;
    fx hl = G.s.pitch.length / 2;
    G.park[n + 1] = fv2_make(hl - FX(20.0), -FX(8.0));          /* his back line */
    G.park[n + 2] = fv2_make(hl - FX(20.0), FX(8.0));
    G.s.players[gk].pos = fv2_make(hl - FX(4.0), 0);
    /* settle: team 0's man has it 45 m from goal */
    int c = gk_scene_place(&G, 0, 4, fv2_make(hl - FX(45.0), 0));
    for (int t = 0; t < 150; t++) {
        G.s.players[c].pos = fv2_make(hl - FX(45.0), 0); G.s.players[c].vel = fv2_make(0, 0);
        G.s.ball.pos = fv2_make(hl - FX(44.6), 0); G.s.ball.vel = fv2_make(0, 0); G.s.ball.z = 0; G.s.ball.vz = 0;
        G.s.ball.owner = (int8_t)c; G.s.ball.last_touch = (int8_t)c;
        gk_scene_step(&G);
    }
    G.free_[c] = 0;                                             /* (the passer goes back off the pitch) */
    int a = gk_scene_place(&G, 0, 6, fv2_make(hl - FX(28.0), lane_y));   /* the chaser, running onto it */
    G.s.players[a].vel = fv2_make(FX(6.0), 0);
    WpBall *b = &G.s.ball;
    b->pos = fv2_make(hl - FX(20.0), lane_y); b->vel = fv2_make(ball_roll_speed_for(roll), 0);   /* dies `roll` m on */ b->z = 0; b->vz = 0; b->spin = 0;
    b->owner = -1; b->held = 0; b->last_touch = 4; b->no_hands = 0;
    G.s.pass_target = -1;
    *went = 0;
    for (int t = 0; t < 240; t++) {
        gk_scene_step(&G);
        if (G.s.players[gk].ai_act == AI_GK_SWEEP) *went = 1;
        int lt = G.s.ball.last_touch;
        if (lt == gk || G.s.ball.owner == gk) return 1;
        if (lt >= 0 && lt != 4) return 0;
        if (G.s.phase != WP_PHASE_PLAY) return 0;
    }
    return 0;
}

int main(void) {
    static const int STY[3] = {WP_GK_LINE, WP_GK_BALANCED, WP_GK_SWEEPER};
    static const char *NM[3] = {"Line", "Balanced", "Sweeper"};
    int first[3] = {0, 0, 0}, runs = 0;
    for (int o = 0; o < 3; o++) {
        runs = 0;
        for (int ly = -2; ly <= 2; ly += 2)
            for (int sp = 0; sp < 2; sp++) {
                int went;
                first[o] += through(STY[o], FX_INT(ly), sp ? FX(9.0) : FX(7.0), &went);
                runs++;
            }
        printf("through ball dying 7-9 m behind the back line, attacker chasing: %-8s keeper first %d / %d\n", NM[o], first[o], runs);
    }
    CHECKF(first[0] * 2 <= runs, "Line swept %d/%d", first[0], runs);
    CHECKF(first[1] * 4 >= runs * 3 && first[2] * 4 >= runs * 3, "Balanced %d, Sweeper %d of %d", first[1], first[2], runs);
    /* matches: his commitments to SWEEP order Line < Balanced < Sweeper (20 x 5 min each; outside-box counts are too
     * sparse here - tools/playtest/gk_audit.c) */
    {
        double per90[3];
        long sweeps[3] = {0, 0, 0};
        for (int o = 0; o < 3; o++) {
            static GkStats a;
            memset(&a, 0, sizeof a);
            for (int m = 0; m < 20; m++) {
                WpMatchConfig c = sim_config_7v7();
                c.stats_mode = WP_STATS_MIRRORED;
                c.gk_style[0] = c.gk_style[1] = (uint8_t)STY[o];
                c.seed = (uint64_t)(m + 1);
                sim_init(&G.s, &c);
                for (int k = 0; k < WP_MAX_SEATS; k++) G.s.seat_player[k] = -1;
                G.s.kickoff_team = (uint8_t)(m & 1);
                WpInput in; memset(&in, 0, sizeof in);
                GkTrack t; gk_reset(&t, &G.s);
                uint8_t prev[2] = {0, 0};
                for (long k = 0; k < 60L * 60 * 5; k++) {
                    sim_step(&G.s, &in); gk_update(&a, &t, &G.s);
                    for (int d = 0; d < 2; d++) {             /* commitments to SWEEP */
                        uint8_t act = G.s.players[d * G.s.n_per_side].ai_act;
                        sweeps[o] += act == AI_GK_SWEEP && prev[d] != AI_GK_SWEEP;
                        prev[d] = act;
                    }
                }
            }
            long na = a.act[0] + a.act[1];
            per90[o] = na ? (double)(a.act_mm[0] + a.act_mm[1]) / 1000.0 / (double)na : 0;
            printf("%-8s: sweeps %ld; keeper actions (not saves) %ld, mean distance from his line %.2f m, outside the box %ld\n", NM[o],
                   sweeps[o], na, per90[o], a.act_out[0] + a.act_out[1]);
        }
        CHECKF(sweeps[0] < sweeps[1] && sweeps[1] < sweeps[2], "sweeps %ld / %ld / %ld", sweeps[0], sweeps[1], sweeps[2]);
    }
    return TEST_DONE();
}
