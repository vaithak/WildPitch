/* corner_ai.c - an AI-taken corner (D-064; owner: "fix the AI corner delivery next").
 * Before: the taker lobbed to the team-mate nearest goal, so AI corners dropped in the keeper's six-yard area (52% of
 * them) or 3-6 m out at the near post (31%), and 19% scored within 5 s (real football: 2-5%).
 *  - Runners: n_per_side - 3 team-mates (not the taker, keeper or a human's man) take a job, greedily nearest first in
 *    the order SPOT, FAR, NEAR, SHORT, and wait at its start spot: the penalty-spot man at the edge of the box, the far-
 *    and near-post men ~9 m out, the short man ~9 m along the line from the flag.
 *  - The cue: once they are set the taker chooses (below) and takes a run-up (T_CK_RUNUP); his runners go on the cue,
 *    timed to arrive with the ball (arriving runs, not men parked on the drop point); the short man, when it's his,
 *    comes short toward the flag while the defenders still have to keep the distance.
 *  - Delivery (D-008: candidates x features x weights; ties in fixed order; no dice in the choice): NEAR (the near-post
 *    flick-on zone), SPOT, FAR, EDGE (to the spot man where he waits), SIX (2.8 m out, to the near runner), SHORT (a
 *    ground pass to the short man) x room at the zone, the receiver's room, the keeper's ownership of the zone (his
 *    style's claim radius GKP_CLAIM_R, from where he stands), the threat from there (x the
 *    receiver's finishing, D-034), the delivery's length (less for a good crosser), and REPEAT (the team's last two deliveries, SimState.ck_hist: teams mix their corners up).
 *  - Error: one RNG draw on a lofted delivery - uniform +- T_CK_ERR x L along the ball's line, less for a good passer;
 *    his runner still attacks the zone it was meant for (a poor ball is missed, not chased).
 * The ball goes to the zone (lob_solve_point), met at head height inside T_AI_CROSS_ZONE as every AI ball into the box;
 * the receiver plays it through brain.c's aerial path. A human's corner is untouched (setpiece.c, D-053). */
#include "sim/sim_internal.h"

#include "sim/brain_internal.h"

#ifndef CK_TRACE                                        /* (a harness may define it to print each candidate) */
#define CK_TRACE(z, space, free_, own, threat, len, rep, u)
#endif
#ifndef CK_SKIP
#define CK_SKIP(z) 0
#endif
#ifndef CK_BIAS
#define CK_BIAS(z) BIAS[z]
#endif

enum { CKD_NEAR = 0, CKD_SPOT, CKD_FAR, CKD_EDGE, CKD_SIX, CKD_SHORT, CKD_N };   /* deliveries */

static const fx START[CK_JOBS][2] = T_CK_START;
static const fx ZONE[CK_JOBS][2] = T_CK_ZONE;
static const fx SIX[2] = T_CK_SIX;
static const fx BIAS[CKD_N] = T_CK_BIAS;
static const uint8_t ORDER[CK_JOBS] = {CK_SPOT, CK_FAR, CK_NEAR, CK_SHORT};
static const uint8_t RECV[CKD_N] = {CK_NEAR, CK_SPOT, CK_FAR, CK_SPOT, CK_NEAR, CK_SHORT};   /* who each delivery is for */

static fx dist(fv2 a, fv2 b) { return fv2_len(fv2_sub(a, b)); }

static int seat_man(const SimState *s, int j) {
    for (int k = 0; k < WP_MAX_SEATS; k++) if (s->seat_player[k] == j) return 1;
    return 0;
}

/* the taker of `team`'s AI-taken corner while it hasn't been struck (pending or live), else -1 */
static int ai_corner(const SimState *s, int team) {
    if (s->restart_kind != WP_RS_CORNER || s->restart_team != team) return -1;
    int live = s->phase == WP_PHASE_OUT || s->phase == WP_PHASE_SETUP ||
               (s->phase == WP_PHASE_PLAY && s->restart_taker >= 0 && s->ball.owner == s->restart_taker);
    if (!live) return -1;
    int tk = setpiece_taker(s);
    return tk >= 0 && !seat_man(s, tk) ? tk : -1;
}

