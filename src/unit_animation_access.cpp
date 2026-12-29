// @flags /O2 /arch:SSE /Gr
/* Questions about a unit's animation: how far the base animation is, which animations the unit's graph (the tag
   that lists them) has for a mode, a weapon and a set, and how long they take. Also chooses the mode for a
   stance and resets two layers of the animation control (unit_animation_access.h) for
   unit_animation_control.cpp. The mode, the weapon class, the weapon type and the set are string ids
   (s_animation_names in animation_state.h). The set names the action, such as idle or a reload.
   Start at unit_animation_get_elapsed_time for playback and unit_animation_mode_from_stance for mode selection. */

#include "string_handles.h"
#include "base_definitions.h"
#include "x87_round.h"
#include <string.h>
#include "globals.h"
#include "unit_animation_access.h"
#include "animation_state.h"
#include "unit_animation_layers.h"
#include "animation_channel_status.h"
#include "animation_graph_lookups.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include "unit_object_type.h"
#include "bitstream_vectors.h"

enum
{
	_animation_periodic_lipsync = 0x8000145,
	_animation_triggered_lipsync = 0xc00024d,
	_animation_channel_blend = 0x800004d,
	_animation_mode_retreat = 0x4000089,
	_animation_mode_impulse_reaction = 0x70000c9,
	k_stance_preload_requests = 4,
	k_animation_lookup_no_flags = 0
};

/* Tells whether a channel has an animation. */
PRIVATE __forceinline bool channel_valid(c_animation_channel const *channel)
{
	return channel->graph_tag_index != NONE && channel->animation_id.index != NONE;
}

/* Tells whether the sound layer, which moves the lips with speech, is active. It needs a periodic animation and
   either a layer weight of at least 0.0001 or a countdown of 1 to 6 ticks. At zero weight those ticks show
   frame 17 if it exists. */
// @retail 0x10db60
bool unit_animation_periodic_layer_active(long unit_index)
{
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(ANIMATED_UNIT_GET(unit_index));
	bool has_weight = control->periodic_layer.layer_weight >= k_real_epsilon;
	bool due = control->periodic_frame_countdown > 0 && control->periodic_frame_countdown < k_periodic_frame_countdown_limit;

	return control->periodic_layer.periodic_animation.index != NONE && (has_weight || due);
}

// Gets a channel's position in its animation in seconds, or zero without a clip. Seeking or reversing changes
// this time along with the frame position.
static inline void channel_elapsed_seconds_get(c_animation_channel const *channel, real *elapsed)
{
	real time = 0.0f;

	if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
		time = channel->frame_position * (1.0f / k_animation_frames_per_second);
	*elapsed = time;
}

// Returns the current time in the base animation in seconds, or zero without a clip.
// The optional duration covers the whole clip, including frames already played.
// @retail 0x10f690
real unit_animation_get_elapsed_time(long unit_index, real *duration)
{
	c_animation_channel *channel = &UNIT_ANIMATION_STATE(ANIMATED_UNIT_GET(unit_index))->channels[_animation_channel_base];

	if (duration)
	{
		real length = 0.0f;
		if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
		{
			s_graph_tag *graph = ANIMATION_GRAPH_OF(channel->graph_tag_index);
			length = (real)animation_graph_resolve_and_request(graph, channel->animation_id)->frame_count *
				(1.0f / k_animation_frames_per_second);
		}
		*duration = length;
	}

	real time;
	channel_elapsed_seconds_get(channel, &time);
	return time;
}

/* Returns the time in seconds of the base animation's first primary event, which marks a moment such as a blow,
   or -1 if it has none. */
// @retail 0x10f7f0
real unit_animation_get_event_time(long unit_index)
{
	return UNIT_ANIMATION_STATE(ANIMATED_UNIT_GET(unit_index))->channels[_animation_channel_base].get_event_time();
}

/* Tells whether a flinch is playing on the control's third channel. That channel also plays an overlay of the
   unit at other times, which does not count. */
// @retail 0x10f890
bool unit_is_playing_hit_reaction(long unit_index)
{
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(ANIMATED_UNIT_GET(unit_index));
	bool result = false;

	if (control->channels[_unit_overlay_flinch_or_default].graph_tag_index != NONE &&
		control->channels[_unit_overlay_flinch_or_default].animation_id.index != NONE &&
		(control->channels[_unit_overlay_flinch_or_default].flags & k_channel_plays_flag) &&
		!(control->channels[_unit_overlay_flinch_or_default].status_flags & k_channel_stands_still_mask) &&
		TEST_FIELD_BIT(control->is_playing_hit_reaction))
		result = true;
	return result;
}

