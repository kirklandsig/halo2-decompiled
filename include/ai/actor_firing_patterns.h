/* The weapon and character determine when an actor can fire, how it tracks a moving target through a burst
   and where each shot goes. A separate safety check decides whether to redirect a pending grenade throw. */

#ifndef ACTOR_FIRING_PATTERNS_H
#define ACTOR_FIRING_PATTERNS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* Between bursts an actor can try a special attack, also called special fire. special_mode in
   s_character_weapon_settings (character_tag_accessors.h) selects its form. The actor holds the primary
   trigger and releases it when the next burst fires, or it fires that burst with the second barrel.
   special_type holds one of the values below. It selects the conditions for the attempt. */
enum
{
	_special_fire_at_prop = 1,
	_special_fire_delayed = 2,
	_special_fire_gunner = 3
};

struct s_weapon_definition;
struct s_character_weapon_settings;
union vector3f;
struct s_path_node_position;

/* One firing pattern. It sets how fast an actor shoots, how its aim moves during a burst and how long it
   waits between bursts. The firing update blends the character's patterns for its current weapon.
   A burst can start wide of the target. The return sweep moves the aim back toward the target
   over the course of the burst.
   Times are in seconds, angles in radians and lengths in world units. */
struct s_firing_pattern
{
	real firing_rate; /* Primary shots per second. An effective rate below 0.0001 selects continuous fire. */
	real tracking_fraction; /* Fraction of target movement applied to the aim point. */
	real lead_fraction; /* Fraction of the target's predicted movement during the projectile's flight added to the aim point. */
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

CHECK_SIZE(s_firing_pattern, 0x40);
CHECK_OFFSET(s_firing_pattern, minimum_separation_time, 0x28);
CHECK_OFFSET(s_firing_pattern, maximum_separation_time, 0x2c);

/* Returns true if the actor qualifies for a chance roll for this kind of special attack.
   _special_fire_at_prop and _special_fire_gunner require a prop (a known object or swarm) as the firing
   target and a threat at least as high as _threat_perceived. _special_fire_gunner also requires a gunner.
   _special_fire_delayed requires the actor to have no firing target.
   The actor must still track a threat at least as high as _threat_remembered and must have lost
   contact at least 2.5 seconds ago. */
bool __fastcall actor_can_attempt_special_fire(long actor_index, short special_type);

/* Returns true if the actor is in a burst with a prop or point target.
   A blocked firing line does not change the result. */
bool __fastcall actor_is_firing_at_target(long actor_index);

/* Returns the definition of the current weapon or null if the actor has no weapon. */
s_weapon_definition *__fastcall actor_lookup_equipped_weapon_tag(long actor_index);

/* Sets the wait before the first burst and returns true if the actor should enter the delay.
   The wait is random and scales with difficulty. Forced fire and a remembered or reacquiring prop
   clear the delay and return false. Otherwise, if weapon_settings is null, the function sets zero
   ticks and returns true. */
bool __fastcall actor_start_initial_fire_delay(long actor_index, s_character_weapon_settings const *weapon_settings);

/* Draws the wait between bursts in seconds, scales it for the team and stores the result in ticks. */
void __fastcall actor_set_recovery_time(long actor_index, s_firing_pattern const *pattern);

/* Writes the unit's aim within its limits. A gunner uses the weapon holder when available. Some vehicles aim
   straight ahead. */
void __fastcall actor_resolve_aim_direction(long actor_index, vector3f *direction);

/* Returns true if it writes the current weapon's firing pattern to pattern_out.
   Copies a lone pattern or blends the first two, from the first at 0 to the second at 1.
   Without an active weapon or a matching pattern, returns false and leaves pattern_out alone. */
bool __fastcall actor_blend_firing_patterns(long actor_index, real blend, s_firing_pattern *pattern_out);

/* Returns true if the special attack passes its final target check.
   All attacks except gunner attacks pass automatically.
   For a gunner attack the caller must supply an actor with a valid target_prop_ref_index.
   The target must be in a vehicle or be a nonplayer on foot with at least three enemies of the
   gunner within six units of the target. A nearby swarm counts once per creature. */
bool __fastcall actor_can_commit_special_fire(long actor_index, short special_type);

/* Returns true and saves the new grenade destination unless the actor lacks grenade settings or a
   nonhostile actor or player is inside the friendly blast radius. On failure keeps the old destination. */
bool __fastcall actor_try_set_grenade_target(s_path_node_position const *target, long actor_index);

/* Gives the direction, spread and speed of a shot.
   Returns true during a burst or primary-only fire and false in all other states.
   Primary-only fire needs no target. It requests primary fire until the timer expires or firing stops.
   A burst writes direction and spread, keeping the shot within 30 degrees of the weapon.
   Direct shots aim from origin. Ballistic shots use the launch direction and write the optional speed.
   Primary-only fire and failure leave direction, spread and speed alone. On every call the optional object
   receives the burst target's object index for a prop in state _prop_perceived or higher, otherwise NONE. */
bool __fastcall actor_get_shot_aim(
	long actor_index, point3f const *origin, vector3f *direction, real *out_speed, real *out_spread,
	long *out_object);

/* Shifts the point by distance in a random horizontal direction and raises it 1.5 units. Obstructions can
   shorten the shift or keep it at the original height. */
void __fastcall actor_scatter_aim_point(point3f *point, real distance);

#endif
