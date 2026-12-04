/* sim.h - the deterministic match simulation: public contract.
 *
 * Invariants (docs/ARCHITECTURE.md):
 *  - SimState is plain data: no pointers, no floats. Copying it = a full snapshot (save/rewind/resume).
 *  - sim_step(state, input) is a pure function of (state, input): same inputs -> same hash on every machine.
 *  - 60 ticks per second (WP_TICK_HZ). Rendering interpolates between ticks; it never writes to SimState.
 *  - Coordinates: origin = pitch centre; +x towards team 1's goal (team 0 attacks +x in the first half),
 *    +y across the pitch, z = height above grass. 1.0 = 1 metre.
 */
#ifndef WP_SIM_H
#define WP_SIM_H

#include <stdint.h>
#include "sim/fixed.h"
#include "sim/rng.h"

#define WP_TICK_HZ       60
#define WP_DT            (FX_ONE / WP_TICK_HZ)   /* one tick in seconds, Q16.16 */
#define WP_MAX_PER_SIDE  11
#define WP_MAX_PLAYERS   (2 * WP_MAX_PER_SIDE)
#define WP_MAX_SEATS     8                       /* human seats (pitch or touchline) */

/* ---- Input: one record per seat per tick (this is what replays / netcode transmit) ---- */
enum {
    WP_BTN_PASS   = 1 << 0,
    WP_BTN_SHOOT  = 1 << 1,
    WP_BTN_SPRINT = 1 << 2,
    WP_BTN_SWITCH = 1 << 3,
    WP_BTN_SHOUT  = 1 << 4,
    WP_BTN_CHIP   = 1 << 5,  /* chip: hold to charge, release (like shoot) */
    WP_BTN_LOB    = 1 << 6,  /* lofted pass to the best team-mate toward the stick */
};

typedef struct {
    int8_t   move_x, move_y;   /* -127..127 stick, already dead-zoned by the platform layer */
    uint16_t buttons;          /* WP_BTN_* currently held */
} WpSeatInput;

typedef struct {
    WpSeatInput seat[WP_MAX_SEATS];
} WpInput;

/* ---- World ---- */
typedef struct {
    fx length, width;            /* playing area, metres */
    fx goal_width, goal_height;
    fx goal_depth;
} WpPitch;

typedef struct {
    fv2 pos;  fx z;              /* z >= 0 */
    fv2 vel;  fx vz;
    fx  spin;                    /* sidespin, rad/s-ish; curls the ball (Q16.16) */
    int8_t owner;                /* player index dribbling it, or -1 */
    int8_t last_touch;           /* player index, or -1 */
    uint8_t held;                /* 1 = in the owner's (keeper's) hands: carried at chest height, can't be tackled */
    uint8_t no_hands;            /* back-pass rule: team+1 whose keeper may not handle it (a team-mate kicked/threw it), 0 */
    uint16_t held_ticks;         /* how long he has held it (release limit) */
} WpBall;

/* Player actions drive both gameplay timing and the avatar's animation pose (so replays animate exactly).
 * Headers (DECISIONS D-010): contextual — pressing pass/shoot while a reachable ball is in the air triggers
 * WP_ACT_JUMP_HEADER; ball contact is resolved in height bands (feet / body / head), never 2D distance alone. */
enum {
    WP_ACT_NONE = 0,
    WP_ACT_KICK,          /* shot / pass wind-up + follow-through */
    WP_ACT_JUMP_HEADER,   /* airborne, head contact window around the apex */
    WP_ACT_STAND_HEADER,  /* header without leaving the ground (ball at head height) */
    WP_ACT_TACKLE,        /* standing tackle / shoulder challenge (CP0.3) */
    WP_ACT_SLIDE,         /* sliding tackle (CP0.3+) */
    WP_ACT_KEEPER_DIVE,   /* CP0.3 */
    WP_ACT_KEEPER_JUMP,   /* CP0.7: a claim - jump (or stand) with the hands up to catch / punch a ball in the air */
    WP_ACT_KEEPER_SMOTHER, /* CP0.7: a forward dive at the feet onto a loose / heavily touched ball (1v1 rush) */
    WP_ACT_COUNT
};

