/* The suppressive fire behavior (type 0x1e): the actor fires at the place where it last saw a target that
   is now behind cover. */

#ifndef ACTOR_BEHAVIOR_SUPPRESSIVE_FIRE_H
#define ACTOR_BEHAVIOR_SUPPRESSIVE_FIRE_H

struct s_slot_handler_2;

/* Gives priority 1 when the line of sight is blocked near the target (rating 3) and its recorded location
   is less than 3 units from where the actor last saw it. */
short __stdcall actor_behavior_suppress_priority(long actor_index);

extern s_slot_handler_2 g_actor_behavior_suppressive_fire;

#endif
