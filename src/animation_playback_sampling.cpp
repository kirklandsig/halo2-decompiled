// @flags /O2 /arch:SSE /Gr
/* ANIMATION_PLAYBACK_SAMPLING.CPP: the animation channels (0x1c62f0..0x1c7450) */

#include "base_definitions.h"
#include "globals.h"
#include "animation_playback_sampling.h"
#include "animation_state.h"
#include "real_math_types.h"
#include "normalize3d.h"
#include "animation_node_decoders.h"
#include "quaternion_and_segment_math.h"
#include <float.h>
#include <string.h>

// @retail 0x1c62f0
c_animation_channel::c_animation_channel()
{
	reset();
}

// @retail 0x1c6340
void c_animation_channel::reset()
{
	graph_tag_index = NONE;
	short *local_0 = (short *)&animation_id;
	local_0[0] = NONE;
	local_0[1] = NONE;
	frame_position = 0.0f;
	delay_ticks = 0;
	status_flags = 0;
	flags = 0;
	rate = 1.0f;
	triggered_events = 0;
	remaining_events = 0;
	set_id = NONE;
	source_kind = NONE;
	item_index = NONE;
	animation_index = NONE;
}

// @retail 0x1c6390
c_animation_channel *c_animation_channel::copy_from(c_animation_channel const *other)
{
	graph_tag_index = other->graph_tag_index;
	animation_id = other->animation_id;
	set_id = other->set_id;
	item_index = other->item_index;
	animation_index = other->animation_index;
	source_kind = other->source_kind;
	delay_ticks = other->delay_ticks;
	status_flags = other->status_flags;
	flags = other->flags;
	triggered_events = other->triggered_events;
	remaining_events = other->remaining_events;
	rate = other->rate;
	frame_position = other->frame_position;
	return this;
}

// @retail 0x1c63f0
void c_animation_channel::clear()
{
	graph_tag_index = NONE;
	short *local_0 = (short *)&animation_id;
	local_0[0] = NONE;
	local_0[1] = NONE;
	frame_position = 0.0f;
	delay_ticks = 0;
	status_flags = 0;
	flags = 0;
	rate = 1.0f;
	triggered_events = 0;
	remaining_events = 0;
	set_id = NONE;
	item_index = NONE;
	animation_index = NONE;
	source_kind = NONE;
}

// @retail 0x1c6470
bool c_animation_channel::set(long graph_tag_index, word flags, c_animation_in_graph animation_id, long unknown08,
	char unknown0c, char unknown0d, char unknown0e)
{
	if (graph_tag_index != NONE && animation_id.index != NONE)
	{
		short *local_0 = (short *)&this->animation_id;
		local_0[0] = NONE;
		local_0[1] = NONE;
		byte *local_1 = &this->delay_ticks;
		local_1[0] = 0;
		local_1[1] = 0;
		this->graph_tag_index = graph_tag_index;
		this->animation_id = animation_id;
		this->triggered_events = 0;
		this->remaining_events = 0;
		this->set_id = unknown08;
		this->item_index = unknown0c;
		this->flags = flags;
		this->animation_index = unknown0d;
		this->frame_position = 0.0f;
		this->rate = 1.0f;
		this->source_kind = unknown0e;
		this->delay_ticks = (flags >> 14) & 2;
		return true;
	}
	return false;
}

// @retail 0x1c6bb0
s_graph_tag *c_animation_channel_get_graph(c_animation_channel const *channel)
{
	s_graph_tag *graph = graph_tag_get(channel->graph_tag_index);

	if (channel->animation_id.graph_index != NONE)
	{
		return graph_inherited_get(graph, channel->animation_id.graph_index);
	}
	return graph;
}

// @retail 0x1c7380
void c_animation_channel_data_get(c_animation_channel const *channel, s_animation_data *data)
{
	c_animation_in_graph animation_id = channel->animation_id;

	animation_graph_get_codec_input(data, graph_tag_get(channel->graph_tag_index), animation_id);
}

/* the codecs' readers of an animation's data (animation_frame_motion.cpp, which
   names s_animation_data s_anim_data) */
struct s_anim_header;
struct s_anim_data
{
	byte *base;
	s_anim_header *header;
	byte unknown8;
	byte type;
	short count;

