/* A human's corner (D-053, owner: "the nearby player is too near and I am never able to send a long kick for header
 * in the D-area"): runners attack the box, the short option keeps ~10 m off, a skipped walk-up places everyone, and
 * the dead-ball lob meter is slow enough to pick a man in the box. D-058: with SHOOT pressed while the ball is in the
 * air his runner attacks it and wins a fair share of the header duels (the old timing: none). */
#include <stdio.h>
#include <string.h>
#include "test_util.h"
#include "sim/sim.h"
#include "sim/sim_internal.h"
#include "sim/tuning.h"

static SimState s;
static void step(WpSeatInput in) { WpInput a; memset(&a, 0, sizeof a); a.seat[0] = in; sim_step(&s, &a); }
static const WpSeatInput NOIN = {0, 0, 0};

/* our corner at the +x end (first half: team 0 attacks +x); returns once the restart is set (SETUP) */
static void corner(uint32_t seed, int left) {
    WpMatchConfig c = sim_config_7v7();
    c.seed = seed;
    sim_init(&s, &c);
    s.ball.pos = fv2_make(s.pitch.length / 2 - FX(1.0), left ? -FX(8.0) : FX(8.0));
    s.ball.vel = fv2_make(FX(5.0), 0); s.ball.owner = -1; s.ball.last_touch = (int8_t)(s.n_per_side + 2);
    for (int t = 0; t < 1500 && !(s.restart_kind == WP_RS_CORNER && s.restart_taker >= 0); t++) step(NOIN);
}

static int in_their_box(fv2 p) {
    fx hl = s.pitch.length / 2;
    return p.x > hl - fx_mul(s.pitch.length, FX(0.157)) && fx_abs(p.y) < fx_mul(s.pitch.width, FX(0.3));
}

static void count(int *box, fx *nearest) {
    int tk = s.restart_taker;
    *box = 0; *nearest = FX(99.0);
    for (int j = 0; j < s.n_per_side; j++) {
        if (j == tk || s.players[j].role == WP_ROLE_KEEPER) continue;
        *box += in_their_box(s.players[j].pos);
        fx d = fv2_len(fv2_sub(s.players[j].pos, s.ball.pos));
        if (d < *nearest) *nearest = d;
    }
}

