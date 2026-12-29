// @flags /O2 /arch:SSE /Gr
/* An animation channel plays one clip at 30 frames per second times its rate. An animation graph
   lists the clips, the joints they move (nodes) and the other graphs it inherits clips from.
   Start with update, which runs one tick of playback. c_animation_channel_advance moves the current frame on
   and reports the sounds, effects and other events the animation passes. sample applies the pose of the
   current frame to a set of node transforms. sample_aiming blends poses for the direction of aim.
   sample_ratio takes a pose at a fraction of the clip without moving playback.
   A clip can store motion in two forms. velocity_get reads position keys, one position per frame.
   movement_rate_get reads the movement and turn stored for each frame. The volatile reads and some
   locals here are written that way to match the original's code. */

#include "string_handles.h"
#include "base_definitions.h"
#include "globals.h"
#include "animation_playback_sampling.h"
#include "animation_state.h"
#include "real_math_types.h"
#include "normalize3d.h"
#include "animation_node_decoders.h"
#include "animation_channel_decoders.h"
#include "quaternion_and_segment_math.h"
#include <float.h>
#include "animation_frame_motion.h"
#include "animation_node_sampling.h"
#include "value_limits.h"

enum
{
	k_channel_normal_ticks_per_second = 30,
	k_channel_start_delay_shift = 14, /* moves k_channel_starts_late_flag from bit 15 to bit 1 */
	k_channel_start_delay_ticks = 2,
};

// Starts with an empty channel at normal speed.
// @retail 0x1c62f0
c_animation_channel::c_animation_channel()
{
	reset();
}

