/* main.c - platform loop: window, input -> WpInput, fixed 60 Hz sim step, interpolated render.
 * The loop never spins: vsync blocks (interval chosen so we present ~60 fps even on 120/144 Hz screens),
 * and if vsync is unavailable we sleep to the frame cap.
 *
 * Flags (for humans and for agents doing visual checks):
 *   --demo                 8 scripted players run/kick/jump (avatar motion check; test harness only)
 *   --gallery              pose sheet of the avatar at close-up and match scale
 *   --style N              avatar preset (0 Modern, 1 Arcade, 2 Retro pixel); P cycles in game
 *   --zoom N               camera zoom preset (0 wide, 1 medium, 2 close); Z cycles in game
 *   --autoplay             seat 0 is scripted: chase ball, dribble at goal, charged shot (visual checks)
 *   --autoplay-chip / --autoplay-dribble   variants: chip instead of shot / sprint zigzag dribble (no shot)
 *   --check-kick-pose      numeric check: kicking instep at the ball on the contact tick, and every aerial
 *                          stance's limb at the ball on its contact tick (D-052) (no window)
 *   --check-keymap         keymap defaults / save-load round trip / rebind swap (no window)
 *   --check-gamepad        pure pad -> WpSeatInput mapping checks (no window, no pad needed)
 *   --check-replay         instant replay reproduces the live sim hash tick for tick (no window)
 *   --check-audio          every synthesised sound + the mixer (worst case, pan, mute) (no window, no device)
 *   --check-settings       settings.cfg defaults / round trip / old files / menu rows (no window)
 *   --check-squad          squad.cfg round trip / odd files / 5v5 mapping / reset to instinct (no window)
 *   --check-sfx            a 7v7 AI match (rules, 3-min halves) -> the sounds sfx.c asks for vs the events (no device)
 *   --audio                harness modes are silent by default; this opens the audio device anyway
 *   --battery              30 fps cap for this run; --perf-seconds N: quit after N s, print CPU% (docs/PERF.md)
 *   --title                with --screenshot: capture the title screen (WP_TITLE_SETUP=1: the quick-match setup)
 *   --keys "Return Down"   queue these key presses at launch (drives the card / title / menus in checks)
 * A normal launch shows the dedication card, then the title screen; every flag above skips the title (--5v5 starts
 * a 5-a-side match straight away).
 *   --replay-shot          with --screenshot: start an instant replay halfway to the captured frame
 *   --screenshot F.bmp     save frame number --frames N (default 60) to F.bmp and exit
 */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sim/sim.h"
#include "sim/tuning.h"
#include "game/render.h"
#include "game/dedication.h"
#include "game/hud.h"
#include "game/keymap.h"
#include "game/menu.h"
#include "game/gamepad.h"
#include "game/replay.h"
#include "game/pose_check.h"
#include "game/settings.h"
#include "game/audio.h"
#include "game/sfx.h"
#include "game/kits.h"
#include "game/pacer.h"
#include "game/title.h"
#include "game/squad.h"
#include "game/train_ui.h"

static const float ZOOM_VIEW_M[3] = {50.0f, 36.0f, 27.0f};   /* metres visible across the screen (40 m pitch) */
/* bigger pitches show a bit more (7v7 55 m: x1.19) so the wide view still reads the game */
static float zoom_view(int zoom, const SimState *s) {
    return ZOOM_VIEW_M[zoom] * (0.5f + 0.5f * ((float)s->pitch.length / 65536.0f) / 40.0f);
}
static const char *ZOOM_NAME[3] = {"wide", "medium", "close"};

typedef struct {
    SDL_Window   *win;
    SDL_Renderer *ren;
    SDL_Texture  *lowres;          /* retro pixel render target */
    int           lowres_w, lowres_h;
    SimState      prev, cur;
    WpCamera      cam;
    WpRenderCtx   rctx;
    int           zoom;
    bool          show_debug, demo;
    double        sim_ms_avg;
    WpKeymap      km;              /* rebindable controls (Esc -> Controls) */
    WpMenu        menu;            /* pause menu; the sim is paused while it's open */
    WpGamepad     pad;             /* first connected gamepad: seat 0 alongside the keyboard (CP0.4) */
    WpReplayLog   rlog;            /* inputs + snapshots of the last ~12 s (instant replay) */
    WpReplay      rp;              /* the replay's own sim copy; the live g.cur is paused, never touched */
    bool          replay_ok;       /* not in harnesses that write the sim outside sim_step */
    WpSettings    set;             /* settings.cfg (menus edit it in place) */
    WpAudio       audio;           /* the device + mixer (no-op without a device, D-055) */
    WpSfx         sfx;             /* sim events -> sounds */
    WpPacer       pacer;           /* frame cap: 60, or 30 in battery mode (D-056) */
    bool          force_battery;   /* --battery */
    bool          vsync;
    WpTitle       title;           /* title screen + quick-match setup (CP0.6) */
    bool          in_title;
    WpSquad       squad;           /* your squad (squad.cfg, CP1.0): trained tendencies + stats */
    WpTrainUi     trui;            /* the Training screens */
    bool          in_training;
    bool          force_five;      /* --5v5 */
    bool          harness;
    WpMatchConfig cfg;             /* the match being played (Restart replays it with the menu's new levels) */
} Game;

static const char *team_name(const Game *g, int t) { return wp_kit(g->set.kit[t & 1])->name; }

/* a real match from the settings: format, half length, opposition level, assist, switching (harnesses build theirs) */
static WpMatchConfig match_config(const Game *g) {
    WpMatchConfig cfg = (g->force_five || g->set.format == WP_FORMAT_5V5) ? sim_config_5v5() : sim_config_7v7();
    cfg.half_ticks = (uint32_t)g->set.half_min * 60u * WP_TICK_HZ;   /* the clock still shows 45' a half */
    cfg.ai_level[1] = (uint8_t)g->set.difficulty;                    /* the opposition; our team-mates stay NORMAL */
    cfg.assist_level = (uint8_t)g->set.assist;                       /* D-037 */
    cfg.switch_mode = (uint8_t)g->set.switching;                     /* D-050 */
    cfg.gk_style[0] = (uint8_t)g->set.gk_style[0];                   /* keeper styles (CP0.7, D-059) */
    cfg.gk_style[1] = (uint8_t)g->set.gk_style[1];
    if (g->set.squad_saved) {                                        /* your trained squad (CP1.0, D-068) ... */
        wp_squad_apply(&g->squad, &cfg, 0);
        if (!wp_squad_keeper_set(&g->squad)) {                       /* ... an untouched keeper plays the row's style */
            uint8_t b[WP_TEND_GK_N];
            sim_gk_preset_bytes(g->set.gk_style[0], b);
            memcpy(cfg.squad_tend[0][0], b, WP_TEND_GK_N);
        }
    }
    return cfg;
}

/* start a real match (title "Kick off!", menu "Restart match") */
static void new_match(Game *g) {
    g->cfg = match_config(g);
    sim_init(&g->cur, &g->cfg);
    sim_kickoff_setpiece(&g->cur);                                   /* a real kick-off (D-032) */
    g->prev = g->cur;
    wp_replay_reset(&g->rlog);
    wp_replay_stop(&g->rp);
    wp_render_set_kits(&g->rctx, g->set.kit[0], g->set.kit[1]);
    wp_render_reset_anim(&g->rctx);
    wp_sfx_reset(&g->sfx);
}

/* a pad button in a menu -> the key the menu understands (false: ignore the event) */
static bool pad_as_key(Game *g, SDL_Event *e, bool waiting) {
    if (!wp_gamepad_is_active_button(&g->pad, e)) return true;
    SDL_Scancode msc = wp_pad_menu_key(e->gbutton.button, waiting);
    if (msc == SDL_SCANCODE_UNKNOWN) return false;
    SDL_Event ke;
    SDL_zero(ke);
    ke.type = SDL_EVENT_KEY_DOWN;
    ke.key.scancode = msc;
    *e = ke;
    return true;
}

/* the sounds follow the camera: pan by the ball's x against the view's centre and half width */
static void sfx_tick(Game *g, const SimState *prev, const SimState *cur, bool replay) {
    wp_sfx_tick(&g->sfx, &g->audio, prev, cur, replay, g->cam.cx, 0.5f * zoom_view(g->zoom, cur));
}

static void replay_begin(Game *g) {
    if (g->replay_ok && wp_replay_start(&g->rp, &g->rlog)) wp_render_reset_anim(&g->rctx);
}
static void replay_end(Game *g) {
    wp_replay_stop(&g->rp);
    wp_render_reset_anim(&g->rctx);   /* back to live: don't animate across the jump */
}

