/* CP0.7 stage 2 (D-060): the keeper's resting depth by style. Scripted: the ball held still at a distance straight out
 * from his goal (loose, nobody near; test-side resets each tick) - he settles at clamp(k db, 0.6 m, d_max), ordered
 * Line < Balanced < Sweeper; his back line 9 m out connects him (<= 5 m); a carrier 10 m out puts a floor under him
 * (the D-035 narrowing; with nobody goal-side it is a 1v1: his SET depth, D-062) and a carrier 25 m out caps him
 * (chip-safe). Matches (AI vs AI, 7v7, 6 x 5 min per style):
 * at corner kicks he stands 0.8-1.6 m off his line; with the ball beyond 35 m his mean depth sits in the report's band
 * (Line 2.5-4, Balanced 5.5-8, Sweeper 8.5-11 m). */
#include <stdio.h>
#include "test_util.h"
#include "sim_test_helpers.h"
#include "gk_metrics.h"

static SimState s;

/* team 1's keeper (index n) defends +x in the first half; everyone else parked at `back` m from his goal line */
static fx settle(int preset, fx db, fx back, int carrier_at, fx fade) {
    WpMatchConfig c = sim_config_7v7();
    c.rules = 0;
    c.gk_style[1] = (uint8_t)preset;
    sim_init(&s, &c);
    for (int k = 0; k < WP_MAX_SEATS; k++) s.seat_player[k] = -1;
    int n = s.n_per_side, gk = n;
    fx hl = s.pitch.length / 2;
    WpInput in; memset(&in, 0, sizeof in);
    fv2 park[WP_MAX_PLAYERS];
    for (int i = 0; i < 2 * n; i++) {
        park[i] = i < n ? fv2_make(-hl + FX(5.0), FX_INT(i * 3) - FX(9.0))                    /* team 0: far away */
                        : fv2_make(hl - back, FX_INT((i - n) * 4) - FX(12.0));             /* team 1: his back line */
        if (i == gk) park[i] = fv2_make(hl - FX(1.0), 0);
    }
    park[n - 1] = fv2_make(hl - db - FX(0.6), 0);   /* team 0's striker on it (or by it: the keeper doesn't sweep it) */
    s.players[gk].pos = park[gk];
    for (int t = 0; t < 400; t++) {
        for (int i = 0; i < 2 * n; i++) if (i != gk) { s.players[i].pos = park[i]; s.players[i].vel = fv2_make(0, 0); }
        s.ball.pos = fv2_make(hl - db, 0); s.ball.vel = fv2_make(0, 0); s.ball.z = 0; s.ball.vz = 0;
        s.ball.owner = carrier_at ? (int8_t)(n - 1) : -1; s.ball.held = 0;
        s.plan[1].poss_fade = fade;
        s.phase = WP_PHASE_PLAY;
        sim_step(&s, &in);
    }
    return hl - s.players[gk].pos.x;
}

