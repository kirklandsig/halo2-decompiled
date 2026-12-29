// @flags /O2 /Ob1 /arch:SSE /Gr
/* Marks the active instance of a looping sound tag, stops it and fades out music. Several loops can play the
   same tag. Scripts control only the active one, by naming the tag.
   Starting a loop can request fades for other tags found on ambient or detached
   loops with music tracks. The sound mix, a tag with the levels and fade times of the whole game, sets the
   duration of a timed fade. Without a sound mix the fade lasts four seconds.
   The stop commands of scripts use a copy of looping_sound_stop_with_mode in
   object_looping_sound_playback.cpp. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "looping_sound_tag_control.h"
#include "sound_playback_lookup.h"
#include "looping_sound_tag_lookup.h"
#include "object_looping_sound_playback.h"

#define k_looping_sound_default_fade_seconds 4.0f

static inline s_looping_sound_datum *looping_sound_get(long index)
{
	return (s_looping_sound_datum *)g_object_looping_sounds->data + (index & k_record_pool_index_mask);
}

// Makes a loop the active instance of its tag, the one that scripts control.
// Clears the old selection even if the replacement is NONE or belongs to a different tag.
// @retail 0x18d290
void looping_sound_set_active_instance(long tag_index, long looping_sound_index)
{
	long previous_active_index = looping_sound_find_by_tag(tag_index);

	if (previous_active_index != NONE)
	{
		s_looping_sound_datum *looping_sound = looping_sound_get(previous_active_index);
		if (looping_sound->tag_index == tag_index)
		{
			looping_sound->is_active_for_tag = false;
		}
	}
	if (looping_sound_index != NONE)
	{
		s_looping_sound_datum *looping_sound = looping_sound_get(looping_sound_index);
		if (looping_sound->tag_index == tag_index)
		{
			looping_sound->is_active_for_tag = true;
		}
	}
}

// Requests a stop for the first active instance of this tag. The mode selects an ending
// from e_looping_sound_ending. If both fade bits are set, object_looping_sound_update
// uses the configured duration and ignores the 0.01-second fade.
// A second search by tag clears one more active mark without stopping that loop.
// @retail 0x18d2e0
void looping_sound_stop_with_mode(long tag_index, long mode)
{
	if (tag_index != NONE)
	{
		long active_index = looping_sound_find_by_tag(tag_index);
		if (active_index != NONE)
		{
			s_looping_sound_datum *looping_sound = looping_sound_get(active_index);
			looping_sound->is_active_for_tag = false;
			// Keep the second pool lookup for the stop bit, as in the original.
			looping_sound_get(active_index)->is_stop_requested = true;

			long second_active_index = looping_sound_find_by_tag(tag_index);
			if (second_active_index != NONE)
			{
				s_looping_sound_datum *second_active = looping_sound_get(second_active_index);
				if (second_active->tag_index == tag_index)
				{
					second_active->is_active_for_tag = false;
				}
			}

			switch (mode)
			{
			case _looping_sound_stop_timed_fade:
				looping_sound->uses_timed_fade = true;
				break;
			case _looping_sound_stop_fast_fade:
				looping_sound->uses_fast_fade = true;
				break;
			}
		}
	}
}

// Requests a timed fade for the active instance of each tag found on an ambient or detached
// loop with a music or cinematic music track. An ambient loop follows the listener's surroundings.
// A detached loop follows no source. The active instance can differ from the loop visited.
// @retail 0x18d3d0
void looping_sound_fade_detached_sources(void)
{
	s_record_pool *loops = g_object_looping_sounds;
	long datum = data_datum_index(loops, record_pool_get_next_used_index(loops, 0));

	while (datum != NONE)
	{
		s_looping_sound_datum *looping_sound = (s_looping_sound_datum *)loops->data + (datum & k_record_pool_index_mask);

		if (looping_sound->type == _object_looping_sound_ambient ||
			looping_sound->type == _object_looping_sound_detached)
		{
			long tag_index = looping_sound->tag_index;
			if (looping_sound_has_music_track(tag_index))
			{
				looping_sound_stop_with_mode(tag_index, _looping_sound_stop_timed_fade);
			}
		}

		datum = data_datum_index(loops, data_find_index(loops, datum == NONE ? 0 : (datum & k_record_pool_index_mask) + 1));
	}
}

/* The part of the sound mix tag with the fade time of loops. s_sound_mix_view in sound_playback.cpp has what
   comes before it. */
struct s_loop_fade_settings
{
	byte unknown00[0x54];
	real loop_fade_time;  /* seconds */
};

/* The part of the sound globals block that names the sound mix tag. */
struct s_sound_globals_mix_reference
{
	byte unknown00[0x14];
	long sound_mix_index;
};

// Returns the sound mix's fade duration in seconds for a timed stop.
// The sound globals block must exist. Its sound mix reference can be NONE, which gives the default fade.
// @retail 0x18d6e0
real looping_sound_get_fade_duration(void)
{
	real result = k_looping_sound_default_fade_seconds;
	s_tag_header_globals *globals = g_globals_tag;
	s_sound_globals_mix_reference *sound_globals =
		globals->sound_globals_present ? (s_sound_globals_mix_reference *)globals->sound_globals_head : NULL;
	long sound_mix_index = sound_globals->sound_mix_index;

	if (sound_mix_index != NONE)
	{
		result = ((s_loop_fade_settings *)g_tag_instances[sound_mix_index & k_tag_index_mask].bytes)->loop_fade_time;
	}
	return result;
}
