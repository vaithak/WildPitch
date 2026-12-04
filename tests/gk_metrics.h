/* gk_metrics.h - goalkeeper counters for AI-vs-AI harnesses (CP0.7 stage 0). Read-only: everything comes from the
 * per-tick events and test-side state (the sim is never written, nothing is added to SimState). Shared by
 * tools/playtest/gk_audit.c and tests, so "the same metric" means the same code. Per keeper = per defending team.
 *
 * Definitions (frozen at CP0.7 stage 0; change them only together with the baselines in docs/STATUS.md):
 *  - DEPTH = his distance from his own goal line (attack-direction terms), sampled every PLAY tick while he is not
 *           on the ball and not in an action (dives / jumps / smothers excluded). Bucketed by the ball's distance
 *           from his goal centre: < 12, 12-20, 20-35, > 35 m. Histogram < 1, 1-2, 2-3, 3-4, 4-6, 6-10, >= 10 m.
 *  - CORNER DEPTH = his depth on the tick a corner against him is taken.
 *  - CROSS (gk_cross) = a WP_KICK_LOB by an outfielder (not from the hands) that enters the defending box above 0.3 m
 *           before anyone else touches it; one episode at a time (re-armed after it ends and its 5 s goal window).
 *           FIRST TOUCH = the first player other than the kicker to own / touch it within 4 s.
 *           STOP = the keeper's first touch (CLAIM = a catch into his hands; else a punch / parry / body).
 *           CLEAN = a catch, or 30 ticks after a non-catch the ball is his team's or > 0.075 L from his goal centre.
 *  - ACTION = the keeper becomes the ball's last toucher (or owner) off an opponent's ball or a loose one
 *           (the last kick was not his team-mate's) and it was not a shot (a SHOT / CHIP / header shot within 3 s):
 *           claims, sweeps, smothers, gathers. OUTSIDE = his position is outside his own box then.
 *           Per 90 = per 90 keeper-minutes of match ticks; per cross faced = / CROSS episodes against him.
 *  - 1v1 = an outfield carrier of the other team (not held) within 0.25 L (20 m on 80 m) of his goal centre with no
 *           outfield defender nearer that goal centre; a 3 s window (re-armed 1 s after it ends). WON = the keeper
 *           touched the ball in the window and there was no goal; NOT SCORED = no goal.
 *  - CORNER = a corner taken (the taker played it); CORNER GOAL = a goal by the corner team within 5 s.
 *           OPEN-PLAY GOALS = all goals minus corner goals.
 *  - LONG GOAL = a goal within 3 s of a SHOT struck > 20 m from the goal centre, with no other kick in between.
 *  - KEEPER FOUL = a foul (WP_EV_FOUL) given against a team whose keeper is in a keeper action beyond the dive
 *           (a smother); FOUL ON KEEPER = given for the keeper's team while he is in such an action (a jump).
 * Added in CP0.7 stage 5 (do not change the definitions above):
 *  - SMOTHER = the keeper starts WP_ACT_KEEPER_SMOTHER; SET = ticks he spends in AI_GK_SET-like 1v1 set (not tracked: AI
 *           state) - only smothers are counted, and smothers that won the ball (he is its last toucher 10 ticks on).
 * Added for D-064 (AI corner delivery; do not change the definitions above):
 *  - CORNER ZONE = where a taken corner was played to, read on the tick it counts as taken: the pass's meeting point
 *           (s->pass_meet) when it has a receiver, else the ball. In attack-direction terms, x = distance from the goal
 *           line, y' = across with + toward the corner's side; lengths as fractions of the pitch length L:
 *           SHORT = not a lofted ball, or met more than 0.20 L from the goal line; SIX = within 0.065 L of the goal
 *           centre (the keeper's six-yard term, T_GK_SIX_D + T_GK_SIX_W); EDGE = x > 0.125 L; NEAR = y' > 0.035 L;
 *           FAR = y' < -0.035 L; SPOT = the rest (central, between the six-yard area and the edge). Goals per zone =
 *           corner goals (5 s) by the zone of their corner. */
#ifndef WP_GK_METRICS_H
#define WP_GK_METRICS_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sim/sim_internal.h"

