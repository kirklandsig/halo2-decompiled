// @flags /O2 /Ob1 /arch:SSE /Gr
/* Plays a sound once for a script or a line of dialogue, on an object or without a place, and keeps track of
   it in one of the 16 slots for such sounds. */

#include "string_handles.h"
#include "base_definitions.h"
#include "globals.h"
#include "sound_sources.h"
#include "object_markers.h"
#include "sound_impulse_playback.h"
#include "object_looping_sound_playback.h"
#include "sound_permutations.h"
#include "object_dispatch.h"
#include "sound_source_callbacks.h"
#include "sound_play_requests.h"
#include "sound_playback_lookup.h"

// sound_marker_initialize writes this layout. Playback reads it as an s_sound_marker.
struct s_sound_source_description
{
	char node_index;
	byte flags;	/* e_sound_marker_flag */
	byte unknown02[2];
	point3f position;
	vector3f direction;
	long left_gain;
	long right_gain;
	long holder_index;
};
CHECK_SIZE(s_sound_source_description, sizeof(s_sound_marker));

/* Plays the slot's permutation with scale limited to 0 through 1. Fades out a previous impulse of the same tag.
   An object supplies its head marker or first node. A placement angle requests listener-relative playback.
   label selects platform playback or is NONE. A nonzero duration_address receives seconds or 0 on failure. */
// @retail 0x189cd0
void __stdcall sound_impulse_slot_play_permutation(
	long tag_index, long object_index, real scale,
	long first_decibels, long second_decibels,
	long label, long duration_address)
{
	/* The script supplies two gains in decibels (hs_sound_play_with_gains). Playback ignores both.
	   Their addresses are taken to match the original's code. */
	long const *first_decibels_reference = &first_decibels;
	long const *second_decibels_reference = &second_decibels;
	real *duration = (real *)duration_address;

	if (tag_index != NONE)
	{
		// With multiple pitch ranges, playback chooses the permutation and the caller gets the whole sound's duration.
		long slot_index = sound_impulse_slot_acquire(tag_index);
		if (slot_index != NONE)
		{
			long sound_index;
			s_impulse_sound_slot *slot = &g_object_looping_sound_globals->slots[slot_index];
			if (duration)
			{
				*duration = sound_permutation_choice_duration(tag_index, &slot->permutation);
			}
			s_sound_definition *tag = (s_sound_definition *)g_tag_instances[tag_index & 0xffff].bytes;
			s_sound_playback_bounds *playback_bounds =
				&g_sound_globals_definition->playback_bounds[tag->playback_bounds_index];
			// Keep this placement lookup inline because this file disables automatic inlining.
			s_sound_spatialization_settings *spatialization = NULL;
			if (playback_bounds->spatialization.flags & k_sound_placement_flags)
				spatialization = &playback_bounds->spatialization;
			bool relative_to_listener = spatialization && (spatialization->flags & _sound_placement_angle_flag);

			if (scale < 0.0f)
				scale = 0.0f;
			else if (scale > 1.0f)
				scale = 1.0f;

			// A sound with neither an object nor a placement angle needs no marker.
			if (object_index == NONE && !relative_to_listener)
			{
				/* The same for every listener, wherever they are. */
				s_sound_request request;
				request.location.distance_mode = _sound_distance_from_point;
				request.location.flags = _sound_location_unread_flag;
				request.location.spatialization = _sound_spatialization_none;
				request.location.requested_spatialization = _sound_spatialization_none;
				request.location.scale = scale;
				request.location.gain = 0;
				request.object_index = NONE;
				request.platform_playback = sound_platform_playback_from_label(label);
				request.variant = (char const *)&slot->permutation;
				request.marker = NULL;
				request.source = &g_sound_source_impulse_callback_table;
				sound_index = sound_play_request(&request, tag_index);
			}
			else
			{
				// The head marker follows the object. The tag can also place the sound around the listener.
				s_sound_source_description description;
				description.flags = 0;
				if (object_index != NONE)
				{
					s_object_marker impulse_attachment;
					object_find_markers(object_index, _marker_head, &impulse_attachment, 1, false);
					sound_marker_initialize(impulse_attachment.node_index, &impulse_attachment.node_matrix.position,
						&impulse_attachment.node_matrix.forward, tag_index, object_index, &description);
				}
				if (spatialization)
					description.flags |= (long)_sound_marker_definition_placement_flag;
				else
					description.flags &= ~(long)_sound_marker_definition_placement_flag;
				sound_index = sound_play_from_object(object_index, tag_index,
					relative_to_listener ? _sound_spatialization_relative_to_listener : _sound_spatialization_in_world,
					(s_sound_marker *)&description, &g_sound_source_impulse_callback_table, scale,
					sound_platform_playback_from_label(label), (char const *)&slot->permutation);
				if (sound_index != NONE && object_index != NONE)
				{
					object_dispatch_sound_started(object_index, tag_index, sound_index);
				}
			}
			slot->source_index = sound_index;
			if (sound_index != NONE)
				return;
		}
	}
	if (duration)
	{
		*duration = 0.0f;
	}
}
