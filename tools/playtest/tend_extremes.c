/* tend_extremes.c - every tendency at 0 and at 100 (CP1.0 sanity, D-065): team 0 (all its players) gets the byte, team 1
 * stays at instinct; MIRRORED stats; 7v7, rules on, 3 min. Prints goals for / against per min, shots, and the longest
 * any outfielder of team 0 stood still in open play (stuck check). Forked over jobs.
 * usage: tend_extremes [matches=48] [jobs=16]
 * build: cc -std=c17 -O2 -Isrc -Itests tools/playtest/tend_extremes.c build/libwp_sim.a -lm -o /tmp/tx */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "sim/sim_internal.h"

typedef struct { long gf, ga, shots_f, shots_a, ticks, still_max; } Res;

static void run(int w, int v, int matches, int jobs, int job, Res *r) {
    static SimState s;
    memset(r, 0, sizeof *r);
    for (int m = job; m < matches; m += jobs) {
        WpMatchConfig cfg = sim_config_7v7();
        cfg.stats_mode = WP_STATS_MIRRORED;
        cfg.half_ticks = 0;
        cfg.seed = (uint64_t)(m + 1);
        sim_init(&s, &cfg);
        if (w >= 0) for (int k = 0; k < s.n_per_side; k++) sim_set_tend(&s, k, w, v);
        for (int k = 0; k < WP_MAX_SEATS; k++) s.seat_player[k] = -1;
        s.kickoff_team = (uint8_t)(m & 1);
        sim_kickoff_setpiece(&s);
        WpInput in; memset(&in, 0, sizeof in);
        long still[WP_MAX_PLAYERS] = {0};
        for (long t = 0; t < 60L * 60 * 3; t++) {
            sim_step(&s, &in);
            r->ticks++;
            if (s.events & WP_EV_GOAL) { if (s.ball.pos.x * team_dir(&s, 0) > 0) r->gf++; else r->ga++; }
            if ((s.events & WP_EV_KICK) && s.ball.last_touch >= 0) {
                const WpPlayer *p = &s.players[s.ball.last_touch];
                if (p->action == WP_ACT_KICK && p->kick.kind == WP_KICK_SHOT) { if (p->team == 0) r->shots_f++; else r->shots_a++; }
            }
            for (int i = 1; i < s.n_per_side; i++) {
                if (s.phase == WP_PHASE_PLAY && !s.restart_kind && fv2_len(s.players[i].vel) < FX(0.05)) still[i]++; else still[i] = 0;
                if (still[i] > r->still_max) r->still_max = still[i];
            }
        }
    }
}

int main(int argc, char **argv) {
    int matches = argc > 1 ? atoi(argv[1]) : 48, jobs = argc > 2 ? atoi(argv[2]) : 16;
    for (int w = -1; w < WP_TEND_N; w++) if (w < 0 || !getenv("WP_ONLY") || strstr(getenv("WP_ONLY"), sim_tend_name(w)))
        for (int v = 0; v <= 100; v += 100) {
            if (w < 0 && v) continue;
            int fd[64][2];
            for (int j = 0; j < jobs; j++) {
                if (pipe(fd[j])) return 1;
                if (fork() == 0) { Res r; run(w, v, matches, jobs, j, &r); if (write(fd[j][1], &r, sizeof r) != sizeof r) _exit(1); _exit(0); }
            }
            Res t; memset(&t, 0, sizeof t);
            for (int j = 0; j < jobs; j++) {
                Res r;
                if (read(fd[j][0], &r, sizeof r) == sizeof r) {
                    t.gf += r.gf; t.ga += r.ga; t.shots_f += r.shots_f; t.shots_a += r.shots_a; t.ticks += r.ticks;
                    if (r.still_max > t.still_max) t.still_max = r.still_max;
                }
                wait(0);
            }
            double mins = (double)t.ticks / 3600.0;
            printf("%-14s %3d: goals for %.3f against %.3f /min, shots %.2f / %.2f /min, longest still %.1f s\n",
                   w < 0 ? "instinct" : sim_tend_name(w), w < 0 ? 50 : v, t.gf / mins, t.ga / mins, t.shots_f / mins,
                   t.shots_a / mins, (double)t.still_max / 60.0);
        }
    return 0;
}
