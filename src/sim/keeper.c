/* keeper.c - goalkeeper actions' physics. The AI keeper (keeper_ai.c) decides; this resolves. No dice: whether he gets
 * there is timing and geometry.
 *  - DIVE (CP0.3b): thrown sideways along his line; in the air his outstretched body is a SEGMENT from his centre toward
 *    the dive side (T_DIVE_REACH long). A ball crossing within T_DIVE_HANDS of it, low enough, is caught if slow
 *    enough at body height, else parried out from goal. Then he is down for a moment (T_DIVE_TICKS).
 *  - JUMP (CP0.7 claim): a jump (or a standing stretch) with the hands up: a rectangle across him, T_GK_HANDS_FWD ahead,
 *    from HANDS_LOW to HANDS_Z (x his reach) above his feet. A ball passing within T_GK_HANDS_R of it while live is
 *    caught (he chose to catch and it is slow enough) or punched: two fists back out from goal when it comes from in
 *    front, one fist on across otherwise, with a readable error under pressure (one RNG draw). Inside his box only. An
 *    opponent who jumps into him while he goes for it is a foul on the keeper (free kick, D-040's path).
 *  - SMOTHER (CP0.7 1v1): a forward dive at the ball; his body a segment out from his feet: the ball first - gathered
 *    (in his box, low and slow enough) or blocked; the carrier first - a foul, a penalty in his box. */
#include "sim/sim_internal.h"

void keeper_dive_start(SimState *s, int i, int side) {
    WpPlayer *p = &s->players[i];
    p->action = WP_ACT_KEEPER_DIVE;
    p->action_timer = 0;
    p->kick.done = 0;
    p->kick.foot = (uint8_t)(side > 0);               /* dive side for the pose: 1 = +y, 0 = -y */
    p->vel = fv2_make(fx_mul(p->vel.x, FX(0.3)), side > 0 ? T_DIVE_SPEED : -T_DIVE_SPEED);
    p->vz = T_DIVE_HOP;
}

fx keeper_reach_k(const SimState *s, int i) {
    return FX_ONE + fx_mul(T_GK_REACH_K, stat_k(s, i, WP_STAT_KEEPING));   /* capability (D-034), never style */
}
fx keeper_claim_top(const SimState *s, int i) { return fx_mul(T_GK_CLAIM_TOP, keeper_reach_k(s, i)); }

void keeper_jump_start(SimState *s, int i, int catch_it, int jump) {
    WpPlayer *p = &s->players[i];
    p->action = WP_ACT_KEEPER_JUMP;
    p->action_timer = 0;
    p->kick.done = 0;
    p->kick.foot = (uint8_t)(catch_it != 0);          /* 1 = catch, 0 = punch (the pose reads it) */
    p->kick.windup = (uint8_t)(jump != 0);
    if (jump) p->vz = WP_JUMP_VZ;
}

/* a keeper going for it in the air: an opponent in the air who runs into him (bodies overlapping, closing faster than
 * T_GK_FOUL_V) without having played the ball = a foul on the keeper */
static int keeper_fouled(SimState *s, int i) {
    WpPlayer *p = &s->players[i];
    if (!(s->rules & WP_RULE_FOULS) || p->z <= 0) return 0;
    int o0 = (1 - p->team) * s->n_per_side;
    for (int j = o0; j < o0 + s->n_per_side; j++) {
        const WpPlayer *q = &s->players[j];
        if (q->z <= 0 || (s->ball.last_touch == j && s->ball.owner != i)) continue;
        fv2 d = fv2_sub(p->pos, q->pos);
        fx dl = fv2_len(d);
        if (dl < T_GK_FOUL_R && dl > 0 && fv2_dot(fv2_sub(q->vel, p->vel), d) > fx_mul(T_GK_FOUL_V, dl)) {   /* into him */
            p->kick.done = 1;
            restart_foul(s, p->team, p->pos, 0);              /* (it takes the ball out of his hands: a free kick) */
            return 1;
        }
    }
    return 0;
}

