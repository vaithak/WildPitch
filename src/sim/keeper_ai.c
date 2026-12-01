/* keeper_ai.c - the AI goalkeeper's decision (CP0.7; was brain.c's keeper()), D-008 style: candidates scored every
 * tick, the best one carried out. The physics of what he does (the dive) stays in keeper.c.
 *   SHOT   a shot read after the reaction delay: shuffle across to its line, dive when it is nearly there. A reflex:
 *          never outscored (difficulty enters only through the reaction delay, D-026 / D-028).
 *   HOLD   the baseline (utility 0): walk to the depth-curve spot (style: depth byte) between the ball and the goal
 *          centre, connected to his back line, narrowed in front of a carrier, chip-safe; a corner spot.
 *   SWEEP  a loose ball behind his back line (or in his box) that he meets first by his style's margin, within his
 *          style's range: go and take it (outside his box: feet - a clearance, or a touch when nobody is near).
 *   CLAIM  a ball in the air whose earliest hands contact is in his box: the race against the attackers (margin over
 *          the style's M_claim, crowd, his zone R_claim, his own defenders) - catch it, or punch it with an opponent
 *          within the style's punch distance; keeper.c's jump resolves it. Read after the shot reaction delay.
 *   SET    a 1v1 (carrier within 25 m, no defender goal-side): advance to the style's set depth, slow down, block
 *          stance within 5 m (wider body, 2 m/s). Utility 1: it replaces HOLD.
 *   RUSH   in a 1v1 the carrier's ball is away from his feet: the meet race (style: M_rush), damped by a free second
 *          attacker; within 2 m of the ball: the smother (keeper.c).
 * A candidate replaces HOLD when its utility beats T_GK_H; once chosen it is kept until it is gone or he is beaten
 * (T_GK_ABORT_M). The choice is WpPlayer.ai_act (AI_KEEP / AI_GK_*): the team plan makes a claiming / sweeping keeper
 * his team's ball-winner, so his defenders leave it to him. Reading: ai_wait counts ticks since the ball's last touch
 * (ai_mate = who touched it), as the shot read always did.
 * Geometry is in attack-direction terms (own goal at -sg), so both teams run the same code. No dice. */
#include "sim/sim_internal.h"
#include "sim/brain_internal.h"

static const uint8_t LV_KEEPER_REACT[WP_AI_LEVELS] = T_KEEPER_REACT_BY_LEVEL;
static int lvl(const SimState *s, int team) { return s->ai_level[team] < WP_AI_LEVELS ? s->ai_level[team] : WP_AI_NORMAL; }
static fx dist(fv2 a, fv2 b) { return fv2_len(fv2_sub(a, b)); }

enum { GK_HOLD = 0, GK_SWEEP, GK_CLAIM, GK_SET, GK_RUSH, GK_N };
typedef struct {
    uint8_t kind, valid, catch_it;
    fv2 to;                      /* where he goes (the contact point) */
    fx u;                        /* utility (points) */
    fx m_opp;                    /* his margin over the attackers (s) */
} GkCand;

typedef struct {
    SimState *s;
    WpPlayer *p;
    int i, team, sg;
    fv2 g;                       /* his goal centre */
    fx db, gw;                   /* ball's distance from it; half the goal width */
} Gk;

/* the deepest outfield team-mate's distance from our goal line (the back line the keeper connects to) */
static fx back_line(const Gk *k) {
    const SimState *s = k->s;
    fx best = s->pitch.length;
    for (int j = k->team * s->n_per_side; j < (k->team + 1) * s->n_per_side; j++)
        if (s->players[j].role != WP_ROLE_KEEPER) best = fx_min(best, s->pitch.length / 2 + s->players[j].pos.x * k->sg);
    return best;
}

/* a corner against us: pending, being taken, or in flight untouched */
static int corner_against(const Gk *k) {
    const SimState *s = k->s;
    if (s->restart_kind == WP_RS_CORNER && s->restart_team != k->team) return 1;
    return s->corner_ball && s->players[s->corner_ball - 1].team != k->team;
}