/* Kept out of line to match the original's code. */
__declspec(noinline) long unit_animation_get_overlay_name(long unit_index);

// Returns the name of the action overlay (the control's first channel), even if it has ended, or NONE.
// @retail 0x10f8f0
long unit_animation_get_overlay_name(long unit_index)
{
	c_animation_channel *channel = &UNIT_ANIMATION_CONTROL(ANIMATED_UNIT_GET(unit_index))->channels[_unit_overlay_action];
	long name = NONE;

	if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
		name = channel->set_id;
	return name;
}

/* Moves the base animation to the given time and returns true if the unit has a graph and a base clip.
   Measures seconds from the start or, with from_end, back from the end. Returns false without a graph
   or a base clip. */
// @retail 0x10f930
bool unit_animation_seek(long unit_index, real time, bool from_end)
{
	s_animation_state *state = UNIT_ANIMATION_STATE(ANIMATED_UNIT_GET(unit_index));
	c_animation_channel *channel = &state->channels[_animation_channel_base];
	bool result = false;

	if (state->graph_tag_index != NONE && channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
	{
		real seconds = from_end ? animation_channel_get_duration(channel) - time : time;

		// The base channel is checked again after computing the seek time to match the original's code.
		if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
			channel->set_frame_position(seconds * k_animation_frames_per_second);
		result = true;
	}
	return result;
}

// Returns the phase of the base animation relative to its primary or secondary event.
// Using the nearest whole frame, it returns _before_animation_event before the event and
// _animation_event_reached from the event frame onward. It returns _animation_event_absent
// if there is no clip or no such event.
// @retail 0x10f720
long unit_animation_get_event_phase(long unit_index, bool primary)
{
	s_animation_state *state = UNIT_ANIMATION_STATE(ANIMATED_UNIT_GET(unit_index));
	c_animation_channel *channel = &state->channels[_animation_channel_base];
	long result = _animation_event_absent;

	if (state->graph_tag_index != NONE && channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
	{
		s_graph_tag *graph = ANIMATION_GRAPH_OF(channel->graph_tag_index);
		s_animation *animation = animation_graph_resolve_and_request(graph, channel->animation_id);
		long event_frame = primary ? animation_primary_event_frame(animation) : animation_secondary_event_frame(animation);

		if (event_frame == NONE)
			return _animation_event_absent;

		real time;
		channel_elapsed_seconds_get(channel, &time);

		long current_frame = real_to_long(time * k_animation_frames_per_second);
		result = (event_frame > current_frame) + (long)_animation_event_reached;
	}
	return result;
}

/* Looks an animation up in a graph by its name alone. */
static __forceinline void named_animation_copy(c_animation_in_graph *out, s_graph_tag *graph, long name)
{
	c_animation_in_graph animation = graph->animation_by_name(name);
	memcpy(out, &animation, sizeof(animation));
}

/* Clears the layer that sounds drive and looks its two animations up in the unit's graph. */
// @retail 0x10dbc0
void unit_animation_periodic_layer_reset(long unit_index)
{
	s_animated_unit *unit = ANIMATED_UNIT_GET(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);

	memset(&control->periodic_layer, 0, sizeof(control->periodic_layer));
	named_animation_copy(&control->periodic_layer.periodic_animation,
		ANIMATION_GRAPH_OF(state->graph_tag_index), _animation_periodic_lipsync);
	named_animation_copy(&control->periodic_layer.triggered_animation,
		ANIMATION_GRAPH_OF(state->graph_tag_index), _animation_triggered_lipsync);
	control->periodic_layer.layer_weight = 0.0f;
	control->periodic_layer.sound_tag_index = NONE;
}

/* Clears the blend of the 13 channels and looks its animation up in the unit's graph. */
// @retail 0x10e920
void unit_animation_channel_blend_reset(long unit_index)
{
	s_animated_unit *unit = ANIMATED_UNIT_GET(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);

	memset(&control->channel_blend, 0, sizeof(control->channel_blend));
	control->channel_blend.channel = NONE;
	c_animation_in_graph animation = ANIMATION_GRAPH_OF(state->graph_tag_index)->animation_by_name(_animation_channel_blend);
	control->channel_blend.animation = animation;
}

// Chooses the animation mode for the unit's stance and crouch. The first change after reset is immediate.
// The next four requests for a different mode preload it while the current mode plays.
// Vertical movement and no_request skip this delay.
// @retail 0x10eef0
long unit_animation_mode_from_stance(long unit_index, bool crouched, bool no_request)
{
	s_animated_unit *unit = ANIMATED_UNIT_GET(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	long mode = _string_id_current;
	long stance_name = unit->stance_name;

	// Some stances have a separate mode for the crouched pose.
	switch (stance_name)
	{
	case _animation_mode_vertical:
		mode = stance_name;
		break;
	case _animation_mode_retreat:
		mode = _animation_mode_retreat;
		break;
	case _unit_mode_ignores_facing:
		mode = _unit_mode_ignores_facing;
		break;
	case _animation_mode_after_script:
		mode = crouched ? _animation_mode_crouched : _animation_mode_after_script;
		break;
	case _animation_mode_default:
		// The crouched mode immediately follows the default in the string table.
		mode = (long)_animation_mode_default + (crouched ? 1 : 0);
		break;
	case _animation_flinch:
		mode = _animation_flinch;
		break;
	case _unit_mode_skip_idle_turn:
		mode = _unit_mode_skip_idle_turn;
		break;
	case _animation_mode_impulse_reaction:
		mode = _animation_mode_impulse_reaction;
		break;
	}

	// Only a change from a known mode needs time to load its animations.
	if (mode != _string_id_current && mode != _animation_mode_vertical && !no_request)
	{
		long current_mode;
		long current_set;

		if (unit_animation_get_current_names(unit_index, &current_mode, &current_set) && current_mode != mode)
		{
			if (--control->stance_request_delay < 0)
			{
				control->stance_request_delay = k_stance_preload_requests;
			}
			else
			{
				UNIT_ANIMATION_STATE(unit)->resources_request(mode, _string_id_current, _string_id_current, true, false);
				mode = current_mode;
			}
		}
	}
	return mode;
}

/* Tells whether the unit's graph has an animation for a mode and set with the unit's weapon. */
// @retail 0x10f340
bool unit_animation_has_action(long unit_index, long mode, long set)
{
	s_animated_unit *unit = ANIMATED_UNIT_GET(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	c_animation_in_graph animation_id;
	s_animation_names found;
	s_animation_names names;

	state->animation_lookup(&names, &found, mode, _string_id_current, _string_id_current, set,
		k_animation_lookup_no_flags, &animation_id);
	if (animation_id.index != NONE)
		return true;
	return false;
}

/* Kept out of line to match the original's code. */
__declspec(noinline) byte unit_animation_has_overlay(long unit_index, long mode, long set);

/* Tells whether the unit's graph has an overlay for a mode and set with the unit's weapon. For the current
   mode, falls back to the default mode if the unit has no active stance. */
// @retail 0x10f3b0
byte unit_animation_has_overlay(long unit_index, long mode, long set)
{
	s_animated_unit *unit = ANIMATED_UNIT_GET(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);

	if (mode == _string_id_current)
	{
		mode = state->current_mode;
		if (mode == NONE)
			mode = _animation_mode_default;
	}
	else if (mode == _string_id_default)
	{
		mode = _animation_mode_default;
	}
	c_animation_in_graph animation_id = ANIMATION_GRAPH_OF(state->graph_tag_index)->overlay_get(
		mode, state->current_weapon_class, state->current_weapon_type,
		set, NULL, NULL, NULL);
	return animation_id.index != NONE;
}

// Tells whether the unit can hold a weapon in a mode, which takes an idle animation for the weapon's class
// and type.
// @retail 0x10fcd0
byte unit_animation_supports_weapon(long unit_index, long mode, long weapon_class, long weapon_type)
{
	s_animated_unit *unit = ANIMATED_UNIT_GET(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	c_animation_in_graph animation_id;
	s_animation_names found;
	s_animation_names names;

	state->animation_lookup(&names, &found, mode, weapon_class, weapon_type, _animation_idle,
		k_animation_set_tries_default_set_flag, &animation_id);
	return animation_id.index != NONE;
}

/* the contents of a tag */
#define TAG_GET(index) (g_tag_instances[(index) & k_tag_index_mask].bytes)

/* Finds the animation for a mode and set and fills in the root node's matrix at the start of that animation.
   Returns true if it finds one and false if not. The lookup uses the default weapon type and the unit's
   weapon class. use_default_weapon_class selects the default class instead. lookup_flags takes the
   k_animation_set_* flags. With k_animation_set_tries_default_set_flag the lookup tries the idle set if the
   requested set has no animation. */
// @retail 0x10f9b0
bool unit_animation_get_start_matrix(long unit_index, long mode, long set, long lookup_flags,
	transform4x3f *matrix, bool use_default_weapon_class)
{
	s_animated_unit *unit = ANIMATED_UNIT_GET(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	bool result = false;
	c_animation_in_graph animation_id;
	s_animation_names found;
	s_animation_names names;

	state->animation_lookup(&names, &found, mode, use_default_weapon_class ? _string_id_default : _string_id_current,
		_string_id_default, set, lookup_flags, &animation_id);
	if (animation_id.index != NONE)
	{
		s_object_definition *definition = (s_object_definition *)TAG_GET(unit->definition_index);
		s_model_tag_view *model = (s_model_tag_view *)TAG_GET(definition->model_tag_index);

		state->animation_matrix_get(animation_id, 0.0f, (long)TAG_GET(model->render_model_index), matrix);
		result = true;
	}
	return result;
}

/* Returns true if playback is disabled, paused or ended. A start delay alone does not count.
   This is the same test as animation_channel_is_stopped, written out to match the original's code. */
PRIVATE inline long channel_stopped(c_animation_channel const *channel)
{
	long playing = (channel->flags & k_channel_plays_flag) && !(channel->status_flags & k_channel_stands_still_mask);

	return !(byte)playing;
}

// Tells whether the animation state has finished. A frozen state is finished. Otherwise checks
// whether the transition has stopped, or the base animation if there is no transition.
// Without either clip, only a frozen state counts as finished.
// @retail 0x10ee20
bool unit_animation_state_finished(s_animation_state *state)
{
	bool result = (state->flags & k_animation_state_is_frozen_flag) != 0;

	if (!result)
	{
		if (channel_valid(&state->channels[_animation_channel_transition]))
			result = channel_stopped(&state->channels[_animation_channel_transition]);
		else if (channel_valid(&state->channels[_animation_channel_base]))
			result = animation_channel_is_stopped(&state->channels[_animation_channel_base]);
	}
	return result;
}

/* Gets the timing of an animation and returns true if it finds a clip, even without a primary event.
   Tries an overlay in the current stance if the base lookup fails. Both tick outputs are required.
   event_ticks measures ticks to the primary event and duration_ticks measures ticks to the end.
   Either distance pointer can be null. Each requested distance sums movement values up to the
   corresponding time. Without a primary event, event_ticks is NONE and event_distance is zero.
   A missing clip or an unfinished awake countdown returns false and leaves the outputs alone. */
// @retail 0x10fa80
bool unit_animation_get_timing(long unit_index, long mode, long set, short *event_ticks, real *event_distance,
	short *duration_ticks, real *total_distance)
{
	bool result = false;

	// New units must finish their awake countdown. The original still reads the unit for index NONE.
	if (unit_index == NONE || ANIMATED_UNIT_GET(unit_index)->awake_countdown <= 0)
	{
		s_animated_unit *unit = ANIMATED_UNIT_GET(unit_index);
		s_animation_state *state = UNIT_ANIMATION_STATE(unit);
		c_animation_in_graph found_id;
		s_animation_names names;
		s_animation_names found;
		s_animation *animation;

		// Look for a base animation with the unit's current weapon.
		state->animation_lookup(&names, &found, mode, _string_id_current, _string_id_current, set,
			k_animation_set_is_unused_flag, &found_id);
		c_animation_in_graph animation_id = found_id;
		if (animation_id.index != NONE)
			animation = animation_graph_resolve_and_request(ANIMATION_GRAPH_OF(state->graph_tag_index), animation_id);
		else
		{
			// Try the overlay on a copy so the action playing on the unit stays intact.
			// Raw storage avoids constructing a fresh channel before the copy.
			byte channel_storage[sizeof(c_animation_channel)];
			c_animation_channel &channel = *(c_animation_channel *)channel_storage;
			channel.copy_from(&UNIT_ANIMATION_CONTROL(unit)->channels[_unit_overlay_action]);
			animation = NULL;
			if (state->overlay_play_for_class(&channel, k_channel_usual_flags, _string_id_current, _string_id_current, set) &&
				channel_valid(&channel))
			{
				animation_id = channel.animation_id;
				animation = channel.animation_channel_get_clip();
			}
		}

		// Sum the movement stored in the clip, through the primary event and through the whole clip.
		// animation_measure_travel_distances steps one value per frame although a frame can store 2, 3 or 4,
		// so the sums can mix axes and turns.
		// Without an event, event_distance is zero and event_ticks is NONE.
		if (animation)
		{
			long event_frame = animation_primary_event_frame(animation);
			long frames = animation->frame_count;
			animation_measure_travel_distances(ANIMATION_GRAPH_OF(state->graph_tag_index), animation_id,
				event_distance, total_distance);
			if (event_frame != NONE)
			{
				*event_ticks = (short)real_to_long((real)(event_frame * (1.0f / k_animation_frames_per_second)) *
					g_game_time_globals->ticks_per_second);
			}
			else
				*event_ticks = NONE;
			*duration_ticks = (short)real_to_long((real)(frames * (1.0f / k_animation_frames_per_second)) *
				g_game_time_globals->ticks_per_second);
			result = true;
		}
	}
	return result;
}
