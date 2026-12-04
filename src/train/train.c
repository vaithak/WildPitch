/* train.c - the learning rule (CP1.0, D-067). For every rep:
 *   1. pick the tendency to probe (round robin over what the drill trains);
 *   2. build the scene from the rep's seed and play it TWICE: once with that tendency some bytes above where training
 *      has it now, once the same below (T_TRAIN_PROBE_MAX at the start narrowing to T_TRAIN_PROBE_MIN at the end) (every other trained tendency at its current value) - the same scene,
 *      the same random draws, so the only difference is the tendency (common random numbers);
 *   3. move it toward the better of the two by the reward difference x a learning rate (capped per rep), clamped to
 *      the byte range. A finite-difference / evolution-strategy step, with integers only.
 * Every trainee moves by the same shared amount (a team drill trains the unit). The tally of which side won each probe
 * is the explanation the results screen shows. Then a before / after check plays fresh scenes with the old bytes and
 * the new ones and counts outcomes. */
#include <stdio.h>
#include <string.h>
#include "train/train.h"
#include "sim/tuning.h"

static const char *const MORE[WP_TEND_N] = {
    "a keeper standing further off his line", "a readier sweeper", "a longer-ranging sweeper", "a claim-happier keeper",
    "a punch-first keeper", "a keeper quicker to rush out", "a shoot-first finisher", "a placer (not a blaster)",
    "a higher press", "a tighter-biting press", "a riskier passer", "a wider support",
};
const char *wp_train_more(int w) { return w >= 0 && w < WP_TEND_N ? MORE[w] : "?"; }

static uint64_t mix(uint64_t a, uint64_t b) {
    uint64_t z = a * 0x9E3779B97F4A7C15ULL + b + 0x632BE59BD9B4E019ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}
static int clampb(int v) { return v < 0 ? 0 : v > 100 ? 100 : v; }
static int round16(int32_t v) { return v >= 0 ? (int)((v + 8) / 16) : -(int)((-v + 8) / 16); }

/* how far the probes reach: wide at first (the overall trend shows through the noise), narrowing to fine-tune (an
 * evolution-strategy step-size schedule) */
static int probe_size(const WpTrain *t) {
    return T_TRAIN_PROBE_MAX - (T_TRAIN_PROBE_MAX - T_TRAIN_PROBE_MIN) * t->rep / (t->reps > 1 ? t->reps - 1 : 1);
}

/* the config of a variant: trainees' trained bytes = start + shared change, the probed one +- probe (sign 0: none) */
static void variant(const WpTrain *t, WpMatchConfig *c, int probe_k, int sign) {
    *c = t->cfg;
    for (int k = 0; k < WP_MAX_PER_SIDE; k++) {
        if (!(t->d.trainees & (1u << k))) continue;
        for (int m = 0; m < t->n_tr; m++) {
            int w = t->tr[m], v = t->cfg.squad_tend[0][k][w] + round16(t->delta16[m]);
            if (m == probe_k) v += sign * probe_size(t);
            c->squad_tend[0][k][w] = (uint8_t)clampb(v);
        }
    }
}

/* which trained tendency (index into t->tr) rep `rep` probes: one its scene can teach */
static int probe_of(const WpTrain *t, int rep) {
    int w = drill_probe(&t->d, rep);
    for (int m = 0; m < t->n_tr; m++) if (t->tr[m] == w) return m;
    return 0;
}

static int first_trainee(const WpTrain *t) {
    for (int k = 0; k < WP_MAX_PER_SIDE; k++) if (t->d.trainees & (1u << k)) return k;
    return 0;
}

