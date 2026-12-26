// @flags /O2 /arch:SSE /Gr
/* How much a zoom level magnifies the view of a unit. The player control code narrows the field of view
   and slows down the turning with it. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_view_scaling.h"
#include "weapons.h"
#include "unit_record.h"
#include "weapon_definition.h"

// Returns the magnification of a zoom level (zoom_level, NONE for no zoom). It comes from the current weapon
// if that can zoom now; else from the globals, whose levels are spaced evenly from the least to the greatest
// magnification; a single level has the greatest. It is 1 without zoom or when the weapon forbids it.
// @retail 0xc8880
real unit_zoom_level_scale(long unit_index, short zoom_level)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	real fraction = 1.0f;
	real result = fraction;
	short equipped_slot_index = unit->current_weapon_index;

	if (equipped_slot_index != NONE)
	{
		long weapon_index = unit->weapon_object_indices[equipped_slot_index];

		if (weapon_index != NONE)
		{
			if (weapon_can_zoom(weapon_index))
			{
				result = weapon_zoom_level_to_scale(weapon_index, zoom_level);
				goto done;
			}

			bool blocks_unit_zoom = (((s_weapon_definition *)g_tag_instances[
				OBJECT_DATUM_AT(weapon_index)->definition_index & 0xffff].bytes)->flag_bytes[k_weapon_blocks_unit_zoom_byte] &
				k_weapon_blocks_unit_zoom_byte_mask) != 0;
			/* Written this way to match the original's code. */
			bool const *block_reference = &blocks_unit_zoom;

			if (blocks_unit_zoom)
			{
				goto done;
			}
		}
	}

	// Without a weapon sight, interpolate between the unit zoom limits.
	s_unit_player_settings *settings = g_globals_tag->zoom_settings;
	if (zoom_level != NONE)
	{
		if (settings->zoom_level_count != 1)
		{
			fraction = (real)zoom_level / (real)(settings->zoom_level_count - 1);
		}
		result = (settings->magnification_maximum - settings->magnification_minimum) * fraction +
			settings->magnification_minimum;
	}
done:
	return result;
}
