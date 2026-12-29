// @flags /O2 /arch:SSE /Gr
/* Starting, updating and stopping the looping sounds of objects, effects, impacts and scripts, and the
   slots for sounds that play once, with the time each has left. For playback each frame, start at
   object_looping_sound_update, at the end. sound_path_is_farther compares paths by distance.
   A sound tag is the definition the map supplies for playback. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "sound_spatialization.h"
#include "x87_round.h"
#include "globals.h"
#include "bit_vector.h"
#include "layout_checks.h"
#include "object_datum.h"
#include "object_script_values.h"
#include "sound_sources.h"
#include "object_queries.h"
#include "object_looping_sound_playback.h"
#include "sound_permutations.h"
#include "sound_playback.h"
#include "sound_definition_records.h"
#include "record_pool.h"
#include "looping_sound_tag_lookup.h"
#include "cutscene_state.h"
#include "looping_sound_tag_control.h"
#include "sound_playback_lookup.h"
#include "object_function_lookup.h"
#include "sound_source_updates.h"
#include "looping_sounds.h"
#include "simulation_entity_create.h"
#include "object_attachment.h"
#include "vector3d_compression.h"

#define k_seconds_per_millisecond 0.001f
#define k_looping_sound_fast_fade_seconds 0.01f

enum
{
	k_looping_sound_stop_requested_flag = 1 << _object_looping_sound_stop_requested_bit,
	k_looping_sound_detached_in_cutscene_flag = 1 << _object_looping_sound_detached_in_cutscene_bit,
	// The range test clears only the high byte's audibility bit.
	k_clear_audible_mask = 0xff ^ (1 << (_object_looping_sound_was_audible_bit - 8)),
	k_looping_sound_positional_types = (1 << _object_looping_sound_on_object) |
		(1 << _object_looping_sound_on_impact) | (1 << _object_looping_sound_on_effect),
	k_looping_sound_running_states = (1 << _object_looping_sound_started) | (1 << _object_looping_sound_playing)
};

// Returns the loop selected by the low half of the index. Requires a live index.
static inline s_looping_sound_datum *looping_sound_get(long datum_index)
{
	return (s_looping_sound_datum *)g_object_looping_sounds->data + (datum_index & k_record_pool_index_mask);
}

// Returns the first slot for this sound tag, or NONE.
static inline long sound_impulse_slot_find(long tag_index)
{
	long i = 0;
	s_impulse_sound_slot *slot = g_object_looping_sound_globals->slots;

	for (; i < k_impulse_sound_slot_count; i++, slot++)
	{
		if (slot->tag_index == tag_index)
		{
			return i;
		}
	}
	return NONE;
}

// Reserves a slot for a sound that plays once and returns its index or NONE. Records the start tick.
// Reuses the tag's slot, fading ordinary playback, or takes the first free or expired slot among the 16.
// For a sound with one pitch range, it chooses a permutation (a variation of the sound).
// @retail 0x189ee0
long sound_impulse_slot_acquire(long tag_index)
{
	long slot_index = NONE;
	long free_index = NONE;

	for (long i = 0; i < k_impulse_sound_slot_count; i++)
	{
		s_impulse_sound_slot *slot = &g_object_looping_sound_globals->slots[i];

		if (slot->tag_index == tag_index)
		{
			// An active animation slot holds a unit index, so skip the fade.
			if (!slot->tracks_unit_animation)
			{
				sound_playback_fade_out(slot->unit_or_sound_index);
			}
			slot_index = i;
		}
		else if (free_index == NONE)
		{
			if (slot->tag_index == NONE)
			{
				free_index = i;
			}
			else
			{
				real duration = sound_permutation_choice_duration(slot->tag_index, &slot->permutation);
				long ticks = real_to_long((real)g_game_time_globals->ticks_per_second * duration);

				if (slot->start_time + ticks <= g_game_time_globals->game_time)
				{
					free_index = i;
				}
			}
		}
	}

	if (slot_index == NONE)
	{
		if (free_index == NONE)
		{
			goto done;
		}
		slot_index = free_index;
	}

	{
		s_impulse_sound_slot *slot = &g_object_looping_sound_globals->slots[slot_index];
		sound_choose_permutation(tag_index, &slot->permutation, NULL);
		slot->start_time = g_game_time_globals->game_time;
		slot->tag_index = tag_index;
		slot->tracks_unit_animation = false;
	}
done:
	return slot_index;
}

/* Returns the time left in the sound's selected permutation, in thirtieths of a second.
   When playback chooses the permutation later, the slot names none and the whole sound's duration counts. */
