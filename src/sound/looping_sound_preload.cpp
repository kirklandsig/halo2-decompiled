// @flags /O2 /arch:SSE /Gr
/* Scripts can preload a looping sound before it plays. Each track requests the first
   chunk of the first variation of its normal loop sound. A variation is called a permutation.
   Sound data loads in pieces called chunks, and a sound needs its first chunk to start.
   The request does not wait for the load. */

#include "sound_permutation_timing.h"
#include "looping_sounds.h"
#include "base_definitions.h"
#include "globals.h"
#include "looping_sound_preload.h"
#include "sound_playback.h"

// @retail 0x18a3e0
void looping_sound_definition_request_first_chunks(long definition_index)
{
	if (definition_index != NONE)
	{
		s_looping_sound_tag *definition =
			(s_looping_sound_tag *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
		for (short i = 0; i < definition->track_count; i++)
			sound_definition_request_first_chunk(definition->tracks[i].loop_sound.tag_index);
	}
}