/* --check-keymap: defaults, text round trip, swap-on-rebind (no window) */
static int check_keymap(void) {
    WpKeymap a, b;
    wp_keymap_defaults(&a);
    int bad = 0;
    bad += a.key[WP_KEY_UP] != SDL_SCANCODE_UP || a.key[WP_KEY_SPRINT] != SDL_SCANCODE_E ||
           a.key[WP_KEY_PASS] != SDL_SCANCODE_S || a.key[WP_KEY_SHOOT] != SDL_SCANCODE_D ||
           a.key[WP_KEY_LOB] != SDL_SCANCODE_A || a.key[WP_KEY_ZOOM] != SDL_SCANCODE_C;
    for (int i = 0; i < WP_KEY_COUNT; i++)
        for (int j = i + 1; j < WP_KEY_COUNT; j++) bad += a.key[i] == a.key[j];     /* no shared keys */
    wp_keymap_bind(&a, WP_KEY_PASS, SDL_SCANCODE_D);                                /* swap with shoot */
    bad += a.key[WP_KEY_PASS] != SDL_SCANCODE_D || a.key[WP_KEY_SHOOT] != SDL_SCANCODE_S;
    char buf[2048];
    wp_keymap_to_text(&a, buf, (int)sizeof buf);
    wp_keymap_defaults(&b);
    wp_keymap_from_text(&b, buf);
    for (int i = 0; i < WP_KEY_COUNT; i++) bad += a.key[i] != b.key[i];
    wp_keymap_from_text(&b, "garbage\nshoot = NotAKey\n# comment\nlook=Return\n");
    bad += b.key[WP_KEY_LOOK] != SDL_SCANCODE_RETURN || b.key[WP_KEY_SHOOT] != a.key[WP_KEY_SHOOT];
    /* CP0.4: replay (R) is new. An old controls.cfg without it still loads, and one that put another action on R
     * moves replay to that action's old key (never two actions on one key) */
    bad += a.key[WP_KEY_REPLAY] != SDL_SCANCODE_R;
    wp_keymap_defaults(&b);
    wp_keymap_from_text(&b, "# old file\nup = Up\ndown = Down\nleft = Left\nright = Right\nsprint = E\npass = S\n"
                            "shoot = D\nlob = A\nchip = W\nswitch = Q\nzoom = C\nlook = R\n");
    bad += b.key[WP_KEY_LOOK] != SDL_SCANCODE_R || b.key[WP_KEY_REPLAY] != SDL_SCANCODE_P;
    for (int i = 0; i < WP_KEY_COUNT; i++)
        for (int j = i + 1; j < WP_KEY_COUNT; j++) bad += b.key[i] == b.key[j];
    printf("keymap check: %s\n", bad ? "FAIL" : "ok");
    return bad ? 1 : 0;
}

/* ---- demo harness: scripted runners so avatar motion can be judged without AI. Writes action/jump
 * directly into the sim — acceptable ONLY because this is a test harness, not gameplay. ---- */
static void demo_setup(SimState *s) {
    int k = 0;
    for (int i = 0; i < 2 * s->n_per_side && k < WP_MAX_SEATS; i++)
        if (s->players[i].role != WP_ROLE_KEEPER) s->seat_player[k++] = (int8_t)i;
}

static void demo_input(SimState *s, WpInput *in) {
    uint32_t t = s->tick;
    for (int k = 0; k < WP_MAX_SEATS; k++) {
        int i = s->seat_player[k];
        if (i < 0) continue;
        WpPlayer *p = &s->players[i];
        float x = (float)p->pos.x / 65536.0f, y = (float)p->pos.y / 65536.0f;
        float ang = (float)t * 0.004f * (1.0f + (float)k * 0.31f) + (float)k * 1.7f;
        float dx = cosf(ang), dy = sinf(ang);
        dx -= x * 0.06f; dy -= y * 0.09f;                    /* stay on the pitch */
        float len = sqrtf(dx * dx + dy * dy);
        int phase = (int)((t / 120 + (uint32_t)k) % 4);       /* walk / jog / sprint / stand */
        float mag = phase == 3 ? 0.0f : (phase == 0 ? 0.35f : 1.0f);
        in->seat[k].move_x = (int8_t)(dx / len * 127.0f * mag);
        in->seat[k].move_y = (int8_t)(dy / len * 127.0f * mag);
        in->seat[k].buttons = phase == 2 ? WP_BTN_SPRINT : 0;
        if ((t + (uint32_t)k * 37) % 200 == 0) sim_player_jump(s, i, WP_ACT_JUMP_HEADER);
        if ((t + (uint32_t)k * 53) % 170 == 0 && p->z == 0) {
            WpKick kk = {FX(20.0), FX(2.0), 0, p->facing, (uint8_t)(k & 1), WP_KICK_SHOT, 6, 0, 0};
            sim_player_kick(s, i, &kk);
        }
    }
}

/* ---- autoplay harness (visual checks): seat 0 chases the ball, dribbles at the goal, charges and shoots ---- */
static bool autoplay_chip = false, autoplay_dribble = false;
static float autoplay_header = 0;   /* --autoplay-header H: a cross arriving at height H, K pressed (harness) */

/* Harness only (writes the sim directly, like --demo): striker near goal, ball crossed in from the right. */
static void header_cross_setup(SimState *s, float h) {
    int me = s->seat_player[0];
    WpPlayer *p = &s->players[me];
    p->pos = fv2_make(FX(14.0), FX(1.0)); p->vel = fv2_make(0, 0); p->facing = 0;
    WpBall *b = &s->ball;
    fx T = FX(0.7), z0 = FX(1.0);
    b->pos = fv2_make(FX(14.0), FX(11.0)); b->z = z0; b->owner = -1; b->spin = 0;
    b->vel = fv2_scale(fv2_sub(p->pos, b->pos), fx_div(FX_ONE, T));
    b->vz = fx_div((fx)(h * 65536.0f) - z0, T) + fx_mul(T_GRAVITY, T) / 2;
}
static void autoplay_input(const SimState *s, WpInput *in) {
    static int charging = 0;
    int me = s->seat_player[0];
    if (me < 0) return;
    const WpPlayer *p = &s->players[me];
    float px = (float)p->pos.x / 65536.0f, py = (float)p->pos.y / 65536.0f;
    float bx = (float)s->ball.pos.x / 65536.0f, by = (float)s->ball.pos.y / 65536.0f;
    float tx = bx, ty = by;
    if (s->ball.owner == me) { tx = 22.0f; ty = 1.6f; }   /* far side of the goal, past the keeper */
    if (autoplay_dribble && s->ball.owner == me) {        /* sprint zigzag: 90-degree cuts every 0.75 s */
        int leg = (int)(s->tick / 45) % 4;
        float dirs[4][2] = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}};
        in->seat[0].move_x = (int8_t)(dirs[leg][0] * 127); in->seat[0].move_y = (int8_t)(dirs[leg][1] * 127);
        in->seat[0].buttons = WP_BTN_SPRINT;
        return;
    }
    float dx = tx - px, dy = ty - py, l = sqrtf(dx * dx + dy * dy) + 1e-4f;
    in->seat[0].move_x = (int8_t)(dx / l * 127.0f);
    in->seat[0].move_y = (int8_t)(dy / l * 127.0f);
    in->seat[0].buttons = 0;
    if (s->ball.owner == me && px > 7.0f && charging < 22) { charging++; in->seat[0].buttons = autoplay_chip ? WP_BTN_CHIP : WP_BTN_SHOOT; }
    else charging = s->ball.owner == me ? charging : 0;
    if (s->phase != WP_PHASE_PLAY) charging = 0;
}