// @retail 0x18a240
long sound_impulse_permutation_time_left(long tag_index)
{
	real remaining_seconds = 0.0f;

	if (tag_index != NONE)
	{
		long index = sound_impulse_slot_find(tag_index);
		if (index != NONE)
		{
			s_impulse_sound_slot *slot = &g_object_looping_sound_globals->slots[index];
			real duration = sound_permutation_choice_duration(tag_index, &slot->permutation);
			s_game_time_globals *game_time = g_game_time_globals;
			long ticks = real_to_long((real)game_time->ticks_per_second * duration);

			remaining_seconds = (real)(slot->start_time - game_time->game_time + ticks) * game_time->seconds_per_tick;
			remaining_seconds = remaining_seconds > 0.0f ? remaining_seconds : 0.0f;
		}
	}
	return real_to_long(remaining_seconds * k_object_script_frames_per_second);
}

// Returns the game ticks left in an interval that starts with the sound and is given in thirtieths
// of a second. A missing slot or an expired interval gives zero.
// @retail 0x18a2f0
long sound_impulse_get_remaining_ticks(long tag_index, long duration_in_thirtieths)
{
	long remaining_ticks = 0;

	if (tag_index != NONE)
	{
		long index = sound_impulse_slot_find(tag_index);
		if (index != NONE)
		{
			s_game_time_globals *game_time = g_game_time_globals;
			real duration_seconds = (real)duration_in_thirtieths * (1.0f / k_object_script_frames_per_second);
			long ticks = real_to_long(duration_seconds * (real)game_time->ticks_per_second);
			long remaining = g_object_looping_sound_globals->slots[index].start_time - game_time->game_time + ticks;
			remaining_ticks = remaining > 0 ? remaining : 0;
		}
	}
	return remaining_ticks;
}

/* Requests a fade for the source in this tag's slot and frees the slot.
   The fade routine receives the stored index even when it names a unit for animation. */
// @retail 0x18a380
void sound_impulse_slot_fade_and_release(long tag_index)
{
	if (tag_index != NONE)
	{
		long index = sound_impulse_slot_find(tag_index);
		if (index != NONE)
		{
			s_impulse_sound_slot *slot = &g_object_looping_sound_globals->slots[index];
			sound_playback_fade_out(slot->unit_or_sound_index);
			slot->unit_or_sound_index = NONE;
			slot->start_time = NONE;
			slot->tag_index = NONE;
		}
	}
}

// Sets the stop bit and returns a pointer to the flags. Only explicitly controlled loops honor it.
// @retail 0x18a5e0
word *object_looping_sound_request_stop(long datum_index)
{
	word *flags = &looping_sound_get(datum_index)->flags;

	*flags |= (long)k_looping_sound_stop_requested_flag;
	return flags;
}

// Requests normal or alternate playback for the tracks of a looping sound.
// @retail 0x18a720
void object_looping_sound_set_alternate(long datum_index, bool use_alternate)
{
	word *flags = &looping_sound_get(datum_index)->flags;

	if (use_alternate)
	{
		*flags |= 1 << _object_looping_sound_alternate_bit;
	}
	else
	{
		*flags &= ~(1 << _object_looping_sound_alternate_bit);
	}
}

// Tells whether the path to the first sound source is the longer one, as 1 or 0.
// The sorter passes indices into the background sound or sound environment table.
// @retail 0x18ae50
long __stdcall sound_path_is_farther(long first_source_index, long second_source_index, real const *distances)
{
	if (distances[first_source_index] > distances[second_source_index])
	{
		return 1;
	}
	return 0;
}