/* {depth from their goal line, across toward the corner's side} as fractions of L -> pitch point */
static fv2 pt(const SimState *s, int team, fx side, fx dx, fx dy) {
    fx L = s->pitch.length, sg = FX_INT(team_dir(s, team));
    return fv2_make(fx_mul(sg, L / 2 - fx_mul(L, dx)), fx_mul(side, fx_mul(L, dy)));
}

static fv2 start_spot(const SimState *s, int team, fx side, int job) {
    fv2 p = pt(s, team, side, START[job][0], START[job][1]);
    if (job == CK_SHORT) p.y = fx_mul(side, s->pitch.width / 2 - fx_mul(s->pitch.length, T_CK_SHORT_IN));
    return p;
}
/* the short man's show: toward the flag, inside the distance the defenders keep */
static fv2 show_spot(const SimState *s, int team, fx side) {
    fv2 p = start_spot(s, team, side, CK_SHORT);
    p.y = fx_mul(side, s->pitch.width / 2 - fx_mul(s->pitch.length, T_CK_SHOW_IN));
    return p;
}

/* who has each job (greedy, nearest to the start spot, in ORDER); -1 = nobody */
static void jobs_of(const SimState *s, int team, int taker, fx side, int who[CK_JOBS]) {
    int n = s->n_per_side, want = n - 3;
    if (want < 1) want = 1;
    if (want > CK_JOBS) want = CK_JOBS;
    uint8_t used[WP_MAX_PLAYERS] = {0};
    for (int k = 0; k < CK_JOBS; k++) who[k] = -1;
    for (int k = 0; k < want; k++) {
        fv2 p = start_spot(s, team, side, ORDER[k]);
        int best = -1; fx bd = 0;
        for (int j = team * n; j < (team + 1) * n; j++) {
            if (j == taker || used[j] || s->players[j].role == WP_ROLE_KEEPER || seat_man(s, j)) continue;
            fx d = dist(s->players[j].pos, p);
            if (best < 0 || d < bd) { best = j; bd = d; }
        }
        if (best < 0) break;
        used[best] = 1;
        who[ORDER[k]] = best;
    }
}

static fx side_of(const SimState *s) { return s->restart_spot.y > 0 ? FX_ONE : -FX_ONE; }
static int last_delivery(const SimState *s, int team) { return (s->ck_hist[team] & 15) - 1; }

/* the delivery's hang time to head height d away, drag-free (lob.c's family: vz = T_CK_VZ_BASE + T_CK_VZ_PER_M d) -
 * the runners' clock, read every tick of the run-up (the real flight, with drag, is solved once at the strike) */
static fx hang(const SimState *s, fv2 P) {
    fx vz = T_CK_VZ_BASE + fx_mul(T_CK_VZ_PER_M, dist(P, s->ball.pos));
    return fx_div(vz + fx_sqrt(fx_max(fx_mul(vz, vz) - 2 * fx_mul(T_GRAVITY, T_LOB_HEAD_Z), 0)), T_GRAVITY);
}

/* a run timed to arrive `t` seconds from now (a little early), at least a jog */
static fx timed(const SimState *s, int i, fv2 from, fv2 to, fx t) {
    fx d = dist(from, to), top = player_top_speed(s, i, 1);
    t -= T_CK_EARLY;
    if (t < FX(0.1)) return top;
    return fx_clamp(fx_div(d, t), T_CK_RUN_MIN, top);
}

