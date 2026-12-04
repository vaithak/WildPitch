/* train_ui.c - see train_ui.h. Up/Down choose, Left/Right change, Enter select, Esc back. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "game/train_ui.h"
#include "game/menu.h"         /* wp_menu_text */
#include "game/title.h"        /* wp_title_backdrop */
#include "game/settings.h"     /* wp_gk_style_name */

static WpTrain TRAIN;          /* one session at a time (~8 KB: not on the stack) */
static const int REPS[] = {25, 50, 100, 200, 300, 400};
#define NREPS ((int)(sizeof REPS / sizeof REPS[0]))
#define REPS_DEFAULT 2

enum { R_DRILL, R_KNOB0, R_KNOB1, R_PLAYERS, R_REPS, R_START, R_SQUAD, R_BACK, R_SETUP_N };
enum { P_RESET_GROUP0 = 0, P_RESET_ALL = WP_TG_N, P_STYLE, P_BACK, P_N };

/* the player screen's rows (keeper: his group, all, his preset, back; outfield: three groups, all, back) */
static int player_rows(const WpTrainUi *u, int out[P_N]) {
    int n = 0;
    for (int g = 0; g < WP_TG_N; g++) if ((g == WP_TG_KEEPER) == (u->player == 0)) out[n++] = P_RESET_GROUP0 + g;
    out[n++] = P_RESET_ALL;
    if (u->player == 0) out[n++] = P_STYLE;
    out[n++] = P_BACK;
    return n;
}

static int rows_of(const WpTrainUi *u) {
    switch (u->screen) {
    case WP_TU_SETUP: return R_SETUP_N;
    case WP_TU_PLAYERS: return WP_SQUAD_N + 1;
    case WP_TU_RESULTS: return 3;                         /* Save / Train again / Discard */
    case WP_TU_SQUAD: return WP_SQUAD_N + 2;              /* players, reset everyone, back */
    case WP_TU_PLAYER: { int rw[P_N]; return player_rows(u, rw); }
    default: return 1;
    }
}

void wp_trui_open(WpTrainUi *u, WpSquad *squad) {
    if (!u->train) {                                      /* first visit: defaults */
        memset(u, 0, sizeof *u);
        for (int d = 0; d < WP_DRILL_N; d++) {
            drill_default(&u->setup[d], d);
            u->reps_i[d] = wp_drill_team_drill(d) ? REPS_DEFAULT + 2 : REPS_DEFAULT;   /* 300 / 100 (team scenes are noisier) */
        }
        u->train = &TRAIN;
    }
    u->squad = squad;
    u->screen = WP_TU_SETUP;
    u->sel = R_START;
    u->note[0] = 0;
}

bool wp_trui_running(const WpTrainUi *u) { return u->screen == WP_TU_RUNNING; }

/* which slots a drill may train: the keeper drill only the keeper, finishing only outfielders, team drills anyone but
 * the keeper */
static bool slot_ok(int drill, int k) { return drill == WP_DRILL_KEEPER ? k == 0 : k > 0; }

static void players_text(const WpTrainUi *u, char *buf, size_t cap) {
    uint16_t m = u->setup[u->drill].trainees;
    int n = 0, first = -1;
    for (int k = 0; k < WP_SQUAD_N; k++) if (m & (1u << k)) { n++; if (first < 0) first = k; }
    if (n == 0) snprintf(buf, cap, "nobody");
    else if (n == 1) snprintf(buf, cap, "%s", wp_squad_slot_name(first));
    else if (n == WP_SQUAD_N - 1 && !(m & 1)) snprintf(buf, cap, "Whole team (%d)", n);
    else snprintf(buf, cap, "%d players", n);
}

void wp_trui_start(WpTrainUi *u) {
    WpMatchConfig cfg = sim_config_7v7();
    wp_squad_apply(u->squad, &cfg, 0);
    u->session++;
    wp_train_begin(u->train, &u->setup[u->drill], &cfg, REPS[u->reps_i[u->drill]], 0x5EED0000ULL + u->session);
    u->secs = 0;
    u->screen = WP_TU_RUNNING;
    u->sel = 0;
    u->note[0] = 0;
}

