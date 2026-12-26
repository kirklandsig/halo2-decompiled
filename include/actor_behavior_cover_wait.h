/* An actor can withdraw to a perch when its target gets too close, or back up an ally with direct or
   suppressive fire against their shared target. */

#ifndef ACTOR_BEHAVIOR_COVER_WAIT_H
#define ACTOR_BEHAVIOR_COVER_WAIT_H

struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_cover_wait;
extern s_slot_action_handler g_actor_behavior_support_ally;

#endif