static void jump_step(SimState *s, int i, const WpInput *in) {
    WpPlayer *p = &s->players[i];
    WpBall *b = &s->ball;
    if (s->phase != WP_PHASE_PLAY) return;
    if ((!p->kick.done || b->owner == i) && keeper_fouled(s, i)) return;   /* going for it / caught it, in the air */
    if (p->kick.done) return;
    if (p->action_timer > T_GK_JUMP_LIVE) { p->kick.done = 1; return; }
    if (b->owner >= 0 || !keeper_hands(s, i)) return;   /* outside his box / a back-pass: no hands */
    /* the hands: a vertical rectangle across him; where does the ball's path this tick come closest to it? */
    fx rk = keeper_reach_k(s, i);
    fv2 f = fv2_from_angle(p->facing, FX_ONE), side = fv2_make(-f.y, f.x);
    fv2 hc = fv2_add(p->pos, fv2_scale(f, T_GK_HANDS_FWD));
    fx zlo = p->z + T_GK_HANDS_LOW, zhi = p->z + fx_mul(T_GK_HANDS_Z, rk);
    fx reach = fx_mul(T_GK_HANDS_R, rk) + (p->kick.foot ? 0 : T_GK_PUNCH_EXTRA);
    fx best = -1;
    for (int k = 0; k <= 4; k++) {                    /* swept over the coming tick (a cross moves ~0.3 m a tick) */
        fx u = FX_INT(k) / 4;
        fv2 q = fv2_add(b->pos, fv2_scale(b->vel, fx_mul(u, WP_DT)));
        fx qz = b->z + fx_mul(b->vz, fx_mul(u, WP_DT));
        fv2 r = fv2_sub(q, hc);
        fx a = fv2_dot(r, side), fwd = fv2_dot(r, f);
        fx da = fx_abs(a) > T_GK_HANDS_SIDE ? fx_abs(a) - T_GK_HANDS_SIDE : 0;
        fx dz = qz > zhi ? qz - zhi : qz < zlo ? zlo - qz : 0;
        fx d = fv2_len(fv2_make(fv2_len(fv2_make(da, fwd)), dz));
        if (best < 0 || d < best) best = d;
    }
    if (best > reach) return;
    p->kick.done = 1;
    b->last_touch = (int8_t)i;
    b->no_hands = 0;
    b->spin = 0;
    fv2 rel = fv2_sub(b->vel, p->vel);
    fx rs = fv2_len(fv2_make(fv2_len(rel), b->vz - p->vz));
    if (p->kick.foot && rs <= T_GK_CATCH_REL) {           /* claimed */
        b->owner = (int8_t)i;
        ball_to_hands(s, i);
        b->held_ticks = 0;
        p->touch_cooldown = 0;
        s->events |= WP_EV_TOUCH;
        contact_mark(s, i, WP_LT_CLAIM);
        seats_on_gain(s, i, in);                          /* our keeper caught it: control jumps to him (D-022) */
        return;
    }
    /* punched: from in front, back out the way it came (two fists); from the side, on across (one fist) */
    fv2 g = fv2_make(-team_dir(s, p->team) * (s->pitch.length / 2), 0);
    fv2 away = fv2_norm(fv2_sub(b->pos, g));
    if (fv2_len(away) == 0) away = fv2_make(FX_INT(team_dir(s, p->team)), 0);
    fv2 inc = fv2_len(b->vel) > FX(0.5) ? fv2_norm(fv2_scale(b->vel, -FX_ONE)) : away;
    fv2 dir = fv2_dot(inc, away) >= fx_cos(DEG_TO_ANG(T_GK_PUNCH_FRONT_DEG)) ? away : fv2_norm(fv2_add(fv2_scale(inc, -FX_ONE), away));
    wp_angle ang = fx_atan2(dir.y, dir.x);
    fx press = contact_pressure(s, p->team, b->pos);
    if (press > 0) {                                      /* under pressure: a readable error (one draw, own statement) */
        fx e = wp_rng_fx_signed(&s->rng, fx_mul(FX_INT(DEG_TO_ANG(T_GK_PUNCH_ERR_DEG)), press));
        ang = (wp_angle)(ang + (e >> FX_SHIFT));
    }
    fx weak = FX_ONE - fx_mul(T_GK_PUNCH_PRESS_K, press);   /* through a man: a stretched, weaker fist */
    b->vel = fv2_from_angle(ang, fx_mul(T_GK_PUNCH_V + fx_mul(T_GK_PUNCH_K, fv2_len(rel)), weak));
    b->vz = fx_mul(T_GK_PUNCH_VZ, weak);
    p->immune = T_KICK_IMMUNE;
    s->events |= WP_EV_BODY;
    contact_mark(s, i, WP_LT_PUNCH);
    offside_on_kick(s, i);
}

