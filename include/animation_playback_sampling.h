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
	bool set(long graph_tag_index, word flags, c_animation_in_graph animation_id, long unknown08, char unknown0c,
		char unknown0d, char unknown0e);
	s_animation *animation_channel_get_clip() const;
	void set_frame_last();
	void set_frame_position(real frame);
	void update_events();
	/* render_model, unused6 and unused7 are not read, though the objects look their render model up for this
	   call alone */
	void sample(void const *render_model, real weight, dword const *node_mask, long node_count,
		real_quaternion_transform *transforms, long unused6, long unused7);
	void set_frame_ratio(real ratio);
	void update(s_animation_state *state, animation_event_callback callback, long user);
	void set_frame_ratio_and_advance(real ratio, s_animation_state *state, animation_event_callback callback, long user);
	real get_frame_ratio() const;
	__declspec(noinline) real get_duration() const;
	real get_event_time() const;
	bool is_unflagged0() const;
	bool is_unflagged6() const;
	bool velocity_get(vector3f *delta, vector3f *velocity) const;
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
	/* 1 paused, 2 the next tick reaches the end, 4 looped in the last update, 8 ended */
	byte status_flags;
	/* 1 playing, 2 looping, 4 calls set_frame_position(0) at the start, 8 sets rate 1 at the start and
	   with a new variant, 0x10 picks a variant at the start, 0x20 picks one at each loop to frame 0,
	   0x40 interpolates between frames, 0x80, 0x100 and 0x200 leave out the frame, sound and effect
	   events, 0x400 samples only the right arm, 0x800 only the left arm, 0x1000 and 0x2000 allow the
	   sounds and effects whose entries have flag 4 and flag 2, 0x8000 delays the start by two ticks */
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

/* moves a channel to a frame and hands the events it passes to the callback */
void __stdcall c_animation_channel_advance(c_animation_channel *channel, real frame, s_animation_state *state,
	animation_event_callback callback, long user);

#endif
