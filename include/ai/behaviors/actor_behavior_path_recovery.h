/* Path recovery helps an actor whose searches for a firing position repeatedly find none within reach.
   It tries a short move toward the nearest clearly visible object it tracks (a prop),
   then tries up to eight headings from front to back. */

#ifndef ACTOR_BEHAVIOR_PATH_RECOVERY_H
#define ACTOR_BEHAVIOR_PATH_RECOVERY_H

struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_path_recovery;

#endif
