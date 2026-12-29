/* A unit's speech and named animation channels add weighted poses to a copy of its pose for drawing.
   Both samplers take the render model address, sample all nodes for a NULL node_mask and
   merge the clips' node bits into affected_nodes. */

#ifndef UNIT_ANIMATION_LAYER_SAMPLING_H
#define UNIT_ANIMATION_LAYER_SAMPLING_H

#include "base_definitions.h"

struct s_sound_animation_curve_set;
struct s_animation_state;
struct real_quaternion_transform;

/* Updates the sound layer, which moves the lips, from the curves of a playing sound. time is the position
   in that sound in seconds. Records the sound tag in the layer. If the layer has no periodic animation,
   the curves and the time are not used.
   Each curve gives the weight of the frame with the same number in the periodic animation.
   During a scripted base animation, g_object_globals->filters_sound_curves removes curves 18 to 20
   from the sample, including their previous weights. */
void __fastcall unit_animation_apply_sound_curves(
	long object_index, long sound_tag_index, s_sound_animation_curve_set *curves, real time);

/* Adds the channel blend to the pose. The blend has 13 named poses, called channels. Each has a weight and
   two frames of the same animation. Samples channel n at frame 2n plus the sound layer's weight. If any
   channel contributes, merges the whole clip's node bits into affected_nodes, even for nodes outside
   node_mask. */
void __fastcall unit_animation_channel_blend_sample(
	long object_index, s_animation_state *state, long render_model, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms, byte *affected_nodes);

/* Adds the sound layer to the pose. A layer weight above 0.0001 adds the triggered frame and up to
   twelve weighted frames. Positive weights through 0.0001 just request the clips. At zero weight,
   periodic_frame_countdown values 6 through 1 can show frame 17 of the periodic animation. */
void __fastcall unit_animation_periodic_layer_sample(
	long object_index, s_animation_state *state, long render_model, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms, byte *affected_nodes);

#endif
