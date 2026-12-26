/* The biped object type: its definition g_object_type_biped and its larger callbacks, with the helpers for
   movement, jumping and landing, falls, melee lunges, ragdolls, the ground below a biped and its
   animation. */

#ifndef BIPEDS_H
#define BIPEDS_H

#include "base_definitions.h"

union point3f;
union vector3f;
struct s_biped_type_definition_view;

// A centered shape starts one radius above the spawn point. Its capsule already starts at that height.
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

// Turns, skids, jumps and landings share the third contact point with two animation events.
enum
{
	k_movement_contact_point = 2,
	_effect_pivot = 3
};

// Apply the unit settings in the scenario placement.
void __stdcall biped_place(long biped_object_index, byte const *placement);

/* Gives a new biped the same clean state as one whose physics is detached. */
bool __stdcall biped_on_create(long biped_object_index, long placement, long failed);

/* Clears the biped's state: flags, landing, stun, crouch, melee target and ground, and returns it to its
   default physics mode. A jump_ticks of 0x7f stands for a jump long ago. */
void __stdcall biped_on_physics_detached(long biped_object_index);

/* Starts a melee lunge or clears the target when given NONE. */
void __fastcall biped_set_melee_target(long biped_object_index, long target_index, bool fast_lunge);

/* Updates movement and animation each tick and returns whether the biped needs more updates. */
bool __stdcall biped_tick_movement_and_animation(long biped_object_index);

// After physics, test for takeoff and ground contact and start recovery on landing.
void __stdcall biped_late_update(long biped_object_index);

/* Tells the biped that a force from outside, such as a phantom volume, acts on it in this tick. */
word *__fastcall biped_mark_external_force(long biped_object_index);

/* The collision capsule of a biped: the center of its lower end, the distance from there up to the center
   of its upper end, and its radius. */
void __stdcall biped_get_collision_capsule(long object_index, point3f *center, real *height, real *radius);

/* Exposes the current eye, standing eye, crouching eye and offset modes of biped_eye_point. */
void __stdcall biped_get_aim_origin(
	point3f *point, long biped_object_index, short mode, point3f const *origin, vector3f const *forward,
	real const *offsets);

/* The capsule for aim assistance: its bottom point, the vector to its top and its radius, the definition's
   autoaim width. */
void __stdcall biped_get_autoaim_capsule(
	point3f *bottom, vector3f *axis, long biped_object_index, real *radius);

/* Returns the ground surface, pathfinding sector, point, object and collision model key. */
void __fastcall biped_get_ground_location(
	long biped_object_index, long *surface, long *sector_index, point3f *point, long *ground_object_index,
	long *bsp_key);

/* Sets the exiting biped upright and looks for a clear spot near it, then near the vehicle. For a player
   leaving a root vehicle, the first pass requires a spot reachable from the vehicle. The second pass
   drops that restriction. */
void __fastcall biped_place_after_vehicle_exit(long biped_object_index, long vehicle_index);

/* Returns the height offset in world units, or false when there is none. A step is the distance
   traveled at 0.15 units per second for one tick. */
bool __stdcall biped_get_lunge_height_offset(long biped_object_index, real *height_offset);

/* Rebuilds the biped and blends a stored pose into the airborne animation over 0.267 seconds. */
void __stdcall biped_exit_ragdoll(long biped_object_index, bool place);

/* Caps the initial stun at 255 ticks. With definition bit 10, a stun longer than one tick makes a biped
   outside mode 3 fall and adds a random bonus of up to half the duration. The byte can wrap. */
void __fastcall biped_start_stun(long biped_object_index);

bool __fastcall biped_is_stunned(long biped_object_index);
void __fastcall biped_clear_landing(long biped_object_index);

/* Lets a fallen body go when the platform that carries it is removed, and ends its ragdoll. */
void __fastcall biped_on_platform_removed(long biped_object_index);

/* Raises the biped's speed along its up vector to its jump speed, measured against the platform it stands
   on. Stun makes a player's jump weaker. An actor may change the jump or refuse it. Returns whether the
   biped jumped. */
bool __stdcall biped_apply_takeoff_velocity(long biped_object_index);

/* Gives a dying biped the physics of a fallen body. */
void __stdcall biped_on_death(long biped_object_index, long hit_node_index, point3f const *hit_direction, bool knocked);

// Play a movement effect using the material under the walker.
void __stdcall biped_play_footstep_effect(long biped_object_index, long effect, real scale, long contact_point_index);

/* Takes the biped object index. Dead bipeds return to mode 3, flyers to mode 2 and walkers to mode 1. */
long __fastcall biped_get_default_physics_mode(long biped_index);

/* Chooses between targets that pass biped_melee_target_is_reachable. */
long __stdcall biped_choose_melee_target(long unit_index, long object_index, long previous_index);

extern s_biped_type_definition_view g_object_type_biped;

#endif
