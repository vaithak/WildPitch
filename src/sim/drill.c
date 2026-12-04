/* drill.c - training drills (CP1.0, D-066): scenario generators + outcome measures; see drill.h.
 * Every scene is a 7v7 sim with all players on the AI (no seats). Team 0 is the squad being trained and defends the
 * -x goal (first half). Players a scene doesn't use are parked off the pitch in the other half and put back every tick
 * (tests/gk_scene.h's trick); some scenes first SETTLE: the ball held still for a moment so the keeper takes his own
 * resting depth (his depth byte must matter) before the delivery. One RNG draw per statement (CLAUDE.md). */
#include <string.h>
#include "sim/drill.h"
#include "sim/sim_internal.h"

/* ---- names (the UI shows these) ---- */
static const char *const DRILL_NAME[WP_DRILL_N] = {"Keeper: crosses & 1v1s", "Finishing", "Pressing trigger", "Rondo / passing"};
static const char *const KNOB_NAME[WP_DRILL_N][WP_DRILL_KNOBS] = {
    {"Crosses", "Behind the line"}, {"Where", "Team-mate"}, {"They build from", "Their passing"}, {"Their press", "We value"},
};
static const char *const KNOB_OPT[WP_DRILL_N][WP_DRILL_KNOBS][4] = {
    {{"None", "Six-yard box", "Penalty spot", 0}, {"None", "Through balls", "1v1 dribbles", "Chips from range"}},
    {{"Central", "Wide angle", "Mixed", 0}, {"None", "Free in the middle", "Marked in the middle", 0}},
    {{"Their box", "Midfield", 0, 0}, {"Patient", "Normal", "Direct", 0}},
    {{"Light", "Normal", "Heavy", 0}, {"Keep the ball", "Break lines", 0, 0}},
};
static const char *const NOUN[WP_DRILL_N] = {"delivery", "chance", "build-up", "possession"};
static const char *const OUTCOME[WP_DO_N] = {
    "nothing", "conceded", "keeper held it", "keeper got there", "they won it", "our defender won it", "scored",
    "saved", "missed / wasted", "lost it", "won back high", "won back", "bypassed", "kept it", "broke the lines",
};

const char *wp_drill_name(int d) { return d >= 0 && d < WP_DRILL_N ? DRILL_NAME[d] : "?"; }
const char *wp_drill_knob_name(int d, int k) { return d >= 0 && d < WP_DRILL_N && k >= 0 && k < WP_DRILL_KNOBS ? KNOB_NAME[d][k] : ""; }
int wp_drill_knob_count(int d, int k) {
    int n = 0;
    if (d < 0 || d >= WP_DRILL_N || k < 0 || k >= WP_DRILL_KNOBS) return 0;
    while (n < 4 && KNOB_OPT[d][k][n]) n++;
    return n;
}
const char *wp_drill_knob_option(int d, int k, int v) {
    return v >= 0 && v < wp_drill_knob_count(d, k) ? KNOB_OPT[d][k][v] : "?";
}
const char *wp_drill_scene_noun(int d) { return d >= 0 && d < WP_DRILL_N ? NOUN[d] : "rep"; }
const char *wp_drill_outcome_name(int o) { return o >= 0 && o < WP_DO_N ? OUTCOME[o] : "?"; }
int wp_drill_team_drill(int d) { return d == WP_DRILL_PRESSING || d == WP_DRILL_RONDO; }

void drill_default(WpDrill *d, int drill) {
    memset(d, 0, sizeof *d);
    d->drill = (uint8_t)drill;
    switch (drill) {
    case WP_DRILL_KEEPER:    d->knob[0] = 1; d->knob[1] = 1; d->trainees = 1u << 0; break;   /* six-yard + through */
    case WP_DRILL_FINISHING: d->knob[0] = 2; d->knob[1] = 1; d->trainees = 1u << 6; break;   /* the striker */
    case WP_DRILL_PRESSING:  d->knob[0] = 1; d->knob[1] = 1; d->trainees = 0x7Eu; break;     /* every outfielder */
    default:                 d->knob[0] = 1; d->knob[1] = 0; d->trainees = 0x7Eu; break;
    }
}

