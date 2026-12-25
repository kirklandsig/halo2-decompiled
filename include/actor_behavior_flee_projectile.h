/* The panic of an actor with a projectile stuck to its unit, which runs about for a while (behavior 0xc). */

#ifndef ACTOR_BEHAVIOR_FLEE_PROJECTILE_H
#define ACTOR_BEHAVIOR_FLEE_PROJECTILE_H

#include "base_definitions.h"

union point3f;
struct s_path_node_position;
struct s_slot_handler_2;
struct s_slot_handler_0;

/* Counts enemies inside enemy_radius and checks for nonhostile units inside the larger radius, including
   the actor itself. */
bool __fastcall actor_has_friend_near_point(
	long actor_index, point3f const *point, real enemy_radius, real friend_radius, short *enemy_count);

/* Requires a clump and a throw animation. */
bool __fastcall actor_plan_grenade_throw(
	long actor_index, s_path_node_position const *target_point, long prop_ref_index, bool tracks_target);

/* Plans the actor's pending grenade throw again from its saved values, to see whether it is still
   possible. */
bool __fastcall actor_refresh_grenade_throw(long actor_index);

extern s_slot_handler_2 g_actor_behavior_flee_projectile;
extern s_slot_handler_0 g_actor_behavior_smash_obstacle;

#endif