void wp_train_begin(WpTrain *t, const WpDrill *d, const WpMatchConfig *cfg, int reps, uint64_t seed) {
    memset(t, 0, sizeof *t);
    t->d = *d;
    t->cfg = *cfg;
    t->cfg.squad_on[0] = 1;
    t->seed = seed;
    t->reps = reps < 1 ? 1 : reps;
    t->n_tr = drill_trained(d, t->tr);
    t->n_eval = t->reps / 2 < T_TRAIN_EVAL_MIN ? T_TRAIN_EVAL_MIN : t->reps / 2 > T_TRAIN_EVAL_MAX ? T_TRAIN_EVAL_MAX : t->reps / 2;
    int k0 = first_trainee(t);
    for (int m = 0; m < t->n_tr; m++) {
        t->res[m].which = t->tr[m];
        t->res[m].before = t->res[m].after = t->cfg.squad_tend[0][k0][t->tr[m]];
    }
    t->stage = WP_TRS_TRAIN;
    t->variant = 0;
    WpMatchConfig c;
    variant(t, &c, probe_of(t, 0), +1);
    drill_rep_begin(&t->rr, &t->d, &c, mix(t->seed, 0), 0);
}

static void explain(WpTrain *t) {
    int k0 = first_trainee(t);
    for (int m = 0; m < t->n_tr; m++) {
        WpTrainTend *r = &t->res[m];
        r->after = (uint8_t)clampb(t->cfg.squad_tend[0][k0][r->which] + round16(t->delta16[m]));
        const char *noun = wp_drill_scene_noun(t->d.drill);
        int moved = r->after - r->before;
        if (r->plus_won + r->minus_won == 0)
            snprintf(r->why, sizeof r->why, "%s stays %d: it never changed how a %s ended (%d tried).",
                     sim_tend_name(r->which), r->after, noun, r->tried);
        else if (moved > 2 || moved < -2) {
            int against = moved > 0 ? r->plus_won <= r->minus_won : r->plus_won >= r->minus_won;
            snprintf(r->why, sizeof r->why, "%s %d -> %d: on the same %s, %s did better %d times, worse %d (%d no difference)%s",
                     sim_tend_name(r->which), r->before, r->after, noun, wp_train_more(r->which), r->plus_won,
                     r->minus_won, r->same, against ? " - its wins were bigger than its losses." : ".");
        }
        else
            snprintf(r->why, sizeof r->why, "%s stays about %d: %s won %d and lost %d of %d tries - no clear gain.",
                     sim_tend_name(r->which), r->after, wp_train_more(r->which), r->plus_won, r->minus_won, r->tried);
    }
}

