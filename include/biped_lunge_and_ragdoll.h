// A lunge follows a moving target. A fallen body can ride a platform or settle on static ground.

#ifndef BIPED_LUNGE_AND_RAGDOLL_H
#define BIPED_LUNGE_AND_RAGDOLL_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

struct s_ease_state;
struct s_direction_rotation_input;
struct s_ease_input;
struct s_ease_output;
struct s_unknown_object;
struct s_unknown_output;

// The fallen state starts at biped offset 0x3ec, where a lunge stores ticks_left.
// Its platform transform is relative to the supporting node. start_time marks ragdoll activation.
struct s_biped_ragdoll_state
{
	point3f ground_normal;
	// The start test reads these counters as booleans. The updates count individual ticks.
	union
	{
		byte grounded_ticks;
		bool is_grounded;
	};
	byte contact_ticks;
	union
	{
		byte slow_ticks;
		bool is_slow;
	};
	byte fast_ticks;
	byte settled_ticks;
	union
	{
		byte is_on_static_ground;
		bool static_ground;
	};
	union
	{
		byte has_surface_velocity;
		bool surface_moves;
	};
	byte sphere_shape_index;
	long platform_object_index;
	long platform_node_index;
	transform4x3f platform_local_transform;
	vector3f previous_platform_velocity;
	long start_time;
	long hit_time;
	long hit_node_index;
	vector3f hit_direction;
};
CHECK_OFFSET(s_biped_ragdoll_state, grounded_ticks, 0xc);
CHECK_OFFSET(s_biped_ragdoll_state, platform_object_index, 0x14);
CHECK_OFFSET(s_biped_ragdoll_state, platform_node_index, 0x18);
CHECK_OFFSET(s_biped_ragdoll_state, platform_local_transform, 0x1c);
CHECK_OFFSET(s_biped_ragdoll_state, previous_platform_velocity, 0x50);
CHECK_OFFSET(s_biped_ragdoll_state, start_time, 0x5c);
CHECK_OFFSET(s_biped_ragdoll_state, hit_time, 0x60);
CHECK_OFFSET(s_biped_ragdoll_state, hit_node_index, 0x64);
CHECK_OFFSET(s_biped_ragdoll_state, hit_direction, 0x68);
CHECK_SIZE(s_biped_ragdoll_state, 0x74);

/* Called when a biped enters the lunge mode. */
void __fastcall biped_lunge_reset(s_ease_state *state);

void __fastcall rotate_direction(vector3f *vector, const vector3f *axis, real sine, real cosine);

/* Rotates both axes to align up with the support normal. Nearly aligned or exactly opposite vectors leave
   the outputs unchanged. The keep-axes flag bypasses alignment and copies the input axes. */
void __fastcall biped_ragdoll_align_to_ground(
	vector3f *forward, vector3f *up, s_direction_rotation_input *input);

/* Steps the lunge relative to the moving platform supporting the biped, if there is one, and adds the
   platform's velocity to the result. The target's own speed counts for at most 2.5 units per second. */
void __fastcall biped_lunge_update_velocity(s_ease_input *input, s_ease_state *state, s_ease_output *output);

/* Lets the animation step forward while the lunge target is at least 0.1 units away. */
void __fastcall biped_lunge_set_step_direction(s_unknown_object *input, s_unknown_output *output);

/* Reserves the state in the game state memory. It is inactive until a map starts. */
void kill_volumes_initialize(void);

void kill_volumes_dispose(void);

/* Every kill volume of a new map starts switched on. */
void kill_volumes_begin_map(void);

void kill_volumes_end_map(void);

/* Switches on the kill volume that belongs to a trigger volume, for hs_evaluate_kill_volume_enable. */
void __fastcall kill_volume_clear_disable_flag(long trigger_volume_index);

/* Called when a biped enters the mode of a fallen body. The ground normal starts as straight up. */
void __fastcall biped_ragdoll_reset(s_biped_ragdoll_state *state);

/* Rises from 0 to 1 in the 1.25 seconds after the ragdoll started; biped_ragdoll_scale_joints widens the
   joint limits by what is left. Returns 1 if no ragdoll has started. */
real __fastcall biped_ragdoll_get_settle_fraction(void *ragdoll);

// Fades the initial node offset over the first 0.15 seconds.
real __fastcall biped_ragdoll_node_offset_weight(void *ragdoll);

/* Whether a fallen biped may become a ragdoll: it lies on static ground that has no velocity of its own,
   and it either rests on it and is slow or has been settled for more than 0.2 seconds. */
bool __fastcall biped_ragdoll_can_start(void *ragdoll);

// Return the node and direction of a hit within the last 0.1 seconds.
bool __fastcall biped_ragdoll_has_recent_hit(void *ragdoll, vector3f *direction, long *node_index);

/* Tests an object against one kill volume per tick, so a result of false says nothing about the others.
   The tick and the object's index choose the volume. Volumes that are switched off are skipped. */
bool __fastcall kill_volume_is_object_inside(long object_index);

/* Releases a fallen biped from its platform. If its body left the physics world for the ride, it returns
   with the platform's velocity at the biped's position when that velocity is available. */
void __stdcall biped_ragdoll_detach_platform(void *ragdoll, long object_index);

/* Tracks support for a fallen biped using s_biped_physics_input. */
void __fastcall biped_ragdoll_update_support(s_biped_ragdoll_state *state, dword *output, byte const *input);

/* Converts s_biped_movement_input into the fallen biped's velocity in s_biped_physics_move. */
void __fastcall biped_ragdoll_update_motion(byte const *input, s_biped_ragdoll_state *state, byte *output);

#endif