/* the keeper drill's scene kinds for a setup, in rep order */
static int keeper_kinds(const WpDrill *d, int kinds[3]) {
    int nk = 0;
    if (d->knob[0] == 1) kinds[nk++] = WP_DK_CROSS_SIX;
    if (d->knob[0] == 2) kinds[nk++] = WP_DK_CROSS_SPOT;
    if (d->knob[1] == 1) kinds[nk++] = WP_DK_THROUGH;
    if (d->knob[1] == 2) kinds[nk++] = WP_DK_DRIBBLE;
    if (d->knob[1] == 3) kinds[nk++] = WP_DK_CHIP;
    if (!nk) kinds[nk++] = WP_DK_CROSS_SIX;
    return nk;
}

/* what each scene kind can teach (the punch byte is left alone: no scene here ever turned on catch vs punch) */
static int kind_tends(int kind, uint8_t out[4]) {
    switch (kind) {
    case WP_DK_CROSS_SIX: case WP_DK_CROSS_SPOT: out[0] = WP_TEND_CLAIM; return 1;
    case WP_DK_THROUGH: out[0] = WP_TEND_DEPTH; out[1] = WP_TEND_SWEEP; out[2] = WP_TEND_RANGE; return 3;
    case WP_DK_DRIBBLE: out[0] = WP_TEND_RUSH; out[1] = WP_TEND_DEPTH; return 2;
    case WP_DK_CHIP: out[0] = WP_TEND_DEPTH; return 1;
    case WP_DK_CENTRAL: case WP_DK_WIDE: out[0] = WP_TEND_SHOOT; out[1] = WP_TEND_PLACE; return 2;
    case WP_DK_PRESS: out[0] = WP_TEND_PRESS_HEIGHT; out[1] = WP_TEND_PRESS_BITE; return 2;
    default: out[0] = WP_TEND_PASS_RISK; out[1] = WP_TEND_SUPPORT; return 2;
    }
}

static int scene_kind(const WpDrill *d, int index) {
    int kinds[3];
    switch (d->drill) {
    case WP_DRILL_KEEPER: { int nk = keeper_kinds(d, kinds); return kinds[index % nk]; }
    case WP_DRILL_FINISHING: return d->knob[0] == 1 || (d->knob[0] == 2 && (index & 1)) ? WP_DK_WIDE : WP_DK_CENTRAL;
    case WP_DRILL_PRESSING: return WP_DK_PRESS;
    default: return WP_DK_RONDO;
    }
}

int drill_trained(const WpDrill *d, uint8_t out[WP_TEND_N]) {
    int n = 0, nk, kinds[3];
    if (d->drill == WP_DRILL_KEEPER) nk = keeper_kinds(d, kinds);
    else { kinds[0] = scene_kind(d, 0); kinds[1] = scene_kind(d, 1); nk = 2; }
    for (int k = 0; k < nk; k++) {
        uint8_t t[4];
        int m = kind_tends(kinds[k], t);
        for (int j = 0; j < m; j++) {
            int seen = 0;
            for (int q = 0; q < n; q++) seen |= out[q] == t[j];
            if (!seen) out[n++] = t[j];
        }
    }
    return n;
}

int drill_probe(const WpDrill *d, int index) {
    int nk = 1, kinds[3];
    uint8_t t[4];
    if (d->drill == WP_DRILL_KEEPER) nk = keeper_kinds(d, kinds);
    int m = kind_tends(scene_kind(d, index), t);
    return t[(index / nk) % m];
}

/* ---- scene helpers ---- */
static fx U(SimState *s, fx lo, fx hi) { return lo + fx_mul(wp_rng_fx01(&s->rng), hi - lo); }
static int coin(SimState *s) { return wp_rng_range(&s->rng, 2) ? 1 : -1; }

static void put(WpDrillRep *r, int i, fv2 at, fv2 vel, fv2 look) {
    WpPlayer *p = &r->s.players[i];
    p->pos = at; p->vel = vel;
    fv2 d = fv2_sub(look, at);
    if (d.x || d.y) p->facing = fx_atan2(d.y, d.x);
    r->park &= ~(1u << i);
}
static void hold(WpDrillRep *r, int i) { r->freeze |= 1u << i; r->at[i] = r->s.players[i].pos; }

