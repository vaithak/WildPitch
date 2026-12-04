/* hud.c - see hud.h. */
#include <stdio.h>
#include "game/hud.h"
#include "game/settings.h"   /* wp_gk_style_name */

void wp_hud_player(SDL_Renderer *r, const SimState *s, int seat, int w, int h) {
    int i = s->seat_player[seat];
    if (i < 0 || !s->stats_mode) return;
    const uint8_t *st = s->stats[i];
    char buf[96];
    if (s->players[i].role == WP_ROLE_KEEPER)
        snprintf(buf, sizeof buf, "KEEPER  %s  KEEP %2d  PAS %2d  PAC %2d  ENERGY", wp_gk_style_name(sim_gk_preset_of(s, i)),
                 st[WP_STAT_KEEPING], st[WP_STAT_PASSING], st[WP_STAT_PACE]);   /* style = tendency, stats = capability */
    else
        snprintf(buf, sizeof buf, "PAC %2d  CTL %2d  PAS %2d  SHO %2d  TCK %2d  STA %2d  ENERGY", st[WP_STAT_PACE],
                 st[WP_STAT_CONTROL], st[WP_STAT_PASSING], st[WP_STAT_SHOOTING], st[WP_STAT_TACKLING], st[WP_STAT_STAMINA]);
    float x = 12, y = (float)h - 36;
    {   /* trained tendencies (CP1.0): the outfielder's two biggest, a keeper's when his bytes match no preset */
        char tb[96];
        int n = 0, used[WP_TEND_N] = {0}, keeper = s->players[i].role == WP_ROLE_KEEPER;
        size_t len = (size_t)snprintf(tb, sizeof tb, "TRAINED:");
        for (int pick = 0; pick < 3; pick++) {
            int best = -1, bd = 4;
            for (int t = keeper ? 0 : WP_TEND_GK_N; t < (keeper ? WP_TEND_GK_N : WP_TEND_N); t++) {
                int v = sim_tend(s, i, t), dv = v > 50 ? v - 50 : 50 - v;
                if (!used[t] && dv > bd) { best = t; bd = dv; }
            }
            if (best < 0 || (keeper && sim_gk_preset_of(s, i) >= 0)) break;
            used[best] = 1;
            if (len < sizeof tb) len += (size_t)snprintf(tb + len, sizeof tb - len, "%s %s %d", n ? "," : "", sim_tend_name(best), sim_tend(s, i, best));
            n++;
        }
        if (n) {
            SDL_SetRenderDrawColor(r, 0, 0, 0, 120);
            SDL_FRect tbg = {x - 4, y - 22, (float)SDL_strlen(tb) * 8 + 8, 16};
            SDL_RenderFillRect(r, &tbg);
            SDL_SetRenderDrawColor(r, 255, 228, 120, 255);
            SDL_RenderDebugText(r, x, y - 18, tb);
        }
    }
    SDL_SetRenderDrawColor(r, 0, 0, 0, 120);
    SDL_FRect bg = {x - 4, y - 4, (float)SDL_strlen(buf) * 8 + 98, 16};
    SDL_RenderFillRect(r, &bg);
    SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
    SDL_RenderDebugText(r, x, y, buf);
    float e = (float)s->players[i].stamina / 65536.0f, bx = x + (float)SDL_strlen(buf) * 8 + 8, bw = 80;
    SDL_FRect frame = {bx, y, bw, 8}, fill = {bx + 1, y + 1, (bw - 2) * e, 6};
    SDL_SetRenderDrawColor(r, 30, 30, 34, 255);
    SDL_RenderFillRect(r, &frame);
    SDL_SetRenderDrawColor(r, (Uint8)(230 - 170 * e), (Uint8)(60 + 160 * e), 60, 255);   /* red -> green */
    SDL_RenderFillRect(r, &fill);
    (void)w;
}
