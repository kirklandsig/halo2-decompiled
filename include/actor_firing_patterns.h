/* The parts of an actor's shooting that depend on its weapon: when a special attack is allowed, how long
   the actor waits before and between bursts, the firing pattern blended for the moment, and the
   direction of a shot. */

#ifndef ACTOR_FIRING_PATTERNS_H
#define ACTOR_FIRING_PATTERNS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum
{
	_special_fire_at_prop = 1,
	_special_fire_delayed = 2,
	_special_fire_gunner = 3
};

struct s_equipped_weapon_tag;
struct s_combat_delay;
struct s_combat_wait_range;
union vector3f;
struct s_path_node_position;

/* A firing pattern controls how fast a weapon fires, how the aim follows and leads the target, where a burst starts
   beside the target and how it returns, the times of a burst and of the wait after it, and the error of the
   shots. */
struct s_combat_blend_values
{
	real firing_rate;
	real tracking_fraction;
	real lead_fraction;
	real origin_radius;
	real origin_angle;
	real minimum_return_length;
	real maximum_return_length;
	real return_angle;
	real minimum_burst_time;
	real maximum_burst_time;
	real minimum_separation_time;
	real maximum_separation_time;
	real damage_scale;
	real projectile_error;
	real angular_velocity;
	real maximum_error_angle;
};

CHECK_SIZE(s_combat_blend_values, 0x40);

// Direct and gunner attacks require a perceived threat. Delayed fire needs an empty target slot.
bool __fastcall actor_can_attempt_special_fire(long actor_index, short special_type);

// Tests for both a target and an active burst.
bool __fastcall actor_is_firing_at_target(long actor_index);

/* Returns the definition of the current weapon or null if the actor has no weapon. */
s_equipped_weapon_tag *__fastcall actor_lookup_equipped_weapon_tag(long actor_index);

// Returns false when forced fire or the target perception state bypasses the first delay.
bool __fastcall actor_start_initial_fire_delay(long actor_index, s_combat_delay const *delay);

/* Sets the wait until the next burst: a random time from the range, times the difficulty modifier of the
   team. */
void __fastcall actor_set_recovery_time(long actor_index, s_combat_wait_range const *range);

/* Gets the direction the actor's weapon points in: the aim of its unit, or for a gunner that of the object
   that holds the weapon, within the limits of its aim. */
void __fastcall actor_resolve_aim_direction(long actor_index, vector3f *direction);

/* Gives the firing pattern for the current weapon. With two or more patterns the first two are blended,
   from the first at blend 0 to the second at 1. False when the character has no pattern for the weapon. */
bool __fastcall actor_blend_firing_patterns(long actor_index, real blend, s_combat_blend_values *pattern_out);

// Gunners check the target again after the chance roll.
bool __fastcall actor_can_commit_special_fire(long actor_index, short special_type);

/* Moves the target of the pending grenade throw, unless the actor has no grenade settings or an ally would
   be in the blast. */
bool __fastcall actor_try_set_grenade_target(s_path_node_position const *target, long actor_index);

// A burst limits the shot to thirty degrees from the weapon aim.
bool __fastcall actor_get_shot_aim(
	long actor_index, point3f const *origin, vector3f *direction, real *out_speed, real *out_spread,
	long *out_object);

/* Picks a point 1.5 units higher and a random horizontal direction for the given distance. */
void __fastcall actor_scatter_aim_point(point3f *point, real distance);

#endif