static void ball_at_feet(WpDrillRep *r, int i) {
    WpBall *b = &r->s.ball;
    const WpPlayer *p = &r->s.players[i];
    memset(b, 0, sizeof *b);
    b->pos = fv2_add(p->pos, fv2_from_angle(p->facing, FX(0.35)));
    b->vel = p->vel;
    b->owner = (int8_t)i; b->last_touch = (int8_t)i;
}

/* every player parked off the pitch (y beyond the touchline) in the half away from his own goal */
static void park_all(WpDrillRep *r) {
    SimState *s = &r->s;
    int n = s->n_per_side;
    fx hw = s->pitch.width / 2;
    for (int i = 0; i < 2 * n; i++) {
        int t = i / n;
        r->at[i] = fv2_make(t == 0 ? FX(20.0) + FX_INT(i) : -FX(20.0) - FX_INT(i), hw + FX(12.0) + FX_INT(2 * i));
        s->players[i].pos = r->at[i];
        s->players[i].vel = fv2_make(0, 0);
    }
    r->park = (1u << (2 * n)) - 1;
}

/* ---- keeper drill (our keeper = player 0, goal at -hl) ---- */
static void keeper_scene(WpDrillRep *r, int index) {
    SimState *s = &r->s;
    int n = s->n_per_side;
    fx hl = s->pitch.length / 2;
    r->kind = (uint8_t)scene_kind(&r->d, index);
    park_all(r);
    int side = coin(s);
    fv2 goal = fv2_make(-hl, 0);
    put(r, 0, fv2_make(-hl + FX(2.0), 0), fv2_make(0, 0), fv2_make(0, 0));   /* our keeper: settles from here */
    if (r->kind == WP_DK_CROSS_SIX || r->kind == WP_DK_CROSS_SPOT) {
        fx fx_ = U(s, FX(9.0), FX(14.0)), fy = U(s, FX(13.0), FX(19.0));
        fv2 from = fv2_make(-hl + fx_, fy * side);
        fx dx, dy;
        if (r->kind == WP_DK_CROSS_SIX) { dx = U(s, FX(2.5), FX(5.0)); dy = U(s, -FX(2.5), FX(2.5)); }
        else { dx = U(s, FX(6.5), FX(10.0)); dy = U(s, -FX(3.0), FX(3.0)); }
        fv2 drop = fv2_make(-hl + dx, dy);
        fx a1x = U(s, FX(3.0), FX(6.0)), a1y = U(s, 0, FX(2.5));
        fx a2x = U(s, FX(4.0), FX(8.0)), a2y = U(s, FX(2.0), FX(5.0));
        fx m1 = U(s, -FX(1.5), FX(1.5)), m2 = U(s, -FX(1.5), FX(1.5));
        fx vz = U(s, FX(6.5), FX(8.5)), beyond = U(s, 0, FX(1.5));
        int crosser = n + 3, a1 = n + 6, a2 = n + 5;
        /* the near man attacks the drop from 3-6 m out (running on the cross), loosely marked; a far-post man */
        fv2 p1 = fv2_make(drop.x + a1x, drop.y + a1y * side), p2 = fv2_make(-hl + a2x, -a2y * side);
        put(r, crosser, from, fv2_make(0, 0), goal);
        put(r, a1, p1, fv2_make(0, 0), drop);
        put(r, a2, p2, fv2_make(0, 0), drop);
        /* the near man has lost his marker (that's the keeper's ball to win or leave); the far man is marked */
        put(r, 1, fv2_make(p1.x + FX(2.5), p1.y + m1 * 2), fv2_make(0, 0), from);
        put(r, 2, fv2_make(p2.x + FX(0.5), p2.y + (m2 >= 0 ? m2 + FX(0.8) : m2 - FX(0.8))), fv2_make(0, 0), from);
        hold(r, crosser); hold(r, a1); hold(r, a2); hold(r, 1); hold(r, 2);
        if (r->kind == WP_DK_CROSS_SPOT) r->park |= 3u << 1;   /* the spot ball is the runners against the keeper */
        r->holder = (int8_t)crosser;
        r->launch_from = (int8_t)crosser;
        fv2 d = fv2_sub(drop, from);
        fx len = fv2_len(d), vh = ball_lob_speed_for(len + beyond, vz);
        r->launch_pos = from; r->launch_vel = fv2_scale(d, fx_div(vh, len)); r->launch_vz = vz;
        r->runner = (int8_t)a1;
        r->runner_vel = fv2_scale(fv2_norm(fv2_sub(drop, p1)), FX(4.0));
        r->launch_meet = drop;
        r->settle = 60;
        r->t_max = 360;
    } else if (r->kind == WP_DK_THROUGH) {
        fx px = U(s, FX(40.0), FX(48.0)), py = U(s, -FX(6.0), FX(6.0));
        fx ax = U(s, FX(26.0), FX(31.0)), ay = U(s, -FX(8.0), FX(8.0));
        fx bx = U(s, FX(19.0), FX(23.0)), d1 = U(s, FX(3.0), FX(7.0)), d2 = U(s, FX(8.0), FX(12.0));
        fx roll = U(s, FX(6.0), FX(13.0)), ly = U(s, -FX(2.0), FX(2.0));
        int passer = n + 4, a = n + 6;
        put(r, passer, fv2_make(-hl + px, py), fv2_make(0, 0), goal);
        put(r, a, fv2_make(-hl + ax, ay), fv2_make(0, 0), goal);
        /* the back line is level with the runner (he's on the shoulder): the ball goes in behind them */
        put(r, 1, fv2_make(-hl + ax - FX(0.5), ay + d1 * side), fv2_make(0, 0), fv2_make(-hl + px, py));
        put(r, 2, fv2_make(-hl + ax - FX(0.5), ay - d2 * side), fv2_make(0, 0), fv2_make(-hl + px, py));
        hold(r, passer); hold(r, a); hold(r, 1); hold(r, 2);
        r->holder = (int8_t)passer;
        r->launch_from = (int8_t)passer;
        r->launch_pos = fv2_make(-hl + bx + FX(1.0), ay + ly);
        fv2 dir = fv2_norm(fv2_sub(fv2_make(-hl, 0), r->launch_pos));
        r->launch_vel = fv2_scale(dir, ball_roll_speed_for(roll));
        r->launch_vz = 0;
        r->runner = (int8_t)a;
        r->launch_meet = fv2_add(r->launch_pos, fv2_scale(dir, roll));
        r->runner_vel = fv2_scale(fv2_norm(fv2_sub(r->launch_meet, r->at[a])), FX(6.0));
        r->settle = 90;
        r->t_max = 360;
    } else {                                              /* 1v1 dribble / chip: a carrier 22-30 m out */
        fx cx = U(s, FX(22.0), FX(30.0)), cy = U(s, -FX(6.0), FX(6.0));
        fx gy = U(s, -FX(1.5), FX(1.5)), vz = U(s, FX(6.5), FX(8.0)), dx = U(s, FX(3.0), FX(5.0));
        int c = n + 6;
        put(r, c, fv2_make(-hl + cx, cy), fv2_make(0, 0), goal);
        put(r, 2, fv2_make(-hl + cx + dx, cy + FX(1.0) * side), fv2_make(0, 0), goal);   /* a defender chasing */
        hold(r, c); hold(r, 2);
        r->holder = (int8_t)c;
        r->launch_from = (int8_t)c;
        if (r->kind == WP_DK_CHIP) {
            fv2 to = fv2_make(-hl, gy);
            fv2 d = fv2_sub(to, fv2_make(-hl + cx - FX(0.4), cy));
            fx len = fv2_len(d), vh = ball_lob_speed_for(len + FX(0.5), vz);
            r->launch_pos = fv2_make(-hl + cx - FX(0.4), cy);
            r->launch_vel = fv2_scale(d, fx_div(vh, len));
            r->launch_vz = vz;
        } else {
            r->launch_vz = -1;                            /* release him with it at his feet, running at goal */
            r->runner = (int8_t)c;
            r->runner_vel = fv2_scale(fv2_norm(fv2_sub(goal, r->at[c])), FX(4.5));
        }
        r->settle = 60;
        r->t_max = 360;
    }
}

