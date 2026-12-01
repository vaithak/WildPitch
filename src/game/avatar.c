/* avatar.c - procedural skeleton footballers. See avatar.h and DECISIONS D-009. */
#include "game/avatar_internal.h"
#include "sim/sim.h"

const WpAvatarStyle wp_avatar_styles[WP_AVATAR_STYLE_COUNT] = {
    {"Modern",      1.15f, 1.10f, 1.3f, 1},
    {"Arcade",      1.45f, 1.30f, 1.7f, 1},
    {"Retro pixel", 1.40f, 1.30f, 1.0f, 3},
};

/* ------------------------------------------------------------------ soft primitives */

SDL_Texture *wp_soft_disc_create(SDL_Renderer *r) {
    enum { N = 64 };
    static Uint32 px[N * N];
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            float dx = ((float)x + 0.5f) / (N / 2) - 1.0f, dy = ((float)y + 0.5f) / (N / 2) - 1.0f;
            float d = sqrtf(dx * dx + dy * dy);
            float a = (1.0f - d) / 0.09f;           /* ~9% edge falloff -> ~1 px at typical sizes */
            a = a < 0 ? 0 : (a > 1 ? 1 : a);
            Uint32 A = (Uint32)(a * 255.0f + 0.5f);
            px[y * N + x] = (A << 24) | 0x00FFFFFFu; /* RGBA32 on little-endian = ABGR word */
        }
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, N, N);
    if (!t) return NULL;
    SDL_UpdateTexture(t, NULL, px, N * 4);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
    return t;
}

void wp_soft_disc(SDL_Renderer *r, SDL_Texture *soft, float cx, float cy, float rx, float ry, SDL_FColor c) {
    SDL_Vertex v[4] = {
        {{cx - rx, cy - ry}, c, {0, 0}}, {{cx + rx, cy - ry}, c, {1, 0}},
        {{cx + rx, cy + ry}, c, {1, 1}}, {{cx - rx, cy + ry}, c, {0, 1}},
    };
    static const int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(r, soft, v, 4, idx, 6);
}

/* Capsule = soft quad along the segment (texture row v=0.5 gives a soft profile across the width) + 2 caps. */
void wp_soft_capsule(SDL_Renderer *r, SDL_Texture *soft, float ax, float ay, float ar,
                     float bx, float by, float br, SDL_FColor c) {
    float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy);
    if (len > 0.01f) {
        float nx = -dy / len, ny = dx / len;
        SDL_Vertex v[4] = {
            {{ax + nx * ar, ay + ny * ar}, c, {0, 0.5f}}, {{ax - nx * ar, ay - ny * ar}, c, {1, 0.5f}},
            {{bx - nx * br, by - ny * br}, c, {1, 0.5f}}, {{bx + nx * br, by + ny * br}, c, {0, 0.5f}},
        };
        static const int idx[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(r, soft, v, 4, idx, 6);
    }
    wp_soft_disc(r, soft, ax, ay, ar, ar, c);
    wp_soft_disc(r, soft, bx, by, br, br, c);
}

/* ------------------------------------------------------------------ appearance */

