/* Sound scenery, tag group 'ssce': objects that the scenario places as sources of looping sounds. The file
   describes the object and its placement. */

#ifndef SOUND_EMITTER_H
#define SOUND_EMITTER_H

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"

/* A sound scenery object. The last seven words come from its placement and change the looping sounds attached
   to it: the distance mode, a height, the minimum and maximum distance, the inner and outer cone angle and
   the gain outside the cone. object_looping_sound_get_location reads them. */
struct s_sound_emitter_datum
{
	long definition_index;
	dword object_flags;
	byte unknown008[0x12c - 8];
	dword sound_emitter_datum_of[7];
};
typedef char assert_sound_emitter_datum_size[(sizeof(s_sound_emitter_datum) == 0x148) ? 1 : -1];

/* an entry of g_object_headers */
struct s_sound_emitter_object_header
{
	byte unknown00[8];
	s_sound_emitter_datum *datum;
};
typedef char assert_sound_emitter_object_header_size[(sizeof(s_sound_emitter_object_header) == 12) ? 1 : -1];

/* a sound scenery placement of the scenario, with the seven words for the object at its end */
struct s_sound_emitter_placement
{
	byte unknown00[0x34];
	dword sound_emitter_datum_of[7];
};
typedef char assert_sound_emitter_placement_size[(sizeof(s_sound_emitter_placement) == 0x50) ? 1 : -1];

inline s_sound_emitter_datum *sound_emitter_get(long object_index)
{
	return ((s_sound_emitter_object_header *)g_object_headers->data)[object_index & 0xffff].datum;
}

struct s_sound_emitter_type_definition;

extern s_sound_emitter_type_definition g_object_type_sound_scenery;

#endif
