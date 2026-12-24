// @flags /O2 /arch:SSE /Gr
/* UNIT_ANIMATION_LAYER_SAMPLING.CPP: start an object's vibration from a set of curves.
   Decompiled by lane F for 0x18ca20; its callee 0x10de40 is in
   unit_animation_layers.cpp, whose file this function probably shares. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_script_functions.h"

struct s_object_list;
extern s_object_list *g_object_globals;

struct s_vibration_curve_set;
struct s_vibration_output;
void unit_animation_sound_curves_blend(s_vibration_curve_set *set, s_vibration_output *output, real volatile time, real blend, bool skip_special);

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

struct s_vibration_view
{
	byte unknown00[0x30];
	byte output[6];
	short index;
	long tag_index;
};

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

// Drives the unit's animation layer with the curves of a sound it plays, at a time in that sound.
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

/* per sample: the animation frame and its signed weight */
struct s_vibration_sample_tables
{
	char frames[12];
	char signed_weights[12];
};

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
	__forceinline void write_10ec00(byte *out)
	{
		animation_merge_node_flags((s_anim_data *)this, out);
	}
};

// Adds the frames of the weighted channels to the node orientations and marks the nodes they move.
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
				data.write_10ec00(dest);
			}
		}
	}
}

#include <math.h>
extern real g_unit_animation_periodic_weight_scale;
void c_animation_channel_data_get(c_animation_channel const *channel, s_animation_data *data);

// Adds the sound driven or periodic animation to the node orientations and marks the nodes it moves.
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
			data.write_10ec00(dest);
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
				data.write_10ec00(dest);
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
			data.write_10ec00(dest);
		}
	}
}
