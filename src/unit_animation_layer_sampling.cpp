// @flags /O2 /arch:SSE /Gr
/* Adds two animation layers to a copy of the unit's pose for drawing (unit_animation_access.h).
   A playing sound drives one layer and sets the blend between each pair of frames in the other.
   The game keeps the original pose. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_script_functions.h"
#include "unit_animation_layer_sampling.h"
#include "object_default_placement.h"
#include "unit_animation_layers.h"
#include "animation_frame_motion.h"
#include "animation_playback_sampling.h"

struct s_object_globals;

struct s_sound_animation_curve_set;

/* The unit stores the offset of its animation control. */
struct s_sound_animation_object_view
{
	long definition_index;
	byte unknown04[0x33e - 4];
	short animation_control_offset;
};

struct s_sound_animation_object_header
{
	byte unknown00[8];
	s_sound_animation_object_view *object;
};

/* The sound curves write an s_sound_animation_output starting at output. The periodic animation index selects the
   periodic animation whose frames the curves control. */
struct s_sound_animation_view
{
	byte unknown00[0x30];
	byte output[6];
	short periodic_animation_index;
	long sound_tag_index;
};

/* The unit definition sets how much of each new curve value to use. Nonpositive values select 0.95. */
struct s_sound_animation_definition_view
{
	byte unknown00[0x1e4];
	real blend;
};

struct s_sound_animation_globals_view
{
	byte unknown00[0x81];
	bool enabled;
};