/* the rep in progress has finished: book it, start the next one */
static void next(WpTrain *t) {
    WpMatchConfig c;
    int32_t rw = t->rr.reward;
    if (t->stage == WP_TRS_TRAIN) {
        int m = probe_of(t, t->rep);
        if (t->variant == 0) {                        /* + done: the - variant of the same scene */
            t->r_plus = rw;
            t->variant = 1;
            variant(t, &c, m, -1);
            drill_rep_begin(&t->rr, &t->d, &c, mix(t->seed, (uint64_t)t->rep), t->rep);
            return;
        }
        int32_t diff = t->r_plus - rw;                /* + minus - */
        WpTrainTend *r = &t->res[m];
        r->tried++;
        if (diff > 0) r->plus_won++; else if (diff < 0) r->minus_won++; else r->same++;
        int32_t step = diff * T_TRAIN_LR_NUM / T_TRAIN_LR_DEN;
        if (step > T_TRAIN_STEP_MAX) step = T_TRAIN_STEP_MAX;
        if (step < -T_TRAIN_STEP_MAX) step = -T_TRAIN_STEP_MAX;
        t->delta16[m] += step;
        {   /* keep the change inside the byte range for the first trainee (the shared change is what moves) */
            int k0 = first_trainee(t), base = t->cfg.squad_tend[0][k0][t->tr[m]];
            if (base * 16 + t->delta16[m] > 1600) t->delta16[m] = 1600 - base * 16;
            if (base * 16 + t->delta16[m] < 0) t->delta16[m] = -base * 16;
        }
        t->rep++;
        t->variant = 0;
        if (2 * t->rep > t->reps) {                   /* the second half: average where it has been (Polyak) */
            for (int q = 0; q < t->n_tr; q++) t->sum16[q] += t->delta16[q];
            t->n_sum++;
        }
        if (t->rep == t->reps && t->n_sum)            /* the result: settled, not the last random step */
            for (int q = 0; q < t->n_tr; q++) t->delta16[q] = t->sum16[q] / t->n_sum;
        if (t->rep < t->reps) {
            variant(t, &c, probe_of(t, t->rep), +1);
            drill_rep_begin(&t->rr, &t->d, &c, mix(t->seed, (uint64_t)t->rep), t->rep);
            return;
        }
        explain(t);
        t->stage = WP_TRS_EVAL_BEFORE;
        t->eval_i = 0;
        c = t->cfg;                                   /* before: the squad as it came */
        drill_rep_begin(&t->rr, &t->d, &c, mix(t->seed ^ 0xE7A1C0DEULL, 0), 0);
        return;
    }
    if (t->stage == WP_TRS_EVAL_BEFORE || t->stage == WP_TRS_EVAL_AFTER) {
        int after = t->stage == WP_TRS_EVAL_AFTER;
        (after ? t->out_after : t->out_before)[t->rr.outcome]++;
        if (after) t->rew_after += rw; else t->rew_before += rw;
        if (++t->eval_i >= t->n_eval) {
            if (after) { t->stage = WP_TRS_DONE; return; }
            t->stage = WP_TRS_EVAL_AFTER;
            t->eval_i = 0;
        }
        if (t->stage == WP_TRS_EVAL_AFTER) variant(t, &c, -1, 0); else c = t->cfg;
        drill_rep_begin(&t->rr, &t->d, &c, mix(t->seed ^ 0xE7A1C0DEULL, (uint64_t)t->eval_i), t->eval_i);
    }
}

int wp_train_run(WpTrain *t, uint32_t budget) {
    uint32_t used = 0;
    while (t->stage != WP_TRS_DONE && used < budget) {
        int chunk = 60;
        int fin = drill_rep_step(&t->rr, chunk);
        used += (uint32_t)chunk;
        t->ticks += (uint32_t)chunk;
        if (fin) next(t);
    }
    return t->stage == WP_TRS_DONE;
}

int wp_train_progress(const WpTrain *t) {
    int total = 2 * t->reps + 2 * t->n_eval, done;
    if (t->stage == WP_TRS_TRAIN) done = 2 * t->rep + t->variant;
    else if (t->stage == WP_TRS_EVAL_BEFORE) done = 2 * t->reps + t->eval_i;
    else if (t->stage == WP_TRS_EVAL_AFTER) done = 2 * t->reps + t->n_eval + t->eval_i;
    else done = total;
    return total ? done * 1000 / total : 1000;
}

void wp_train_result(const WpTrain *t, uint8_t tend[WP_MAX_PER_SIDE][WP_TEND_N]) {
    WpMatchConfig c;
    variant(t, &c, -1, 0);
    memcpy(tend, c.squad_tend[0], sizeof c.squad_tend[0]);
}

void wp_squad_default(uint8_t stats[WP_MAX_PER_SIDE][WP_STAT_N], uint8_t tend[WP_MAX_PER_SIDE][WP_TEND_N]) {
    static SimState s;                                 /* (3.5 KB: off the stack; training is single-threaded) */
    WpMatchConfig c = sim_config_7v7();
    sim_init(&s, &c);
    memset(stats, 50, (size_t)WP_MAX_PER_SIDE * WP_STAT_N);
    memset(tend, 50, (size_t)WP_MAX_PER_SIDE * WP_TEND_N);
    for (int k = 0; k < s.n_per_side; k++) memcpy(stats[k], s.stats[k], WP_STAT_N);
}
