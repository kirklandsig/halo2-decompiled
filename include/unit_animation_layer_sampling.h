/* A unit's speech and named animation channels add weighted poses to its model.
   Both samplers take the render model address, sample all nodes for a NULL node_mask and
   merge the clips' node bits into affected_nodes. */

#ifndef UNIT_ANIMATION_LAYER_SAMPLING_H
#define UNIT_ANIMATION_LAYER_SAMPLING_H

#include "base_definitions.h"

struct s_sound_animation_curve_set;
struct s_animation_state;
struct real_quaternion_transform;

/* Record the playing sound. Only a periodic animation uses the curves and the time in seconds.
   During a scripted animation the curves 18 to 20 are left out if the object globals ask for it. */
void __fastcall unit_animation_apply_sound_curves(
	long object_index, long sound_tag_index, s_sound_animation_curve_set *curves, real time);

/* Adds each weighted channel to the pose and marks the nodes it changes. The sound layer's weight
   selects a point between the channel's two frames. */
void __fastcall unit_animation_channel_blend_sample(
	long object_index, s_animation_state *state, long render_model, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms, byte *affected_nodes);

/* Above 0.0001 add the triggered frame and up to twelve weighted frames. Smaller positive weights
   through 0.0001 just request the clips. At zero, countdown ticks 6 through 1 can show frame 17. */
void __fastcall unit_animation_periodic_layer_sample(
	long object_index, s_animation_state *state, long render_model, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms, byte *affected_nodes);

#endif
