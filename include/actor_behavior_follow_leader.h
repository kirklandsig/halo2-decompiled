/* When an actor falls behind its squad leader, it looks for a firing position near the leader and along the
   direction of travel. */

#ifndef ACTOR_BEHAVIOR_FOLLOW_LEADER_H
#define ACTOR_BEHAVIOR_FOLLOW_LEADER_H

#include "base_definitions.h"

struct s_slot;
struct s_slot_handler_2;

/* The order can target a player or borrow another squad's areas. Both allow the actor to follow
   the object its squad has selected as leader.
   See s_scenario_order in scenario_squads.h for the areas and transitions in the same order. */
struct s_scenario_order_follow_view
{
	byte unknown00[0x24];
	dword flags; /* Follow the player or use the linked squad. */
	byte unknown28[0x4e - 0x28];
	short linked_squad_index; /* NONE if the order names no squad. */
	byte unknown50[0x7c - 0x50];
};

/* The scenario holds the orders indexed by each squad. */
struct s_scenario_follow_orders_view
{
	byte unknown000[0x244];
	s_scenario_order_follow_view *orders;
};

extern s_slot_handler_2 g_actor_behavior_follow_leader;

/* Writes two squared distance thresholds for following the leader at object_index. The firing position
   bonus starts falling at 4 units on foot or 10 if either is riding. The actor tries to catch up beyond
   one and a half times that distance. Either output may be null. */
void __fastcall actor_follow_squared_distances(
	long actor_index, long object_index, real *distance_squared, real *maximum_distance_squared);

/* Resets movement and saved path state and always returns true. Leaves the slot alone. */
bool __stdcall actor_behavior_start_reset_movement(long actor_index, s_slot *slot);

#endif
