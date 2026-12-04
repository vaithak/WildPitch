/* train.h - a training session (CP1.0, D-067): a drill run N reps headless, moving the trainees' tendencies by an
 * explainable rule, then a before / after check on fresh scenes. No SDL, no floats, no allocation; resumable in tick
 * budgets so the UI can redraw progress at a modest rate. Same drill + config + reps + seed => the same result. */
#ifndef WP_TRAIN_H
#define WP_TRAIN_H
#include "sim/drill.h"

typedef struct {
    uint8_t  which;                  /* WP_TEND_* */
    uint8_t  before, after;          /* the first trainee's byte (every trainee moves by the same amount) */
    int16_t  tried, plus_won, minus_won, same;
    char     why[200];               /* one plain line: what changed and why */
} WpTrainTend;

enum { WP_TRS_TRAIN = 0, WP_TRS_EVAL_BEFORE, WP_TRS_EVAL_AFTER, WP_TRS_DONE };

typedef struct {
    WpDrill       d;
    WpMatchConfig cfg;               /* team 0 = the squad as it was (squad_on[0] set) */
    uint64_t      seed;
    int           reps, rep, n_eval, eval_i, stage, variant;
    int           n_tr;
    uint8_t       tr[WP_TEND_N];
    int32_t       delta16[WP_TEND_N]; /* the shared change so far, sixteenths of a byte */
    int32_t       sum16[WP_TEND_N];   /* its running total over the second half (the result is that average) */
    int32_t       n_sum;
    int32_t       r_plus;            /* the + variant's reward (while the - one runs) */
    WpTrainTend   res[WP_TEND_N];    /* per trained tendency (index into tr) */
    uint16_t      out_before[WP_DO_N], out_after[WP_DO_N];
    int32_t       rew_before, rew_after;
    uint32_t      ticks;             /* sim ticks played (speed measurement) */
    WpDrillRep    rr;                /* the rep in progress */
} WpTrain;

/* cfg: the match config whose team-0 squad is trained (squad_on[0] must be set; 7v7) */
void wp_train_begin(WpTrain *t, const WpDrill *d, const WpMatchConfig *cfg, int reps, uint64_t seed);
int  wp_train_run(WpTrain *t, uint32_t tick_budget);   /* play about this many ticks; 1 = finished */
int  wp_train_progress(const WpTrain *t);               /* 0..1000 */
/* the squad's tendencies after training (trainees moved, everyone else as given) */
void wp_train_result(const WpTrain *t, uint8_t tend[WP_MAX_PER_SIDE][WP_TEND_N]);
const char *wp_train_more(int which);                   /* "a claim-happier keeper" (the + side of a tendency) */
/* the default squad: the game's 7v7 team 0 as generated (sim_config_7v7, its seed), every tendency at instinct (50) */
void wp_squad_default(uint8_t stats[WP_MAX_PER_SIDE][WP_STAT_N], uint8_t tend[WP_MAX_PER_SIDE][WP_TEND_N]);
#endif
