// @flags /O2 /Ob1 /arch:SSE /Gr
/* Finds the default platform playback for a sound tag. */

#include "tag_groups.h"
#include "sound_sources.h"
#include "sound_default_platform_playback.h"

struct s_default_platform_playback
{
	byte unknown00[0x34];
};

struct s_sound_platform_playback_tag_view
{
	byte unknown00[0xd];
	char platform_playback_index;
};

// Returns NULL for a non-sound tag or a sound without default settings.
// @retail 0x18d170
s_default_platform_playback *sound_get_default_platform_playback(long tag_index)
{
	s_default_platform_playback *result = NULL;

	// The group test uses a signed slot. The lookup below uses all 16 index bits.
	if (tag_index != NONE && ((s_tag_instance_view *)g_tag_instances)[(short)tag_index].group_tag == _tag_code_sound)
	{
		s_sound_platform_playback_tag_view *definition =
			(s_sound_platform_playback_tag_view *)g_tag_instances[tag_index & 0xffff].bytes;

		if (definition->platform_playback_index == NONE)
		{
			result = NULL;
		}
		else
		{
			result = (s_default_platform_playback *)g_sound_globals_definition->platform_playbacks +
				definition->platform_playback_index;
		}
	}
	return result;
}
