// @flags /O2 /arch:SSE /Gr
/* Scripts can preload a looping sound before it plays. Each track requests the first
   chunk of the first permutation of its normal loop sound. */

#include "base_definitions.h"
#include "globals.h"

/* The index of the normal loop sound sits at offset 0x20 in each 0x58-byte track. */
struct s_looping_sound_track_view
{
	byte unknown00[0x20];
	long sound_index;
	byte unknown24[0x58 - 0x24];
};

struct s_looping_sound_definition_view
{
	byte unknown00[0x1c];
	long track_count;
	s_looping_sound_track_view *tracks;
};

void sound_definition_request_first_chunk(long definition_index);

// @retail 0x18a3e0
void looping_sound_definition_request_first_chunks(long definition_index)
{
	if (definition_index != NONE)
	{
		s_looping_sound_definition_view *definition = (s_looping_sound_definition_view *)g_tag_instances[definition_index & 0xffff].bytes;
		for (short i = 0; i < definition->track_count; i++)
			sound_definition_request_first_chunk(definition->tracks[i].sound_index);
	}
}
