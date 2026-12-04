/* corners_match.c - corners in AI vs AI matches (D-058): every corner taken, who makes the first touch after the
 * kick (attackers / defenders; headers), the attacking team's shots (incl. headers) and goals within 5 s of it.
 * Same match setup as aerial.c / aimatch.c. usage: corners_match [matches=40] [minutes=5] [seven=1]
 * (WP_STATS / WP_RULES / WP_SEED0 as in aerial.c)
 * build: cc -std=c17 -O2 -Isrc -Itests -Itools/playtest tools/playtest/corners_match.c build/libwp_sim.a -lm -o /tmp/cm */
#include <stdio.h>
#include <stdlib.h>
#include "sim_test_helpers.h"

int main(int argc, char **argv) {
    int matches = argc > 1 ? atoi(argv[1]) : 40, minutes = argc > 2 ? atoi(argv[2]) : 5, seven = argc > 3 ? atoi(argv[3]) : 1;
    static SimState s;
    long corners = 0, att = 0, att_head = 0, def = 0, none = 0, shots = 0, goals = 0, all_goals = 0;
    for (int m = 0; m < matches; m++) {
        WpMatchConfig cfg = seven ? sim_config_7v7() : sim_default_config();
        if (getenv("WP_STATS")) cfg.stats_mode = (uint8_t)atoi(getenv("WP_STATS"));
        if (getenv("WP_RULES")) cfg.rules = (uint8_t)atoi(getenv("WP_RULES"));
        int m0 = getenv("WP_SEED0") ? atoi(getenv("WP_SEED0")) : 0;
        cfg.seed = (uint64_t)(m0 + m + 1);
        sim_init(&s, &cfg);
        for (int k = 0; k < WP_MAX_SEATS; k++) s.seat_player[k] = -1;
        s.kickoff_team = (uint8_t)(m & 1);
        s.ball.pos = fv2_make(FX_INT((m % 5) - 2), FX_INT((m % 3) - 1));
        WpInput in; memset(&in, 0, sizeof in);
        WpRng hr; wp_rng_seed(&hr, (uint64_t)(1000 + m), 7);
        int was_corner = 0, taker = -1, team = -1, left = 0, first = -1, shot = 0, sc = 0;
        for (long t = 0; t < 60L * 60 * minutes; t++) {
            sim_step(&s, &in);
            if (s.events & WP_EV_RESET)
                for (int i = 0; i < 2 * s.n_per_side; i++) {
                    fx dx = (fx)wp_rng_range(&hr, (uint32_t)FX(1.0)) - FX(0.5);
                    fx dy = (fx)wp_rng_range(&hr, (uint32_t)FX(1.0)) - FX(0.5);
                    if (i != s.ball.owner)          /* (D-064: not the restart taker on the ball - nudged off it,
                                                       his corner was dragged over the line in the wind-up) */
                        s.players[i].pos = fv2_add(s.players[i].pos, fv2_make(dx, dy));
                }
            if (s.events & WP_EV_GOAL) all_goals++;
            int corner = s.restart_kind == WP_RS_CORNER && s.phase == WP_PHASE_PLAY;
            if (corner && s.restart_taker >= 0) taker = s.restart_taker;
            if (was_corner && !corner && taker >= 0 && s.ball.last_touch == taker) {   /* just taken */
                if (left > 0) { if (first < 0) none++; shots += shot; }
                corners++; team = s.players[taker].team; left = 300; first = -1; shot = 0; sc = s.score[team];
            }
            was_corner = corner;
            if (left > 0) {
                int lt = s.ball.last_touch;
                if (first < 0 && lt >= 0 && lt != taker) {
                    first = lt;
                    if (s.players[lt].team == team) { att++; att_head += s.players[lt].last_touch_kind == WP_LT_HEADER; } else def++;
                }
                if ((s.events & WP_EV_KICK) && lt >= 0 && s.players[lt].team == team && s.players[lt].kick.kind == WP_KICK_SHOT) shot = 1;
                if ((s.events & WP_EV_HEADER) && lt >= 0 && s.players[lt].team == team && s.players[lt].kick.foot == 1) shot = 1;
                if (s.events & WP_EV_GOAL) { goals += s.score[team] > sc; left = 1; }
                if (--left == 0) { if (first < 0) none++; shots += shot; }
            }
        }
    }
    printf("AI vs AI corners: %d matches x %d min: %ld corners (%.2f/min), goals overall %ld\n", matches, minutes, corners,
           (double)corners / (matches * minutes), all_goals);
    printf("  first touch: attackers %ld (%.0f%%; headers %ld) defenders %ld nobody %ld\n", att, corners ? 100.0 * att / corners : 0, att_head, def, none);
    printf("  within 5 s: attacking shots/headers at goal %ld (%.0f%%), goals %ld (%.1f%%)\n", shots, corners ? 100.0 * shots / corners : 0, goals, corners ? 100.0 * goals / corners : 0);
    return 0;
}