void wp_trui_work(WpTrainUi *u, Uint64 budget_ns) {
    if (u->screen != WP_TU_RUNNING) return;
    Uint64 t0 = SDL_GetTicksNS();
    bool done = false;
    while (!done && SDL_GetTicksNS() - t0 < budget_ns) done = wp_train_run(u->train, 900);
    u->secs += (double)(SDL_GetTicksNS() - t0) * 1e-9;
    if (done) {
        wp_train_result(u->train, u->result);
        u->screen = WP_TU_RESULTS;
        u->sel = 0;
    }
}

static void save_result(WpTrainUi *u) {
    const WpTrain *t = u->train;
    for (int k = 0; k < WP_SQUAD_N; k++)
        if (t->d.trainees & (1u << k))
            for (int m = 0; m < t->n_tr; m++) u->squad->tend[k][t->tr[m]] = u->result[k][t->tr[m]];
    if (u->no_save) snprintf(u->note, sizeof u->note, "Kept for this session (capture mode: not written)");
    else if (wp_squad_save(u->squad)) snprintf(u->note, sizeof u->note, "Saved to your squad");
    else snprintf(u->note, sizeof u->note, "Couldn't write squad.cfg (kept for this session)");
}

static void squad_changed(WpTrainUi *u, const char *what) {
    if (!u->no_save && !wp_squad_save(u->squad)) snprintf(u->note, sizeof u->note, "Couldn't write squad.cfg");
    else snprintf(u->note, sizeof u->note, "%s", what);
}

static void change_setup(WpTrainUi *u, int row, int d) {
    WpDrill *dr = &u->setup[u->drill];
    switch (row) {
    case R_DRILL: u->drill = (u->drill + WP_DRILL_N + d) % WP_DRILL_N; break;
    case R_KNOB0: case R_KNOB1: {
        int k = row - R_KNOB0, n = wp_drill_knob_count(u->drill, k);
        if (n) dr->knob[k] = (uint8_t)((dr->knob[k] + n + d) % n);
        break;
    }
    case R_REPS: u->reps_i[u->drill] = (u->reps_i[u->drill] + NREPS + d) % NREPS; break;
    default: break;
    }
}

