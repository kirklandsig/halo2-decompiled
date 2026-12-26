/* On patrol (type 0x6d), an actor moves between squad areas on foot or in a vehicle. */

#ifndef ACTOR_BEHAVIOR_PATROL_H
#define ACTOR_BEHAVIOR_PATROL_H

struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_patrol;

/* Returns 1 if at least two squad areas suit the actor on foot or in its vehicle, otherwise zero. */
short __stdcall actor_behavior_patrol_priority(long actor_index);

#endif