	void movement_get(vector3f *out, long index, real *w);
};
void animation_sample_position_key(s_anim_data *data, vector3f *a, vector3f *b, long index);

/* the sampling state the codecs' decoders read (animation_node_sampling.cpp,
   animation_channel_decoders.cpp) */

// @retail 0x1c73a0
void c_animation_channel_node_position_get(c_animation_channel const *channel, point3f *position, real frame,
	short node_index)
{
	s_animation_data data;
	real_quaternion_transform transform;
	byte *animated_data;
	long frame_index;

	c_animation_channel_data_get(channel, &data);
	animated_data = data.data + data.sizes->static_data_size;
	frame_index = real_truncate(frame);
	long local_0 = *(volatile short const *)&node_index;
	g_sampling_settings.frame_index = frame_index;
	g_sampling_settings.next_frame_index = frame_index;
	g_sampling_settings.codec_data = (s_animation_data *)animated_data;
	g_sampling_settings.frame_fraction = 0.0f;
	g_animation_decode_output = (s_animation_output *)&transform;
	g_animation_translation_channel_index = local_0;
	g_animation_codec_table[*animated_data].samplers[0].translation();
	*position = transform.position;
}

// @retail 0x1c6dc0
void c_animation_channel_movement_get(c_animation_channel const *channel, vector3f *vector, real *value, long frame)
{
	vector->i = 0.0f;
	vector->j = 0.0f;
	vector->k = 0.0f;
	*value = 0.0f;
	if (channel->animation_id.index != NONE)
	{
		struct s_animation_channel_movement : s_animation_data
		{
			__forceinline void movement_get(vector3f *vector, long frame, real *value)
			{
				((s_anim_data *)this)->movement_get(vector, frame, value);
			}
		};
		s_animation_channel_movement data;

		c_animation_channel_data_get(channel, &data);
		data.movement_get(vector, frame, value);
	}
}

// @retail 0x1c6c80
bool c_animation_channel_frame_sample(c_animation_channel const *channel, real frame, vector3f *position, vector3f *delta)
{
	bool result = false;

	if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
	{
		long frame_index = real_truncate(frame);
		struct s_animation_channel_frame_sample : s_animation_data
		{
			__forceinline void frame_sample(vector3f *delta, vector3f *position, long frame_index)
			{
				animation_sample_position_key((s_anim_data *)this, delta, position, frame_index);
			}
		};
		s_animation_channel_frame_sample data;

		c_animation_channel_data_get(channel, &data);
		data.frame_sample(delta, position, frame_index);
		result = true;
	}
	return result;
}

#define PIN(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

// @retail 0x1c69b0
void c_animation_channel::update_events()
{
	long i = 0;

	remaining_events = 0;
	if (animation_id.index != NONE)
	{
		s_animation *animation = animation_channel_get_clip();
		real position = frame_position;
		real end = rate > 0.0f ? (real)animation->frame_count + 1.0f : 0.0f;
		real lower;
		real upper;
		long event_count;

		lower = position > end ? end : position;
		upper = position > end ? position : end;
		event_count = animation->event_count;
		for (i = 0; i < event_count; i++)
		{
			s_animation_event *event = &animation->events[i];
			real frame = (real)event->frame;

			if (lower == frame_position)
			{
				bool is_upcoming_event = false;
				if (frame > lower)
					is_upcoming_event = upper >= frame;
				if (is_upcoming_event)
				{
					remaining_events |= 1 << event->type;
				}
			}
			else if (frame >= lower && upper > frame)
			{
				remaining_events |= 1 << event->type;
			}
		}
	}
}

// Looks up the current animation in the channel graph or returns null if the channel has no animation.
// @retail 0x1c6440
s_animation *c_animation_channel::animation_channel_get_clip() const
{
	s_animation *animation = NULL;

	if (animation_id.index != NONE)
	{
		animation = animation_graph_resolve_and_request(graph_tag_get(graph_tag_index), animation_id);
	}
	return animation;
}

