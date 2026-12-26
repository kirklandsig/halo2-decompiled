// @flags /O2 /Ob1 /arch:SSE /Gr
/* Finds the default platform playback for a sound tag. */

#include "tag_groups.h"
#include "sound_sources.h"
#include "sound_definition_records.h"
#include "sound_playback_lookup.h"
#include "sound_default_platform_playback.h"

// Returns NULL for a non-sound tag or a sound without default settings.
// @retail 0x18d170
s_sound_platform_playback_settings *sound_get_default_platform_playback(long tag_index)
{
	s_sound_platform_playback_settings *result = NULL;

	// The group test uses a signed slot. The lookup below uses all 16 index bits.
	if (tag_index != NONE && ((s_tag_instance_view *)g_tag_instances)[(short)tag_index].group_tag == _tag_code_sound)
	{
		s_sound_definition *definition =
			(s_sound_definition *)g_tag_instances[tag_index & 0xffff].bytes;

		if (definition->platform_playback_index == NONE)
		{
			result = NULL;
		}
		else
		{
			result = g_sound_globals_definition->platform_playbacks +
				definition->platform_playback_index;
		}
	}
	return result;
}
