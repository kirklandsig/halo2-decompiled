// @flags /O2 /Gr
/* UNIT_FIRING_WEAPON.CPP: the weapon a unit fires: the weapon of the vehicle it
   drives, else its own (an outside function lane I's firing position
   evaluators call) */

#include "base_definitions.h"
#include "globals.h"
#include "unit_weapon_views.h"

long __stdcall unit_find_usable_weapon(long object_index, long *holder_index);

// Returns the weapon of a vehicle the unit drives if available, otherwise the weapon the unit holds.
// @retail 0xe5280
long unit_find_controlled_weapon(long unit_index)
{
	s_unit_weapon_view *unit = unit_weapon_view_get(unit_index);

	if (unit->parent_index != NONE)
	{
		s_unit_weapon_view *parent = unit_weapon_view_get(unit->parent_index);

		char parent_type = parent->type;
		if (((1 << parent_type) & 3) && parent->driver_index == unit_index)
		{
			long weapon_index = unit_find_usable_weapon(unit->parent_index, 0);

			if (weapon_index != NONE)
			{
				return weapon_index;
			}
		}
	}
	return unit_get_current_weapon(unit_index);
}
