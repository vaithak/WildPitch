/* CP1.0 (D-066 / D-067): the training engine.
 *  1. determinism: the same drill + squad + reps + seed gives the same bytes and tallies, run twice in one process and
 *     in either order with another session in between (static caches can't leak between reps);
 *  2. the keeper drill learns opposite things from opposite setups: through balls in behind -> he stands higher and
 *     sweeps more (a Neuer); chips from range -> he stands deeper (a line keeper); six-yard crosses -> he claims more;
 *  3. only trainees move, and only the drill's tendencies;
 *  4. the outfield tendencies are inert at 50: an all-50 squad keeps the match hash of no squad at all. */
#include <stdio.h>
#include <string.h>
#include "test_util.h"
#include "train/train.h"

static WpTrain T;

static void squad_cfg(WpMatchConfig *c) {
    *c = sim_config_7v7();
    c->squad_on[0] = 1; c->squad_stats_on[0] = 1;
    wp_squad_default(c->squad_stats[0], c->squad_tend[0]);
}

static void run(int drill, int k0, int k1, int reps, uint64_t seed, uint8_t out[WP_MAX_PER_SIDE][WP_TEND_N]) {
    WpDrill d;
    WpMatchConfig c;
    drill_default(&d, drill);
    d.knob[0] = (uint8_t)k0; d.knob[1] = (uint8_t)k1;
    squad_cfg(&c);
    wp_train_begin(&T, &d, &c, reps, seed);
    while (!wp_train_run(&T, 5000)) {}
    wp_train_result(&T, out);
}

int main(void) {
    static uint8_t a[WP_MAX_PER_SIDE][WP_TEND_N], b[WP_MAX_PER_SIDE][WP_TEND_N], x[WP_MAX_PER_SIDE][WP_TEND_N];
    /* 1. determinism */
    run(WP_DRILL_KEEPER, 1, 1, 40, 7, a);
    int16_t won = T.res[0].plus_won;
    run(WP_DRILL_KEEPER, 0, 3, 30, 3, x);
    run(WP_DRILL_KEEPER, 1, 1, 40, 7, b);
    CHECK(!memcmp(a, b, sizeof a));
    CHECK(T.res[0].plus_won == won);
    run(WP_DRILL_KEEPER, 0, 3, 30, 3, b);
    CHECK(!memcmp(x, b, sizeof x));

    /* 2. opposite setups, opposite keepers (100 reps each) */
    run(WP_DRILL_KEEPER, 0, 1, 100, 1, a);
    printf("through balls: depth %d sweep %d range %d\n", a[0][WP_TEND_DEPTH], a[0][WP_TEND_SWEEP], a[0][WP_TEND_RANGE]);
    CHECK(a[0][WP_TEND_SWEEP] > 60 && a[0][WP_TEND_RANGE] > 55);
    run(WP_DRILL_KEEPER, 0, 3, 100, 1, b);
    printf("chips: depth %d\n", b[0][WP_TEND_DEPTH]);
    CHECK(b[0][WP_TEND_DEPTH] < 40 && b[0][WP_TEND_DEPTH] + 15 < a[0][WP_TEND_DEPTH]);
    run(WP_DRILL_KEEPER, 1, 0, 100, 1, x);
    printf("six-yard crosses: claim %d\n", x[0][WP_TEND_CLAIM]);
    CHECK(x[0][WP_TEND_CLAIM] > 60);

    /* 2b. the outfield drills: a free team-mate in the middle -> the striker passes more (shoots less); a wide angle
     * with nobody to find -> he shoots more; the rondo valuing possession -> safe passes, breaking lines -> risky ones */
    {
        static uint8_t f1[WP_MAX_PER_SIDE][WP_TEND_N], f2[WP_MAX_PER_SIDE][WP_TEND_N];
        run(WP_DRILL_FINISHING, 0, 1, 100, 2, f1);
        run(WP_DRILL_FINISHING, 1, 0, 100, 2, f2);
        printf("finishing: central + free mate -> shooting %d; wide, alone -> shooting %d\n", f1[6][WP_TEND_SHOOT], f2[6][WP_TEND_SHOOT]);
        CHECK(f1[6][WP_TEND_SHOOT] < 40 && f2[6][WP_TEND_SHOOT] > 60);
        run(WP_DRILL_RONDO, 1, 0, 200, 1, f1);
        run(WP_DRILL_RONDO, 1, 1, 200, 1, f2);
        printf("rondo: keep -> risk %d (slot 4); break lines -> risk %d\n", f1[4][WP_TEND_PASS_RISK], f2[4][WP_TEND_PASS_RISK]);
        CHECK(f1[4][WP_TEND_PASS_RISK] < 35 && f2[4][WP_TEND_PASS_RISK] > 65);
        for (int k = 1; k < 7; k++) CHECK(f1[k][WP_TEND_PASS_RISK] == f1[1][WP_TEND_PASS_RISK]);   /* the unit moves together */
    }

    /* 3. only the trainee (the keeper), only the drill's bytes */
    for (int k = 0; k < WP_MAX_PER_SIDE; k++)
        for (int w = 0; w < WP_TEND_N; w++) {
            int trained = k == 0 && (w == WP_TEND_DEPTH || w == WP_TEND_SWEEP || w == WP_TEND_RANGE);
            if (!trained) CHECKF(a[k][w] == 50, "slot %d tendency %d moved to %d", k, w, a[k][w]);
        }

    /* 4. an all-50 squad (outfield and keeper bytes) leaves the match exactly as without a squad */
    {
        static SimState s1, s2;
        WpMatchConfig c1 = sim_config_7v7(), c2;
        squad_cfg(&c2);
        sim_init(&s1, &c1);
        sim_init(&s2, &c2);
        WpInput in;
        memset(&in, 0, sizeof in);
        for (int t = 0; t < 1200; t++) { sim_step(&s1, &in); sim_step(&s2, &in); }
        CHECK(sim_hash(&s1) == sim_hash(&s2));
    }
    return TEST_DONE();
}
