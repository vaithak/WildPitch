/* CP0.7 stage 3 (D-060): the keeper claims crosses. Scripted (tests/gk_scene.h; team 1's keeper defends +x):
 *  1. an uncontested lofted ball dropping ~3 m in front of his goal is claimed - caught in his hands - in >= 95% of runs
 *     (Balanced, both wings, several drop points and lofts);
 *  2. an attacker standing on the ball's path who meets it well before the keeper's hands could: the keeper holds
 *     (never jumps for it, never commits to CLAIM);
 *  3. AI-taken corners: the keeper's share of first touches orders Line < Balanced < Commander;
 *  4. a jumping attacker who runs into the keeper going for it in the air is a foul on the keeper (rules on): a free
 *     kick to the keeper's team, not a penalty. */
#include <stdio.h>
#include "test_util.h"
#include "sim_test_helpers.h"
#include "gk_scene.h"
#include "sim/brain_internal.h"

/* #3 drives the AI corner to its six-yard delivery (D-064: the taker otherwise avoids the area the keeper owns, so the
 * claim order would be measured on balls none of them is asked to take): corner_ai.c built in with its CK_SKIP hook */
static int force_six;
#define CK_SKIP(z) (force_six && (z) != CKD_SIX)
#include "sim/corner_ai.c"

static GkScene G;

/* run one delivery; returns 2 = caught by the keeper, 1 = punched / touched by him, 0 = not his; *claimed = he
 * committed to CLAIM at some point; *jumped = he left the ground / stretched for it */
static int deliver(int preset, fv2 from, fv2 to, fx vz, int att_k, fv2 att_at, int *claimed, int *jumped) {
    gk_scene_init(&G, preset, 0);
    int n = G.s.n_per_side, gk = n;
    if (att_k > 0) gk_scene_place(&G, 0, att_k, att_at);
    gk_scene_cross(&G, from, to, vz, FX(1.5));
    *claimed = *jumped = 0;
    for (int t = 0; t < 200; t++) {
        gk_scene_step(&G);
        const WpPlayer *k = &G.s.players[gk];
        if (k->ai_act == AI_GK_CLAIM) *claimed = 1;
        if (k->action == WP_ACT_KEEPER_JUMP) *jumped = 1;
        if (G.s.ball.owner == gk) return 2;
        if (G.s.ball.last_touch == gk) return 1;
        if (G.s.ball.last_touch >= 0 && G.s.ball.last_touch != 3) return 0;   /* someone else */
        if (G.s.phase != WP_PHASE_PLAY) return 0;
    }
    return 0;
}