WpTuResult wp_trui_event(WpTrainUi *u, const SDL_Event *e) {
    if (e->type != SDL_EVENT_KEY_DOWN || e->key.repeat) return WP_TU_NONE;
    SDL_Scancode sc = e->key.scancode;
    bool enter = sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER;
    int n = rows_of(u);
    if (u->screen == WP_TU_RUNNING) {                     /* Esc stops the session (nothing changes) */
        if (sc == SDL_SCANCODE_ESCAPE) { u->screen = WP_TU_SETUP; u->sel = R_START; snprintf(u->note, sizeof u->note, "Stopped - nothing changed"); return WP_TU_REDRAW; }
        return WP_TU_NONE;
    }
    if (sc == SDL_SCANCODE_UP)   { u->sel = (u->sel + n - 1) % n; return WP_TU_REDRAW; }
    if (sc == SDL_SCANCODE_DOWN) { u->sel = (u->sel + 1) % n; return WP_TU_REDRAW; }
    if (sc == SDL_SCANCODE_ESCAPE) {
        switch (u->screen) {
        case WP_TU_SETUP: return WP_TU_BACK;
        case WP_TU_PLAYERS: u->screen = WP_TU_SETUP; u->sel = R_PLAYERS; break;
        case WP_TU_RESULTS: u->screen = WP_TU_SETUP; u->sel = R_START; snprintf(u->note, sizeof u->note, "Discarded"); break;
        case WP_TU_SQUAD: u->screen = WP_TU_SETUP; u->sel = R_SQUAD; break;
        case WP_TU_PLAYER: u->screen = WP_TU_SQUAD; u->sel = u->player; break;
        default: break;
        }
        return WP_TU_REDRAW;
    }
    bool left = sc == SDL_SCANCODE_LEFT, right = sc == SDL_SCANCODE_RIGHT;
    if (!enter && !left && !right) return WP_TU_NONE;
    int d = left ? -1 : 1;
    u->note[0] = 0;
    switch (u->screen) {
    case WP_TU_SETUP:
        if (u->sel == R_DRILL || u->sel == R_KNOB0 || u->sel == R_KNOB1 || u->sel == R_REPS) { change_setup(u, u->sel, d); break; }
        if (!enter) break;
        if (u->sel == R_PLAYERS) { u->screen = WP_TU_PLAYERS; u->sel = 0; }
        else if (u->sel == R_START) {
            if (!u->setup[u->drill].trainees) snprintf(u->note, sizeof u->note, "Pick at least one player");
            else wp_trui_start(u);
        }
        else if (u->sel == R_SQUAD) { u->screen = WP_TU_SQUAD; u->sel = 0; }
        else if (u->sel == R_BACK) return WP_TU_BACK;
        break;
    case WP_TU_PLAYERS:
        if (!enter) break;
        if (u->sel == WP_SQUAD_N) { u->screen = WP_TU_SETUP; u->sel = R_PLAYERS; break; }
        if (!slot_ok(u->drill, u->sel)) {
            snprintf(u->note, sizeof u->note, u->drill == WP_DRILL_KEEPER ? "The keeper drill trains the keeper" : "Outfield players only");
            break;
        }
        u->setup[u->drill].trainees ^= (uint16_t)(1u << u->sel);
        break;
    case WP_TU_RESULTS:
        if (!enter) break;
        if (u->sel == 0) { save_result(u); u->screen = WP_TU_SETUP; u->sel = R_START; }
        else if (u->sel == 1) wp_trui_start(u);
        else { u->screen = WP_TU_SETUP; u->sel = R_START; snprintf(u->note, sizeof u->note, "Discarded"); }
        break;
    case WP_TU_SQUAD:
        if (!enter) break;
        if (u->sel < WP_SQUAD_N) { u->player = u->sel; u->screen = WP_TU_PLAYER; u->sel = rows_of(u) - 1; }
        else if (u->sel == WP_SQUAD_N) { for (int k = 0; k < WP_SQUAD_N; k++) wp_squad_reset(u->squad, k, -1); squad_changed(u, "Everyone back to instinct"); }
        else { u->screen = WP_TU_SETUP; u->sel = R_SQUAD; }
        break;
    case WP_TU_PLAYER: {
        int rw[P_N];
        player_rows(u, rw);
        int act = rw[u->sel];
        if (act == P_STYLE) {        /* the keeper's preset: Line - Balanced - Sweeper - Commander */
            static const int ORDER[WP_GK_PRESET_N] = {WP_GK_LINE, WP_GK_BALANCED, WP_GK_SWEEPER, WP_GK_COMMANDER};
            int cur = sim_gk_preset_match(u->squad->tend[0]), k = 1;
            for (int o = 0; o < WP_GK_PRESET_N; o++) if (ORDER[o] == cur) k = o;
            if (cur < 0) k = d > 0 ? WP_GK_PRESET_N - 1 : 0;   /* custom: the first step lands on an end */
            uint8_t b[WP_TEND_GK_N];
            sim_gk_preset_bytes(ORDER[(k + WP_GK_PRESET_N + d) % WP_GK_PRESET_N], b);
            memcpy(u->squad->tend[0], b, WP_TEND_GK_N);
            squad_changed(u, "Keeper style set (drills train on from here)");
            break;
        }
        if (!enter) break;
        if (act < WP_TG_N) {
            wp_squad_reset(u->squad, u->player, act);
            char what[80];
            snprintf(what, sizeof what, "%s: %s back to instinct", wp_squad_slot_name(u->player), wp_tend_group_name(act));
            squad_changed(u, what);
        } else if (act == P_RESET_ALL) {
            wp_squad_reset(u->squad, u->player, -1);
            squad_changed(u, "Back to instinct");
        } else if (act == P_BACK) { u->screen = WP_TU_SQUAD; u->sel = u->player; }
        break;
    }
    default: break;
    }
    return WP_TU_REDRAW;
}

