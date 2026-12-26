// @flags /O2 /Ob1 /arch:SSE /Gr
/* Scripts control one active instance of a looping sound by tag. */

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
	return (s_looping_sound_datum *)g_object_looping_sounds->data + (index & 0xffff);
}

// Clear the old selection even if the replacement belongs to a different tag.
// @retail 0x18d290
void looping_sound_set_active_instance(long tag_index, long looping_sound_index)
{
	long index = looping_sound_find_by_tag(tag_index);

	if (index != NONE)
	{
		s_looping_sound_datum *looping_sound = looping_sound_get(index);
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

// Tells the active loop of a tag to stop (e_looping_sound_ending). The configured fade takes precedence over
// the fast one, of 0.01 seconds. The second lookup clears any second active mark without stopping that loop.
// @retail 0x18d2e0
void looping_sound_stop_with_mode(long tag_index, long mode)
{
	if (tag_index != NONE)
	{
		long index = looping_sound_find_by_tag(tag_index);
		if (index != NONE)
		{
			s_looping_sound_datum *looping_sound = looping_sound_get(index);
			looping_sound->is_active_for_tag = false;
			// Keep the second pool lookup for the stop bit, as in the original.
			looping_sound_get(index)->is_stop_requested = true;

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

// Fades out the active instance of the tag of each ambient or detached sound, if a track of it calls for
// detached playback.
// @retail 0x18d3d0
void looping_sound_fade_detached_sources(void)
{
	s_record_pool *loops = g_object_looping_sounds;
	long datum = data_datum_index(loops, record_pool_get_next_used_index(loops, 0));

	while (datum != NONE)
	{
		s_looping_sound_datum *looping_sound = (s_looping_sound_datum *)loops->data + (datum & 0xffff);

		if (looping_sound->type == _object_looping_sound_ambient ||
			looping_sound->type == _object_looping_sound_detached)
		{
			long tag_index = looping_sound->tag_index;
			if (looping_sound_has_detached_track(tag_index))
			{
				looping_sound_stop_with_mode(tag_index, _looping_sound_stop_timed_fade);
			}
		}

		datum = data_datum_index(loops, data_find_index(loops, datum == NONE ? 0 : (datum & 0xffff) + 1));
	}
}

struct s_loop_fade_settings
{
	byte unknown00[0x54];
	real loop_fade_time;
};

struct s_loop_sound_globals_reference
{
	byte unknown00[0x14];
	long sound_globals_tag_index;
};

// The sound globals block must exist. Its tag reference can be NONE, which gives the default fade.
// @retail 0x18d6e0
real looping_sound_get_fade_duration(void)
{
	real result = k_looping_sound_default_fade_seconds;
	s_tag_header_globals *globals = g_globals_tag;
	s_loop_sound_globals_reference *header =
		globals->header ? (s_loop_sound_globals_reference *)globals->header_alt : NULL;
	long tag_index = header->sound_globals_tag_index;

	if (tag_index != NONE)
	{
		result = ((s_loop_fade_settings *)g_tag_instances[tag_index & 0xffff].bytes)->loop_fade_time;
	}
	return result;
}