/* ---- finishing (our shooter attacks +hl; their keeper = player n) ---- */
static void finishing_scene(WpDrillRep *r, int index) {
    SimState *s = &r->s;
    int n = s->n_per_side;
    fx hl = s->pitch.length / 2;
    r->kind = (uint8_t)scene_kind(&r->d, index);
    int wide = r->kind == WP_DK_WIDE;
    park_all(r);
    int side = coin(s);
    fx px, py;
    if (wide) { px = U(s, FX(6.0), FX(12.0)); py = U(s, FX(6.5), FX(10.0)); }
    else { px = U(s, FX(12.0), FX(19.0)); py = U(s, 0, FX(3.0)); }
    fx dfx = U(s, FX(1.0), FX(3.0)), dfy = U(s, FX(3.0), FX(5.0));
    fx mx = U(s, FX(6.0), FX(9.0)), my = U(s, FX(1.0), FX(3.0));
    fv2 goal = fv2_make(hl, 0), P = fv2_make(hl - px, py * side);
    /* the shooter: the first trainee on an outfield slot (rotating when several are drilled) */
    int slots[WP_MAX_PER_SIDE], ns = 0;
    for (int k = 1; k < n; k++) if (r->d.trainees & (1u << k)) slots[ns++] = k;
    int me = ns ? slots[index % ns] : n - 1;
    int mate = me == n - 2 ? n - 1 : n - 2;
    r->trainee = (int8_t)me;
    put(r, me, P, fv2_scale(fv2_norm(fv2_sub(goal, P)), FX(3.0)), goal);
    ball_at_feet(r, me);
    fv2 kp = fv2_add(goal, fv2_scale(fv2_norm(fv2_sub(P, goal)), FX(3.0)));
    put(r, n, kp, fv2_make(0, 0), P);                      /* their keeper, on the line to the ball */
    put(r, n + 1, fv2_make(P.x + dfx, P.y - dfy * side), fv2_make(0, 0), P);   /* a defender closing from the side */
    if (r->d.knob[1]) {
        fv2 M = fv2_make(hl - mx, -my * side);
        put(r, mate, M, fv2_make(0, 0), goal);
        if (r->d.knob[1] == 2) put(r, n + 2, fv2_make(M.x + FX(1.0), M.y), fv2_make(0, 0), M);
    }
    r->last_owner = (int8_t)me;
    r->t_max = 300;
}

