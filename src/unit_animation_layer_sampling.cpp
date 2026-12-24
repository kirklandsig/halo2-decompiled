// @flags /O2 /arch:SSE /Gr
/* Adds two animation layers to a copy of the unit's pose for drawing (unit_animation_access.h).
   A playing sound drives one layer and sets the blend between each pair of frames in the other.
   The game keeps the original pose. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_script_functions.h"

struct s_object_list;
extern s_object_list *g_object_globals;

struct s_vibration_curve_set;
struct s_vibration_output;
void unit_animation_sound_curves_blend(s_vibration_curve_set *set, s_vibration_output *output, real volatile time, real blend, bool skip_special);

/* The unit stores the offset of its animation control. */
struct s_vibration_object_view
{
	long definition_index;
	byte unknown04[0x33e - 4];
	short vibration_offset;
};

struct s_vibration_object_header
{
	byte unknown00[8];
	s_vibration_object_view *object;
};

/* The sound curves write an s_vibration_output starting at output. The index field selects the
   periodic animation whose frames the curves control. */
struct s_vibration_view
{
	byte unknown00[0x30];
	byte output[6];
	short index;
	long tag_index;
};

/* The unit definition sets how much of each new curve value to use. Nonpositive values select 0.95. */
struct s_vibration_definition_view
{
	byte unknown00[0x1e4];
	real blend;
};

struct s_vibration_globals_view
{
	byte unknown00[0x81];
	bool enabled;
};

