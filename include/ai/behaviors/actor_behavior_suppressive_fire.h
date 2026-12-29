/* The suppressive fire behavior (type 0x1e): the actor fires at the place where it last saw a target that
   is now behind cover. */

#ifndef ACTOR_BEHAVIOR_SUPPRESSIVE_FIRE_H
#define ACTOR_BEHAVIOR_SUPPRESSIVE_FIRE_H

struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_suppressive_fire;

/* Returns 1 if sight is blocked near the target and its recorded location is less than three units from the
   last sighting. Returns zero without tracking or if either test fails. */
short __stdcall actor_behavior_suppressive_fire_priority(long actor_index);

#endif
