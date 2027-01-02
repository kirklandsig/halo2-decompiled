/* Actors choose where to aim a weapon, test the arc and blast of a grenade and adjust the throw at release. */

#ifndef ACTOR_TARGETING_H
#define ACTOR_TARGETING_H

#include "base_definitions.h"

union point3f;
union vector3f;

/* Aim the barrel at the target and return true if the actor has weapon settings and the barrel index is valid.
   Missing settings or an invalid index give false. A barrel without a projectile aims straight
   at the target or straight up if the distance is below 0.0001 units.
   A barrel with a projectile reports success even if the solver falls back to the
   minimum-speed arc, the slowest launch that reaches the target. When two flight times
   are possible, high_arc selects the longer one.
   With aims_with_gravity and positive gravity_scale, range and weapon settings
   choose a time scale. A positive scale multiplies the flight time of the minimum-speed arc.
   A scale of zero requests no adjustment.
   The solver can use it to lower the launch speed. For other shots on foot, use the
   actor's horizontal position and the supplied origin's height.
   Flight time is in seconds and speed in world units per second.
   For an arc, distance_out gives launch speed times flight time. Straight aim gives
   the distance from the firing point to the target, or zero for distances below 0.0001 units.
   is_linear_out is false whenever the ballistic solver runs, even if it aims straight. */
bool __fastcall actor_aim_weapon_barrel(
	long actor_index, long weapon_index, short barrel_index, point3f const *origin, point3f const *target,
	bool high_arc, vector3f *direction, real *flight_time_out, real *distance_out,
	real *speed_out, bool *is_linear_out);

/* Return true if the solver accepts the grenade's launch direction and speed.
   Straight aim succeeds even at zero speed. A fallback direction alone does not count as success.
   Try speed in world units per second. On failure, retry just above the minimum speed if it
   is positive and below speed. A positive time_scale multiplies the flight time of the
   minimum-speed arc. The solver can lower the launch speed to meet that time.
   Pass NULL for no time adjustment. Supplying velocity requires speed_out.
   On success, flight time is in seconds and the optional velocity uses the solved speed.
   The optional gravity is zero for the linear solver. The ballistic solver keeps the
   projectile's gravity even if it aims straight. */
bool __fastcall actor_solve_grenade_trajectory(
	short grenade_type, point3f const *origin, real speed, point3f const *target, real const *time_scale,
	bool high_arc, vector3f *direction, real *speed_out, real *flight_time_out, vector3f *velocity, real *gravity);

/* Return true if the point lies strictly between the grenade range limits and any supplied
   prop is a valid enemy. A prop reference identifies an object or swarm the actor knows about.
   With NONE, only the range test applies. Otherwise the enemy must be alive and the actor
   must perceive it, have just lost it or still need to check its last position.
   Only a valid prop writes target_vehicle_index, which can itself be NONE. */
bool __fastcall actor_is_grenade_target_valid(
	long actor_index, long prop_ref_index, point3f const *point, long *target_vehicle_index);

/* Return false if the search finds a teammate or any other nonhostile actor or player
   inside friendly_radius. Otherwise return true.
   Search actors in nearby groups (clumps) and treat all players as members of the
   AI's player team (k_ai_player_team).
   The optional count includes enemies within enemy_radius, counting a nearby swarm in full.
   It can be partial on failure. */
bool __fastcall actor_is_blast_area_safe(
	long actor_index, point3f const *point, real enemy_radius, real friendly_radius, short *count_out);

/* Return true if the actor selects an aim marker and stores its name in target_marker.
   Markers facing the actor score higher. The previous choice gets a bonus.
   Return false and clear the marker for player bipeds, targets outside marker range
   or no usable marker. The caller sets has_checked_target_marker after either result. */
bool __stdcall actor_select_target_marker(long actor_index, long object_index);

/* Write the velocity at release. Return the target object's index even for a lost or remembered
   prop, or NONE if there is no target reference or the prop is unnoticed.
   A tracking throw can follow a moving target. On foot, a backward throw turns sideways. */
long __fastcall actor_get_grenade_launch_velocity(long actor_index, point3f const *release_origin, vector3f *velocity);

#endif