/* ---- gallery: fixed poses drawn directly through the avatar API ---- */
static void draw_gallery(Game *g, int w, int h) {
    typedef struct { const char *label; float facing, speed, phase, z; uint8_t action; float at; bool keeper;
                     uint8_t stance; float tf, tl, tz; } GP;   /* stance target: forward, left, up (D-052) */
    const float PI = 3.14159265f;
    GP poses[] = {
        {"idle front", -PI / 2, 0, 0, 0, 0, 0, false, 0, 0, 0, 0}, {"idle 3/4", -PI / 4, 0, 0, 0, 0, 0, false, 0, 0, 0, 0},
        {"idle side", 0, 0, 0, 0, 0, 0, false, 0, 0, 0, 0},         {"idle back", PI / 2, 0, 0, 0, 0, 0, false, 0, 0, 0, 0},
        {"run 0", -PI / 5, 7, 0, 0, 0, 0, false, 0, 0, 0, 0},       {"run 1/4", -PI / 5, 7, PI / 2, 0, 0, 0, false, 0, 0, 0, 0},
        {"run 1/2", -PI / 5, 7, PI, 0, 0, 0, false, 0, 0, 0, 0},    {"run 3/4", -PI / 5, 7, 1.5f * PI, 0, 0, 0, false, 0, 0, 0, 0},
        {"kick back", -PI / 6, 0, 0, 0, WP_ACT_KICK, 0.04f, false, 0, 0, 0, 0},
        {"kick contact", -PI / 6, 0, 0, 0, WP_ACT_KICK, 0.10f, false, 0, 0, 0, 0},
        {"header rise", -PI / 3, 0, 0, 0.35f, WP_ACT_JUMP_HEADER, 0.18f, false, 0, 0, 0, 0},
        {"header nod", -PI / 3, 0, 0, 0.58f, WP_ACT_JUMP_HEADER, 0.34f, false, 0, 0, 0, 0},
        {"keeper", -PI / 2, 0, 0, 0, 0, 0, true, 0, 0, 0, 0},       {"run side", 0, 5, PI / 3, 0, 0, 0, false, 0, 0, 0, 0},
        {"keeper dive", -PI / 2, 0, 0, 0.2f, WP_ACT_KEEPER_DIVE, 0.30f, true, 0, 0, 0, 0},
        {"keeper claim", -PI / 2, 0, 0, 0.45f, WP_ACT_KEEPER_JUMP, 0.30f, true, 0, 0, 0, 0},       /* CP0.7 */
        {"keeper smother", -PI / 6, 0, 0, 0, WP_ACT_KEEPER_SMOTHER, 0.30f, true, 0, 0, 0, 0},
        {"tackle", -PI / 6, 0, 0, 0, WP_ACT_TACKLE, 0.15f, false, 0, 0, 0, 0},
        {"chest", -PI / 3, 0, 0, 0, 0, 0, false, WP_LT_CHEST, 0.30f, 0.0f, 1.30f},
        {"thigh", -PI / 3, 0, 0, 0, 0, 0, false, WP_LT_THIGH, 0.35f, -0.10f, 0.95f},
        {"instep", -PI / 3, 0, 0, 0, 0, 0, false, WP_LT_INSTEP, 0.55f, -0.15f, 0.40f},
        {"volley", -PI / 6, 0, 0, 0, 0, 0, false, WP_LT_VOLLEY, 0.45f, -0.45f, 0.75f},
        {"head ctl", -PI / 3, 0, 0, 0, 0, 0, false, WP_LT_HEADCTL, 0.30f, 0.0f, 1.95f},
        {"header pass", -PI / 3, 0, 0, 0, WP_ACT_STAND_HEADER, 0.30f, false, WP_LT_HEADER, 0.20f, 0.25f, 1.80f},
    };
    int np = (int)(sizeof poses / sizeof poses[0]);
    const WpAvatarStyle *st = &wp_avatar_styles[g->rctx.style];
    SDL_SetRenderDrawColor(g->ren, 64, 140, 70, 255);
    SDL_RenderClear(g->ren);
    int cols = (np + 1) / 2, cw = w / cols;
    float view = ZOOM_VIEW_M[g->zoom];
    for (int pass = 0; pass < 3; pass++) {           /* rows 0,1: close-up; row 2: match scale */
        for (int i = 0; i < (pass < 2 ? cols : np); i++) {
            int pi = pass < 2 ? pass * cols + i : i;
            if (pi >= np) break;
            GP *p = &poses[pi];
            int cellw = pass < 2 ? cw : w / np, cellh = pass < 2 ? (int)((float)h * 0.36f) : (int)((float)h * 0.28f);
            SDL_Rect vp = {pass < 2 ? i * cw : i * cellw, pass < 2 ? pass * cellh : 2 * (int)((float)h * 0.36f), cellw, cellh};
            SDL_SetRenderViewport(g->ren, &vp);
            int f = st->pixel_factor;
            WpCamera cam = {0, 0, (pass < 2 ? (float)cellh / 3.1f : (float)w / view) / (float)f, 0.62f, 0.0f, cellw / f, cellh / f};
            WpAvatarLook look;
            int look_id = pi < 4 ? 1 : pi * 3 + 1;           /* idle views share one look (front vs back) */
            wp_avatar_make_look(&look, 7, look_id, pi < 4 ? 0 : (pi & 1), p->keeper);
            WpAvatarPose pose = {.facing = p->facing, .speed = p->speed, .phase = p->phase, .z = p->z,
                                 .action = p->action, .action_t = p->at, .keeper = p->keeper,
                                 .kick_foot = 1, .kick_kind = WP_KICK_SHOT, .kick_windup = 0.1f, .kick_power01 = 0.7f,
                                 .stance = p->stance, .stance_leg = p->tl > 0.05f ? 0 : 1, .stance_t = 0,
                                 .stance_tgt = {p->tf, p->tl, p->tz}, .head_turn = p->stance == WP_LT_HEADER ? 0.4f : 0};
            float yoff = -(float)cam.h * 0.36f / (cam.ppm * cam.tilt);   /* feet near the bottom: headroom for jumps */
            if (f > 1) {
                if (!g->lowres || g->lowres_w != cam.w || g->lowres_h != cam.h) {
                    if (g->lowres) SDL_DestroyTexture(g->lowres);
                    g->lowres = SDL_CreateTexture(g->ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, cam.w, cam.h);
                    SDL_SetTextureScaleMode(g->lowres, SDL_SCALEMODE_NEAREST);
                    g->lowres_w = cam.w; g->lowres_h = cam.h;
                }
                SDL_SetRenderViewport(g->ren, NULL);
                SDL_SetRenderTarget(g->ren, g->lowres);
                SDL_SetRenderDrawColor(g->ren, 64, 140, 70, 255);
                SDL_RenderClear(g->ren);
            }
            WpScreenPt sh = wp_project(&cam, 0.1f, yoff - 0.06f, 0);
            wp_soft_disc(g->ren, g->rctx.soft, sh.x, sh.y, 0.4f * cam.ppm, 0.4f * cam.ppm * cam.tilt, (SDL_FColor){0, 0, 0, 0.3f});
            wp_avatar_draw(g->ren, g->rctx.soft, &cam, 0, yoff, &pose, &look, st);
            if (p->stance) {                              /* the ball where the stance meets it */
                float cf = cosf(p->facing), sf = sinf(p->facing);
                WpScreenPt bp = wp_project(&cam, cf * p->tf - sf * p->tl, yoff + sf * p->tf + cf * p->tl, p->tz);
                wp_soft_disc(g->ren, g->rctx.soft, bp.x, bp.y, 0.11f * cam.ppm * bp.s, 0.11f * cam.ppm * bp.s,
                             (SDL_FColor){1, 1, 1, 0.95f});
            }
            if (f > 1) {
                SDL_SetRenderTarget(g->ren, NULL);
                SDL_SetRenderViewport(g->ren, &vp);
                SDL_RenderTexture(g->ren, g->lowres, NULL, NULL);
            }
            SDL_SetRenderDrawColor(g->ren, 255, 255, 255, 255);
            if (pass < 2) SDL_RenderDebugText(g->ren, 6, 6, p->label);
        }
    }
    SDL_SetRenderViewport(g->ren, NULL);
    char buf[96];
    snprintf(buf, sizeof buf, "style: %s   (bottom row = match scale, zoom %s)", st->name, ZOOM_NAME[g->zoom]);
    SDL_SetRenderDrawColor(g->ren, 255, 255, 255, 255);
    SDL_RenderDebugText(g->ren, 8, (float)h - 14, buf);
}

/* --check-kick-pose: numeric check that the avatar's kicking toe is at the ball on the sim's contact tick,
 * for both feet and every kick kind. Prints distances; exit code 1 if any is too far. No window needed. */