#define GK_DB_N 4
#define GK_DH_N 7
typedef struct {
    long ticks;                                   /* match ticks */
    long play_ticks[2], out_box[2];
    long depth_n[2][GK_DB_N], depth_mm[2][GK_DB_N];   /* depth sums in millimetres */
    long depth_hist[2][GK_DH_N];
    long corner_n[2], corner_mm[2];
    long cross[2], cross_corner[2], cross_gk[2], cross_gk_corner[2], cross_catch[2], cross_clean[2], cross_def[2],
         cross_att[2], cross_none[2], cross_goal[2];
    long act[2], act_out[2], act_mm[2];
    long ovo[2], ovo_shot[2], ovo_goal[2], ovo_touch[2], ovo_won[2];
    long goals, corners, corner_goals, shots, long_goals, fouls, pens, gk_fouls[2], fouls_on_gk[2];
    long smothers[2], smother_won[2];
    long ck_zone[6], ck_zone_goal[6];                   /* D-064: GK_Z_* */
} GkStats;
enum { GK_Z_SIX = 0, GK_Z_NEAR, GK_Z_SPOT, GK_Z_FAR, GK_Z_EDGE, GK_Z_SHORT };
static const char *const GK_Z_NAME[6] = {"six", "near", "spot", "far", "edge", "short"};

typedef struct {
    int prev_owner, prev_last, prev_held;
    int last_kick_team, last_kick_shot, shot_left;          /* the last kick's team / was it a shot (3 s) */
    /* cross episode */
    int cr_from, cr_team, cr_left, cr_in, cr_corner, cr_goal_left, cr_sc;
    int cl_team, cl_left;                                    /* pending clean-claim check */
    /* 1v1 per defending team */
    int ov_left[2], ov_cool[2], ov_touch[2], ov_shot[2], ov_sc[2];
    /* corners */
    int was_corner, corner_taker, cg_left, cg_team, cg_sc, cg_zone;
    /* long shots */
    int ls_left, ls_team, ls_sc, ls_long;
    int sm_left[2];
} GkTrack;

static inline void gk_reset(GkTrack *t, const SimState *s) {
    memset(t, 0, sizeof *t);
    t->prev_owner = s->ball.owner; t->prev_last = s->ball.last_touch; t->prev_held = s->ball.held;
    t->last_kick_team = -1; t->cr_from = -1; t->corner_taker = -1; t->cg_team = -1;
}

static inline int gk_index(const SimState *s, int team) { return team * s->n_per_side; }
static inline fx gk_depth(const SimState *s, int team, fv2 at) {
    return s->pitch.length / 2 + at.x * team_dir(s, team);
}
static inline fv2 gk_goal(const SimState *s, int team) { return fv2_make(-team_dir(s, team) * (s->pitch.length / 2), 0); }
static inline double gk_d(fx v) { return (double)v / 65536.0; }

/* the zone a corner by `team` from the side of `spot` was played to (D-064 definition above) */
static inline int gk_corner_zone(const SimState *s, int team, fv2 spot, int lofted, fv2 to) {
    fx L = s->pitch.length, sg = FX_INT(team_dir(s, team));
    fx x = L / 2 - fx_mul(to.x, sg), y = spot.y > 0 ? to.y : -to.y;
    if (!lofted || x > fx_mul(L, FX(0.20))) return GK_Z_SHORT;
    if (fv2_len(fv2_make(x, to.y)) < fx_mul(L, FX(0.065))) return GK_Z_SIX;
    if (x > fx_mul(L, FX(0.125))) return GK_Z_EDGE;
    if (y > fx_mul(L, FX(0.035))) return GK_Z_NEAR;
    if (y < -fx_mul(L, FX(0.035))) return GK_Z_FAR;
    return GK_Z_SPOT;
}
static inline long gk_mm(fx v) { return (long)(((int64_t)v * 1000) >> 16); }