// Empties the channel and restores frame 0 and rate 1.
// The two short stores clear animation_id.graph_index and animation_id.index, in that order.
// @retail 0x1c6340
void c_animation_channel::reset()
{
	graph_tag_index = NONE;
	// Keep the two short stores through a pointer for the original compiler.
	short *id_parts = (short *)&animation_id;
	id_parts[0] = NONE;
	id_parts[1] = NONE;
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

// Copies the animation and the state of another channel and returns this channel.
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

// Empties the channel and restores frame 0 and rate 1, as reset does.
// The two short stores clear animation_id.graph_index and animation_id.index, in that order.
// @retail 0x1c63f0
void c_animation_channel::clear()
{
	graph_tag_index = NONE;
	// Keep the two short stores through a pointer for the original compiler.
	short *id_parts = (short *)&animation_id;
	id_parts[0] = NONE;
	id_parts[1] = NONE;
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

// Returns true when it sets the channel to the requested animation at frame 0 and rate 1.
// Without a graph or an animation it returns false and leaves the channel as it was.
// The two short stores clear animation_id.graph_index and animation_id.index before the copy.
// The two byte stores clear delay_ticks and status_flags before the start delay is set.
// The pointer stores preserve the original compiler's access order and widths.
// @retail 0x1c6470
bool c_animation_channel::set(long graph_tag_index, word flags, c_animation_in_graph animation_id, long set_id,
	char item_index, char animation_index, char source_kind)
{
	if (graph_tag_index != NONE && animation_id.index != NONE)
	{
		short *id_parts = (short *)&this->animation_id;
		id_parts[0] = NONE;
		id_parts[1] = NONE;
		byte *delay_and_status = &this->delay_ticks;
		delay_and_status[0] = 0;
		delay_and_status[1] = 0;
		this->graph_tag_index = graph_tag_index;
		this->animation_id = animation_id;
		this->triggered_events = 0;
		this->remaining_events = 0;
		this->set_id = set_id;
		this->item_index = item_index;
		this->flags = flags;
		this->animation_index = animation_index;
		this->frame_position = 0.0f;
		this->rate = 1.0f;
		this->source_kind = source_kind;
		this->delay_ticks = (flags >> (long)k_channel_start_delay_shift) & (long)k_channel_start_delay_ticks;
		return true;
	}
	return false;
}

// Returns the clip's local or inherited graph, or NULL for a missing inheritance entry or tag.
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

// Gets the clip data and its storage format for the decoder, waiting for the data if necessary.
// The channel needs a valid graph. An empty clip ID leaves data untouched.
// @retail 0x1c7380
void c_animation_channel_data_get(c_animation_channel const *channel, s_animation_data *data)
{
	c_animation_in_graph animation_id = channel->animation_id;

	animation_graph_get_codec_input(data, graph_tag_get(channel->graph_tag_index), animation_id);
}

// Decodes a node's position at a whole frame, dropping the fraction.
// The node's bit must be set in the animated position flags. position_index is the number
// of set bits before that bit.
// @retail 0x1c73a0
void c_animation_channel_node_position_get(c_animation_channel const *channel, point3f *position, real frame,
	short position_index)
{
	s_animation_data data;
	real_quaternion_transform transform;
	byte *animated_data;
	long frame_index;

	c_animation_channel_data_get(channel, &data);
	animated_data = data.data + data.sizes->static_data_size;
	frame_index = real_truncate(frame);
	// The translation channel index is read from its argument slot after clip setup to match the original's code.
	long translation_channel_index = *(volatile short const *)&position_index;
	g_sampling_settings.frame_index = frame_index;
	g_sampling_settings.next_frame_index = frame_index;
	// Frame and keyframe tables both start with the codec byte. Decoder set 0 reads whole frames.
	g_sampling_settings.codec_data = (s_animation_frame_table *)animated_data;
	g_sampling_settings.frame_fraction = 0.0f;
	// The decoder writes a translation vector into the transform's position.
	g_animation_decode_output = (s_animation_output *)&transform;
	g_animation_translation_channel_index = translation_channel_index;
	g_animation_codec_table[g_sampling_settings.codec_data->codec].decoders[0].translation();
	*position = transform.position;
}

// Reads how far the animation moves and turns in a frame. Both are zero without an animation. The local
// struct is there to match the original's code. The cast to s_animation_motion_data
// lets movement_get read frame_info_type as an unsigned byte.
// @retail 0x1c6dc0
void c_animation_channel_movement_get(c_animation_channel const *channel, vector3f *movement, real *turn, long frame)
{
	movement->i = 0.0f;
	movement->j = 0.0f;
	movement->k = 0.0f;
	*turn = 0.0f;
	if (channel->animation_id.index != NONE)
	{
		struct s_animation_channel_movement : s_animation_data
		{
			__forceinline void movement_get(vector3f *movement, long frame, real *turn)
			{
				((s_animation_motion_data *)this)->movement_get(movement, frame, turn);
			}
		};
		s_animation_channel_movement data;

		c_animation_channel_data_get(channel, &data);
		data.movement_get(movement, frame, turn);
	}
}

// Returns true if the channel has a graph and clip and writes the whole frame's position
// and change to the next key. Each key stores one frame's position.
// The change is zero on the last frame. Without keys both outputs are zero.
// A missing graph or clip returns false and leaves both outputs alone.
// The local struct preserves the original compiler's code. The cast gives the position reader
// the same view of the clip as the movement reader.
// @retail 0x1c6c80
bool c_animation_channel_frame_sample(c_animation_channel const *channel, real frame, vector3f *delta_out, vector3f *position_out)
{
	bool result = false;

	if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
	{
		long frame_index = real_truncate(frame);
		struct s_animation_channel_frame_sample : s_animation_data
		{
			__forceinline void frame_sample(vector3f *position_out, vector3f *delta_out, long frame_index)
			{
				animation_sample_position_key((s_animation_motion_data *)this, position_out, delta_out, frame_index);
			}
		};
		s_animation_channel_frame_sample data;

		c_animation_channel_data_get(channel, &data);
		data.frame_sample(position_out, delta_out, frame_index);
		result = true;
	}
	return result;
}

// Records upcoming frame event types as bits in remaining_events.
// A positive rate includes events strictly after the fractional playback position.
// A zero or negative rate includes events strictly before it, back to frame zero.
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

// Returns the channel's animation and requests its data, or returns NULL if the channel has none.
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

// Moves to the last frame and marks the animation as ended.
// @retail 0x1c6500
void c_animation_channel::set_frame_last()
{
	s_animation *animation = animation_channel_get_clip();
	real frame = (real)(animation->frame_count - 1) + k_animation_epsilon;

	if (0.0f > frame)
	{
		frame = 0.0f;
	}
	frame_position = frame;
	status_flags |= k_channel_is_at_end_mask;
	delay_ticks = 0;
}

// Clamps the frame and refreshes events without reporting them. During active playback,
// checks whether one tick reaches the upper frame limit, ignoring the start delay.
// @retail 0x1c6560
void c_animation_channel::set_frame_position(real frame)
{
	s_animation *animation = animation_channel_get_clip();

	frame_position = PIN(frame, 0.0f, (real)animation->frame_count - k_animation_epsilon);
	if ((flags & k_channel_plays_flag) && !(status_flags & k_channel_stands_still_mask))
	{
		if (g_game_time_globals->seconds_per_tick * rate * k_animation_frames_per_second + frame_position >=
			(real)animation->frame_count - k_animation_epsilon)
		{
			status_flags |= k_channel_is_ending_flag;
		}
		else
		{
			status_flags &= ~k_channel_is_ending_flag;
		}
	}
	update_events();
}

// Moves to a fraction (0 to 1) of the animation, without reporting events.
// @retail 0x1c6620
void c_animation_channel::set_frame_ratio(real ratio)
{
	s_animation *animation = animation_channel_get_clip();
	real last_frame = (real)(animation->frame_count - 1) + k_animation_epsilon;
	real frame = last_frame * ratio;

	set_frame_position(PIN(frame, 0.0f, last_frame));
}

// Runs one tick: clears both event masks, counts the start delay down, or else advances the animation
// if it is playing and neither paused nor ended.
// @retail 0x1c68c0
void c_animation_channel::update(s_animation_state *state, animation_event_callback callback, long user)
{
	triggered_events = 0;
	remaining_events = 0;
	if (delay_ticks > 0)
	{
		delay_ticks--;
	}
	else if ((flags & k_channel_plays_flag) && !(status_flags & k_channel_stands_still_mask))
	{
		c_animation_channel_advance(this,
			g_game_time_globals->seconds_per_tick * rate * k_animation_frames_per_second + frame_position,
			state, callback, user);
	}
}

// Advances to a fraction (0 to 1) of the clip, canceling any delay and reporting enabled events.
// @retail 0x1c6920
void c_animation_channel::set_frame_ratio_and_advance(real ratio, s_animation_state *state,
	animation_event_callback callback, long user)
{
	s_animation *animation = animation_channel_get_clip();
	real last_frame;
	real frame;

	delay_ticks = 0;
	last_frame = (real)(animation->frame_count - 1) + k_animation_epsilon;
	frame = last_frame * ratio;
	c_animation_channel_advance(this, PIN(frame, 0.0f, last_frame), state, callback, user);
}

// Returns the current frame position as a fraction of the animation, or 0 without an animation or frames.
// It divides by the full frame count, so the last whole frame gives a ratio below 1.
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

// Returns the length of the animation in seconds at rate 1, or 0 without one.
// @retail 0x1c6ea0
real c_animation_channel::get_duration() const
{
	real result = 0.0f;

	if (animation_id.index != NONE)
	{
		result = (real)animation_channel_get_clip()->frame_count * (1.0f / k_animation_frames_per_second);
	}
	return result;
}

// Returns seconds from the start to the first primary event at rate 1, or -1 if absent.
// @retail 0x1c6ee0
real c_animation_channel::get_event_time() const
{
	real result = -1.0f;

	if (animation_id.index != NONE)
	{
		long frame = animation_event_frame_get(animation_channel_get_clip(), _animation_event_primary);

		if (frame != NONE)
		{
			result = (real)frame * (1.0f / k_animation_frames_per_second);
		}
	}
	return result;
}

// Returns true if the channel is empty or its animation allows a blend into it.
// The disables_blend_in flag prevents that blend.
// @retail 0x1c7300
bool c_animation_channel::allows_blend_in() const
{
	bool result = true;

	if (graph_tag_index != NONE && animation_id.index != NONE)
	{
		result = !TEST_FIELD_BIT(animation_channel_get_clip()->disables_blend_in);
	}
	return result;
}

// Returns true if the channel is empty or its animation allows the root to move toward
// the next animation's starting position. The disables_transition_offset flag prevents this.
// @retail 0x1c7340
bool c_animation_channel::allows_transition_offset() const
{
	bool result = true;

	if (graph_tag_index != NONE && animation_id.index != NONE)
	{
		result = !TEST_FIELD_BIT(animation_channel_get_clip()->disables_transition_offset);
	}
	return result;
}

// Applies the pose where node_mask and the channel's arm mask allow it. k_channel_interpolates_flag
// requests interpolation even for manual advances. Playback at a nonzero rate also requests it
// unless the rate is 1 at 30 ticks per second.
// During the start delay only a base clip (_animation_type_base) is applied. Any other clip, such as
// an overlay, leaves the pose alone and only requests the selected clip and all variants after the root.
// The root here is the first clip in a list of alternatives for the same action.
// @retail 0x1c6f60
void c_animation_channel::sample(void const *render_model, real weight, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms, long unused, long object_index)
{
	s_animation *animation = animation_channel_get_clip();
	bool interpolate;
	dword const *graph_mask;
	dword const *mask;
	s_graph_inheritance *inheritance;
	s_tag_instance *tags;
	word channel_flags;

	if (delay_ticks && animation->type != _animation_type_base)
	{
		c_animation_in_graph id = animation_id;
		animation_graph_request_variants(graph_tag_get(graph_tag_index), id);
		return;
	}
	channel_flags = flags;
	interpolate = (channel_flags >> (long)_channel_interpolates_bit) & 1;
	if ((channel_flags & k_channel_plays_flag) && rate != 0.0f &&
		(rate != 1.0f || g_game_time_globals->ticks_per_second != k_channel_normal_ticks_per_second))
	{
		interpolate = true;
	}
	// The arm lookup uses the saved tag table here and in sample_ratio to match the original's code.
	tags = g_tag_instances;
	graph_mask = NULL;
	if (channel_flags & k_channel_left_arm_only_flag)
	{
		graph_mask = ((s_graph_tag *)tags[graph_tag_index & k_animation_graph_index_mask].bytes)->left_arm_node_mask;
	}
	else if (channel_flags & k_channel_right_arm_only_flag)
	{
		graph_mask = ((s_graph_tag *)tags[graph_tag_index & k_animation_graph_index_mask].bytes)->right_arm_node_mask;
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

/* Returns the graph entry for an event's sound, or NULL if the index is NONE. */
inline s_graph_entry *graph_sound_get(s_graph_tag *graph, long index)
{
	s_graph_entry *result = NULL;

	if (index != NONE)
	{
		result = &graph->sounds[index];
	}
	return result;
}

// Returns the graph entry for an event's effect, or NULL if the index is NONE.
inline s_graph_entry *graph_effect_get(s_graph_tag *graph, long index)
{
	s_graph_entry *result = NULL;

	if (index != NONE)
	{
		result = &graph->effects[index];
	}
	return result;
}

// Sends the frame events, sounds and effects between two frames to the callback, if there is one.
// Returns the types of the frame events as bits (1 << type). In either direction the lower frame counts and the
// higher does not. The clip plays backward if previous_frame is above next_frame.
// Channel flags can suppress each event category.
// @retail 0x1c7450
long animation_events_dispatch(s_graph_tag *graph, s_animation *animation, dword flags, real previous_frame, real next_frame,
	animation_event_callback callback, long user)
{
	long events = 0;
	real lower = previous_frame > next_frame ? next_frame : previous_frame;
	real upper = previous_frame > next_frame ? previous_frame : next_frame;

	// Record enabled frame events even without a callback.
	if (!(flags & k_channel_without_frame_events_flag))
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
					s_animation_frame_event notification;

					notification.category = _animation_event_category_frame;
					notification.frame = event->frame;
					notification.tag_index = NONE;
					notification.type = event->type;
					notification.flags = 0;
					/* Frame events have no sound marker. The weapon sound callback ignores frame events. */
					notification.marker_name = _marker_unspecified;
					callback(user, frame, &notification);
				}
			}
		}
	}

	// Sound entries can restrict playback by weapon hand and direction.
	if (!(flags & k_channel_without_sounds_flag))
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

					if ((sound_flags & k_graph_entry_plays_for_offhand_weapon_flag) && !(flags & k_channel_plays_offhand_weapon_entries_flag))
					{
						continue;
					}
					if ((sound_flags & k_graph_entry_plays_for_primary_weapon_flag) && !(flags & k_channel_plays_primary_weapon_entries_flag))
					{
						continue;
					}
					play = true;
					if ((sound_flags & k_graph_entry_plays_only_forwards_flag) && previous_frame > next_frame)
					{
						play = false;
					}
					if ((sound_flags & k_graph_entry_plays_only_backwards_flag) && next_frame > previous_frame)
					{
						continue;
					}
					// Weapon sounds use the root if no marker matches. First-person callbacks ignore the marker.
					if (play)
					{
						s_animation_frame_event notification;

						notification.category = _animation_event_category_sound;
						notification.tag_index = sound->tag_index;
						notification.type = NONE;
						notification.marker_name = event->marker_name;
						notification.flags = sound_flags;
						notification.frame = event->frame;
						callback(user, frame, &notification);
					}
				}
			}
		}
	}

	// Effects use the same filters, with the event type indexing the effect list.
	if (!(flags & k_channel_without_effects_flag))
	{
		long count = animation->effect_event_count;
		long i;

		for (i = 0; i < count; i++)
		{
			s_animation_event *event = &animation->effect_event_list[i];
			real frame = (real)event->frame;

			if (frame >= lower && upper > frame && event->type != NONE)
			{
				s_graph_entry *effect = graph_effect_get(graph, event->type);

				if (effect && effect->tag_index != NONE)
				{
					word effect_flags = effect->flags;
					bool play;

					// Effects can also depend on weapon hand and playback direction.
					if ((effect_flags & k_graph_entry_plays_for_offhand_weapon_flag) && !(flags & k_channel_plays_offhand_weapon_entries_flag))
					{
						continue;
					}
					if ((effect_flags & k_graph_entry_plays_for_primary_weapon_flag) && !(flags & k_channel_plays_primary_weapon_entries_flag))
					{
						continue;
					}
					play = true;
					if ((effect_flags & k_graph_entry_plays_only_forwards_flag) && previous_frame > next_frame)
					{
						play = false;
					}
					if ((effect_flags & k_graph_entry_plays_only_backwards_flag) && next_frame > previous_frame)
					{
						continue;
					}
					if (play && callback)
					{
						s_animation_frame_event notification;

						notification.category = _animation_event_category_effect;
						notification.tag_index = effect->tag_index;
						notification.type = NONE;
						notification.frame = event->frame;
						notification.flags = effect_flags;
						notification.marker_name = _marker_unspecified;
						callback(user, frame, &notification);
					}
				}
			}
		}
	}
	return events;
}