int main(void) {
    fx hl = FX(40.0);
    /* 1. uncontested: dropping 2.5-3.5 m out, from either wing, two lofts */
    {
        int runs = 0, caught = 0;
        for (int side = -1; side <= 1; side += 2)
            for (int dy = -2; dy <= 2; dy++)
                for (int lo = 0; lo < 2; lo++) {
                    int c, j;
                    fv2 from = fv2_make(hl - FX(9.0), FX_INT(15 * side)), to = fv2_make(hl - FX(3.0), FX_INT(dy));
                    int r = deliver(WP_GK_BALANCED, from, to, lo ? FX(8.0) : FX(6.5), 0, from, &c, &j);
                    runs++; caught += r == 2;
                    if (r != 2) printf("  uncontested side %d dy %d loft %d: result %d (claimed %d jumped %d)\n", side, dy, lo, r, c, j);
                }
        printf("uncontested crosses ~3 m out: caught %d / %d\n", caught, runs);
        CHECKF(caught * 100 >= runs * 95, "caught %d/%d", caught, runs);
    }
    /* 2. an attacker on the ball's path, 4 m in front of the drop point toward the wing: he heads it first; the keeper
     *    holds (no claim, no jump) */
    {
        int runs = 0, held = 0;
        for (int side = -1; side <= 1; side += 2)
            for (int dy = -1; dy <= 1; dy++) {
                int c, j;
                fv2 from = fv2_make(hl - FX(9.0), FX_INT(15 * side)), to = fv2_make(hl - FX(4.0), FX_INT(dy));
                fv2 path = fv2_add(to, fv2_scale(fv2_norm(fv2_sub(from, to)), FX(4.0)));
                deliver(WP_GK_BALANCED, from, to, FX(6.5), 6, path, &c, &j);
                runs++; held += !c && !j;
                if (c || j) printf("  attacker first, side %d dy %d: claimed %d jumped %d\n", side, dy, c, j);
            }
        printf("attacker meets it first on its way in: keeper held %d / %d\n", held, runs);
        CHECKF(held == runs, "held %d/%d", held, runs);
    }
    /* 3. style: AI-taken corners (tools/playtest/corner_ai.c's setup, 40 seeds, everyone but the taker nudged +-0.5 m at
     *    the kick), delivered to the six-yard area (D-064: forced, see CK_SKIP above): the defending keeper's share of
     *    first touches orders Line < Balanced < Commander */
    force_six = 1;
    {
        static const int STY[3] = {WP_GK_LINE, WP_GK_BALANCED, WP_GK_COMMANDER};
        static const char *NM[3] = {"Line", "Balanced", "Commander"};
        int share[3] = {0, 0, 0}, goals[3] = {0, 0, 0}, n = 0;
        for (int o = 0; o < 3; o++) {
            n = 0;
            for (int seed = 0; seed < 40; seed++) {
                WpMatchConfig c = sim_config_7v7();
                c.seed = (uint32_t)(seed + 1);
                c.gk_style[1] = (uint8_t)STY[o];
                SimState *s = &G.s;
                sim_init(s, &c);
                for (int k = 0; k < WP_MAX_SEATS; k++) s->seat_player[k] = -1;
                s->ball.pos = fv2_make(s->pitch.length / 2 - FX(1.0), (seed & 1) ? -FX(8.0) : FX(8.0));
                s->ball.vel = fv2_make(FX(5.0), 0); s->ball.owner = -1; s->ball.last_touch = (int8_t)(s->n_per_side + 2);
                WpInput in; memset(&in, 0, sizeof in);
                int t;
                for (t = 0; t < 2000 && !(s->restart_kind == WP_RS_CORNER && s->restart_taker >= 0); t++) sim_step(s, &in);
                int tk = s->restart_taker;
                for (; t < 3000 && s->restart_kind == WP_RS_CORNER; t++) sim_step(s, &in);
                WpRng hr; wp_rng_seed(&hr, (uint64_t)(1000 + seed), 7);
                for (int i = 0; i < 2 * s->n_per_side; i++) {
                    if (i == tk) continue;
                    fx dx = (fx)wp_rng_range(&hr, (uint32_t)FX(1.0)) - FX(0.5);
                    fx dy = (fx)wp_rng_range(&hr, (uint32_t)FX(1.0)) - FX(0.5);
                    s->players[i].pos = fv2_add(s->players[i].pos, fv2_make(dx, dy));
                }
                int first = -1, sc0 = s->score[0];
                for (int k = 0; k < 300; k++) {
                    sim_step(s, &in);
                    if (first < 0 && s->ball.last_touch >= 0 && s->ball.last_touch != tk) first = s->ball.last_touch;
                }
                n++;
                share[o] += first == s->n_per_side;
                goals[o] += s->score[0] > sc0;
            }
            printf("AI corners, %-9s keeper: first touch %d / %d, goals %d\n", NM[o], share[o], n, goals[o]);
        }
        CHECKF(share[0] < share[1] && share[1] < share[2], "claim shares %d / %d / %d not ordered", share[0], share[1], share[2]);
    }
    force_six = 0;
    /* 4. the foul on the keeper: a jumping attacker into him while he is up in the air for it (deliveries he jumps for;
     *    a standing claim has nobody to foul in the air) */
    {
        int fouls = 0, jumps = 0;
        for (int dy = -2; dy <= 2; dy++)
            for (int lo = 0; lo < 2; lo++) {
                gk_scene_init(&G, WP_GK_COMMANDER, WP_RULE_FOULS);
                int n = G.s.n_per_side, gk = n, a = -1;
                fv2 from = fv2_make(hl - FX(9.0), FX(15.0)), to = fv2_make(hl - FX(3.0), FX_INT(dy));
                gk_scene_cross(&G, from, to, lo ? FX(9.0) : FX(7.5), FX(1.0));
                for (int t = 0; t < 200 && G.s.phase == WP_PHASE_PLAY; t++) {
                    const WpPlayer *k = &G.s.players[gk];
                    if (a < 0 && k->action == WP_ACT_KEEPER_JUMP && k->z > 0) {   /* he's up: an attacker jumps into him */
                        a = gk_scene_place(&G, 0, 6, fv2_add(k->pos, fv2_make(-FX(0.5), 0)));
                        G.s.players[a].vel = fv2_make(FX(3.0), 0);
                        G.s.players[a].vz = WP_JUMP_VZ; G.s.players[a].z = FX(0.05);
                    }
                    gk_scene_step(&G);
                    if (G.s.events & WP_EV_FOUL) break;
                }
                if (a < 0) continue;
                jumps++;
                fouls += (G.s.events & WP_EV_FOUL) && G.s.restart_kind == WP_RS_FREEKICK && G.s.restart_team == 1;
            }
        printf("attacker jumping into the keeper in the air: free kicks to the keeper's team %d / %d jumps\n", fouls, jumps);
        CHECKF(jumps >= 2 && fouls == jumps, "fouls %d / %d jumps", fouls, jumps);
    }
    return TEST_DONE();
}