/* Contact height bands (metres) for ball control; see D-010. */
#define WP_BAND_FEET_MAX  FX(0.55)
#define WP_BAND_BODY_MAX  FX(1.45)
#define WP_BAND_HEAD_MAX  FX(2.05)   /* standing head reach; jumping adds the player's z */
#define WP_JUMP_VZ        FX(3.4)    /* ~0.59 m jump apex */

/* A kick is a parametric move (DECISIONS D-012): what it does to the ball + when contact happens.
 * The avatar reads the same fields (foot, windup) so the visible strike lands on the contact tick. */
enum { WP_KICK_PASS = 0, WP_KICK_SHOT, WP_KICK_CHIP, WP_KICK_HEADER, WP_KICK_THROUGH, WP_KICK_LOB,
       WP_KICK_THROW,        /* keeper's throw / roll out from the hands (and throw-ins) */
       WP_KICK_PUNT,         /* keeper's kick from the hands, long and high */
       WP_KICK_ROLL };       /* keeper's underarm roll along the ground (short distribution, CP0.3e) */
typedef struct {
    fx       power;              /* horizontal ball speed at contact, m/s */
    fx       vz;                 /* vertical ball speed at contact, m/s */
    fx       spin;               /* sidespin (curl); + bends counter-clockwise */
    wp_angle dir;                /* direction of the strike */
    uint8_t  foot;               /* 0 = left, 1 = right */
    uint8_t  kind;               /* WP_KICK_* */
    uint8_t  windup;             /* ticks from action start to contact */
    uint8_t  done;               /* contact resolved (struck or missed) */
    uint8_t  to;                 /* pass receiver = player index + 1 (0 = untargeted, so zero-init is safe);
                                    a targeted pass is aimed and weighted at the contact tick */
} WpKick;

/* Aerial contact (D-047, contact.c): the body part follows the ball's height at the PLANNED contact tick. */
enum { WP_CB_GROUND = 0, WP_CB_LOW, WP_CB_MID, WP_CB_CHEST, WP_CB_HEAD, WP_CB_JUMP, WP_CB_NONE };   /* contact bands */
enum { WP_CK_NONE = 0, WP_CK_TRAP, WP_CK_INSTEP, WP_CK_THIGH, WP_CK_CHEST, WP_CK_HEADCTL, WP_CK_N };   /* contact kinds */
/* a player's last ball contact (WpPlayer.last_touch_kind; the control stances keep their WP_CK_* values) */
enum { WP_LT_NONE = 0, WP_LT_TRAP, WP_LT_INSTEP, WP_LT_THIGH, WP_LT_CHEST, WP_LT_HEADCTL, WP_LT_VOLLEY,
       WP_LT_HALFVOLLEY, WP_LT_LAYOFF, WP_LT_HEADER,
       WP_LT_CLAIM, WP_LT_PUNCH,   /* CP0.7: a keeper's catch in the air / punch ... */
       WP_LT_SMOTHER,              /* ... a smother at the feet */
       WP_LT_N };
typedef struct {
    uint8_t  kind;               /* WP_CK_* planned (NONE = no plan) */
    uint8_t  band;               /* WP_CB_* of the ball at the contact */
    uint8_t  flags;              /* WP_PLANF_* */
    uint8_t  pad_;
    uint16_t tick;               /* contact tick (low 16 bits of SimState.tick) */
    uint16_t since;              /* first tick he planned for this ball (setup time) */
    fv2      at;                 /* ball position at the contact (where his body goes) */
    fx       z;                  /* ball height there */
} WpPlan;
enum { WP_PLANF_COMMITTED = 1 };

