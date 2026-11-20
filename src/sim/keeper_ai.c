/* keeper_ai.c - the AI goalkeeper's decision (CP0.7; was brain.c's keeper()), D-008 style: candidates scored every
 * tick, the best one carried out. The physics of what he does (the dive) stays in keeper.c.
 *   SHOT   a shot read after the reaction delay: shuffle across to its line, dive when it is nearly there. A reflex:
 *          never outscored (difficulty enters only through the reaction delay, D-026 / D-028).
 *   HOLD   the baseline (utility 0): walk to the depth-curve spot between the ball and the goal centre.
 *   SWEEP  a loose, slow ball close to goal that he reaches before any opponent: go and take it.
 * Geometry is in attack-direction terms (own goal at -sg), so both teams run the same code. No dice. */
#include "sim/sim_internal.h"
#include "sim/brain_internal.h"

static const uint8_t LV_KEEPER_REACT[WP_AI_LEVELS] = T_KEEPER_REACT_BY_LEVEL;
static int lvl(const SimState *s, int team) { return s->ai_level[team] < WP_AI_LEVELS ? s->ai_level[team] : WP_AI_NORMAL; }
static fx dist(fv2 a, fv2 b) { return fv2_len(fv2_sub(a, b)); }

enum { GK_HOLD = 0, GK_SWEEP, GK_N };
typedef struct { uint8_t kind, valid; fv2 to; fx u; } GkCand;

typedef struct {
    SimState *s;
    WpPlayer *p;
    int i, team, sg;
    fv2 g;                       /* his goal centre */
    fx db, gw;                   /* ball's distance from it; half the goal width */
} Gk;

/* HOLD: on the line from the goal centre to the ball, at the depth curve's distance, inside the posts */
static fv2 hold_spot(const Gk *k) {
    const SimState *s = k->s;
    const WpBall *b = &s->ball;
    fv2 to_ball = fv2_sub(b->pos, k->g);
    fx out_d = fx_clamp(fx_mul(k->db, T_GK_DEPTH_K), T_GK_DEPTH_MIN, T_GK_DEPTH_MAX);
    if (b->owner >= 0 && s->players[b->owner].team != k->team && k->db < T_KEEPER_NARROW_D)   /* close carrier: */
        out_d = fx_clamp(fx_mul(k->db, T_KEEPER_NARROW_K), out_d, T_KEEPER_NARROW_MAX);   /* narrow the angle (D-035) */
    fv2 at = fv2_add(k->g, fv2_scale(fv2_norm(to_ball), out_d));
    at.y = fx_clamp(at.y, -k->gw, k->gw);
    return at;
}

/* SHOT: 0 = no shot coming; 1 = reading / shuffling (*at, *cap set); 2 = he dived (done for this tick) */
static int shot_reflex(Gk *k, fv2 *at, fx *cap) {
    SimState *s = k->s;
    WpPlayer *p = k->p;
    const WpBall *b = &s->ball;
    fx vin = -b->vel.x * k->sg;                           /* speed toward my goal */
    if (b->owner >= 0 || vin <= T_GK_SHOT_VIN) return 0;
    fx t = fx_div(fx_abs(b->pos.x - p->pos.x), vin);
    fx cy = b->pos.y + fx_mul(b->vel.y, t);
    if (t >= T_GK_SHOT_T || fx_abs(cy) >= k->gw + T_GK_SHOT_WIDE) return 0;
    int react = (int)LV_KEEPER_REACT[lvl(s, k->team)]
              - (int)(fx_mul(FX_INT(T_STAT_KEEP_REACT), stat_k(s, k->i, WP_STAT_KEEPING)) / FX_ONE);   /* D-034 */
    if (p->ai_wait < react) { p->ai_wait++; *at = p->ai_goal; }   /* reading it */
    else {
        *at = fv2_make(p->pos.x, fx_clamp(cy, -k->gw - T_GK_SHUFFLE_WIDE, k->gw + T_GK_SHUFFLE_WIDE));
        fx gap = cy - p->pos.y;
        /* too far to shuffle and it's nearly here: dive (only for balls heading for the goal) */
        if (p->action == WP_ACT_NONE && p->z == 0 && fx_abs(gap) > T_DIVE_MIN_GAP && t < T_DIVE_WHEN &&
            fx_abs(cy) < k->gw + T_GK_DIVE_WIDE) {
            keeper_dive_start(s, k->i, gap > 0 ? 1 : -1);
            return 2;
        }
    }
    *cap = T_KEEPER_SHUFFLE;
    return 1;
}

/* SWEEP: a loose, slow ball in front of him that he gets to first (never to cut out a shot) */
static void sweep_cand(const Gk *k, GkCand *c) {
    const SimState *s = k->s;
    const WpBall *b = &s->ball;
    c->kind = GK_SWEEP; c->valid = 0; c->u = 0;
    if (b->owner >= 0 || k->db >= T_GK_SWEEP_R || fv2_len(b->vel) >= T_KEEPER_RUSH_V) return;
    Meet m = meet_choose(s, k->p, fv2_make(0, 0), 0);
    fx mine = m.found ? m.t : T_GK_NO_MEET, theirs = T_GK_NO_MEET;
    int o0 = (1 - k->team) * s->n_per_side;
    for (int j = o0; j < o0 + s->n_per_side; j++) {
        Meet mo = meet_choose(s, &s->players[j], fv2_make(0, 0), 0);
        if (mo.found && mo.t < theirs) theirs = mo.t;
    }
    if (!m.found || mine >= theirs) return;
    c->valid = 1;
    c->to = m.pos;
    c->u = FX_ONE;
}

void keeper_ai(SimState *s, int i, WpSeatInput *out) {
    Gk k;
    k.s = s; k.p = &s->players[i]; k.i = i; k.team = k.p->team; k.sg = team_dir(s, k.team);
    k.g = fv2_make(-(s->pitch.length / 2) * k.sg, 0);
    k.db = fv2_len(fv2_sub(s->ball.pos, k.g));
    k.gw = s->pitch.goal_width / 2;
    WpPlayer *p = k.p;
    GkCand c[GK_N];
    c[GK_HOLD].kind = GK_HOLD; c[GK_HOLD].valid = 1; c[GK_HOLD].u = 0; c[GK_HOLD].to = hold_spot(&k);
    fv2 at = c[GK_HOLD].to;
    fx cap = player_top_speed(s, i, 1);
    int shot = shot_reflex(&k, &at, &cap);
    if (shot == 2) { p->ai_act = AI_KEEP; return; }
    if (!shot) {
        p->ai_wait = 0;
        sweep_cand(&k, &c[GK_SWEEP]);
        int best = GK_HOLD;
        for (int n = GK_HOLD + 1; n < GK_N; n++) if (c[n].valid && c[n].u > c[best].u) best = n;
        at = c[best].to;
    }
    p->ai_act = AI_KEEP;
    p->ai_goal = at;
    fx d = dist(at, p->pos);
    team_steer_speed(s, p, at, fx_min(fx_mul(d, T_GK_STEER_K), cap), out);
}
