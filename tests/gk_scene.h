/* gk_scene.h - scripted keeper scenes (CP0.7) shared by tests and the pose check: 7v7, rules off, team 1's keeper
 * (index n, AI) defends the +x goal; everyone else is parked off the pitch and put back there every tick (test-side
 * writes, so the AI can't wander in) except the players a scene places. */
#ifndef WP_GK_SCENE_H
#define WP_GK_SCENE_H
#include <string.h>
#include "sim/sim_internal.h"

typedef struct {
    SimState s;
    fv2 park[WP_MAX_PLAYERS];
    uint8_t free_[WP_MAX_PLAYERS];   /* 1 = not reset (the keeper, placed attackers) */
} GkScene;

static inline void gk_scene_init(GkScene *g, int preset, uint8_t rules) {
    WpMatchConfig c = sim_config_7v7();
    c.rules = rules;
    c.stats_mode = WP_STATS_NEUTRAL;
    c.gk_style[1] = (uint8_t)preset;
    sim_init(&g->s, &c);
    for (int k = 0; k < WP_MAX_SEATS; k++) g->s.seat_player[k] = -1;
    memset(g->free_, 0, sizeof g->free_);
    int n = g->s.n_per_side;
    for (int i = 0; i < 2 * n; i++) g->park[i] = fv2_make(FX(-30.0) + i * FX(2.5), FX(60.0));
    g->free_[n] = 1;
    g->s.players[n].pos = fv2_make(g->s.pitch.length / 2 - FX(1.0), 0);   /* his corner spot */
    g->s.players[n].facing = 32768;
    g->s.phase = WP_PHASE_PLAY;
    g->s.restart_kind = 0;
}

/* put an outfield player of team t at `at`, standing (he moves by the AI from then on) */
static inline int gk_scene_place(GkScene *g, int team, int k, fv2 at) {
    int i = team * g->s.n_per_side + k;
    g->free_[i] = 1;
    g->s.players[i].pos = at;
    g->s.players[i].vel = fv2_make(0, 0);
    return i;
}

/* a lofted ball by team 0's player 3 from `from` toward `to`, landing `beyond` m past it (vz up) */
static inline void gk_scene_cross(GkScene *g, fv2 from, fv2 to, fx vz, fx beyond) {
    WpBall *b = &g->s.ball;
    fv2 d = fv2_sub(to, from);
    fx len = fv2_len(d);
    fx vh = ball_lob_speed_for(len + beyond, vz);
    memset(b, 0, sizeof *b);
    b->pos = from; b->z = FX(0.2); b->vz = vz;
    b->vel = fv2_scale(d, fx_div(vh, len));
    b->owner = -1; b->last_touch = 3;
}

static inline void gk_scene_step_in(GkScene *g, const WpInput *in) {
    for (int i = 0; i < 2 * g->s.n_per_side; i++)
        if (!g->free_[i]) { g->s.players[i].pos = g->park[i]; g->s.players[i].vel = fv2_make(0, 0); }
    sim_step(&g->s, in);
}
static inline void gk_scene_step(GkScene *g) {
    WpInput in; memset(&in, 0, sizeof in);
    for (int i = 0; i < 2 * g->s.n_per_side; i++)
        if (!g->free_[i]) { g->s.players[i].pos = g->park[i]; g->s.players[i].vel = fv2_make(0, 0); }
    sim_step(&g->s, &in);
}
#endif
