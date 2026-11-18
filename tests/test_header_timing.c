/* Header timing (D-058): a header attempt takes off so the head is up at the ball as it arrives - from the contact
 * ring (the real flight, with drag), not the old drag-free guess that had a dropping ball arrive too soon (the man
 * jumped ~0.5 s early and was falling, or back on the grass, when it came). Lofted balls of several lengths come
 * down over a lone man's head (a jumping header) with SHOOT pressed early (a buffered intent): he must head it within
 * a few ticks of its arrival, still rising or at the top of his jump (the old timing: falling at 2.3 m/s, or missed). */
#include <stdio.h>
#include "test_util.h"
#include "sim_test_helpers.h"
#include "sim/sim_internal.h"

#define ME 6      /* 7v7 team 0 striker, seat 0 */

/* a lob from `from` whose real flight comes down through z_end over `at` (as test_intent's lob_at) */
static void lob_at(SimState *s, fv2 from, fv2 at, fx z_end) {
    fx d = fv2_len(fv2_sub(at, from)), D = d;
    for (int it = 0; it < 30; it++) {
        fx vz = T_LOB_VZ_BASE + fx_mul(T_LOB_VZ_PER_M, D), x; int t;
        ball_flight_to(ball_lob_speed_for(D, vz), vz, 0, z_end, &x, &t);
        D += d - x;
    }
    fx vz = T_LOB_VZ_BASE + fx_mul(T_LOB_VZ_PER_M, D);
    s->ball.pos = from; s->ball.z = 0; s->ball.owner = -1; s->ball.last_touch = -1;
    s->ball.vel = fv2_scale(fv2_norm(fv2_sub(at, from)), ball_lob_speed_for(D, vz));
    s->ball.vz = vz;
}

int main(void) {
    static SimState s;
    static const int LEN[] = {12, 18, 25, 32, 40};
    static const fx ZEND[] = {FX(2.05), FX(2.25), FX(2.45)};
    int n = 0, headed = 0, near_top = 0;
    for (int li = 0; li < 5; li++)
        for (int zi = 0; zi < 3; zi++) {
            WpMatchConfig cfg = sim_config_7v7();
            cfg.rules = 0;
            sim_init(&s, &cfg);
            s.flags |= WP_SIMF_STATIC_OTHERS;                 /* everyone else parked off the pitch */
            for (int i = 0; i < 2 * s.n_per_side; i++)
                if (i != ME) s.players[i].pos = fv2_make(FX(-30.0) + i * FX(2.0), FX(70.0));
            s.seat_player[0] = ME;
            fv2 at = fv2_make(0, 0);
            s.players[ME].pos = at;
            s.players[ME].facing = DEG_TO_ANG(180);
            fv2 from = fv2_add(at, fv2_make(FX_INT(LEN[li]) * 4 / 5, -FX_INT(LEN[li]) * 3 / 5));   /* from a wing, ahead */
            lob_at(&s, from, at, ZEND[zi]);
            int arrive = 0;                               /* the tick the real ball passes over his head point */
            {
                WpBall b = s.ball;
                fv2 head = fv2_add(at, fv2_from_angle(s.players[ME].facing, T_HEAD_FWD));
                int64_t bd = -1;
                for (int k = 0; k < 400; k++) {
                    int64_t d2 = fv2_len2_wide(fv2_sub(b.pos, head));
                    if (bd < 0 || d2 < bd) { bd = d2; arrive = k; }
                    ball_predict_tick(&s.pitch, &b);
                }
            }
            int pressed = 0, took_off = -1, contact = -1;
            fx top = 0, vz_at = 0, dz_at = 0;
            for (int t = 0; t < 400 && contact < 0; t++) {
                fx eta = fx_div(fv2_len(fv2_sub(s.ball.pos, at)), fx_max(fv2_len(s.ball.vel), FX(1.0)));
                WpSeatInput in = NOIN;
                if (!pressed && eta < FX(1.6)) { in.buttons = WP_BTN_SHOOT; pressed = 1; }   /* early: buffered */
                fx vz0 = s.players[ME].vz;
                uint16_t ev = run_seat(&s, in, 1);
                const WpPlayer *p = &s.players[ME];
                if (took_off < 0 && p->z > 0) took_off = t;
                if (p->z > top) top = p->z;
                if ((ev & WP_EV_HEADER) && s.ball.last_touch == ME) { contact = t; vz_at = vz0; dz_at = s.ball.z - (p->z + T_HEAD_Z); }
                if (s.ball.z == 0 && s.ball.vz == 0) break;
            }
            /* on time: headed within a few ticks of the ball's arrival, still going up or at the top (not falling back
             * after an early jump); a ball above his reach: the apex (take-off + ~21 ticks) meets it */
            int apex = took_off + 21;
            int ok_top = contact >= 0 && vz_at > -FX(1.0) && contact >= arrive - 6 && contact <= arrive + 1 &&
                         (ZEND[zi] < FX(2.4) || (apex >= arrive - 4 && apex <= arrive + 4));
            printf("lob %2d m, down through %.2f m: arrives t%d, took off t%d (apex ~t%d), head contact t%d at %.2f m "
                   "(ball %.2f m above his head centre, his vz %.2f)\n",
                   LEN[li], tod(ZEND[zi]), arrive, took_off, apex, contact, tod(top), tod(dz_at), tod(vz_at));
            n++;
            headed += contact >= 0;
            near_top += ok_top;
        }
    printf("headed %d/%d, on time %d/%d\n", headed, n, near_top, n);
    CHECKF(headed == n, "headed %d/%d lofted balls", headed, n);
    CHECKF(near_top == n, "on time %d/%d", near_top, n);
    return TEST_DONE();
}