// Advances toward the requested frame and reports enabled events along the way.
// At the end, playback stops or resumes at the loop frame. A loop to zero may pick another variant.
// One advance handles at most one loop. Reverse playback holds at zero without ending the clip.
// Each dispatch checks the clip ID afterward because a callback can replace the clip.
// @retail 0x1c66a0
void __stdcall c_animation_channel_advance(c_animation_channel *channel, real frame, s_animation_state *state,
	animation_event_callback callback, long user)
{
	c_animation_in_graph animation_id = channel->animation_id;
	s_graph_tag *graph = c_animation_channel_get_graph(channel);
	s_animation *animation = channel->animation_channel_get_clip();
	real position = channel->frame_position;
	real playback_end;
	real next_frame;
	long events;

	// Report the interval from the previous position before handling the end of the clip.
	channel->triggered_events = 0;
	channel->remaining_events = 0;
	next_frame = frame;
	playback_end = (real)animation->frame_count - k_animation_epsilon;
	if (0.0f > next_frame)
	{
		next_frame = 0.0f;
	}
	channel->status_flags &= ~(k_channel_is_ending_flag | k_channel_has_looped_flag | k_channel_has_ended_flag);
	events = animation_events_dispatch(graph, animation, channel->flags, position, next_frame, callback, user);
	if (animation_id == channel->animation_id)
	{
		channel->triggered_events |= events;
		if (next_frame >= playback_end)
		{
			// Dispatching again from the old position can report the same event twice.
			events = animation_events_dispatch(graph, animation, channel->flags, position, FLT_MAX, callback, user);
			if (animation_id == channel->animation_id)
			{
				channel->triggered_events |= events;
				if (TEST_FIELD_BIT(channel->is_looping))
				{
					if ((channel->flags & k_channel_picks_variant_on_loop_flag) && animation->loop_frame_index == 0)
					{
						c_animation_in_graph current = channel->animation_id;
						c_animation_in_graph variant;
						variant = state->variant_get(current);
						channel->animation_id = variant;
						if (channel->flags & k_channel_resets_rate_flag)
						{
							channel->rate = 1.0f;
						}
						animation_id = variant;
						animation = channel->animation_channel_get_clip();
					}

					// Carry the part of the step beyond the end into the next loop.
					position = (real)animation->loop_frame_index;
					next_frame = next_frame - playback_end + position;
					events = animation_events_dispatch(graph, animation, channel->flags, position, next_frame, callback, user);
					if (animation_id == channel->animation_id)
					{
						channel->triggered_events |= events;
						channel->status_flags |= k_channel_has_looped_flag;
					}
				}
				else
				{
					channel->status_flags |= k_channel_has_ended_flag;
					next_frame = (real)animation->frame_count - k_animation_epsilon;
				}
			}
		}
		if (animation_id == channel->animation_id)
		{
			channel->set_frame_position(next_frame);
		}
	}
}