typedef struct {
    fv2 pos, vel;
    fx  z, vz;                   /* feet height above grass (jumping), vertical speed */
    wp_angle facing;
    uint8_t action;              /* WP_ACT_* */
    uint16_t action_timer;       /* ticks since the action started */
    uint8_t team;                /* 0 or 1 */
    uint8_t role;                /* WP_ROLE_* */
    uint16_t kick_charge;        /* ticks the shoot/chip button has been held */
    uint8_t  charge_kind;        /* WP_KICK_PASS (tap/through) / SHOT / CHIP while its button is held, else 0xFF */
    uint8_t  immune;             /* ticks this player's body ignores the ball (just kicked it) */
    uint16_t touch_cooldown;     /* ticks before this player may touch the ball again */
    fx stamina;                  /* 0..1 */
    WpKick kick;                 /* current/last kick parameters */
    /* instinct AI decision state (brain.c): what he's doing and where; re-decided every T_AI_DECIDE ticks */
    uint8_t  ai_act;             /* AI_* */
    int8_t   ai_mate;            /* player the action is about (mark / pass target), -1 none */
    uint8_t  ai_wait;            /* ticks until the next decision */
    uint8_t  ai_hold;            /* ticks he has had the ball (AI carriers don't act on the first touch) */
    fv2      ai_goal;            /* where he is going */
    WpPlan   plan;               /* aerial contact plan (D-047) */
    uint8_t  settle_ticks;       /* after an aerial control touch: he keeps it while it drops (up to T_SETTLE_Z) */
    uint8_t  ai_intent;          /* AI aerial intent (D-051): WP_KICK_PASS / SHOT / LOB + 1 at the contact, 0 = control */
    uint8_t  ai_air;             /* AI aerial choice (aerial_ai.c AA_* + 1), 0 = none */
    uint8_t  last_touch_kind;    /* WP_LT_*: his last ball contact (poses, D-052) ... */
    uint16_t last_touch_tick;    /* ... and its tick (low 16 bits) */
    fv2      ai_aim;             /* where the AI's first-time contact sends it (a mate's spot / the goal), D-051 */
} WpPlayer;

enum { WP_ROLE_KEEPER = 0, WP_ROLE_OUTFIELD = 1 };

enum { WP_PHASE_KICKOFF = 0, WP_PHASE_PLAY = 1, WP_PHASE_GOAL = 2, WP_PHASE_OUT = 3, WP_PHASE_HALFTIME = 4,
       WP_PHASE_FULLTIME = 5,
       WP_PHASE_SETUP = 6 };   /* players walking into place for a restart (D-044) */

/* Per-tick event flags (cleared every tick). Presentation ORs them across the ticks of a frame to drive
 * sound/juice and to skip interpolation on teleports (WP_EV_RESET). */
enum {
    WP_EV_KICK   = 1 << 0,
    WP_EV_TOUCH  = 1 << 1,
    WP_EV_BOUNCE = 1 << 2,
    WP_EV_POST   = 1 << 3,
    WP_EV_NET    = 1 << 4,
    WP_EV_GOAL   = 1 << 5,
    WP_EV_OUT    = 1 << 6,
    WP_EV_RESET  = 1 << 7,   /* players/ball teleported: don't interpolate this tick */
    WP_EV_BODY   = 1 << 8,   /* ball hit a player's body */
    WP_EV_HEADER = 1 << 9,   /* head contact (also sets WP_EV_KICK) */
    WP_EV_TACKLE = 1 << 10,  /* a tackle won the ball off its owner */
    WP_EV_WHISTLE = 1 << 11, /* the referee ended a half (D-036) */
    WP_EV_FOUL   = 1 << 12,  /* a foul was given (D-040) */
    WP_EV_OFFSIDE = 1 << 13, /* offside was given (D-041) */
};

enum { WP_SIMF_STATIC_OTHERS = 1 << 0 };
enum { WP_RULE_FOULS = 1 << 0, WP_RULE_OFFSIDE = 1 << 1 };   /* WpMatchConfig.rules (D-040/D-041) */
enum { WP_AI_EASY = 0, WP_AI_NORMAL = 1, WP_AI_HARD = 2, WP_AI_LEVELS };
/* movement assist toward the ball (D-037), per seat; OFF = the pre-D-037 sim bit for bit */
enum { WP_ASSIST_OFF = 0, WP_ASSIST_LOW = 1, WP_ASSIST_NORMAL = 2, WP_ASSIST_HIGH = 3, WP_ASSIST_LEVELS };
/* active-player switching (D-050), per seat. LEGACY = the pre-D-050 rules bit for bit (D-017/D-029/D-037; tests and
 * the regression format); the game's menu offers MANUAL (only forced hand-overs + the button), EVENTS (default) and
 * ASSISTED (more eager). */
