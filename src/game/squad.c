/* squad.c - see squad.h. */
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "game/squad.h"
#include "train/train.h"      /* wp_squad_default */

static const char *const TEND_ID[WP_TEND_N] = {
    "depth", "sweeping", "sweep_range", "claiming", "punching", "rushing",
    "shooting", "placement", "press_height", "press_bite", "pass_risk", "support_width",
};
static const char *const STAT_ID[WP_STAT_N] = {"pace", "control", "passing", "shooting", "tackling", "stamina", "keeping"};
static const char *const SLOT_NAME[WP_SQUAD_N] = {"GK", "DEF L", "DEF R", "MID L", "MID C", "MID R", "STRIKER"};
static const char *const GROUP_NAME[WP_TG_N] = {"Keeper", "Finishing", "Pressing", "Passing"};
static const int FIVE_SLOT[5] = {0, 1, 2, 4, 6};       /* the 5v5 slots' 7v7 counterparts */

const char *wp_tend_id(int w) { return w >= 0 && w < WP_TEND_N ? TEND_ID[w] : "?"; }
bool wp_squad_keeper_set(const WpSquad *q) {
    for (int w = 0; w < WP_TEND_GK_N; w++) if (q->tend[0][w] != 50) return true;
    return false;
}

const char *wp_squad_slot_name(int k) { return k >= 0 && k < WP_SQUAD_N ? SLOT_NAME[k] : "?"; }
const char *wp_tend_group_name(int g) { return g >= 0 && g < WP_TG_N ? GROUP_NAME[g] : "?"; }