// @retail 0x1c6500
void c_animation_channel::set_frame_last()
{
	s_animation *animation = animation_channel_get_clip();
	real frame = (real)(animation->frame_count - 1) + 0.0001f;

	if (0.0f > frame)
	{
		frame = 0.0f;
	}
	frame_position = frame;
	status_flags |= 0xa;
	delay_ticks = 0;
}

// @retail 0x1c6560
void c_animation_channel::set_frame_position(real frame)
{
	s_animation *animation = animation_channel_get_clip();

	frame_position = PIN(frame, 0.0f, (real)animation->frame_count - 0.0001f);
	if ((flags & 1) && !(status_flags & 9))
	{
		if (g_game_time_globals->rate * rate * 30.0f + frame_position >= (real)animation->frame_count - 0.0001f)
		{
			status_flags |= 2;
		}
		else
		{
			status_flags &= ~2;
		}
	}
	update_events();
}

// @retail 0x1c6620
void c_animation_channel::set_frame_ratio(real ratio)
{
	s_animation *animation = animation_channel_get_clip();
	real last_frame = (real)(animation->frame_count - 1) + 0.0001f;
	real frame = last_frame * ratio;

	set_frame_position(PIN(frame, 0.0f, last_frame));
}

// @retail 0x1c68c0
void c_animation_channel::update(s_animation_state *state, animation_event_callback callback, long user)
{
	triggered_events = 0;
	remaining_events = 0;
	if (delay_ticks > 0)
	{
		delay_ticks--;
	}
	else if ((flags & 1) && !(status_flags & 9))
	{
		c_animation_channel_advance(this, g_game_time_globals->rate * rate * 30.0f + frame_position, state, callback, user);
	}
}

// @retail 0x1c6920
void c_animation_channel::set_frame_ratio_and_advance(real ratio, s_animation_state *state,
	animation_event_callback callback, long user)
{
	s_animation *animation = animation_channel_get_clip();
	real last_frame;
	real frame;

	delay_ticks = 0;
	last_frame = (real)(animation->frame_count - 1) + 0.0001f;
	frame = last_frame * ratio;
	c_animation_channel_advance(this, PIN(frame, 0.0f, last_frame), state, callback, user);
}

// @retail 0x1c6e30
real c_animation_channel::get_frame_ratio() const
{
	real result = 0.0f;

	if (animation_id.index != NONE)
	{
		real frame_count = (real)animation_channel_get_clip()->frame_count;

		if (frame_count > 0.0f)
		{
			real ratio = frame_position / frame_count;

			result = PIN(ratio, 0.0f, 1.0f);
		}
	}
	return result;
}

// @retail 0x1c6ea0
real c_animation_channel::get_duration() const
{
	real result = 0.0f;

	if (animation_id.index != NONE)
	{
		result = (real)animation_channel_get_clip()->frame_count * (1.0f / 30.0f);
	}
	return result;
}

// @retail 0x1c6ee0
real c_animation_channel::get_event_time() const
{
	real result = -1.0f;

	if (animation_id.index != NONE)
	{
		long frame = animation_event_frame_get(animation_channel_get_clip(), 0);

		if (frame != NONE)
		{
			result = (real)frame * (1.0f / 30.0f);
		}
	}
	return result;
}

// @retail 0x1c7300
bool c_animation_channel::is_unflagged0() const
{
	bool result = true;

	if (graph_tag_index != NONE && animation_id.index != NONE)
	{
		result = !TEST_FIELD_BIT(animation_channel_get_clip()->disables_blend_in);
	}
	return result;
}

// @retail 0x1c7340
bool c_animation_channel::is_unflagged6() const
{
	bool result = true;

	if (graph_tag_index != NONE && animation_id.index != NONE)
	{
		result = !TEST_FIELD_BIT(animation_channel_get_clip()->disables_transition_offset);
	}
	return result;
}

/* the animation sampler and the node masks (animation_node_sampling.cpp) */
void animation_graph_sample_frame(s_graph_tag *graph, c_animation_in_graph animation_id, long node_count, real frame, real weight,
	s_graph_inheritance *inheritance, dword const *node_mask, real_quaternion_transform *transforms, bool interpolate);
void node_mask_and(dword *mask, dword const *other);

extern dword g_animation_combined_node_mask[8];

dword const *node_masks_combine(dword const *mask, dword const *other);