/* call once after every sim_step */
static inline void gk_update(GkStats *a, GkTrack *t, const SimState *s) {
    const WpBall *b = &s->ball;
    uint16_t ev = s->events;
    int n = s->n_per_side;
    a->ticks++;
    int play = s->phase == WP_PHASE_PLAY;
    int stop = (ev & (WP_EV_OUT | WP_EV_GOAL | WP_EV_RESET)) || !play;
    int kick = (ev & WP_EV_KICK) != 0, header = (ev & WP_EV_HEADER) != 0;
    int lt = b->last_touch;
    /* ---- keeper depth ---- */
    for (int d = 0; d < 2; d++) {
        int k = gk_index(s, d);
        const WpPlayer *g = &s->players[k];
        if (!play) continue;
        a->play_ticks[d]++;
        if (!in_own_box(s, d, g->pos)) a->out_box[d]++;
        if (b->owner == k || g->action != WP_ACT_NONE) continue;
        double dep = gk_d(gk_depth(s, d, g->pos)), db = gk_d(fv2_len(fv2_sub(b->pos, gk_goal(s, d))));
        int bk = db < 12 ? 0 : db < 20 ? 1 : db < 35 ? 2 : 3;
        a->depth_n[d][bk]++; a->depth_mm[d][bk] += gk_mm(gk_depth(s, d, g->pos));
        int hk = dep < 1 ? 0 : dep < 2 ? 1 : dep < 3 ? 2 : dep < 4 ? 3 : dep < 6 ? 4 : dep < 10 ? 5 : 6;
        a->depth_hist[d][hk]++;
    }
    /* ---- smothers (stage 5) ---- */
#ifdef WP_GK_PRESET_N                                    /* (CP0.7 sims: harnesses also build against older ones) */
    for (int d = 0; d < 2; d++) {
        const WpPlayer *g = &s->players[gk_index(s, d)];
        if (g->action == WP_ACT_KEEPER_SMOTHER && g->action_timer == 1) { a->smothers[d]++; t->sm_left[d] = 10; }
        else if (t->sm_left[d] > 0 && --t->sm_left[d] == 0 && (lt == gk_index(s, d) || b->owner == gk_index(s, d))) a->smother_won[d]++;
    }
#endif
    /* ---- shots / kicks ---- */
    if (t->shot_left > 0) t->shot_left--;
    if (kick && lt >= 0) {
        const WpPlayer *p = &s->players[lt];
        int shot = header ? p->kick.foot == 1 : (p->kick.kind == WP_KICK_SHOT || p->kick.kind == WP_KICK_CHIP);
        t->last_kick_team = p->team;
        t->last_kick_shot = shot;
        t->shot_left = shot ? 180 : 0;
        if (!header && p->kick.kind == WP_KICK_SHOT) {
            a->shots++;
            fx dg = fv2_len(fv2_sub(b->pos, gk_goal(s, 1 - p->team)));
            t->ls_left = 180; t->ls_team = p->team; t->ls_sc = s->score[p->team]; t->ls_long = dg > FX(20.0);
        } else t->ls_left = 0;
    }
    if (t->ls_left > 0) {
        if ((ev & WP_EV_GOAL) && s->score[t->ls_team] > t->ls_sc) { a->long_goals += t->ls_long; t->ls_left = 0; }
        else t->ls_left--;
    }
    /* ---- keeper actions ---- */
    for (int d = 0; d < 2; d++) {
        int k = gk_index(s, d);
        int now = lt == k || b->owner == k, before = t->prev_last == k || t->prev_owner == k;
        if (!play || !now || before) continue;
        if (t->last_kick_team == d && t->prev_last >= 0 && s->players[t->prev_last].team == d) continue;   /* our ball */
        if (t->shot_left > 0 && t->last_kick_team == 1 - d && t->last_kick_shot) continue;                 /* a save */
        a->act[d]++;
        a->act_mm[d] += gk_mm(gk_depth(s, d, s->players[k].pos));
        if (!in_own_box(s, d, s->players[k].pos)) a->act_out[d]++;
    }
    /* ---- corners (taken = the taker has played it) ---- */
    int corner = s->restart_kind == WP_RS_CORNER && play;
    if (corner && s->restart_taker >= 0) t->corner_taker = s->restart_taker;
    if (t->was_corner && !corner && t->corner_taker >= 0 && lt == t->corner_taker) {
        int team = s->players[t->corner_taker].team, d = 1 - team;
        a->corners++;
        t->cg_left = 300; t->cg_team = team; t->cg_sc = s->score[team];
        a->corner_n[d]++; a->corner_mm[d] += gk_mm(gk_depth(s, d, s->players[gk_index(s, d)].pos));
        const WpPlayer *tk = &s->players[t->corner_taker];
        int lofted = tk->kick.kind == WP_KICK_LOB;
        fv2 to = s->pass_target >= 0 ? s->pass_meet : s->ball.pos;
        t->cg_zone = gk_corner_zone(s, team, tk->pos, lofted, to);
        a->ck_zone[t->cg_zone]++;
    }
    t->was_corner = corner;
    if (ev & WP_EV_GOAL) {
        a->goals++;
        if (t->cg_left > 0 && t->cg_team >= 0 && s->score[t->cg_team] > t->cg_sc) { a->corner_goals++; a->ck_zone_goal[t->cg_zone]++; t->cg_left = 0; }
    }
    if (t->cg_left > 0) t->cg_left--;
    /* ---- fouls ---- */
    if (ev & WP_EV_FOUL) {
        a->fouls++;
        if (s->restart_kind == WP_RS_PENALTY) a->pens++;
        int to = s->adv_ticks ? s->adv_team : s->restart_team;
        for (int d = 0; d < 2; d++) {
            const WpPlayer *g = &s->players[gk_index(s, d)];
            if (g->action <= WP_ACT_KEEPER_DIVE) continue;
            if (to == d) a->fouls_on_gk[d]++; else a->gk_fouls[d]++;
        }
    }
    /* ---- crosses ---- */
    if (t->cl_left > 0) {
        int k = gk_index(s, t->cl_team);
        int ours = b->owner >= 0 && s->players[b->owner].team == t->cl_team;
        if (stop) t->cl_left = 0;
        else if (--t->cl_left == 0 && (ours || fv2_len(fv2_sub(b->pos, gk_goal(s, t->cl_team))) > fx_mul(s->pitch.length, FX(0.075))))
            a->cross_clean[t->cl_team]++;
        (void)k;
    }
    if (t->cr_goal_left > 0) {
        if ((ev & WP_EV_GOAL) && s->score[t->cr_team] > t->cr_sc) { a->cross_goal[1 - t->cr_team]++; t->cr_goal_left = 0; }
        else t->cr_goal_left--;
    }
    if (t->cr_from >= 0) {
        int d = 1 - t->cr_team;
        int who = (b->owner >= 0 && b->owner != t->prev_owner && b->owner != t->cr_from) ? b->owner
                : (lt >= 0 && lt != t->cr_from && lt != t->prev_last) ? lt : -1;
        if (!t->cr_in && b->owner < 0 && b->z > FX(0.3) && in_own_box(s, d, b->pos)) t->cr_in = 1;
        if (who >= 0) {
            if (t->cr_in) {
                a->cross[d]++; a->cross_corner[d] += t->cr_corner;
                if (who == gk_index(s, d)) {
                    a->cross_gk[d]++; a->cross_gk_corner[d] += t->cr_corner;
                    if (b->owner == who && b->held) { a->cross_catch[d]++; a->cross_clean[d]++; }
                    else { t->cl_team = d; t->cl_left = 30; }
                } else if (s->players[who].team == d) a->cross_def[d]++;
                else a->cross_att[d]++;
            }
            t->cr_from = -1;
        } else if (stop || --t->cr_left <= 0 || (lt == t->cr_from && b->owner == t->cr_from)) {
            if (t->cr_in) { a->cross[d]++; a->cross_corner[d] += t->cr_corner; a->cross_none[d]++; }
            t->cr_from = -1;
        }
    }
    if (kick && !header && lt >= 0 && t->cr_from < 0 && t->cr_goal_left == 0 && !t->prev_held) {
        const WpPlayer *p = &s->players[lt];
        if (p->kick.kind == WP_KICK_LOB && p->role != WP_ROLE_KEEPER) {
            t->cr_from = lt; t->cr_team = p->team; t->cr_left = 240; t->cr_in = 0; t->cr_corner = s->corner_ball != 0;
            t->cr_goal_left = 300; t->cr_sc = s->score[p->team];
        }
    }
    /* ---- 1v1 ---- */
    for (int d = 0; d < 2; d++) {
        int k = gk_index(s, d), A = 1 - d;
        if (t->ov_left[d] > 0) {
            if (lt == k || b->owner == k) t->ov_touch[d] = 1;
            if (kick && lt >= 0 && s->players[lt].team == A && t->last_kick_shot) t->ov_shot[d] = 1;
            int goal = (ev & WP_EV_GOAL) && s->score[A] > t->ov_sc[d];
            if (goal || --t->ov_left[d] == 0) {
                a->ovo[d]++; a->ovo_shot[d] += t->ov_shot[d]; a->ovo_goal[d] += goal; a->ovo_touch[d] += t->ov_touch[d];
                a->ovo_won[d] += t->ov_touch[d] && !goal;
                t->ov_left[d] = 0; t->ov_cool[d] = 60;
            }
            continue;
        }
        if (t->ov_cool[d] > 0) { t->ov_cool[d]--; continue; }
        int c = b->owner;
        if (!play || c < 0 || b->held || s->players[c].team != A || s->players[c].role == WP_ROLE_KEEPER) continue;
        fv2 g = gk_goal(s, d);
        fx dc = fv2_len(fv2_sub(s->players[c].pos, g));
        if (dc > fx_mul(s->pitch.length, FX(0.25))) continue;
        int covered = 0;
        for (int j = d * n + 1; j < (d + 1) * n; j++) if (fv2_len(fv2_sub(s->players[j].pos, g)) < dc) covered = 1;
        if (covered) continue;
        t->ov_left[d] = 180; t->ov_touch[d] = 0; t->ov_shot[d] = 0; t->ov_sc[d] = s->score[A];
    }
    if (stop && !(ev & WP_EV_GOAL)) for (int d = 0; d < 2; d++) if (t->ov_left[d] > 0) t->ov_left[d] = 1;
    t->prev_owner = b->owner; t->prev_last = lt; t->prev_held = b->held;
}

