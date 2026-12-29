// @flags /O2 /arch:SSE /Gr
/* Samples a playing sound's animation curves and adds two animation layers to a copy of the unit's
   pose for drawing. The game keeps the original pose. Both layers belong to s_unit_animation_control
   in unit_animation_access.h. unit_animation_apply_sound_curves updates the stored weights of the
   sound layer (periodic_layer), which moves the lips. The other layer, channel_blend, fades between
   13 named poses of two frames each. The sound layer's weight selects the point between those frames. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_script_functions.h"
#include "unit_animation_layer_sampling.h"
#include "unit_animation_access.h"
#include "object_base_type.h"
#include "object_tag_definitions.h"
#include "animation_state.h"
#include "bitstream_vectors.h"
#include <math.h>
#include "unit_animation_layers.h"
#include "animation_frame_motion.h"
#include "animation_playback_sampling.h"

enum
{
	k_periodic_peak_countdown = 3,
	k_periodic_idle_frame = 17 /* shown for a moment now and then while the unit is silent */
};
#define k_periodic_idle_frame_position 17.0f

#define k_periodic_rise_step 0.25f
#define k_periodic_fall_step (1.0f / 3.0f)
#define k_lipsync_default_attack 0.95f
#define k_frames_per_blend_channel 2.0f

// This view of s_unit_animation_control stops at the sound tag in its periodic layer.
// The animation index and sound tag have separate fields to match the original's code.
// This defers taking the layer's address until after the scripted animation test.
struct s_sound_animation_view
{
	byte unknown00[0x30];
	byte periodic_layer[6];
	short periodic_animation_index;
	long sound_tag_index;
};
CHECK_OFFSET(s_sound_animation_view, periodic_layer, 0x30);
CHECK_OFFSET(s_sound_animation_view, periodic_animation_index, 0x36);
CHECK_OFFSET(s_sound_animation_view, sound_tag_index, 0x38);