// @retail 0x1c6f60
void c_animation_channel::sample(void const *render_model, real weight, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms, long unused6, long unused7)
{
	s_animation *animation = animation_channel_get_clip();
	bool interpolate;
	dword const *graph_mask;
	dword const *mask;
	s_graph_inheritance *inheritance;
	s_tag_instance *tags;
	word channel_flags;

	if (delay_ticks && animation->type)
	{
		c_animation_in_graph id = animation_id;
		animation_graph_request_variants(graph_tag_get(graph_tag_index), id);
		return;
	}
	channel_flags = flags;
	interpolate = (channel_flags >> 6) & 1;
	if ((channel_flags & 1) && rate != 0.0f && (rate != 1.0f || g_game_time_globals->ticks_per_second != 30))
	{
		interpolate = true;
	}
	tags = g_tag_instances;
	graph_mask = NULL;
	if (channel_flags & 0x800)
	{
		graph_mask = ((s_graph_tag *)tags[graph_tag_index & 0xffff].bytes)->left_arm_node_mask;
	}
	else if (channel_flags & 0x400)
	{
		graph_mask = ((s_graph_tag *)tags[graph_tag_index & 0xffff].bytes)->right_arm_node_mask;
	}
	mask = NULL;
	if (graph_mask || node_mask)
	{
		mask = node_masks_combine(graph_mask, node_mask);
	}
	inheritance = NULL;
	if (animation_id.index != NONE && animation_id.graph_index != NONE)
	{
		inheritance = animation_graph_resolve_node_mapping(graph_tag_get(*(volatile long const *)&graph_tag_index), animation_id);
	}
	c_animation_in_graph id = animation_id;
	animation_graph_sample_frame(graph_tag_get(graph_tag_index), id, node_count, frame_position, weight, inheritance, mask, transforms,
		interpolate);
}
/* the graph's sound or effect an animation's event names, or NULL */
inline s_graph_entry *graph_sound_get(s_graph_tag *graph, long index)
{
	s_graph_entry *result = NULL;

	if (index != NONE)
	{
		result = &graph->entries[index];
	}
	return result;
}

inline s_graph_entry *graph_effect_get(s_graph_tag *graph, long index)
{
	s_graph_entry *result = NULL;

	if (index != NONE)
	{
		result = &graph->effects[index];
	}
	return result;
}

// @retail 0x1c7450
long animation_events_dispatch(s_graph_tag *graph, s_animation *animation, dword flags, real frame_a, real frame_b,
	animation_event_callback callback, long user)
{
	long events = 0;
	real lower = frame_a > frame_b ? frame_b : frame_a;
	real upper = frame_a > frame_b ? frame_a : frame_b;

	if (!(flags & 0x80))
	{
		long count = animation->event_count;
		long i;

		for (i = 0; i < count; i++)
		{
			s_animation_event *event = &animation->events[i];
			real frame = (real)event->frame;

			if (frame >= lower && upper > frame)
			{
				events |= 1 << event->type;
				if (callback)
				{
					s_animation_frame_event data;

					data.category = 0;
					data.frame = event->frame;
					data.tag_index = NONE;
					data.type = event->type;
					data.flags = 0;
					data.marker_name = 0x600008a;
					callback(user, frame, &data);
				}
			}
		}
	}
	if (!(flags & 0x100))
	{
		long count = animation->sound_event_count;
		long i;

		for (i = 0; i < count; i++)
		{
			s_animation_sound_event *event = &animation->sound_events[i];
			real frame = (real)event->frame;

			if (frame >= lower && upper > frame && event->sound != NONE)
			{
				s_graph_entry *sound = graph_sound_get(graph, event->sound);

				if (sound && sound->tag_index != NONE && callback)
				{
					word sound_flags = sound->flags;
					bool play;

					if ((sound_flags & 2) && !(flags & 0x2000))
					{
						continue;
					}
					if ((sound_flags & 4) && !(flags & 0x1000))
					{
						continue;
					}
					play = true;
					if ((sound_flags & 0x10) && frame_a > frame_b)
					{
						play = false;
					}
					if ((sound_flags & 0x20) && frame_b > frame_a)
					{
						continue;
					}
					if (play)
					{
						s_animation_frame_event data;

						data.category = 1;
						data.tag_index = sound->tag_index;
						data.type = NONE;
						data.marker_name = event->marker_name;
						data.flags = sound_flags;
						data.frame = event->frame;
						callback(user, frame, &data);
					}
				}
			}
		}
	}
	if (!(flags & 0x200))
	{
		long count = animation->effect_event_count;
		long i;

		for (i = 0; i < count; i++)
		{
			s_animation_event *event = &animation->visual_triggers[i];
			real frame = (real)event->frame;

			if (frame >= lower && upper > frame && event->type != NONE)
			{
				s_graph_entry *effect = graph_effect_get(graph, event->type);

				if (effect && effect->tag_index != NONE)
				{
					word effect_flags = effect->flags;
					bool play;

					if ((effect_flags & 2) && !(flags & 0x2000))
					{
						continue;
					}
					if ((effect_flags & 4) && !(flags & 0x1000))
					{
						continue;
					}
					play = true;
					if ((effect_flags & 0x10) && frame_a > frame_b)
					{
						play = false;
					}
					if ((effect_flags & 0x20) && frame_b > frame_a)
					{
						continue;
					}
					if (play && callback)
					{
						s_animation_frame_event data;

						data.category = 2;
						data.tag_index = effect->tag_index;
						data.type = NONE;
						data.frame = event->frame;
						data.flags = effect_flags;
						data.marker_name = 0x600008a;
						callback(user, frame, &data);
					}
				}
			}
		}
	}
	return events;
}

