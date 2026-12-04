/* CP0.7 stage 1 (D-059): keeper style storage. The byte -> parameter mapping hits its table values at 0 / 50 / 100 and
 * is monotonic; presets round-trip; an all-Balanced (zero) table leaves the hash alone while any non-zero byte changes
 * it; MIRRORED stats copy team 0's tendencies to team 1, OWN keeps each team's own; outfield players stay Balanced. */
#include <stdio.h>
#include "test_util.h"
#include "sim_test_helpers.h"
#include "sim/sim_internal.h"

static const fx TAB[GKP_N][3] = {
    [GKP_DEPTH_K] = T_GKS_DEPTH_K, [GKP_DEPTH_MAX] = T_GKS_DEPTH_MAX, [GKP_CHIP_CAP] = T_GKS_CHIP_CAP,
    [GKP_SWEEP_M] = T_GKS_SWEEP_M, [GKP_SWEEP_R] = T_GKS_SWEEP_R, [GKP_CLAIM_M] = T_GKS_CLAIM_M,
    [GKP_CLAIM_R] = T_GKS_CLAIM_R, [GKP_CLAIM_SIX] = T_GKS_CLAIM_SIX, [GKP_PUNCH_D] = T_GKS_PUNCH_D, [GKP_SET_D] = T_GKS_SET_D, [GKP_RUSH_M] = T_GKS_RUSH_M,
};
static const int SCALED[GKP_N] = {[GKP_DEPTH_MAX] = 1, [GKP_CHIP_CAP] = 1, [GKP_SWEEP_R] = 1, [GKP_CLAIM_R] = 1, [GKP_SET_D] = 1};

int main(void) {
    static SimState s, s2;
    fx L = FX(80.0);
    /* 1. the mapping: table values at 0 / 50 / 100, monotonic in between */
    for (int w = 0; w < GKP_N; w++) {
        for (int e = 0; e < 3; e++) {
            fx want = SCALED[w] ? fx_mul(TAB[w][e], L) : TAB[w][e];
            CHECKF(gk_param_at(w, e * 50, L) == want, "param %d at %d: %.4f want %.4f", w, e * 50, tod(gk_param_at(w, e * 50, L)), tod(want));
        }
        int up = TAB[w][2] >= TAB[w][0];
        fx prev = gk_param_at(w, 0, L);
        for (int b = 1; b <= 100; b++) {
            fx v = gk_param_at(w, b, L);
            CHECKF(up ? v >= prev : v <= prev, "param %d not monotonic at byte %d", w, b);
            prev = v;
        }
    }
    printf("7v7 Line / Balanced / Sweeper / Commander:\n");
    for (int pr = 0; pr < WP_GK_PRESET_N; pr++) {
        WpMatchConfig c = sim_config_7v7();
        c.gk_style[0] = (uint8_t)pr;
        sim_init(&s, &c);
        CHECK(sim_gk_preset_of(&s, 0) == pr);
        printf("  preset %d: depth k %.3f max %.1f m, chip cap %.1f m; sweep %.2f s within %.1f m; claim %.2f s within %.1f m; "
               "punch %.1f m; set %.1f m, rush %.2f s\n", pr, tod(gk_param(&s, 0, GKP_DEPTH_K)), tod(gk_param(&s, 0, GKP_DEPTH_MAX)),
               tod(gk_param(&s, 0, GKP_CHIP_CAP)), tod(gk_param(&s, 0, GKP_SWEEP_M)), tod(gk_param(&s, 0, GKP_SWEEP_R)),
               tod(gk_param(&s, 0, GKP_CLAIM_M)), tod(gk_param(&s, 0, GKP_CLAIM_R)), tod(gk_param(&s, 0, GKP_PUNCH_D)),
               tod(gk_param(&s, 0, GKP_SET_D)), tod(gk_param(&s, 0, GKP_RUSH_M)));
        uint8_t by[WP_TEND_GK_N];
        sim_gk_preset_bytes(pr, by);
        for (int w = 0; w < WP_TEND_GK_N; w++) CHECK(sim_tend(&s, 0, w) == by[w]);
        for (int i = 1; i < 2 * s.n_per_side; i++) if (i != s.n_per_side) for (int w = 0; w < WP_TEND_N; w++) CHECK(s.tend[i][w] == 0);
    }
    /* 2. hashing: Balanced = a zero table (the pre-CP0.7 hash); any non-Balanced keeper changes it */
    {
        WpMatchConfig c = sim_config_7v7();
        sim_init(&s, &c);
        uint64_t h0 = sim_hash(&s);
        for (int i = 0; i < 2 * s.n_per_side; i++) for (int w = 0; w < WP_TEND_N; w++) CHECK(s.tend[i][w] == 0);
        for (int pr = 1; pr < WP_GK_PRESET_N; pr++) {
            c.gk_style[1] = (uint8_t)pr;
            sim_init(&s2, &c);
            CHECKF(sim_hash(&s2) != h0, "preset %d for team 1 did not change the hash", pr);
        }
        s2 = s;
        s2.tend[3][WP_TEND_RUSH] = 1;                    /* any byte of anyone */
        CHECK(sim_hash(&s2) != h0);
    }
    /* 3. MIRRORED copies team 0's tendencies to team 1; OWN keeps each team's */
    {
        WpMatchConfig c = sim_config_7v7();
        c.gk_style[0] = WP_GK_LINE; c.gk_style[1] = WP_GK_SWEEPER;
        c.stats_mode = WP_STATS_MIRRORED;
        sim_init(&s, &c);
        CHECK(sim_gk_preset_of(&s, 0) == WP_GK_LINE && sim_gk_preset_of(&s, s.n_per_side) == WP_GK_LINE);
        c.stats_mode = WP_STATS_OWN;
        sim_init(&s, &c);
        CHECK(sim_gk_preset_of(&s, 0) == WP_GK_LINE && sim_gk_preset_of(&s, s.n_per_side) == WP_GK_SWEEPER);
        c.gk_style[1] = 99;                              /* out of range: Balanced */
        sim_init(&s, &c);
        CHECK(sim_gk_preset_of(&s, s.n_per_side) == WP_GK_BALANCED);
    }
    /* 4. the 5v5 regression pitch scales the distances (40 m: half the 7v7 metres) */
    {
        WpMatchConfig c = sim_default_config();
        c.gk_style[0] = WP_GK_SWEEPER;
        sim_init(&s, &c);
        CHECK(gk_param(&s, 0, GKP_SWEEP_R) == gk_param_at(GKP_SWEEP_R, 85, FX(40.0)));
        CHECK(gk_param(&s, 0, GKP_SWEEP_M) == gk_param_at(GKP_SWEEP_M, 85, FX(80.0)));   /* times don't scale */
    }
    return TEST_DONE();
}
