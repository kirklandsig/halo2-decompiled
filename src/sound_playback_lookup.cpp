// @flags /O2 /arch:SSE /Gr
/* A handle of NONE selects the sound tag's default platform playback. Otherwise the top
   two bits select the sound itself (0), the globals (1), the scenario (2) or no settings (3).
   For the globals and scenario, the low 30 bits index the entry found by label. */

#include "tag_groups.h"
#include "base_definitions.h"
#include "globals.h"
#include "sound_playback_lookup.h"
#include "sound_permutation_selection.h"
#include "sound_class_definitions.h"
#include <stddef.h>

struct s_tag_instance_view
{
	dword group_tag;
	byte unknown04[4];
	byte *data;
	byte unknown0c[4];
};

struct s_default_platform_playback
{
	byte unknown00[0x34];
};

/* a labelled entry of a playback tag */
struct s_platform_playback
{
	long label;
	byte settings[0x34];
};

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

struct s_platform_playback_block
{
	long count;
	s_platform_playback *playbacks;
};

struct s_sound_platform_playback_tag_view
{
	byte unknown00[0xd];
	char platform_playback_index;
};

/* the sound of a track, viewed for its class */
struct s_loop_track_sound_class_view
{
	byte unknown00[2];
	char sound_class_index;
};

/* A track of a looping sound and the sound tag it plays. */
struct s_looping_sound_track_view
{
	byte unknown00[0x20];
	long sound_tag_index;
	byte unknown24[0x58 - 0x24];
};

/* The tracks of a looping sound tag. */
struct s_looping_sound_tracks_view
{
	byte unknown00[0x1c];
	long count;
	s_looping_sound_track_view *entries;
};

struct s_scenario_sounds
{
	byte unknown00[0x324];
	long playback_tag_index;
};

struct s_tag_header_view
{
	byte unknown00[0xc];
	long playback_tag_index;
};

/* The globals tag. The settings are used only where both pointers are set. */
struct s_tag_header_globals_view
{
	byte unknown00[0xc0];
	void *header;
	s_tag_header_view *header_alt;
};

static inline s_tag_instance_view *tag_instances(void)
{
	return (s_tag_instance_view *)g_tag_instances;
}

static inline byte *tag_get_data(long tag_index)
{
	return tag_instances()[tag_index & 0xffff].data;
}

/* The inline default playback lookup keeps the original compiler's code. */
static __forceinline s_default_platform_playback *sound_lookup_default_platform_playback(long tag_index)
{
	s_default_platform_playback *result = NULL;

	if (tag_index != NONE && tag_instances()[(short)tag_index].group_tag == _tag_code_sound)
	{
		s_sound_platform_playback_tag_view *definition = (s_sound_platform_playback_tag_view *)tag_get_data(tag_index);

		if (definition->platform_playback_index == NONE)
		{
			result = NULL;
		}
		else
		{
			result = (s_default_platform_playback *)g_sound_globals_definition->platform_playbacks + definition->platform_playback_index;
		}
	}
	return result;
}

// Checks whether any track of a looping sound has a class whose sounds play detached from objects.
// sounds_after_load can let sounds of these classes go on.
// @retail 0x18d360
bool looping_sound_has_detached_track(long tag_index)
{
	bool result = false;
	s_looping_sound_tracks_view *tracks = (s_looping_sound_tracks_view *)tag_get_data(tag_index);

	for (short i = 0; i < tracks->count; i++)
	{
		s_looping_sound_track_view const *track = &tracks->entries[i];
		__assume(track != NULL);
		long sound_tag_index = track->sound_tag_index;
		if (sound_tag_index != NONE)
		{
			short sound_class_index = ((s_loop_track_sound_class_view *)tag_get_data(sound_tag_index))->sound_class_index;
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
			s_tag_header_globals_view *globals = (s_tag_header_globals_view *)g_globals_tag;
			if (globals->header && globals->header_alt)
			{
				index = sound_find_platform_playback(globals->header_alt->playback_tag_index, label);
				if (index != NONE)
				{
					return (index & k_platform_playback_index_mask) | k_platform_playback_globals_handle;
				}
			}
		}
	}
	return result;
}

// Finds the settings of a playback handle. For NONE and for a handle of the sound itself they are its own.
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
				result = sound_definition_get_platform_playback((s_sound_platform_tag_view *)tag_get_data(tag_index));
			}
			break;
		case _platform_playback_of_globals:
			{
				s_tag_header_globals_view *globals = (s_tag_header_globals_view *)g_globals_tag;
				if (globals->header && globals->header_alt)
				{
					playback_tag_index = globals->header_alt->playback_tag_index;
					if (playback_tag_index != NONE)
					{
						s_platform_playback_block *block = (s_platform_playback_block *)tag_get_data(playback_tag_index);
						result = (byte *)&block->playbacks[handle & k_platform_playback_index_mask] + offsetof(s_platform_playback, settings);
					}
				}
			}
			break;
		case _platform_playback_of_scenario:
			playback_tag_index = ((s_scenario_sounds *)g_scenario)->playback_tag_index;
			if (playback_tag_index != NONE)
			{
				s_platform_playback_block *block = (s_platform_playback_block *)tag_get_data(playback_tag_index);
				result = (byte *)&block->playbacks[handle & k_platform_playback_index_mask] + offsetof(s_platform_playback, settings);
			}
			break;
		}
	}
	return result;
}