void wp_squad_defaults(WpSquad *q) {
    memset(q, 0, sizeof *q);
    wp_squad_default(q->stats, q->tend);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void wp_squad_from_text(WpSquad *q, const char *text) {
    const char *p = text;
    while (p && *p) {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        char line[160];
        if (n >= sizeof line) n = sizeof line - 1;
        memcpy(line, p, n); line[n] = 0;
        p = e ? e + 1 : NULL;
        int slot;
        char key[48], val[96];
        if (line[0] == '#' || sscanf(line, " p%d.%47[a-z_] = %95[^\n]", &slot, key, val) != 3) continue;
        if (slot < 1 || slot > WP_SQUAD_N) continue;
        int k = slot - 1;
        int iv;
        if (!strcmp(key, "stats")) {                     /* "pace control passing shooting tackling stamina keeping" */
            int v[WP_STAT_N];
            if (sscanf(val, "%d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]) == WP_STAT_N)
                for (int w = 0; w < WP_STAT_N; w++) q->stats[k][w] = (uint8_t)clampi(v[w], 1, 99);
            continue;
        }
        if (sscanf(val, "%d", &iv) != 1) continue;
        for (int w = 0; w < WP_TEND_N; w++)
            if (!strcmp(key, TEND_ID[w])) q->tend[k][w] = (uint8_t)clampi(iv, 0, 100);
    }
}

int wp_squad_to_text(const WpSquad *q, char *buf, int cap) {
    int n = snprintf(buf, (size_t)cap, "# WildPitch squad: your 7-a-side team. Stats = what a player can do (%s %s %s %s %s %s %s);\n"
                     "# tendencies 0..100 = how he chooses (50 = instinct). Drills change tendencies, never stats.\n"
                     "version = %d\n", STAT_ID[0], STAT_ID[1], STAT_ID[2], STAT_ID[3], STAT_ID[4], STAT_ID[5], STAT_ID[6],
                     WP_SQUAD_VERSION);
    for (int k = 0; k < WP_SQUAD_N && n > 0 && n < cap; k++) {
        const uint8_t *s = q->stats[k];
        n += snprintf(buf + n, (size_t)(cap - n), "\n# %s\np%d.stats = %d %d %d %d %d %d %d\n", SLOT_NAME[k], k + 1,
                      s[0], s[1], s[2], s[3], s[4], s[5], s[6]);
        for (int w = 0; w < WP_TEND_N && n < cap; w++) {
            if (k == 0 ? w >= WP_TEND_GK_N : w < WP_TEND_GK_N) continue;   /* keeper bytes for the keeper, outfield for the rest */
            n += snprintf(buf + n, (size_t)(cap - n), "p%d.%s = %d\n", k + 1, TEND_ID[w], q->tend[k][w]);
        }
    }
    return n;
}

static char *squad_file(void) {
    char *dir = SDL_GetPrefPath("WildPitch", "WildPitch");
    if (!dir) return NULL;
    size_t n = strlen(dir) + 16;
    char *f = (char *)SDL_malloc(n);
    if (f) snprintf(f, n, "%ssquad.cfg", dir);
    SDL_free(dir);
    return f;
}

bool wp_squad_load(WpSquad *q) {
    wp_squad_defaults(q);
    char *f = squad_file();
    if (!f) return false;
    size_t len = 0;
    char *text = (char *)SDL_LoadFile(f, &len);
    SDL_free(f);
    if (!text) return false;
    wp_squad_from_text(q, text);
    SDL_free(text);
    return true;
}

bool wp_squad_save(const WpSquad *q) {
    char *f = squad_file();
    if (!f) return false;
    static char buf[8192];
    int n = wp_squad_to_text(q, buf, (int)sizeof buf);
    bool ok = n > 0 && n < (int)sizeof buf && SDL_SaveFile(f, buf, (size_t)n);
    SDL_free(f);
    return ok;
}

void wp_squad_apply(const WpSquad *q, WpMatchConfig *cfg, int team) {
    int five = cfg->n_per_side == 5;
    cfg->squad_on[team] = 1;
    cfg->squad_stats_on[team] = (uint8_t)!five;
    memset(cfg->squad_tend[team], 50, sizeof cfg->squad_tend[team]);
    for (int k = 0; k < cfg->n_per_side && k < WP_SQUAD_N; k++) {
        int from = five ? FIVE_SLOT[k] : k;
        memcpy(cfg->squad_tend[team][k], q->tend[from], WP_TEND_N);
        memcpy(cfg->squad_stats[team][k], q->stats[from], WP_STAT_N);
    }
}

void wp_squad_reset(WpSquad *q, int slot, int group) {
    if (slot < 0 || slot >= WP_SQUAD_N) return;
    for (int w = 0; w < WP_TEND_N; w++)
        if (group < 0 || sim_tend_group(w) == group) q->tend[slot][w] = 50;
}

bool wp_squad_trained(const WpSquad *q, int slot) {
    for (int w = 0; w < WP_TEND_N; w++) if (q->tend[slot][w] != 50) return true;
    return false;
}

int wp_check_squad(void) {
    int bad = 0;
    static WpSquad a, b;
    static char buf[8192];
    wp_squad_defaults(&a);
    for (int k = 0; k < WP_SQUAD_N; k++) for (int w = 0; w < WP_TEND_N; w++) bad += a.tend[k][w] != 50;
    bad += a.stats[0][WP_STAT_KEEPING] < 60;                /* slot 0 is the keeper */
    /* round trip of a trained squad */
    a.tend[0][WP_TEND_CLAIM] = 77; a.tend[0][WP_TEND_DEPTH] = 12; a.tend[6][WP_TEND_SHOOT] = 91; a.tend[3][WP_TEND_PRESS_HEIGHT] = 0;
    a.stats[4][WP_STAT_PACE] = 71;
    wp_squad_to_text(&a, buf, (int)sizeof buf);
    wp_squad_defaults(&b);
    wp_squad_from_text(&b, buf);
    bad += memcmp(&a, &b, sizeof a) != 0;
    /* a file with missing, unknown and out-of-range keys, a newer version: known keys load, the rest stay default */
    wp_squad_defaults(&b);
    wp_squad_from_text(&b, "version = 9\np1.claiming = 150\np7.shooting = 20\np7.flair = 99\np9.depth = 1\nnonsense\n"
                           "p2.stats = 1 2 3\np3.stats = 120 50 50 50 50 50 0\n");
    bad += b.tend[0][WP_TEND_CLAIM] != 100 || b.tend[6][WP_TEND_SHOOT] != 20 || b.tend[0][WP_TEND_DEPTH] != 50;
    bad += b.stats[2][WP_STAT_PACE] != 99 || b.stats[2][WP_STAT_KEEPING] != 1;
    bad += memcmp(b.stats[1], a.stats[1], WP_STAT_N) != 0;  /* the short stats line was ignored */
    /* apply: 7v7 slot by slot; 5v5 picks GK, DEF, DEF, MID C, STRIKER (tendencies only) */
    WpMatchConfig c = sim_config_7v7();
    wp_squad_apply(&a, &c, 0);
    bad += !c.squad_on[0] || !c.squad_stats_on[0] || c.squad_tend[0][6][WP_TEND_SHOOT] != 91 || c.squad_on[1];
    c = sim_config_5v5();
    wp_squad_apply(&a, &c, 0);
    bad += c.squad_stats_on[0] || c.squad_tend[0][4][WP_TEND_SHOOT] != 91 || c.squad_tend[0][0][WP_TEND_CLAIM] != 77;
    /* reset by group, then everything */
    wp_squad_reset(&a, 0, WP_TG_PRESSING);
    bad += a.tend[0][WP_TEND_CLAIM] != 77;
    wp_squad_reset(&a, 0, WP_TG_KEEPER);
    bad += a.tend[0][WP_TEND_CLAIM] != 50 || wp_squad_trained(&a, 0);
    wp_squad_reset(&a, 6, -1);
    bad += wp_squad_trained(&a, 6) || !wp_squad_trained(&a, 3);
    printf("squad check: %s\n", bad ? "FAIL" : "ok");
    return bad ? 1 : 0;
}