enum { WP_SWITCH_LEGACY = 0, WP_SWITCH_MANUAL = 1, WP_SWITCH_EVENTS = 2, WP_SWITCH_ASSISTED = 3, WP_SWITCH_MODES };
/* why the seat's player last changed (D-050): forced (PASS..KEEPER, RESTART), the button, or unprompted (EVENT/OVERRIDE) */
enum { WP_SW_NONE = 0, WP_SW_PASS, WP_SW_GAIN, WP_SW_DEFLECT, WP_SW_KEEPER, WP_SW_RESTART, WP_SW_MANUAL,
       WP_SW_MANUAL_DIR, WP_SW_EVENT, WP_SW_OVERRIDE };
enum { WP_RS_NONE = 0, WP_RS_THROW, WP_RS_CORNER, WP_RS_GOALKICK, WP_RS_KICKOFF, WP_RS_FREEKICK, WP_RS_PENALTY };

/* Team plan (D-030): computed once per tick for both teams before anyone decides - a shared observation that says
 * who goes for the ball, who covers, who marks whom, who stays back - so the brain stops swarming the ball. */
enum { WP_PR_ZONE = 0, WP_PR_WIN, WP_PR_COVER, WP_PR_MARK, WP_PR_REST, WP_PR_SUPPORT, WP_PR_RUN };
typedef struct {
    fv2      focus;                  /* smoothed ball position the shape follows */
    fx       poss_fade;              /* 0 = out-of-possession shape .. 1 = in-possession shape */
    uint16_t trans_ticks;            /* ticks since our possession state last changed */
    int8_t   last_poss;              /* 1 us, 0 them, -1 nobody yet */
    int8_t   winner, cover, near_sup, runner;   /* player indices or -1 */
    uint16_t sup_timer;              /* near-support / runner re-chosen when this runs out */
    uint8_t  role[WP_MAX_PER_SIDE];  /* WP_PR_* per formation slot */
    int8_t   mark[WP_MAX_PER_SIDE];  /* per slot: opponent index marked, -1 */
} WpTeamPlan;   /* players no seat controls stand still (statues / cones) */
/* how an assisted receiver plays a pass: step to the closest reachable point (standing/checking receivers, lofts),
 * run through a planned meet at just-in-time speed (runners; in-stride through balls keep >= 4.5 m/s) */
enum { WP_PLAN_CLOSEST = 0, WP_PLAN_RUN = 1, WP_PLAN_STRIDE = 2 };

/* Player stats (D-034), 1..99 with 50 = the old all-equal player. Kept in SimState (kick-off resets don't touch
 * them). WP_STATS_NEUTRAL: everyone 50 and every effect off - bit-identical to the pre-stats sim. */
enum { WP_STAT_PACE = 0, WP_STAT_CONTROL, WP_STAT_PASSING, WP_STAT_SHOOTING, WP_STAT_TACKLING, WP_STAT_STAMINA,
       WP_STAT_KEEPING, WP_STAT_N };
enum { WP_STATS_NEUTRAL = 0, WP_STATS_MIRRORED = 1, WP_STATS_OWN = 2 };   /* MIRRORED: team 1 = team 0 slot by slot */

/* Tendencies (CP0.7, D-059): HOW a player chooses, never what he can do (speed / reach / reactions stay in the stats).
 * Bytes 0..100 with 50 = Balanced, stored as int8 offsets from 50 (a zeroed table = everyone Balanced, unhashed).
 * The keeper's six (reports/Goalkeeper sweeping and claiming.md): resting depth, sweep willingness, sweep range, cross
 * claiming, punch bias (catch only when no opponent is close), rush (1v1 set depth / willingness). */
enum { WP_TEND_DEPTH = 0, WP_TEND_SWEEP, WP_TEND_RANGE, WP_TEND_CLAIM, WP_TEND_PUNCH, WP_TEND_RUSH,
       WP_TEND_GK_N,                         /* the keeper's six end here (presets cover only these) */
       /* CP1.0 (D-065): outfield tendencies, trained in drills. Each moves weights / thresholds in brain.c and
        * team_plan.c (style.c maps byte -> parameter); none touches pace, reach, power limits or reactions. */
       WP_TEND_SHOOT = WP_TEND_GK_N,         /* finishing: shoot vs pass (x the shot utility) */
       WP_TEND_PLACE,                        /* finishing: power (0: hard, central) .. placement (100: near the post, softer) */
       WP_TEND_PRESS_HEIGHT,                 /* pressing: < 50 a line he won't press beyond; > 50 a second man presses high */
       WP_TEND_PRESS_BITE,                   /* pressing: how tight he closes the carrier, tackles, counter-presses */
       WP_TEND_PASS_RISK,                    /* passing: safe lanes (0) .. forward / through balls (100) */
       WP_TEND_SUPPORT,                      /* support: comes short (0) .. offers wide, in space (100) */
       WP_TEND_N };
