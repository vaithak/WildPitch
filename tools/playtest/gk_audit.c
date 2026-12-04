/* gk_audit.c - goalkeepers in AI vs AI matches (CP0.7): depth, crosses stopped, actions outside the box, 1v1s, corner
 * and open-play goals, fouls (tests/gk_metrics.h) plus lob completion (tests/aerial_metrics.h). Same match setup as
 * corners_match.c (seed = WP_SEED0 + m + 1, kick-off alternating, ball nudged, everyone but the man on the ball nudged +-0.5 m after every
 * reset), split over `jobs` forked processes (results are identical for any job count).
 * usage: gk_audit [matches=240] [minutes=5] [jobs=8]   env: WP_STATS / WP_RULES / WP_SEED0, WP_FORMAT=5 (the game's 5v5), WP_GK_STYLE=a[,b] (stage 1+:
 *        line / balanced / sweeper / commander for team 0 [, team 1])
 * build: cc -std=c17 -O2 -Isrc -Itests -Itools/playtest tools/playtest/gk_audit.c build/libwp_sim.a -lm -o /tmp/gk */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include "sim_test_helpers.h"
#include "gk_metrics.h"
#include "aerial_metrics.h"

typedef struct { GkStats g; AerialStats a; } Res;

static void run_slice(int matches, int minutes, int jobs, int job, Res *r) {
    static SimState s;
    int nudge = !getenv("WP_NUDGE") || atoi(getenv("WP_NUDGE"));   /* WP_NUDGE=0: no nudges (the game's conditions) */
    memset(r, 0, sizeof *r);
    for (int m = job; m < matches; m += jobs) {
        WpMatchConfig cfg = getenv("WP_FORMAT") && atoi(getenv("WP_FORMAT")) == 5 ? sim_config_5v5() : sim_config_7v7();
        if (getenv("WP_STATS")) cfg.stats_mode = (uint8_t)atoi(getenv("WP_STATS"));
        if (getenv("WP_RULES")) cfg.rules = (uint8_t)atoi(getenv("WP_RULES"));
#ifdef WP_GK_PRESET_N
        gk_style_env(&cfg);
#endif
        int m0 = getenv("WP_SEED0") ? atoi(getenv("WP_SEED0")) : 0;
        cfg.seed = (uint64_t)(m0 + m + 1);
        sim_init(&s, &cfg);
        for (int k = 0; k < WP_MAX_SEATS; k++) s.seat_player[k] = -1;
        s.kickoff_team = (uint8_t)(m & 1);
        s.ball.pos = fv2_make(FX_INT((m % 5) - 2), FX_INT((m % 3) - 1));
        WpInput in; memset(&in, 0, sizeof in);
        WpRng hr; wp_rng_seed(&hr, (uint64_t)(1000 + m0 + m), 7);
        GkTrack gt; gk_reset(&gt, &s);
        AerialTrack at; memset(&at, 0, sizeof at); aerial_reset(&at, &s);
        for (long t = 0; t < 60L * 60 * minutes; t++) {
            sim_step(&s, &in);
            if (s.events & WP_EV_RESET)
                for (int i = 0; i < 2 * s.n_per_side; i++) {
                    fx dx = (fx)wp_rng_range(&hr, (uint32_t)FX(1.0)) - FX(0.5);
                    fx dy = (fx)wp_rng_range(&hr, (uint32_t)FX(1.0)) - FX(0.5);
                    if (i != s.ball.owner && nudge) /* (D-064: not the restart taker on the ball - nudged off it,
                                                       his corner was dragged over the line in the wind-up) */
                        s.players[i].pos = fv2_add(s.players[i].pos, fv2_make(dx, dy));
                }
            gk_update(&r->g, &gt, &s);
            aerial_update(&r->a, &at, &s);
        }
    }
}

int main(int argc, char **argv) {
    int matches = argc > 1 ? atoi(argv[1]) : 240, minutes = argc > 2 ? atoi(argv[2]) : 5, jobs = argc > 3 ? atoi(argv[3]) : 8;
    if (jobs < 1) jobs = 1;
    int fd[64][2];
    if (jobs > 64) jobs = 64;
    for (int j = 0; j < jobs; j++) {
        if (pipe(fd[j])) return 1;
        pid_t pid = fork();
        if (pid == 0) {
            static Res r;
            run_slice(matches, minutes, jobs, j, &r);
            const char *p = (const char *)&r;
            size_t left = sizeof r;
            while (left) { ssize_t w = write(fd[j][1], p, left); if (w <= 0) _exit(1); p += w; left -= (size_t)w; }
            _exit(0);
        }
        close(fd[j][1]);
    }
    static Res tot, r;
    for (int j = 0; j < jobs; j++) {
        char *p = (char *)&r;
        size_t left = sizeof r;
        while (left) { ssize_t n = read(fd[j][0], p, left); if (n <= 0) { fprintf(stderr, "job %d failed\n", j); return 1; } p += n; left -= (size_t)n; }
        gk_add(&tot.g, &r.g);
        long *x = (long *)&tot.a; const long *y = (const long *)&r.a;
        for (size_t k = 0; k < sizeof tot.a / sizeof(long); k++) x[k] += y[k];
    }
    while (wait(0) > 0) {}
    const char *st = getenv("WP_GK_STYLE");
    printf("gk_audit: %d matches x %d min, stats %s, rules %s, style %s\n", matches, minutes, getenv("WP_STATS") ? getenv("WP_STATS") : "own",
           getenv("WP_RULES") ? getenv("WP_RULES") : "game", st ? st : "default");
    printf(" both keepers:\n");
    gk_print(&tot.g, 3);
    if (st && strchr(st, ',')) { printf(" team 0's keeper:\n"); gk_print(&tot.g, 1); printf(" team 1's keeper:\n"); gk_print(&tot.g, 2); }
    printf(" aerial:\n");
    aerial_print(&tot.a);
    return 0;
}
