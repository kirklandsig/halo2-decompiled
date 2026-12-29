// @flags /O2 /Gr
/* Several sources can play the same looping sound tag. The is_active_for_tag flag marks the
   instance that scripts can stop, rescale or switch to its alternate tracks by tag. */

#include "base_definitions.h"
#include "data_array.h"
#include "globals.h"
#include "looping_sound_tag_lookup.h"

// Return the first marked instance in pool order, or NONE if the tag has no active instance.
// @retail 0x18d1c0
long __stdcall looping_sound_find_by_tag(long tag_index)
{
	s_record_pool *loops = g_object_looping_sounds;
	long datum = data_datum_index(loops, record_pool_get_next_used_index(loops, 0));

	while (datum != NONE)
	{
		s_looping_sound_datum *looping_sound =
			(s_looping_sound_datum *)(loops->data + sizeof(s_looping_sound_datum) * (datum & k_record_pool_index_mask));

		if (looping_sound->tag_index == tag_index && TEST_FIELD_BIT(looping_sound->is_active_for_tag))
			break;

		datum = data_datum_index(loops, data_find_index(loops, datum == NONE ? 0 : (datum & k_record_pool_index_mask) + 1));
	}

	return datum;
}