/* tendency groups (drills train one; "reset to instinct" per group) */
enum { WP_TG_KEEPER = 0, WP_TG_FINISHING, WP_TG_PRESSING, WP_TG_PASSING, WP_TG_N };
/* keeper style presets (WpMatchConfig.gk_style): Balanced = 0 so a zeroed config is Balanced */
enum { WP_GK_BALANCED = 0, WP_GK_LINE, WP_GK_SWEEPER, WP_GK_COMMANDER };
#define WP_GK_PRESET_N 4

typedef struct {
    uint32_t tick;
    WpRng    rng;
    WpPitch  pitch;
    WpBall   ball;
    uint8_t  n_per_side;
    uint8_t  phase;
    uint16_t phase_timer;            /* ticks remaining in the current phase (e.g. goal celebration) */
    uint8_t  score[2];
    uint8_t  kickoff_team;           /* team taking the next kickoff */
    uint8_t  flags;                  /* WP_SIMF_* (drills / isolation tests) */
    uint8_t  ai_level[2];            /* per team: WP_AI_EASY / NORMAL / HARD (reaction + decision speed) */
    uint8_t  restart_kind;           /* WP_RS_*: set piece being taken (0 = none) */
    uint8_t  restart_team;
    int8_t   restart_taker;
    uint16_t restart_ticks;
    fv2      restart_spot;
    uint8_t  restart_indirect;       /* the free kick can't score directly (offside, D-041) */
    uint8_t  indirect_live;          /* an indirect free kick has been played and nobody else has touched it yet */
    uint16_t offside_mask;           /* players (bit = index) flagged offside at their team's last kick (D-041) */
    uint8_t  offside_team;
    uint8_t  rules;                  /* WP_RULE_*: fouls and offside on (the game) or off (bare test pitch) */
    int8_t   offside_from;           /* who played it (his own later touches start a new phase) */
    fx       offside_x;              /* where the offside line was (world x) when that pass was played - for the HUD */
    uint8_t  adv_ticks;              /* advantage being played after a foul (D-040): ticks left */
    uint8_t  adv_team;               /* ... for this team ... */
    fv2      adv_spot;               /* ... the foul was here */
    WpTeamPlan plan[2];
    uint16_t events;                 /* WP_EV_* raised during the last sim_step */
    int8_t   seat_player[WP_MAX_SEATS]; /* player index each seat controls, -1 = none */
    uint16_t prev_buttons[WP_MAX_SEATS];/* for edge detection inside the sim */
    uint8_t  switch_cool[WP_MAX_SEATS]; /* ticks before this seat may auto-switch again */
    int8_t   pass_target;            /* receiver of the pass in flight (-1 none): no auto-switch meanwhile */
    int8_t   pass_from;              /* who struck it */
    uint16_t pass_ticks;             /* age of the pass in flight */
    int8_t   pass_stick[2];          /* receiver's stick at the hand-off; -128 = player has taken over */
    fv2      pass_meet;              /* planned meeting point (receiver's feet) for a pass to a runner (D-020) */
    uint16_t pass_meet_tick;         /* ... and when */
    uint8_t  pass_plan;              /* WP_PLAN_*: how the assisted receiver plays it */
    uint8_t  recv_away;              /* ticks the receiver's stick has pointed away from the meet (takeover rule) */
    uint8_t  recv_gone;              /* ticks with no reachable meeting point (ball has gone) */
    uint8_t  corner_ball;            /* D-058: the corner taker + 1 while his corner is in flight untouched (0 = none) */
    uint8_t  ck_hist[2];             /* D-064: per team, its last two AI corner deliveries (corner_ai.c CKD_* + 1; low
                                        nibble = the last, 0 = none) */
    fv2      recv_goal;              /* where the assisted receiver is steering this tick */
    fx       recv_speed;             /* ... and how fast (m/s) */
    /* intent buffer per seat (D-048): PASS / SHOOT / LOB pressed while the ball is still coming */
    uint8_t  intent[WP_MAX_SEATS];       /* WP_KICK_PASS / SHOT / LOB, 0xFF = none */
    uint8_t  intent_held[WP_MAX_SEATS];  /* the button is still down (the gauge still grows) */
    uint16_t intent_gauge[WP_MAX_SEATS]; /* ticks it was held (the kick_charge at release / now) */
    uint16_t intent_age[WP_MAX_SEATS];   /* ticks since the release */
    uint16_t intent_eta[WP_MAX_SEATS];   /* predicted contact tick at the press (0xFFFF = unknown) */
    wp_angle intent_dir[WP_MAX_SEATS];   /* the aim at the press (used when the stick is let go by the contact) */
    int8_t   latch_stick[WP_MAX_SEATS][2]; /* stick held at an auto-switch: treated as neutral until it changes */
    uint8_t  latch_ticks[WP_MAX_SEATS];
    /* pass receiver preview (D-021): the sim owns the pick, the HUD only draws it, so the ring always matches */
    int8_t   pick_recv[WP_MAX_SEATS];    /* who a pass would go to right now (-1 = nobody: a ball into space) */
    uint8_t  pick_danger[WP_MAX_SEATS];  /* 0..255: an opponent near that passing lane (ring tint) */
    wp_angle pick_dir[WP_MAX_SEATS];     /* the effective pass direction (stick, latched diagonal, memory, facing) */
    int8_t   pick_stick[WP_MAX_SEATS][2];/* last non-zero stick ... */
    uint8_t  pick_stick_age[WP_MAX_SEATS];/* ... and ticks since (255 = none) */
    int8_t   pick_diag[WP_MAX_SEATS][2]; /* last keyboard diagonal ... */
    uint8_t  pick_diag_age[WP_MAX_SEATS];
    /* match clock (D-036): half_ticks = 0 means an endless match (tests, drills) */
    uint32_t half_ticks;             /* regulation length of a half in ticks (the clock shows 45:00 then) */
    uint32_t clock;                  /* ticks played in this half (runs through goals and restarts) */
    uint16_t stoppage;               /* added ticks announced for this half (0 until regulation ends) */
    uint16_t stop_acc;               /* stoppage collected so far this half (goals, set pieces) */
    uint8_t  half;                   /* 0 = first, 1 = second: team 0 attacks +x in the first half */
    uint8_t  first_kickoff;          /* who kicked off the first half (the other team starts the second) */
    uint8_t  stats_mode;             /* WP_STATS_* */
    uint8_t  assist_level[WP_MAX_SEATS]; /* WP_ASSIST_* per seat (D-037) */
    /* active-player switching (D-050; hashed only when a seat isn't LEGACY). switch_cool is the dwell. */
    uint8_t  switch_mode[WP_MAX_SEATS];  /* WP_SWITCH_* */
    uint8_t  sw_reason[WP_MAX_SEATS];    /* WP_SW_* of the last change */
    int8_t   sw_next[WP_MAX_SEATS];      /* the oracle: best team-mate by intercept ETA (hysteresis), -1 */
    int8_t   sw_next_old[WP_MAX_SEATS];  /* ... the one before it changed */
    uint8_t  sw_next_age[WP_MAX_SEATS];  /* ticks since sw_next changed (255 = long ago) */
    int8_t   sw_q[WP_MAX_SEATS];         /* who a SWITCH press goes to right now (the indicator), -1 */
    uint8_t  sw_hot[WP_MAX_SEATS];       /* an automatic switch to sw_next is close: the indicator turns solid */
    int8_t   sw_prev[WP_MAX_SEATS];      /* the man the last switch left ... */
    uint8_t  sw_back[WP_MAX_SEATS];      /* ... can't be switched back to (nor be the AI ball-winner) for this long */
    uint8_t  sw_event[WP_MAX_SEATS];     /* event window: the ball just went loose */
    uint8_t  sw_cycle[WP_MAX_SEATS];     /* ticks since the last manual switch (255 = long ago): repeated presses cycle */
    uint8_t  sw_blend[WP_MAX_SEATS];     /* post-switch movement blend ticks left */
    uint16_t sw_visited[WP_MAX_SEATS];   /* men (bit = team slot) this press cycle has visited */
    int8_t   sw_last_owner;              /* ball owner at the end of the last seats update (events) */
    uint8_t  stats[WP_MAX_PLAYERS][WP_STAT_N];
    int8_t   tend[WP_MAX_PLAYERS][WP_TEND_N];   /* tendencies as offsets from 50 (CP0.7); hashed only when non-zero */
    WpPlayer players[WP_MAX_PLAYERS];
} SimState;

