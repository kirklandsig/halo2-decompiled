/* Two behaviors of an actor with a target: withdrawing to a perch from a target that is too close, and
   waiting there (0xa), and supporting an ally who works against the same target (0xb). */

#ifndef ACTOR_BEHAVIOR_COVER_WAIT_H
#define ACTOR_BEHAVIOR_COVER_WAIT_H

struct s_slot_handler_2;

extern s_slot_handler_2 g_actor_behavior_cover_wait;
extern s_slot_handler_2 g_actor_behavior_support_ally;

#endif
