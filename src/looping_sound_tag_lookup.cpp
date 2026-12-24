// @flags /O2 /Gr
/* LOOPING_SOUND_TAG_LOOKUP.CPP: lookup in the tag-reference data array (g_object_looping_sounds) */

#include "base_definitions.h"
#include "data_array.h"
#include "globals.h"
#include "game_state_module_callbacks.h"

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
	byte unknown00[3];
	byte state;
	s_looping_sound_lookup_flags flags;
	byte unknown06[6];
	long value;
	byte unknown10[8];
};

// Finds the first loop marked active for the given tag, or returns -1.
// @retail 0x18d1c0
long __stdcall looping_sound_find_by_tag(long value)
{
	s_record_pool *array = g_object_looping_sounds;
	long datum = data_datum_index(array, record_pool_get_next_used_index(array, 0));

	while (datum != NONE)
	{
		s_looping_sound_lookup_entry *element = (s_looping_sound_lookup_entry *)(array->data + sizeof(s_looping_sound_lookup_entry) * (datum & 0xffff));

		if (element->value == value && TEST_FIELD_BIT(element->flags.is_active_for_tag))
			break;

		datum = data_datum_index(array, data_find_index(array, datum == NONE ? 0 : (datum & 0xffff) + 1));
	}

	return datum;
}