// Returns true if the channel has a graph and clip and writes the current whole frame's position
// key and velocity per second. Velocity is the change to the next key times 30 times the signed
// playback rate. A position key is one frame's position relative to the object's origin.
// Both outputs are zero without keys.
// A missing graph or clip returns false and leaves both outputs alone.
// @retail 0x1c6c00
bool c_animation_channel::velocity_get(vector3f *position_out, vector3f *velocity) const
{
	bool result = false;

	if (graph_tag_index != NONE && animation_id.index != NONE)
	{
		real scale = rate * k_animation_frames_per_second;
		vector3f frame_delta;

		c_animation_channel_frame_sample(this, frame_position, &frame_delta, position_out);
		vector3f_scale(&frame_delta, scale, velocity);
		result = true;
	}
	return result;
}

// Gives the movement and turn that the clip stores for the current whole frame, per second at the
// playback rate. Both are zero without an animation. Position keys play no part here.
// @retail 0x1c6d00
void c_animation_channel::movement_rate_get(vector3f *velocity, real *turn_rate) const
{
	*velocity = *g_real_math_zero_vector3d;
	*turn_rate = 0.0f;
	if (animation_id.index != NONE)
	{
		real turn;
		vector3f movement;
		long frame = real_truncate(frame_position);
		real scale = rate * k_animation_frames_per_second;

		c_animation_channel_movement_get(this, &movement, &turn, frame);
		velocity->i = movement.i * scale;
		velocity->j = movement.j * scale;
		velocity->k = movement.k * scale;
		*turn_rate = turn * scale;
	}
}

