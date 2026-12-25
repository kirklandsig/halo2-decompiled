// @flags /O2 /Ob1 /arch:SSE /Gr
/* Scripts control one active instance of a looping sound by tag. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "looping_sound_tag_control.h"
#include "sound_playback_lookup.h"
#include "looping_sound_tag_lookup.h"

/* In each 0x18-byte entry of g_object_looping_sounds, type identifies the kind of source. */
struct s_looping_sound_datum
{
	short salt;
	byte state;
	byte type;
	word flag0 : 1;
	word is_stop_requested : 1;
	word uses_timed_fade : 1;
	word uses_fast_fade : 1;
	word flag4 : 1;
	word is_active_for_tag : 1;
	word flag6 : 1;
	word flag7 : 1;
	word unknown04 : 8;
	byte unknown06[6];
	long tag_index;
	byte unknown10[8];
};

static inline s_looping_sound_datum *looping_sound_get(long index)
{
	return (s_looping_sound_datum *)g_object_looping_sounds->data + (index & 0xffff);
}

/* Clear bit 5 on the previous instance. Set it on the replacement only if the tag matches.
   Passing NONE for looping_sound_index leaves the previous instance unmarked. */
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

// Mode 0 leaves the fade flags unchanged. Mode 1 requests the configured fade, which takes
// precedence over the 0.01-second fade requested by mode 2. With neither flag the track ends
// normally. The second lookup clears any second active mark without stopping that loop.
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
			case 1:
				looping_sound->uses_timed_fade = true;
				break;
			case 2:
				looping_sound->uses_fast_fade = true;
				break;
			}
		}
	}
}

// Ambient sources (0) and detached sources (4) trigger a timed fade of the tag's active
// instance if any track calls for detached playback.
// @retail 0x18d3d0
void looping_sound_fade_detached_sources(void)
{
	s_record_pool *array = g_object_looping_sounds;
	long datum = data_datum_index(array, record_pool_get_next_used_index(array, 0));

	while (datum != NONE)
	{
		s_looping_sound_datum *looping_sound = (s_looping_sound_datum *)array->data + (datum & 0xffff);

		if (looping_sound->type == 0 || looping_sound->type == 4)
		{
			long tag_index = looping_sound->tag_index;
			if (looping_sound_has_detached_track(tag_index))
			{
				looping_sound_stop_with_mode(tag_index, 1);
			}
		}

		datum = data_datum_index(array, data_find_index(array, datum == NONE ? 0 : (datum & 0xffff) + 1));
	}
}

struct s_globals_sound_view
{
	byte unknown00[0x54];
	real loop_fade_time;
};

struct s_tag_header_alt_view
{
	byte unknown00[0x14];
	long sound_globals_tag_index;
};

struct s_tag_header_globals_alt_view
{
	byte unknown00[0xc0];
	void *header;
	s_tag_header_alt_view *header_alt;
};

// A timed stop uses the sound globals tag's fade duration in seconds, or four seconds for NONE.
// @retail 0x18d6e0
real looping_sound_get_fade_duration(void)
{
	real result = 4.0f;
	s_tag_header_globals_alt_view *globals = (s_tag_header_globals_alt_view *)g_globals_tag;
	s_tag_header_alt_view *header = globals->header ? globals->header_alt : NULL;
	long tag_index = header->sound_globals_tag_index;

	if (tag_index != NONE)
	{
		result = ((s_globals_sound_view *)g_tag_instances[tag_index & 0xffff].bytes)->loop_fade_time;
	}
	return result;
}
