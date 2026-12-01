/* pose_check.h - --check-kick-pose's aerial stance part (D-052). Returns 0 = every stance's limb on the ball. */
#ifndef WP_POSE_CHECK_H
#define WP_POSE_CHECK_H
int wp_check_stance_pose(void);
int wp_check_keeper_hands(void);   /* CP0.7: the claim pose's hands at the ball on the catch tick (0 = ok) */
#endif