static uint64_t mix64(uint64_t z) {
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
static float hrand(uint64_t *h) { *h = mix64(*h + 0x9e3779b97f4a7c15ULL); return (float)(*h >> 40) / 16777216.0f; }
static SDL_FColor rgb(float r, float g, float b) { return (SDL_FColor){r, g, b, 1}; }

void wp_avatar_make_look(WpAvatarLook *L, uint64_t seed, int player_index, int team, bool keeper) {
    static const SDL_FColor skins[7] = {
        {0.98f, 0.84f, 0.72f, 1}, {0.93f, 0.76f, 0.62f, 1}, {0.84f, 0.64f, 0.48f, 1}, {0.72f, 0.52f, 0.37f, 1},
        {0.58f, 0.40f, 0.28f, 1}, {0.45f, 0.30f, 0.21f, 1}, {0.34f, 0.23f, 0.17f, 1},
    };
    static const SDL_FColor hairs[6] = {
        {0.08f, 0.07f, 0.07f, 1}, {0.22f, 0.14f, 0.09f, 1}, {0.42f, 0.27f, 0.15f, 1},
        {0.86f, 0.70f, 0.40f, 1}, {0.66f, 0.30f, 0.14f, 1}, {0.62f, 0.62f, 0.60f, 1},
    };
    uint64_t h = mix64(seed * 1315423911ULL + (uint64_t)player_index * 2654435761ULL + 17);
    L->skin = skins[(int)(hrand(&h) * 7) % 7];
    int hc = (int)(hrand(&h) * 6) % 6;
    if (hc == 5 && hrand(&h) < 0.7f) hc = 0;           /* grey hair is rare */
    L->hair = hairs[hc];
    L->hair_style = (uint8_t)((int)(hrand(&h) * 6) % 6);
    L->height = 1.68f + hrand(&h) * 0.24f;
    L->build = 0.92f + hrand(&h) * 0.18f;
    if (team == 0) {
        L->shirt = rgb(0.86f, 0.22f, 0.18f); L->shorts = rgb(0.96f, 0.96f, 0.94f); L->socks = rgb(0.86f, 0.22f, 0.18f);
    } else {
        L->shirt = rgb(0.18f, 0.40f, 0.86f); L->shorts = rgb(0.10f, 0.14f, 0.32f); L->socks = rgb(0.96f, 0.96f, 0.94f);
    }
    L->sleeve = L->shirt;
    L->boots = rgb(0.10f, 0.10f, 0.11f);
    L->gloves = L->skin;
    if (keeper) {
        L->shirt = team == 0 ? rgb(0.98f, 0.82f, 0.12f) : rgb(0.35f, 0.82f, 0.30f);
        L->sleeve = L->shirt;
        L->shorts = rgb(0.12f, 0.12f, 0.13f);
        L->socks = L->shirt;
        L->gloves = rgb(0.95f, 0.95f, 0.95f);
        L->height += 0.06f;
    }
}

/* ------------------------------------------------------------------ animation state */

static float wrap_pi(float a) {
    while (a > PI_F) a -= 2 * PI_F;
    while (a < -PI_F) a += 2 * PI_F;
    return a;
}

void wp_avatar_anim_update(WpAvatarAnim *a, float x, float y, float sim_facing, float speed, float dt) {
    if (!a->init) { a->init = true; a->last_x = x; a->last_y = y; a->facing = sim_facing; a->phase = 0; a->since_touch = 9; }
    a->since_touch += dt;
    float dx = x - a->last_x, dy = y - a->last_y, dist = sqrtf(dx * dx + dy * dy);
    if (dist > 3.0f) dist = 0;                         /* teleport (kickoff reset) */
    float cycle = 1.1f + 0.22f * speed;                /* metres per full stride cycle (2 steps) */
    float fwd = dx * cosf(a->facing) + dy * sinf(a->facing);
    if (fwd < -0.3f * dist) dist = -dist;              /* moving backwards (a keeper backpedalling): legs cycle back */
    a->phase = fmodf(a->phase + dist / cycle * 2 * PI_F + 2 * PI_F, 2 * PI_F);
    a->last_x = x; a->last_y = y;
    float diff = wrap_pi(sim_facing - a->facing), maxturn = 11.0f * dt;
    a->facing = wrap_pi(a->facing + (diff > maxturn ? maxturn : (diff < -maxturn ? -maxturn : diff)));
}

/* ------------------------------------------------------------------ skeleton */

/* keeper cradle: forearms forward under the ball the sim holds 0.25 m in front at waist height (z 1.0) */
#define CRADLE_SH  0.15f
#define CRADLE_ELB 1.05f
#define CRADLE_AB  (-0.12f)

/* lerp toward v by k (keyframe chaining: x = key(x, v1, k1); x = key(x, v2, k2) ...) */
static float key(float x, float v, float k) { return x + (v - x) * k; }

/* Strikes that start from the hands (D-012 timing: release on the sim's contact tick tc = kick_windup).
 * Fills the action pose `a` (pre-filled with the base pose) and returns its blend weight.
 *  - THROW, outfield (a throw-in): both arms whip forward over the head, feet stay planted.
 *  - THROW, keeper: overarm javelin/bowling action with the kick_foot-side arm, step in with the other foot.
 *  - ROLL, keeper: crouched underarm bowl along the grass, front knee bent.
 *  - PUNT, keeper: arms drop the ball forward, the leg swings up through it at knee/waist height (drop-kick).
 * Arm angles are world-frame (0 = down, pi = up, > pi = behind the head) and kept on the positive side so the
 * per-float blend in/out takes the short way round. */
static float from_hands_pose(const WpAvatarPose *P, Pose *a, float t) {
    float tc = P->kick_windup > 0.01f ? P->kick_windup : 0.1f;
    int arm = P->kick_foot ? 1 : 0, off = 1 - arm;          /* index 1 = right side */
    float cock = smooth01(t / fmaxf(tc * 0.45f, 0.03f));      /* draw back */
    float rel = smooth01((t - tc * 0.45f) / fmaxf(tc * 0.55f, 0.03f));   /* drive to the release */
    float fol = smooth01((t - tc) / 0.16f);                   /* follow-through */
    float w = smooth01(t / 0.04f) * (1 - smooth01((t - (tc + 0.16f)) / 0.12f));   /* out before the 26-tick action ends */
    if (P->kick_kind == WP_KICK_THROW && !P->keeper) {        /* throw-in */
        for (int s = 0; s < 2; s++) {
            float sh = 3.10f, el = 0.30f;
            sh = key(sh, 3.28f, cock); el = key(el, 0.70f, cock);   /* ball drops further behind the head */
            sh = key(sh, 2.35f, rel);  el = key(el, 0.15f, rel);    /* released just in front of the forehead */
            sh = key(sh, 1.25f, fol);  el = key(el, 0.25f, fol);
            a->sh[s] = sh; a->elb[s] = el; a->ab[s] = key(-0.20f, -0.08f, fol);
            a->hip[s] = 0.02f; a->leg_out[s] = 0.03f;               /* both feet stay on the ground */
            a->knee[s] = 0.06f + 0.22f * cock * (1 - fol) + 0.10f * fol;
        }
        a->lean = key(key(-0.12f, -0.26f, cock), 0.36f, rel * 0.6f + fol * 0.4f);
        a->nod = key(0.10f, -0.05f, rel);
        a->crouch = 0;
        return w;
    }
    if (P->kick_kind == WP_KICK_THROW) {                      /* keeper overarm throw */
        float sh = CRADLE_SH, el = CRADLE_ELB;
        sh = key(sh, 3.95f, cock); el = key(el, 0.85f, cock);       /* ball cocked behind the shoulder */
        sh = key(sh, 2.55f, rel);  el = key(el, 0.10f, rel);        /* arm straightens over the top */
        sh = key(sh, 0.85f, fol);  el = key(el, 0.30f, fol);        /* and comes down across the body */
        a->sh[arm] = sh; a->elb[arm] = el; a->ab[arm] = key(0.30f, 0.12f, rel);
        a->sh[off] = key(1.45f, 0.55f, fol); a->elb[off] = 0.25f; a->ab[off] = key(0.25f, 0.55f, fol);   /* aims */
        float step = smooth01(t / fmaxf(tc, 0.05f));
        a->hip[off] = key(0.10f, 0.48f, step); a->knee[off] = 0.30f; a->leg_out[off] = 0.06f;
        a->hip[arm] = key(0.0f, -0.38f, step); a->knee[arm] = 0.22f; a->leg_out[arm] = 0.08f;
        a->lean = key(key(0.04f, -0.16f, cock), 0.34f, rel * 0.5f + fol * 0.5f);
        a->crouch = 0.05f * step;
        return w;
    }
    if (P->kick_kind == WP_KICK_ROLL) {                       /* keeper underarm roll */
        float down = smooth01(t / fmaxf(tc * 0.6f, 0.05f));
        float sh = CRADLE_SH, el = CRADLE_ELB;
        sh = key(sh, -1.10f, cock); el = key(el, 0.10f, cock);      /* swings back past the hip */
        sh = key(sh, 0.12f, rel);                                   /* skims the grass in front of the front foot */
        sh = key(sh, 1.15f, fol);  el = key(el, 0.15f, fol);        /* and follows the ball out */
        a->sh[arm] = sh; a->elb[arm] = el; a->ab[arm] = 0.08f;
        a->sh[off] = key(CRADLE_SH, 0.45f, down); a->elb[off] = 0.45f; a->ab[off] = 0.55f;   /* hand toward the knee */
        a->hip[off] = key(0.10f, 1.30f, down); a->knee[off] = key(0.30f, 2.20f, down); a->leg_out[off] = 0.08f;
        a->hip[arm] = key(0.0f, -0.05f, down); a->knee[arm] = key(0.20f, 1.85f, down); a->leg_out[arm] = 0.10f;
        a->lean = key(0.10f, 0.95f, down) - 0.15f * fol;   /* low on the bent front knee, back knee near the grass */
        a->nod = 0.15f * down;
        return w;
    }
    /* punt: arms push the ball out and let it drop, kicking leg swings up through it, slight lean back */
    int kl = arm, sl = off;
    float back = smooth01(t / fmaxf(tc - 0.07f, 0.03f));
    float s1 = smooth01((t - (tc - 0.07f)) / 0.07f), s2 = smooth01((t - tc) / 0.12f);
    float hip = -0.55f * back;
    hip = key(hip, 1.15f, s1); hip = key(hip, 1.85f, s2);
    float knee = 0.2f + 1.1f * back;
    knee = key(knee, 0.20f, s1); knee = key(knee, 0.08f, s2);
    a->hip[kl] = hip; a->knee[kl] = knee; a->leg_out[kl] = 0.02f;
    a->hip[sl] = 0.10f; a->knee[sl] = key(0.30f, 0.12f, s2); a->leg_out[sl] = 0.06f;
    float drop = smooth01(t / fmaxf(tc * 0.6f, 0.03f));      /* hands push forward and part */
    for (int s = 0; s < 2; s++) {
        a->sh[s] = key(CRADLE_SH, 0.65f, drop); a->elb[s] = key(CRADLE_ELB, 0.30f, drop); a->ab[s] = key(CRADLE_AB, 0.15f, drop);
    }
    a->sh[sl] = key(a->sh[sl], 0.85f, s1); a->ab[sl] = key(a->ab[sl], 1.05f, s1);   /* balance arm out */
    a->sh[kl] = key(a->sh[kl], -0.35f, s1); a->ab[kl] = key(a->ab[kl], 0.55f, s1);
    a->lean = key(0.10f, -0.22f, s1);
    a->crouch = 0;
    return w;
}

/* Sliding tackle (sim: WP_ACT_SLIDE, 70 ticks; the right foot is live ~0.85 m ahead, low, ticks 4..28).
 * Fills the action pose `a` (pre-filled with the base pose) and returns its blend weight.
 *  - drop (0..4 ticks): hips go down, right leg shoots out along facing, left leg folds under.
 *  - slide (to ~0.5 s): on the left hip, pelvis ~0.2 m, right leg straight out with the foot just off the grass,
 *    left knee near the grass, torso leaning back, left hand down behind for support, right arm up for balance.
 *  - get up: sits up onto the left knee (right foot planted), then blends back to the stand by tick ~68.
 * No run cycle: the action weight is 1 throughout the slide. Heights come from the ground-contact pass in
 * solve() (the lowest foot point sits on the grass), so the leg angles here set how low the pelvis is. */
static float slide_pose(Pose *a, float t) {
    float d = smooth01(t / 0.067f);                       /* the drop: done by the first live tick */
    float up = smooth01((t - 0.50f) / 0.32f);             /* roll forward onto the knee */
    /* slide keyframe (right = lead, index 1; left = trailing, index 0) */
    float h1 = 1.37f, k1 = 0.02f, o1 = 0.03f;             /* straight out, foot ~0.1 m up, toes up */
    float h0 = 1.25f, k0 = 3.10f, o0 = 0.40f;             /* thigh forward-out, shin folded back under */
    float s0 = -0.50f, e0 = 0.10f, b0 = 0.30f;            /* left arm: hand on the grass behind */
    float s1 = 2.60f, e1 = 0.30f, b1 = 0.70f;             /* right arm: up and out */
    float lean = -0.62f, nod = 0.40f, roll = -0.22f;      /* ~35 deg back, eyes on the ball, on the left hip (roll < 0) */
    /* kneel keyframe: left knee down, right foot planted, sitting up and forward */
    h0 = key(h0, 0.00f, up); k0 = key(k0, 1.80f, up); o0 = key(o0, 0.08f, up);
    h1 = key(h1, 1.45f, up); k1 = key(k1, 1.45f, up); o1 = key(o1, 0.10f, up);
    s0 = key(s0, 0.35f, up); e0 = key(e0, 0.55f, up); b0 = key(b0, 0.30f, up);
    s1 = key(s1, 0.45f, up); e1 = key(e1, 0.60f, up); b1 = key(b1, 0.35f, up);
    lean = key(lean, 0.30f, up); nod = key(nod, 0.0f, up); roll = key(roll, 0.0f, up);
    a->hip[1] = key(a->hip[1], h1, d); a->knee[1] = key(a->knee[1], k1, d); a->leg_out[1] = key(a->leg_out[1], o1, d);
    a->hip[0] = key(a->hip[0], h0, d); a->knee[0] = key(a->knee[0], k0, d); a->leg_out[0] = key(a->leg_out[0], o0, d);
    a->sh[0] = key(a->sh[0], s0, d); a->elb[0] = key(a->elb[0], e0, d); a->ab[0] = key(a->ab[0], b0, d);
    a->sh[1] = key(a->sh[1], s1, d); a->elb[1] = key(a->elb[1], e1, d); a->ab[1] = key(a->ab[1], b1, d);
    a->lean = key(a->lean, lean, d); a->nod = key(a->nod, nod, d); a->roll = key(a->roll, roll, d);
    return 1.0f - smooth01((t - 0.80f) / 0.33f);          /* kneel -> stand, back to locomotion by ~1.13 s */
}

static void build_pose(const WpAvatarPose *P, Pose *o) {
    float amp = clampf(P->speed / 7.0f, 0, 1);
    float run = smooth01(P->speed / 1.2f);           /* 0 idle .. 1 moving */
    for (int s = 0; s < 2; s++) {
        float p = P->phase + (float)s * PI_F;
        o->hip[s] = run * (0.18f + 0.50f * amp) * sinf(p);
        o->knee[s] = 0.12f + run * (0.15f + (0.55f + 0.75f * amp) * fmaxf(0.0f, cosf(p)));
        o->leg_out[s] = 0.05f;
        o->sh[s] = -run * (0.25f + 0.55f * amp) * sinf(p);
        o->elb[s] = 0.25f + run * (0.45f + 0.75f * amp);
        o->ab[s] = 0.10f + 0.04f * (1 - run);
    }
    o->lean = 0.04f + 0.012f * sinf(P->time * 2.1f) * (1 - run) + run * (0.06f + 0.22f * amp);
    o->nod = 0; o->crouch = 0; o->roll = 0; o->shift_f = 0; o->shift_l = 0; o->rise = 0;

    if (P->keeper && P->action == WP_ACT_NONE && P->speed < 1.5f && !P->holding) {      /* ready stance */
        for (int s = 0; s < 2; s++) {
            o->hip[s] = 0.45f; o->knee[s] = 0.75f; o->leg_out[s] = 0.16f;
            o->sh[s] = 0.75f; o->elb[s] = 0.7f; o->ab[s] = 0.45f;
        }
        o->lean = 0.38f;
    }
    /* dribble touch: the leg that is swinging forward reaches out and flicks the ball */
    if (P->touch01 > 0 && P->action == WP_ACT_NONE) {
        float k = smooth01(P->touch01);
        for (int sl = 0; sl < 2; sl++)
            if (cosf(P->phase + (float)sl * PI_F) > 0) { o->hip[sl] += 0.35f * k; o->knee[sl] *= 1.0f - 0.6f * k; }
    }
    /* charging a shot/chip with the ball close: the hold IS the backswing (right leg by default) */
    if (P->action == WP_ACT_NONE && P->charge01 > 0) {
        float c = smooth01(P->charge01 * 1.6f);
        o->hip[1] += (-0.75f - o->hip[1]) * c;
        o->knee[1] += (1.25f - o->knee[1]) * c;
        o->ab[0] += (0.7f - o->ab[0]) * c;
        o->lean += (0.12f - o->lean) * c;
    }
    /* Ball in the hands (applied to the base pose, also during a kick's wind-up: the sim keeps the ball held
     * until release, so the throw/roll/punt blends in from here instead of popping to arms-down). */
    if (P->throwin_hold) {
        /* throw-in: both hands over and slightly behind the head (ball ~2.15 m, 0.08 m behind him), body upright
         * with a slight back arch, feet together and parallel. Legs only while standing (he may shuffle). */
        float still = 1.0f - run;
        for (int s = 0; s < 2; s++) {
            o->sh[s] = 3.10f; o->elb[s] = 0.30f; o->ab[s] = -0.20f;
            o->hip[s] += (0.0f - o->hip[s]) * still;
            o->knee[s] += (0.06f - o->knee[s]) * still;
            o->leg_out[s] += (0.01f - o->leg_out[s]) * still;
        }
        o->lean = -0.12f; o->nod = 0.10f;
    } else if (P->holding) {                              /* keeper: forearms up, cradling it at the waist */
        for (int s = 0; s < 2; s++) { o->sh[s] = CRADLE_SH; o->elb[s] = CRADLE_ELB; o->ab[s] = CRADLE_AB; }
    }
    if (P->stance && P->action == WP_ACT_NONE) {          /* an aerial contact stance (D-052) */
        Pose a = *o;
        float w = avatar_stance_pose(P, &a);
        float *dst = (float *)o;
        const float *src = (const float *)&a;
        for (size_t i = 0; i < sizeof(Pose) / sizeof(float); i++) dst[i] += (src[i] - dst[i]) * w;
        return;
    }
    if (P->action == WP_ACT_NONE) return;
    /* Action poses are computed separately and blended over the locomotion pose with a weight that ramps in
     * (~0.04 s) and out before the sim clears the action, so nothing pops. */
    Pose a = *o;
    float t = P->action_t, w = 0;
    switch (P->action) {
    case WP_ACT_KICK: {
        if (P->kick_kind == WP_KICK_THROW || P->kick_kind == WP_KICK_ROLL || P->kick_kind == WP_KICK_PUNT) {
            w = from_hands_pose(P, &a, t);               /* thrown / rolled / punted: no ground-pass leg swing */
            break;
        }
        /* keyframes relative to contact time tc: backswing -> contact (foot at the ball) -> follow-through.
         * Kicking leg = kick_foot (leg index 1 is the right leg). */
        float tc = P->kick_windup > 0.01f ? P->kick_windup : 0.1f;
        int kl = P->kick_foot ? 1 : 0, sl = 1 - kl;
        float pw = clampf(P->kick_power01, 0, 1);
        bool pass = P->kick_kind == WP_KICK_PASS, chip = P->kick_kind == WP_KICK_CHIP;
        float back_hip = pass ? -0.45f : -0.6f - 0.35f * pw, follow = pass ? 0.75f : (chip ? 0.85f : 1.0f + 0.7f * pw);
        float s1 = smooth01((t - (tc - 0.07f)) / 0.07f);           /* swing to contact */
        float s2 = smooth01((t - tc) / 0.10f);                       /* follow-through */
        float back = smooth01(t / fmaxf(tc - 0.07f, 0.03f));
        float hip = back_hip * back;
        hip += ((chip ? 0.48f : 0.42f) - hip) * s1;                   /* contact: foot reaches the ball */
        hip += (follow - hip) * s2;
        float knee = 0.2f + (pass ? 0.6f : 1.2f) * back;
        knee += ((chip ? 0.32f : 0.18f) - knee) * s1;
        knee += ((chip ? 0.35f : 0.12f) - knee) * s2;
        a.hip[kl] = hip; a.knee[kl] = knee;
        a.leg_out[kl] = -0.13f * s1 + 0.06f * (1 - s1);              /* swing across onto the ball line */
        a.hip[sl] = 0.22f; a.knee[sl] = 0.35f; a.leg_out[sl] = 0.06f;
        a.sh[sl] = 0.45f; a.ab[sl] = 0.95f; a.elb[sl] = 0.5f;        /* opposite arm out for balance */
        a.sh[kl] = -0.5f * s1; a.ab[kl] = 0.45f; a.elb[kl] = 0.5f;
        a.lean = chip ? 0.10f - 0.28f * s1 : 0.14f - 0.12f * s2;     /* chip: lean back under the ball */
        w = smooth01(t / 0.04f) * (1 - smooth01((t - (tc + 0.18f)) / 0.12f));
        break;
    }
    case WP_ACT_KEEPER_DIVE: {   /* sideways dive: stretched, arms overhead, rolled down onto his side, then up */
        float side = P->kick_foot ? -1.0f : 1.0f;      /* sim: foot 1 = dive toward +y; the pose rolls toward its left */
        for (int s = 0; s < 2; s++) {
            a.hip[s] = 0.05f; a.knee[s] = 0.15f; a.leg_out[s] = 0.18f;
            a.sh[s] = 2.7f; a.ab[s] = 0.35f; a.elb[s] = 0.1f;
        }
        a.lean = 0.05f;
        float down = smooth01(t / 0.18f) * (1 - smooth01((t - 0.62f) / 0.25f));
        a.roll = side * 1.25f * down;
        w = smooth01(t / 0.05f) * (1 - smooth01((t - 0.75f) / 0.15f));
        break;
    }
    case WP_ACT_KEEPER_JUMP: {   /* a claim (CP0.7): both hands up to catch, or fists forward-up to punch; one knee up */
        int catching = P->kick_foot != 0, jumping = P->kick_windup > 0.0f;   /* sim: windup 1 = a jump, 0 = a stretch */
        float up = smooth01(t / 0.06f);
        for (int s = 0; s < 2; s++) {
            a.sh[s] = (jumping ? (catching ? 2.45f : 2.25f) : 1.15f) * up;   /* up and out in front; standing: at the chest */
            a.ab[s] = catching ? 0.18f : 0.10f; a.elb[s] = catching ? 0.25f : 0.05f;
        }
        if (jumping) { a.hip[1] = 1.15f * up; a.knee[1] = 1.55f * up; }   /* the leading knee up (protects him in the crowd) */
        a.hip[0] = 0.05f; a.knee[0] = 0.25f;
        a.lean = -0.06f * up; a.nod = -0.15f * up;
        w = smooth01(t / 0.06f) * (1 - smooth01((t - 0.70f) / 0.18f));
        break;
    }
    case WP_ACT_KEEPER_SMOTHER: {   /* a forward dive at the feet (CP0.7): long and low, arms reaching for the ball */
        float down = smooth01(t / 0.14f) * (1 - smooth01((t - 0.62f) / 0.2f));
        for (int s = 0; s < 2; s++) {
            a.sh[s] = 2.9f; a.ab[s] = 0.25f; a.elb[s] = 0.1f;
            a.hip[s] = -0.25f; a.knee[s] = 0.35f; a.leg_out[s] = 0.10f;
        }
        a.lean = 1.35f * down;
        a.crouch = 0.35f * down;
        w = smooth01(t / 0.05f) * (1 - smooth01((t - 0.75f) / 0.08f));
        break;
    }
    case WP_ACT_TACKLE: {        /* lunge: front leg stabs at the ball, low, arms out for balance */
        float k1 = smooth01(t / 0.08f);
        a.hip[1] = 1.05f * k1; a.knee[1] = 0.15f;
        a.hip[0] = -0.35f; a.knee[0] = 0.7f;
        a.leg_out[0] = a.leg_out[1] = 0.06f;
        a.crouch = 0.22f * k1;
        a.lean = 0.32f;
        for (int s = 0; s < 2; s++) { a.sh[s] = 0.3f; a.ab[s] = 0.7f; a.elb[s] = 0.4f; }
        w = smooth01(t / 0.05f) * (1 - smooth01((t - 0.35f) / 0.15f));
        break;
    }
    case WP_ACT_SLIDE:
        w = slide_pose(&a, t);
        break;
    case WP_ACT_JUMP_HEADER:
    case WP_ACT_STAND_HEADER: {  /* lasts until landing (~0.69 s for a full jump) */
        for (int s = 0; s < 2; s++) {
            a.hip[s] = s ? 0.55f : -0.15f;
            a.knee[s] = s ? 1.1f : 1.4f;
            a.sh[s] = 1.1f; a.ab[s] = 1.0f; a.elb[s] = 0.95f;
        }
        float nod = t < 0.28f ? -0.35f * smooth01(t / 0.2f) : -0.35f + 0.95f * smooth01((t - 0.28f) / 0.08f);
        if (P->head_turn != 0.0f) nod *= 0.6f;           /* a header pass: a glance, not a full nod (D-052) */
        a.lean = 0.05f + nod * 0.8f;
        a.nod = nod * 0.6f;
        a.roll = clampf(P->head_turn, -0.45f, 0.45f) * 0.6f * smooth01((t - 0.2f) / 0.12f);   /* the glance's side */
        w = smooth01(t / 0.06f) * (1 - smooth01((t - 0.50f) / 0.17f));
        break;
    }
    default: break;
    }
    float *dst = (float *)o;
    const float *src = (const float *)&a;
    for (size_t i = 0; i < sizeof(Pose) / sizeof(float); i++) dst[i] += (src[i] - dst[i]) * w;
    avatar_header_reach(P, o);                            /* the forehead onto the ball (D-052) */
}

static void solve(const WpAvatarPose *P, const WpAvatarLook *L, const WpAvatarStyle *S, float x, float y,
                  V3 *J, float *head_r) {
    Pose o;
    build_pose(P, &o);
    x += cosf(P->facing) * o.shift_f - sinf(P->facing) * o.shift_l;   /* stance lunge (D-052) */
    y += sinf(P->facing) * o.shift_f + cosf(P->facing) * o.shift_l;
    float k = L->height / 1.80f, w = L->build;
    float cf = cosf(P->facing), sf = sinf(P->facing);
    V3 F = v3(cf, sf, 0), Lt = v3(-sf, cf, 0), U = v3(0, 0, 1);
    float hip_w = 0.10f * w * k, sh_w = 0.20f * w * k;
    float thigh = 0.45f * k, shin = 0.44f * k, foot = 0.19f * k, torso = 0.50f * k;
    float uarm = 0.28f * k, farm = 0.26f * k, neck = 0.08f * k;
    *head_r = 0.115f * k * S->head_scale;

    V3 pelvis = v3(x, y, 0.95f * k - o.crouch);
    J[J_PELVIS] = pelvis;
    V3 tdir = add(mul(F, sinf(o.lean)), mul(U, cosf(o.lean)));
    J[J_CHEST] = add(pelvis, mul(tdir, torso));
    float hp = o.lean + o.nod;
    J[J_HEAD] = add(J[J_CHEST], mul(add(mul(F, sinf(hp)), mul(U, cosf(hp))), neck + *head_r * 1.05f));
    for (int s = 0; s < 2; s++) {
        float side = s == 0 ? 1.0f : -1.0f;             /* left = +Lt */
        int jh = s ? J_HIP_R : J_HIP_L;
        V3 hip = add(pelvis, mul(Lt, side * hip_w));
        float a = o.hip[s], b = a - o.knee[s], so = o.leg_out[s] * side;
        V3 d1 = add(add(mul(F, sinf(a)), mul(U, -cosf(a))), mul(Lt, sinf(so)));
        V3 d2 = add(add(mul(F, sinf(b)), mul(U, -cosf(b))), mul(Lt, sinf(so) * 0.5f));
        J[jh] = hip;
        J[jh + 1] = add(hip, mul(d1, thigh));
        J[jh + 2] = add(J[jh + 1], mul(d2, shin));
        float fa = b + 1.45f;                               /* foot roughly perpendicular to shin */
        J[jh + 3] = add(J[jh + 2], mul(add(mul(F, sinf(fa)), mul(U, -cosf(fa))), foot));
        int js = s ? J_SH_R : J_SH_L;
        V3 sh = add(add(J[J_CHEST], mul(Lt, side * sh_w)), mul(tdir, -0.05f * k));
        float aa = o.sh[s], ab = o.ab[s], ae = aa + o.elb[s];
        V3 a1 = add(add(mul(F, sinf(aa) * cosf(ab)), mul(U, -cosf(aa) * cosf(ab))), mul(Lt, side * sinf(ab)));
        V3 a2 = add(add(mul(F, sinf(ae) * cosf(ab)), mul(U, -cosf(ae) * cosf(ab))), mul(Lt, side * sinf(ab) * 0.6f));
        J[js] = sh;
        J[js + 1] = add(sh, mul(a1, uarm));
        J[js + 2] = add(J[js + 1], mul(a2, farm));
    }
    /* ground contact: lowest foot point sits on the grass (+ jump height). Produces natural run bob. */
    float lowest = 1e9f;
    int feet[4] = {J_ANK_L, J_TOE_L, J_ANK_R, J_TOE_R};
    for (int i = 0; i < 4; i++) lowest = fminf(lowest, J[feet[i]].z);
    float shift = (0.05f * k + P->z + o.rise) - lowest;
    for (int i = 0; i < J_COUNT; i++) J[i].z += shift;
    if (o.roll != 0.0f) {                               /* tip the whole body sideways about a point on the ground */
        float cr = cosf(o.roll), sr = sinf(o.roll), pz = P->z + o.rise;
        for (int i = 0; i < J_COUNT; i++) {
            float lx = (J[i].x - x) * Lt.x + (J[i].y - y) * Lt.y;   /* sideways offset */
            float fz = J[i].z - pz;
            float fwd = (J[i].x - x) * F.x + (J[i].y - y) * F.y;
            float nl = lx * cr - fz * sr, nz = lx * sr + fz * cr;
            J[i].x = x + F.x * fwd + Lt.x * nl;
            J[i].y = y + F.y * fwd + Lt.y * nl;
            J[i].z = fmaxf(nz, 0.04f) + pz;
        }
    }
}

void wp_avatar_toe_pos(const WpAvatarPose *pose, const WpAvatarLook *look, const WpAvatarStyle *style,
                       float x, float y, int foot, float out[3]) {
    V3 J[J_COUNT + 4];
    float hr;
    WpAvatarPose Q = *pose;
    if (Q.stance) avatar_stance_fit(&Q, look, style);
    solve(&Q, look, style, x, y, J, &hr);
    V3 t = J[foot ? J_TOE_R : J_TOE_L], a = J[foot ? J_ANK_R : J_ANK_L];
    out[0] = (t.x + a.x) * 0.5f; out[1] = (t.y + a.y) * 0.5f; out[2] = (t.z + a.z) * 0.5f;   /* instep */
}

void wp_avatar_hands_pos(const WpAvatarPose *pose, const WpAvatarLook *look, const WpAvatarStyle *style,
                         float x, float y, float out[3]) {
    V3 J[J_COUNT + 4];
    float hr;
    solve(pose, look, style, x, y, J, &hr);
    V3 l = J[J_HAND_L], r = J[J_HAND_R];
    out[0] = (l.x + r.x) * 0.5f; out[1] = (l.y + r.y) * 0.5f; out[2] = (l.z + r.z) * 0.5f;   /* between the hands */
}

/* ------------------------------------------------------------------ drawing */

typedef struct {
    int a, b;            /* joint indices; b = -1 for a disc */
    float ra, rb;        /* radii in metres */
    float t0, t1;        /* sub-segment (0..1) of a->b, for kit splits */
    SDL_FColor col;
    float depth;
    bool limb;
} Part;

static V3 lerp3(V3 a, V3 b, float t) { return v3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t); }