void keeper_smother_start(SimState *s, int i, fv2 at) {
    WpPlayer *p = &s->players[i];
    fv2 d = fv2_sub(at, p->pos);
    if (fv2_len(d) < FX(0.05)) d = fv2_from_angle(p->facing, FX_ONE);
    p->action = WP_ACT_KEEPER_SMOTHER;
    p->action_timer = 0;
    p->kick.done = 0;
    p->facing = fx_atan2(d.y, d.x);
    p->vel = fv2_scale(fv2_norm(d), T_GK_SMOTHER_V);
}

/* the smother: his body a segment forward from his feet; the carrier's legs before the ball = a foul (D-040's path) */
static void smother_step(SimState *s, int i, const WpInput *in) {
    WpPlayer *p = &s->players[i];
    WpBall *b = &s->ball;
    if (p->kick.done || s->phase != WP_PHASE_PLAY) return;
    if (p->action_timer > T_GK_SMOTHER_LIVE) { p->kick.done = 1; return; }
    fv2 dir = fv2_from_angle(p->facing, FX_ONE);
    fx len = fx_mul(T_GK_SMOTHER_LEN, fx_min(FX_INT(p->action_timer + 1) / T_GK_SMOTHER_EXT, FX_ONE));
    fx ball_d = -1;
    if (b->z <= WP_BAND_BODY_MAX && (b->owner < 0 || s->players[b->owner].team != p->team)) {
        fv2 r = fv2_sub(b->pos, p->pos);
        fx u = fx_clamp(fv2_dot(r, dir), 0, len);
        ball_d = fv2_len(fv2_sub(r, fv2_scale(dir, u)));
    }
    if (ball_d >= 0 && ball_d <= T_GK_SMOTHER_HANDS) {   /* the ball first */
        p->kick.done = 1;
        int carrier = b->owner;
        if (carrier >= 0) s->players[carrier].touch_cooldown = T_TACKLE_STUN;
        b->owner = -1;
        b->last_touch = (int8_t)i;
        fx rs = fv2_len(fv2_sub(b->vel, p->vel));
        contact_mark(s, i, WP_LT_SMOTHER);
        s->events |= WP_EV_TOUCH;
        if (b->z <= WP_BAND_FEET_MAX && rs <= T_GK_SMOTHER_CATCH && keeper_hands(s, i)) {   /* gathered in */
            b->no_hands = 0;
            b->owner = (int8_t)i;
            ball_to_hands(s, i);
            b->held_ticks = 0;
            p->touch_cooldown = 0;
            seats_on_gain(s, i, in);
            return;
        }
        fv2 n = fv2_norm(fv2_sub(b->pos, p->pos));        /* blocked: off his body */
        fv2 rel = fv2_sub(b->vel, p->vel);
        fx vn = fv2_dot(rel, n);
        if (vn < 0) rel = fv2_sub(rel, fv2_scale(n, fx_mul(vn, FX_ONE + T_GK_SMOTHER_REST)));
        b->vel = fv2_add(rel, fv2_scale(p->vel, FX(0.3)));
        b->no_hands = 0;
        s->events |= WP_EV_BODY;
        return;
    }
    if (!(s->rules & WP_RULE_FOULS)) return;
    for (int j = (1 - p->team) * s->n_per_side; j < (2 - p->team) * s->n_per_side; j++) {   /* the man first */
        const WpPlayer *q = &s->players[j];
        if (q->z > 0) continue;
        fv2 r = fv2_sub(q->pos, p->pos);
        fx u = fx_clamp(fv2_dot(r, dir), 0, len);
        if (fv2_len(fv2_sub(r, fv2_scale(dir, u))) > T_GK_SMOTHER_FOUL) continue;
        p->kick.done = 1;
        if (b->owner >= 0 && s->players[b->owner].team != p->team) {   /* they still have it: play on */
            s->adv_ticks = T_ADVANTAGE_TICKS; s->adv_team = (uint8_t)(1 - p->team); s->adv_spot = q->pos;
            s->events |= WP_EV_FOUL;
        } else restart_foul(s, 1 - p->team, q->pos, 0);   /* a penalty in his box */
        return;
    }
}

