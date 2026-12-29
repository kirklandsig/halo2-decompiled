/* An animation channel plays one clip, applies its pose to selected nodes and reports frame events,
   sounds and effects as it plays. Objects and first person weapons keep several channels. */

#ifndef ANIMATION_PLAYBACK_SAMPLING_H
#define ANIMATION_PLAYBACK_SAMPLING_H

#include "base_definitions.h"
#include "animation_graph_lookups.h"

enum e_animation_event_category
{
	_animation_event_category_frame = 0,
	_animation_event_category_sound = 1,
	_animation_event_category_effect = 2,
};

/* Playback flags in c_animation_channel.flags. Pass them to c_animation_channel::set or
   s_animation_state::channel_start.
   A successful c_animation_channel::set starts playback at frame zero and rate 1.
   s_animation_state::channel_start uses the flags from k_channel_refresh_frame_on_start_flag
   through k_channel_picks_variant_flag. The refresh flag calls set_frame_position at zero
   to update upcoming events and check whether one tick of active playback reaches the end. */
enum
{
	k_channel_plays_flag = 1,
	k_channel_loops_flag = 2,
	k_channel_refresh_frame_on_start_flag = 4,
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
	/* Allow the graph's entries (sounds and effects) for one of the two weapons. Playback skips an entry
	   marked k_graph_entry_plays_for_*_weapon_flag unless the channel has the flag for that weapon. */
	k_channel_plays_primary_weapon_entries_flag = 0x1000,
	k_channel_plays_offhand_weapon_entries_flag = 0x2000,
	_channel_scripted_bit = 14,
	k_channel_scripted = 1 << _channel_scripted_bit,
	k_channel_starts_late_flag = 0x8000,  /* after two ticks */

	k_channel_without_events_mask = k_channel_without_frame_events_flag |
		k_channel_without_sounds_flag | k_channel_without_effects_flag,
	/* the usual flags for starting a clip, both base animations and overlays */
	k_channel_usual_flags = k_channel_plays_flag | k_channel_loops_flag | k_channel_refresh_frame_on_start_flag |
		k_channel_resets_rate_flag | k_channel_picks_variant_flag | k_channel_picks_variant_on_loop_flag,
};

/* Playback status in c_animation_channel.status_flags */
enum
{
	k_channel_is_paused_flag = 1,
	k_channel_is_ending_flag = 2,  /* one tick reaches the upper limit ignoring delay, or set_frame_last ends the clip */
	k_channel_has_looped_flag = 4,  /* on the last advance */
	_channel_has_ended_bit = 3,
	k_channel_has_ended_flag = 1 << _channel_has_ended_bit,
	k_channel_stands_still_mask = k_channel_is_paused_flag | k_channel_has_ended_flag,
	k_channel_is_at_end_mask = k_channel_is_ending_flag | k_channel_has_ended_flag,
};

/* How the channel found its clip. After a mode or weapon change, s_animation_state::channel_refresh
   uses this to look the clip up again. A set is the name under which the graph lists a base
   animation, an overlay or a list of animations.
   channel_refresh looks up animations as sets, even named clips,
   and retries overlays, suspensions and functions. It clears the channel on failure or for
   indexed clips, transitions or source kind NONE. */
enum e_channel_source_kind
{
	_channel_source_animation = 0,  /* of a set, or a named one */
	_channel_source_overlay = 1,
	_channel_source_indexed = 2,  /* found by item and place in the set */
	_channel_source_transition = 3,
	_channel_source_suspension = 4,
	_channel_source_function = 5,
};

struct real_quaternion_transform;
struct s_animation_state;

/* One event passed to the channel's callback as playback crosses its frame.
   The sound callbacks in src/cameras/first_person_users.cpp read it as s_first_person_event, a view that
   has only the low byte of flags and omits the marker. */
struct s_animation_frame_event
{
	short category; /* e_animation_event_category */
	short frame;
	long tag_index; /* the sound or effect to start, NONE for a frame event */
	long type; /* the kind of a frame event, NONE for a sound or an effect */
	long flags; /* the flags of the graph's entry for the sound or effect, 0 for a frame event */
	long marker_name; /* Sounds copy the event's marker, which can be NONE or _marker_unspecified.
	                     Other events use _marker_unspecified. */
};

/* Receive a frame event, sound or effect and its frame number as playback crosses that frame.
   The caller supplies user, usually the index of the object playing the animation. */
typedef void (__stdcall *animation_event_callback)(long user, real frame, s_animation_frame_event const *event);

/* One clip and its playback position. The state keeps three channels and units add more for overlays. */
class c_animation_channel
{
public:
	c_animation_channel();
	/* Both reset and clear empty the channel and restore frame zero and normal speed. */
	void reset();
	void clear();
	/* Copy the entire playback state and return this channel. */
	c_animation_channel *copy_from(c_animation_channel const *other);

	/* Return true when the channel takes the requested clip at frame zero and rate 1,
	   with the delay specified by flags. Return false and leave playback alone if the
	   graph or clip index is NONE. */
	bool set(long graph_tag_index, word flags, c_animation_in_graph animation_id, long set_id, char item_index,
		char animation_index, char source_kind);
	/* Request the clip data and return its definition, or NULL for an empty channel. */
	s_animation *animation_channel_get_clip() const;

