/* train_ui.h - the Training screens (CP1.0, D-069), reached from the title: choose a drill, its two setup options,
 * the player(s) and the intensity (reps); the session runs headless (src/train/) with a progress bar redrawn ~12 times a
 * second; then the results - each trained tendency before -> after with a plain line on why, and a before / after
 * check on fresh scenes - to save into your squad or throw away. "Your squad" lists the players' trained tendencies
 * (or the keeper's preset) with "reset to instinct" per group / per player. Like the title, idle screens redraw only
 * on input. */
#ifndef WP_TRAIN_UI_H
#define WP_TRAIN_UI_H
#include <stdbool.h>
#include <SDL3/SDL.h>
#include "game/squad.h"
#include "train/train.h"

typedef enum { WP_TU_SETUP, WP_TU_PLAYERS, WP_TU_RUNNING, WP_TU_RESULTS, WP_TU_SQUAD, WP_TU_PLAYER } WpTuScreen;
typedef enum { WP_TU_NONE, WP_TU_REDRAW, WP_TU_BACK } WpTuResult;

typedef struct {
    WpTuScreen screen;
    int        sel;
    int        drill;                  /* WP_DRILL_* being set up */
    WpDrill    setup[WP_DRILL_N];      /* each drill's knobs + trainees, remembered */
    int        reps_i[WP_DRILL_N];     /* index into the intensity list, per drill (team drills need more reps) */
    int        player;                 /* the player screen's slot */
    char       note[120];
    bool       no_save;                /* harness / capture: never write squad.cfg */
    uint32_t   session;                /* sessions run (each gets its own seed) */
    double     secs;                   /* the last session's wall time */
    uint8_t    result[WP_MAX_PER_SIDE][WP_TEND_N];
    WpSquad   *squad;
    WpTrain   *train;                  /* the session (a static object in train_ui.c) */
} WpTrainUi;

void       wp_trui_open(WpTrainUi *u, WpSquad *squad);   /* the setup screen; keeps choices across visits */
WpTuResult wp_trui_event(WpTrainUi *u, const SDL_Event *e);
bool       wp_trui_running(const WpTrainUi *u);
void       wp_trui_work(WpTrainUi *u, Uint64 budget_ns);   /* advance the session about this long */
void       wp_trui_draw(const WpTrainUi *u, SDL_Renderer *r, int w, int h);
void       wp_trui_start(WpTrainUi *u);                    /* (captures) start the session set up now */
#endif
