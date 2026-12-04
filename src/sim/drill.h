/* drill.h - training drills (CP1.0, D-066): a drill is a deterministic scenario generator plus an outcome measure. One
 * rep = one short scene, built from a seed, played by the ordinary sim (every player is the AI; team 0 is your squad,
 * defending the -x goal), scored as it goes. Nothing here learns: src/train/ runs reps in pairs and moves tendencies.
 * Same seed + same config => same rep, bit for bit (the scene draws only from its own SimState.rng). */
#ifndef WP_DRILL_H
#define WP_DRILL_H
#include "sim/sim.h"

enum { WP_DRILL_KEEPER = 0, WP_DRILL_FINISHING, WP_DRILL_PRESSING, WP_DRILL_RONDO, WP_DRILL_N };
#define WP_DRILL_KNOBS 2

typedef struct {
    uint8_t  drill;                   /* WP_DRILL_* */
    uint8_t  knob[WP_DRILL_KNOBS];    /* the setup's owner-facing options (wp_drill_knob_*) */
    uint16_t trainees;                /* team-0 slots trained (bit k = slot k) */
} WpDrill;

/* scene kinds (what a rep was) */
enum { WP_DK_CROSS_SIX = 0, WP_DK_CROSS_SPOT, WP_DK_THROUGH, WP_DK_DRIBBLE, WP_DK_CHIP,
       WP_DK_CENTRAL, WP_DK_WIDE, WP_DK_PRESS, WP_DK_RONDO, WP_DK_N };
/* outcomes (one per rep; the results screen counts them) */
enum { WP_DO_NONE = 0,
       WP_DO_CONCEDED,                /* goal against */
       WP_DO_GK_CATCH,                /* our keeper caught / held it */
       WP_DO_GK_TOUCH,                /* ... punched / swept / smothered / saved it */
       WP_DO_THEIRS,                  /* they won it first, no goal */
       WP_DO_OURS,                    /* a defender of ours got there first */
       WP_DO_SCORED,                  /* we scored */
       WP_DO_SAVED,                   /* our shot, their keeper got it */
       WP_DO_MISSED,                  /* our shot (or pass) went out / nothing came of it */
       WP_DO_LOST,                    /* they took it off us */
       WP_DO_REGAIN_HIGH,             /* pressing: won it back in their half */
       WP_DO_REGAIN,                  /* ... in ours */
       WP_DO_BYPASSED,                /* ... they got into our third / shot */
       WP_DO_KEPT,                    /* rondo: still ours at the end */
       WP_DO_BROKE,                   /* ... we got into their third */
       WP_DO_N };

typedef struct {
    SimState s;
    WpDrill  d;
    uint8_t  kind, done, outcome;
    uint16_t t, t_max, settle;        /* ticks played (after the settle), the limit, settle ticks left */
    uint32_t park, freeze;            /* players held off the pitch / held still during the settle (bit = index) */
    fv2      at[WP_MAX_PLAYERS];      /* where they are held */
    int8_t   holder;                  /* settle: who stands on the ball (-1 none) */
    int8_t   trainee;                 /* finishing: the shooter */
    int8_t   last_owner;              /* possession tracking */
    uint8_t  shot, danger;            /* flags: a shot by the side that matters / they reached our third */
    int16_t  first;                   /* first player to touch it after the launch (-1 none yet) */
    uint16_t first_t;
    fv2      launch_pos, launch_vel;  /* the delivery after the settle */
    fv2      launch_meet;             /* ... where it is played to (the runner's meet) */
    fx       launch_vz, start_x, best_x;
    int8_t   launch_from, runner;
    fv2      runner_vel;
    int32_t  reward;                  /* tenths of a point */
} WpDrillRep;

/* build rep `index` of a session from `seed` on top of cfg (7v7; team 0 = the squad with this variant's tendencies) */
void drill_rep_begin(WpDrillRep *r, const WpDrill *d, const WpMatchConfig *cfg, uint64_t seed, int index);
/* play up to n ticks; 1 when the rep is over (r->reward, r->outcome final) */
int  drill_rep_step(WpDrillRep *r, int n);
/* the tendencies a drill setup trains (WP_TEND_*), returns how many */
int  drill_trained(const WpDrill *d, uint8_t out[WP_TEND_N]);
int  drill_probe(const WpDrill *d, int index);   /* the tendency rep `index` probes (one its scene can teach) */
void drill_default(WpDrill *d, int drill);       /* default knobs and trainees */

const char *wp_drill_name(int drill);
const char *wp_drill_knob_name(int drill, int knob);          /* "Crosses", ... ("" = unused) */
int         wp_drill_knob_count(int drill, int knob);         /* options */
const char *wp_drill_knob_option(int drill, int knob, int v);
const char *wp_drill_scene_noun(int drill);                    /* "delivery", "chance", ... */
const char *wp_drill_outcome_name(int outcome);
int         wp_drill_team_drill(int drill);                    /* 1: trains several players together by default */
#endif
