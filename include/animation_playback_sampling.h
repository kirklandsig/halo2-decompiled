/* The animation channel (src/animation_playback_sampling.cpp): one animation of a graph tag
   (animation_graph_lookups.h) being played, with its current frame, rate and events. s_animation_state
   (animation_state.h) drives three of them. */

#ifndef ANIMATION_PLAYBACK_SAMPLING_H
#define ANIMATION_PLAYBACK_SAMPLING_H

#include "base_definitions.h"
#include "animation_graph_lookups.h"

struct real_quaternion_transform;
struct s_animation_state;

enum e_animation_event_category
{
	_animation_event_category_frame = 0,
	_animation_event_category_sound = 1,
	_animation_event_category_effect = 2,
};

/* an event an animation passes, as animation_events_dispatch hands it to its callback (0x14 bytes) */
struct s_animation_frame_event
{
	short category; /* e_animation_event_category */
	short frame;
	long tag_index; /* the sound or effect to start, NONE for a frame event */
	long type; /* the kind of a frame event, NONE for a sound or an effect */
	long flags; /* the flags of the graph's entry for the sound or effect, 0 for a frame event */
	long marker_name; /* where on the object; _marker_unspecified stands for no marker */
};

/* user is the value given to the channel's update; the objects' callbacks get the object's index in it */
typedef void (__stdcall *animation_event_callback)(long user, real frame, s_animation_frame_event const *event);

/* How a channel plays: c_animation_channel.flags. The flags from k_channel_starts_at_zero_flag to
   k_channel_picks_variant_flag count when an animation is started (s_animation_state::channel_start). */
enum
{
	k_channel_plays_flag = 1,
	k_channel_loops_flag = 2,
	k_channel_starts_at_zero_flag = 4,
	k_channel_resets_rate_flag = 8,  /* to 1, also when a loop picks another variant */
	k_channel_picks_variant_flag = 0x10,
	k_channel_picks_variant_on_loop_flag = 0x20,  /* if the loop goes back to frame 0 */
	_channel_interpolates_bit = 6,
	k_channel_interpolates_flag = 1 << _channel_interpolates_bit,
	k_channel_without_frame_events_flag = 0x80,
	k_channel_without_sounds_flag = 0x100,
	k_channel_without_effects_flag = 0x200,
	k_channel_right_arm_only_flag = 0x400,
	k_channel_left_arm_only_flag = 0x800,  /* takes precedence over the right arm */
	/* The entries of the graph for one of the two weapons (k_graph_entry_plays_for_*_weapon_flag) */
	k_channel_plays_primary_weapon_entries_flag = 0x1000,
	k_channel_plays_offhand_weapon_entries_flag = 0x2000,
	_channel_scripted_bit = 14,
	k_channel_scripted = 1 << _channel_scripted_bit,
	k_channel_starts_late_flag = 0x8000,  /* after two ticks */

	k_channel_without_events_mask = k_channel_without_frame_events_flag | k_channel_without_sounds_flag | k_channel_without_effects_flag,
	/* how the animations of the base channel usually start */
	k_channel_usual_flags = k_channel_plays_flag | k_channel_loops_flag | k_channel_starts_at_zero_flag |
		k_channel_resets_rate_flag | k_channel_picks_variant_flag | k_channel_picks_variant_on_loop_flag,
};

/* The state of a channel: c_animation_channel.status_flags */
enum
{
	k_channel_is_paused_flag = 1,
	k_channel_is_ending_flag = 2,  /* the next tick reaches the end */
	k_channel_has_looped_flag = 4,  /* on the last advance */
	_channel_has_ended_bit = 3,
	k_channel_has_ended_flag = 1 << _channel_has_ended_bit,
	k_channel_stands_still_mask = k_channel_is_paused_flag | k_channel_has_ended_flag,
	k_channel_is_at_end_mask = k_channel_is_ending_flag | k_channel_has_ended_flag,
};

/* Where the animation of a channel was found: c_animation_channel.source_kind, or NONE */
enum e_channel_source_kind
{
	_channel_source_animation = 0,  /* of a set, or a named one */
	_channel_source_overlay = 1,
	_channel_source_indexed = 2,  /* found by item and place in the set */
	_channel_source_transition = 3,
	_channel_source_suspension = 4,
	_channel_source_function = 5,
};

class c_animation_channel
{
public:
	c_animation_channel();
	void reset();
	void clear();
	c_animation_channel *copy_from(c_animation_channel const *other);
	bool set(long graph_tag_index, word flags, c_animation_in_graph animation_id, long set_id, char item_index,
		char animation_index, char source_kind);
	s_animation *animation_channel_get_clip() const;
	void set_frame_last();
	void set_frame_position(real frame);
	void update_events();
	/* Object callers look up the render model, but sample ignores render_model, unused6 and unused7. */
	void sample(void const *render_model, real weight, dword const *node_mask, long node_count,
		real_quaternion_transform *transforms, long unused6, long unused7);
	void set_frame_ratio(real ratio);
	void update(s_animation_state *state, animation_event_callback callback, long user);
	void set_frame_ratio_and_advance(real ratio, s_animation_state *state, animation_event_callback callback, long user);
	real get_frame_ratio() const;
	__declspec(noinline) real get_duration() const;
	real get_event_time() const;
	bool allows_blend_in() const;
	bool allows_transition_offset() const;
	bool velocity_get(vector3f *position_out, vector3f *velocity) const;
	void movement_rate_get(vector3f *velocity, real *turn_rate) const;
	void sample_aiming(real yaw, real pitch, real weight, dword const *node_mask, long node_count,
		real_quaternion_transform *transforms);
	void sample_ratio(real ratio, real weight, long node_count, real_quaternion_transform *transforms,
		dword const *node_mask);

	long graph_tag_index;
	c_animation_in_graph animation_id;
	/* what the animation was looked up by: its set or name, and its item and place in the set (or NONE) */
	long set_id;
	char item_index;
	char animation_index;
	short source_kind; /* e_channel_source_kind or NONE */
	byte delay_ticks; /* the ticks left before the animation starts */
	byte status_flags;
	union
	{
		word flags;
		struct
		{
			word is_playing : 1;
			word is_looping : 1;
			word flags2 : 14;
		};
	};
	short triggered_events; /* the frame events of the last update, as bits (1 << type) */
	short remaining_events; /* the frame events still ahead, as bits */
	real rate; /* 1 plays 30 frames per second; a negative rate plays backwards */
	real frame_position;
};

/* Reports events from the lower frame up to but excluding the higher frame in either direction.
   On reaching the end, it checks again from the old position, so callbacks can repeat. */
void __stdcall c_animation_channel_advance(c_animation_channel *channel, real frame, s_animation_state *state,
	animation_event_callback callback, long user);

void __fastcall c_animation_channel_data_get(c_animation_channel const *channel, s_animation_data *data);

/* Decodes one node's position at a frame, cut to a whole one. node_index counts only the nodes that have
   an animated position (s_animation_data::has_animated_position). */
void __fastcall c_animation_channel_node_position_get(
	c_animation_channel const *channel, point3f *position, real frame, short node_index);

#endif
