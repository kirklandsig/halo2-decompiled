// @flags /O2 /arch:SSE /Gr
/* Finds the playback settings of a sound: those of its own tag, of its class, or a set that a label names
   in the scenario's or the globals' playback tag. A label is looked up once and becomes a handle. The top
   two bits of a handle say where the set is: 0 the sound's own tag, 1 the globals, 2 the scenario, 3 none.
   The other bits are the index of the set. A handle of NONE stands for the sound's class. */

#include "base_definitions.h"
#include "globals.h"

/* the group tag 'snd!' */
#define SOUND_TAG 0x736e6421

struct s_tag_instance_view
{
	dword group_tag;
	byte unknown04[4];
	byte *data;
	byte unknown0c[4];
};

struct s_sound_class_definition
{
	byte unknown00[0x34];
};

/* The settings follow the label (0x38 bytes). */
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

struct s_sound_definition
{
	byte unknown00[0xd];
	char class_index;
};

/* The track's sound tag; its type is the index of its sound class. */
struct s_sound_effect_definition
{
	byte unknown00[2];
	char type;
};

/* A track of a looping sound and the sound tag it plays. */
struct s_sound_permutation_entry
{
	byte unknown00[0x20];
	long effect_tag_index;
	byte unknown24[0x58 - 0x24];
};

/* The tracks of a looping sound tag. */
struct s_sound_effects
{
	byte unknown00[0x1c];
	long count;
	s_sound_permutation_entry *entries;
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

struct s_object_ref;
byte *sound_definition_get_platform_playback(s_object_ref *ref);

static inline s_tag_instance_view *tag_instances(void)
{
	return (s_tag_instance_view *)g_tag_instances;
}

static inline byte *tag_get_data(long tag_index)
{
	return tag_instances()[tag_index & 0xffff].data;
}

/* The settings of a sound tag's class, or NULL. The same as sound_get_class, inline here to match the
   original's code. */
static __forceinline s_sound_class_definition *sound_class_lookup(long tag_index)
{
	s_sound_class_definition *result = NULL;

	if (tag_index != NONE && tag_instances()[(short)tag_index].group_tag == SOUND_TAG)
	{
		s_sound_definition *definition = (s_sound_definition *)tag_get_data(tag_index);

		if (definition->class_index == NONE)
		{
			result = NULL;
		}
		else
		{
			result = (s_sound_class_definition *)g_sound_globals_definition->class_definitions + definition->class_index;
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
	s_sound_effects *effects = (s_sound_effects *)tag_get_data(tag_index);

	for (short i = 0; i < effects->count; i++)
	{
		s_sound_permutation_entry const *track = &effects->entries[i];
		__assume(track != NULL);
		long effect_tag_index = track->effect_tag_index;
		if (effect_tag_index != NONE)
		{
			short type = ((s_sound_effect_definition *)tag_get_data(effect_tag_index))->type;
			if (type == 0x20 || type == 0x26)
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

// Turns a label into a playback handle, searching the scenario before the globals. A label that is empty or
// not found gives NONE; the label 0x300012a gives the handle for no settings at all.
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

// Returns the settings a handle stands for, or NULL. The tag index is needed only for the settings of the
// sound itself or of its class.
// @retail 0x18d090
void *sound_get_platform_playback(long tag_index, long handle)
{
	void *result = NULL;
	long playback_tag_index;

	if (handle == NONE)
	{
		result = sound_class_lookup(tag_index);
	}
	else
	{
		switch ((dword)handle >> 30)
		{
		case 0:
			if (tag_instances()[(short)tag_index].group_tag == SOUND_TAG)
			{
				result = sound_definition_get_platform_playback((s_object_ref *)tag_get_data(tag_index));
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