typedef struct {
    uint64_t seed;
    uint8_t  n_per_side;             /* 1..WP_MAX_PER_SIDE */
    WpPitch  pitch;
    uint8_t  ai_level[2];             /* per team; sim_default_config(): both NORMAL */
    uint8_t  stats_mode;              /* WP_STATS_*; generated from the seed (sim_default_config(): NEUTRAL) */
    uint32_t half_ticks;              /* 0 = endless (tests); the game: 2 halves of 5 min = 90' at 9x (D-036) */
    uint8_t  assist_level;            /* WP_ASSIST_* for every seat (D-037) */
    uint8_t  rules;                   /* WP_RULE_* (game formats: fouls + offside; sim_default_config: none) */
    uint8_t  switch_mode;             /* WP_SWITCH_* for every seat (D-050; game formats EVENTS, default LEGACY) */
    uint8_t  gk_style[2];             /* WP_GK_* preset per team's keeper (CP0.7; 0 = Balanced). WP_STATS_MIRRORED
                                         copies team 0's tendencies to team 1 (fairness runs), like its stats */
    /* a saved squad per team (CP1.0, D-068): applied after generation, the MIRRORED copy and the keeper presets, so it
     * wins over all three; squad_on[t] = 0 leaves team t as generated. Bytes 0..100 (50 = instinct). */
    uint8_t  squad_on[2];
    uint8_t  squad_stats_on[2];       /* ... also replace the generated stats (the squad's own, 1..99) */
    uint8_t  squad_stats[2][WP_MAX_PER_SIDE][WP_STAT_N];
    uint8_t  squad_tend[2][WP_MAX_PER_SIDE][WP_TEND_N];
} WpMatchConfig;