// Creates a silent loop and returns its index, or NONE if the tag is NONE or the pool is full.
// Unless explicitly controlled, an object loop takes playback and scale from its named function.
// A zero name gives one. Scripts cannot override that name.
// The scale selects playback settings such as pitch and gain. Zero selects the lower values
// and one selects the upper values.
// With no object the loop is ambient. The caller must set explicit control and the scale
// before the first update.
// @retail 0x188f90
long looping_sound_new_attached(long tag_index, long object_index, short attachment_index, long function_name)
{
	long datum_index = NONE;

	if (tag_index != NONE)
	{
		datum_index = record_pool_allocate(g_object_looping_sounds);
		if (datum_index != NONE)
		{
			// Keep the result of the pool lookup in a reference for the original compiler.
			s_looping_sound_datum *const &sound = looping_sound_get(datum_index);

			sound->tag_index = tag_index;
			sound->playback_state = _object_looping_sound_silent;
			sound->flags = 0;
			word_flags_set(&sound->flags, _object_looping_sound_was_audible_bit, true);
			if (object_index != NONE)
			{
				sound->type = _object_looping_sound_on_object;
				sound->function_name = function_name;
				sound->source_index = object_index;
				sound->attachment_index = attachment_index;
			}
			else
			{
				sound->attachment_index = NONE;
				sound->type = _object_looping_sound_ambient;
				sound->ambient_gain_bits = 0;
				sound->ambient_source_index = NONE;
				sound->cluster_index = NONE;
			}
		}
	}
	return datum_index;
}

#pragma auto_inline(off)
// Creates a looping sound at the given scale, on an object or as an ambient sound.
// Returns its index or NONE for a missing tag or a full pool. The caller can request that playback stop.
// Disable automatic inlining for this wrapper in the original compiler.
// @retail 0x18a5a0
long looping_sound_create(long tag_index, long object_index, real scale)
{
	long datum_index = NONE;

	if (tag_index != NONE)
	{
		datum_index = looping_sound_new_attached(tag_index, object_index, NONE, 0);
		if (datum_index != NONE)
		{
			s_looping_sound_datum *sound = looping_sound_get(datum_index);
			sound->uses_explicit_control = true;
			sound->scale = scale;
		}
	}
	return datum_index;
}

#pragma auto_inline(on)