/* HOLD: the depth curve on the line from the goal centre to the ball (D-035's geometry), inside the posts. A corner
 * against him: goal centre, T_GK_CORNER_D off the line. (The bisector of the posts' angle was tried: with the keeper
 * shifted to the near post the AI's far-corner shots scored +18% open-play goals for Line, 720 matches.) */
static fv2 hold_spot(const Gk *k) {
    const SimState *s = k->s;
    const WpBall *b = &s->ball;
    fx L = s->pitch.length;
    if (corner_against(k)) return fv2_add(k->g, fv2_make(fx_mul(L, T_GK_CORNER_D) * k->sg, 0));
    fx slope = gk_param(s, k->i, GKP_DEPTH_K), lift = fx_mul(fx_mul(L, T_GK_LIFT), fx_div(slope, gk_param_at(GKP_DEPTH_K, 50, L)));
    fx d = fx_clamp(fx_mul(k->db, slope), fx_mul(L, T_GK_DEPTH_MIN), gk_param(s, k->i, GKP_DEPTH_MAX));
    d += fx_mul(lift, s->plan[k->team].poss_fade);
    d = fx_min(d, back_line(k) - fx_mul(L, T_GK_CONNECT));                   /* connected to the back line */
    int carrier = b->owner >= 0 && !b->held && s->players[b->owner].team != k->team;
    if (carrier && k->db < fx_mul(L, T_KEEPER_NARROW_D))                    /* close carrier: narrow the angle (D-035) */
        d = fx_max(d, fx_min(fx_mul(k->db, T_KEEPER_NARROW_K), fx_mul(L, T_KEEPER_NARROW_MAX)));
    if (carrier && k->db < fx_mul(L, T_GK_CHIP_R)) d = fx_min(d, gk_param(s, k->i, GKP_CHIP_CAP));   /* chip-safe */
    d = fx_max(d, fx_mul(L, T_GK_DEPTH_MIN));
    /* in attack-direction coordinates (his goal at -L/2), so both teams round alike (mirror-fair to the bit) */
    fv2 ga = fv2_make(-L / 2, 0), ba = fv2_make(b->pos.x * k->sg, b->pos.y * k->sg);
    fv2 at = fv2_add(ga, fv2_scale(fv2_norm(fv2_sub(ba, ga)), d));
    if (at.x - ga.x < fx_mul(L, T_GK_DEPTH_MIN)) at.x = ga.x + fx_mul(L, T_GK_DEPTH_MIN);   /* (ball behind the line) */
    at.y = fx_clamp(at.y, -k->gw, k->gw);
    return fv2_make(at.x * k->sg, at.y * k->sg);
}

static int react_ticks(const Gk *k) {
    return (int)LV_KEEPER_REACT[lvl(k->s, k->team)]
         - (int)(fx_mul(FX_INT(T_STAT_KEEP_REACT), stat_k(k->s, k->i, WP_STAT_KEEPING)) / FX_ONE);   /* D-034 */
}

/* a ball in the air (the ring is this ball's): does its predicted path reach his goal line near the goal mouth (within
 * T_GK_SHOT_WIDE of a post, under the bar + T_GK_SHOT_OVER) within T_GK_SHOT_T? A cross dropping in front of him is
 * not a shot (CP0.7: he claims it instead). Ground balls / no ring: yes (the straight-line test above decides). */