static int check_kick_pose(void) {
    int bad = 0;
    const char *kinds[3] = {"pass", "shot", "chip"};
    for (int kind = 0; kind < 3; kind++)
        for (int foot = 0; foot < 2; foot++) {
            static SimState s;
            WpMatchConfig cfg = sim_default_config();
            sim_init(&s, &cfg);
            int me = s.seat_player[0];
            s.players[me].pos = fv2_make(-FX(10.0), 0);
            s.ball.pos = fv2_make(-FX(9.6), 0);
            WpInput in; memset(&in, 0, sizeof in);
            for (int t = 0; t < 5; t++) sim_step(&s, &in);
            uint8_t windup = kind == 0 ? 4 : 6;
            WpKick k = {kind == 0 ? FX(12.0) : FX(22.0), kind == 2 ? FX(6.0) : 0, 0, 0, (uint8_t)foot, (uint8_t)kind, windup, 0, 0};
            sim_player_kick(&s, me, &k);
            for (int t = 0; t < 20; t++) { sim_step(&s, &in); if (s.events & WP_EV_KICK) break; }
            const WpPlayer *p = &s.players[me];
            float px = (float)p->pos.x / 65536.0f, py = (float)p->pos.y / 65536.0f;
            float face = (float)p->facing * (6.2831853f / 65536.0f);
            float ballx = px + cosf(face) * 0.45f, bally = py + sinf(face) * 0.45f, ballz = 0.11f;
            WpAvatarLook look; wp_avatar_make_look(&look, 1, me, 0, false);
            WpAvatarPose pose = {.facing = face, .speed = 0, .phase = 0, .z = 0, .action = WP_ACT_KICK,
                                 .action_t = (float)p->action_timer / 60.0f, .kick_foot = (uint8_t)foot,
                                 .kick_kind = (uint8_t)kind, .kick_windup = (float)windup / 60.0f, .kick_power01 = 0.5f};
            float toe[3];
            wp_avatar_toe_pos(&pose, &look, &wp_avatar_styles[0], px, py, foot, toe);
            float dx = toe[0] - ballx, dy = toe[1] - bally, dz = toe[2] - ballz;
            float d = sqrtf(dx * dx + dy * dy + dz * dz);
            printf("%s %s foot: instep->ball %.2f m (fwd %.2f, side %.2f, up %.2f)\n", kinds[kind], foot ? "right" : "left ",
                   (double)d, (double)(dx * cosf(face) + dy * sinf(face)), (double)(-dx * sinf(face) + dy * cosf(face)), (double)dz);
            if (d > 0.16f) bad = 1;   /* ball radius 0.11 + a little */
        }
    if (wp_check_stance_pose()) { printf("FAIL: an aerial stance's limb is not at the ball on the contact tick\n"); bad = 1; }
    if (wp_check_keeper_hands()) { printf("FAIL: the keeper's hands are not at the ball on the claim tick\n"); bad = 1; }
    printf(bad ? "FAIL: a kicking foot is not at the ball on the contact tick\n" : "OK\n");
    return bad;
}

/* frame rate (D-056): vsync at the interval that gives ~60 (or ~30 in battery mode) fps on this display; the pacer
 * sleeps to the deadline when vsync is missing or ignored */
static void apply_vsync(Game *g) {
    int fps = (g->set.battery || g->force_battery) ? 30 : 60;
    int interval = wp_pacer_vsync_interval(g->win, fps);
    bool exact = !getenv("WP_NO_VSYNC") && SDL_SetRenderVSync(g->ren, interval);   /* env: test the pacer alone */
    if (!exact) SDL_SetRenderVSync(g->ren, getenv("WP_NO_VSYNC") ? 0 : 1);
    int vs = 0;
    g->vsync = SDL_GetRenderVSync(g->ren, &vs) && vs != 0;
    wp_pacer_set(&g->pacer, fps, g->vsync && exact);
}

static Uint32 SDLCALL perf_timer(void *ud, SDL_TimerID id, Uint32 interval) {
    (void)ud; (void)id; (void)interval;
    SDL_Event q;
    SDL_zero(q);
    q.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&q);
    return 0;
}

