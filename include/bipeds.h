/* Describes how a biped moves, jumps, lands, fights and falls. The object callbacks also track
   ground contact, place the biped after a vehicle exit and supply its collision and aiming shapes.
   biped_tick_movement_and_animation prepares the move. biped_late_update handles the results
   after physics. Fallen physics (_biped_physics_ragdoll) governs a dead biped or one that a stun
   knocks down. A biped in this mode can slide on a sphere or become a ragdoll, a body of jointed
   parts. */

#ifndef BIPEDS_H
#define BIPEDS_H

#include "base_definitions.h"

/* k_biped_centered_shape is a mask for biped.physics.flags. _biped_align_to_surface_bit is a bit number.
   A centered shape uses the lower sphere center as its origin. At spawn, a nonflying biped with this
   shape moves one radius along the placement's up axis. */
enum
{
	k_biped_centered_shape = 1,
	_biped_align_to_surface_bit = 3
};

/* Bits of biped_flags in s_biped_record. An ejection through unit_action_finish_forced_dismount
   requests a hard landing. An immediate vehicle exit alone does not set this bit. */
enum
{
	_biped_sprinting_bit = 4,
	_biped_force_hard_landing_bit = 6,
	k_biped_force_hard_landing = 1 << _biped_force_hard_landing_bit
};

/* Turns, skids, jumps and landings share the third contact point with two animation events. */
enum
{
	k_movement_contact_point = 2,
	_effect_pivot = 3
};

union point3f;
union vector3f;
struct s_biped_type_definition_view;

extern s_biped_type_definition_view g_object_type_biped;

/* Applies the unit settings in the scenario placement. */
void __stdcall biped_place(long biped_object_index, byte const *placement);

/* Resets the new biped as on physics detachment and always returns true.
   Ignores the other two arguments. */
bool __stdcall biped_on_create(long biped_object_index, long placement, long out_of_memory_address);

/* Clears flags, landing, stun, crouch, melee target and ground. Restores the default physics mode
   and sets jump_ticks to 0x7f for a jump long ago. */
void __stdcall biped_on_physics_detached(long biped_object_index);

/* Starts a melee lunge at the target, or clears the target for NONE. A biped already in a lunge ignores a
   new target. A player needs a clear view of another biped to start a normal lunge at it. Other objects
   count as seen. A fast lunge skips this check and can force a crouch. */
void __fastcall biped_set_melee_target(long biped_object_index, long target_index, bool fast_lunge);

/* Updates movement and animation and returns true when the object system must keep the biped awake.
   Without a physics component it does nothing and returns false. */
bool __stdcall biped_tick_movement_and_animation(long biped_object_index);

/* Updates crouch, takeoff and ground contact after physics and starts landing recovery.
   Only a biped with a physics component gets these updates and the checks for long fall dialogue
   and kill volumes. A kill volume deals fatal damage when the root object is awake, except on a
   distributed client.
   The movement tick checks for a fatal speed of descent. This function always clears the external
   force flag. */
void __stdcall biped_late_update(long biped_object_index);

/* Marks an external force for this tick and returns the address of the biped's state flags. */
word *__fastcall biped_mark_external_force(long biped_object_index);

/* Writes the lower end center, the distance up to the upper end center and the radius in world units.
   Height follows crouch and is zero for a sphere. */
void __stdcall biped_get_collision_capsule(long object_index, point3f *center, real *height, real *radius);

/* Writes the point that a biped aims from. Mode 0 uses the current eye, at standing height during a forced
   lunge crouch. Modes 1 and 2 use standing and crouching eye height at origin. All three adjust for camera
   pitch and obstructions. Mode 3 adds offsets along forward, horizontal left and world up to origin, in
   that order. */
void __stdcall biped_get_aim_origin(
	point3f *point, long biped_object_index, short mode, point3f const *origin, vector3f const *forward,
	real const *offsets);

/* Writes the bottom point, axis and radius of the capsule used for aim assistance.
   The axis runs from the pelvis to the head. For a sphere, the bottom point is their midpoint
   and the axis is zero. If either node is missing, the axis covers the upper half of the collision
   capsule's axis. The radius is always the tag's autoaim width. */
