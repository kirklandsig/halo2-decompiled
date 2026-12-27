/* These functions set a projectile's guidance target, find a launch trajectory and control
   its initial movement, spin and attachment on impact. They also play impact and detonation
   effects and sounds. Speeds are in world units per second and flight times in seconds. */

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

/* Aims straight at the target and always returns true. Writes the unit direction and, if requested,
   the distance, a copy of speed and the flight time. Targets closer than 0.0001 give zero distance
   and an upward direction. Speeds at or below 0.0001 give zero time. */
bool __fastcall projectile_aim_straight(
	real speed, point3f const *origin, point3f const *target, vector3f *direction, real *distance,
	real *speed_out, real *time);

/* Runs one flight tick as soon as the projectile is fired if its definition has the drifts flag.
   This can detonate the projectile or request its deletion. */
void __fastcall projectile_apply_initial_drift(long projectile_index);

/* Adds velocity to a projectile without a parent and adds spin about a random axis by up to a quarter turn
   per second for each unit of the push's strength. Wakes the projectile. A parented shot ignores the push. */
void __fastcall projectile_apply_impulse(long projectile_index, vector3f const *impulse);

/* Plays the detonation sound of a projectile definition, if it has one. */
void __fastcall projectile_play_detonation_sound(
	long definition_index, point3f const *point, vector3f const *forward);

/* Starts the detonation effect of a projectile definition at point. Combined means that several shots
   stuck to one target go off as one. An airburst means that a downward probe misses every surface
   within its reach. A shot with a parent, a shot at rest or a shot with zero probe length skips
   the probe and counts as an ordinary detonation unless combined.
   Combined shots use combined_detonation_effect_index even for an airburst. Other shots use the
   airburst or ordinary detonation effect. Two markers face along and against the shot. The other
   two point straight down and up. Owner is optional. */
void __fastcall projectile_spawn_detonation_effect(
	long definition_index, point3f const *point, vector3f const *forward, s_effect_owner const *owner,
	bool combined, bool airburst);

/* Stops the shot at point and sticks it to a node or to the world for object_index NONE. The hit
   location may be null. A grenade planted at a vehicle's boarding seat marker uses its own fuse.
   For other shots, uses_attachment_timer selects maximum_fuse_time. A duration of at least one tick
   changes the rate and keeps the elapsed fraction.
   Notifies the unit's actor when AI is active and requests the attachment event. */
void __fastcall projectile_attach_at_impact(
	long projectile_index, long object_index, short node_index, point3f const *point,
	union s_world_location const *location);

/* Finds a launch direction and returns true for a valid arc at the chosen speed or for straight aim.
   Only direction is required among the outputs.
   For an arc, high_arc selects the longer flight. A forced speed takes precedence. Otherwise a
   positive time_scale can lower speed by scaling the flight time of the minimum-speed arc.
   The distance for an arc is launch speed times flight time.
   Returns false with the minimum-speed arc if the chosen speed fails. If the launch direction
   cannot be normalized, returns false and points at the target or straight up.
   Uses straight aim at speed if gravity is nonpositive or both horizontal distance and height
   above the origin are at most 0.0001. Straight aim ignores forced_speed and time_scale.
   It gives the distance from projectile_aim_straight and leaves minimum_speed and both speed
   components untouched. */
bool __fastcall projectile_solve_ballistic_arc(
	real speed, real gravity_scale, point3f const *origin, point3f const *target, real *minimum_speed,
	real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction, real *speed_out,
	real *time_out, real *distance, real *vertical_speed, real *horizontal_speed);

/* Finds a launch direction for this projectile definition and returns true for straight aim
   or a successful ballistic solution. Returns false with the ballistic solver's fallback
   direction if the chosen arc fails or the launch velocity cannot be normalized.
   Uses speed_override or the difficulty-adjusted launch speed.
   Only direction is required among the outputs. The gravity flag and a positive gravity_scale select
   the ballistic solver. If supplied, linear is false in that case, even if the solver falls back to
   straight aim. Otherwise linear is true and minimum_speed is untouched. */
bool __fastcall projectile_solve_launch_trajectory(
	long definition_index, real const *speed_override, point3f const *origin, point3f const *target,
	real *minimum_speed, real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction,
	real *speed_out, real *time, real *distance, bool *linear);

/* Plays the material's detonation effects and sounds at point. Owner is optional. */
void __fastcall projectile_play_material_effects(
	long definition_index, point3f const *point, vector3f const *direction, s_effect_owner const *owner,
	short material_index, vector3f const *normal);

/* Replays the effects and sounds of a projectile impact event. The material effects come from the
   detonation slot even when the shot sticks. The attached flag binds the effects to an object node.
   scale_a comes from damage or the angle of impact. scale_b gives the remaining shield or body
   vitality, or zero without a reading. Both range from 0 to 1. Sounds stay at point.
   With use_attached_effect the definition's attached effect plays alone, without sounds, if it has one.
   A replicated object has a simulation entity that lets other machines identify the object and its
   struck node. Its impact event requests the attached effect when the fuse has not started and the
   shot sticks or has come near rest. Hits on other objects travel as world impacts.
   World impacts never request the attached effect. */
void __fastcall projectile_play_impact_effects(
	long definition_index, real scale_a, real scale_b, vector3f const *direction, point3f const *point,
	vector3f const *normal, word material_index, bool attached, long object_index, long node_index,
	bool use_attached_effect);

#endif