int corner_ai_spot(const SimState *s, int i, fv2 *at, int *job, fx *speed) {
    int team = s->players[i].team, tk = ai_corner(s, team);
    if (tk < 0 || i == tk) return 0;
    fx side = side_of(s);
    int who[CK_JOBS];
    jobs_of(s, team, tk, side, who);
    for (int k = 0; k < CK_JOBS; k++) {
        if (who[k] != i) continue;
        const WpPlayer *t = &s->players[tk], *p = &s->players[i];
        *job = k;
        if (t->ai_act != AI_CK_TAKE && t->action != WP_ACT_KICK) {   /* waiting for the cue */
            *at = start_spot(s, team, side, k);
            fx d = dist(*at, p->pos);
            *speed = fx_min(fx_mul(d, FX(2.0)), player_top_speed(s, i, d > FX(10.0)));
            return 1;
        }
        /* the cue: the ball arrives after the rest of the run-up and its flight */
        fx left = FX_INT(T_CK_RUNUP > t->ai_hold ? T_CK_RUNUP - t->ai_hold : 0) / WP_TICK_HZ;
        fx flight = hang(s, t->ai_goal);
        if (t->ai_mate == i && last_delivery(s, team) == CKD_SHORT) {   /* it's coming to my feet: show for it */
            *at = show_spot(s, team, side);
            *speed = player_top_speed(s, i, 1);
        } else if (t->ai_mate == i) {                     /* it's mine: to where it's going */
            *at = t->ai_goal;
            *speed = timed(s, i, p->pos, *at, left + flight);
        } else if (last_delivery(s, team) == CKD_SHORT) {   /* a short one: hold, the cross comes later */
            *at = start_spot(s, team, side, k);
            *speed = fx_min(fx_mul(dist(*at, p->pos), FX(2.0)), player_top_speed(s, i, 0));
        } else {
            *at = pt(s, team, side, ZONE[k][0], ZONE[k][1]);
            *speed = timed(s, i, p->pos, *at, left + flight);
        }
        return 1;
    }
    return 0;
}

int corner_ai_run(const SimState *s, int i, fv2 *at, fx *speed) {
    const WpPlayer *p = &s->players[i];
    if (!s->corner_ball || p->ai_act != AI_CK_RUN || p->ai_mate < 0 || p->ai_mate >= CK_JOBS || i == s->pass_target) return 0;
    const WpPlayer *tk = &s->players[s->corner_ball - 1];
    if (tk->team != p->team) return 0;
    fx side = tk->pos.y > 0 ? FX_ONE : -FX_ONE;
    *at = pt(s, p->team, side, ZONE[p->ai_mate][0], ZONE[p->ai_mate][1]);
    int left = (int16_t)(uint16_t)(s->pass_meet_tick - (uint16_t)s->tick);
    *speed = timed(s, i, p->pos, *at, FX_INT(left > 0 ? left : 0) / WP_TICK_HZ);
    return 1;
}

int corner_ai_ready(const SimState *s, int taker) {
    int team = s->players[taker].team, who[CK_JOBS];
    fx side = side_of(s);
    jobs_of(s, team, taker, side, who);
    for (int k = 0; k < CK_JOBS; k++)
        if (who[k] >= 0 && dist(s->players[who[k]].pos, start_spot(s, team, side, k)) > T_CK_SET_TOL) return 0;
    return 1;
}

/* nearest outfield opponent of `team` to `at`, capped */
static fx room(const SimState *s, int team, fv2 at, fx cap) {
    fx best = cap;
    for (int j = (1 - team) * s->n_per_side; j < (2 - team) * s->n_per_side; j++) {
        if (s->players[j].role == WP_ROLE_KEEPER) continue;
        fx d = dist(s->players[j].pos, at);
        if (d < best) best = d;
    }
    return best;
}