WpMatchConfig sim_default_config(void);   /* 5-a-side, 40 x 25 m (the regression-test format) */
WpMatchConfig sim_config_7v7(void);       /* 7-a-side, 80 x 52 m, 6 m goals (the game's default) */
WpMatchConfig sim_config_5v5(void);       /* the game's 5-a-side, 60 x 39 m, 5 m goals */
/* Start a jump for player i (no-op if already airborne). Gameplay triggers come in CP0.2. */
void     sim_player_jump(SimState *s, int i, uint8_t action);
/* Start a kick action with explicit parameters (used by AI later, tests and --demo). No-op if busy. */
void     sim_player_kick(SimState *s, int i, const WpKick *k);
void     sim_init(SimState *s, const WpMatchConfig *cfg);
void     sim_kickoff_setpiece(SimState *s);   /* opening kick-off as a set piece (D-032; goals do it themselves) */
void     sim_step(SimState *s, const WpInput *in);
uint64_t sim_hash(const SimState *s);
/* the broadcast clock (D-036): mm:ss of the match (0..90'), seconds into stoppage time, minutes added (0 = not yet) */
/* tendencies (style.c, CP0.7): player i's byte (0..100, 50 = Balanced); which preset his keeper bytes match (-1 none) */
int      sim_tend(const SimState *s, int i, int which);
int      sim_gk_preset_of(const SimState *s, int i);
int      sim_gk_preset_match(const uint8_t bytes[WP_TEND_GK_N]);   /* which preset these keeper bytes are (-1 none) */
void     sim_gk_preset_bytes(int preset, uint8_t out[WP_TEND_GK_N]);
void     sim_set_tend(SimState *s, int i, int which, int byte);   /* setup only (drills, tests): clamped 0..100 */
int      sim_tend_group(int which);                                /* WP_TG_* */
const char *sim_tend_name(int which);                              /* "Claiming", "Press height", ... */
void     sim_clock_display(const SimState *s, int *minutes, int *seconds, int *added_min, int *extra);   /* field-wise FNV-1a; independent of struct padding */

#endif
