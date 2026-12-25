// @flags /O2 /arch:SSE /Gr
/* A handle of NONE selects the sound tag's default platform playback. Otherwise the top
   two bits select the sound itself (0), the globals (1), the scenario (2) or no settings (3).
   For the globals and scenario, the low 30 bits index the entry found by label. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_playback_lookup.h"
#include "sound_permutation_selection.h"

/* the group tag 'snd!' */
#define SOUND_TAG 0x736e6421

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

/* Each 0x38-byte entry starts with a four-byte label followed by the playback settings. */
struct s_platform_playback
{
	long label;
	byte unknown04[0x34];
};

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

/* The track sound selects its class with tag byte two. */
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

	if (tag_index != NONE && tag_instances()[(short)tag_index].group_tag == SOUND_TAG)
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

// Checks whether any track of a looping sound uses sound class 0x20 or 0x26. Such a sound is played
// detached from its object, and sounds_after_load can let sounds of these classes go on.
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
			if (sound_class_index == 0x20 || sound_class_index == 0x26)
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
// label gives NONE. The label 0x300012a gives the handle for no settings at all.
// @retail 0x18d5b0
long sound_platform_playback_from_label(long label)
{
	long result = NONE;

	if (label != 0 && label != NONE)
	{
		if (label == 0x300012a)
		{
			return 0xc0000000;
		}

		long index = sound_find_platform_playback(((s_scenario_sounds *)g_scenario)->playback_tag_index, label);
		if (index != NONE)
		{
			result = (index & 0x3fffffff) | 0x80000000;
		}
		if (result == NONE)
		{
			s_tag_header_globals_view *globals = (s_tag_header_globals_view *)g_globals_tag;
			if (globals->header && globals->header_alt)
			{
				index = sound_find_platform_playback(globals->header_alt->playback_tag_index, label);
				if (index != NONE)
				{
					return (index & 0x3fffffff) | 0x40000000;
				}
			}
		}
	}
	return result;
}

// Resolves a playback handle, using the sound tag for NONE and kind zero.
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
		switch ((dword)handle >> 30)
		{
		case 0:
			if (tag_instances()[(short)tag_index].group_tag == SOUND_TAG)
			{
				result = sound_definition_get_platform_playback((s_sound_platform_tag_view *)tag_get_data(tag_index));
			}
			break;
		case 1:
			{
				s_tag_header_globals_view *globals = (s_tag_header_globals_view *)g_globals_tag;
				if (globals->header && globals->header_alt)
				{
					playback_tag_index = globals->header_alt->playback_tag_index;
					if (playback_tag_index != NONE)
					{
						s_platform_playback_block *block = (s_platform_playback_block *)tag_get_data(playback_tag_index);
						result = (byte *)&block->playbacks[handle & 0x3fffffff] + 4;
					}
				}
			}
			break;
		case 2:
			playback_tag_index = ((s_scenario_sounds *)g_scenario)->playback_tag_index;
			if (playback_tag_index != NONE)
			{
				s_platform_playback_block *block = (s_platform_playback_block *)tag_get_data(playback_tag_index);
				result = (byte *)&block->playbacks[handle & 0x3fffffff] + 4;
			}
			break;
		}
	}
	return result;
}