#ifdef WP_GK_PRESET_N
/* WP_GK_STYLE=a[,b] (line / balanced / sweeper / commander; one name = both keepers) -> cfg->gk_style. Under
 * WP_STATS_MIRRORED team 1 copies team 0's tendencies, so two different styles there measure team 0's twice (warned). */
static inline int gk_style_id(const char *n) {
    return !strncmp(n, "line", 4) ? WP_GK_LINE : !strncmp(n, "sweep", 5) ? WP_GK_SWEEPER
         : !strncmp(n, "comm", 4) ? WP_GK_COMMANDER : WP_GK_BALANCED;
}
static inline void gk_style_env(WpMatchConfig *c) {
    const char *e = getenv("WP_GK_STYLE");
    if (!e) return;
    const char *comma = strchr(e, ',');
    c->gk_style[0] = (uint8_t)gk_style_id(e);
    c->gk_style[1] = (uint8_t)(comma ? gk_style_id(comma + 1) : c->gk_style[0]);
    if (c->stats_mode == WP_STATS_MIRRORED && c->gk_style[0] != c->gk_style[1])
        fprintf(stderr, "gk_style_env: WP_STATS=1 (mirrored) copies team 0's style to team 1\n");
}
#endif

static inline double gk_pct(long x, long y) { return y ? 100.0 * (double)x / (double)y : 0.0; }