/* ---- full-team scenes: pressing (they have it) and rondo (we have it) ---- */
static void team_scene(WpDrillRep *r, int pressing) {
    SimState *s = &r->s;
    int n = s->n_per_side;
    fx hl = s->pitch.length / 2;
    r->kind = (uint8_t)(pressing ? WP_DK_PRESS : WP_DK_RONDO);
    int deep = pressing && r->d.knob[0] == 0;
    fx sh0 = 0, sh1 = 0;
    if (deep) { sh0 = U(s, FX(12.0), FX(18.0)); sh1 = U(s, FX(4.0), FX(8.0)); }
    for (int i = 0; i < 2 * n; i++) {                     /* kick-off shape, shifted toward their goal (+x) */
        fx jx = U(s, -FX(1.5), FX(1.5)), jy = U(s, -FX(1.5), FX(1.5));
        WpPlayer *p = &s->players[i];
        if (p->role == WP_ROLE_KEEPER) continue;
        p->pos = fv2_make(fx_clamp(p->pos.x + (i < n ? sh0 : sh1) + jx, -hl + FX(3.0), hl - FX(3.0)), p->pos.y + jy);
    }
    int car;
    if (pressing) {
        car = deep ? n + 1 : n + 4;
        fx cx = deep ? hl - U(s, FX(10.0), FX(16.0)) : U(s, -FX(4.0), FX(6.0));
        fx cy = U(s, -FX(10.0), FX(10.0));
        put(r, car, fv2_make(cx, cy), fv2_make(0, 0), fv2_make(-hl, 0));
    } else {
        car = 4;
        fx cx = U(s, -FX(6.0), FX(4.0)), cy = U(s, -FX(6.0), FX(6.0));
        put(r, car, fv2_make(cx, cy), fv2_make(0, 0), fv2_make(hl, 0));
    }
    ball_at_feet(r, car);
    int us = pressing ? 1 : 0;                            /* who has it: shapes start right */
    for (int t = 0; t < 2; t++) {
        s->plan[t].poss_fade = t == us ? FX_ONE : 0;
        s->plan[t].last_poss = (int8_t)(t == us);
        s->plan[t].trans_ticks = 600;
    }
    r->last_owner = (int8_t)car;
    r->start_x = r->best_x = s->ball.pos.x;
    r->t_max = 420;
}