int main(void) {
    /* 1. waiting: the walk-up ends with runners in the box, nobody crowding the taker */
    for (int k = 0; k < 4; k++) {
        corner((uint32_t)(k + 1), k & 1);
        CHECK(s.seat_player[0] == s.restart_taker);
        for (int t = 0; t < 900 && !(s.phase == WP_PHASE_PLAY && s.ball.owner == s.restart_taker); t++) step(NOIN);
        int box; fx near;
        count(&box, &near);
        printf("corner %d (waited): our men in the box %d, nearest team-mate %.1f m\n", k, box, near / 65536.0);
        CHECK(box >= 3);
        CHECK(near >= FX(8.0));
    }
    /* 2. a button skips the walk-up: everyone is simply there */
    corner(7, 0);
    step(NOIN);
    step((WpSeatInput){0, 0, WP_BTN_PASS});
    step(NOIN);
    {
        int box; fx near;
        count(&box, &near);
        printf("corner (skipped): phase %d, our men in the box %d\n", s.phase, box);
        CHECK(s.phase == WP_PHASE_PLAY && box >= 3);
    }
    /* 3. the dead-ball meter: a mid hold aimed at the penalty spot goes to a man in the box (to his head) */
    {
        int got = 0, n = 0;
        for (int k = 0; k < 4; k++) {
            corner((uint32_t)(k + 11), k & 1);
            for (int t = 0; t < 900 && !(s.phase == WP_PHASE_PLAY && s.ball.owner == s.restart_taker); t++) step(NOIN);
            int me = s.restart_taker;
            CHECK(lob_ramp_ticks(&s, me) == T_LOB_SET_RAMP);
            fv2 u = fv2_norm(fv2_sub(fv2_make(s.pitch.length / 2 - FX(9.0), 0), s.ball.pos));
            WpSeatInput in = {(int8_t)(u.x * 127 / 65536), (int8_t)(u.y * 127 / 65536), WP_BTN_LOB};
            for (int t = 0; t < T_LOB_TAP_TICKS + T_LOB_SET_RAMP * 4 / 10; t++) step(in);
            in.buttons = 0;
            step(in);
            int r = s.players[me].kick.to - 1;
            n++;
            got += r >= 0 && in_their_box(s.players[r].pos);
        }
        printf("dead-ball meter at the penalty spot: to a man in the box %d/%d\n", got, n);
        CHECK(got == n);
    }
    /* 4. the way it's played: A pressed at once (it skips the walk-up AND starts the meter), keyboard 8-way "down"
     *    from the flag (along the goal line); the hold walks the ball out: short option -> near post -> spot -> far post */
    {
        int prev_d = -1, mono = 1, in_box = 0, dead = 0;
        for (int hold = 30; hold <= 54; hold += 12) {
            corner(3, 0);
            WpSeatInput in = {0, -127, WP_BTN_LOB};       /* (+y flag: down = along the line, toward the goal) */
            for (int t = 0; t < hold; t++) step(in);
            int me = s.seat_player[0];
            in.buttons = 0;
            for (int t = 0; t < 10; t++) step(in);
            int r = s.players[me].kick.to - 1;
            dead += fx_abs(s.ball.vel.x) + fx_abs(s.ball.vel.y) < FX(1.0);
            if (r >= 0) {
                in_box += in_their_box(s.players[r].pos);
                int dd = (int)(fv2_len(fv2_sub(s.players[r].pos, s.players[me].pos)) / 65536);
                if (dd < prev_d) mono = 0;
                prev_d = dd;
            }
            printf("pressed at once, keyboard down, hold %d: to p%d (in the box %d)\n", hold, r, r >= 0 && in_their_box(s.players[r].pos));
        }
        CHECK(in_box == 3);
        CHECK(mono);
        CHECK(dead == 0);                                 /* never popped straight up */
    }
    /* 5. D-058: the corner to a runner in the box with SHOOT pressed while it is in the air (early or late): the
     *    attackers head it first in a fair share of corners, without the button never (he controls / cushions it,
     *    D-047); goals stay realistic. Everyone but the taker is nudged up to +-0.5 m at the kick (the setups would
     *    otherwise repeat). Measured (tools/playtest/corner_duel.c, 240 corners): 35-39% headed, ~10% goals. */
    {
        int n = 0, heads[3] = {0, 0, 0}, goals[3] = {0, 0, 0};
        for (int mode = 0; mode < 3; mode++)                 /* 0: no button, 1: SHOOT 20 ticks after the kick, 2: 60 */
            for (int k = 0; k < 16; k++)
                for (int hold = 30; hold <= 54; hold += 12) {
                    corner((uint32_t)(k + 1), k & 1);
                    fv2 u = fv2_norm(fv2_sub(fv2_make(s.pitch.length / 2 - FX(9.0), 0), s.restart_spot));
                    WpSeatInput in = {(int8_t)(u.x * 127 / 65536), (int8_t)(u.y * 127 / 65536), WP_BTN_LOB};
                    for (int t = 0; t < hold; t++) step(in);
                    int me = s.seat_player[0];
                    in.buttons = 0;
                    step(in);
                    WpRng hr; wp_rng_seed(&hr, (uint64_t)(1000 + k * 16 + hold), 7);
                    for (int i = 0; i < 2 * s.n_per_side; i++) {
                        if (i == me) continue;
                        fx dx = (fx)wp_rng_range(&hr, (uint32_t)FX(1.0)) - FX(0.5);
                        fx dy = (fx)wp_rng_range(&hr, (uint32_t)FX(1.0)) - FX(0.5);
                        s.players[i].pos = fv2_add(s.players[i].pos, fv2_make(dx, dy));
                    }
                    int first = -1, sc0 = s.score[0], press = mode == 1 ? 20 : 60;
                    for (int t = 0; t < 240; t++) {
                        WpSeatInput q = NOIN;
                        if (mode && t >= press && t < press + 4) q.buttons = WP_BTN_SHOOT;
                        step(q);
                        if (first < 0 && s.ball.last_touch >= 0 && s.ball.last_touch != me) {
                            first = s.ball.last_touch;
                            heads[mode] += s.players[first].team == 0 && s.players[first].last_touch_kind == WP_LT_HEADER;
                        }
                    }
                    goals[mode] += s.score[0] > sc0;
                    if (mode == 0) n++;
                }
        printf("corner to the box, %d each: attackers' headers first - no button %d, SHOOT early %d, late %d; goals %d / %d / %d\n",
               n, heads[0], heads[1], heads[2], goals[0], goals[1], goals[2]);
        CHECK(heads[0] == 0);
        for (int m = 1; m < 3; m++) {
            CHECKF(heads[m] * 100 >= n * 25 && heads[m] * 100 <= n * 60, "mode %d: attackers headed %d/%d", m, heads[m], n);
            CHECKF(goals[m] * 100 <= n * 20, "mode %d: goals %d/%d", m, goals[m], n);
        }
    }
    return TEST_DONE();
}