/* every field of GkStats is a long: add b into a (per-process slices of a run) */
static inline void gk_add(GkStats *a, const GkStats *b) {
    long *x = (long *)a; const long *y = (const long *)b;
    for (size_t k = 0; k < sizeof *a / sizeof(long); k++) x[k] += y[k];
}

/* the summary for keeper(s) of the given teams (mask 1 = team 0, 2 = team 1, 3 = both pooled) */
static inline void gk_print(const GkStats *a, int mask) {
    long pt = 0, ob = 0, dn[GK_DB_N] = {0}, dh[GK_DH_N] = {0}, cn = 0, cr = 0, crc = 0, cg = 0, cgc = 0, cc = 0, ccl = 0, cd = 0,
         ca = 0, cno = 0, cgo = 0, ac = 0, ao = 0, ov = 0, os = 0, og = 0, ot = 0, ow = 0, gf = 0, fg = 0;
    double ds[GK_DB_N] = {0}, cdp = 0, adp = 0;
    for (int d = 0; d < 2; d++) {
        if (!(mask & (1 << d))) continue;
        pt += a->play_ticks[d]; ob += a->out_box[d];
        for (int k = 0; k < GK_DB_N; k++) { dn[k] += a->depth_n[d][k]; ds[k] += (double)a->depth_mm[d][k] / 1000.0; }
        for (int k = 0; k < GK_DH_N; k++) dh[k] += a->depth_hist[d][k];
        cn += a->corner_n[d]; cdp += (double)a->corner_mm[d] / 1000.0;
        cr += a->cross[d]; crc += a->cross_corner[d]; cg += a->cross_gk[d]; cgc += a->cross_gk_corner[d]; cc += a->cross_catch[d];
        ccl += a->cross_clean[d]; cd += a->cross_def[d]; ca += a->cross_att[d]; cno += a->cross_none[d]; cgo += a->cross_goal[d];
        ac += a->act[d]; ao += a->act_out[d]; adp += (double)a->act_mm[d] / 1000.0;
        ov += a->ovo[d]; os += a->ovo_shot[d]; og += a->ovo_goal[d]; ot += a->ovo_touch[d]; ow += a->ovo_won[d];
        gf += a->gk_fouls[d]; fg += a->fouls_on_gk[d];
    }
    int nk = (mask & 1) + ((mask >> 1) & 1);
    double kmin = (double)a->ticks / 3600.0 * nk, mins = (double)a->ticks / 3600.0;
    long hs = 0; for (int k = 0; k < GK_DH_N; k++) hs += dh[k];
    printf("  depth by ball distance (<12 / 12-20 / 20-35 / >35 m): %.2f / %.2f / %.2f / %.2f m; at corners %.2f m (%ld)\n",
           dn[0] ? ds[0] / (double)dn[0] : 0, dn[1] ? ds[1] / (double)dn[1] : 0, dn[2] ? ds[2] / (double)dn[2] : 0,
           dn[3] ? ds[3] / (double)dn[3] : 0, cn ? cdp / (double)cn : 0, cn);
    printf("  depth share <1 %.1f%%, 1-2 %.1f%%, 2-3 %.1f%%, 3-4 %.1f%%, 4-6 %.1f%%, 6-10 %.1f%%, >=10 %.1f%%; outside box %.2f%%\n",
           gk_pct(dh[0], hs), gk_pct(dh[1], hs), gk_pct(dh[2], hs), gk_pct(dh[3], hs), gk_pct(dh[4], hs), gk_pct(dh[5], hs),
           gk_pct(dh[6], hs), gk_pct(ob, pt));
    printf("  crosses into the box %ld (corners %ld): keeper %ld = %.1f%% (corners %.1f%%; caught %ld, clean %.0f%%), defenders %ld,"
           " attackers %ld, nobody %ld; goal within 5 s %ld (%.1f%%)\n", cr, crc, cg, gk_pct(cg, cr), gk_pct(cgc, crc), cc,
           gk_pct(ccl, cg), cd, ca, cno, cgo, gk_pct(cgo, cr));
    printf("  keeper actions (not saves) %ld, mean depth %.1f m; outside the box %ld = %.2f per 90 keeper-min, %.3f per cross faced\n",
           ac, ac ? adp / (double)ac : 0, ao, kmin > 0 ? (double)ao * 90.0 / kmin : 0, cr ? (double)ao / (double)cr : 0);
    printf("  1v1s %ld: shots %ld, goals %ld, keeper touched %ld; won %.1f%%, not scored %.1f%%\n", ov, os, og, ot,
           gk_pct(ow, ov), gk_pct(ov - og, ov));
    long sm = 0, sw = 0;
    for (int d = 0; d < 2; d++) if (mask & (1 << d)) { sm += a->smothers[d]; sw += a->smother_won[d]; }
    printf("  keeper fouls %ld, fouls on the keeper %ld; smothers %ld (won it %ld)\n", gf, fg, sm, sw);
    if (mask == 3) {
        printf("  goals %ld = %.3f/min (open play %ld = %.3f/min); corners %ld, corner goals %ld = %.1f%%; shots %ld, long goals %ld"
               " (%.2f per 100 shots); fouls %ld, penalties %ld\n", a->goals, (double)a->goals / mins, a->goals - a->corner_goals,
               (double)(a->goals - a->corner_goals) / mins, a->corners, a->corner_goals, gk_pct(a->corner_goals, a->corners), a->shots,
               a->long_goals, gk_pct(a->long_goals, a->shots), a->fouls, a->pens);
        printf("  corner zones (D-064):");
        for (int z = 0; z < 6; z++) printf(" %s %.1f%% (goals %ld)", GK_Z_NAME[z], gk_pct(a->ck_zone[z], a->corners), a->ck_zone_goal[z]);
        printf("\n");
    }
}
#endif