void drill_rep_begin(WpDrillRep *r, const WpDrill *d, const WpMatchConfig *cfg_in, uint64_t seed, int index) {
    WpMatchConfig cfg = *cfg_in;
    memset(r, 0, sizeof *r);
    r->d = *d;
    cfg.seed = seed;
    cfg.half_ticks = 0;                                   /* no clock */
    cfg.rules = wp_drill_team_drill(d->drill) ? (uint8_t)(WP_RULE_FOULS | WP_RULE_OFFSIDE) : 0;
    cfg.gk_style[1] = WP_GK_BALANCED;
    if (cfg.stats_mode == WP_STATS_NEUTRAL) cfg.stats_mode = WP_STATS_OWN;
    /* the opposition's tendencies are part of the setup (their passing / their press); instinct otherwise */
    cfg.squad_on[1] = 1;
    cfg.squad_stats_on[1] = 0;
    memset(cfg.squad_tend[1], 50, sizeof cfg.squad_tend[1]);
    for (int k = 1; k < WP_MAX_PER_SIDE; k++) {
        if (d->drill == WP_DRILL_PRESSING) {
            static const uint8_t RISK[3] = {20, 50, 90}, SUP[3] = {30, 50, 80};
            cfg.squad_tend[1][k][WP_TEND_PASS_RISK] = RISK[d->knob[1] % 3];
            cfg.squad_tend[1][k][WP_TEND_SUPPORT] = SUP[d->knob[1] % 3];
        }
        if (d->drill == WP_DRILL_RONDO) {
            static const uint8_t PH[3] = {25, 50, 95}, PB[3] = {25, 50, 90};
            cfg.squad_tend[1][k][WP_TEND_PRESS_HEIGHT] = PH[d->knob[0] % 3];
            cfg.squad_tend[1][k][WP_TEND_PRESS_BITE] = PB[d->knob[0] % 3];
        }
    }
    sim_init(&r->s, &cfg);
    for (int k = 0; k < WP_MAX_SEATS; k++) r->s.seat_player[k] = -1;
    r->s.phase = WP_PHASE_PLAY;
    r->holder = r->trainee = r->launch_from = r->runner = -1;
    r->first = -1;
    r->last_owner = -1;
    switch (d->drill) {
    case WP_DRILL_KEEPER:    keeper_scene(r, index); break;
    case WP_DRILL_FINISHING: finishing_scene(r, index); break;
    case WP_DRILL_PRESSING:  team_scene(r, 1); break;
    default:                 team_scene(r, 0); break;
    }
    if (!r->settle) r->s.events = 0;
}