int main(void) {
    static const char *NAME[WP_GK_PRESET_N] = {"Balanced", "Line", "Sweeper", "Commander"};
    static const int ORDER[3] = {WP_GK_LINE, WP_GK_BALANCED, WP_GK_SWEEPER};
    fx L = FX(80.0);
    /* 1. the curve, loose ball straight out, back line far (30 m) */
    fx prev40 = 0;
    for (int o = 0; o < 3; o++) {
        int pr = ORDER[o];
        uint8_t by[WP_TEND_GK_N];
        sim_gk_preset_bytes(pr, by);
        fx k = gk_param_at(GKP_DEPTH_K, by[WP_TEND_DEPTH], L), dmax = gk_param_at(GKP_DEPTH_MAX, by[WP_TEND_DEPTH], L);
        static const int DB[3] = {15, 25, 40};
        for (int q = 0; q < 3; q++) {
            fx db = FX_INT(DB[q]);
            fx want = fx_clamp(fx_mul(k, db), FX(0.6), dmax), got = settle(pr, db, FX(30.0), 0, 0);
            printf("%-9s ball %2d m: depth %.2f m (curve %.2f)\n", NAME[pr], DB[q], tod(got), tod(want));
            CHECKF(fx_abs(got - want) < FX(0.25), "%s at %d m: %.2f, curve %.2f", NAME[pr], DB[q], tod(got), tod(want));
            if (q == 2) { CHECKF(got > prev40, "%s at 40 m: %.2f not deeper than the previous style", NAME[pr], tod(got)); prev40 = got; }
        }
    }
    /* 2. connected to his back line: defenders 9 m out -> at most 5 m (Sweeper, ball 40 m out) */
    {
        fx got = settle(WP_GK_SWEEPER, FX(40.0), FX(9.0), 0, 0);
        printf("Sweeper, back line 9 m: depth %.2f m\n", tod(got));
        CHECKF(got < FX(5.2), "back line 9 m: %.2f", tod(got));
    }
    /* 3. a carrier 10 m out: at least min(0.3 x 10, 3.5) = 3 m (Line); 25 m out: Sweeper capped by his chip-safe cap */
    {
        fx got = settle(WP_GK_LINE, FX(10.0), FX(30.0), 1, 0);   /* (no defender goal-side: a 1v1 - his SET depth, D-062) */
        uint8_t lb[WP_TEND_GK_N];
        sim_gk_preset_bytes(WP_GK_LINE, lb);
        fx setd = fx_min(gk_param_at(GKP_SET_D, lb[WP_TEND_RUSH], L), FX(5.0));
        printf("Line, carrier 10 m out (1v1): depth %.2f m (set depth %.2f)\n", tod(got), tod(setd));
        CHECKF(fx_abs(got - setd) < FX(0.3), "carrier 10 m: %.2f", tod(got));
        got = settle(WP_GK_LINE, FX(10.0), FX(4.0), 1, 0);       /* defenders goal-side 4 m out: the D-035 narrowing floor */
        printf("Line, carrier 10 m out, defenders goal-side: depth %.2f m\n", tod(got));
        CHECKF(got > FX(2.0) && got < FX(3.3), "carrier 10 m covered: %.2f", tod(got));
        uint8_t by[WP_TEND_GK_N];
        sim_gk_preset_bytes(WP_GK_SWEEPER, by);
        fx cap = gk_param_at(GKP_CHIP_CAP, by[WP_TEND_DEPTH], L);
        got = settle(WP_GK_SWEEPER, FX(29.5), FX(40.0), 1, FX_ONE);   /* curve 6.2 m + the full lift 2.0 m: capped */
        printf("Sweeper, carrier 29.5 m out: depth %.2f m (cap %.2f)\n", tod(got), tod(cap));
        CHECKF(got < cap + FX(0.15) && got > cap - FX(0.3), "carrier 29.5 m: %.2f cap %.2f", tod(got), tod(cap));
    }
    /* 4. matches: corners and the far-ball depth band per style */
    static const double LO[3] = {2.5, 5.5, 8.5}, HI[3] = {4.0, 8.0, 11.0};
    for (int o = 0; o < 3; o++) {
        GkStats a; memset(&a, 0, sizeof a);
        for (int m = 0; m < 6; m++) {
            WpMatchConfig c = sim_config_7v7();
            c.stats_mode = WP_STATS_MIRRORED;
            c.gk_style[0] = c.gk_style[1] = (uint8_t)ORDER[o];
            c.seed = (uint64_t)(m + 1);
            sim_init(&s, &c);
            for (int k = 0; k < WP_MAX_SEATS; k++) s.seat_player[k] = -1;
            s.kickoff_team = (uint8_t)(m & 1);
            WpInput in; memset(&in, 0, sizeof in);
            GkTrack t; gk_reset(&t, &s);
            for (long k = 0; k < 60L * 60 * 5; k++) { sim_step(&s, &in); gk_update(&a, &t, &s); }
        }
        long cn = a.corner_n[0] + a.corner_n[1], fn = a.depth_n[0][3] + a.depth_n[1][3];
        double cd = cn ? (double)(a.corner_mm[0] + a.corner_mm[1]) / 1000.0 / (double)cn : 0;
        double fd = fn ? (double)(a.depth_mm[0][3] + a.depth_mm[1][3]) / 1000.0 / (double)fn : 0;
        printf("%-9s matches: depth at %ld corner kicks %.2f m, ball beyond 35 m %.2f m (band %.1f-%.1f)\n", NAME[ORDER[o]], cn,
               cd, fd, LO[o], HI[o]);
        CHECKF(cn >= 5 && cd >= 0.8 && cd <= 1.6, "%s corner depth %.2f over %ld", NAME[ORDER[o]], cd, cn);
        CHECKF(fd >= LO[o] && fd <= HI[o], "%s far depth %.2f", NAME[ORDER[o]], fd);
    }
    return TEST_DONE();
}
