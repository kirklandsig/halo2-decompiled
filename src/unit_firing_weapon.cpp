// @flags /O2 /Gr
/* Finds the weapon a unit fires: that of the vehicle whose gunner it is, else its own. The scoring of firing
   positions uses it for the range of the riders' weapons. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_weapon_views.h"

long __stdcall unit_find_usable_weapon(long object_index, long *holder_index);

// Returns the weapon of the parent if that is a biped or a vehicle (types 0 and 1) and the unit is its
// gunner, which driver_index holds here. Otherwise, or if no weapon is found there, returns the weapon the
// unit holds.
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
