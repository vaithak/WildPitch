/* style.c - per-player tendencies (CP0.7 D-059; outfield groups CP1.0 D-065): the table, the keeper presets, saved squads
 * (tend_init), and the one mapping from a byte to the parameter a decision reads. A byte only moves a threshold in a utility (keeper_ai.c); it never touches speed, reach
 * or reactions (PACE / KEEPING stats: EA FC 25's "Rush Out" lesson). Bytes are 0..100, 50 = Balanced, stored in
 * SimState.tend as offsets from 50 so a zeroed state is Balanced and carries nothing in the hash.
 * Each parameter maps piecewise-linearly through its values at 0, 50 and 100 (tuning.h T_GKS_*); distances are
 * fractions of the pitch length, so the 5v5 and regression pitches scale with it. */
#include <string.h>
#include "sim/sim_internal.h"

/* depth, sweep, range, claim, punch, rush (reports/Goalkeeper sweeping and claiming.md, "presets") */
static const uint8_t PRESET[WP_GK_PRESET_N][WP_TEND_GK_N] = {
    [WP_GK_BALANCED]  = {50, 50, 50, 50, 50, 50},
    [WP_GK_LINE]      = {15, 15, 15, 15, 15, 15},   /* stays home: shallow, rarely sweeps, claims little, punches */
    [WP_GK_SWEEPER]   = {85, 85, 85, 55, 50, 85},   /* high line, sweeps far, rushes; claims like Balanced */
    [WP_GK_COMMANDER] = {50, 50, 50, 90, 50, 50},   /* owns his box in the air; otherwise Balanced */
};

void sim_gk_preset_bytes(int preset, uint8_t out[WP_TEND_GK_N]) {
    if (preset < 0 || preset >= WP_GK_PRESET_N) preset = WP_GK_BALANCED;
    memcpy(out, PRESET[preset], WP_TEND_GK_N);
}

int sim_gk_preset_match(const uint8_t bytes[WP_TEND_GK_N]) {
    for (int pr = 0; pr < WP_GK_PRESET_N; pr++)
        if (!memcmp(bytes, PRESET[pr], WP_TEND_GK_N)) return pr;
    return -1;
}

static int clamp_byte(int b) { return b < 0 ? 0 : b > 100 ? 100 : b; }

void tend_init(SimState *s, const WpMatchConfig *cfg) {
    memset(s->tend, 0, sizeof s->tend);
    for (int t = 0; t < 2; t++) {
        int k = t * s->n_per_side, pr = cfg->gk_style[t] < WP_GK_PRESET_N ? cfg->gk_style[t] : WP_GK_BALANCED;
        for (int w = 0; w < WP_TEND_GK_N; w++) s->tend[k][w] = (int8_t)((int)PRESET[pr][w] - 50);
    }
    if (s->stats_mode == WP_STATS_MIRRORED)              /* fairness runs: team 1 = team 0, slot by slot */
        memcpy(s->tend[s->n_per_side], s->tend[0], (size_t)s->n_per_side * WP_TEND_N);
    for (int t = 0; t < 2; t++) {                         /* a saved squad (CP1.0): last, so it wins */
        if (!cfg->squad_on[t]) continue;
        for (int k = 0; k < s->n_per_side; k++)
            for (int w = 0; w < WP_TEND_N; w++)
                s->tend[t * s->n_per_side + k][w] = (int8_t)(clamp_byte(cfg->squad_tend[t][k][w]) - 50);
    }
}

void sim_set_tend(SimState *s, int i, int which, int byte) {
    if (i < 0 || i >= WP_MAX_PLAYERS || which < 0 || which >= WP_TEND_N) return;
    s->tend[i][which] = (int8_t)(clamp_byte(byte) - 50);
}

int sim_tend(const SimState *s, int i, int which) { return 50 + s->tend[i][which]; }

int tend_any_outfield(const SimState *s, int i) {
    int any = 0;
    for (int w = WP_TEND_GK_N; w < WP_TEND_N; w++) any |= s->tend[i][w];
    return any != 0;
}

int sim_gk_preset_of(const SimState *s, int i) {
    uint8_t b[WP_TEND_GK_N];
    for (int w = 0; w < WP_TEND_GK_N; w++) b[w] = (uint8_t)sim_tend(s, i, w);
    return sim_gk_preset_match(b);
}

int sim_tend_group(int which) {
    if (which < WP_TEND_GK_N) return WP_TG_KEEPER;
    if (which <= WP_TEND_PLACE) return WP_TG_FINISHING;
    if (which <= WP_TEND_PRESS_BITE) return WP_TG_PRESSING;
    return WP_TG_PASSING;
}