/* Samples a grid of animation frames for the requested yaw and pitch. It requests interpolation
   across yaw columns and a blend between pitch rows unless close to one row.
   See "Two frames" in src/animation/animation_node_sampling.cpp for the limits on direct writes. */
void animation_sample_aiming_screen(s_aiming_screen const *screen, s_graph_tag *graph,
	c_animation_in_graph animation_id, long node_count,
	real yaw, real pitch, real weight, s_graph_inheritance *inheritance, dword const *node_mask,
	real_quaternion_transform *transforms);

/* Return the graph's node mask for the arm the channel is limited to.
   Return NULL if the channel has no arm restriction. */
PRIVATE __forceinline dword const *animation_channel_get_node_mask(c_animation_channel const *channel)
{
	dword const *graph_mask = NULL;
	if (channel->flags & k_channel_left_arm_only_flag)
		graph_mask = graph_tag_get(channel->graph_tag_index)->left_arm_node_mask;
	else if (channel->flags & k_channel_right_arm_only_flag)
		graph_mask = graph_tag_get(channel->graph_tag_index)->right_arm_node_mask;
	return graph_mask;
}

// Applies the pose for a yaw and pitch of aim where node_mask and the channel's arm mask allow it.
// An aiming screen describes a clip whose frames form a grid of yaw columns and pitch rows.
// A clip without one leaves the pose alone. Even a missing screen can trigger variant requests.
// @retail 0x1c7100
void c_animation_channel::sample_aiming(real yaw, real pitch, real weight, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms)
{
	// Taking the address keeps the mask in its argument slot.
	dword const *const *node_mask_address = &node_mask;
	if (animation_id.index != NONE)
	{
		// The lookup returns the address of grid.right_yaw_per_frame, the first member of
		// s_blend_screen::grid. The cast recovers the whole aiming grid just past the name.
		s_aiming_screen const *screen = (s_aiming_screen const *)animation_graph_get_aiming_screen(
			graph_tag_get(graph_tag_index), animation_id);

		if (screen)
		{
			dword const *graph_mask = animation_channel_get_node_mask(this);
			dword const *mask = NULL;
			s_graph_inheritance *inheritance;

			if (graph_mask || *node_mask_address)
			{
				mask = node_masks_combine(graph_mask, *node_mask_address);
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

// Samples a fraction (0 to 1) of the animation, whatever the channel's current frame.
// @retail 0x1c7200
void c_animation_channel::sample_ratio(real ratio, real weight, long node_count, real_quaternion_transform *transforms,
	dword const *node_mask)
{
	s_tag_instance *tags = g_tag_instances;
	dword const *graph_mask = NULL;
	dword const *mask;
	s_graph_inheritance *inheritance;

	// Keep the arm lookup here as in sample, so the compiler uses the saved tag table.
	if (flags & k_channel_left_arm_only_flag)
	{
		graph_mask = ((s_graph_tag *)tags[graph_tag_index & k_animation_graph_index_mask].bytes)->left_arm_node_mask;
	}
	else if (flags & k_channel_right_arm_only_flag)
	{
		graph_mask = ((s_graph_tag *)tags[graph_tag_index & k_animation_graph_index_mask].bytes)->right_arm_node_mask;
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