int main(int argc, char **argv) {
    const char *shot_path = NULL;
    int shot_frame = 60, start_style = 0, start_zoom = 0;   /* owner: Modern look, wide zoom (D-011) */
    bool gallery = false, demo = false, replay_shot = false, autoplay = false, force_card = false, board_sheet = false, menu_shot = false, five = false, force_audio = false, force_battery = false, title_shot = false;
    int perf_secs = 0;
    const char *keys = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) shot_path = argv[++i];
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) shot_frame = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--style") && i + 1 < argc) start_style = atoi(argv[++i]) % WP_AVATAR_STYLE_COUNT;
        else if (!strcmp(argv[i], "--zoom") && i + 1 < argc) start_zoom = atoi(argv[++i]) % 3;
        else if (!strcmp(argv[i], "--gallery")) gallery = true;
        else if (!strcmp(argv[i], "--dedication")) force_card = true;   /* with --screenshot: capture the card */
        else if (!strcmp(argv[i], "--boards")) board_sheet = true;      /* with --screenshot: the board faces */
        else if (!strcmp(argv[i], "--demo")) demo = true;
        else if (!strcmp(argv[i], "--autoplay")) autoplay = true;
        else if (!strcmp(argv[i], "--autoplay-chip")) { autoplay = true; autoplay_chip = true; }
        else if (!strcmp(argv[i], "--autoplay-dribble")) { autoplay = true; autoplay_dribble = true; }
        else if (!strcmp(argv[i], "--autoplay-header") && i + 1 < argc) { autoplay = true; autoplay_header = (float)atof(argv[++i]); }
        else if (!strcmp(argv[i], "--check-kick-pose")) return check_kick_pose();
        else if (!strcmp(argv[i], "--check-keymap")) return check_keymap();
        else if (!strcmp(argv[i], "--check-gamepad")) return wp_gamepad_check();
        else if (!strcmp(argv[i], "--check-replay")) return wp_replay_check();
        else if (!strcmp(argv[i], "--check-audio")) return wp_check_audio();
        else if (!strcmp(argv[i], "--check-settings")) return wp_check_settings();
        else if (!strcmp(argv[i], "--check-squad")) return wp_check_squad();
        else if (!strcmp(argv[i], "--check-sfx")) return wp_check_sfx();
        else if (!strcmp(argv[i], "--audio")) force_audio = true;
        else if (!strcmp(argv[i], "--battery")) force_battery = true;
        else if (!strcmp(argv[i], "--perf-seconds") && i + 1 < argc) perf_secs = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--replay-shot")) replay_shot = true;
        else if (!strcmp(argv[i], "--menu")) menu_shot = true;
        else if (!strcmp(argv[i], "--title")) title_shot = true;
        else if (!strcmp(argv[i], "--keys") && i + 1 < argc) keys = argv[++i];
        else if (!strcmp(argv[i], "--5v5")) five = true;             /* the old 5-a-side format (40 x 25 m) */      /* with --screenshot: capture the Controls screen */
    }
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    static Game g;
    memset(&g, 0, sizeof g);
    if (!SDL_CreateWindowAndRenderer("WildPitch", 1280, 720, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY,
                                     &g.win, &g.ren)) {
        fprintf(stderr, "window failed: %s\n", SDL_GetError());
        return 1;
    }
    wp_gamepad_init(&g.pad);
    wp_keymap_defaults(&g.km);
    bool harness = shot_path || autoplay || demo || gallery;
    if (!harness) wp_keymap_load(&g.km);                  /* the player's saved controls */
    if (harness) wp_settings_defaults(&g.set); else wp_settings_load(&g.set);
    if (harness && !getenv("WP_SQUAD")) wp_squad_defaults(&g.squad);   /* captures: the default squad (WP_SQUAD=1: the */
    else wp_squad_load(&g.squad);                                       /* saved one - point XDG_DATA_HOME elsewhere) */
    g.trui.no_save = harness;
    if (shot_path && getenv("WP_KITS")) {                 /* captures: WP_KITS=home,away (kits.h indices) */
        sscanf(getenv("WP_KITS"), "%d,%d", &g.set.kit[0], &g.set.kit[1]);
        if (g.set.kit[0] < 0 || g.set.kit[0] >= WP_KIT_COUNT || g.set.kit[1] < 0 || g.set.kit[1] >= WP_KIT_COUNT ||
            g.set.kit[0] == g.set.kit[1]) { g.set.kit[0] = 0; g.set.kit[1] = 1; }
    }
    if (shot_path && getenv("WP_GK")) {                   /* captures: WP_GK=home,away (WP_GK_* presets, CP0.7) */
        sscanf(getenv("WP_GK"), "%d,%d", &g.set.gk_style[0], &g.set.gk_style[1]);
        for (int t = 0; t < 2; t++) if (g.set.gk_style[t] < 0 || g.set.gk_style[t] >= WP_GK_PRESET_N) g.set.gk_style[t] = 0;
    }
    g.menu.set = &g.set;
    g.title.set = &g.set;
    g.title.squad = &g.squad;
    g.harness = harness;
    g.force_five = five;
    g.force_battery = force_battery;
    apply_vsync(&g);
    if (board_sheet && shot_path) {                      /* visual check of the advertising-board faces (D-033) */
        int w, h;
        WpStadium st = {0};
        SDL_GetRenderOutputSize(g.ren, &w, &h);
        wp_stadium_draw_sheet(g.ren, &st, w, h);
        SDL_Surface *surf = SDL_RenderReadPixels(g.ren, NULL);
        if (surf) { SDL_SaveBMP(surf, shot_path); SDL_DestroySurface(surf); }
        wp_stadium_free(&st);
        SDL_Quit();
        return 0;
    }
    if (force_card && shot_path) {                       /* visual check of the dedication card (mid-hold) */
        int w, h;
        SDL_GetRenderOutputSize(g.ren, &w, &h);
        wp_dedication_draw(g.ren, w, h, 2.0f);
        SDL_Surface *surf = SDL_RenderReadPixels(g.ren, NULL);
        if (surf) { SDL_SaveBMP(surf, shot_path); SDL_DestroySurface(surf); }
        SDL_Quit();
        return 0;
    }
    if (keys) {                                          /* scripted key presses (checks drive the menus with these) */
        char buf[256];
        snprintf(buf, sizeof buf, "%s", keys);
        for (char *k = strtok(buf, " "); k; k = strtok(NULL, " ")) {
            SDL_Event ke;
            SDL_zero(ke);
            ke.type = SDL_EVENT_KEY_DOWN;
            ke.key.scancode = SDL_GetScancodeFromName(k);
            if (ke.key.scancode != SDL_SCANCODE_UNKNOWN) SDL_PushEvent(&ke);
        }
    }
    /* the owner's dedication (D-018): on a normal launch only, never in harness/capture modes */
    if ((force_card || !(shot_path || gallery || demo || autoplay)) && !wp_dedication_run(g.ren)) { SDL_Quit(); return 0; }

    /* the match: from the settings (7-a-side by default, owner CP0.3a); harness modes keep the 5v5 their scripts were
     * made for, with harness levels */
    WpMatchConfig cfg = (autoplay || demo || gallery) ? sim_default_config() : match_config(&g);
    if (autoplay || demo || gallery) cfg.ai_level[1] = (uint8_t)g.set.difficulty;
    g.cfg = cfg;
    /* the title screen: a normal launch (after the card), or --title for a capture */
    g.in_title = title_shot || !(harness || five || menu_shot || force_card);
    /* sound (D-055): harness and capture modes stay silent unless --audio; no device = a silent no-op */
    if (!harness || force_audio) wp_audio_open(&g.audio);
    wp_audio_apply(&g.audio, &g.set, false);
    wp_sfx_reset(&g.sfx);
    sim_init(&g.cur, &cfg);
    if (!(autoplay || demo || gallery)) sim_kickoff_setpiece(&g.cur);   /* a real kick-off (D-032) */
    g.demo = demo;
    if (demo) demo_setup(&g.cur);
    if (autoplay)   /* harness only: clear the statues out of the striker's path */
        for (int i = g.cur.n_per_side + 1; i < 2 * g.cur.n_per_side; i++)
            g.cur.players[i].pos = fv2_make(FX_INT(i * 3 - 30), (i & 1) ? FX(11.5) : -FX(11.5));
    g.prev = g.cur;
    g.replay_ok = !(autoplay || demo || gallery);
    wp_replay_reset(&g.rlog);
    wp_render_ctx_init(&g.rctx, g.ren, cfg.seed);
    wp_render_set_kits(&g.rctx, g.set.kit[0], g.set.kit[1]);
    g.rctx.style = start_style;
    g.rctx.hide_markers = demo;
    g.zoom = start_zoom;
    g.cam = (WpCamera){0, -2.0f, 30.0f, 0.62f, 0.010f, 1280, 720};

    const Uint64 tick_ns = SDL_NS_PER_SECOND / WP_TICK_HZ;
    Uint64 last = SDL_GetTicksNS(), acc = 0;
    int frames = 0;
    long total_frames = 0;
    Uint64 start_ns = SDL_GetTicksNS();
    double cpu0 = wp_cpu_seconds();
    if (perf_secs > 0) SDL_AddTimer((Uint32)perf_secs * 1000u, perf_timer, NULL);   /* measurement run: quit after N s */
    bool running = true, menu_dirty = true;
    bool was_paused = false, title_dirty = true;
    if (g.in_title) {
        wp_title_open(&g.title);
        if (title_shot && getenv("WP_TITLE_SETUP")) { g.title.screen = WP_TS_SETUP; g.title.sel = 10; }   /* "Kick off!" */
        if (title_shot && getenv("WP_TRAIN_SCREEN")) {    /* captures of the training screens (CP1.0) */
            const char *ts = getenv("WP_TRAIN_SCREEN");
            g.in_title = false; g.in_training = true;
            wp_trui_open(&g.trui, &g.squad);
            if (getenv("WP_TRAIN_DRILL")) {
                int dk[3] = {0, -1, -1};
                sscanf(getenv("WP_TRAIN_DRILL"), "%d,%d,%d", &dk[0], &dk[1], &dk[2]);
                g.trui.drill = dk[0] % WP_DRILL_N;
                if (dk[1] >= 0) g.trui.setup[g.trui.drill].knob[0] = (uint8_t)dk[1];
                if (dk[2] >= 0) g.trui.setup[g.trui.drill].knob[1] = (uint8_t)dk[2];
            }
            if (!strcmp(ts, "squad")) { g.trui.screen = WP_TU_SQUAD; g.trui.sel = 0; }
            if (!strcmp(ts, "players")) { g.trui.screen = WP_TU_PLAYERS; g.trui.sel = 0; }
            if (!strcmp(ts, "running") || !strcmp(ts, "results")) {
                wp_trui_start(&g.trui);
                bool half = !strcmp(ts, "running");
                while (wp_trui_running(&g.trui) && !(half && wp_train_progress(g.trui.train) >= 400))
                    wp_trui_work(&g.trui, 20 * SDL_NS_PER_MS);
            }
        }
        wp_audio_crowd(&g.audio, 0.6f, 0);                /* a murmur behind the title */
    }
    if (menu_shot) { wp_menu_open(&g.menu); if (!getenv("WP_MENU_MAIN")) { g.menu.screen = WP_MENU_CONTROLS; g.menu.sel = WP_KEY_PASS; } else g.menu.sel = 1; }
    while (running) {
        SDL_Event e;
        bool paused = g.menu.screen != WP_MENU_CLOSED || g.in_title;
        if (paused != was_paused) {                       /* the crowd drops back while paused */
            was_paused = paused;
            wp_audio_apply(&g.audio, &g.set, was_paused);
        }
        if (g.menu.screen != WP_MENU_CLOSED) {
            /* paused: draw the menu, then sleep until the next event (no busy loop, nothing redrawn meanwhile) */
            if (menu_dirty) {                             /* redraw only when something relevant happened */
                int mw, mh;
                SDL_GetRenderOutputSize(g.ren, &mw, &mh);
                wp_menu_draw(&g.menu, &g.km, g.ren, mw, mh);
                if (shot_path) {                          /* visual check of the menu */
                    SDL_Surface *surf = SDL_RenderReadPixels(g.ren, NULL);
                    if (surf) { SDL_SaveBMP(surf, shot_path); SDL_DestroySurface(surf); }
                    break;
                }
                SDL_RenderPresent(g.ren);
                menu_dirty = false;
            }
            if (!SDL_WaitEvent(&e)) continue;
            do {
                if (e.type == SDL_EVENT_QUIT) running = false;
                /* joystick axis noise (a pad's sticks) must not cause redraws (runs cool) */
                if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_ADDED ||
                    e.type == SDL_EVENT_GAMEPAD_REMOVED || (e.type >= SDL_EVENT_WINDOW_FIRST && e.type <= SDL_EVENT_WINDOW_LAST))
                    menu_dirty = true;
                wp_gamepad_event(&g.pad, &e);
                if (wp_gamepad_is_active_button(&g.pad, &e) && e.gbutton.button == SDL_GAMEPAD_BUTTON_START && !g.menu.waiting) {
                    g.menu.screen = WP_MENU_CLOSED;
                    title_dirty = true;
                    continue;
                }
                if (!pad_as_key(&g, &e, g.menu.waiting)) continue;   /* pad -> the keys the menu already understands */
                WpMenuResult res = wp_menu_event(&g.menu, &e, &g.km);
                if (g.menu.screen == WP_MENU_CLOSED) title_dirty = true;   /* Controls from the title: back to it */
                if (res == WP_MENU_TITLE) {                   /* Main menu: leave the match */
                    wp_replay_stop(&g.rp);
                    g.in_title = true;
                    wp_title_open(&g.title);
                }
                if (res == WP_MENU_QUIT) running = false;
                if (res == WP_MENU_CHANGED) {                 /* volumes apply at once (with a sample to hear them) */
                    wp_audio_apply(&g.audio, &g.set, true);
                    apply_vsync(&g);                          /* the frame-rate row */
                    wp_audio_play(&g.audio, WP_SND_KICK_SHOT, 0.8f, 0, 1, 0);
                }
                if (res == WP_MENU_RESTART) new_match(&g);    /* same format / length / kits, the menu's new levels */
                if (g.menu.screen == WP_MENU_CLOSED) break;   /* the rest of the queue belongs to the match / title */
            } while (SDL_PollEvent(&e));
            last = SDL_GetTicksNS();                      /* don't fast-forward the time spent paused */
            acc = 0;
            continue;
        }
        if (g.in_training) {
            /* the Training screens (CP1.0): idle like the title (drawn on input only); while a session runs, ~70 ms
             * of headless training between redraws of the progress bar (no spinning: the CPU does the training) */
            bool running_now = wp_trui_running(&g.trui);
            if (running_now) { wp_trui_work(&g.trui, 70 * SDL_NS_PER_MS); title_dirty = true; }
            if (title_dirty) {
                int tw_, th_;
                SDL_GetRenderOutputSize(g.ren, &tw_, &th_);
                wp_trui_draw(&g.trui, g.ren, tw_, th_);
                if (shot_path && !keys) {
                    SDL_Surface *surf = SDL_RenderReadPixels(g.ren, NULL);
                    if (surf) { SDL_SaveBMP(surf, shot_path); SDL_DestroySurface(surf); }
                    break;
                }
                SDL_RenderPresent(g.ren);
                title_dirty = false;
            }
            if (running_now) {                            /* a session runs: only Esc (stop) and Quit are read now; other
                                                             * keys wait in the queue for the results screen */
                SDL_Event q[32];
                SDL_PumpEvents();
                if (SDL_PeepEvents(q, 32, SDL_GETEVENT, SDL_EVENT_QUIT, SDL_EVENT_QUIT) > 0) running = false;
                int nk = SDL_PeepEvents(q, 32, SDL_PEEKEVENT, SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_DOWN);
                for (int k = 0; k < nk; k++)
                    if (q[k].key.scancode == SDL_SCANCODE_ESCAPE) {
                        SDL_PeepEvents(q, 32, SDL_GETEVENT, SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_DOWN);
                        wp_trui_event(&g.trui, &q[k]);
                        title_dirty = true;
                        break;
                    }
                last = SDL_GetTicksNS();
                acc = 0;
                continue;
            }
            bool got = SDL_WaitEvent(&e);
            while (got) {
                if (e.type == SDL_EVENT_QUIT) running = false;
                if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                    (e.type >= SDL_EVENT_WINDOW_FIRST && e.type <= SDL_EVENT_WINDOW_LAST)) title_dirty = true;
                wp_gamepad_event(&g.pad, &e);
                if (pad_as_key(&g, &e, false)) {
                    WpTuResult tr = wp_trui_event(&g.trui, &e);
                    if (tr == WP_TU_BACK) {
                        g.in_training = false; g.in_title = true;
                        wp_title_open(&g.title);
                        g.title.sel = 1;                      /* back on "Training" */
                        title_dirty = true;
                        break;
                    }
                    if (wp_trui_running(&g.trui)) break;  /* a session started: later keys wait for its results */
                }
                got = SDL_PollEvent(&e);
            }
            last = SDL_GetTicksNS();
            acc = 0;
            continue;
        }
        if (g.in_title) {
            /* title screen: like the menu, drawn on input only, sleeping in SDL_WaitEvent in between */
            if (title_dirty) {
                int tw_, th_;
                SDL_GetRenderOutputSize(g.ren, &tw_, &th_);
                wp_title_draw(&g.title, g.ren, tw_, th_);
                if (shot_path && !keys) {                 /* visual check of the title screen (with --keys: play on) */
                    SDL_Surface *surf = SDL_RenderReadPixels(g.ren, NULL);
                    if (surf) { SDL_SaveBMP(surf, shot_path); SDL_DestroySurface(surf); }
                    break;
                }
                SDL_RenderPresent(g.ren);
                title_dirty = false;
            }
            if (!SDL_WaitEvent(&e)) continue;
            do {
                if (e.type == SDL_EVENT_QUIT) running = false;
                if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_ADDED ||
                    e.type == SDL_EVENT_GAMEPAD_REMOVED || (e.type >= SDL_EVENT_WINDOW_FIRST && e.type <= SDL_EVENT_WINDOW_LAST))
                    title_dirty = true;
                wp_gamepad_event(&g.pad, &e);
                if (e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED) apply_vsync(&g);
                if (!pad_as_key(&g, &e, false)) continue;
                int sel_before = g.title.sel;
                WpTitleResult tr = wp_title_event(&g.title, &e);
                if (tr == WP_TITLE_QUIT) running = false;
                if (tr == WP_TITLE_CONTROLS) { wp_menu_open_controls(&g.menu); break; }   /* the queue is the menu's now */
                if (tr == WP_TITLE_TRAINING) {
                    g.in_title = false; g.in_training = true;
                    wp_trui_open(&g.trui, &g.squad);
                    title_dirty = true;
                    break;
                }
                if (tr == WP_TITLE_CHANGED) {
                    wp_audio_apply(&g.audio, &g.set, true);
                    apply_vsync(&g);
                    if (g.title.screen == WP_TS_SETTINGS && sel_before < 3)   /* a volume row: hear it */
                        wp_audio_play(&g.audio, WP_SND_KICK_SHOT, 0.8f, 0, 1, 0);
                }
                if (tr == WP_TITLE_KICKOFF) {
                    g.in_title = false;
                    new_match(&g);
                    if (keys) printf("kick-off: %d v %d, half %u ticks, kits %s / %s\n", g.cur.n_per_side, g.cur.n_per_side,
                                     g.cur.half_ticks, team_name(&g, 0), team_name(&g, 1));
                    break;
                }
            } while (SDL_PollEvent(&e));
            last = SDL_GetTicksNS();
            acc = 0;
            continue;
        }
        menu_dirty = true;                                /* the menu draws itself once when it opens */
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) running = false;
            wp_gamepad_event(&g.pad, &e);
            bool key = e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat, btn = wp_gamepad_is_active_button(&g.pad, &e);
            if (g.rp.active && (key || btn)) {        /* replaying: the replay key/Back toggles slow-mo, anything else skips */
                bool again = key ? e.key.scancode == g.km.key[WP_KEY_REPLAY] : wp_pad_ui_action(e.gbutton.button) == WP_PAD_UI_REPLAY;
                if (again) { g.rp.slow = !g.rp.slow; g.rp.sub = 0; }
                else replay_end(&g);
                continue;
            }
            if (key) {
                SDL_Scancode sc = e.key.scancode;
                if (sc == SDL_SCANCODE_ESCAPE && !shot_path) wp_menu_open(&g.menu);
                if (sc == SDL_SCANCODE_F3) g.show_debug = !g.show_debug;
                if (sc == g.km.key[WP_KEY_LOOK]) g.rctx.style = (g.rctx.style + 1) % WP_AVATAR_STYLE_COUNT;
                if (sc == g.km.key[WP_KEY_ZOOM]) g.zoom = (g.zoom + 1) % 3;
                if (sc == g.km.key[WP_KEY_REPLAY]) replay_begin(&g);
                bool m_bound = false;                     /* M mutes unless the player put an action on it */
                for (int k = 0; k < WP_KEY_COUNT; k++) m_bound |= g.km.key[k] == SDL_SCANCODE_M;
                if (sc == SDL_SCANCODE_M && !m_bound) {   /* mute (fixed key, like F3) */
                    g.set.muted = !g.set.muted;
                    if (!harness) wp_settings_save(&g.set);
                    wp_audio_apply(&g.audio, &g.set, false);
                }
            }
            if (btn) {
                WpPadUi ui = wp_pad_ui_action(e.gbutton.button);
                if (ui == WP_PAD_UI_MENU && !shot_path) wp_menu_open(&g.menu);
                if (ui == WP_PAD_UI_LOOK) g.rctx.style = (g.rctx.style + 1) % WP_AVATAR_STYLE_COUNT;
                if (ui == WP_PAD_UI_ZOOM) g.zoom = (g.zoom + 1) % 3;
                if (ui == WP_PAD_UI_REPLAY) replay_begin(&g);
            }
            if (e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED) apply_vsync(&g);
            if (g.menu.screen != WP_MENU_CLOSED) break;   /* the rest of the queue belongs to the menu */
        }
        if (replay_shot && shot_path && frames == shot_frame / 2 && !g.rp.active) replay_begin(&g);
        Uint64 now = SDL_GetTicksNS();
        Uint64 dt = now - last; last = now;
        if (dt > 250 * SDL_NS_PER_MS) dt = 250 * SDL_NS_PER_MS;   /* after suspend: don't fast-forward */
        float dts = (float)dt / 1e9f;
        if (shot_path) dts = 1.0f / 60.0f;                        /* deterministic-ish captures */

        int w, h;
        SDL_GetRenderOutputSize(g.ren, &w, &h);
        if (gallery) {
            draw_gallery(&g, w, h);
        } else {
            acc += shot_path ? tick_ns : dt;
            WpInput in;
            memset(&in, 0, sizeof in);
            uint16_t frame_ev = 0;
            while (acc >= tick_ns && g.rp.active) {     /* instant replay: re-step the copy, the live match waits */
                acc -= tick_ns;
                if (g.rp.slow && (++g.rp.sub & 1)) continue;   /* half speed */
                if (!wp_replay_step(&g.rp, &g.rlog)) { replay_end(&g); break; }
                frame_ev |= g.rp.cur.events;
                sfx_tick(&g, &g.rp.prev, &g.rp.cur, true);
                if (g.rp.cur.events & WP_EV_RESET) { g.rp.prev = g.rp.cur; wp_render_reset_anim(&g.rctx); }
            }
            while (acc >= tick_ns && !g.rp.active) {
                if (g.demo) demo_input(&g.cur, &in);
                else if (autoplay_header > 0) {
                    if (g.cur.tick == 20) header_cross_setup(&g.cur, autoplay_header);
                    in.seat[0] = (WpSeatInput){0, 0, (uint16_t)(g.cur.tick == 21 ? WP_BTN_SHOOT : 0)};
                }
                else if (autoplay) autoplay_input(&g.cur, &in);
                else in.seat[0] = wp_seat_input_merge(wp_keymap_read(&g.km, SDL_GetKeyboardState(NULL)), wp_gamepad_read(&g.pad));
                if (g.replay_ok) wp_replay_record(&g.rlog, &g.cur, &in);   /* exactly what sim_step gets */
                Uint64 t0 = SDL_GetTicksNS();
                g.prev = g.cur;
                sim_step(&g.cur, &in);
                frame_ev |= g.cur.events;
                sfx_tick(&g, &g.prev, &g.cur, false);
                if (autoplay && (g.cur.events & (WP_EV_KICK | WP_EV_GOAL | WP_EV_POST)))
                    fprintf(stderr, "tick %u events %04x\n", g.cur.tick, g.cur.events);
                if (g.cur.events & WP_EV_RESET) {     /* teleport: don't interpolate or animate across it */
                    g.prev = g.cur;
                    wp_render_reset_anim(&g.rctx);
                }
                double ms = (double)(SDL_GetTicksNS() - t0) / 1e6;
                g.sim_ms_avg = g.sim_ms_avg * 0.98 + ms * 0.02;
                acc -= tick_ns;
            }
            if (!g.rp.active) wp_sfx_frame(&g.sfx, &g.audio, &g.cur, dts);
            float alpha = (float)acc / (float)tick_ns;
            if (g.rp.active && g.rp.slow) alpha = ((float)(g.rp.sub & 1) * (float)tick_ns + (float)acc) / (2.0f * (float)tick_ns);
            const SimState *vp = g.rp.active ? &g.rp.prev : &g.prev, *vc = g.rp.active ? &g.rp.cur : &g.cur;   /* what we show */

            const WpAvatarStyle *st = &wp_avatar_styles[g.rctx.style];
            int f = st->pixel_factor;
            int tw = w / f, th = h / f;
            /* camera eases toward play (time-based so it's frame-rate independent) */
            float bx = (float)vc->ball.pos.x / 65536.0f, by = (float)vc->ball.pos.y / 65536.0f;
            int me = vc->seat_player[0];
            float fx_ = me >= 0 ? (float)vc->players[me].pos.x / 65536.0f * 0.6f + bx * 0.4f : bx;
            float fy_ = me >= 0 ? (float)vc->players[me].pos.y / 65536.0f * 0.6f + by * 0.4f : by;
            if (g.demo) { fx_ = 0; fy_ = 0; }
            float ease = 1.0f - expf(-dts * 3.0f);
            g.cam.cx += (fx_ * 0.6f - g.cam.cx) * ease;
            g.cam.cy += (fy_ * 0.5f - 1.5f - g.cam.cy) * ease;
            WpCamera cam = g.cam;
            cam.w = tw; cam.h = th;
            cam.ppm = (float)tw / zoom_view(g.zoom, vc);
            if (f > 1) {
                if (!g.lowres || g.lowres_w != tw || g.lowres_h != th) {
                    if (g.lowres) SDL_DestroyTexture(g.lowres);
                    g.lowres = SDL_CreateTexture(g.ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, tw, th);
                    SDL_SetTextureScaleMode(g.lowres, SDL_SCALEMODE_NEAREST);
                    g.lowres_w = tw; g.lowres_h = th;
                }
                SDL_SetRenderTarget(g.ren, g.lowres);
            }
            SDL_SetRenderDrawColor(g.ren, 18, 40, 22, 255);
            SDL_RenderClear(g.ren);
            g.rctx.frame_events = frame_ev;
            wp_render_match(g.ren, &g.rctx, &cam, vp, vc, alpha, dts);
            if (f > 1) {
                SDL_SetRenderTarget(g.ren, NULL);
                SDL_RenderTexture(g.ren, g.lowres, NULL, NULL);
            }
            SDL_SetRenderDrawColor(g.ren, 255, 255, 255, 255);
            char buf[256];
            if (vc->half_ticks) {                            /* broadcast clock, 9x (D-036) */
                int mm, ss, added, extra;
                sim_clock_display(vc, &mm, &ss, &added, &extra);
                if (extra > 0) snprintf(buf, sizeof buf, "WILDPITCH  %d - %d   %d+%d:%02d   (+%d)", vc->score[0], vc->score[1],
                                        mm, extra / 60, extra % 60, added);
                else if (added > 0) snprintf(buf, sizeof buf, "WILDPITCH  %d - %d   %02d:%02d   (+%d)", vc->score[0], vc->score[1], mm, ss, added);
                else snprintf(buf, sizeof buf, "WILDPITCH  %d - %d   %02d:%02d   %s", vc->score[0], vc->score[1], mm, ss,
                              vc->half ? "2ND HALF" : "1ST HALF");
            } else {
                unsigned secs = vc->tick / WP_TICK_HZ;
                snprintf(buf, sizeof buf, "WILDPITCH  %d - %d   %02u:%02u", vc->score[0], vc->score[1], secs / 60, secs % 60);
            }
            SDL_RenderDebugText(g.ren, 12, 12, buf);
            if (g.rp.active) {                                 /* instant replay overlay */
                const char *msg = g.rp.slow ? "REPLAY  1/2" : "REPLAY";
                float sc = 3.0f;
                SDL_SetRenderScale(g.ren, sc, sc);
                SDL_SetRenderDrawColor(g.ren, 255, 90, 70, 255);
                SDL_RenderDebugText(g.ren, (float)w / sc - 8.0f * (float)strlen(msg) - 12.0f / sc, 12.0f / sc, msg);
                SDL_SetRenderScale(g.ren, 1, 1);
                SDL_SetRenderDrawColor(g.ren, 255, 255, 255, 255);
                snprintf(buf, sizeof buf, "REPLAY  %s%s: slow motion   any other key or button: back to live",
                         wp_keymap_key_name(&g.km, WP_KEY_REPLAY), wp_gamepad_connected(&g.pad) ? " / Back" : "");
            } else if (wp_gamepad_connected(&g.pad)) {         /* pad hint: its own face labels */
                wp_gamepad_hint(&g.pad, buf, (int)sizeof buf);
            } else {   /* hints show the player's actual keys */
                const WpKeymap *k = &g.km;
                snprintf(buf, sizeof buf, "%s/%s/%s/%s move  %s sprint  %s pass (hold: through; tackle)  %s lob/slide  "
                         "%s shoot  %s chip  %s switch  %s zoom  %s look  %s replay  M mute  Esc menu",
                         wp_keymap_key_name(k, WP_KEY_UP), wp_keymap_key_name(k, WP_KEY_LEFT), wp_keymap_key_name(k, WP_KEY_DOWN),
                         wp_keymap_key_name(k, WP_KEY_RIGHT), wp_keymap_key_name(k, WP_KEY_SPRINT), wp_keymap_key_name(k, WP_KEY_PASS),
                         wp_keymap_key_name(k, WP_KEY_LOB), wp_keymap_key_name(k, WP_KEY_SHOOT), wp_keymap_key_name(k, WP_KEY_CHIP),
                         wp_keymap_key_name(k, WP_KEY_SWITCH), wp_keymap_key_name(k, WP_KEY_ZOOM), wp_keymap_key_name(k, WP_KEY_LOOK),
                         wp_keymap_key_name(k, WP_KEY_REPLAY));
            }
            SDL_RenderDebugText(g.ren, 12, (float)h - 20, buf);
            wp_hud_player(g.ren, vc, 0, w, h);             /* controlled player's stats + energy (D-034) */
            if (vc->phase == WP_PHASE_HALFTIME || vc->phase == WP_PHASE_FULLTIME) {
                char msg[64];
                snprintf(msg, sizeof msg, "%s   %s %d - %d %s", vc->phase == WP_PHASE_HALFTIME ? "HALF TIME" : "FULL TIME",
                         team_name(&g, 0), vc->score[0], vc->score[1], team_name(&g, 1));
                float sc = 3.0f;
                SDL_SetRenderScale(g.ren, sc, sc);
                SDL_SetRenderDrawColor(g.ren, 255, 235, 90, 255);
                SDL_RenderDebugText(g.ren, ((float)w / sc - 8.0f * (float)strlen(msg)) * 0.5f, (float)h / sc * 0.22f, msg);
                SDL_SetRenderScale(g.ren, 1, 1);
                SDL_SetRenderDrawColor(g.ren, 255, 255, 255, 255);
                const char *sub = vc->phase == WP_PHASE_HALFTIME ? "teams change ends" : "Esc - menu - Restart match / Main menu";
                SDL_RenderDebugText(g.ren, (float)w * 0.5f - 4.0f * (float)strlen(sub), (float)h * 0.22f + 34, sub);
            } else if (vc->restart_kind == WP_RS_FREEKICK && vc->restart_indirect && vc->phase != WP_PHASE_PLAY) {
                const char *msg = "O F F S I D E";                /* D-041: big, like GOAL; the line is drawn on the pitch */
                float sc = 4.0f;
                SDL_SetRenderScale(g.ren, sc, sc);
                SDL_SetRenderDrawColor(g.ren, 255, 220, 40, 255);
                SDL_RenderDebugText(g.ren, ((float)w / sc - 8.0f * (float)strlen(msg)) * 0.5f, (float)h / sc * 0.22f, msg);
                SDL_SetRenderScale(g.ren, 1, 1);
                SDL_SetRenderDrawColor(g.ren, 255, 255, 255, 255);
                char ob[48];
                snprintf(ob, sizeof ob, "indirect free kick - %s", team_name(&g, vc->restart_team));
                SDL_RenderDebugText(g.ren, (float)w * 0.5f - 4.0f * (float)strlen(ob), (float)h * 0.22f + 34, ob);
            } else if (vc->phase == WP_PHASE_GOAL) {          /* flash + the scorer's colours sweep in (CP0.6) */
                const WpKit *k0 = wp_kit(g.set.kit[0]), *k1 = wp_kit(g.set.kit[1]);
                wp_juice_draw_goal(&g.rctx.juice, g.ren, w, h, vc, k0->name, k1->name, k0->shirt, k1->shirt);
                SDL_SetRenderDrawColor(g.ren, 255, 255, 255, 255);
            } else if (vc->phase == WP_PHASE_OUT || vc->restart_kind) {
                static const char *RS[7] = {"OUT", "THROW-IN", "CORNER", "GOAL KICK", "KICK-OFF", "FREE KICK", "PENALTY"};
                const char *lab = RS[vc->restart_kind < 7 ? vc->restart_kind : 0];
                char rb[64];
                if (vc->restart_kind == WP_RS_FREEKICK && vc->restart_indirect)      /* D-041 */
                    snprintf(rb, sizeof rb, "OFFSIDE - indirect free kick %s", team_name(&g, vc->restart_team));
                else if (vc->restart_kind == WP_RS_FREEKICK || vc->restart_kind == WP_RS_PENALTY)   /* D-040 */
                    snprintf(rb, sizeof rb, "FOUL - %s %s", lab, team_name(&g, vc->restart_team));
                else snprintf(rb, sizeof rb, "%s - %s", lab, team_name(&g, vc->restart_team));
                SDL_RenderDebugText(g.ren, (float)w * 0.5f - 4.0f * (float)strlen(rb), 40, rb);
            } else if (vc->adv_ticks) {                       /* D-040: foul, play on */
                const char *ab = "ADVANTAGE";
                SDL_RenderDebugText(g.ren, (float)w * 0.5f - 4.0f * (float)strlen(ab), 40, ab);
            }
            if (g.show_debug) {
                const WpBall *b = &vc->ball;
                float bs = sqrtf((float)b->vel.x * (float)b->vel.x + (float)b->vel.y * (float)b->vel.y) / 65536.0f;
                snprintf(buf, sizeof buf, "tick %u  sim %.3f ms  vsync %s  frame %.1f ms", vc->tick, g.sim_ms_avg,
                         g.vsync ? "on" : "off", (double)dts * 1000.0);
                SDL_RenderDebugText(g.ren, 12, 28, buf);
                snprintf(buf, sizeof buf, "ball %.1f m/s  h %.2f m  vz %.1f  spin %.1f  owner %d  phase %d  events %04x",
                         (double)bs, (double)b->z / 65536.0, (double)b->vz / 65536.0, (double)b->spin / 65536.0,
                         b->owner, vc->phase, frame_ev);
                SDL_RenderDebugText(g.ren, 12, 40, buf);
            }
        }
        if (shot_path && ++frames == shot_frame) {
            SDL_Surface *surf = SDL_RenderReadPixels(g.ren, NULL);
            if (surf) { SDL_SaveBMP(surf, shot_path); SDL_DestroySurface(surf); }
            int me = g.cur.seat_player[0];       /* for agents cropping a player out of the frame */
            if (me >= 0 && !gallery) {
                WpCamera c = g.cam; c.w = w; c.h = h; c.ppm = (float)w / zoom_view(g.zoom, &g.cur);
                WpScreenPt sp = wp_project(&c, (float)g.cur.players[me].pos.x / 65536.0f, (float)g.cur.players[me].pos.y / 65536.0f, 0);
                printf("seat0_screen %d %d\n", (int)sp.x, (int)sp.y);
            }
            running = false;
        }
        SDL_RenderPresent(g.ren);
        total_frames++;
        if (!shot_path) wp_pacer_frame(&g.pacer);   /* cap (battery: 30 fps); never spin without vsync */
        if (gallery && !shot_path) {            /* static sheet: wait for input instead of redrawing */
            SDL_WaitEvent(NULL);
        }
    }
    {   /* frame pacing report (thermal budget: ~60 fps even on high-refresh screens) */
        double secs = (double)(SDL_GetTicksNS() - start_ns) / 1e9;
        const SDL_DisplayMode *m = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(g.win));
        if (!shot_path && secs > 1.0)
            printf("avg %.1f fps over %.1f s (display %.0f Hz, vsync %s, cap %d%s)\n", (double)total_frames / secs, secs,
                   m ? (double)m->refresh_rate : 0.0, g.vsync ? "on" : "off", g.pacer.fps, g.pacer.active ? ", pacer sleeping" : "");
        double cpu1 = wp_cpu_seconds();
        if (perf_secs > 0 && cpu0 >= 0 && cpu1 >= 0)
            printf("perf: cpu %.1f%% of one core over %.1f s (renderer %s, audio %s)\n", 100.0 * (cpu1 - cpu0) / secs, secs,
                   SDL_GetRendererName(g.ren), g.audio.ok ? SDL_GetCurrentAudioDriver() : "off");
    }
    wp_audio_close(&g.audio);
    wp_gamepad_close(&g.pad);
    SDL_Quit();
    return 0;
}