void __stdcall biped_get_autoaim_capsule(
	point3f *bottom, vector3f *axis, long biped_object_index, real *radius);

/* Writes the last ground point and any requested indices or key (NONE when absent).
   A flyer clears the indices and needs a point buffer. The final write replaces the flyer's
   world position in that buffer with last_ground_position. */
void __fastcall biped_get_ground_location(
	long biped_object_index, long *surface, long *sector_index, point3f *point, long *ground_object_index,
	long *bsp_key);

/* Sets the exiting biped upright and looks for a clear spot near it, then near the vehicle. For a player
   leaving a root vehicle, the first pass requires a spot reachable from the vehicle. The second pass
   drops that restriction. */
void __fastcall biped_place_after_vehicle_exit(long biped_object_index, long vehicle_index);

/* Writes the signed height offset in world units and returns true when there are steps left.
   Add the offset to the physics body's z coordinate to get the biped's z coordinate.
   With no steps, it leaves the output alone and returns false.
   A step is the distance traveled at 0.15 units per second for one tick. */
bool __stdcall biped_get_lunge_height_offset(long biped_object_index, real *height_offset);

/* Ends the biped's ragdoll and rebuilds its physics. If the biped kept its pose, blends it into the airborne
   death animation over 0.267 seconds. place asks for a clear spot afterwards, but the search never runs: it
   also needs a ragdoll mode, which has been cleared by then. */
void __stdcall biped_exit_ragdoll(long biped_object_index, bool place);

/* Starts a stun that lasts for the tag's recovery time, at most 255 ticks. If the tag calls for a fall and
   the stun lasts more than one tick, a biped outside fallen physics falls and gains up to half the duration
   at random. The byte can wrap. */
void __fastcall biped_start_stun(long biped_object_index);

/* Returns true while the stun timer has ticks left. */
bool __fastcall biped_is_stunned(long biped_object_index);

/* Ends the recovery from a landing. */
void __fastcall biped_clear_landing(long biped_object_index);

/* Lets a fallen body go when the platform that carries it is removed, and ends its ragdoll. */
void __fastcall biped_on_platform_removed(long biped_object_index);

/* Applies the jump velocity and returns true on takeoff.
   Raises the speed along the biped's up vector if it falls short of the jump speed relative to the
   platform. Airborne bipeds and hard landings block takeoff. Stun weakens a player's jump.
   An actor on foot can substitute a saved launch velocity. For an actor without a replacement,
   takeoff adds the platform velocity a second time. */
bool __stdcall biped_apply_takeoff_velocity(long biped_object_index);

/* Puts a dying biped into fallen physics and, on entering it, saves the hit if given both a node and a
   direction. placed_dead means that the level places the biped as a corpse. That freezes the grounded death
   pose and blocks ragdoll activation. */
void __stdcall biped_on_death(long biped_object_index, long hit_node_index, point3f const *hit_direction, bool placed_dead);

/* Plays the effect of a step, skid, pivot, jump or landing for a walker whose tag has footstep effects. Uses
   the marker of the contact point or the object position, and the ground or water material. scale applies
   only to the sounds. Without active physics an unattached walker probes down from above its root. */
void __stdcall biped_play_footstep_effect(long biped_object_index, long effect, real scale, long contact_point_index);

/* Returns the physics mode that suits the biped's definition and state, without changing the biped:
   _biped_physics_ragdoll for a dead one, otherwise _biped_physics_flying or _biped_physics_walking. */
long __fastcall biped_get_default_physics_mode(long biped_index);

/* Chooses between two melee targets and returns NONE if neither is reachable.
   If only one is reachable, it wins. If both are reachable, the smaller gap wins unless
   both gaps are below 0.6 units. Then the smaller absolute yaw from aim wins.
   The gap is the distance from the attacker's eye to the target point minus both collision radii,
   with a minimum of zero. A target other than a biped contributes no radius.
   Ties keep previous_index. */
long __stdcall biped_choose_melee_target(long unit_index, long object_index, long previous_index);

#endif
