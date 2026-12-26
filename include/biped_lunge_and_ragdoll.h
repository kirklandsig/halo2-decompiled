/* Melee lunges, the motion and support of fallen bipeds, and the kill volumes that cause fatal falls. */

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

/* A fallen biped keeps this state in the space used for a lunge. Contact updates track the ground
   and any platform ride. Movement updates track speed and choose the collision sphere. */
struct s_biped_ragdoll_state
{
	point3f ground_normal;
	/* The start test reads these counters as booleans. The updates count individual ticks. */
	union
	{
		byte grounded_ticks;
		bool is_grounded;
	};
	byte contact_ticks; /* Contact can continue across a change of support. */
	union
	{
		byte slow_ticks;
		bool is_slow;
	};
	byte fast_ticks;
	byte settled_ticks; /* Excess speed pauses this count. Losing support resets it. */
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
	byte sphere_shape_index; /* Starts at zero and increases as space permits. */
	long platform_object_index; /* Both indices are NONE when detached. */
	long platform_node_index;
	transform4x3f platform_local_transform; /* Pose relative to the supporting node. */
	vector3f previous_platform_velocity; /* Last sample at the biped, in world units per second. */
	long start_time; /* Game tick of ragdoll activation, or NONE. */
	long hit_time; /* Game tick of the hit saved on death, or NONE. */
	long hit_node_index; /* NONE until a hit with a direction is recorded. */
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

/* Clears the target, timing and braking state on entering a lunge. */
void __fastcall biped_lunge_reset(s_ease_state *state);

/* Rotates vector in place about a unit axis by the angle given as sine and cosine. */
void __fastcall rotate_direction(vector3f *vector, const vector3f *axis, real sine, real cosine);

/* Rotates both axes to align up with the support normal. Nearly aligned or exactly opposite vectors leave
   the outputs unchanged. The keep-axes flag bypasses alignment and copies the input axes. */
void __fastcall biped_ragdoll_align_to_ground(
	vector3f *forward, vector3f *up, s_direction_rotation_input *input);

/* Steps the lunge relative to the moving platform supporting the biped, if there is one, and adds the
   platform's velocity to the result. The target's own speed counts for at most 2.5 units per second. */
void __fastcall biped_lunge_update_velocity(s_ease_input *input, s_ease_state *state, s_ease_output *output);

/* Sets the move direction in s_biped_physics_move to forward if the s_ease_input has a lunge
   target at least 0.1 units away. Otherwise leaves it alone. */
void __fastcall biped_lunge_set_step_direction(s_unknown_object *input, s_unknown_output *output);

/* Called when a biped enters the mode of a fallen body. The ground normal starts as straight up. */
void __fastcall biped_ragdoll_reset(s_biped_ragdoll_state *state);

/* Rises from 0 to 1 in the 1.25 seconds after the ragdoll started. biped_ragdoll_scale_joints widens the
   joint limits by what is left. Returns 1 if no ragdoll has started. */
real __fastcall biped_ragdoll_get_settle_fraction(void *ragdoll);

/* Falls from 1 to 0 in the first 0.15 seconds. Returns 0 before activation. */
real __fastcall biped_ragdoll_node_offset_weight(void *ragdoll);

/* Requires static ground with no surface velocity. The biped must be grounded and slow or have
   settled for more than 0.2 seconds. */
bool __fastcall biped_ragdoll_can_start(void *ragdoll);

/* Writes both outputs only for a hit within the last 0.1 seconds. Otherwise returns false. */
bool __fastcall biped_ragdoll_has_recent_hit(void *ragdoll, vector3f *direction, long *node_index);

/* Releases a fallen biped from its platform. If its body left the physics world for the ride, it returns
   with the platform's velocity at the biped's position when that velocity is available. */
void __stdcall biped_ragdoll_detach_platform(void *ragdoll, long object_index);

/* Follows a platform or selects a ground contact from s_biped_physics_input and the body's contacts.
   Updates the airborne flag in the s_biped_physics_result at output. */
void __fastcall biped_ragdoll_update_support(s_biped_ragdoll_state *state, dword *output, byte const *input);

/* Converts s_biped_movement_input into the fallen biped's velocity in s_biped_physics_move. */
void __fastcall biped_ragdoll_update_motion(byte const *input, s_biped_ragdoll_state *state, byte *output);

/* Reserves the state in the game state memory. It is inactive until a map starts. */
void kill_volumes_initialize(void);

/* Drops the game state pointer. */
void kill_volumes_dispose(void);

/* Every kill volume of a new map starts switched on. */
void kill_volumes_begin_map(void);

/* Turns off all kill volume tests until the next map. */
void kill_volumes_end_map(void);

/* Enables the trigger's kill volume. Does nothing for NONE or a trigger without a kill volume. */
void __fastcall kill_volume_clear_disable_flag(long trigger_volume_index);

/* Tests an object against one kill volume per tick, so a result of false says nothing about the others.
   The tick and the object's index choose the volume. Volumes that are switched off are skipped. */
bool __fastcall kill_volume_is_object_inside(long object_index);

#endif
