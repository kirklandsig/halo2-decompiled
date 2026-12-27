/* Melee lunges, and the motion and support of fallen bipeds. A fallen biped moves as a single sphere until
   its ragdoll starts, a body of jointed parts. Its support is the ground or the platform under it. */

#ifndef BIPED_LUNGE_AND_RAGDOLL_H
#define BIPED_LUNGE_AND_RAGDOLL_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

struct s_biped_lunge_state;
struct s_biped_movement_input;
struct s_biped_physics_move;

/* A fallen biped keeps this state in the space used for a lunge. Contact updates track the ground
   and any platform ride. Movement updates track speed and choose the collision sphere.
   In biped_death_physics.cpp, s_fallen_biped exposes only the start of this state. Its base,
   s_biped_record, ends with ground_normal.i. The extension holds the other two components
   and the grounded_ticks and contact_ticks counters. */
struct s_biped_ragdoll_state
{
	vector3f ground_normal;
	byte grounded_ticks;
	byte contact_ticks; /* Contact can continue across a change of support. */
	byte slow_ticks;
	byte fast_ticks;
	byte settled_ticks; /* Excess speed pauses this count. It resets if there are no contacts, if a contact
	                       involves a physics component on an object other than the carrier, or if the
	                       biped has no main body. */
	bool is_on_static_ground;
	bool has_surface_velocity;
	byte sphere_shape_index; /* Zero for the small shape. Expansion selects the last clear sphere. */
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

/* Clears the state of a biped that enters lunge mode, including the distance limit and the fast setting.
   bipeds.cpp sets the fast setting when the lunge starts. It sets a distance limit if the lunge
   starts without a target. */
void __fastcall biped_lunge_reset(s_biped_lunge_state *state);

/* Rotates vector in place about a unit axis by the angle given as sine and cosine. */
void __fastcall rotate_direction(vector3f *vector, const vector3f *axis, real sine, real cosine);

/* Rotates both axes to align up with the support normal. Nearly aligned or exactly opposite vectors leave
   the outputs unchanged. If k_movement_input_rotation_unlocked_flag is set, the function copies the input
   axes without rotating them. */
void __fastcall biped_ragdoll_align_to_ground(
	vector3f *forward, vector3f *up, s_biped_movement_input *input);

/* Computes the biped's velocity for one tick of a lunge and asks for the end of lunge mode when it is over.
   On a moving platform the lunge is relative to it. The target's speed counts only up to 2.5 units per second. */
void __fastcall biped_lunge_update_velocity(s_biped_movement_input *input, s_biped_lunge_state *state, s_biped_physics_move *output);

/* Sets the movement animation direction in s_biped_physics_move to forward if the input has a lunge
   target and the requested distance is at least 0.1 world units. Otherwise leaves it alone.
   For a melee target the distance is the horizontal gap between the nearest points on the bodies. */
void __fastcall biped_lunge_set_step_direction(s_biped_movement_input *input, s_biped_physics_move *output);

/* Clears the state of a biped that enters fallen-body mode: the contact history, the platform attachment and
   the saved hit. Selecting the mode again clears them too. The ground normal starts as straight up. */
void __fastcall biped_ragdoll_reset(s_biped_ragdoll_state *state);

/* Returns how far the ragdoll has settled. The fraction rises from 0 to 1 in the 1.25 seconds after the start.
   biped_ragdoll_scale_joints widens the joint limits by what is left. Returns 1 if no ragdoll has started. */
real __fastcall biped_ragdoll_get_settle_fraction(void *ragdoll);

/* Returns the weight of the offset that places the animation nodes below the physics bodies as the ragdoll
   starts. It falls from 1 to 0 in the first 0.15 seconds. Returns 0 if no ragdoll has started. */
real __fastcall biped_ragdoll_node_offset_weight(void *ragdoll);

/* Tells whether the fallen biped lies still enough for its ragdoll to start. That takes static ground with no
   surface velocity. The biped must be grounded and slow, or its settling counter must exceed 0.2 seconds.
   Excess speed pauses the counter. */
bool __fastcall biped_ragdoll_can_start(void *ragdoll);

/* Tells whether the fatal hit came within the last 0.1 seconds. Only then writes its direction and the node
   it struck. */
bool __fastcall biped_ragdoll_has_recent_hit(void *ragdoll, vector3f *direction, long *node_index);

/* Releases a fallen biped from its platform. If its body left the physics world for the ride, it returns
   with the platform's velocity at the biped's position when that velocity is available. */
void __stdcall biped_ragdoll_detach_platform(void *ragdoll, long object_index);

/* Follows a platform or selects a ground contact from s_biped_physics_input and the body's contacts.
   Updates the airborne flag in the s_biped_physics_result at output. */
void __fastcall biped_ragdoll_update_support(s_biped_ragdoll_state *state, dword *output, byte const *input);

/* Computes the fallen biped's velocity from s_biped_movement_input and writes it to s_biped_physics_move.
   Updates the speed and settling counters. If keeps_small_shape is set, selects the first sphere even
   when can_expand_shape is set. Otherwise, if expansion is allowed and a later sphere fits, switches
   to the last one that fits and rebuilds the physics component. */
void __fastcall biped_ragdoll_update_motion(byte const *input, s_biped_ragdoll_state *state, byte *output);

#endif