void keeper_step(SimState *s, int i, const WpInput *in) {
    WpPlayer *p = &s->players[i];
    WpBall *b = &s->ball;
    if (p->action == WP_ACT_KEEPER_JUMP) { jump_step(s, i, in); return; }
    if (p->action == WP_ACT_KEEPER_SMOTHER) { smother_step(s, i, in); return; }
    if (p->action != WP_ACT_KEEPER_DIVE || p->kick.done || s->phase != WP_PHASE_PLAY) return;
    if (p->action_timer > T_DIVE_LIVE) { p->kick.done = 1; return; }   /* landed: no more saves from this dive */
    if (b->owner >= 0 || b->z > T_DIVE_TOP) return;
    fv2 a = p->pos, dir = fv2_make(0, p->kick.foot ? FX_ONE : -FX_ONE);
    fv2 rel = fv2_sub(b->pos, a);
    /* the body stretches out over the first T_DIVE_EXTEND ticks (no full reach the instant he goes) */
    fx full = fx_mul(T_DIVE_REACH, FX_ONE + fx_mul(T_STAT_KEEP_REACH, stat_k(s, i, WP_STAT_KEEPING)));   /* D-034 */
    fx reach = fx_mul(full, fx_min(FX_INT(p->action_timer) / T_DIVE_EXTEND, FX_ONE));
    fx u = fx_clamp(fv2_dot(rel, dir), 0, reach);
    fx d = fv2_len(fv2_sub(rel, fv2_scale(dir, u)));
    if (d > T_DIVE_HANDS || b->no_hands == p->team + 1) return;   /* a back-pass: no hands (D-032) */
    b->no_hands = 0;
    fx speed = fv2_len(fv2_sub(b->vel, p->vel));
    p->kick.done = 1;
    b->last_touch = (int8_t)i;
    if (speed <= T_DIVE_CATCH_REL && b->z <= WP_BAND_BODY_MAX) {          /* held */
        b->vel = p->vel;
        b->vz = 0;
        if (b->z > WP_BAND_FEET_MAX) b->z = WP_BAND_FEET_MAX;
        b->owner = (int8_t)i;
        if (keeper_hands(s, i)) ball_to_hands(s, i);
        b->held_ticks = 0;
        p->touch_cooldown = 0;
        s->events |= WP_EV_TOUCH;
        seats_on_gain(s, i, in);                          /* our keeper caught it: control jumps to him (D-022) */
        return;
    }
    /* parried: pushed back out from his goal and on round the side he dived */
    fx out = p->pos.x > 0 ? -FX_ONE : FX_ONE;
    fx bs = fv2_len(b->vel);
    b->vel = fv2_make(fx_mul(out, fx_mul(bs, FX(0.35))), fx_mul(dir.y, fx_mul(bs, FX(0.25))));
    b->vz = FX(1.5);
    b->spin = 0;
    s->events |= WP_EV_BODY;
}
