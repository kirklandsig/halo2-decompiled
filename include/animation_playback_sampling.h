/* The animation channel (src/animation_playback_sampling.cpp): one animation of a graph tag
   (animation_graph_lookups.h) being played, with its current frame, rate and events. s_animation_state
   (animation_state.h) drives three of them. */

#ifndef ANIMATION_PLAYBACK_SAMPLING_H
#define ANIMATION_PLAYBACK_SAMPLING_H

#include "base_definitions.h"
#include "animation_graph_lookups.h"

struct real_quaternion_transform;
struct s_animation_state;

/* an event an animation passes, as animation_events_dispatch hands it to its callback (0x14 bytes) */
struct s_animation_frame_event
{
	short category; /* 0 a frame event, 1 a sound, 2 an effect */
	short frame;
	long tag_index; /* the sound or effect to start, NONE for a frame event */
	long type; /* the kind of a frame event, NONE for a sound or an effect */
	long flags; /* the flags of the graph's entry for the sound or effect, 0 for a frame event */
	long marker_name; /* where on the object; 0x600008a stands for no marker */
};

/* user is the value given to the channel's update; the objects' callbacks get the object's index in it */
typedef void (__stdcall *animation_event_callback)(long user, real frame, s_animation_frame_event const *event);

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
	void movement_rate_get(vector3f *vector, real *value) const;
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
	/* 0 an animation of a set or a named one, 1 an overlay, 2 one found by item and place in the set,
	   3 a transition, 4 a suspension animation, 5 a function animation, or NONE */
	short source_kind;
	byte delay_ticks; /* the ticks left before the animation starts */
	/* Mask 1 pauses playback. Mask 2 signals the end on the next tick or a call to set_frame_last.
	   Mask 4 records a loop on the last advance and mask 8 marks the end. */
	byte status_flags;
	/* Flag 1 enables playback and 2 enables looping. At startup, 4 calls set_frame_position(0)
	   and 8 sets the rate to 1. Flag 0x10 picks a variant at startup and 0x20 picks one on each
	   loop to frame 0, resetting the rate to 1 if flag 8 is set. Flag 0x40 requests interpolation.
	   Flags 0x80, 0x100 and 0x200 suppress frame, sound and effect events
	   respectively. The left arm mask (0x800) takes precedence over the right arm mask (0x400).
	   Sound and effect entries with flag 4 require 0x1000 and those with flag 2 require 0x2000.
	   Flag 0x8000 delays the start by two ticks. */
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
