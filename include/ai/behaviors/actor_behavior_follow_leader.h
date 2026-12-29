/* The leader is the object in the squad's target_object_index, such as a player's unit. When an actor
   falls behind, it looks for a firing position near the leader. The search records the leader's direction
   of travel but leaves both direction scoring tests off. */

#ifndef ACTOR_BEHAVIOR_FOLLOW_LEADER_H
#define ACTOR_BEHAVIOR_FOLLOW_LEADER_H

#include "base_definitions.h"

struct s_slot;
struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_follow_leader;

/* Writes two squared distance thresholds for following the leader at object_index. The firing position
   bonus starts falling at 4 units on foot or 10 if either is riding. The actor tries to catch up beyond
   one and a half times that distance. Either output may be null. */
void __fastcall actor_follow_squared_distances(
	long actor_index, long object_index, real *distance_squared, real *maximum_distance_squared);

/* Resets movement and saved path state and always returns true. Leaves the slot alone. */
bool __stdcall actor_behavior_start_reset_movement(long actor_index, s_slot *slot);

#endif