static int shot_on_frame(const Gk *k) {
    const SimState *s = k->s;
    if (s->ball.z == 0 && s->ball.vz == 0) return 1;
    if (!contact_ring(s, 0)) return 1;
    fx line = k->g.x;
    int nt = (int)((T_GK_SHOT_T * WP_TICK_HZ) >> FX_SHIFT);
    for (int t = 1; t <= nt && t <= T_CONTACT_RING; t++) {
        const WpBall *bt = contact_ring(s, t);
        if ((bt->pos.x - line) * k->sg > 0) continue;          /* not at his line yet */
        return fx_abs(bt->pos.y) < k->gw + T_GK_SHOT_WIDE && bt->z < s->pitch.goal_height + T_GK_SHOT_OVER;
    }
    return 0;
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
    if (!shot_on_frame(k)) return 0;                      /* a ball in the air that drops short / sails over: no shot */
    if (p->ai_act != AI_GK_SHOT) { p->ai_wait = 0; p->ai_goal = *at; }   /* a new shot: read it from now */
    if (p->ai_wait < react_ticks(k)) { p->ai_wait++; *at = p->ai_goal; }   /* reading it */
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

/* the ball read: ticks since it was last played (on someone's feet / a new toucher restarts the count) */
static int ball_read(Gk *k) {
    WpPlayer *p = k->p;
    const WpBall *b = &k->s->ball;
    if (p->ai_act == AI_GK_SHOT || b->owner >= 0 || b->last_touch != p->ai_mate) { p->ai_wait = 0; p->ai_mate = b->last_touch; }
    if (p->ai_wait < 255) p->ai_wait++;
    return p->ai_wait >= react_ticks(k);
}

/* SWEEP (CP0.7 stage 4): a loose ball he can meet first, behind his back line (or in his box), within his style's range:
 * u = W_M (m_opp - M_sweep) - W_R max(0, depth - R_sweep) - W_D max(0, -m_def - SWEEP_DEF_SLACK), margins = the meet
 * race (meet_choose: everyone's own reach model). A ball close to his goal in his box needs only to be his (margin > 0:
 * the old 7 m rule). Not a team-mate's pass to a team-mate; not a ball in the air above his head (meet_choose). */
static void sweep_cand(const Gk *k, GkCand *c, int claim_ok) {
    const SimState *s = k->s;
    const WpBall *b = &s->ball;
    int n = s->n_per_side;
    c->kind = GK_SWEEP; c->valid = 0; c->u = 0;
    if (b->owner >= 0 || b->held) return;
    if (b->z > WP_BAND_FEET_MAX && claim_ok) return;     /* a ball in the air he can claim: CLAIM's */
    if (k->p->ai_act != AI_GK_SWEEP && (s->tick % T_GK_SWEEP_EVERY) != 0) return;   /* looked for on his beat (cost) */
    if (b->z > WP_BAND_FEET_MAX) {                        /* ... nor one his hands could reach (CLAIM, once read) */
        fv2 e; fx ez;
        if (keeper_earliest(s, k->i, T_CONTACT_RING, &e, &ez) >= 0) return;
    }
    if (s->pass_target >= 0 && s->pass_target != k->i && s->players[s->pass_from].team == k->team) return;   /* ours */
    fx L = s->pitch.length, R = gk_param(s, k->i, GKP_SWEEP_R);
    if (k->db > R + fx_mul(L, T_GK_SWEEP_LOOK)) return;   /* (cheap gate before the meet races) */
    Meet m = meet_choose(s, k->p, fv2_norm(fv2_sub(b->pos, k->p->pos)), 1);   /* step up to it: the earlier point */
    if (!m.found) return;
    fx depth = L / 2 + m.pos.x * k->sg;
    int near_goal = k->db < fx_mul(L, T_GK_SWEEP_NEAR) && in_own_box(s, k->team, m.pos);
    if (!near_goal && depth >= back_line(k) && !in_own_box(s, k->team, m.pos)) return;   /* his defenders' ball */
    fx t_opp = T_GK_NO_MEET, t_def = T_GK_NO_MEET;
    fx horizon = m.t + T_GK_MAX_MARGIN;                   /* arrivals later than this don't change a capped margin */
    for (int j = 0; j < 2 * n; j++) {
        if (j == k->i || s->players[j].role == WP_ROLE_KEEPER) continue;
        /* a lower bound on his arrival anywhere on the path (bee-line to the ball at his sprint, + reach): skip the race
         * when even that is beyond the horizon (meet_choose is the cost here) */
        fx lb = fx_div(fx_max(fv2_len(fv2_sub(s->players[j].pos, b->pos)) - fx_mul(fv2_len(b->vel), horizon) - FX(1.0), 0),
                       player_top_speed(s, j, 1));
        if (lb > horizon) continue;
        Meet mo = meet_choose(s, &s->players[j], fv2_make(0, 0), 0);
        if (!mo.found) continue;
        if (s->players[j].team == k->team) t_def = fx_min(t_def, mo.t); else t_opp = fx_min(t_opp, mo.t);
    }
    fx m_opp = fx_min(t_opp - m.t, T_GK_MAX_MARGIN), m_def = fx_min(t_def - m.t, T_GK_MAX_MARGIN);
    fx need = near_goal ? 0 : gk_param(s, k->i, GKP_SWEEP_M);
    fx u = fx_mul(T_GK_W_M, m_opp - need) - fx_mul(T_GK_W_R, fx_max(0, depth - R))
         - (near_goal ? 0 : fx_mul(T_GK_W_D, fx_max(0, -m_def - T_GK_SWEEP_DEF_SLACK)));
    if (near_goal && m_opp > 0) u = fx_max(u, T_GK_H + FX_ONE / 2);   /* in his box, his for sure: take it */
    c->valid = 1;
    c->to = m.pos;
    c->u = u;
    c->m_opp = m_opp;
}

/* where the ball passes closest (xy) to `at` over the ring: ticks ahead, its height, the miss */
static int ring_approach(const SimState *s, fv2 at, fx *z, fx *miss, fv2 *pos) {
    int best = -1;
    int64_t bd = 0;
    for (int t = 1; t <= T_CONTACT_RING; t++) {
        const WpBall *bt = contact_ring(s, t);
        if (!bt) return -1;
        int64_t d2 = fv2_len2_wide(fv2_sub(bt->pos, at));
        if (best < 0 || d2 < bd) { best = t; bd = d2; *z = bt->z; *pos = bt->pos; }
        else if (d2 > bd + (int64_t)FX_ONE * FX_ONE) break;      /* past him and going away */
        if (bt->z == 0 && bt->vz == 0) break;
    }
    if (best >= 0) *miss = fv2_len(fv2_sub(*pos, at));
    return best;
}

/* CLAIM: the race for a ball in the air into his box. In WildPitch every player can usually reach a lofted ball's
 * drop point in time, so the ring's "earliest contact" differs only by reach (his hands 0.3 m above a jumping head:
 * 2-3 ticks). That is the GATE (an attacker meeting it first on its way in - a near-post flick - beats him); the
 * MARGINS are positional (GRF's "who gets to the spot first"): run times to the contact point by the planner's reach
 * model. The contest is continuous: the nearest attacker's distance to the point (1 on it .. 0 beyond T_GK_CROWD_R). */
static void claim_cand(const Gk *k, GkCand *c, int read) {
    const SimState *s = k->s;
    const WpBall *b = &s->ball;
    int n = s->n_per_side;
    c->kind = GK_CLAIM; c->valid = 0; c->u = 0; c->m_opp = 0; c->catch_it = 0;
    if (!read || b->owner >= 0 || b->held || (b->z == 0 && b->vz == 0) || !contact_ring(s, 0)) return;
    if (b->last_touch >= 0 && s->players[b->last_touch].team == k->team && b->last_touch != k->i) return;   /* ours */
    fv2 E; fx ze;
    int te = keeper_earliest(s, k->i, T_CONTACT_RING, &E, &ze);   /* he can't get his hands to it at all: no race */
    if (te < 0 && k->p->ai_act != AI_GK_CLAIM) return;
    /* the gate: the attackers' earliest contact on its way in (any playable height) - he must take it before that */
    int t_opp = -1;
    for (int j = (1 - k->team) * n; j < (2 - k->team) * n; j++) {
        if (s->players[j].role == WP_ROLE_KEEPER) continue;
        fv2 a; fx za;
        int tt = contact_earliest(s, j, 0, T_CB_JUMP, t_opp >= 0 ? t_opp - 1 : T_CONTACT_RING, &a, &za);
        if (tt >= 0) t_opp = tt;
    }
    int tmax = t_opp < 0 ? T_CONTACT_RING : t_opp - T_GK_PATH_MIN;
    if (tmax < 1) return;
    fv2 P; fx z;
    int t = keeper_contact(s, k->i, tmax, 1, &P, &z);    /* where it comes nearest him in his band, before them */
    if (t < 0) {                                          /* committed: his spot stands while the ball still comes */
        fx miss = 0;                                      /* there in time (the reach model starts him from rest) */
        if (k->p->ai_act != AI_GK_CLAIM) return;
        t = ring_approach(s, k->p->ai_goal, &z, &miss, &P);
        if (t < 0 || t > tmax || miss > T_GK_TAKEOFF_MISS || z > keeper_claim_top(s, k->i) || z < T_GK_CLAIM_LOW ||
            !in_own_box(s, k->team, P)) return;
    }
    fx tr_gk = contact_run_time(s, k->i, P), m_opp = T_GK_MAX_MARGIN, m_def = T_GK_MAX_MARGIN, near = FX(99.0);
    for (int j = 0; j < 2 * n; j++) {
        const WpPlayer *q = &s->players[j];
        if (j == k->i || q->role == WP_ROLE_KEEPER) continue;
        fx m = contact_run_time(s, j, P) - tr_gk;
        if (q->team == k->team) { m_def = fx_min(m_def, m); continue; }
        m_opp = fx_min(m_opp, m);
        near = fx_min(near, dist(q->pos, P));
    }
    m_opp = fx_max(m_opp, -T_GK_MAX_MARGIN);
    fx contest = fx_max(0, FX_ONE - fx_div(near, T_GK_CROWD_R));
    fx punch = FX_INT(sim_tend(s, k->i, WP_TEND_PUNCH)) / 100, zone = dist(P, k->g);
    fx six = fx_clamp(fx_div(fx_mul(s->pitch.length, T_GK_SIX_D + T_GK_SIX_W / 2) - zone, fx_mul(s->pitch.length, T_GK_SIX_W)), 0, FX_ONE);
    fx need = gk_param(s, k->i, GKP_CLAIM_M) - fx_mul(gk_param(s, k->i, GKP_CLAIM_SIX), six);   /* his six-yard area */
    fx u = fx_mul(T_GK_W_M, m_opp - need - fx_mul(fx_mul(T_GK_CROWD_K, contest), FX_ONE + punch))
         - fx_mul(T_GK_W_Z, fx_max(0, zone - gk_param(s, k->i, GKP_CLAIM_R)))
         - fx_mul(T_GK_W_D, fx_max(0, -m_def - T_GK_DEF_SLACK));
    c->valid = 1;
    c->to = P;
    c->u = u;
    c->m_opp = m_opp;
    c->catch_it = near > gk_param(s, k->i, GKP_PUNCH_D);   /* no opponent close: catch it, else punch */
}

/* the first ring tick the ball comes within T_GK_TAKEOFF_MISS (xy) of `at` at or below `top`: when / how high / where
 * (the hands meet it as high as it comes to them, not where it has dropped lowest) */
static int ring_reach(const SimState *s, fv2 at, fx top, fx *z, fx *miss, fv2 *pos) {
    for (int t = 1; t <= T_CONTACT_RING; t++) {
        const WpBall *bt = contact_ring(s, t);
        if (!bt) return -1;
        if (bt->z == 0 && bt->vz == 0) return -1;
        fx d = fv2_len(fv2_sub(bt->pos, at));
        if (d < T_GK_TAKEOFF_MISS && bt->z <= top) { *z = bt->z; *miss = d; *pos = bt->pos; return t; }
    }
    return -1;
}

/* a 1v1: an opponent's outfield carrier within T_GK_ONE_R of goal and no outfield team-mate nearer the goal; -1 none */
static int one_v_one(const Gk *k) {
    const SimState *s = k->s;
    int c = s->ball.owner;
    if (c < 0 || s->ball.held || s->players[c].team == k->team || s->players[c].role == WP_ROLE_KEEPER) return -1;
    fx dc = dist(s->players[c].pos, k->g);
    if (dc > fx_mul(s->pitch.length, T_GK_ONE_R)) return -1;
    for (int j = k->team * s->n_per_side; j < (k->team + 1) * s->n_per_side; j++)
        if (s->players[j].role != WP_ROLE_KEEPER && dist(s->players[j].pos, k->g) < dc) return -1;
    return c;
}

/* SET: advance on the line to the carrier to his set depth (style), at most half way; utility 1 (replaces HOLD) */
static void set_cand(const Gk *k, GkCand *c, int car) {
    const SimState *s = k->s;
    c->kind = GK_SET; c->valid = 0; c->u = 0; c->m_opp = T_GK_MAX_MARGIN;
    if (car < 0) return;
    fv2 cp = s->players[car].pos;
    fx dc = dist(cp, k->g), d = fx_min(gk_param(s, k->i, GKP_SET_D), fx_mul(dc, T_GK_SET_HALF));
    c->to = fv2_add(k->g, fv2_scale(fv2_norm(fv2_sub(cp, k->g)), d));
    c->to.y = fx_clamp(c->to.y, -k->gw, k->gw);
    c->valid = 1;
    c->u = FX_ONE;
}

/* RUSH: the carrier's ball is away from his feet (a heavy touch): the meet race for it, damped when a second attacker
 * is free in front of goal (a square pass beats the rush, GRF) */
static void rush_cand(const Gk *k, GkCand *c, int car) {
    const SimState *s = k->s;
    const WpBall *b = &s->ball;
    c->kind = GK_RUSH; c->valid = 0; c->u = 0; c->m_opp = 0;
    if (car < 0 || dist(b->pos, s->players[car].pos) <= T_GK_RUSH_SEP) return;
    Meet m = meet_choose(s, k->p, fv2_norm(fv2_sub(b->pos, k->p->pos)), 1);
    if (!m.found) return;
    Meet mc = meet_choose(s, &s->players[car], fv2_make(0, 0), 0);
    fx t_car = mc.found ? mc.t : T_GK_NO_MEET, mg = fx_min(t_car - m.t, T_GK_MAX_MARGIN);
    int second = 0;
    for (int j = (1 - k->team) * s->n_per_side; j < (2 - k->team) * s->n_per_side && !second; j++) {
        const WpPlayer *q = &s->players[j];
        if (j == car || q->role == WP_ROLE_KEEPER || dist(q->pos, k->g) > fx_mul(s->pitch.length, T_GK_SECOND_R)) continue;
        int marked = 0;
        for (int d = k->team * s->n_per_side; d < (k->team + 1) * s->n_per_side; d++)
            if (d != k->i && dist(s->players[d].pos, q->pos) < FX(2.0)) marked = 1;
        second = !marked;
    }
    c->valid = 1;
    c->to = m.pos;
    c->m_opp = mg;
    c->u = FX_ONE + fx_mul(fx_mul(T_GK_W_M, mg - gk_param(s, k->i, GKP_RUSH_M)), second ? FX_ONE - T_GK_SECOND_K : FX_ONE);
}

/* carry out a claim: get under it, then leave the ground (or stretch) so the hands meet it */
static void claim_go(Gk *k, const GkCand *c, WpSeatInput *out) {
    SimState *s = k->s;
    WpPlayer *p = k->p;
    p->ai_act = AI_GK_CLAIM;
    p->ai_goal = c->to;
    if (p->action == WP_ACT_NONE && p->z == 0) {
        fv2 hp = fv2_add(p->pos, fv2_from_angle(p->facing, T_GK_HANDS_FWD)), meet = hp;
        fx z = 0, miss = 0, hz = fx_mul(T_GK_HANDS_Z, keeper_reach_k(s, k->i));
        int t = ring_reach(s, hp, keeper_claim_top(s, k->i), &z, &miss, &meet);
        if (t >= 0) {
            if (z > hz && t + 1 <= header_jump_ticks(z - hz)) {
                keeper_jump_start(s, k->i, c->catch_it, 1);
                fx tt = fx_max(FX_INT(t) / WP_TICK_HZ, FX(0.2));   /* drift toward where it will be */
                p->vel = fv2_clamp_len(fv2_scale(fv2_sub(meet, hp), fx_div(FX_ONE, tt)), FX(3.5));
                return;
            }
            if (z <= hz && z > T_GK_HANDS_LOW && t <= T_GK_STAND_T && miss < T_GK_STAND_MISS) {   /* a standing stretch */
                keeper_jump_start(s, k->i, c->catch_it, 0);
                return;
            }
        }
    }
    fx d = dist(c->to, p->pos);
    team_steer_speed(s, p, c->to, fx_min(fx_mul(d, T_AIR_EASE), player_top_speed(s, k->i, 1)), out);
}

void keeper_ai(SimState *s, int i, WpSeatInput *out) {
    Gk k;
    k.s = s; k.p = &s->players[i]; k.i = i; k.team = k.p->team; k.sg = team_dir(s, k.team);
    k.g = fv2_make(-(s->pitch.length / 2) * k.sg, 0);
    k.db = fv2_len(fv2_sub(s->ball.pos, k.g));
    k.gw = s->pitch.goal_width / 2;
    WpPlayer *p = k.p;
    if (p->action == WP_ACT_KEEPER_JUMP) return;          /* committed: in the air / stretching (keeper.c) */
    GkCand c[GK_N];
    c[GK_HOLD].kind = GK_HOLD; c[GK_HOLD].valid = 1; c[GK_HOLD].u = 0; c[GK_HOLD].to = hold_spot(&k);
    fv2 at = c[GK_HOLD].to;
    fx cap = player_top_speed(s, i, 1);
    int shot = shot_reflex(&k, &at, &cap);
    if (shot) {
        p->ai_act = AI_GK_SHOT;
        if (shot == 2) return;
    } else {
        int read = ball_read(&k);
        claim_cand(&k, &c[GK_CLAIM], read);
        sweep_cand(&k, &c[GK_SWEEP], c[GK_CLAIM].valid);
        int car = one_v_one(&k);
        set_cand(&k, &c[GK_SET], car);
        rush_cand(&k, &c[GK_RUSH], car);
        int cur = p->ai_act == AI_GK_CLAIM ? GK_CLAIM : p->ai_act == AI_GK_SWEEP ? GK_SWEEP : p->ai_act == AI_GK_RUSH ? GK_RUSH
                : GK_HOLD, best = GK_HOLD;
        if (cur != GK_HOLD && c[cur].valid && c[cur].m_opp >= T_GK_ABORT_M) best = cur;   /* committed until beaten */
        else
            for (int n = GK_HOLD + 1; n < GK_N; n++)
                if (c[n].valid && c[n].u > T_GK_H && (best == GK_HOLD || c[n].u > c[best].u)) best = n;
        if (best == GK_CLAIM) { claim_go(&k, &c[GK_CLAIM], out); return; }
        if (best == GK_RUSH && p->action == WP_ACT_NONE && p->z == 0 &&
            dist(s->ball.pos, p->pos) < T_GK_SMOTHER_D) {      /* there: down at the ball */
            p->ai_act = AI_GK_RUSH;
            keeper_smother_start(s, i, fv2_add(s->ball.pos, fv2_scale(s->ball.vel, FX(0.15))));
            return;
        }
        p->ai_act = best == GK_SWEEP ? AI_GK_SWEEP : best == GK_RUSH ? AI_GK_RUSH : best == GK_SET ? AI_GK_SET : AI_KEEP;
        at = c[best].to;
        if (best == GK_SET) {                             /* sprint out, then set: shuffle, then the block stance */
            fx dc = dist(s->players[car].pos, p->pos);
            if (dc < T_GK_BLOCK_D) cap = T_GK_BLOCK_V;
            else if (dc < T_GK_SET_SLOW) cap = T_KEEPER_SHUFFLE;
        }
    }
    p->ai_goal = at;
    fx d = dist(at, p->pos);
    team_steer_speed(s, p, at, fx_min(fx_mul(d, T_GK_STEER_K), cap), out);
}
