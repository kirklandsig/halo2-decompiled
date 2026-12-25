// @flags /O2 /Ob1 /arch:SSE /Gr
/* Finds the sound class of a sound tag, the settings that all sounds of a kind share. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_get_class.h"

/* the tag group 'snd!' */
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

struct s_sound_definition
{
	byte unknown00[0xd];
	char class_index;
};

static inline s_tag_instance_view *tag_instances(void)
{
	return (s_tag_instance_view *)g_tag_instances;
}

static inline byte *tag_get_data(long tag_index)
{
	return tag_instances()[tag_index & 0xffff].data;
}

// Gives the sound class of a tag, or NULL if the tag is not a sound or has no class.
// @retail 0x18d170
s_sound_class_definition *sound_get_class(long tag_index)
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