// Drives the unit's sound layer with the curves of a sound it plays, at a time in seconds in that sound.
// Curve n gives the weight of frame n of periodic_animation. The definition's attack_weight is the
// fraction of the way from the previous weights to the new ones. If it is not above zero, 0.95 is used.
// Without a periodic animation the function only stores the sound tag.
// During a scripted base animation, filters_sound_curves makes curves 18 through 20 blend toward zero.
// Cutscenes set this flag at the start and clear it at the end. Scripts can also change it.
// @retail 0x10e480
void unit_animation_apply_sound_curves(long object_index, long sound_tag_index, s_sound_animation_curve_set *curves, real time)
{
	s_animated_unit *object = ANIMATED_UNIT_GET(object_index);
	s_sound_animation_view *control = (s_sound_animation_view *)UNIT_ANIMATION_CONTROL(object);
	s_unit_definition *definition = (s_unit_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	real blend = k_lipsync_default_attack;

	if (definition->unit.lipsync.attack_weight > 0.0f)
	{
		blend = definition->unit.lipsync.attack_weight;
	}
	control->sound_tag_index = sound_tag_index;
	if (control->periodic_animation_index != NONE)
	{
		bool filter_scripted_curves = false;

		if (g_object_globals->filters_sound_curves && unit_has_scripted_base_animation(object_index))
		{
			filter_scripted_curves = true;
		}
		unit_animation_sound_curves_blend(curves,
			(s_unit_animation_periodic_layer *)control->periodic_layer,
			time, blend, filter_scripted_curves);
	}
}

// The pose reader reads the frame numbers and weights as plain char. This view starts at
// s_unit_animation_periodic_layer::frames and reaches blend_weights immediately after it.
// The layer itself declares both arrays as signed char. The separate view keeps frames as
// the base address for both tables to match the original's code.
struct s_sound_animation_sample_tables
{
	char frames[k_lipsync_sample_count];
	char blend_weights[k_lipsync_sample_count];
};
CHECK_SIZE(s_sound_animation_sample_tables, 0x18);

// Marks the nodes that a clip moves. This view of s_animation_data adds only the call.
struct s_animation_node_mark_view : s_animation_data
{
	__forceinline void unit_animation_merge_node_flags(byte *affected_nodes)
	{
		animation_merge_node_flags((s_animation_motion_data *)this, affected_nodes);
	}
};

// Adds the channel blend to the pose: each named pose that has a weight, at a point between its two frames that
// the sound layer's weight selects. Marks the clip's nodes in affected_nodes even where the mask excludes them.
// @retail 0x10ec00
void unit_animation_channel_blend_sample(long object_index, s_animation_state *state, long render_model, dword const *node_mask,
	long node_count, real_quaternion_transform *transforms, byte *affected_nodes)
{
	s_animated_unit *object = ANIMATED_UNIT_GET(object_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(object);
	c_animation_in_graph animation_id = control->channel_blend.animation;
	if (animation_id.index != NONE)
	{
		c_animation_channel channel;
		if (state->channel_play(&channel, animation_id, k_channel_interpolates_flag))
		{
			s_animation *animation = NULL;
			if (channel.animation_id.index != NONE)
				animation = animation_graph_resolve_and_request(graph_tag_get(channel.graph_tag_index), channel.animation_id);
			bool sampled = false;
			for (long slot = 0; slot < k_unit_animation_blend_channel_count; slot++)
			{
				real frame = slot * k_frames_per_blend_channel + control->periodic_layer.layer_weight;
				if (frame >= 0.0f && frame < animation->frame_count && control->channel_blend.weights[slot])
				{
					real weight = control->channel_blend.weights[slot] * g_unit_animation_channel_weight_scale;
					channel.set_frame_position(frame);
					channel.sample((void const *)render_model, weight, node_mask, node_count, transforms, 0, object_index);
					sampled = true;
				}
			}
			if (sampled)
			{
				s_animation_node_mark_view clip;
				animation_graph_get_codec_input(&clip, graph_tag_get(channel.graph_tag_index), channel.animation_id);
				clip.unit_animation_merge_node_flags(affected_nodes);
			}
		}
	}
}

// Adds the sound layer to the pose: frame zero of triggered_animation and up to twelve weighted frames of
// periodic_animation, all scaled by the layer weight. A positive layer weight at or below 0.0001 only requests
// the animations. At zero weight, frame 17 fades in for countdown values 6 through 3 and out for 2 and 1.
// @retail 0x10e530
void unit_animation_periodic_layer_sample(long object_index, s_animation_state *state, long render_model, dword const *node_mask,
	long node_count, real_quaternion_transform *transforms, byte *affected_nodes)
{
	s_animated_unit *object = ANIMATED_UNIT_GET(object_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(object);
	if (control->periodic_layer.layer_weight > k_real_epsilon)
	{
		// The triggered pose comes before the individual lip movements.
		c_animation_channel channel;
		c_animation_in_graph animation_id = control->periodic_layer.triggered_animation;
		if (animation_id.index != NONE && state->channel_play(&channel, animation_id, 0))
		{
			channel.set_frame_position(0.0f);
			channel.sample((void const *)render_model, control->periodic_layer.layer_weight, node_mask,
				node_count, transforms, 0, object_index);
			s_animation_node_mark_view clip;
			c_animation_channel_data_get(&channel, &clip);
			clip.unit_animation_merge_node_flags(affected_nodes);
		}

		// Each retained sound curve selects a frame. The test below accepts weights of either sign, but
		// animation_sample_clip_nodes ignores a negative one, so it leaves the pose unchanged.
		animation_id = control->periodic_layer.periodic_animation;
		if (animation_id.index != NONE && state->channel_play(&channel, animation_id, 0))
		{
			c_animation_channel const &playing = channel;
			s_animation *animation = playing.animation_channel_get_clip();
			bool sampled = false;
			s_sound_animation_sample_tables const *tables =
				(s_sound_animation_sample_tables const *)control->periodic_layer.frames;
			for (long sample = 0; sample < k_lipsync_sample_count; sample++)
			{
				real weight = tables->blend_weights[sample] * g_unit_animation_periodic_weight_scale;
				weight *= control->periodic_layer.layer_weight;
				long sample_frame = (char)control->periodic_layer.frames[sample];
				if (sample_frame < animation->frame_count && !(fabs(weight) < k_real_epsilon))
				{
					channel.set_frame_position((real)sample_frame);
					channel.sample((void const *)render_model, weight, node_mask, node_count, transforms, 0, object_index);
					sampled = true;
				}
			}
			// Even a negative weight can mark the clip's nodes.
			if (sampled)
			{
				s_animation_node_mark_view clip;
				c_animation_channel_data_get(&channel, &clip);
				clip.unit_animation_merge_node_flags(affected_nodes);
			}
		}
	}
	else if (control->periodic_layer.layer_weight != 0.0f)
	{
		// A tiny weight requests both clips without changing the pose.
		if (control->periodic_layer.triggered_animation.index != NONE)
			state->animation_touch(control->periodic_layer.triggered_animation);
		if (control->periodic_layer.periodic_animation.index != NONE)
			state->animation_touch(control->periodic_layer.periodic_animation);
	}
	else if (control->periodic_layer.periodic_animation.index != NONE && control->periodic_frame_countdown > 0 &&
		control->periodic_frame_countdown < k_periodic_frame_countdown_limit)
	{
		// Between sounds, frame 17 reaches full weight with three ticks left.
		c_animation_channel channel;
		if (state->channel_play(&channel, control->periodic_layer.periodic_animation, 0) &&
			channel.animation_channel_get_clip()->frame_count > k_periodic_idle_frame)
		{
			real weight = control->periodic_frame_countdown >= k_periodic_peak_countdown ?
				(k_periodic_frame_countdown_limit - control->periodic_frame_countdown) * k_periodic_rise_step :
				control->periodic_frame_countdown * k_periodic_fall_step;
			c_animation_channel *playing = &channel;
			playing->set_frame_position(k_periodic_idle_frame_position);
			playing->sample((void const *)render_model, weight, node_mask, node_count, transforms, 0, object_index);
			s_animation_node_mark_view clip;
			c_animation_channel_data_get(playing, &clip);
			clip.unit_animation_merge_node_flags(affected_nodes);
		}
	}
}