int corner_ai_choose(SimState *s, int taker) {
    WpPlayer *p = &s->players[taker];
    int team = p->team, n = s->n_per_side, who[CK_JOBS], kp = (1 - team) * n;
    fx side = side_of(s), L = s->pitch.length;
    jobs_of(s, team, taker, side, who);
    const WpPlayer *gk = &s->players[kp];
    /* the keeper's ownership of a point: 1/2 at his style's claim radius from where he stands, +- T_CK_GK_FADE x L to
     * 1 / 0 (even a Line keeper catches what drops on him) */
    fx claim_r = gk_param(s, kp, GKP_CLAIM_R), fade = fx_mul(L, T_CK_GK_FADE);
    int h = s->ck_hist[team], last = (h & 15) - 1, prev = (h >> 4) - 1;
    fx k_pass = stat_k(s, taker, WP_STAT_PASSING);
    fv2 from = s->ball.pos;
    int best = -1, r_best = -1;
    fx bs = 0;
    fv2 t_best = from;
    for (int z = 0; z < CKD_N; z++) {
        int r = who[RECV[z]];
        if (r < 0 && z == CKD_SIX) r = who[CK_SPOT];
        if (r < 0 || CK_SKIP(z)) continue;
        fv2 t = z == CKD_SHORT ? show_spot(s, team, side)
              : z == CKD_EDGE ? start_spot(s, team, side, CK_SPOT)
              : z == CKD_SIX ? pt(s, team, side, SIX[0], SIX[1])
              : pt(s, team, side, ZONE[RECV[z]][0], ZONE[RECV[z]][1]);
        fx own = 0;
        if (z != CKD_SHORT) own = fx_clamp(FX(0.5) + fx_div(claim_r - dist(t, gk->pos), 2 * fade), 0, FX_ONE);
        fx sp = room(s, team, t, T_CK_SPACE_CAP), fr = room(s, team, s->players[r].pos, T_CK_FREE_CAP);
        fx th = fx_mul(brain_shot_quality(s, team, t), FX_ONE + fx_mul(T_STAT_AI_SHOOT, stat_k(s, r, WP_STAT_SHOOTING)));
        fx len = fx_mul(dist(from, t) / 10, FX_ONE - fx_mul(T_STAT_CK_LEN, k_pass));   /* a good crosser goes long */
        fx rep = z == last ? FX_ONE : z == prev ? FX(0.5) : 0;
        fx u = fx_mul(T_CK_W_SPACE, sp) + fx_mul(T_CK_W_FREE, fr) + fx_mul(T_CK_W_GK, own) + fx_mul(T_CK_W_THREAT, th)
             + fx_mul(T_CK_W_LEN, len) + fx_mul(T_CK_W_REPEAT, rep) + CK_BIAS(z);
        CK_TRACE(z, sp, fr, own, th, len, rep, u);
        if (best < 0 || u > bs) { best = z; bs = u; r_best = r; t_best = t; }
    }
    if (best < 0) return 0;
    p->ai_aim = t_best;
    if (best != CKD_SHORT) {                              /* lofted to the zone, with the taker's error (one draw) */
        fx mag = fx_mul(fx_mul(L, T_CK_ERR), FX_ONE - fx_mul(T_STAT_CK_ERR, k_pass));
        fx e = wp_rng_fx_signed(&s->rng, mag);
        p->ai_aim = fv2_add(t_best, fv2_scale(fv2_norm(fv2_sub(t_best, from)), e));
    }
    s->ck_hist[team] = (uint8_t)(((h & 15) << 4) | (best + 1));
    p->ai_act = AI_CK_TAKE;                               /* the cue: his runners go, he takes his run-up */
    p->ai_mate = (int8_t)r_best;
    p->ai_goal = t_best;                                  /* where it's meant to go (his runner goes there) ... */
                                                          /* ... and ai_aim where it will go (player.c's contact) */
    p->ai_hold = 0;
    return 1;
}

void corner_ai_strike(SimState *s, int taker) {
    WpPlayer *p = &s->players[taker];
    int r = p->ai_mate;
    WpKick k = {0};
    k.to = (uint8_t)(r + 1);
    k.foot = 1;
    if (last_delivery(s, p->team) == CKD_SHORT) {        /* two-man: along the ground to the short man */
        fv2 d = fv2_sub(s->players[r].pos, s->ball.pos);
        k.kind = WP_KICK_PASS; k.dir = fx_atan2(d.y, d.x); k.power = T_PASS_SPEED; k.windup = T_KICK_WINDUP_PASS;
    } else {
        fv2 d = fv2_sub(p->ai_aim, s->ball.pos);
        k.kind = WP_KICK_LOB; k.dir = fx_atan2(d.y, d.x); k.power = 0; k.windup = T_KICK_WINDUP_CHIP;
    }
    sim_player_kick(s, taker, &k);
    p->ai_act = AI_NONE;                                  /* (his runners read the wind-up from here) */
}

int corner_ai_taker(const SimState *s, int team) { return ai_corner(s, team); }
