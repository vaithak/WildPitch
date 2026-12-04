#define _POSIX_C_SOURCE 199309L
/* train_cli.c - run a training session from the shell (CP1.0): the evidence harness for D-067 (convergence, different
 * setups -> different styles, timing). Usage:
 *   train_cli DRILL KNOB0 KNOB1 REPS [SEED] [TRAINEES_HEX] [start bytes: name=v,name=v]
 *   DRILL 0 keeper, 1 finishing, 2 pressing, 3 rondo. Start bytes apply to every trainee (e.g. "Claiming=20"). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "train/train.h"

static WpTrain T;

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "usage: train_cli DRILL KNOB0 KNOB1 REPS [SEED] [TRAINEES_HEX] [name=v,...]\n"); return 2; }
    WpDrill d;
    drill_default(&d, atoi(argv[1]));
    d.knob[0] = (uint8_t)atoi(argv[2]);
    d.knob[1] = (uint8_t)atoi(argv[3]);
    int reps = atoi(argv[4]);
    uint64_t seed = argc > 5 ? strtoull(argv[5], 0, 10) : 1;
    if (argc > 6 && strcmp(argv[6], "-")) d.trainees = (uint16_t)strtoul(argv[6], 0, 16);
    WpMatchConfig cfg = sim_config_7v7();
    cfg.squad_on[0] = 1; cfg.squad_stats_on[0] = 1;
    wp_squad_default(cfg.squad_stats[0], cfg.squad_tend[0]);
    if (argc > 7) {
        char buf[256];
        snprintf(buf, sizeof buf, "%s", argv[7]);
        for (char *tok = strtok(buf, ","); tok; tok = strtok(0, ",")) {
            char *eq = strchr(tok, '=');
            if (!eq) continue;
            *eq = 0;
            for (int w = 0; w < WP_TEND_N; w++)
                if (!strcmp(tok, sim_tend_name(w)))
                    for (int k = 0; k < WP_MAX_PER_SIDE; k++) if (d.trainees & (1u << k)) cfg.squad_tend[0][k][w] = (uint8_t)atoi(eq + 1);
        }
    }
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    wp_train_begin(&T, &d, &cfg, reps, seed);
    while (!wp_train_run(&T, 6000)) {}
    clock_gettime(CLOCK_MONOTONIC, &b);
    double secs = (double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) * 1e-9;
    printf("%s | %s: %s | %s: %s | %d reps, seed %llu\n", wp_drill_name(d.drill), wp_drill_knob_name(d.drill, 0),
           wp_drill_knob_option(d.drill, 0, d.knob[0]), wp_drill_knob_name(d.drill, 1), wp_drill_knob_option(d.drill, 1, d.knob[1]),
           reps, (unsigned long long)seed);
    for (int m = 0; m < T.n_tr; m++) printf("  %s\n", T.res[m].why);
    printf("  check (%d fresh scenes each): reward %.2f -> %.2f per scene\n", T.n_eval, T.rew_before / 10.0 / T.n_eval,
           T.rew_after / 10.0 / T.n_eval);
    for (int o = 0; o < WP_DO_N; o++)
        if (T.out_before[o] || T.out_after[o]) printf("    %-22s %3d -> %3d\n", wp_drill_outcome_name(o), T.out_before[o], T.out_after[o]);
    printf("  %.2f s, %u ticks (%.1f us/tick)\n", secs, T.ticks, secs * 1e6 / T.ticks);
    uint8_t tend[WP_MAX_PER_SIDE][WP_TEND_N];
    wp_train_result(&T, tend);
    printf("  bytes:");
    for (int m = 0; m < T.n_tr; m++) printf(" %s=%d", sim_tend_name(T.tr[m]), tend[0 + (T.d.trainees & 1 ? 0 : __builtin_ctz(T.d.trainees))][T.tr[m]]);
    printf("\n");
    return 0;
}