	/* End the current clip on its last frame and cancel any start delay. */
	void set_frame_last();
	/* Clamp to the clip and refresh the upcoming events without reporting any. */
	void set_frame_position(real frame);
	/* Mark frame event types strictly beyond the current position, even if dispatch is disabled.
	   Look ahead through frame_count + 1 at positive rates, otherwise back through frame zero. */
	void update_events();

	/* Apply the current pose within node_mask (NULL for all nodes) and any arm restriction.
	   Supply 16-byte-aligned transforms. During the start delay, a clip that is not a base animation
	   (_animation_type_base), such as an overlay, leaves the pose alone and only requests data.
	   The render model, unused and object_index are ignored. */
	void sample(void const *render_model, real weight, dword const *node_mask, long node_count,
		real_quaternion_transform *transforms, long unused, long object_index);

	/* Seek from the first frame (0) to the last (1), clamping at either end without reporting events. */
	void set_frame_ratio(real ratio);
	/* Run one tick of playback. Clear both event masks, then count down any start delay.
	   Otherwise advance the channel if it is playing and neither paused nor ended. */
	void update(s_animation_state *state, animation_event_callback callback, long user);
	/* Seek as in set_frame_ratio, canceling any delay and reporting enabled events
	   from the lower position up to but excluding the higher one. */
	void set_frame_ratio_and_advance(real ratio, s_animation_state *state,
		animation_event_callback callback, long user);

	/* Return the current position as a fraction of the clip from 0 to 1, or zero without a clip.
	   The divisor is the full frame count, so the last whole frame falls short of 1. */
	real get_frame_ratio() const;
	/* Return the duration of the clip in seconds at rate 1, or zero without a clip. */
	__declspec(noinline) real get_duration() const;
	/* Return seconds to the first primary event from the start at rate 1, or -1 if absent. */
	real get_event_time() const;
	/* allows_blend_in returns true if the pose can blend into this clip.
	   allows_transition_offset returns true if the root can move toward the next clip's
	   starting position during the transition. Both return true for an empty channel. */
	bool allows_blend_in() const;
	bool allows_transition_offset() const;

	/* Return true if the channel has a graph and clip and write the current whole frame's position key
	   and velocity per second. Velocity is the change to the next key times 30 times the signed playback rate.
	   A position key is one frame's position relative to the object's origin.
	   Velocity is zero on the last frame, even in reverse.
	   Without keys both outputs are zero. On failure return false and leave both outputs alone. */
	bool velocity_get(vector3f *position_out, vector3f *velocity) const;
	/* Read the movement and turn stored for the current whole frame, in units and radians per second
	   at the playback rate. Both are zero without a clip. Unlike velocity_get, this ignores position keys. */
	void movement_rate_get(vector3f *velocity, real *turn_rate) const;

	/* Sample the pose at yaw and pitch in radians. An aiming screen arranges the clip's frames
	   in columns of yaw and rows of pitch. Without a screen the lookup can still request data
	   but leaves the pose unchanged. See "Two frames" in src/animation/animation_node_sampling.cpp. */
	void sample_aiming(real yaw, real pitch, real weight, dword const *node_mask, long node_count,
		real_quaternion_transform *transforms);
	/* Sample from first to last frame (ratio 0 to 1) without moving the channel. */
	void sample_ratio(real ratio, real weight, long node_count, real_quaternion_transform *transforms,
		dword const *node_mask);

	long graph_tag_index; /* NONE on an empty channel */
	c_animation_in_graph animation_id;
	/* The set or name used to find the clip. Indexed clips, the hit reactions, also keep the item index
	   (the side of the hit) and the animation's index within that item, before variant selection.
	   NONE if unused. */
	long set_id;
	char item_index;
	char animation_index;
	short source_kind; /* e_channel_source_kind or NONE */
	byte delay_ticks; /* ticks before playback advances. Base poses can still be sampled. */
	byte status_flags;
	union
	{
		word flags;
		struct
		{
			word is_playing : 1;
			word is_looping : 1;
			word other_flags : 14; /* the rest of the playback flags above */
		};
	};
	short triggered_events; /* frame events from the last update or explicit advance, as bits (1 << type) */
	short remaining_events; /* Each bit marks an upcoming frame event type. Every update clears the bits first. */
	real rate; /* 1 plays 30 frames per second. A negative rate plays backwards. */
	real frame_position; /* fractional frame, counted from zero */
};

/* Advance toward an absolute frame and report enabled events in either direction, including
   the lower frame but excluding the higher. Reverse playback holds at zero without ending.
   At the end, checking again from the old position can repeat callbacks. Carry excess into at
   most one loop. If a callback changes the inheritance or clip index, leave the new clip's
   position alone. The check ignores the graph tag index. */
void __stdcall c_animation_channel_advance(c_animation_channel *channel, real frame, s_animation_state *state,
	animation_event_callback callback, long user);

/* Fill the decoder input, waiting for the clip data if needed.
   The channel must have a valid graph tag even if its animation ID is empty.
   An empty animation ID leaves data alone. */
void __fastcall c_animation_channel_data_get(c_animation_channel const *channel, s_animation_data *data);

/* Decode a node's position at a whole frame, dropping the fraction.
   The caller must check that the node has an animated position with has_animated_position().
   position_index is the number of set bits before this node in
   s_animation_data::get_animated_position_flags(). */
void __fastcall c_animation_channel_node_position_get(
	c_animation_channel const *channel, point3f *position, real frame, short position_index);

#endif
