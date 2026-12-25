/* How an actor aims at its targets: the direction of a weapon's barrel, the choice of a marker on the
   target, and the trajectory, the safety and the release of a grenade throw. */

#ifndef ACTOR_TARGETING_H
#define ACTOR_TARGETING_H

#include "base_definitions.h"

union point3f;
union vector3f;

/* Requires character weapon settings. */
bool __fastcall actor_aim_weapon_barrel(
	long actor_index, long weapon_index, short barrel_index, point3f const *origin, point3f const *target,
	bool high_arc, vector3f *direction, void *flight_time_out, void *distance_out, void *speed_out, void *is_linear_out);

/* Finds the direction and speed with which a grenade of the type reaches the target. */
bool __fastcall actor_solve_grenade_trajectory(
	short type, point3f const *origin, real speed, point3f const *target, real const *limit, bool alternate,
	vector3f *direction, real *speed_out, real *time, vector3f *velocity, real *gravity);

/* Checks whether the point lies within the character's throwing distances. */
bool __fastcall actor_is_grenade_target_valid(
	long actor_index, long prop_ref_index, point3f const *point, long *target);

/* Rejects a nonhostile actor or player inside friendly_radius. */
bool __fastcall actor_is_blast_area_safe(
	long actor_index, point3f const *point, real enemy_radius, real friendly_radius, short *count_out);

/* Skips player bipeds and targets outside weapon range. */
bool __stdcall actor_select_target_marker(long actor_index, long object_index);

/* Computes the launch velocity at release and returns the noticed object or NONE. */
long __fastcall actor_get_grenade_launch_velocity(long actor_index, point3f const *release_origin, vector3f *velocity);

#endif
