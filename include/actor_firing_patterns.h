/* The weapon and character determine when an actor can fire, how it tracks a moving target through a burst
   and where each shot goes. */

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

/* The firing update blends the character's patterns for its current weapon.
   Times are in seconds, angles in radians and lengths in world units. */
struct s_combat_blend_values
{
	real firing_rate; /* Shots per second. Below 0.0001 the actor holds the trigger down. */
	real tracking_fraction; /* Fraction of target movement applied to the aim point. */
	real lead_fraction; /* Fraction of predicted travel during the shot. */
	real origin_radius; /* Initial miss distance before the angle limits apply. */
	real origin_angle; /* Maximum tilt from the sideways axis. */
	real minimum_return_length;
	real maximum_return_length;
	real return_angle; /* Maximum deviation from the starting tilt on the return sweep. */
	real minimum_burst_time;
	real maximum_burst_time;
	real minimum_separation_time; /* Wait between bursts. */
	real maximum_separation_time;
	real damage_scale;
	real projectile_error; /* Base shot spread before special fire adjustments. */
	real angular_velocity; /* Radians per second available for the sweep. */
	real maximum_error_angle; /* Limits the initial miss. The return may span twice this angle. */
};

CHECK_SIZE(s_combat_blend_values, 0x40);

/* Direct and gunner attacks need a perceived threat and a prop firing target. Delayed fire needs a remembered
   threat, no firing target and at least 2.5 seconds of low threat. */
bool __fastcall actor_can_attempt_special_fire(long actor_index, short special_type);

/* True only during a burst with a prop or point target. */
bool __fastcall actor_is_firing_at_target(long actor_index);

/* Returns the definition of the current weapon or null if the actor has no weapon. */
s_equipped_weapon_tag *__fastcall actor_lookup_equipped_weapon_tag(long actor_index);

/* Sets a random delay scaled by difficulty. Forced fire and a remembered or reacquiring prop clear the delay
   and return false. A null delay alone gives zero ticks but still returns true. */
bool __fastcall actor_start_initial_fire_delay(long actor_index, s_combat_delay const *delay);

/* Draws the wait between bursts in seconds, scales it for the team and stores the result in ticks. */
void __fastcall actor_set_recovery_time(long actor_index, s_combat_wait_range const *range);

/* Writes the unit's aim within its limits. A gunner uses the weapon holder when available. Some vehicles aim
   straight ahead. */
void __fastcall actor_resolve_aim_direction(long actor_index, vector3f *direction);

/* Copies a lone pattern or blends the first two, from the first at 0 to the second at 1. Without an active
   weapon or a matching pattern returns false and leaves pattern_out alone. */
bool __fastcall actor_blend_firing_patterns(long actor_index, real blend, s_combat_blend_values *pattern_out);

/* Only the gunner attack rechecks the target. Accepts a rider, or a nonplayer on foot with at least three
   enemies within six units of the target. */
bool __fastcall actor_can_commit_special_fire(long actor_index, short special_type);

/* Moves the target of the pending grenade throw, unless the actor has no grenade settings or an ally would
   be in the blast. */
bool __fastcall actor_try_set_grenade_target(s_path_node_position const *target, long actor_index);

/* A burst writes direction and spread, keeping the shot within 30 degrees of the weapon. Direct shots aim
   from origin. Ballistic shots use the launch direction and write the optional speed. Primary-only fire also
   returns true but leaves those outputs alone. Other states return false. On every call the optional object
   receives the perceived burst target or NONE. */
bool __fastcall actor_get_shot_aim(
	long actor_index, point3f const *origin, vector3f *direction, real *out_speed, real *out_spread,
	long *out_object);

/* Shifts the point by distance in a random horizontal direction and raises it 1.5 units. Obstructions can
   shorten the shift or keep it at the original height. */
void __fastcall actor_scatter_aim_point(point3f *point, real distance);

#endif
