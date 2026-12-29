/* These functions set a projectile's guidance target, find a launch trajectory, estimate the flight time
   and control initial movement, spin and attachment on impact. They also play impact and detonation
   effects and sounds. A definition is the tag that all shots of a kind share, s_projectile_definition in
   projectile_datum.h. Speeds are in world units per second and flight times in seconds. */

#ifndef PROJECTILES_H
#define PROJECTILES_H

#include "base_definitions.h"

struct s_projectile_target;
union point3f;
union vector3f;
struct s_effect_owner;
struct s_projectile_type_definition_view;

/* The projectile's entry in g_object_type_definition_table, with the callbacks that the object system calls. */
extern s_projectile_type_definition_view g_object_type_projectile;

/* Copies the guidance target. An object index of NONE clears it. */
void __fastcall projectile_set_target(long projectile_index, s_projectile_target const *target);

/* Returns vertical acceleration in air in world units per second squared, negative for a falling shot. */
real __fastcall projectile_get_gravity(long definition_index);

/* Returns flight time in seconds, or 0 for nonpositive launch speed.
   Difficulty scales the speed only if difficulty_scaled is set. */
real __fastcall projectile_get_flight_duration(long definition_index, real distance);

/* Aims straight at the target and always returns true. Writes the unit direction and, if requested,
   the distance, a copy of speed and the flight time. Targets closer than 0.0001 give zero distance
   and an upward direction. Speeds at or below 0.0001 give zero time. */
bool __fastcall projectile_aim_straight(
	real speed, point3f const *origin, point3f const *target, vector3f *direction, real *distance,
	real *speed_out, real *time);

/* Runs one flight tick as soon as the projectile is fired if its definition has flies_at_launch.
   The shot can then hit at once.
   This can detonate the projectile or request its deletion. */
void __fastcall projectile_run_launch_tick(long projectile_index);

/* Adds velocity to a projectile without a parent and adds spin about a random axis by up to a quarter turn
   per second for each unit of the push's strength. Wakes the projectile. A parented shot ignores the push. */
void __fastcall projectile_apply_impulse(long projectile_index, vector3f const *impulse);

/* Plays the detonation sound of a projectile definition, if it has one. */
void __fastcall projectile_play_detonation_sound(
	long definition_index, point3f const *point, vector3f const *forward);

/* Starts the detonation effect at point. Owner is optional. Shots stuck to one target can
   go off together. Their combined effect takes precedence over the airburst effect.
   An airburst occurs when a downward probe finds no surface within reach. Shots at rest,
   with a parent or with zero probe length skip the test and otherwise detonate normally.
   Network playback treats airbursts as ordinary detonations unless combined.
   The four markers face along the shot, against it, down and up. */
void __fastcall projectile_spawn_detonation_effect(
	long definition_index, point3f const *point, vector3f const *forward, s_effect_owner const *owner,
	bool combined, bool airburst);

/* Stops the shot at point and sticks it to an object node or to the world if object_index is NONE.
   The hit location may be null. If the definition combines attached projectiles, both timers restart on
   the matching shots already on that object, up to maximum_attached_count. The new shot records whether it
   reached this limit. Zero means unlimited. Shots that have combined already do not count.
   A seat grenade, which a unit attaches to the vehicle it is boarding, uses seat_grenade_fuse_time.
   Otherwise uses_attachment_timer selects maximum_fuse_time.
   A fuse of at least one tick changes the timer rate but keeps the elapsed fraction.
   Notifies the unit's actor when AI is active. The distributed host reports the attachment of replicated shots. */
void __fastcall projectile_attach_at_impact(
	long projectile_index, long object_index, short node_index, point3f const *point,
	union s_world_location const *location);

/* Finds a launch direction and returns true for a valid arc at the chosen speed or straight aim.
   Only direction is required among the outputs. For an arc, high_arc selects the longer flight.
   The minimum-speed arc is the slowest launch that reaches the target.
   forced_speed takes precedence. Otherwise a positive time_scale can lower speed by scaling
   the minimum-speed arc's flight time. Arc distance is launch speed times flight time.
   Returns false with the minimum-speed arc if the chosen speed fails. If launch velocity
   cannot be normalized, returns false and aims at the target or straight up. Other outputs
   still describe the attempted arc.
   Uses straight aim at speed if scaled world gravity is nonpositive or both horizontal
   distance and height above the origin are at most 0.0001. Straight aim ignores forced_speed
   and time_scale and leaves minimum_speed and both speed components untouched.
   It gives the straight-line distance, or zero for a target closer than 0.0001 units. */
bool __fastcall projectile_solve_ballistic_arc(
	real speed, real gravity_scale, point3f const *origin, point3f const *target, real *minimum_speed,
	real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction, real *speed_out,
	real *time_out, real *distance, real *vertical_speed, real *horizontal_speed);

/* Finds a launch direction for this projectile definition and returns true for straight aim
   or a successful ballistic solution. Returns false with the ballistic solver's fallback
   direction if the chosen arc fails or the launch velocity cannot be normalized.
   Starts with speed_override or the definition's launch speed, adjusted for difficulty
   if difficulty_scaled is set. The ballistic solver can change this speed.
   Only direction is required among the outputs. aims_with_gravity and a positive gravity_scale select
   the ballistic solver. If supplied, linear is false in that case, even if the solver falls back to
   straight aim. Otherwise linear is true and minimum_speed is untouched.
   Flight applies gravity_scale even without aims_with_gravity. */
bool __fastcall projectile_solve_launch_trajectory(
	long definition_index, real const *speed_override, point3f const *origin, point3f const *target,
	real *minimum_speed, real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction,
	real *speed_out, real *time, real *distance, bool *linear);

/* Plays the material's detonation effects and sounds at point within the camera distance limit.
   Owner is optional. Nothing plays if the projectile definition has no material effects tag. */
void __fastcall projectile_play_material_effects(
	long definition_index, point3f const *point, vector3f const *direction, s_effect_owner const *owner,
	short material_index, vector3f const *normal);

/* Replays a projectile impact's effects and sounds. Material effects use the detonation slot
   even when the shot sticks. The projectile can add its own effect through material_effect_index.
   The attached flag binds effects to an object node. Sounds stay at point.
   effect_strength is 1, the damage scale or the angle from the surface after noise divided by a right angle.
   The result is limited to the range from 0 to 1.
   remaining_target_vitality is the shield or body vitality reported by damage, or zero without a reading.
   It can come from a parent that takes damage before the target.
   Both range from 0 to 1.
   With use_attached_effect the projectile's attached effect plays alone, without sounds, if defined.
   The host sends an impact only for an attach or detonate response. Detonation can wait for arming.
   For a replicated target, one with a
   simulation entity that identifies it to other machines, the message asks for the attached effect if the shot
   sticks or has come near rest before the fuse starts. Hits on other objects travel as world impacts
   without this request. */
void __fastcall projectile_play_impact_effects(
	long definition_index, real effect_strength, real remaining_target_vitality, vector3f const *direction,
	point3f const *point, vector3f const *normal, word material_index, bool attached, long object_index,
	long node_index, bool use_attached_effect);

#endif
