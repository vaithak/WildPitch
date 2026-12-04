/* press_audit.c - pressing in AI vs AI 7v7 matches (CP1.0 gate proxy, tests/press_metrics.h). Team `WP_SIDE` (0/1)
 * gets every outfielder's pressing bytes WP_PRESS=height,bite (default 50,50 = instinct); MIRRORED stats so only the
 * tendencies differ; rules on; kick-off alternating; seeds WP_SEED0 + m + 1; split over forked jobs.
 * usage: press_audit [matches=120] [minutes=3] [jobs=8]
 * build: cc -std=c17 -O2 -Isrc -Itests tools/playtest/press_audit.c build/libwp_sim.a -lm -o /tmp/press */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include "press_metrics.h"

static void run_slice(int matches, int minutes, int jobs, int job, PressStats *r) {
    static SimState s;
    int h = 50, b = 50, side = getenv("WP_SIDE") ? atoi(getenv("WP_SIDE")) : 0;
    if (getenv("WP_PRESS")) sscanf(getenv("WP_PRESS"), "%d,%d", &h, &b);
    memset(r, 0, sizeof *r);
    for (int m = job; m < matches; m += jobs) {
        WpMatchConfig cfg = sim_config_7v7();
        cfg.stats_mode = WP_STATS_MIRRORED;
        cfg.half_ticks = 0;
        int m0 = getenv("WP_SEED0") ? atoi(getenv("WP_SEED0")) : 0;
        cfg.seed = (uint64_t)(m0 + m + 1);
        sim_init(&s, &cfg);
        for (int k = 1; k < s.n_per_side; k++) {
            sim_set_tend(&s, side * s.n_per_side + k, WP_TEND_PRESS_HEIGHT, h);
            sim_set_tend(&s, side * s.n_per_side + k, WP_TEND_PRESS_BITE, b);
        }
        for (int k = 0; k < WP_MAX_SEATS; k++) s.seat_player[k] = -1;
        s.kickoff_team = (uint8_t)(m & 1);
        sim_kickoff_setpiece(&s);
        WpInput in; memset(&in, 0, sizeof in);
        PressTrack pt; press_reset(&pt);
        for (long t = 0; t < 60L * 60 * minutes; t++) { sim_step(&s, &in); press_update(r, &pt, &s); }
    }
}

int main(int argc, char **argv) {
    int matches = argc > 1 ? atoi(argv[1]) : 120, minutes = argc > 2 ? atoi(argv[2]) : 3, jobs = argc > 3 ? atoi(argv[3]) : 8;
    int fd[64][2];
    if (jobs < 1) jobs = 1;
    if (jobs > 64) jobs = 64;
    for (int j = 0; j < jobs; j++) {
        if (pipe(fd[j])) return 1;
        if (fork() == 0) { PressStats r; run_slice(matches, minutes, jobs, j, &r); if (write(fd[j][1], &r, sizeof r) != sizeof r) _exit(1); _exit(0); }
    }
    PressStats tot; memset(&tot, 0, sizeof tot);
    for (int j = 0; j < jobs; j++) { PressStats r; if (read(fd[j][0], &r, sizeof r) == sizeof r) press_add(&tot, &r); wait(0); }
    double mins = (double)tot.ticks / 3600.0;
    printf("%d x %d min, WP_PRESS=%s side %s\n", matches, minutes, getenv("WP_PRESS") ? getenv("WP_PRESS") : "50,50",
           getenv("WP_SIDE") ? getenv("WP_SIDE") : "0");
    for (int t = 0; t < 2; t++)
        printf("  team %d: press starts %.2f/min (high %.2f), pressing men %.2f (high %.2f), regains %.2f/min (high %.2f), goals %.3f/min\n",
               t, tot.press_starts[t] / mins, tot.press_starts_high[t] / mins, tot.press_ticks[t] / (double)tot.ticks,
               tot.press_ticks_high[t] / (double)tot.ticks, tot.regains[t] / mins, tot.regains_high[t] / mins, tot.goals[t] / mins);
    return 0;
}
