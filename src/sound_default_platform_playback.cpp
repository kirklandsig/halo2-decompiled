// @flags /O2 /Ob1 /arch:SSE /Gr
/* Finds the default platform playback for a sound tag. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_default_platform_playback.h"

/* the tag group 'snd!' */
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

struct s_sound_platform_playback_tag_view
{
	byte unknown00[0xd];
	char platform_playback_index;
};

static inline s_tag_instance_view *tag_instances(void)
{
	return (s_tag_instance_view *)g_tag_instances;
}

static inline byte *tag_get_data(long tag_index)
{
	return tag_instances()[tag_index & 0xffff].data;
}

// Returns NULL for a non-sound tag or a sound without default settings.
// @retail 0x18d170
s_default_platform_playback *sound_get_default_platform_playback(long tag_index)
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