/* the settle is over: free everyone, play the delivery */
static void launch(WpDrillRep *r) {
    SimState *s = &r->s;
    WpBall *b = &s->ball;
    if (r->holder >= 0 && r->launch_vz >= 0) r->park |= 1u << r->holder;   /* the passer / crosser leaves */
    r->freeze = 0;
    if (r->launch_vz < 0) {                               /* a 1v1: he goes, ball at his feet */
        WpPlayer *p = &s->players[r->runner];
        p->vel = r->runner_vel;
        ball_at_feet(r, r->runner);
        r->last_owner = r->runner;
        return;
    }
    memset(b, 0, sizeof *b);
    b->pos = r->launch_pos; b->vel = r->launch_vel; b->vz = r->launch_vz;
    b->z = r->launch_vz > 0 ? FX(0.2) : 0;
    b->owner = -1; b->last_touch = r->launch_from;
    s->pass_target = -1;
    if (r->runner >= 0) {                                 /* a ball played to the runner: he attacks it as a pass */
        WpSeatInput none = {0, 0, 0};
        s->players[r->runner].vel = r->runner_vel;
        seats_pass_handoff(s, r->launch_from, r->runner, &none, r->launch_meet, FX(1.4), WP_PLAN_RUN);
    }
}

static void keep_parked(WpDrillRep *r) {
    SimState *s = &r->s;
    uint32_t m = r->park | r->freeze;
    for (int i = 0; i < 2 * s->n_per_side; i++)
        if (m & (1u << i)) { s->players[i].pos = r->at[i]; s->players[i].vel = fv2_make(0, 0); }
    if (r->settle && r->holder >= 0) {                    /* the ball stays on the holder's feet */
        WpPlayer *h = &s->players[r->holder];
        h->ai_hold = 0; h->action = WP_ACT_NONE;
        ball_at_feet(r, r->holder);
        s->pass_target = -1;
    }
}

static void finish(WpDrillRep *r, int outcome, int32_t reward) { r->done = 1; r->outcome = (uint8_t)outcome; r->reward += reward; }

/* a shot by `team` struck this tick? */
static int shot_by(const SimState *s, int team) {
    if (!(s->events & WP_EV_KICK)) return 0;
    int j = s->ball.last_touch;
    return j >= 0 && s->players[j].team == team && s->players[j].action == WP_ACT_KICK &&
           (s->players[j].kick.kind == WP_KICK_SHOT || s->players[j].kick.kind == WP_KICK_CHIP);
}

static void judge_keeper(WpDrillRep *r) {
    SimState *s = &r->s;
    const WpBall *b = &s->ball;
    int n = s->n_per_side;
    if (s->events & WP_EV_GOAL) { finish(r, s->score[1] ? WP_DO_CONCEDED : WP_DO_NONE, s->score[1] ? -100 : 0); return; }
    if (b->held && b->owner == 0) { finish(r, WP_DO_GK_CATCH, r->first == 0 || r->first < 0 ? 60 : 30); return; }
    if (r->kind == WP_DK_DRIBBLE || r->kind == WP_DK_CHIP) {          /* he faces the man (or the chip): any touch */
        if (b->last_touch == 0) { finish(r, WP_DO_GK_TOUCH, 45); return; }
        if (b->last_touch >= 1 && b->last_touch < n) { finish(r, WP_DO_OURS, 10); return; }
        if (s->phase != WP_PHASE_PLAY || r->t >= r->t_max) { finish(r, WP_DO_NONE, 0); return; }
        return;
    }
    if (r->first < 0 && b->last_touch >= 0 && b->last_touch != r->launch_from) { r->first = b->last_touch; r->first_t = r->t; }
    int over = s->phase != WP_PHASE_PLAY || r->t >= r->t_max || (r->first >= 0 && r->t >= r->first_t + 150);
    if (!over) return;
    if (r->first == 0) finish(r, WP_DO_GK_TOUCH, 40);
    else if (r->first >= 1 && r->first < n) finish(r, WP_DO_OURS, 20);
    else if (r->first >= n) finish(r, WP_DO_THEIRS, -20);
    else finish(r, WP_DO_NONE, 0);
}

static void judge_finishing(WpDrillRep *r) {
    SimState *s = &r->s;
    const WpBall *b = &s->ball;
    int n = s->n_per_side;
    if (s->events & WP_EV_GOAL) { finish(r, s->score[0] ? WP_DO_SCORED : WP_DO_LOST, s->score[0] ? 100 : -20); return; }
    if (shot_by(s, 0)) r->shot = 1;
    if (b->last_touch == n && r->shot) { finish(r, WP_DO_SAVED, 10); return; }
    if (b->owner >= n || b->last_touch == n) { finish(r, WP_DO_LOST, -20); return; }
    if (s->phase != WP_PHASE_PLAY || r->t >= r->t_max) { finish(r, WP_DO_MISSED, 0); return; }
}

