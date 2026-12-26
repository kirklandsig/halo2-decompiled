/* Choosing a target and launch trajectory and playing impact and detonation effects.
   Speeds are in world units per second and flight times in seconds. */

#ifndef PROJECTILES_H
#define PROJECTILES_H

#include "base_definitions.h"

struct s_projectile_target;
union point3f;
union vector3f;
struct s_effect_owner;
struct s_object_type_definition_view;

extern s_object_type_definition_view g_object_type_projectile;

/* Copies the guidance target. An object index of NONE clears it. */
void __fastcall projectile_set_target(long projectile_index, s_projectile_target const *target);

/* Returns vertical acceleration in air in world units per second squared, negative for a falling shot. */
real __fastcall projectile_get_gravity(long definition_index);

/* Returns flight time in seconds at the difficulty-adjusted launch speed, or 0 for a nonpositive speed. */
real __fastcall projectile_get_flight_duration(long definition_index, real distance);

/* Writes the unit direction and always returns true. Targets closer than 0.0001 give zero distance
   and an upward direction. Distance, a copy of speed and flight time are optional. Speeds at or
   below 0.0001 give zero time. */
bool __fastcall projectile_aim_straight(
	real speed, point3f const *origin, point3f const *target, vector3f *direction, real *distance,
	real *speed_out, real *time);

/* Moves a projectile whose definition has the drifts flag by a tick as soon as it is fired. */
void __fastcall projectile_apply_initial_drift(long projectile_index);

/* Adds velocity to a projectile without a parent and adds spin about a random axis by up to a quarter turn
   per second for each unit of the push's strength. Wakes the projectile. A parented shot ignores the push. */
void __fastcall projectile_apply_impulse(long projectile_index, vector3f const *impulse);

/* Plays the detonation sound of a projectile definition, if it has one. */
void __fastcall projectile_play_detonation_sound(
	long definition_index, point3f const *point, vector3f const *forward);

/* Chooses the attached effect first, then the airburst effect, otherwise the ordinary detonation.
   All four markers share point and face along normal, down, up and against normal. Owner is optional. */
void __fastcall projectile_spawn_detonation_effect(
	long definition_index, point3f const *point, vector3f const *normal, s_effect_owner const *owner,
	bool attached, bool airburst);

/* Stops the shot at point and sticks it to a node or to the world for object_index NONE. The hit
   location may be null. Applies a new fuse if it lasts at least one tick, notifies the unit's actor
   when AI is active and sends the attachment event. */
void __fastcall projectile_attach_at_impact(
	long projectile_index, long object_index, short node_index, point3f const *point,
	union s_world_location const *location);

/* Chooses the longer flight for high_arc. A forced speed takes precedence. Otherwise a positive
   time_scale can lower speed by scaling the flight time of the minimum-speed arc.
   Only direction is required among the outputs. Distance is launch speed times flight time.
   Returns false with the minimum-speed arc if the chosen speed fails. If the launch direction
   cannot be normalized, returns false and points at the target or straight up.
   Uses straight aim at speed if gravity is nonpositive or both horizontal distance and height
   above the origin are at most 0.0001. This leaves minimum_speed and both speed components untouched. */
bool __fastcall projectile_solve_ballistic_arc(
	real speed, real gravity_scale, point3f const *origin, point3f const *target, real *minimum_speed,
	real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction, real *speed_out,
	real *time_out, real *distance, real *vertical_speed, real *horizontal_speed);

/* Uses speed_override or the difficulty-adjusted launch speed. Returns the chosen solver's result.
   Only direction is required among the outputs. If supplied, linear is false whenever the tag calls
   for the ballistic solver, even if that solver falls back to straight aim. */
bool __fastcall projectile_solve_launch_trajectory(
	long definition_index, real const *speed_override, point3f const *origin, point3f const *target,
	real *minimum_speed, real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction,
	real *speed_out, real *time, real *distance, bool *linear);

/* Plays the material's detonation effects and sounds at point. Owner is optional. */
void __fastcall projectile_play_material_effects(
	long definition_index, point3f const *point, vector3f const *direction, s_effect_owner const *owner,
	short material_index, vector3f const *normal);

/* Plays impact effects and sounds for the hit material. The attached flag binds the effects to an object
   node. The two effect scales come from the hit, each from 0 to 1. Sounds stay at point.
   With alternate, the attached effect replaces all other effects and sounds if it exists. */
void __fastcall projectile_play_impact_effects(
	long definition_index, real scale_a, real scale_b, vector3f const *direction, point3f const *point,
	vector3f const *normal, word material_index, bool attached, long object_index, long node_index, bool alternate);

#endif
