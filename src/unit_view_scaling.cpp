// @flags /O2 /arch:SSE /Gr
/* How much a zoom level magnifies the view of a unit. The player control code narrows the field of view
   and slows down the turning with it. */

#include "base_definitions.h"
#include "globals.h"

/* the unit fields that this file reads; for a weapon only the definition is used */
struct s_zoom_unit
{
	long definition_index;
	byte unknown04[0x212 - 4];
	char current_weapon_index;
	byte unknown213[0x218 - 0x213];
	long weapon_indices[4];
};

struct s_zoom_object_header
{
	byte unknown00[8];
	s_zoom_unit *object;
};

/* the zoom flags of a weapon's tag; bit 0 forbids zooming with the levels of the globals */
struct s_zoom_weapon_definition
{
	byte unknown00[0x12e];
	byte zoom_flags;
};

/* the zoom levels for units whose weapon has none, in the block that the globals tag holds at +0x134 */
struct s_zoom_globals
{
	byte unknown00[0xb8];
	long zoom_level_count;
	real magnification_minimum;
	real magnification_maximum;
};

#define ZOOM_UNIT(index) (((s_zoom_object_header *)g_object_headers->data)[(index) & 0xffff].object)

bool weapon_can_zoom(long weapon_index);
real weapon_zoom_level_to_scale(long weapon_index, short field_240);

// Returns the magnification of a zoom level (field_240, NONE for no zoom). It comes from the current weapon
// if that can zoom now; else from the globals, whose levels are spaced evenly from the least to the greatest
// magnification; a single level has the greatest. It is 1 without zoom or when the weapon forbids it.
// @retail 0xc8880
real unit_zoom_level_scale(long unit_index, short field_240)
{
	s_zoom_unit *unit = ZOOM_UNIT(unit_index);
	real fraction = 1.0f;
	real result = fraction;
	short equipped_slot_index = unit->current_weapon_index;

	if (equipped_slot_index != NONE)
	{
		long weapon_index = unit->weapon_indices[equipped_slot_index];

		if (weapon_index != NONE)
		{
			if (weapon_can_zoom(weapon_index))
			{
				result = weapon_zoom_level_to_scale(weapon_index, field_240);
				goto done;
			}

			bool unzoomed = (((s_zoom_weapon_definition *)g_tag_instances[ZOOM_UNIT(weapon_index)->definition_index & 0xffff].data)->zoom_flags & 1) != 0;
			/* Written this way to match the original's code. */
			bool const *unzoomed_reference = &unzoomed;

			if (unzoomed)
			{
				goto done;
			}
		}
	}

	s_zoom_globals *globals = *(s_zoom_globals **)((byte *)g_globals_tag + 0x134);
	if (field_240 != NONE)
	{
		if (globals->zoom_level_count != 1)
		{
			fraction = (real)field_240 / (real)(globals->zoom_level_count - 1);
		}
		result = (globals->magnification_maximum - globals->magnification_minimum) * fraction + globals->magnification_minimum;
	}
done:
	return result;
}
