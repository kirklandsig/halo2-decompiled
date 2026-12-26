// @flags /O2 /arch:SSE /Gr
/* Finds platform playback settings: the filters, oscillators and effects that the sound device applies to a sound.
   Start at sound_get_platform_playback, at the end, which takes a handle. A handle of NONE selects the sound's
   defaults. Other handles name the sound, the globals, the scenario or no settings at all.
   sound_platform_playback_from_label makes a handle from a label.
   Also tells looping sounds whether a music track calls for playback detached from the object. */

#include "looping_sounds.h"
#include "tag_groups.h"
#include "base_definitions.h"
#include "globals.h"
#include "sound_playback_lookup.h"
#include "looping_sound_preload.h"
#include "sound_definition_records.h"
#include "sound_sources.h"
#include "sound_permutation_timing.h"
#include "sound_permutation_selection.h"
#include "sound_class_definitions.h"
#include <stddef.h>

/* an entry of a playback tag: settings with the label that finds them */
struct s_platform_playback
{
	long label;
	s_sound_platform_playback_settings settings;
};
CHECK_SIZE(s_platform_playback, 0x38);

/* A playback handle: the index of the settings, and in the top two bits the tag that has them. */
enum e_platform_playback_source
{
	_platform_playback_of_sound,
	_platform_playback_of_globals,
	_platform_playback_of_scenario,
	k_platform_playback_source_shift = 30,
	k_platform_playback_index_mask = 0x3fffffff,
	k_platform_playback_globals_handle = 0x40000000,
	_platform_playback_label_none = 0x300012a	/* the string handle of the label for no settings */
};
#define k_platform_playback_scenario_handle 0x80000000
#define k_platform_playback_no_settings_handle 0xc0000000

/* a playback tag */
struct s_platform_playback_block
{
	long count;
	s_platform_playback *playbacks;
};

/* The scenario can name a playback tag of its own. */
struct s_scenario_sounds
{
	byte unknown00[0x324];
	long playback_tag_index;
};

// The sound globals block of the globals tag names the class table first (s_sound_globals_head) and the playback tag
// second.
struct s_globals_tag_sounds
{
	byte unknown00[0xc];
	long playback_tag_index;
};

/* The map's tags, with their data as bytes. */
static inline s_tag_instance_view *tag_instances(void)
{
	return (s_tag_instance_view *)g_tag_instances;
}

/* The data of a tag. */
static inline byte *tag_get_data(long tag_index)
{
	return tag_instances()[tag_index & k_tag_index_mask].data;
}

/* Returns the default settings of a sound tag. NULL stands for NONE, a tag of another kind and a sound without
   settings. A cast to short leaves the slot of the tag index, as the mask in tag_get_data does.
   The inline default playback lookup keeps the original compiler's code. */
static __forceinline s_sound_platform_playback_settings *sound_lookup_default_platform_playback(long tag_index)
{
	s_sound_platform_playback_settings *result = NULL;

	if (tag_index != NONE && tag_instances()[(short)tag_index].group_tag == _tag_code_sound)
	{
		s_sound_definition *definition = (s_sound_definition *)tag_get_data(tag_index);

		if (definition->platform_playback_index == NONE)
		{
			result = NULL;
		}
		else
		{
			result = g_sound_globals_definition->platform_playbacks + definition->platform_playback_index;
		}
	}
	return result;
}

// Tells whether the normal loop sound of any track is music or cinematic music.
// If so, looping_sound_start_by_tag detaches the whole loop from its object.
// sounds_after_load can preserve these classes.
// @retail 0x18d360
bool looping_sound_has_music_track(long tag_index)
{
	bool result = false;
	s_looping_sound_tag *definition = (s_looping_sound_tag *)tag_get_data(tag_index);

	for (short i = 0; i < definition->track_count; i++)
	{
		s_looping_track_definition const *track = &definition->tracks[i];
		__assume(track != NULL);
		long loop_sound_index = track->loop_sound_index;
		if (loop_sound_index != NONE)
		{
			short sound_class_index = ((s_sound_definition *)tag_get_data(loop_sound_index))->sound_class_index;
			if (sound_class_index == _sound_class_music || sound_class_index == _sound_class_cinematic_music)
			{
				result = true;
				break;
			}
		}
	}
	return result;
}

// Returns the index of the settings with a label in a playback tag, or NONE.
// @retail 0x18d630
long sound_find_platform_playback(long tag_index, long label)
{
	long result = NONE;

	if (tag_index != NONE)
	{
		s_platform_playback_block *block = (s_platform_playback_block *)tag_get_data(tag_index);
		for (long i = 0; i < block->count; i++)
		{
			if (block->playbacks[i].label == label)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Turns a label into a playback handle, searching the scenario before the globals. An empty or unknown
// label gives NONE. One label gives the handle for no settings at all.
// @retail 0x18d5b0
long sound_platform_playback_from_label(long label)
{
	long result = NONE;

	if (label != 0 && label != NONE)
	{
		if (label == _platform_playback_label_none)
		{
			return k_platform_playback_no_settings_handle;
		}

		long index = sound_find_platform_playback(((s_scenario_sounds *)g_scenario)->playback_tag_index, label);
		if (index != NONE)
		{
			result = (index & k_platform_playback_index_mask) | k_platform_playback_scenario_handle;
		}
		if (result == NONE)
		{
			s_tag_header_globals *globals = g_globals_tag;
			if (globals->sound_globals_present && globals->sound_globals_head)
			{
				index = sound_find_platform_playback(((s_globals_tag_sounds *)globals->sound_globals_head)->playback_tag_index, label);
				if (index != NONE)
				{
					return (index & k_platform_playback_index_mask) | k_platform_playback_globals_handle;
				}
			}
		}
	}
	return result;
}

// Resolves a playback handle to its platform playback settings, or NULL if there are none.
// NONE and a handle that names the sound select its defaults. The latter requires a valid tag index.
// @retail 0x18d090
void *sound_get_platform_playback(long tag_index, long handle)
{
	void *result = NULL;
	long playback_tag_index;

	if (handle == NONE)
	{
		result = sound_lookup_default_platform_playback(tag_index);
	}
	else
	{
		switch ((dword)handle >> k_platform_playback_source_shift)
		{
		case _platform_playback_of_sound:
			if (tag_instances()[(short)tag_index].group_tag == _tag_code_sound)
			{
				result = sound_definition_get_platform_playback((s_sound_definition *)tag_get_data(tag_index));
			}
			break;
		case _platform_playback_of_globals:
			{
				s_tag_header_globals *globals = g_globals_tag;
				if (globals->sound_globals_present && globals->sound_globals_head)
				{
					playback_tag_index = ((s_globals_tag_sounds *)globals->sound_globals_head)->playback_tag_index;
					if (playback_tag_index != NONE)
					{
						s_platform_playback_block *block = (s_platform_playback_block *)tag_get_data(playback_tag_index);
						result = &block->playbacks[handle & k_platform_playback_index_mask].settings;
					}
				}
			}
			break;
		case _platform_playback_of_scenario:
			playback_tag_index = ((s_scenario_sounds *)g_scenario)->playback_tag_index;
			if (playback_tag_index != NONE)
			{
				s_platform_playback_block *block = (s_platform_playback_block *)tag_get_data(playback_tag_index);
				result = &block->playbacks[handle & k_platform_playback_index_mask].settings;
			}
			break;
		}
	}
	return result;
}
