/* Projectiles: bullets, rockets, grenades and all else that is fired or thrown. */

#ifndef PROJECTILES_H
#define PROJECTILES_H

#include "base_definitions.h"

struct s_projectile_target;
union point3f;
union vector3f;
struct s_effect_owner;
struct s_object_type_definition_view;

void __fastcall projectile_set_target(long projectile_index, s_projectile_target const *target);

/* Returns the vertical acceleration of a projectile, which is negative for one that falls. */
real __fastcall projectile_get_gravity(long definition_index);

/* Returns flight time in seconds at the difficulty-adjusted launch speed, or 0 for a nonpositive speed. */
real __fastcall projectile_get_flight_duration(long definition_index, real distance);

/* Always returns true. */
bool __fastcall projectile_aim_straight(
	real speed, point3f const *origin, point3f const *target, vector3f *direction, real *distance,
	real *speed_out, real *time);

/* Moves a projectile whose definition has the drifts flag by a tick as soon as it is fired. */
void __fastcall projectile_apply_initial_drift(long projectile_index);

/* Adds velocity to a projectile without a parent and adds spin about a random axis by up to a quarter turn
   per second for each unit of the push's strength. */
void __fastcall projectile_apply_impulse(long projectile_index, vector3f const *impulse);

/* Plays the detonation sound of a projectile definition, if it has one. */
void __fastcall projectile_play_detonation_sound(
	long definition_index, point3f const *point, vector3f const *forward);

/* Starts a projectile's detonation effect at a point, with markers along normal, down, up and against
   normal. */
void __fastcall projectile_spawn_detonation_effect(
	long definition_index, point3f const *point, vector3f const *normal, s_effect_owner const *owner,
	bool attached, bool airburst);

/* Sticks the projectile to an object node or to the world if object_index is NONE. The location argument
   points to the hit's s_location. Notifies the unit's actor when AI is active and sends the attachment
   event. */
void __fastcall projectile_attach_at_impact(
	long projectile_index, long object_index, short node_index, point3f const *point,
	union s_world_location const *location);

/* Solves the high or low arc. */
bool __fastcall projectile_solve_ballistic_arc(
	real speed, real gravity_scale, point3f const *origin, point3f const *target, real *minimum_speed,
	real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction, real *speed_out,
	real *time_out, real *distance, real *vertical_speed, real *horizontal_speed);

/* Uses the supplied speed or the difficulty-adjusted launch speed. */
bool __fastcall projectile_solve_launch_trajectory(
	long definition_index, real const *speed_override, point3f const *origin, point3f const *target,
	real *minimum_speed, real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction,
	real *speed_out, real *time, real *distance, bool *linear);

/* Plays the effects and sounds of a projectile that detonates at a point on a material. effects_index is
   the projectile definition, index the material. */
void __fastcall projectile_play_material_effects(
	long effects_index, point3f const *point, vector3f const *direction, s_effect_owner const *owner,
	short index, vector3f const *normal);

/* Plays impact effects and sounds for material index. The attached flag binds the effects to an object
   node. If alternate is set and the effect at +0xec exists, it replaces all other effects and sounds. */
void __fastcall projectile_play_impact_effects(
	long definition_index, real scale_a, real scale_b, vector3f const *direction, point3f const *point,
	vector3f const *normal, word index, bool attached, long object_index, long node_index, bool alternate);

extern s_object_type_definition_view g_object_type_projectile;

#endif
