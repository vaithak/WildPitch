/* press_metrics.h - pressing counters for AI-vs-AI matches (CP1.0, the Phase 1 gate proxy; frozen definitions).
 * Per team, in that team's own attack frame ("high" = the ball in the half it attacks):
 *   press_starts / _high   a player's ai_act becomes AI_PRESS (he goes to close the carrier) / with the ball high
 *   press_ticks / _high    player-ticks spent pressing (how many men press, how long) / high
 *   regains / _high        the ball comes to one of its players' feet or hands from the other team / high
 *   goals                  goals scored */
#ifndef WP_PRESS_METRICS_H
#define WP_PRESS_METRICS_H
#include <string.h>
#include "sim/sim_internal.h"
#include "sim/brain_internal.h"

typedef struct {
    long press_starts[2], press_starts_high[2], press_ticks[2], press_ticks_high[2];
    long regains[2], regains_high[2], goals[2], ticks;
} PressStats;
typedef struct { uint8_t act[WP_MAX_PLAYERS]; int last_team; } PressTrack;

static inline void press_reset(PressTrack *t) { memset(t, 0, sizeof *t); t->last_team = -1; }

static inline void press_update(PressStats *a, PressTrack *t, const SimState *s) {
    int n = s->n_per_side;
    a->ticks++;
    for (int i = 0; i < 2 * n; i++) {
        int tm = i / n, high = s->ball.pos.x * team_dir(s, tm) > 0;
        uint8_t act = s->players[i].ai_act;
        if (act == AI_PRESS) { a->press_ticks[tm]++; if (high) a->press_ticks_high[tm]++; }
        if (act == AI_PRESS && t->act[i] != AI_PRESS) { a->press_starts[tm]++; if (high) a->press_starts_high[tm]++; }
        t->act[i] = act;
    }
    if (s->ball.owner >= 0) {
        int tm = s->players[s->ball.owner].team;
        if (t->last_team >= 0 && tm != t->last_team && s->phase == WP_PHASE_PLAY && !s->restart_kind) {
            a->regains[tm]++;
            if (s->ball.pos.x * team_dir(s, tm) > 0) a->regains_high[tm]++;
        }
        t->last_team = tm;
    }
    if (s->phase != WP_PHASE_PLAY) t->last_team = -1;   /* a restart is not a regain */
    if (s->events & WP_EV_GOAL) {
        int lt = s->ball.last_touch >= 0 ? s->players[s->ball.last_touch].team : 0;
        /* the scorer: the team whose goal it isn't (own goals count for the other side) */
        int into1 = s->ball.pos.x * team_dir(s, 0) > 0;
        a->goals[into1 ? 0 : 1]++;
        (void)lt;
    }
}

static inline void press_add(PressStats *a, const PressStats *b) {
    for (int t = 0; t < 2; t++) {
        a->press_starts[t] += b->press_starts[t]; a->press_starts_high[t] += b->press_starts_high[t];
        a->press_ticks[t] += b->press_ticks[t]; a->press_ticks_high[t] += b->press_ticks_high[t];
        a->regains[t] += b->regains[t]; a->regains_high[t] += b->regains_high[t]; a->goals[t] += b->goals[t];
    }
    a->ticks += b->ticks;
}
#endif
