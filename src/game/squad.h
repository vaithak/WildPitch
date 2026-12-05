/* squad.h - your squad (CP1.0, D-068): the 7-a-side team you train - each slot's stats (capability, never changed by
 * drills) and tendencies (how he chooses: what drills change). Saved as squad.cfg in the pref dir, a versioned
 * "key = value" text file like settings.cfg: unknown keys are ignored, missing keys keep the default squad's values.
 * A quick match uses it for your team when the setup row "Your squad" says Saved. */
#ifndef WP_SQUAD_H
#define WP_SQUAD_H
#include <stdbool.h>
#include "sim/sim.h"

#define WP_SQUAD_N        7          /* the game's 7v7 slots: GK, two defenders, three midfielders, striker */
#define WP_SQUAD_VERSION  1

typedef struct {
    uint8_t stats[WP_MAX_PER_SIDE][WP_STAT_N];
    uint8_t tend[WP_MAX_PER_SIDE][WP_TEND_N];
} WpSquad;

void wp_squad_defaults(WpSquad *q);                    /* the game's generated team 0, every tendency at instinct */
void wp_squad_from_text(WpSquad *q, const char *text); /* on top of what q holds: tolerant */
int  wp_squad_to_text(const WpSquad *q, char *buf, int cap);
bool wp_squad_load(WpSquad *q);                        /* defaults, then the file if there is one (true = file read) */
bool wp_squad_save(const WpSquad *q);
/* team t of cfg plays as this squad: 7v7 = stats + tendencies by slot; 5v5 = tendencies of the matching slots
 * (GK, both defenders, the centre midfielder, the striker), stats from the match */
void wp_squad_apply(const WpSquad *q, WpMatchConfig *cfg, int team);
void wp_squad_reset(WpSquad *q, int slot, int group);  /* back to instinct (50): group WP_TG_*, or -1 = every group */
bool wp_squad_trained(const WpSquad *q, int slot);     /* any tendency off 50 */
bool wp_squad_keeper_set(const WpSquad *q);            /* his keeper bytes aren't all 50 (trained or a preset chosen) */
const char *wp_squad_slot_name(int slot);              /* "GK", "DEF L", ... "STRIKER" */
const char *wp_tend_id(int which);                     /* file key: "claiming", "press_height", ... */
const char *wp_tend_group_name(int group);             /* "Keeper", "Finishing", "Pressing", "Passing" */
int  wp_check_squad(void);                             /* --check-squad: round trip, old / odd files, apply, reset */
#endif
