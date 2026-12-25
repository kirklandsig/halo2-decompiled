/* The behavior that keeps the actors of a squad near the object that leads it (6). */

#ifndef ACTOR_BEHAVIOR_FOLLOW_LEADER_H
#define ACTOR_BEHAVIOR_FOLLOW_LEADER_H

#include "base_definitions.h"

struct s_slot;
struct s_slot_handler_2;

/* A squad follows its leader when its order sets 0x10 or sets 0x20 and names a linked squad. */
struct s_scenario_order_follow_view
{
	byte unknown00[0x24];
	dword flags;
	byte unknown28[0x4e - 0x28];
	short linked_squad_index;
	byte unknown50[0x7c - 0x50];
};

struct s_scenario_follow_orders_view
{
	byte unknown000[0x244];
	s_scenario_order_follow_view *orders;
};

/* Gives two squared distances to the leader: the one to keep, 10 units or 4 when neither is in a vehicle,
   and the one beyond which the actor has fallen behind, half as far again. */
void __fastcall actor_follow_squared_distances(
	long actor_index, long object_index, real *distance_squared, real *maximum_distance_squared);

/* Resets movement and saved path state when the behavior starts. */
bool __stdcall actor_behavior_start_reset_movement(long actor_index, s_slot *slot);

extern s_slot_handler_2 g_actor_behavior_follow_leader;

#endif
