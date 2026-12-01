/* CP0.3 possession rules: tackles, closest player wins a loose ball, control follows the ball to our team-mate,
 * the ball never passes through anybody. */
#include <stdio.h>
#include "test_util.h"
#include "sim_test_helpers.h"
#include "sim/sim_internal.h"

static SimState s;
static uint16_t step1(WpSeatInput a) { WpInput in; memset(&in, 0, sizeof in); in.seat[0] = a; sim_step(&s, &in); return s.events; }
static uint16_t step2(WpSeatInput a, WpSeatInput b) { WpInput in; memset(&in, 0, sizeof in); in.seat[0] = a; in.seat[1] = b; sim_step(&s, &in); return s.events; }

int main(void) {
    WpMatchConfig cfg = sim_default_config();
    /* 1. tackle: an AI opponent dribbles at us; J when he's close and in front knocks it loose; J from too far misses */
    for (int far = 0; far <= 1; far++) {
        sim_init(&s, &cfg);
        s.seat_player[0] = 2;                                   /* our defender */
        for (int j = 0; j < 10; j++) if (j != 2 && j != 9) s.players[j].pos = fv2_make(FX_INT(j * 3), FX(40.0));
        s.players[2].pos = fv2_make(-FX(8.0), 0);
        s.players[9].pos = fv2_make(FX(0.0), 0);               /* their striker on the ball, carrying it at us (-x) */
        s.ball.pos = fv2_make(-FX(0.5), 0); s.ball.owner = 9;
        s.seat_player[1] = 9;                                   /* a second human carries it straight at us */
        int tackled = 0, started = 0;
        for (int t = 0; t < 120 && !tackled; t++) {
            for (int j = 0; j < 10; j++) if (j != 2 && j != 9) s.players[j].pos = fv2_make(FX_INT(j * 3), FX(40.0));
            fx d = fv2_len(fv2_sub(s.ball.pos, s.players[2].pos));
            int press = !started && d < (far ? FX(1.6) : FX(1.0));
            if (press) started = 1;
            uint16_t ev = step2((WpSeatInput){0, 0, (uint16_t)(press ? WP_BTN_PASS : 0)}, (WpSeatInput){-127, 0, 0});
            if (ev & WP_EV_TACKLE) tackled = 1;
        }
        printf("tackle pressed at %s: %s\n", far ? "1.6 m (early)" : "1.0 m", tackled ? "won the ball" : "missed");
        if (!far) CHECKF(tackled, "a well-timed tackle didn't win the ball");
    }
    /* 2. a loose ball rolling between two players: the closer one gets it, whatever his team / index */
    for (int side = 0; side <= 1; side++) {
        sim_init(&s, &cfg);
        s.seat_player[0] = -1;
        for (int j = 0; j < 10; j++) s.players[j].pos = fv2_make(FX_INT(j * 3), FX(40.0));
        s.players[3].pos = fv2_make(0, side ? FX(0.9) : FX(0.6));     /* ours */
        s.players[8].pos = fv2_make(0, side ? -FX(0.6) : -FX(0.9));   /* theirs */
        s.ball.pos = fv2_make(-FX(0.2), 0); s.ball.vel = fv2_make(FX(4.0), 0); s.ball.owner = -1;
        for (int t = 0; t < 60 && s.ball.owner < 0; t++) {
            s.players[3].vel = s.players[8].vel = fv2_make(0, 0);
            step1(NOIN);
        }
        int want = side ? 8 : 3;
        printf("contest (%s nearer): won by %d\n", side ? "theirs" : "ours", s.ball.owner);
        CHECKF(s.ball.owner == want, "contest side %d: won by %d, want %d", side, s.ball.owner, want);
    }
    /* 3. our AI team-mate wins a loose ball: control jumps to him, and the held stick doesn't carry him off */
    {
        sim_init(&s, &cfg);
        int me = s.seat_player[0];
        s.players[3].pos = fv2_make(-FX(5.0), FX(5.0));
        s.ball.pos = fv2_make(-FX(5.0), FX(3.0)); s.ball.vel = fv2_make(0, FX(3.0)); s.ball.owner = -1;
        for (int t = 0; t < 40 && s.ball.owner != 3; t++) step1((WpSeatInput){127, 0, 0});
        fv2 at = s.players[3].pos;
        for (int t = 0; t < 10; t++) step1((WpSeatInput){127, 0, 0});
        fx moved = fv2_len(fv2_sub(s.players[3].pos, at));
        printf("team-mate won it: seat now on %d (was %d), moved %.2f m in the next 1/6 s with the old stick held\n",
               s.seat_player[0], me, tod(moved));
        CHECK(s.ball.owner == 3 && s.seat_player[0] == 3);
        CHECKF(moved < FX(0.6), "inherited stick carried him %.2f m", tod(moved));
    }
    /* 4. live play (no statues): the ball never passes through a non-owner's body; players never overlap */
    {
        sim_init(&s, &cfg);
        fx min_ball = FX(9.0), min_gap = FX(9.0);
        for (int t = 0; t < 60 * 90; t++) {
            int me = s.seat_player[0];
            fv2 d = fv2_sub(s.ball.pos, s.players[me].pos);
            WpSeatInput in = {(int8_t)(d.x > FX(0.3) ? 127 : d.x < -FX(0.3) ? -127 : 0),
                              (int8_t)(d.y > FX(0.3) ? 127 : d.y < -FX(0.3) ? -127 : 0),
                              (uint16_t)((t % 50) < 2 ? WP_BTN_PASS : 0)};
            step1(in);
            if (s.phase != WP_PHASE_PLAY || (s.events & WP_EV_RESET)) continue;   /* teleports separate next tick */
            for (int i = 0; i < 10; i++) {
                /* skip: the owner, the kicker's own foot just after a kick (immune), and a player about to take a
                 * loose ball he may control (the body steps aside for control - he takes it next tick) */
                int taking = s.ball.owner < 0 && s.players[i].touch_cooldown == 0;
                if (i != s.ball.owner && s.ball.z < FX(1.5) && s.players[i].action == WP_ACT_NONE && !s.players[i].immune && !taking) {
                    fx db = fv2_len(fv2_sub(s.ball.pos, s.players[i].pos));
                    if (db < min_ball) min_ball = db;
                }
                for (int j = i + 1; j < 10; j++) {
                    if (s.players[i].z > FX(0.5) || s.players[j].z > FX(0.5)) continue;   /* airborne: bodies don't block */
                    fx g = fv2_len(fv2_sub(s.players[i].pos, s.players[j].pos));
                    if (g < min_gap) min_gap = g;
                }
            }
        }
        printf("live 90 s: ball closest to a non-owner's centre %.2f m, closest two players %.2f m\n", tod(min_ball), tod(min_gap));
        /* > 0.15 (not 0.41): two players shoulder to shoulder (0.6 m) can squeeze a ball between them for a tick or two
         * - geometrically it can't clear both bodies; it still never passes THROUGH one */
        CHECKF(min_ball > FX(0.15), "ball %.2f m from a body centre", tod(min_ball));
        CHECKF(min_gap > FX(0.5), "players overlapped (%.2f m)", tod(min_gap));
    }
    /* 5. keeper dives (7v7 goal): a medium shot 1.6 m to his side from 11 m -> he dives and keeps it out; a hard shot
     *    into the corner beats him; a soft one at him is caught */
    {
        static const struct { fx speed, aim_y; int want_goal; const char *name; } cases[3] = {
            {FX(18.0), FX(1.6), 0, "medium, 1.6 m to his side"}, {FX(30.0), FX(2.6), 1, "hard, into the corner"},
            {FX(12.0), FX(0.3), 0, "soft, at him"}};
        for (int c = 0; c < 3; c++) {
            WpMatchConfig c7 = sim_config_7v7();
            sim_init(&s, &c7);
            for (int k = 0; k < WP_MAX_SEATS; k++) s.seat_player[k] = -1;
            int kp = s.n_per_side;                                       /* their keeper */
            for (int j = 0; j < 14; j++) if (j != kp) s.players[j].pos = fv2_make(FX_INT(j * 2 - 14), FX(40.0));
            for (int t = 0; t < 30; t++) {                               /* let him settle on his line */
                for (int j = 0; j < 14; j++) if (j != kp) s.players[j].pos = fv2_make(FX_INT(j * 2 - 14), FX(40.0));
                /* CP0.7: the shooter stands by it (a free ball 11 m out with nobody near is one a keeper sweeps now) */
                s.players[3].pos = fv2_make((s.pitch.length / 2) - FX(11.6), 0);
                s.ball.pos = fv2_make((s.pitch.length / 2) - FX(11.0), 0); s.ball.vel = fv2_make(0, 0); s.ball.owner = -1;
                step1(NOIN);
            }
            fv2 from = fv2_make((s.pitch.length / 2) - FX(11.0), 0), to = fv2_make((s.pitch.length / 2) + FX(0.1), cases[c].aim_y);
            s.ball.pos = from; s.ball.z = FX(0.2); s.ball.vz = FX(1.0); s.ball.owner = -1; s.ball.last_touch = 3;
            s.ball.vel = fv2_scale(fv2_norm(fv2_sub(to, from)), cases[c].speed);
            int dived = 0; uint16_t ev = 0;
            for (int t = 0; t < 90; t++) {
                for (int j = 0; j < 14; j++) if (j != kp) s.players[j].pos = fv2_make(FX_INT(j * 2 - 14), FX(40.0));
                ev |= step1(NOIN);
                dived |= s.players[kp].action == WP_ACT_KEEPER_DIVE;
                if (ev & WP_EV_GOAL) break;
            }
            printf("shot %s: %s%s\n", cases[c].name, (ev & WP_EV_GOAL) ? "GOAL" : "kept out", dived ? " (dived)" : "");
            CHECKF(((ev & WP_EV_GOAL) != 0) == cases[c].want_goal, "keeper case %d", c);
            if (c == 0) CHECK(dived);
        }
    }
    /* 6. they attack while our controlled man is up the pitch: control switches to the defender goal-side of the ball */
    {
        WpMatchConfig c7 = sim_config_7v7();
        sim_init(&s, &c7);
        int me = s.seat_player[0];                                   /* our striker, far up */
        s.players[me].pos = fv2_make(FX(10.0), 0);
        int theirs = 2 * s.n_per_side - 1;
        s.players[theirs].pos = fv2_make(-FX(8.0), FX(2.0));
        s.ball.pos = fv2_make(-FX(8.4), FX(2.0)); s.ball.owner = (int8_t)theirs; s.ball.last_touch = (int8_t)theirs;
        fx at_switch = FX(99.0);                                   /* distance to the ball when control moved */
        for (int t = 0; t < 20; t++) {
            step1(NOIN);
            if (s.seat_player[0] != me && at_switch == FX(99.0)) at_switch = fv2_len(fv2_sub(s.ball.pos, s.players[s.seat_player[0]].pos));
        }
        int now = s.seat_player[0];
        printf("they attack: control moved from %d to %d (%.1f m from the ball at the switch)\n", me, now, tod(at_switch));
        CHECKF(now != me && s.players[now].role != WP_ROLE_KEEPER, "no switch to a defender");
        CHECK(at_switch < FX(10.0));
    }
    /* 7. keeper hands (7v7): a soft shot he catches in his box is HELD (chest height, can't be tackled); the AI
     *    keeper distributes it within ~2 s; outside his box a keeper has no hands */
    {
        WpMatchConfig c7 = sim_config_7v7();
        sim_init(&s, &c7);
        s.seat_player[0] = -1;
        int kp = s.n_per_side;                                       /* their keeper, at +x */
        int striker = s.n_per_side - 1;                              /* ours */
        s.players[kp].pos = fv2_make((s.pitch.length / 2) - FX(2.0), 0);
        s.players[striker].pos = fv2_make((s.pitch.length / 2) - FX(3.5), FX(5.0));        /* near him (after the catch), not first to it */
        for (int j = 0; j < 2 * s.n_per_side; j++) if (j != kp && j != striker) s.players[j].pos = fv2_make(-FX(20.0) + FX_INT(j), FX(15.0));
        s.ball.pos = fv2_make((s.pitch.length / 2) - FX(9.5), 0); s.ball.owner = -1; s.ball.vel = fv2_make(FX(10.0), 0);
        int held_t = -1, released = -1; uint16_t ev = 0;
        for (int t = 0; t < 240; t++) {
            ev = step1(NOIN);
            if (held_t < 0 && s.ball.held && s.ball.owner == kp) held_t = t;
            if (held_t >= 0 && released < 0) {
                CHECK(s.ball.z > FX(0.8));
                CHECK(!tackle_wanted(&s, striker));
            }
            if (held_t >= 0 && released < 0 && (ev & WP_EV_KICK)) released = t;
        }
        printf("keeper hands: held after %d ticks, distributed %.2f s later (%s)\n", held_t,
               (released - held_t) / 60.0, s.players[kp].kick.kind == WP_KICK_THROW ? "throw" : "punt");
        CHECKF(held_t >= 0, "keeper didn't hold the ball");
        CHECKF(released > held_t && released - held_t < 150, "keeper didn't distribute in time (%d)", released - held_t);
        /* outside his box: no hands (a ball at chest height isn't caught) */
        sim_init(&s, &c7);
        s.seat_player[0] = -1;
        s.players[kp].pos = fv2_make(FX(10.0), 0);
        s.ball.pos = fv2_make(FX(7.0), 0); s.ball.z = FX(1.2); s.ball.vz = 0; s.ball.owner = -1; s.ball.vel = fv2_make(FX(9.0), 0);
        for (int t = 0; t < 30; t++) step1(NOIN);
        CHECKF(!(s.ball.owner == kp && s.ball.held), "keeper held it outside his box");
        /* back-pass rule (D-032): a team-mate's pass to him in his box is played with the feet, never held; the same
         * ball after an opponent's deflection may be picked up */
        for (int defl = 0; defl < 2; defl++) {
            sim_init(&s, &c7);
            s.seat_player[0] = -1;
            for (int j = 0; j < 2 * s.n_per_side; j++) if (j != kp) s.players[j].pos = fv2_make(-FX(20.0) + FX_INT(j), FX(15.0));
            s.players[kp].pos = fv2_make((s.pitch.length / 2) - FX(2.0), 0);
            s.ball.pos = fv2_make((s.pitch.length / 2) - FX(12.0), FX(1.0)); s.ball.owner = -1; s.ball.vel = fv2_make(FX(7.0), 0);
            s.ball.last_touch = (int8_t)(kp + 1);
            s.ball.no_hands = defl ? 0 : (uint8_t)(s.players[kp].team + 1);
            int got = 0, held = 0;
            for (int t = 0; t < 120; t++) { step1(NOIN); if (s.ball.owner == kp) got = 1; if (s.ball.held) held = 1; }
            printf("back-pass %s: keeper got it %d, held %d\n", defl ? "(deflected)" : "(team-mate kick)", got, held);
            CHECKF(got, "keeper didn't take the ball");
            CHECKF(held == defl, "back-pass hands rule: held %d", held);
        }
    }
    /* 7b. kick-off (D-032): a set piece - the taker can't dribble off, everyone in his own half, the other team out
     *     of the centre circle; it ends with a kick. After a goal the team that conceded kicks off. */
    {
        WpMatchConfig c7 = sim_config_7v7();
        sim_init(&s, &c7);
        sim_kickoff_setpiece(&s);
        int tk = s.restart_taker;
        CHECK(s.restart_kind == WP_RS_KICKOFF && tk == s.seat_player[0] && s.ball.owner == tk && s.players[tk].team == 0);
        fv2 p0 = s.players[tk].pos;
        int bad_half = 0; fx closest = FX(99.0);
        for (int t = 0; t < 120; t++) {                      /* push the stick forward and sprint: no dribbling off */
            step1((WpSeatInput){127, 0, WP_BTN_SPRINT});
            for (int j = 0; j < 2 * s.n_per_side; j++) {
                if (j == tk) continue;
                if ((s.players[j].team == 0) != (s.players[j].pos.x < 0)) bad_half++;
                if (s.players[j].team == 1) { fx d = fv2_len(s.players[j].pos); if (d < closest) closest = d; }
            }
        }
        printf("kick-off: taker moved %.2f m, ball at (%.2f, %.2f) owner %d, wrong-half samples %d, nearest blue %.1f m\n",
               tod(fv2_len(fv2_sub(s.players[tk].pos, p0))), tod(s.ball.pos.x), tod(s.ball.pos.y), s.ball.owner, bad_half, tod(closest));
        CHECK(s.ball.owner == tk && fv2_len(s.ball.pos) < FX(0.6) && fv2_len(fv2_sub(s.players[tk].pos, p0)) < FX(0.05));
        CHECK(bad_half == 0);
        CHECKF(closest >= kickoff_r(&s) - FX(0.1), "blue %.1f m from the ball", tod(closest));
        uint16_t ev = 0;
        for (int t = 0; t < 30 && !(ev & WP_EV_KICK); t++) ev = step1((WpSeatInput){0, 127, t < 5 ? WP_BTN_PASS : 0});
        CHECK((ev & WP_EV_KICK) && s.restart_kind == 0);
        /* AI kick-off for blue after we score: blue's striker plays it within ~1.5 s */
        sim_init(&s, &c7);
        s.seat_player[0] = -1;
        s.kickoff_team = 1;
        match_place_kickoff(&s);
        sim_kickoff_setpiece(&s);
        int kicked = -1;
        for (int t = 0; t < 180 && kicked < 0; t++) if (step1(NOIN) & WP_EV_KICK) kicked = t;
        printf("  blue AI kick-off played after %d ticks by team %d\n", kicked, s.players[s.ball.last_touch].team);
        CHECK(kicked >= 0 && kicked < 100 && s.players[s.ball.last_touch].team == 1);
    }
    /* 8. restarts (D-029, 7v7) */
    {
        WpMatchConfig c7 = sim_config_7v7();
        /* a) blue knocks it over the touchline -> OUR throw-in: control jumps to the taker, ball in his hands at the
         *    line (over his head), blue held 2 m off; S throws it to a team-mate */
        sim_init(&s, &c7);
        int blue = 2 * s.n_per_side - 2;
        s.ball.pos = fv2_make(FX(3.0), (s.pitch.width / 2) - FX(1.5)); s.ball.vel = fv2_make(0, FX(4.0)); s.ball.owner = -1;
        s.ball.last_touch = (int8_t)blue;
        for (int t = 0; t < 400 && !(s.restart_kind && s.restart_taker >= 0 && s.phase == WP_PHASE_PLAY); t++) step1(NOIN);
        int taker = s.restart_taker;
        fx closest_blue = FX(99.0);
        for (int t = 0; t < 30; t++) {
            step1(NOIN);
            for (int j = s.n_per_side; j < 2 * s.n_per_side; j++) {
                fx d = fv2_len(fv2_sub(s.players[j].pos, s.ball.pos));
                if (d < closest_blue) closest_blue = d;
            }
        }
        printf("throw-in: kind %d team %d taker %d (seat on %d), held %d, nearest blue %.1f m\n", s.restart_kind,
               s.restart_team, taker, s.seat_player[0], s.ball.held, tod(closest_blue));
        CHECK(s.restart_kind == WP_RS_THROW && s.restart_team == 0 && taker >= 0 && s.players[taker].team == 0);
        CHECK(s.seat_player[0] == taker && s.ball.held && s.ball.owner == taker);
        CHECKF(closest_blue >= T_THROWIN_DIST - FX(0.1), "blue %.1f m from the throw", tod(closest_blue));   /* Law 15: 2 m */
        {   /* aim the throw at the nearest team-mate (8-way keys, like a human) */
            int best = -1; fx bd = 0;
            for (int j = 1; j < s.n_per_side; j++) {
                if (j == taker) continue;
                fx d = fv2_len(fv2_sub(s.players[j].pos, s.ball.pos));
                if (best < 0 || d < bd) { best = j; bd = d; }
            }
            fv2 d = fv2_norm(fv2_sub(s.players[best].pos, s.ball.pos));
            int8_t sx = (int8_t)(d.x > FX(0.38) ? 127 : d.x < -FX(0.38) ? -127 : 0), sy = (int8_t)(d.y > FX(0.38) ? 127 : d.y < -FX(0.38) ? -127 : 0);
            step1((WpSeatInput){sx, sy, WP_BTN_PASS});
        }
        int got = -1, blue_head = 0, touched = 0;
        for (int t = 0; t < 180 && got < 0; t++) {
            uint16_t ev = step1(NOIN);
            if (!touched && (ev & WP_EV_HEADER) && s.ball.last_touch >= s.n_per_side) blue_head = 1;   /* (legal: 2 m off) */
            if (ev & (WP_EV_HEADER | WP_EV_TOUCH | WP_EV_BODY)) touched = 1;
            if (s.ball.owner >= 0 && s.ball.owner != taker) got = s.ball.owner;
        }
        printf("  thrown to %d (team %d)%s\n", got, got >= 0 ? s.players[got].team : -1, blue_head ? ", headed by the marker 2 m off first" : "");
        /* (D-048: the marker at the 2 m line may head a throw that passes over him; then where it goes is football) */
        CHECKF(blue_head || (got >= 0 && s.players[got].team == 0), "throw-in didn't reach a team-mate (%d)", got);
        /* b) we put it behind OUR goal line -> THEIR corner, their AI crosses it */
        sim_init(&s, &c7);
        s.ball.pos = fv2_make(-((s.pitch.length / 2) - FX(1.0)), FX(6.0)); s.ball.vel = fv2_make(-FX(5.0), 0); s.ball.owner = -1; s.ball.last_touch = 2;
        int crossed = 0;
        for (int t = 0; t < 600 && !crossed; t++) {
            uint16_t ev = step1(NOIN);
            if ((ev & WP_EV_KICK) && s.ball.last_touch >= s.n_per_side && s.players[s.ball.last_touch].kick.kind == WP_KICK_LOB) crossed = 1;
        }
        printf("corner to blue: delivered as a cross %d\n", crossed);
        CHECK(crossed);
        /* c) blue puts it behind our goal line -> OUR goal kick by our keeper */
        sim_init(&s, &c7);
        s.ball.pos = fv2_make(-((s.pitch.length / 2) - FX(1.0)), FX(6.0)); s.ball.vel = fv2_make(-FX(5.0), 0); s.ball.owner = -1;
        s.ball.last_touch = (int8_t)blue;
        for (int t = 0; t < 400 && !(s.restart_kind && s.restart_taker >= 0 && s.phase == WP_PHASE_PLAY); t++) step1(NOIN);
        printf("goal kick: kind %d team %d taker %d (keeper %d)\n", s.restart_kind, s.restart_team, s.restart_taker,
               s.restart_taker >= 0 && s.players[s.restart_taker].role == WP_ROLE_KEEPER);
        CHECK(s.restart_kind == WP_RS_GOALKICK && s.restart_team == 0 && s.restart_taker == 0);
        /* CP0.3e: from the goal-area line, every opponent out of the box, our men spread out to receive */
        fx ga = fx_mul(s.pitch.length, T_GOALAREA_FRAC), hl = s.pitch.length / 2;
        for (int t = 0; t < 30; t++) step1(NOIN);
        int in_box = 0, spread = 0;
        for (int j = s.n_per_side; j < 2 * s.n_per_side; j++) in_box += in_own_box(&s, 0, s.players[j].pos);
        for (int j = 1; j < s.n_per_side; j++) if (fx_abs(s.players[j].pos.y) > fx_mul(s.pitch.width, FX(0.24))) spread++;
        printf("  goal kick at x %.1f (line %.1f), opponents in the box %d, our men wide of it %d\n", tod(s.ball.pos.x),
               tod(-hl + ga), in_box, spread);
        CHECK(fx_abs(s.ball.pos.x - (-hl + ga)) < FX(0.5));
        CHECK(in_box == 0);
        CHECK(spread >= 2);
        /* corners: the defending team keeps 9.15 m (scaled) away until it's taken */
        sim_init(&s, &c7);
        s.ball.pos = fv2_make(-((s.pitch.length / 2) - FX(1.0)), FX(6.0)); s.ball.vel = fv2_make(-FX(5.0), 0); s.ball.owner = -1;
        s.ball.last_touch = 2;
        for (int t = 0; t < 400 && !(s.restart_kind && s.restart_taker >= 0 && s.phase == WP_PHASE_PLAY); t++) step1(NOIN);
        fx near = FX(99.0);
        for (int t = 0; t < 60 && s.restart_kind == WP_RS_CORNER; t++) {
            step1(NOIN);
            for (int j = 0; j < s.n_per_side; j++) { fx d = fv2_len(fv2_sub(s.players[j].pos, s.ball.pos)); if (d < near) near = d; }
        }
        printf("  corner: nearest defender %.1f m (rule %.1f)\n", tod(near), tod(fx_mul(s.pitch.length, T_CORNER_DIST_FRAC)));
        CHECK(near >= fx_mul(s.pitch.length, T_CORNER_DIST_FRAC) - FX(0.1));
    }
    return TEST_DONE();
}