void wp_avatar_draw(SDL_Renderer *r, SDL_Texture *soft, const WpCamera *cam, float x, float y,
                    const WpAvatarPose *P0, const WpAvatarLook *L, const WpAvatarStyle *S) {
    V3 J[J_COUNT + 4];
    float head_r;
    WpAvatarPose Q = *P0;
    if (Q.stance) avatar_stance_fit(&Q, L, S);           /* the limb onto the ball (D-052) */
    const WpAvatarPose *P = &Q;
    solve(P, L, S, x, y, J, &head_r);
    float k = L->height / 1.80f, ls = S->limb_scale * L->build;

    Part parts[40];
    int n = 0;
#define SEG(A, B, RA, RB, T0, T1, C, LIMB) parts[n++] = (Part){A, B, (RA), (RB), T0, T1, C, 0, LIMB}
    for (int s = 0; s < 2; s++) {
        int h = s ? J_HIP_R : J_HIP_L, sh = s ? J_SH_R : J_SH_L;
        SEG(h, h + 1, 0.085f * ls * k, 0.07f * ls * k, 0.0f, 0.55f, L->shorts, true);   /* shorts */
        SEG(h, h + 1, 0.072f * ls * k, 0.062f * ls * k, 0.5f, 1.0f, L->skin, true);    /* thigh */
        SEG(h + 1, h + 2, 0.062f * ls * k, 0.05f * ls * k, 0.0f, 0.18f, L->skin, true); /* knee */
        SEG(h + 1, h + 2, 0.064f * ls * k, 0.052f * ls * k, 0.15f, 1.0f, L->socks, true);/* sock */
        SEG(h + 2, h + 3, 0.055f * ls * k, 0.045f * ls * k, 0.0f, 1.0f, L->boots, true);/* boot */
        bool longsleeve = P->keeper;
        SEG(sh, sh + 1, 0.062f * ls * k, 0.055f * ls * k, 0.0f, longsleeve ? 1.0f : 0.6f, L->sleeve, true);
        if (!longsleeve) SEG(sh, sh + 1, 0.05f * ls * k, 0.047f * ls * k, 0.55f, 1.0f, L->skin, true);
        SEG(sh + 1, sh + 2, 0.047f * ls * k, 0.042f * ls * k, 0.0f, 1.0f, longsleeve ? L->sleeve : L->skin, true);
        parts[n++] = (Part){sh + 2, -1, 0.055f * ls * k, 0, 0, 0, P->keeper ? L->gloves : L->skin, 0, true};
    }
    /* torso: shirt mass from hips to shoulders (two capsules give width that turns with the body) */
    SEG(J_HIP_L, J_SH_L, 0.12f * ls * k, 0.12f * ls * k, 0.0f, 1.0f, L->shirt, false);
    SEG(J_HIP_R, J_SH_R, 0.12f * ls * k, 0.12f * ls * k, 0.0f, 1.0f, L->shirt, false);
    SEG(J_PELVIS, J_CHEST, 0.15f * ls * k, 0.16f * ls * k, 0.05f, 0.92f, L->shirt, false);
    SEG(J_HIP_L, J_HIP_R, 0.11f * ls * k, 0.11f * ls * k, 0.0f, 1.0f, L->shorts, false);
    SEG(J_CHEST, J_HEAD, 0.05f * ls * k, 0.05f * ls * k, 0.0f, 0.5f, L->skin, false);        /* neck */
#undef SEG
    int torso_first = n - 5;
    int neck_idx = n - 1;
    /* shirt number patch on the back: makes front vs back readable at match scale */
    float cf0 = cosf(P->facing), sf0 = sinf(P->facing);
    if (sf0 > 0.15f) {
        int extra = J_COUNT;                         /* virtual joints appended after the skeleton */
        V3 back = add(J[J_CHEST], v3(-cf0 * 0.15f * k * ls, -sf0 * 0.15f * k * ls, -0.08f * k));
        V3 lat = v3(-sf0 * 0.04f * k, cf0 * 0.04f * k, 0);
        J[extra] = add(back, lat);      J[extra + 1] = add(J[extra], v3(0, 0, -0.16f * k));
        J[extra + 2] = add(back, mul(lat, -1)); J[extra + 3] = add(J[extra + 2], v3(0, 0, -0.16f * k));
        SDL_FColor num = P->keeper ? (SDL_FColor){0.1f, 0.1f, 0.1f, 1} : (SDL_FColor){0.97f, 0.97f, 0.95f, 1};
        parts[n++] = (Part){extra, extra + 1, 0.022f * k, 0.022f * k, 0, 1, num, 0, false};
        parts[n++] = (Part){extra + 2, extra + 3, 0.022f * k, 0.022f * k, 0, 1, num, 0, false};
        parts[n - 1].depth = parts[n - 2].depth = -1;   /* marker: always just above the shirt (set below) */
    } else if (sf0 < -0.15f) {                          /* club crest on the front-left chest */
        int extra = J_COUNT;
        V3 lat = v3(-sf0, cf0, 0);
        J[extra] = add(add(J[J_CHEST], v3(cf0 * 0.15f * k * ls, sf0 * 0.15f * k * ls, -0.13f * k)), mul(lat, 0.07f * k));
        SDL_FColor crest = P->keeper ? (SDL_FColor){0.1f, 0.1f, 0.1f, 1} : (SDL_FColor){0.98f, 0.86f, 0.25f, 1};
        parts[n++] = (Part){extra, -1, 0.035f * k, 0, 0, 0, crest, 0, false};
    }

    /* depth along the camera's view direction: farther = larger. Raised points are nearer the camera. */
    float body_depth = 0;
    for (int i = 0; i < n; i++) {
        Part *p = &parts[i];
        V3 a = J[p->a], b = p->b >= 0 ? J[p->b] : a;
        V3 m = lerp3(a, b, (p->t0 + p->t1) * 0.5f);
        p->depth = m.y - cam->tilt * m.z;
        if (i >= torso_first && i <= neck_idx) body_depth += p->depth / 5.0f;
    }
    parts[neck_idx].depth += 1.0f;   /* neck always behind shirt and head (else it shows as a strip on the chest) */
    for (int i = neck_idx + 1; i < n; i++) parts[i].depth = body_depth - 0.2f;   /* number patch: on top of shirt */
    for (int i = 1; i < n; i++) {                     /* far first */
        Part t = parts[i]; int j = i - 1;
        while (j >= 0 && parts[j].depth < t.depth) { parts[j + 1] = parts[j]; j--; }
        parts[j + 1] = t;
    }

    WpScreenPt base = wp_project(cam, x, y, 0);
    float px_per_m = cam->ppm * base.s;
    float ol = S->outline_px;
    SDL_FColor ink = {0.07f, 0.07f, 0.09f, 1};

    /* pass 1: silhouette outline (union of all parts, slightly fattened) */
    if (ol > 0)
        for (int i = 0; i < n; i++) {
            Part *p = &parts[i];
            V3 a = J[p->a], b = p->b >= 0 ? J[p->b] : a;
            V3 a2 = lerp3(a, b, p->t0), b2 = lerp3(a, b, p->t1);
            WpScreenPt sa = wp_project(cam, a2.x, a2.y, a2.z), sb = wp_project(cam, b2.x, b2.y, b2.z);
            wp_soft_capsule(r, soft, sa.x, sa.y, p->ra * px_per_m + ol, sb.x, sb.y, p->rb * px_per_m + ol, ink);
        }
    /* head outline */
    WpScreenPt hs = wp_project(cam, J[J_HEAD].x, J[J_HEAD].y, J[J_HEAD].z);
    float hr = head_r * px_per_m;
    float hair_big = L->hair_style == 3 ? 1.22f : 1.0f;
    float head_depth = J[J_HEAD].y - cam->tilt * J[J_HEAD].z;
    if (ol > 0) wp_soft_disc(r, soft, hs.x, hs.y, hr * hair_big + ol, hr * hair_big + ol, ink);

    /* pass 2: fills far -> near; limbs in front of the body get their own outline for separation */
    bool head_drawn = false;
    for (int i = 0; i <= n; i++) {
        if (!head_drawn && (i == n || parts[i].depth < head_depth - 0.02f)) {
            head_drawn = true;
            /* head: hair cap, then face offset toward where the player looks */
            float cf = cosf(P->facing), sf = sinf(P->facing);
            float toward = -sf;                          /* 1 = facing the camera (-y) */
            if (L->hair_style == 2 || L->hair_style == 5) {   /* long hair / bun hangs behind */
                WpScreenPt hb = wp_project(cam, J[J_HEAD].x - cf * head_r * 0.5f, J[J_HEAD].y - sf * head_r * 0.5f,
                                           J[J_HEAD].z - (L->hair_style == 2 ? head_r * 0.6f : -head_r * 0.7f));
                float rr = hr * (L->hair_style == 2 ? 0.8f : 0.55f);
                if (ol > 0) wp_soft_disc(r, soft, hb.x, hb.y, rr + ol, rr + ol, ink);
                wp_soft_disc(r, soft, hb.x, hb.y, rr, rr, L->hair);
            }
            SDL_FColor cap = L->hair_style == 4 ? L->skin : L->hair;
            if (L->hair_style == 1) cap = (SDL_FColor){(L->hair.r + L->skin.r) * 0.5f, (L->hair.g + L->skin.g) * 0.5f,
                                                       (L->hair.b + L->skin.b) * 0.5f, 1};
            wp_soft_disc(r, soft, hs.x, hs.y, hr * hair_big, hr * hair_big, cap);
            if (toward > -0.35f) {
                float vis = clampf((toward + 0.35f) / 0.8f, 0, 1);
                float fx_ = hs.x + cf * hr * 0.32f, fy_ = hs.y + hr * (0.22f - 0.05f * vis);
                float fr = hr * (0.62f + 0.22f * vis);
                wp_soft_disc(r, soft, fx_, fy_, fr, fr * (0.95f + 0.05f * vis), L->skin);
                if (hr > 5.5f && vis > 0.5f) {           /* eyes only when big enough to read */
                    float ex = hr * 0.28f, ey = fy_ - fr * 0.12f, er = fmaxf(0.8f, hr * 0.09f);
                    SDL_FColor eye = {0.1f, 0.08f, 0.08f, 1};
                    wp_soft_disc(r, soft, fx_ - ex + cf * hr * 0.1f, ey, er, er, eye);
                    wp_soft_disc(r, soft, fx_ + ex + cf * hr * 0.1f, ey, er, er, eye);
                }
            }
        }
        if (i == n) break;
        Part *p = &parts[i];
        V3 a = J[p->a], b = p->b >= 0 ? J[p->b] : a;
        V3 a2 = lerp3(a, b, p->t0), b2 = lerp3(a, b, p->t1);
        WpScreenPt sa = wp_project(cam, a2.x, a2.y, a2.z), sb = wp_project(cam, b2.x, b2.y, b2.z);
        if (ol > 0 && p->limb && p->depth < body_depth - 0.04f && p->t0 == 0.0f)
            wp_soft_capsule(r, soft, sa.x, sa.y, p->ra * px_per_m + ol * 0.8f, sb.x, sb.y, p->rb * px_per_m + ol * 0.8f, ink);
        wp_soft_capsule(r, soft, sa.x, sa.y, p->ra * px_per_m, sb.x, sb.y, p->rb * px_per_m, p->col);
    }
}

void avatar_solve(const WpAvatarPose *P, const WpAvatarLook *L, const WpAvatarStyle *S, float x, float y,
                  V3 *J, float *head_r) {
    solve(P, L, S, x, y, J, head_r);
}