/* ---------------- drawing ---------------- */
static void rect(SDL_Renderer *r, float x, float y, float w, float h, SDL_FColor c) {
    SDL_SetRenderDrawColorFloat(r, c.r, c.g, c.b, c.a);
    SDL_FRect q = {x, y, w, h};
    SDL_RenderFillRect(r, &q);
}

/* word-wrap s into lines of at most `cols` characters; draws them, returns the y after */
static float wrap(SDL_Renderer *r, float x, float y, float sc, float lh, int cols, const char *s, Uint8 cr, Uint8 cg, Uint8 cb) {
    char line[256];
    const char *p = s;
    while (*p) {
        int n = (int)strlen(p);
        if (n > cols) { n = cols; while (n > 0 && p[n] != ' ') n--; if (n == 0) n = cols; }
        if (n > (int)sizeof line - 1) n = (int)sizeof line - 1;
        memcpy(line, p, (size_t)n); line[n] = 0;
        wp_menu_text(r, x, y, sc, line, cr, cg, cb);
        y += lh;
        p += n;
        while (*p == ' ') p++;
    }
    return y;
}

/* one player's style in a few words: the keeper's preset, else his biggest trained tendencies */
static void style_text(const WpSquad *q, int k, char *buf, size_t cap) {
    if (k == 0) {
        int pr = sim_gk_preset_match(q->tend[0]);
        if (pr >= 0) { snprintf(buf, cap, "Keeper style: %s", wp_gk_style_name(pr)); return; }
    }
    int used[WP_TEND_N] = {0}, n = 0;
    size_t len = (size_t)snprintf(buf, cap, k == 0 ? "Custom:" : "");
    for (int pick = 0; pick < 3; pick++) {
        int best = -1, bd = 0;
        for (int w = 0; w < WP_TEND_N; w++) {
            int dv = q->tend[k][w] > 50 ? q->tend[k][w] - 50 : 50 - q->tend[k][w];
            if (!used[w] && dv > bd) { best = w; bd = dv; }
        }
        if (best < 0) break;
        used[best] = 1;
        if (len < cap) len += (size_t)snprintf(buf + len, cap - len, "%s%s %d", n ? ", " : (k == 0 ? " " : ""), sim_tend_name(best), q->tend[k][best]);
        n++;
    }
    if (!n) snprintf(buf, cap, "%sinstinct", k == 0 ? "Keeper style: " : "");
}

/* a 0..100 bar with the old value (hollow) and the new one (solid) */
static void tend_bar(SDL_Renderer *r, float x, float y, float w, float h, int before, int after) {
    rect(r, x, y, w, h, (SDL_FColor){0.15f, 0.2f, 0.16f, 1});
    rect(r, x + w * 0.5f - 1, y - 2, 2, h + 4, (SDL_FColor){0.5f, 0.55f, 0.5f, 1});   /* instinct (50) */
    float a = x + w * (float)after / 100.0f, b = x + w * (float)before / 100.0f;
    rect(r, fminf(a, b), y + h * 0.35f, fabsf(a - b), h * 0.3f, (SDL_FColor){0.95f, 0.85f, 0.35f, 0.7f});
    rect(r, b - 3, y - 1, 6, h + 2, (SDL_FColor){0.6f, 0.6f, 0.6f, 1});
    rect(r, a - 4, y - 3, 8, h + 6, (SDL_FColor){1.0f, 0.9f, 0.3f, 1});
}