// @retail 0x1c66a0
void __stdcall c_animation_channel_advance(c_animation_channel *channel, real frame, s_animation_state *state,
	animation_event_callback callback, long user)
{
	c_animation_in_graph animation_id = channel->animation_id;
	s_graph_tag *graph = c_animation_channel_get_graph(channel);
	s_animation *animation = channel->animation_channel_get_clip();
	real position = channel->frame_position;
	real last_frame;
	real next_frame;
	long events;

	channel->triggered_events = 0;
	channel->remaining_events = 0;
	next_frame = frame;
	last_frame = (real)animation->frame_count - 0.0001f;
	if (0.0f > next_frame)
	{
		next_frame = 0.0f;
	}
	channel->status_flags &= ~0xe;
	events = animation_events_dispatch(graph, animation, channel->flags, position, next_frame, callback, user);
	if (animation_id == channel->animation_id)
	{
		channel->triggered_events |= events;
		if (next_frame >= last_frame)
		{
			events = animation_events_dispatch(graph, animation, channel->flags, position, FLT_MAX, callback, user);
			if (animation_id == channel->animation_id)
			{
				channel->triggered_events |= events;
				if (TEST_FIELD_BIT(channel->is_looping))
				{
					if ((channel->flags & 0x20) && animation->loop_frame_index == 0)
					{
						c_animation_in_graph current = channel->animation_id;
						c_animation_in_graph variant;
						variant = state->variant_get(current);
						channel->animation_id = variant;
						if (channel->flags & 8)
						{
							channel->rate = 1.0f;
						}
						animation_id = variant;
						animation = channel->animation_channel_get_clip();
					}
					position = (real)animation->loop_frame_index;
					next_frame = next_frame - last_frame + position;
					events = animation_events_dispatch(graph, animation, channel->flags, position, next_frame, callback, user);
					if (animation_id == channel->animation_id)
					{
						channel->triggered_events |= events;
						channel->status_flags |= 4;
					}
				}
				else
				{
					channel->status_flags |= 8;
					next_frame = (real)animation->frame_count - 0.0001f;
				}
			}
		}
		if (animation_id == channel->animation_id)
		{
			channel->set_frame_position(next_frame);
		}
	}
}

// @retail 0x1c6c00
bool c_animation_channel::velocity_get(vector3f *delta, vector3f *velocity) const
{
	bool result = false;

	if (graph_tag_index != NONE && animation_id.index != NONE)
	{
		real scale = rate * 30.0f;
		vector3f position;

		c_animation_channel_frame_sample(this, frame_position, &position, delta);
		vector3f_scale(&position, scale, velocity);
		result = true;
	}
	return result;
}

