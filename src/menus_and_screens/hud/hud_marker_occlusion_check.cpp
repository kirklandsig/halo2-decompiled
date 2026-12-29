// @flags /O1 /Gr
/* The HUD tests the line of sight to an onscreen marker only if one of its icons has different normal
   and blocked sequence indices. */

#include "hud_marker_icons.h"
#include "globals.h"
#include "hud_marker_occlusion_check.h"

/* Checks whether any of the marker's icons has different normal and blocked sequence indices. */
// @retail 0x24e554
bool hud_marker_has_occlusion_variant(s_hud_marker const *marker)
{
	bool result = false;
	if (marker->icon_count > 0)
	{
		long count = marker->icon_count;
		s_marker_icon const *icon = marker->icons;
		do
		{
			s_hud_globals_definition *globals = g_hud_tag_settings;
			long index = icon->kind;
			if (globals && index >= 0 && index < globals->image_count)
			{
				s_hud_marker_icon_definition const *image = &globals->images[index];
				if (image->blocked_sequence != image->sequence_index)
					result = true;
			}
			icon++;
		} while (--count);
	}
	return result;
}
