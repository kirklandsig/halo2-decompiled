// @flags /O2 /Gr

#include "weapons.h"
#include "globals.h"
#include "tag_links.h"
#include "object_datum.h"
#include "weapon_definition.h"
#include "weapon_magazine_busy.h"

// Tells whether a magazine, or any magazine for NONE, is busy reloading or chambering a round.
// A magazine stays busy between reload stages and while waiting to chamber a round.
// @retail 0x100880
bool weapon_magazine_is_busy(long object_index, long magazine_index)
{
	s_weapon_firing_view *weapon = (s_weapon_firing_view *)OBJECT_DATUM_AT(object_index);
	s_weapon_definition *definition =
		(s_weapon_definition *)g_tag_instances[weapon->definition_index_bits & k_tag_index_mask].bytes;
	bool result = false;
	for (long i = 0; i < definition->magazine_count; i++)
	{
		if (magazine_index == NONE || magazine_index == i)
		{
			long state = weapon->magazines[(short)i].state;
			if (state > _magazine_idle && state <= _magazine_chambering)
			{
				result = true;
				break;
			}
		}
	}
	return result;
}