// Drives the unit's sound layer with the curves of a sound it plays, at a time in seconds in that sound.
// During a scripted animation the curves 18 to 20 are left out if the object globals ask for it.
// @retail 0x10e480
void unit_animation_apply_sound_curves(long object_index, long tag_index, s_sound_animation_curve_set *curves, real time)
{
	s_sound_animation_object_view *object = ((s_sound_animation_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_sound_animation_view *sound_layer = (s_sound_animation_view *)((byte *)object + object->animation_control_offset);
	s_sound_animation_definition_view *definition = (s_sound_animation_definition_view *)g_tag_instances[object->definition_index & 0xffff].bytes;
	real blend = 0.95f;

	if (definition->blend > 0.0f)
	{
		blend = definition->blend;
	}
	sound_layer->sound_tag_index = tag_index;
	if (sound_layer->periodic_animation_index != NONE)
	{
		bool skip_special = false;

		if (((s_sound_animation_globals_view *)g_object_globals)->enabled && unit_is_playing_scripted_animation(object_index))
		{
			skip_special = true;
		}
		unit_animation_sound_curves_blend(curves, (s_sound_animation_output *)sound_layer->output, time, blend, skip_special);
	}
}

#include "animation_state.h"

/* Each entry pairs a periodic animation frame with a signed weight in units of 1/128. */
struct s_sound_animation_sample_tables
{
	char frames[12];
	char signed_weights[12];
};

/* The animation control as the sampling reads it: the sound layer from base_animation to tables, then the
   channel blend. */
struct s_sound_animation_sample_view
{
	byte unknown00[2];
	byte countdown;
	byte unknown03[0x30 - 3];
	c_animation_in_graph base_animation;
	c_animation_in_graph weighted_animation;
	byte unknown38[8];
	real layer_weight;
	s_sound_animation_sample_tables tables;
	c_animation_in_graph animation_id;
	byte unknown60[0x6e - 0x60];
	byte weights[13];
};

struct s_animation_node_mark_view : s_animation_data
{
	__forceinline void unit_animation_merge_node_flags(byte *out)
	{
		animation_merge_node_flags((s_animation_motion_data *)this, out);
	}
};

// Adds each weighted channel to the pose and marks affected nodes in dest. The sound layer's weight
// selects a point between the channel's two frames.
// @retail 0x10ec00
void unit_animation_channel_blend_sample(long object_index, s_animation_state *state, long render_model, dword const *node_mask,
	long node_count, real_quaternion_transform *transforms, byte *dest)
{
	s_sound_animation_object_view *object = ((s_sound_animation_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_sound_animation_sample_view *sound_layer = (s_sound_animation_sample_view *)((byte *)object + object->animation_control_offset);
	c_animation_in_graph animation_id = sound_layer->animation_id;
	if (animation_id.index != NONE)
	{
		c_animation_channel channel;
		if (state->channel_play(&channel, animation_id, 0x40))
		{
			s_animation *animation = NULL;
			if (channel.animation_id.index != NONE)
				animation = animation_graph_resolve_and_request(graph_tag_get(channel.graph_tag_index), channel.animation_id);
			bool sampled = false;
			for (long i = 0; i < 13; i++)
			{
				real frame = i * 2.0f + sound_layer->layer_weight;
				if (frame >= 0.0f && frame < animation->frame_count && sound_layer->weights[i])
				{
					real weight = sound_layer->weights[i] * g_unit_animation_channel_weight_scale;
					channel.set_frame_position(frame);
					channel.sample((void const *)render_model, weight, node_mask, node_count, transforms, 0, object_index);
					sampled = true;
				}
			}
			if (sampled)
			{
				s_animation_node_mark_view data;
				animation_graph_get_codec_input(&data, graph_tag_get(channel.graph_tag_index), channel.animation_id);
				data.unit_animation_merge_node_flags(dest);
			}
		}
	}
}

#include <math.h>

// Adds the base frame and up to twelve weighted frames to the pose and marks affected nodes in dest.
// A positive layer weight at or below 0.0001 only requests the animations. At zero weight, frame 17
// fades in for countdown values 6 through 3 and out for 2 and 1.
// @retail 0x10e530
void unit_animation_periodic_layer_sample(long object_index, s_animation_state *state, long render_model, dword const *node_mask,
	long node_count, real_quaternion_transform *transforms, byte *dest)
{
	s_sound_animation_object_view *object = ((s_sound_animation_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_sound_animation_sample_view *sound_layer = (s_sound_animation_sample_view *)((byte *)object + object->animation_control_offset);
	if (sound_layer->layer_weight > 0.0001f)
	{
		c_animation_channel channel;
		c_animation_in_graph animation_id = sound_layer->base_animation;
		if (animation_id.index != NONE && state->channel_play(&channel, animation_id, 0))
		{
			channel.set_frame_position(0.0f);
			channel.sample((void const *)render_model, sound_layer->layer_weight, node_mask, node_count, transforms, 0, object_index);
			s_animation_node_mark_view data;
			c_animation_channel_data_get(&channel, &data);
			data.unit_animation_merge_node_flags(dest);
		}
		animation_id = sound_layer->weighted_animation;
		if (animation_id.index != NONE && state->channel_play(&channel, animation_id, 0))
		{
			c_animation_channel const &playing = channel;
			s_animation *animation = playing.animation_channel_get_clip();
			bool sampled = false;
			s_sound_animation_sample_tables const *tables = &sound_layer->tables;
			for (long i = 0; i < 12; i++)
			{
				real weight = tables->signed_weights[i] * g_unit_animation_periodic_weight_scale;
				weight *= sound_layer->layer_weight;
				long sample_frame = sound_layer->tables.frames[i];
				if (sample_frame < animation->frame_count && !(fabs(weight) < 0.0001f))
				{
					channel.set_frame_position((real)sample_frame);
					channel.sample((void const *)render_model, weight, node_mask, node_count, transforms, 0, object_index);
					sampled = true;
				}
			}
			if (sampled)
			{
				s_animation_node_mark_view data;
				c_animation_channel_data_get(&channel, &data);
				data.unit_animation_merge_node_flags(dest);
			}
		}
	}
	else if (sound_layer->layer_weight != 0.0f)
	{
		if (sound_layer->base_animation.index != NONE)
			state->animation_touch(sound_layer->base_animation);
		if (sound_layer->weighted_animation.index != NONE)
			state->animation_touch(sound_layer->weighted_animation);
	}
	else if (sound_layer->weighted_animation.index != NONE && sound_layer->countdown > 0 && sound_layer->countdown < 7)
	{
		c_animation_channel channel;
		if (state->channel_play(&channel, sound_layer->weighted_animation, 0) && channel.animation_channel_get_clip()->frame_count > 17)
		{
			real weight = sound_layer->countdown >= 3 ? (7 - sound_layer->countdown) * 0.25f : sound_layer->countdown * (1.0f / 3.0f);
			c_animation_channel *playing = &channel;
			playing->set_frame_position(17.0f);
			playing->sample((void const *)render_model, weight, node_mask, node_count, transforms, 0, object_index);
			s_animation_node_mark_view data;
			c_animation_channel_data_get(playing, &data);
			data.unit_animation_merge_node_flags(dest);
		}
	}
}