// Drives the unit's sound layer with the curves of a sound it plays, at a time in seconds in that sound.
// During a scripted animation the curves 18 to 20 are left out if the object globals ask for it.
// @retail 0x10e480
void unit_animation_apply_sound_curves(long object_index, long tag_index, s_vibration_curve_set *curves, real time)
{
	s_vibration_object_view *object = ((s_vibration_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_vibration_view *vibration = (s_vibration_view *)((byte *)object + object->vibration_offset);
	s_vibration_definition_view *definition = (s_vibration_definition_view *)g_tag_instances[object->definition_index & 0xffff].bytes;
	real blend = 0.95f;

	if (definition->blend > 0.0f)
	{
		blend = definition->blend;
	}
	vibration->tag_index = tag_index;
	if (vibration->index != NONE)
	{
		bool skip_special = false;

		if (((s_vibration_globals_view *)g_object_globals)->enabled && unit_is_playing_scripted_animation(object_index))
		{
			skip_special = true;
		}
		unit_animation_sound_curves_blend(curves, (s_vibration_output *)vibration->output, time, blend, skip_special);
	}
}

#include "animation_state.h"

/* Each entry pairs a periodic animation frame with a signed weight in units of 1/128. */
struct s_vibration_sample_tables
{
	char frames[12];
	char signed_weights[12];
};

/* The animation control as the sampling reads it: the sound layer from base_animation to tables, then the
   channel blend. frame is the weight of the sound layer, from 0 to 1. */
struct s_vibration_sample_view
{
	byte unknown00[2];
	byte countdown;
	byte unknown03[0x30 - 3];
	c_animation_in_graph base_animation;
	c_animation_in_graph weighted_animation;
	byte unknown38[8];
	real frame;
	s_vibration_sample_tables tables;
	c_animation_in_graph animation_id;
	byte unknown60[0x6e - 0x60];
	byte weights[13];
};

extern real g_unit_animation_channel_weight_scale;
struct s_anim_data;
void animation_merge_node_flags(s_anim_data *data, byte *dest);

struct s_animation_node_mark_view : s_animation_data
{
	__forceinline void unit_animation_merge_node_flags(byte *out)
	{
		animation_merge_node_flags((s_anim_data *)this, out);
	}
};

// Adds each weighted channel to the pose and marks affected nodes in dest. The sound layer's weight
// selects a point between the channel's two frames. The parameter named unused passes the render model
// to the sampler.
// @retail 0x10ec00
void unit_animation_channel_blend_sample(long object_index, s_animation_state *state, long unused, dword const *node_mask,
	long node_count, real_quaternion_transform *transforms, byte *dest)
{
	s_vibration_object_view *object = ((s_vibration_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_vibration_sample_view *vibration = (s_vibration_sample_view *)((byte *)object + object->vibration_offset);
	c_animation_in_graph animation_id = vibration->animation_id;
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
				real frame = i * 2.0f + vibration->frame;
				if (frame >= 0.0f && frame < animation->frame_count && vibration->weights[i])
				{
					real weight = vibration->weights[i] * g_unit_animation_channel_weight_scale;
					channel.set_frame_position(frame);
					channel.sample((void const *)unused, weight, node_mask, node_count, transforms, 0, object_index);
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
extern real g_unit_animation_periodic_weight_scale;
void c_animation_channel_data_get(c_animation_channel const *channel, s_animation_data *data);

// Adds the base frame and up to twelve weighted frames to the pose and marks affected nodes in dest.
// A positive layer weight at or below 0.0001 only requests the animations. At zero weight, frame 17
// fades in for countdown values 6 through 3 and out for 2 and 1.
// @retail 0x10e530
void unit_animation_periodic_layer_sample(long object_index, s_animation_state *state, long unused, dword const *node_mask,
	long node_count, real_quaternion_transform *transforms, byte *dest)
{
	s_vibration_object_view *object = ((s_vibration_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_vibration_sample_view *vibration = (s_vibration_sample_view *)((byte *)object + object->vibration_offset);
	if (vibration->frame > 0.0001f)
	{
		c_animation_channel channel;
		c_animation_in_graph animation_id = vibration->base_animation;
		if (animation_id.index != NONE && state->channel_play(&channel, animation_id, 0))
		{
			channel.set_frame_position(0.0f);
			channel.sample((void const *)unused, vibration->frame, node_mask, node_count, transforms, 0, object_index);
			s_animation_node_mark_view data;
			c_animation_channel_data_get(&channel, &data);
			data.unit_animation_merge_node_flags(dest);
		}
		animation_id = vibration->weighted_animation;
		if (animation_id.index != NONE && state->channel_play(&channel, animation_id, 0))
		{
			c_animation_channel const &playing = channel;
			s_animation *animation = playing.animation_channel_get_clip();
			bool sampled = false;
			s_vibration_sample_tables const *tables = &vibration->tables;
			for (long i = 0; i < 12; i++)
			{
				real weight = tables->signed_weights[i] * g_unit_animation_periodic_weight_scale;
				weight *= vibration->frame;
				long sample_frame = vibration->tables.frames[i];
				if (sample_frame < animation->frame_count && !(fabs(weight) < 0.0001f))
				{
					channel.set_frame_position((real)sample_frame);
					channel.sample((void const *)unused, weight, node_mask, node_count, transforms, 0, object_index);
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
	else if (vibration->frame != 0.0f)
	{
		if (vibration->base_animation.index != NONE)
			state->animation_touch(vibration->base_animation);
		if (vibration->weighted_animation.index != NONE)
			state->animation_touch(vibration->weighted_animation);
	}
	else if (vibration->weighted_animation.index != NONE && vibration->countdown > 0 && vibration->countdown < 7)
	{
		c_animation_channel channel;
		if (state->channel_play(&channel, vibration->weighted_animation, 0) && channel.animation_channel_get_clip()->frame_count > 17)
		{
			real weight = vibration->countdown >= 3 ? (7 - vibration->countdown) * 0.25f : vibration->countdown * (1.0f / 3.0f);
			c_animation_channel *playing = &channel;
			playing->set_frame_position(17.0f);
			playing->sample((void const *)unused, weight, node_mask, node_count, transforms, 0, object_index);
			s_animation_node_mark_view data;
			c_animation_channel_data_get(playing, &data);
			data.unit_animation_merge_node_flags(dest);
		}
	}
}
