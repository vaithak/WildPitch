/* brain_internal.h - the instinct AI's action ids (WpPlayer.ai_act), shared by brain.c and keeper_ai.c. ai_act is
 * hashed: append new values at the end, never renumber. */
#ifndef WP_BRAIN_INTERNAL_H
#define WP_BRAIN_INTERNAL_H

enum { AI_NONE = 0, AI_SHAPE, AI_SUPPORT, AI_RUN, AI_CHASE, AI_PRESS, AI_COVER, AI_MARK, AI_RECEIVE,
       AI_DRIBBLE, AI_PASS, AI_THROUGH, AI_SHOOT, AI_KEEP, AI_CROSS, AI_HEAD, AI_REST, AI_AIR,
       AI_GK_SHOT, AI_GK_CLAIM, AI_GK_SWEEP,            /* keeper_ai.c (CP0.7); AI_KEEP = his HOLD */
       AI_GK_SET, AI_GK_RUSH,
       AI_CK_RUN,                                        /* corner_ai.c (D-064): a corner runner; ai_mate = his CK_* job */
       AI_CK_TAKE,                                       /* ... the taker's run-up: ai_goal = the delivery, ai_mate = for whom */
       AI_N };

#endif
