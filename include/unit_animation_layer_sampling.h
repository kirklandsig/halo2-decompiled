/* Sampling and blending the animation layers of a unit. */

#ifndef UNIT_ANIMATION_LAYER_SAMPLING_H
#define UNIT_ANIMATION_LAYER_SAMPLING_H

#include "base_definitions.h"

struct s_vibration_curve_set;
struct s_animation_state;
struct real_quaternion_transform;

/* Drives the unit's sound layer with the curves of a sound it plays, at a time in seconds in that sound.
   During a scripted animation the curves 18 to 20 are left out if the object globals ask for it. */
void __fastcall unit_animation_apply_sound_curves(
	long object_index, long tag_index, s_vibration_curve_set *curves, real time);

/* Adds each weighted channel to the pose and marks affected nodes in dest. The sound layer's weight
   selects a point between the channel's two frames. The parameter named unused passes the render model
   to the sampler. */
void __fastcall unit_animation_channel_blend_sample(
	long object_index, s_animation_state *state, long unused, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms, byte *dest);

/* Adds the base frame and up to twelve weighted frames to the pose and marks affected nodes in dest. */
void __fastcall unit_animation_periodic_layer_sample(
	long object_index, s_animation_state *state, long unused, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms, byte *dest);

#endif
