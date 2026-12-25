/* On patrol (type 0x6d), an actor moves between squad areas on foot or in a vehicle. */

#ifndef ACTOR_BEHAVIOR_PATROL_H
#define ACTOR_BEHAVIOR_PATROL_H

struct s_slot_handler_2;

/* Returns priority one if the squad has at least two areas for the actor to visit. */
short __stdcall actor_behavior_patrol_priority(long actor_index);

extern s_slot_handler_2 g_actor_behavior_patrol;

#endif
