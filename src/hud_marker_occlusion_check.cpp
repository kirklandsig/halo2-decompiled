// @flags /O1 /Gr
/* The HUD tests the line of sight to an onscreen marker if any icon definition
   has different normal and alternate sequence indices. */

#include "base_definitions.h"
#include "globals.h"
#include "map_marker_lists.h"
#include "hud_marker_occlusion_check.h"

struct s_marker_kind_entry
{
	byte unknown00[0x10];
	short sequence_index;
	short alternate_sequence;
	byte unknown14[4];
};

struct s_marker_kinds_view
{
	byte unknown00[0x410];
	long count;
	s_marker_kind_entry *entries;
};

/* An icon with a normal sequence but no alternate still needs the test.
   A blocked line of sight hides that icon. */
// @retail 0x24e554
bool hud_marker_has_occlusion_variant(s_marker_list const *list)
{
	bool result = false;
	if (list->count > 0)
	{
		long count = list->count;
		s_list_item const *item = list->items;
		do
		{
			s_marker_kinds_view *globals = (s_marker_kinds_view *)g_hud_tag_settings;
			long index = item->kind;
			if (globals && index >= 0 && index < globals->count)
			{
				s_marker_kind_entry const *entry = &globals->entries[index];
				if (entry->alternate_sequence != entry->sequence_index)
					result = true;
			}
			item++;
		} while (--count);
	}
	return result;
}
