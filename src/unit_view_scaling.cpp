// @flags /O2 /arch:SSE /Gr
/* UNIT_VIEW_SCALING.CPP: a unit's zoom magnification (units.cpp; an outside
   function the player control code in player_control_zoomed_view_angle and player_control_read_gamepad needs)
   */

#include "base_definitions.h"
#include "globals.h"

/* a unit, as this file reads it */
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

/* a weapon's tag */
struct s_zoom_weapon_definition
{
	byte unknown00[0x12e];
	byte zoom_flags;
};

/* the zoom levels of the globals tag (0xb8 of the block at +0x134) */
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

// Returns the view magnification for a zoom level, using the current weapon or global settings.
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
			/* retail stores the flag in its stack slot (and never reads it
			   back there): its address is taken */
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