// @retail 0x1c6d00
void c_animation_channel::movement_rate_get(vector3f *vector, real *value) const
{
	*vector = *g_real_math_zero_vector3d;
	*value = 0.0f;
	if (animation_id.index != NONE)
	{
		real movement_value;
		vector3f movement;
		long frame = real_truncate(frame_position);
		real scale = rate * 30.0f;

		c_animation_channel_movement_get(this, &movement, &movement_value, frame);
		vector->i = movement.i * scale;
		vector->j = movement.j * scale;
		vector->k = movement.k * scale;
		*value = movement_value * scale;
	}
}

/* the samplers of an aiming screen and of a frame ratio, and the node masks'
   combination (animation_node_sampling.cpp) */
void animation_sample_aiming_screen(s_aiming_screen const *screen, s_graph_tag *graph, c_animation_in_graph animation_id, long node_count,
	real yaw, real pitch, real weight, s_graph_inheritance *inheritance, dword const *node_mask,
	real_quaternion_transform *transforms);
void animation_sample_by_ratio(s_graph_tag *graph, c_animation_in_graph animation_id, long node_count, real ratio, real weight,
	s_graph_inheritance *inheritance, dword const *node_mask, real_quaternion_transform *transforms);
dword const *node_masks_combine(dword const *mask, dword const *other);

PRIVATE __forceinline dword const *animation_channel_get_node_mask(c_animation_channel const *arg_0)
{
	dword const *local_0 = NULL;
	if (arg_0->flags & 0x800)
		local_0 = graph_tag_get(arg_0->graph_tag_index)->left_arm_node_mask;
	else if (arg_0->flags & 0x400)
		local_0 = graph_tag_get(arg_0->graph_tag_index)->right_arm_node_mask;
	return local_0;
}

// @retail 0x1c7100
void c_animation_channel::sample_aiming(real yaw, real pitch, real weight, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms)
{
	dword const *const *local_0 = &node_mask;
	if (animation_id.index != NONE)
	{
		s_aiming_screen const *screen = (s_aiming_screen const *)animation_graph_get_aiming_screen(graph_tag_get(graph_tag_index), animation_id);

		if (screen)
		{
			dword const *graph_mask = animation_channel_get_node_mask(this);
			dword const *mask = NULL;
			s_graph_inheritance *inheritance;

			if (graph_mask || *local_0)
			{
				mask = node_masks_combine(graph_mask, *local_0);
			}
			inheritance = NULL;
			if (animation_id.index != NONE && animation_id.graph_index != NONE)
			{
				inheritance = animation_graph_resolve_node_mapping(graph_tag_get(*(volatile long const *)&graph_tag_index), animation_id);
			}
			c_animation_in_graph id = animation_id;
			animation_sample_aiming_screen(screen, graph_tag_get(graph_tag_index), id, node_count, yaw, pitch, weight,
				inheritance, mask, transforms);
		}
	}
}

// @retail 0x1c7200
void c_animation_channel::sample_ratio(real ratio, real weight, long node_count, real_quaternion_transform *transforms,
	dword const *node_mask)
{
	s_tag_instance *tags = g_tag_instances;
	dword const *graph_mask = NULL;
	dword const *mask;
	s_graph_inheritance *inheritance;

	if (flags & 0x800)
	{
		graph_mask = ((s_graph_tag *)tags[graph_tag_index & 0xffff].bytes)->left_arm_node_mask;
	}
	else if (flags & 0x400)
	{
		graph_mask = ((s_graph_tag *)tags[graph_tag_index & 0xffff].bytes)->right_arm_node_mask;
	}
	mask = NULL;
	if (graph_mask || node_mask)
	{
		mask = node_masks_combine(graph_mask, node_mask);
	}
	inheritance = NULL;
	if (animation_id.index != NONE && animation_id.graph_index != NONE)
	{
		inheritance = animation_graph_resolve_node_mapping(graph_tag_get(*(volatile long const *)&graph_tag_index), animation_id);
	}
	c_animation_in_graph id = animation_id;
	animation_sample_by_ratio(graph_tag_get(graph_tag_index), id, node_count, ratio, weight, inheritance, mask,
		transforms);
}
