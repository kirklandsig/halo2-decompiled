// @flags /O1 /Gr
/* The HUD tests the line of sight to an onscreen marker if any icon definition
   has different normal and alternate sequence indices. */

#include "hud_marker_icons.h"
#include "base_definitions.h"
#include "globals.h"
#include "map_marker_lists.h"
#include "hud_marker_occlusion_check.h"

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
			s_hud_globals_definition *globals = g_hud_tag_settings;
			long index = item->kind;
			if (globals && index >= 0 && index < globals->image_count)
			{
				s_hud_marker_icon_definition const *entry = &globals->images[index];
				if (entry->alternate_sequence != entry->sequence_index)
					result = true;
			}
			item++;
		} while (--count);
	}
	return result;
}
