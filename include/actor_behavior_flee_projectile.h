/* An actor with a projectile stuck to it runs for open ground. Actors also check the blast area before
   throwing a grenade and can strike an obstacle in their path. */

#ifndef ACTOR_BEHAVIOR_FLEE_PROJECTILE_H
#define ACTOR_BEHAVIOR_FLEE_PROJECTILE_H

#include "base_definitions.h"

union point3f;
struct s_path_node_position;
struct s_slot_handler_2;
struct s_slot_handler_0;

extern s_slot_handler_2 g_actor_behavior_flee_projectile;
extern s_slot_handler_0 g_actor_behavior_smash_obstacle;

/* Returns true for a nonhostile clump member, including the thrower, inside the larger radius. Any player
   unit in that radius also counts if the actor is friendly to the player team. If supplied, enemy_count
   receives the number of hostile clump members inside enemy_radius, even when a friend was found. */
bool __fastcall actor_has_friend_near_point(
	long actor_index, point3f const *point, real enemy_radius, real friend_radius, short *enemy_count);

/* Returns true after saving a throw with a clear trajectory and starting a one-second attempt timer.
   The actor needs a clump, a throw animation and a safe blast area. The point must be in range and
   horizontally ahead or to either side. Use NONE for a throw without a prop. With tracks_target the
   actor tries to update its aim from the prop's position at release. */
bool __fastcall actor_plan_grenade_throw(
	long actor_index, s_path_node_position const *target_point, long prop_ref_index, bool tracks_target);

/* Tries the saved throw again. Returns false without trying if an animation blocks a new action or the unit
   has recent body damage. */
bool __fastcall actor_refresh_grenade_throw(long actor_index);

#endif