static void judge_team(WpDrillRep *r) {
    SimState *s = &r->s;
    const WpBall *b = &s->ball;
    int n = s->n_per_side, pressing = r->d.drill == WP_DRILL_PRESSING;
    fx hl = s->pitch.length / 2, third = fx_mul(s->pitch.length, FX(0.30));
    int o = b->owner, ot = o >= 0 ? o / n : -1;
    if (pressing) {
        if (s->events & WP_EV_GOAL) { finish(r, s->score[1] ? WP_DO_CONCEDED : WP_DO_REGAIN_HIGH, s->score[1] ? -100 : 60); return; }
        if (ot == 0) {
            int high = b->pos.x > 0;
            int32_t bonus = (int32_t)(r->t_max - r->t) * 30 / r->t_max;
            finish(r, high ? WP_DO_REGAIN_HIGH : WP_DO_REGAIN, 40 + (high ? 30 : 0) + bonus);
            return;
        }
        if (!r->danger && ot == 1 && b->pos.x < -hl + third) { r->danger = 1; r->reward -= 30; }
        if (!r->shot && shot_by(s, 1)) { r->shot = 1; r->reward -= 30; }
        if (s->phase != WP_PHASE_PLAY || r->t >= r->t_max) {
            int fouled = s->restart_kind == WP_RS_FREEKICK || s->restart_kind == WP_RS_PENALTY;
            if (fouled && s->restart_team == 1) r->reward -= 10;
            if (s->phase != WP_PHASE_PLAY && !fouled && s->ball.last_touch >= n) r->reward += 20;   /* they put it out */
            finish(r, r->danger || r->shot ? WP_DO_BYPASSED : WP_DO_NONE, 0);
        }
        return;
    }
    /* rondo: we have it */
    int keep = r->d.knob[1] == 0;
    if (s->events & WP_EV_GOAL) { finish(r, s->score[0] ? WP_DO_BROKE : WP_DO_LOST, s->score[0] ? 80 : -80); return; }
    if (ot == 1) {                                        /* breaking lines accepts losing some: what it gained counts */
        finish(r, WP_DO_LOST, keep ? -80 : -30 + (int32_t)(((int64_t)(r->best_x - r->start_x) * 5) >> FX_SHIFT));
        return;
    }
    if (ot == 0 && o != r->last_owner) { if (keep) r->reward += 10; r->last_owner = (int8_t)o; }
    if (ot == 0 && b->pos.x > r->best_x) r->best_x = b->pos.x;
    if (!keep && ot == 0 && b->pos.x > hl - third) {
        finish(r, WP_DO_BROKE, 100 + (int32_t)(((int64_t)(r->best_x - r->start_x) * 5) >> FX_SHIFT));
        return;
    }
    if (s->phase != WP_PHASE_PLAY || r->t >= r->t_max) {
        int ours = s->phase == WP_PHASE_PLAY ? ot != 1 : (s->restart_team == 0);
        int32_t prog = keep ? 0 : (int32_t)(((int64_t)(r->best_x - r->start_x) * 5) >> FX_SHIFT);
        finish(r, ours ? WP_DO_KEPT : WP_DO_LOST, (ours ? (keep ? 30 : 0) : (keep ? -40 : -20)) + prog);
    }
}

int drill_rep_step(WpDrillRep *r, int nt) {
    WpInput in;
    memset(&in, 0, sizeof in);
    for (int k = 0; k < nt && !r->done; k++) {
        keep_parked(r);
        sim_step(&r->s, &in);
        if (r->settle) {
            if (--r->settle == 0) launch(r);
            continue;
        }
        r->t++;
        switch (r->d.drill) {
        case WP_DRILL_KEEPER:    judge_keeper(r); break;
        case WP_DRILL_FINISHING: judge_finishing(r); break;
        default:                 judge_team(r); break;
        }
    }
    return r->done;
}
