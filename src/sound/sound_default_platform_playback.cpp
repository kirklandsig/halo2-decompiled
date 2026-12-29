// @flags /O2 /Ob1 /arch:SSE /Gr
/* Finds the default platform playback of a sound tag: the filter, oscillators and effects that the sound
   processor applies when a play request names no others. */

#include "tag_groups.h"
#include "sound_sources.h"
#include "sound_definition_records.h"
#include "sound_playback_lookup.h"
#include "sound_default_platform_playback.h"

// Returns the settings that the sound tag selects from the sound globals. Returns NULL for NONE, a tag of
// another group or a sound without default settings.
// @retail 0x18d170
s_sound_platform_playback_settings *sound_get_default_platform_playback(long tag_index)
{
	s_sound_platform_playback_settings *result = NULL;

	// The group test uses a signed slot. The lookup below uses all 16 index bits.
	if (tag_index != NONE && g_tag_instances[(short)tag_index].group_tag == _tag_code_sound)
	{
		s_sound_definition *definition =
			(s_sound_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;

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
