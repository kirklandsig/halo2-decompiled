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
   Each count of ticks stops at 254. grounded_ticks counts ticks in a row with the ground normal less than
   60 degrees from straight up. An inactive body counts as grounded even without a contact.
   slow_ticks counts ticks in a row below 1.5 world units per second or at rest, fast_ticks all others.
   In biped_death_physics.cpp, s_fallen_biped exposes only the start of this state. Its base,
   s_biped_record, ends with ground_normal.i. The extension holds the other two components
   and the grounded_ticks and contact_ticks counters. */
struct s_biped_ragdoll_state
{
	vector3f ground_normal;
	byte grounded_ticks;
	byte contact_ticks; /* Counts ticks with support or an inactive body. Pauses while riding a platform.
	                       Contact can continue across a change of support. */
	byte slow_ticks;
	byte fast_ticks;
	byte settled_ticks; /* Ticks in contact at low speed. Excess speed pauses this count.
	                       It resets if there are no contacts, if a contact
	                       involves a physics component on an object other than the carrier, or if the
	                       biped has no main body. */
	bool is_on_static_ground;
	bool has_surface_velocity;
	byte sphere_shape_index; /* Zero for the small shape. Expansion selects the last clear sphere. */
	long platform_object_index; /* Both indices are NONE when detached. */
	long platform_node_index;
	transform4x3f platform_local_transform; /* Pose relative to the supporting node. */
	vector3f previous_carrier_velocity; /* Last sample of the carrier's velocity at the biped, in world units per second.
	                                       The carrier is the object that may support the biped now. */
	long start_time; /* Game tick of ragdoll activation, or NONE. */
	long hit_time; /* Game tick of the hit saved on death, or NONE. */
	long hit_node_index; /* NONE until a hit with a direction is recorded. */
	vector3f hit_direction;
};
CHECK_OFFSET(s_biped_ragdoll_state, grounded_ticks, 0xc);
CHECK_OFFSET(s_biped_ragdoll_state, platform_object_index, 0x14);
CHECK_OFFSET(s_biped_ragdoll_state, platform_node_index, 0x18);
CHECK_OFFSET(s_biped_ragdoll_state, platform_local_transform, 0x1c);
CHECK_OFFSET(s_biped_ragdoll_state, previous_carrier_velocity, 0x50);
CHECK_OFFSET(s_biped_ragdoll_state, start_time, 0x5c);
CHECK_OFFSET(s_biped_ragdoll_state, hit_time, 0x60);
CHECK_OFFSET(s_biped_ragdoll_state, hit_node_index, 0x64);
CHECK_OFFSET(s_biped_ragdoll_state, hit_direction, 0x68);
CHECK_SIZE(s_biped_ragdoll_state, 0x74);

/* Clears the lunge state, including the distance limit and fast setting.
   When the lunge starts, bipeds.cpp sets the fast setting and limits the distance
   to 0.3 world units if it cannot measure the target gap. */
void __fastcall biped_lunge_reset(s_biped_lunge_state *state);

/* Rotates vector in place about a unit axis by the angle given as sine and cosine. */
void __fastcall rotate_direction(vector3f *vector, const vector3f *axis, real sine, real cosine);

/* Rotates both axes to align up with the support normal. Nearly aligned or exactly opposite vectors leave
   the outputs unchanged. If k_movement_input_rotation_unlocked_flag is set, the function copies the input
   axes without rotating them. */
void __fastcall biped_ragdoll_align_to_ground(
	vector3f *forward, vector3f *up, s_biped_movement_input *input);

/* Computes one tick of lunge velocity and signals when to end the lunge.
   Uses the platform's linear velocity stored in g_object_carrier_list as the frame of reference,
   even if the platform is inactive. Caps the target's speed in that frame at 2.5 world units per second. */
void __fastcall biped_lunge_update_velocity(s_biped_movement_input *input, s_biped_lunge_state *state, s_biped_physics_move *output);

/* Sets the animation direction to forward if the input has a lunge target and requests at least
   0.1 world units. Otherwise leaves it unchanged. For a melee target, the distance is the
   horizontal gap between the nearest points on the biped and the target's root object.
   The search checks every pair of rigid bodies in their physics components. */
void __fastcall biped_lunge_set_step_direction(s_biped_movement_input *input, s_biped_physics_move *output);

/* Clears the state of a biped that enters fallen-body mode: the contact history, the platform attachment and
   the saved hit. Selecting the mode again clears them too. The ground normal starts as straight up. */
void __fastcall biped_ragdoll_reset(s_biped_ragdoll_state *state);

/* Returns how far the ragdoll has settled. The fraction rises from 0 to 1 in the 1.25 seconds after the start.
   biped_ragdoll_scale_joints widens the joint limits by what is left. Returns 1 if no ragdoll has started. */
real __fastcall biped_ragdoll_get_settle_fraction(s_biped_ragdoll_state const *state);

/* Returns the weight of the offset that places the animation nodes below the physics bodies as the ragdoll
   starts. It falls from 1 to 0 in the first 0.15 seconds. Returns 0 if no ragdoll has started. */
real __fastcall biped_ragdoll_node_offset_weight(s_biped_ragdoll_state const *state);

/* Returns true if the biped passes this test for starting a ragdoll on static ground with no
   surface velocity. It must be grounded and slow or have over 0.2 seconds of settling time.
   Rest counts as slow. Excess speed pauses the settling counter. */
bool __fastcall biped_ragdoll_can_start(s_biped_ragdoll_state const *state);

/* Returns true if the age of a hit saved on death is at most 0.1 seconds rounded to whole ticks.
   Only then writes its direction and the node it struck. */
bool __fastcall biped_ragdoll_has_recent_hit(s_biped_ragdoll_state const *state, vector3f *direction, long *node_index);

/* Releases a fallen biped from its platform. If its body left the physics world for the ride, it returns
   with the platform's velocity at the biped's position when that velocity is available. */
void __stdcall biped_ragdoll_detach_platform(s_biped_ragdoll_state *state, long object_index);

/* Updates the fallen biped's support and the airborne flag in s_biped_physics_result at output.
   Follows a platform or, when s_biped_physics_input permits, picks the qualifying contact
   whose normal points closest to straight up. */
void __fastcall biped_ragdoll_update_support(s_biped_ragdoll_state *state, dword *output, byte const *input);

/* Computes the fallen biped's velocity from s_biped_movement_input and writes it to s_biped_physics_move.
   Updates the speed and settling counters. If keeps_small_shape is set, selects the first sphere even
   when can_expand_shape is set. Otherwise, if expansion is allowed and a later sphere fits, switches
   to the last one that fits and rebuilds the physics component. */
void __fastcall biped_ragdoll_update_motion(byte const *input, s_biped_ragdoll_state *state, byte *output);

#endif