// Creates a loop that follows nothing (a detached loop), under explicit control at the given scale. It gets an end
// tick only if its definition gives a positive duration in seconds. Returns its index or NONE on failure.
// @retail 0x18a600
long looping_sound_create_detached(long tag_index, real scale)
{
	long datum_index = NONE;

	if (tag_index != NONE)
	{
		datum_index = record_pool_allocate(g_object_looping_sounds);
		if (datum_index != NONE)
		{
			s_looping_sound_tag *definition =
				(s_looping_sound_tag *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
			s_looping_sound_datum *sound = looping_sound_get(datum_index);

			sound->type = _object_looping_sound_detached;
			sound->playback_state = _object_looping_sound_silent;
			sound->flags = 0;
			word_flags_set(&sound->flags, _object_looping_sound_was_audible_bit, true);
			sound->scale = scale;
			sound->tag_index = tag_index;
			sound->attachment_index = NONE;
			word_flags_set(&sound->flags, _object_looping_sound_explicit_control_bit, true);
			if (definition->duration > 0.0f)
			{
				s_game_time_globals *time_globals = g_game_time_globals;
				long current_time = time_globals->game_time;
				sound->end_tick = current_time +
					real_to_long((real)g_game_time_globals->ticks_per_second * definition->duration);
			}
			else
			{
				sound->end_tick = NONE;
			}
		}
	}
	return datum_index;
}

// Creates a loop that takes its position and scale from an impact.
// Returns its index or NONE for a missing tag or a full pool.
// @retail 0x18a6c0
long looping_sound_attach_to_impact(long tag_index, long impact_index)
{
	long datum_index = NONE;

	if (tag_index != NONE)
	{
		datum_index = record_pool_allocate(g_object_looping_sounds);
		if (datum_index != NONE)
		{
			s_looping_sound_datum *sound = looping_sound_get(datum_index);

			sound->type = _object_looping_sound_on_impact;
			sound->playback_state = _object_looping_sound_silent;
			sound->source_index = impact_index;
			sound->flags = 0;
			word_flags_set(&sound->flags, _object_looping_sound_was_audible_bit, true);
			sound->scale = 0.0f;
			sound->tag_index = tag_index;
			sound->attachment_index = NONE;
			word_flags_set(&sound->flags, _object_looping_sound_explicit_control_bit, true);
		}
	}
	return datum_index;
}

// Creates a loop that takes its position, facing and scale from an effect.
// Returns its index or NONE for a missing tag or a full pool.
// @retail 0x18a750
long looping_sound_attach_to_effect(long tag_index, long effect_index)
{
	long datum_index = NONE;

	if (tag_index != NONE)
	{
		datum_index = record_pool_allocate(g_object_looping_sounds);
		if (datum_index != NONE)
		{
			s_looping_sound_datum *sound = looping_sound_get(datum_index);

			sound->type = _object_looping_sound_on_effect;
			sound->playback_state = _object_looping_sound_silent;
			sound->source_index = effect_index;
			sound->flags = 0;
			word_flags_set(&sound->flags, _object_looping_sound_was_audible_bit, true);
			sound->scale = 0.0f;
			sound->tag_index = tag_index;
			sound->attachment_index = NONE;
			word_flags_set(&sound->flags, _object_looping_sound_explicit_control_bit, true);
		}
	}
	return datum_index;
}

// Requests a stop for the first active instance of this tag, preserving existing fade bits.
// The active instance is the loop that scripts reach by the tag. mode is an e_looping_sound_ending.
// Clears its active mark and one duplicate mark without stopping the duplicate.
// A copy of looping_sound_stop_with_mode, to match the original's code.
static inline void looping_sounds_stop_tag(long tag_index, long mode)
{
	if (tag_index != NONE)
	{
		long index = looping_sound_find_by_tag(tag_index);
		if (index != NONE)
		{
			s_looping_sound_datum *sound = looping_sound_get(index);
			sound->is_active_for_tag = false;
			looping_sound_get(index)->is_stop_requested = true;

			long other_index = looping_sound_find_by_tag(tag_index);
			if (other_index != NONE)
			{
				s_looping_sound_datum *other = looping_sound_get(other_index);
				if (other->tag_index == tag_index)
				{
					other->is_active_for_tag = false;
				}
			}

			switch (mode)
			{
			case _looping_sound_stop_timed_fade:
				sound->uses_timed_fade = true;
				break;
			case _looping_sound_stop_fast_fade:
				sound->uses_fast_fade = true;
				break;
			}
		}
	}
}

// Requests the active loop's normal ending unless a fade is already set.
// @retail 0x18a4d0
void looping_sound_stop_by_tag(long tag_index)
{
	looping_sounds_stop_tag(tag_index, _looping_sound_stop_with_end_tracks);
}

// Requests a ten-millisecond fade for the active loop. A timed fade takes precedence.
// @retail 0x18a530
void looping_sound_stop_tag_quickly(long tag_index)
{
	looping_sounds_stop_tag(tag_index, _looping_sound_stop_fast_fade);
}

// Returns the time left in thirtieths of a second, or zero if the slot is missing or expired. Uses the duration of
// the whole tag, in milliseconds, even when a shorter permutation plays. Requires a valid tag.
// @retail 0x18a1c0
long sound_impulse_tag_time_left(long tag_index)
{
	s_sound_definition *sound = (s_sound_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	real duration = (real)sound->duration * k_seconds_per_millisecond;
	long duration_in_thirtieths = real_to_long(duration * k_object_script_frames_per_second);
	long ticks = sound_impulse_get_remaining_ticks(tag_index, duration_in_thirtieths);

	return real_to_long((real)ticks * g_game_time_globals->seconds_per_tick * k_object_script_frames_per_second);
}

// Starts a looping sound for a script at the given scale and makes it the tag's active loop, the one that scripts
// reach by the tag. A tag of NONE does nothing. First requests a stop for the tag's previous active loop, even if
// no new loop can then be created.
// The loop plays on the object, or as an ambient sound if object_index is NONE. If the normal loop sound of any
// track is music or cinematic music, the whole loop is detached from the object and follows nothing.
// A definition with _looping_sound_fades_others_flag also requests timed fades, by tag, for ambient or detached
// music loops.
// @retail 0x18a430
void __stdcall looping_sound_start_by_tag(long tag_index, long object_index, real scale)
{
	// Taking the addresses keeps the original compiler's stack arguments in place.
	long const *tag_index_pointer = &tag_index;
	long const *object_reference = &object_index;
	real const *scale_reference = &scale;
	if (*tag_index_pointer != NONE)
	{
		s_looping_sound_tag *definition =
			(s_looping_sound_tag *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		bool detached;
		long datum_index;

		looping_sound_stop_by_tag(tag_index);
		// Only the low byte of the flags is read, to match the original's code.
		if (*(byte const *)&definition->flags & _looping_sound_fades_others_flag)
		{
			looping_sound_fade_detached_sources();
		}
		detached = looping_sound_has_music_track(tag_index);
		if (detached)
		{
			datum_index = looping_sound_create_detached(*tag_index_pointer, *scale_reference);
		}
		else
		{
			datum_index = looping_sound_create(*tag_index_pointer, *object_reference, *scale_reference);
		}
		if (datum_index != NONE)
		{
			looping_sound_set_active_instance(tag_index, datum_index);
			if (detached && g_cutscene_globals && g_cutscene_globals->is_playing)
			{
				// The flag asks object_looping_sounds_after_load to discard this loop when a saved game is loaded.
				// That applies while the loop is the tag's active one, unless its music is preserved.
				looping_sound_get(datum_index)->flags |= (long)k_looping_sound_detached_in_cutscene_flag;
			}
		}
	}
}

// Returns the index of the object that drives the loop, or NONE for other kinds of source.
PRIVATE inline long loop_update_owner(s_looping_sound_datum const *sound)
{
	return sound->type == _object_looping_sound_on_object ? sound->source_index : NONE;
}

// Starts, continues or ends a loop according to its named object function or an explicit stop request.
// Skips positional playback outside every listener's range. An inaudible loop can skip its ending.
// A stopped loop under explicit control is released when silent.
// @retail 0x18a7b0
void __stdcall object_looping_sound_update(long datum_index)
{
	s_looping_sound_datum *sound = looping_sound_get(datum_index);
	byte *sound_bytes = (byte *)sound;
	s_looping_sound_tag *definition =
		(s_looping_sound_tag *)g_tag_instances[sound->tag_index & k_tag_index_mask].bytes;
	bool active;
	real scale = sound->scale;
	bool was_audible = TEST_FIELD_BIT(sound->was_audible);

	// The loop plays while the named function is on. A missing function counts as off, but a
	// scripted zero can count as on. object_looping_sound_get_location reads the scale again.
	if (!TEST_FIELD_BIT(sound->uses_explicit_control))
		active = object_find_named_value(loop_update_owner(sound), sound->function_name, &scale);
	else
		active = !TEST_FIELD_BIT(sound->is_stop_requested);

	// Ambient loops tied to a background sound share a playback identifier by tag.
	// Keep the second pool lookup separate for the original compiler.
	long identifier = datum_index;
	s_looping_sound_datum *current = looping_sound_get(datum_index);
	if (current->type == _object_looping_sound_ambient)
	{
		long const &ambient_source = (long)current->ambient_source_index;
		if (ambient_source != NONE)
			identifier = current->tag_index | _sound_owner_ambient_tag_mark;
	}

	// Controllers coordinate pitch and track starts. An ownerless synchronized loop uses its own key.
	long controller_owner_key = NONE;
	if (((definition->flags & _looping_sound_object_controller_flag) && sound->type == _object_looping_sound_on_object) ||
		(definition->flags & _looping_sound_synchronized_flag))
	{
		long owner = loop_update_owner(sound);
		controller_owner_key = owner != NONE ? owner : datum_index | _sound_owner_looping_sound_mark;
	}

	// A loop out of earshot can skip its ending. The range test below clears was_audible. So does
	// game_looping_sounds_update when no listener can hear the cluster (a region of the level) of the loop's object.
	if (!active && (sound->playback_state == _object_looping_sound_silent || !was_audible))
	{
		if (sound->playback_state != _object_looping_sound_silent)
			sound->playback_state = _object_looping_sound_silent;
	}
	else
	{
		// Only object, impact and effect loops support positional playback.
		dword play_flags;
		if (definition->flags & _looping_sound_stays_positioned_flag)
			play_flags = 0;
		else
			play_flags = _sound_flag_common;
		if (((1 << sound->type) & k_looping_sound_positional_types) &&
			!(definition->flags & _looping_sound_no_positional_buffer_flag))
			play_flags |= _sound_flag_positional;
		else
			play_flags &= ~_sound_flag_positional;

		// Sound scenery controlled by an object function can override the tag's listening distance.
		s_sound_source_location location;
		location.flags = 0;
		object_looping_sound_get_location(datum_index, &location);
		real radius = TEST_FIELD_BIT(location.override_maximum_distance) ?
			location.spatial_overrides.maximum_distance : definition->maximum_distance;

		// Detail sounds play occasionally alongside the repeating tracks. Detached loops treat repeated starts as
		// continuations.
		dword request_flags;
		if (sound->flags & (1 << _object_looping_sound_alternate_bit))
			request_flags = _looping_sound_request_alternate_flag;
		else
			request_flags = 0;
		if (TEST_FIELD_BIT(sound->suppresses_detail_sounds))
			request_flags |= _looping_sound_request_no_details_flag;
		else
			request_flags &= ~_looping_sound_request_no_details_flag;
		if (sound->type == _object_looping_sound_detached)
			request_flags |= _looping_sound_request_detached_flag;
		else
			request_flags &= ~_looping_sound_request_detached_flag;

		// was_audible records whether the request passes the range test, even if playback fails.
		if ((play_flags & _sound_flag_positional) && !TEST_FIELD_BIT(location.has_no_position) &&
			!sound_has_listener_in_range(&location.spatial.position, radius))
			// This clears was_audible. The separate byte pointer to the loop matches the original's code.
			sound_bytes[offsetof(s_looping_sound_datum, audibility_flags)] &= (long)k_clear_audible_mask;
		else
		{
			if (active)
			{
				// Vehicle sounds in a cutscene skip the start of the loop.
				bool skip_vehicle_start_in_cutscene = g_cutscene_globals && g_cutscene_globals->is_playing &&
					sound->type == _object_looping_sound_on_object &&
					((1 << ((s_object_header_datum *)g_object_headers->data)[
						sound->source_index & k_object_pool_index_mask].type) &
						k_object_vehicle_flag);
				long request;
				if (skip_vehicle_start_in_cutscene || ((1 << sound->playback_state) & k_looping_sound_running_states))
				{
					request = _looping_sound_request_go_on;
					sound->playback_state = _object_looping_sound_playing;
				}
				else
				{
					request = _looping_sound_request_begin;
					sound->playback_state = _object_looping_sound_started;
				}

				// A true result means the source can stop updating the loop. Mark it silent and
				// request a stop. Only explicitly controlled loops honor that request.
				// Otherwise the object function can start the loop again.
				// On false, try to update the shared controller even if playback failed to start.
				if (looping_sound_start_or_continue(sound->tag_index, play_flags, identifier, controller_owner_key,
					&location, request, request_flags, 0.0f))
				{
					sound->flags |= (long)k_looping_sound_stop_requested_flag;
					sound->playback_state = _object_looping_sound_silent;
				}
				else if (controller_owner_key != NONE)
				{
					s_sound_source_location controller_source = location;
					if (sound->type == _object_looping_sound_on_object)
					{
						long owner = sound->source_index;
						vector3f forward;
						object_get_world_position(owner, &controller_source.spatial.position);
						object_get_facing_in_world(owner, &forward, NULL);
						// The original writes the direction to location after copying it to controller_source.
						location.spatial.compressed_forward = vector3d_compress(&forward);
						object_root_read_velocities(loop_update_owner(sound), &controller_source.spatial.velocity, NULL);
					}
					looping_sound_controller_update_source(controller_owner_key, &controller_source);
				}
			}
			else
			{
				// The configured fade takes precedence over a quick stop.
				real fade = TEST_FIELD_BIT(sound->uses_timed_fade) ? looping_sound_get_fade_duration() :
					(TEST_FIELD_BIT(sound->uses_fast_fade) ? k_looping_sound_fast_fade_seconds : 0.0f);
				if (!was_audible || looping_sound_start_or_continue(sound->tag_index, play_flags, identifier,
					controller_owner_key, &location, _looping_sound_request_end, request_flags, fade))
					sound->playback_state = _object_looping_sound_silent;
				else
					sound->playback_state = _object_looping_sound_ending;
			}
			sound->was_audible = true;
		}
	}

	// Clear the script reference before releasing a silent, explicitly stopped loop.
	if (sound->playback_state == _object_looping_sound_silent && (sound->flags & k_object_looping_sound_stop_flags) &&
		TEST_FIELD_BIT(sound->uses_explicit_control))
	{
		if (looping_sound_find_by_tag(sound->tag_index) == datum_index)
		{
			long tag = sound->tag_index;
			// The original repeats the lookup before clearing the active flag.
			long index = looping_sound_find_by_tag(tag);
			if (index != NONE)
			{
				s_looping_sound_datum *active_instance = looping_sound_get(index);
				if (active_instance->tag_index == tag)
					active_instance->is_active_for_tag = false;
			}
		}
		record_pool_release(g_object_looping_sounds, datum_index);
	}
}
