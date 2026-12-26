/* How a biped moves, jumps, lands, fights and falls. The object callbacks also track ground contact,
   place the biped after a vehicle exit and supply its collision and aiming shapes. */

#ifndef BIPEDS_H
#define BIPEDS_H

#include "base_definitions.h"

/* A centered shape uses the lower sphere center as its origin. At spawn, a nonflying biped with
   this shape moves one radius along the placement's up axis. */
enum
{
	k_biped_centered_shape = 1,
	_biped_align_to_surface_bit = 3
};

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

/* Resets the new biped as on physics detachment. Ignores placement and failed and always returns true. */
bool __stdcall biped_on_create(long biped_object_index, long placement, long failed);

/* Clears flags, landing, stun, crouch, melee target and ground. Restores the default physics mode
   and sets jump_ticks to 0x7f for a jump long ago. */
void __stdcall biped_on_physics_detached(long biped_object_index);

/* NONE clears the target. Otherwise an existing lunge ignores a new target. A player needs a clear
   view to start a normal lunge. A fast lunge skips this check and can force a crouch. */
void __fastcall biped_set_melee_target(long biped_object_index, long target_index, bool fast_lunge);

/* Updates movement and animation and reports activity this tick. Does nothing and returns false
   without a physics component. */
bool __stdcall biped_tick_movement_and_animation(long biped_object_index);

/* After physics, checks for fatal falls, updates crouch, takeoff and ground contact, and starts
   landing recovery. Always clears the external force flag. */
void __stdcall biped_late_update(long biped_object_index);

/* Marks an external force for this tick and returns the address of the biped's state flags. */
word *__fastcall biped_mark_external_force(long biped_object_index);

/* Writes the lower end center, the distance up to the upper end center and the radius in world units.
   Height follows crouch and is zero for a sphere. */
void __stdcall biped_get_collision_capsule(long object_index, point3f *center, real *height, real *radius);

/* Mode 0 uses the current eye, at standing height during a forced lunge crouch. Modes 1 and 2 use
   standing and crouching eye height at origin. All three adjust for camera pitch and obstructions.
   Mode 3 adds offsets along forward, horizontal left and world up to origin, in that order. */
void __stdcall biped_get_aim_origin(
	point3f *point, long biped_object_index, short mode, point3f const *origin, vector3f const *forward,
	real const *offsets);

/* Uses the pelvis and head for the aim capsule, or their midpoint and a zero axis for a sphere.
   Without both nodes, uses the upper half of the collision capsule. The radius is the tag's autoaim width. */
void __stdcall biped_get_autoaim_capsule(
	point3f *bottom, vector3f *axis, long biped_object_index, real *radius);

/* Writes the last ground point and any requested indices or key (NONE when absent). A flyer clears the
   indices and needs a point buffer even though the last contact replaces its world position. */
void __fastcall biped_get_ground_location(
	long biped_object_index, long *surface, long *sector_index, point3f *point, long *ground_object_index,
	long *bsp_key);

/* Sets the exiting biped upright and looks for a clear spot near it, then near the vehicle. For a player
   leaving a root vehicle, the first pass requires a spot reachable from the vehicle. The second pass
   drops that restriction. */
void __fastcall biped_place_after_vehicle_exit(long biped_object_index, long vehicle_index);

/* Writes the signed height to add to the physics body's z coordinate to get the biped's, in world
   units. With no steps, leaves the output alone and returns false.
   A step is the distance traveled at 0.15 units per second for one tick. */
bool __stdcall biped_get_lunge_height_offset(long biped_object_index, real *height_offset);

/* If the biped kept its pose, blends it into the airborne death animation over 0.267 seconds.
   Clears ragdoll mode before rebuilding the physics. The placement test requires both place
   and a nonzero ragdoll mode after the rebuild. */
void __stdcall biped_exit_ragdoll(long biped_object_index, bool place);

/* Caps the initial stun at 255 ticks. If the tag calls for a fall and the stun lasts more than one tick,
   a biped outside ragdoll mode falls and gains up to half the duration at random. The byte can wrap. */
void __fastcall biped_start_stun(long biped_object_index);

bool __fastcall biped_is_stunned(long biped_object_index);
void __fastcall biped_clear_landing(long biped_object_index);

/* Lets a fallen body go when the platform that carries it is removed, and ends its ragdoll. */
void __fastcall biped_on_platform_removed(long biped_object_index);

/* Raises the biped's speed along its up vector to its jump speed, measured against the platform it stands
   on. Airborne bipeds and hard landings block takeoff. Stun weakens a player's jump. An actor on foot
   can substitute a saved launch velocity. Returns true on takeoff. */
bool __stdcall biped_apply_takeoff_velocity(long biped_object_index);

/* On entering fallen physics, saves the hit if given both a node and a direction. A knockdown freezes
   the grounded death pose and blocks ragdoll activation. */
void __stdcall biped_on_death(long biped_object_index, long hit_node_index, point3f const *hit_direction, bool knocked);

/* Only walkers with footstep effects play them. Uses the foot marker or object position and the ground
   or water material. Without active physics an unattached walker probes down from above its root. */
void __stdcall biped_play_footstep_effect(long biped_object_index, long effect, real scale, long contact_point_index);

/* Takes the biped object index. Dead bipeds return to mode 3, flyers to mode 2 and walkers to mode 1. */
long __fastcall biped_get_default_physics_mode(long biped_index);

/* Returns the nearer reachable target or NONE. When both are closer than 0.6 units, prefers the smaller
   yaw from aim. Ties keep previous_index. */
long __stdcall biped_choose_melee_target(long unit_index, long object_index, long previous_index);

#endif