const char *sim_tend_name(int which) {
    static const char *const N[WP_TEND_N] = {
        "Depth", "Sweeping", "Sweep range", "Claiming", "Punching", "Rushing",
        "Shooting", "Placement", "Press height", "Press bite", "Pass risk", "Support width",
    };
    return which >= 0 && which < WP_TEND_N ? N[which] : "?";
}

typedef struct { uint8_t byte, scaled; fx v[3]; } GkParam;
static const GkParam PARAM[TDP_N] = {
    [GKP_DEPTH_K]   = {WP_TEND_DEPTH, 0, T_GKS_DEPTH_K},
    [GKP_DEPTH_MAX] = {WP_TEND_DEPTH, 1, T_GKS_DEPTH_MAX},
    [GKP_CHIP_CAP]  = {WP_TEND_DEPTH, 1, T_GKS_CHIP_CAP},
    [GKP_SWEEP_M]   = {WP_TEND_SWEEP, 0, T_GKS_SWEEP_M},
    [GKP_SWEEP_R]   = {WP_TEND_RANGE, 1, T_GKS_SWEEP_R},
    [GKP_CLAIM_M]   = {WP_TEND_CLAIM, 0, T_GKS_CLAIM_M},
    [GKP_CLAIM_R]   = {WP_TEND_CLAIM, 1, T_GKS_CLAIM_R},
    [GKP_CLAIM_SIX] = {WP_TEND_CLAIM, 0, T_GKS_CLAIM_SIX},
    [GKP_PUNCH_D]   = {WP_TEND_PUNCH, 0, T_GKS_PUNCH_D},
    [GKP_SET_D]     = {WP_TEND_RUSH,  1, T_GKS_SET_D},
    [GKP_RUSH_M]    = {WP_TEND_RUSH,  0, T_GKS_RUSH_M},
    [TDP_SHOOT_K]      = {WP_TEND_SHOOT,        0, T_TDS_SHOOT_K},
    [TDP_PLACE_AIM]    = {WP_TEND_PLACE,        0, T_TDS_PLACE_AIM},
    [TDP_PLACE_POWER]  = {WP_TEND_PLACE,        0, T_TDS_PLACE_POWER},
    [TDP_PLACE_ERR]    = {WP_TEND_PLACE,        0, T_TDS_PLACE_ERR},
    [TDP_PRESS_LINE]   = {WP_TEND_PRESS_HEIGHT, 1, T_TDS_PRESS_LINE},
    [TDP_PRESS_JOIN]   = {WP_TEND_PRESS_HEIGHT, 1, T_TDS_PRESS_JOIN},
    [TDP_PRESS_GAP]    = {WP_TEND_PRESS_BITE,   0, T_TDS_PRESS_GAP},
    [TDP_PRESS_TACKLE] = {WP_TEND_PRESS_BITE,   0, T_TDS_PRESS_TACKLE},
    [TDP_CPRESS_T]     = {WP_TEND_PRESS_BITE,   0, T_TDS_CPRESS_T},
    [TDP_BLOCK_SHIFT]  = {WP_TEND_PRESS_HEIGHT, 1, T_TDS_BLOCK_SHIFT},
    [TDP_MARK_GAP]     = {WP_TEND_PRESS_BITE,   0, T_TDS_MARK_GAP},
    [TDP_RISK_FWD]     = {WP_TEND_PASS_RISK,    0, T_TDS_RISK_FWD},
    [TDP_RISK_LANE]    = {WP_TEND_PASS_RISK,    0, T_TDS_RISK_LANE},
    [TDP_RISK_THROUGH] = {WP_TEND_PASS_RISK,    0, T_TDS_RISK_THROUGH},
    [TDP_SUP_RING]     = {WP_TEND_SUPPORT,      0, T_TDS_SUP_RING},
    [TDP_SUP_OPEN]     = {WP_TEND_SUPPORT,      0, T_TDS_SUP_OPEN},
};

fx gk_param_at(int which, int byte, fx pitch_len) {
    const GkParam *q = &PARAM[which];
    if (byte < 0) byte = 0;
    if (byte > 100) byte = 100;
    fx lo = byte <= 50 ? q->v[0] : q->v[1], hi = byte <= 50 ? q->v[1] : q->v[2];
    int u = byte <= 50 ? byte : byte - 50;                /* 0..50 along the segment */
    fx v = lo + (fx)(((int64_t)(hi - lo) * u) / 50);
    return q->scaled ? fx_mul(v, pitch_len) : v;
}

fx gk_param(const SimState *s, int i, int which) {
    return gk_param_at(which, sim_tend(s, i, PARAM[which].byte), s->pitch.length);
}
