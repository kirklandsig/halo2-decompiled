// @flags /O2 /Gr
/* Several object sounds can play the same tag. Bit 5 marks the instance that scripts
   can stop, rescale or switch to its alternate tracks by tag. */

#include "base_definitions.h"
#include "data_array.h"
#include "globals.h"
#include "game_state_module_callbacks.h"
#include "looping_sound_tag_lookup.h"

struct s_looping_sound_lookup_flags
{
	word flag0 : 1;
	word flag1 : 1;
	word flag2 : 1;
	word flag3 : 1;
	word flag4 : 1;
	word is_active_for_tag : 1;
	word flag6 : 1;
	word flag7 : 1;
	word flag8 : 8;
};

struct s_looping_sound_lookup_entry
{
	byte unknown00[2];
	byte state;
	byte type;
	s_looping_sound_lookup_flags flags;
	byte unknown06[6];
	long tag_index;
	byte unknown10[8];
};

// Return the first marked instance in pool order, or NONE if the tag has no active instance.
// @retail 0x18d1c0
long __stdcall looping_sound_find_by_tag(long tag_index)
{
	s_record_pool *array = g_object_looping_sounds;
	long datum = data_datum_index(array, record_pool_get_next_used_index(array, 0));

	while (datum != NONE)
	{
		s_looping_sound_lookup_entry *looping_sound = (s_looping_sound_lookup_entry *)(array->data + sizeof(s_looping_sound_lookup_entry) * (datum & 0xffff));

		if (looping_sound->tag_index == tag_index && TEST_FIELD_BIT(looping_sound->flags.is_active_for_tag))
			break;

		datum = data_datum_index(array, data_find_index(array, datum == NONE ? 0 : (datum & 0xffff) + 1));
	}

	return datum;
}
