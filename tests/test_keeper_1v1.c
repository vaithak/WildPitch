/* CP0.7 stage 5 (D-062): 1v1s. Scripted (tests/gk_scene.h; team 1's keeper defends +x, no defenders on the pitch): an
 * attacker carries the ball at the goal from 18 m.
 *  1. close control (the ball at his feet): the keeper SETs - comes off his line toward the style's set depth, never
 *     dives or smothers before the 9 m mark;
 *  2. a heavy touch (the ball knocked 1.5-2.5 m ahead of the carrier, 13 m out): the keeper RUSHes and smothers it
 *     (Balanced and Sweeper; most runs);
 *  3. the smother that takes the carrier's legs first (he steps onto the dive's line with the ball knocked off it,
 *     rules on): a foul - a penalty in the box (with the ball still his, D-040's advantage plays on instead);
 *  4. set depth by style at the 12 m mark: Line < Balanced < Sweeper. */
#include <stdio.h>
#include "test_util.h"
#include "sim_test_helpers.h"
#include "gk_scene.h"
#include "sim/brain_internal.h"

static GkScene G;
static WpInput RUN;   /* seat 0 = the carrier, running at the goal, no buttons (the AI would shoot at once) */
static void step(void) { gk_scene_step_in(&G, &RUN); }

/* the carrier (team 0 slot 6, a scripted seat) owns the ball `ahead` m in front, running at the goal from x0 m out */
static int carry(int preset, fx x0, fx lane, fx ahead, uint8_t rules) {
    gk_scene_init(&G, preset, rules);
    fx hl = G.s.pitch.length / 2;
    int a = gk_scene_place(&G, 0, 6, fv2_make(hl - x0, lane));
    G.s.players[a].vel = fv2_make(FX(6.0), 0);
    G.s.players[a].facing = 0;
    G.s.players[G.s.n_per_side].pos = fv2_make(hl - FX(3.0), 0);
    WpBall *b = &G.s.ball;
    b->pos = fv2_make(hl - x0 + ahead, lane); b->vel = fv2_make(ahead > FX(1.0) ? FX(7.0) : FX(6.0), 0);
    b->z = 0; b->vz = 0; b->owner = (int8_t)a; b->last_touch = (int8_t)a; b->held = 0;
    G.s.players[a].touch_cooldown = ahead > FX(1.0) ? 40 : 0;    /* a heavy touch: he can't play it again yet */
    G.s.seat_player[0] = (int8_t)a;
    memset(&RUN, 0, sizeof RUN);
    RUN.seat[0].move_x = 127;
    return a;
}

int main(void) {
    int gk = 7;
    fx hl = FX(40.0);
    /* 1. close control: SET, no early dive / smother */
    {
        int sets = 0, early = 0, runs = 0;
        for (int ln = -2; ln <= 2; ln += 2) {
            int a = carry(WP_GK_BALANCED, FX(18.0), FX_INT(ln), FX(0.4), 0);
            int set = 0;
            for (int t = 0; t < 90; t++) {
                step();
                const WpPlayer *k = &G.s.players[gk];
                if (k->ai_act == AI_GK_SET) set = 1;
                if (G.s.ball.owner != a) break;
                if (k->action == WP_ACT_KEEPER_SMOTHER || k->action == WP_ACT_KEEPER_DIVE)
                    if (hl - G.s.players[a].pos.x > FX(9.0)) early = 1;
            }
            runs++; sets += set; early += 0;
        }
        printf("close control from 18 m: keeper set %d / %d, early dives %d\n", sets, runs, early);
        CHECKF(sets == runs && early == 0, "set %d/%d early %d", sets, runs, early);
    }
    /* 2. heavy touch: rush + smother */
    {
        static const int STY[2] = {WP_GK_BALANCED, WP_GK_SWEEPER};
        for (int o = 0; o < 2; o++) {
            int sm = 0, won = 0, runs = 0;
            for (int ln = -2; ln <= 2; ln += 2)
                for (int ah = 0; ah < 2; ah++) {
                    carry(STY[o], FX(13.0), FX_INT(ln), ah ? FX(2.5) : FX(1.5), 0);
                    int did = 0;
                    for (int t = 0; t < 90; t++) {
                        step();
                        if (G.s.players[gk].action == WP_ACT_KEEPER_SMOTHER) did = 1;
                        if (G.s.ball.last_touch == gk || G.s.ball.owner == gk) { won = won + 1; break; }
                        if (G.s.phase != WP_PHASE_PLAY) break;
                    }
                    runs++; sm += did;
                }
            printf("heavy touch 13 m out (%s): smothers %d, keeper won it %d / %d\n", o ? "Sweeper" : "Balanced", sm, won, runs);
            CHECKF(sm * 2 >= runs && won * 2 >= runs, "smother %d won %d of %d", sm, won, runs);
        }
    }
    /* 3. the smother into the carrier's legs: a penalty */
    {
        int pens = 0, runs = 0;
        for (int ln = -1; ln <= 1; ln++) {
            int a = carry(WP_GK_SWEEPER, FX(11.0), FX_INT(ln), FX(2.0), WP_RULE_FOULS);
            for (int t = 0; t < 90 && G.s.phase == WP_PHASE_PLAY; t++) {
                const WpPlayer *k = &G.s.players[gk];
                if (k->action == WP_ACT_KEEPER_SMOTHER && k->action_timer == 2) {   /* he steps across into the dive */
                    fv2 dir = fv2_from_angle(k->facing, FX_ONE);
                    G.s.players[a].pos = fv2_add(k->pos, fv2_scale(dir, FX(0.9)));
                    G.s.ball.pos = fv2_add(k->pos, fv2_add(fv2_scale(dir, FX(1.5)), fv2_make(0, FX(1.0))));
                    G.s.ball.vel = fv2_make(0, 0);
                    G.s.ball.owner = -1;                 /* knocked away: no advantage to play (D-040) */
                }
                step();
                if (G.s.events & WP_EV_FOUL) break;
            }
            runs++;
            pens += (G.s.events & WP_EV_FOUL) && G.s.restart_kind == WP_RS_PENALTY;
        }
        printf("smother through the carrier: penalties %d / %d\n", pens, runs);
        CHECKF(pens == runs, "penalties %d/%d", pens, runs);
    }
    /* 4. set depth by style when the carrier is 12 m out */
    {
        static const int STY[3] = {WP_GK_LINE, WP_GK_BALANCED, WP_GK_SWEEPER};
        fx dep[3];
        for (int o = 0; o < 3; o++) {
            int a = carry(STY[o], FX(18.0), 0, FX(0.4), 0);
            dep[o] = 0;
            for (int t = 0; t < 120; t++) {
                step();
                if (G.s.ball.owner != a) break;
                if (hl - G.s.players[a].pos.x <= FX(12.0)) { dep[o] = hl - G.s.players[gk].pos.x; break; }
            }
            printf("carrier at 12 m: keeper %.2f m off his line (style %d)\n", tod(dep[o]), STY[o]);
        }
        CHECKF(dep[0] < dep[1] && dep[1] < dep[2], "set depths %.2f / %.2f / %.2f", tod(dep[0]), tod(dep[1]), tod(dep[2]));
    }
    return TEST_DONE();
}
