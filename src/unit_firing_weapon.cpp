// @flags /O2 /Gr
/* Firing position scoring uses the range of the weapon a rider controls, which may belong to
   the parent or to a unit attached to it. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_weapon_views.h"

long __stdcall unit_find_usable_weapon(long object_index, long *holder_index);

// If the unit is the gunner of a biped or vehicle (types 0 and 1), search the parent and eligible
// attached units for a usable weapon. The parent's driver_index holds the gunner in this view.
// Fall back to the weapon in the unit's first hand, or NONE if empty.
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