void wp_trui_draw(const WpTrainUi *u, SDL_Renderer *r, int w, int h) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    float W = (float)w, H = (float)h;
    wp_title_backdrop(r, W, H);
    float sc = W >= 1100.0f ? 2.0f : 1.0f, lh = 14.0f * sc, sm = sc * 0.75f, slh = 11.0f * sc;
    const char *head = u->screen == WP_TU_RESULTS ? "WHAT CHANGED" : u->screen == WP_TU_SQUAD ? "YOUR SQUAD"
                     : u->screen == WP_TU_PLAYER ? wp_squad_slot_name(u->player) : u->screen == WP_TU_RUNNING ? "TRAINING..."
                     : u->screen == WP_TU_PLAYERS ? "WHO TRAINS" : "TRAINING";
    float hs = sc * 1.5f;
    wp_menu_text(r, (W - 8.0f * (float)strlen(head) * hs) * 0.5f, H * 0.05f, hs, head, 245, 232, 120);
    float pw = fminf(W - 40.0f, 1180.0f), px = (W - pw) * 0.5f, py = H * 0.05f + 8.0f * hs + lh, ph = H - py - lh * 2.5f;
    rect(r, px, py, pw, ph, (SDL_FColor){0.02f, 0.05f, 0.03f, 0.78f});
    float x = px + lh, y = py + lh * 0.7f;
    int cols = (int)((pw - 2 * lh) / (8.0f * sm));
    char buf[256], txt[200];
    const WpDrill *dr = &u->setup[u->drill];

    if (u->screen == WP_TU_RUNNING) {
        const WpTrain *t = u->train;
        snprintf(buf, sizeof buf, "%s  -  %s: %s  -  %s: %s", wp_drill_name(t->d.drill), wp_drill_knob_name(t->d.drill, 0),
                 wp_drill_knob_option(t->d.drill, 0, t->d.knob[0]), wp_drill_knob_name(t->d.drill, 1),
                 wp_drill_knob_option(t->d.drill, 1, t->d.knob[1]));
        y = wrap(r, x, y, sm, slh, cols, buf, 200, 210, 200) + lh;
        int pr = wp_train_progress(t);
        float bw = pw - 2 * lh;
        rect(r, x, y, bw, lh, (SDL_FColor){0.12f, 0.16f, 0.13f, 1});
        rect(r, x, y, bw * (float)pr / 1000.0f, lh, (SDL_FColor){0.35f, 0.75f, 0.4f, 1});
        y += lh * 2;
        if (t->stage == WP_TRS_TRAIN) snprintf(buf, sizeof buf, "Rep %d of %d: each scene played twice, a little more and a little less of one habit", t->rep + 1, t->reps);
        else snprintf(buf, sizeof buf, "Checking: %d fresh scenes with the old habits, then the new ones", t->n_eval);
        y = wrap(r, x, y, sm, slh, cols, buf, 220, 225, 210) + slh;
        snprintf(buf, sizeof buf, "%.1f s   (Esc: stop - nothing changes)", u->secs);
        wp_menu_text(r, x, y, sm, buf, 140, 160, 140);
        return;
    }
    if (u->screen == WP_TU_RESULTS) {
        const WpTrain *t = u->train;
        int k0 = 0;
        for (int k = 0; k < WP_SQUAD_N; k++) if (t->d.trainees & (1u << k)) { k0 = k; break; }
        char who[40];
        int nt = 0;
        for (int k = 0; k < WP_SQUAD_N; k++) nt += (t->d.trainees >> k) & 1;
        if (nt > 1) snprintf(who, sizeof who, "%d players (shown: %s)", nt, wp_squad_slot_name(k0));
        else snprintf(who, sizeof who, "%s", wp_squad_slot_name(k0));
        snprintf(buf, sizeof buf, "%s, %d reps (%.1f s) - %s: %s, %s: %s - %s", wp_drill_name(t->d.drill), t->reps, u->secs,
                 wp_drill_knob_name(t->d.drill, 0), wp_drill_knob_option(t->d.drill, 0, t->d.knob[0]),
                 wp_drill_knob_name(t->d.drill, 1), wp_drill_knob_option(t->d.drill, 1, t->d.knob[1]), who);
        y = wrap(r, x, y, sm, slh, cols, buf, 170, 200, 170) + slh * 0.5f;
        for (int m = 0; m < t->n_tr; m++) {
            const WpTrainTend *rs = &t->res[m];
            int b = rs->before, a = u->result[k0][rs->which];
            snprintf(buf, sizeof buf, "%-13s %3d -> %3d", sim_tend_name(rs->which), b, a);
            wp_menu_text(r, x, y, sm, buf, 240, 236, 220);
            tend_bar(r, x + 8.0f * sm * 25, y, pw * 0.35f, 8.0f * sm, b, a);
            y += slh * 1.1f;
            y = wrap(r, x + 8.0f * sm * 2, y, sm, slh, cols - 2, rs->why, 175, 185, 175) + slh * 0.35f;
        }
        /* the check: outcome counts before -> after */
        size_t len = (size_t)snprintf(buf, sizeof buf, "Check on %d fresh scenes, old -> new habits:", t->n_eval);
        for (int o = 0; o < WP_DO_N && len < sizeof buf; o++)
            if (t->out_before[o] || t->out_after[o])
                len += (size_t)snprintf(buf + len, sizeof buf - len, "  %s %d -> %d;", wp_drill_outcome_name(o), t->out_before[o], t->out_after[o]);
        y = wrap(r, x, y + slh * 0.3f, sm, slh, cols, buf, 150, 210, 230) + slh * 0.5f;
        static const char *const ACT[3] = {"Save to squad", "Train again (same setup)", "Discard"};
        for (int i = 0; i < 3; i++, y += lh * 1.1f) {
            snprintf(buf, sizeof buf, "%s %s", u->sel == i ? ">" : " ", ACT[i]);
            wp_menu_text(r, x, y, sc, buf, u->sel == i ? 255 : 185, u->sel == i ? 225 : 190, u->sel == i ? 90 : 185);
        }
        return;
    }
    if (u->screen == WP_TU_SETUP) {
        for (int i = 0; i < R_SETUP_N; i++, y += lh * 1.25f) {
            switch (i) {
            case R_DRILL: snprintf(txt, sizeof txt, "Drill: < %s >", wp_drill_name(u->drill)); break;
            case R_KNOB0: case R_KNOB1:
                snprintf(txt, sizeof txt, "%s: < %s >", wp_drill_knob_name(u->drill, i - R_KNOB0),
                         wp_drill_knob_option(u->drill, i - R_KNOB0, dr->knob[i - R_KNOB0])); break;
            case R_PLAYERS: { char p[48]; players_text(u, p, sizeof p); snprintf(txt, sizeof txt, "Players: %s  (Enter: choose)", p); break; }
            case R_REPS: snprintf(txt, sizeof txt, "Intensity: < %d reps >", REPS[u->reps_i[u->drill]]); break;
            case R_START: snprintf(txt, sizeof txt, "Start training"); break;
            case R_SQUAD: snprintf(txt, sizeof txt, "Your squad"); break;
            default: snprintf(txt, sizeof txt, "Back"); break;
            }
            snprintf(buf, sizeof buf, "%s %s", u->sel == i ? ">" : " ", txt);
            wp_menu_text(r, x, y, sc, buf, u->sel == i ? 255 : 185, u->sel == i ? 225 : 190, u->sel == i ? 90 : 185);
        }
        /* what it trains, and where the first trainee is now */
        uint8_t tr[WP_TEND_N];
        int n = drill_trained(dr, tr), k0 = -1;
        for (int k = 0; k < WP_SQUAD_N; k++) if (dr->trainees & (1u << k)) { k0 = k; break; }
        size_t len = (size_t)snprintf(buf, sizeof buf, "Trains:");
        for (int m = 0; m < n && len < sizeof buf; m++) len += (size_t)snprintf(buf + len, sizeof buf - len, " %s", sim_tend_name(tr[m]));
        if (k0 >= 0) {
            len = (size_t)snprintf(buf, sizeof buf, "Trains (%s now):", wp_squad_slot_name(k0));
            for (int m = 0; m < n && len < sizeof buf; m++)
                len += (size_t)snprintf(buf + len, sizeof buf - len, " %s %d%s", sim_tend_name(tr[m]), u->squad->tend[k0][tr[m]], m + 1 < n ? "," : "");
        }
        y = wrap(r, x, y + slh * 0.2f, sm, slh, cols, buf, 150, 210, 230);
        wrap(r, x, y, sm, slh, cols, "Each rep plays a scene twice - with a little more and a little less of one habit - and moves "
             "the habit toward whichever did better. Stats never change.", 130, 150, 130);
    } else if (u->screen == WP_TU_PLAYERS) {
        for (int k = 0; k <= WP_SQUAD_N; k++, y += lh * 1.2f) {
            if (k == WP_SQUAD_N) snprintf(txt, sizeof txt, "Done");
            else {
                char st[96];
                style_text(u->squad, k, st, sizeof st);
                snprintf(txt, sizeof txt, "[%c] %-8s %s", (dr->trainees >> k) & 1 ? 'x' : ' ', wp_squad_slot_name(k), st);
            }
            bool ok = k == WP_SQUAD_N || slot_ok(u->drill, k);
            snprintf(buf, sizeof buf, "%s %s", u->sel == k ? ">" : " ", txt);
            wp_menu_text(r, x, y, sc, buf, u->sel == k ? 255 : ok ? 185 : 95, u->sel == k ? 225 : ok ? 190 : 100, u->sel == k ? 90 : ok ? 185 : 95);
        }
    } else if (u->screen == WP_TU_SQUAD) {
        for (int k = 0; k < WP_SQUAD_N + 2; k++, y += lh * 1.2f) {
            if (k < WP_SQUAD_N) {
                char st[96];
                style_text(u->squad, k, st, sizeof st);
                snprintf(txt, sizeof txt, "%-8s %s", wp_squad_slot_name(k), st);
            } else snprintf(txt, sizeof txt, "%s", k == WP_SQUAD_N ? "Reset whole squad to instinct" : "Back");
            snprintf(buf, sizeof buf, "%s %s", u->sel == k ? ">" : " ", txt);
            wp_menu_text(r, x, y, sc, buf, u->sel == k ? 255 : 185, u->sel == k ? 225 : 190, u->sel == k ? 90 : 185);
        }
    } else if (u->screen == WP_TU_PLAYER) {
        const uint8_t *st = u->squad->stats[u->player], *td = u->squad->tend[u->player];
        snprintf(buf, sizeof buf, "Stats (never trained): PAC %d  CTL %d  PAS %d  SHO %d  TCK %d  STA %d  KEEP %d", st[0], st[1],
                 st[2], st[3], st[4], st[5], st[6]);
        y = wrap(r, x, y, sm, slh, cols, buf, 170, 200, 170) + slh * 0.3f;
        for (int g = 0; g < WP_TG_N; g++) {
            if ((g == WP_TG_KEEPER) != (u->player == 0)) continue;   /* the keeper's bytes for the keeper only */
            size_t len = (size_t)snprintf(buf, sizeof buf, "%-10s", wp_tend_group_name(g));
            for (int w2 = 0; w2 < WP_TEND_N && len < sizeof buf; w2++)
                if (sim_tend_group(w2) == g) len += (size_t)snprintf(buf + len, sizeof buf - len, "  %s %d", sim_tend_name(w2), td[w2]);
            y = wrap(r, x, y, sm, slh, cols, buf, 230, 230, 215);
        }
        y += slh * 0.4f;
        int rw[P_N], nr = player_rows(u, rw);
        for (int i = 0; i < nr; i++) {
            int act = rw[i];
            if (act < WP_TG_N) snprintf(txt, sizeof txt, "Reset %s to instinct", wp_tend_group_name(act));
            else if (act == P_RESET_ALL) snprintf(txt, sizeof txt, "Reset everything to instinct");
            else if (act == P_STYLE) snprintf(txt, sizeof txt, "Keeper style: < %s >", wp_gk_style_name(sim_gk_preset_match(td)));
            else snprintf(txt, sizeof txt, "Back");
            snprintf(buf, sizeof buf, "%s %s", u->sel == i ? ">" : " ", txt);
            wp_menu_text(r, x, y, sc, buf, u->sel == i ? 255 : 185, u->sel == i ? 225 : 190, u->sel == i ? 90 : 185);
            y += lh * 1.15f;
        }
    }
    if (u->note[0]) wp_menu_text(r, x, py + ph - lh * 1.2f, sm, u->note, 120, 220, 140);
    const char *help = "Up/Down choose   Left/Right change   Enter select   Esc back";
    wp_menu_text(r, (W - 8.0f * (float)strlen(help) * sm) * 0.5f, py + ph + lh * 0.6f, sm, help, 120, 140, 120);
}
