/* The parts of an actor's shooting that depend on its weapon: when a special attack is allowed, how long
   the actor waits before and between bursts, the firing pattern blended for the moment, and the
   direction of a shot. */

#ifndef ACTOR_FIRING_PATTERNS_H
#define ACTOR_FIRING_PATTERNS_H

#include "base_definitions.h"

struct s_equipped_weapon_tag;
struct s_combat_delay;
struct s_combat_wait_range;
union vector3f;
struct s_combat_blend_values;
struct s_path_node_position;
union point3f;

/* Types 1 and 3 require a prop as the firing target and a threat level of at least 6 for the actor's
   tracked prop. Type 3 also requires a gunner. Type 2 uses actor_can_use_delayed_special. */
bool __fastcall actor_can_attempt_special_fire(long actor_index, short type);

/* Tells whether the actor has a target and is in the middle of a burst (firing state 2). */
bool __fastcall actor_is_firing_at_target(long actor_index);

/* Returns the definition of the current weapon or null if the actor has no weapon. */
s_equipped_weapon_tag *__fastcall actor_lookup_equipped_weapon_tag(long actor_index);

/* Scales a random first-burst delay by difficulty row 13. Forced fire or a target prop in perception state
   3 or higher skips the wait and returns false. Missing delay settings alone give zero ticks but still
   return true. */
bool __fastcall actor_start_initial_fire_delay(long actor_index, s_combat_delay const *delay);

/* Sets the wait until the next burst: a random time from the range, times the difficulty modifier of the
   team. */
void __fastcall actor_set_recovery_time(long actor_index, s_combat_wait_range const *range);

/* Gets the direction the actor's weapon points in: the aim of its unit, or for a gunner that of the object
   that holds the weapon, within the limits of its aim. */
void __fastcall actor_resolve_aim_direction(long actor_index, vector3f *direction);

/* Gives the firing pattern for the current weapon. With two or more patterns the first two are blended,
   from the first at blend 0 to the second at 1. False when the character has no pattern for the weapon. */
bool __fastcall actor_blend_firing_patterns(long actor_index, real blend, s_combat_blend_values *out);

/* Tests the target once more before a special attack is used; only type 3 has a condition. */
bool __fastcall actor_can_commit_special_fire(long actor_index, short type);

/* Moves the target of the pending grenade throw, unless the actor has no grenade settings or an ally would
   be in the blast. */
bool __fastcall actor_try_set_grenade_target(s_path_node_position const *target, long actor_index);

/* State 2 aims along the ballistic trajectory or directly at the aim point, within 30 degrees of the
   weapon's aim. */
bool __fastcall actor_get_shot_aim(
	long actor_index, point3f const *origin, vector3f *direction, real *out_speed, real *out_spread,
	long *out_object);

/* Picks a point 1.5 units higher and a random horizontal direction for the given distance. */
void __fastcall actor_scatter_aim_point(point3f *point, real distance);

#endif
