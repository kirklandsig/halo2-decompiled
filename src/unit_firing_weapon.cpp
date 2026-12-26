// @flags /O2 /Gr
#include "object_kinds.h"
#include "unit_weapon_views.h"
#include "unit_object_type.h"

// For a gunner, search the parent and its weapon-sharing children for a weapon.
// If that fails, or the unit is no gunner, return its first-hand weapon index or NONE.
// @retail 0xe5280
long unit_find_controlled_weapon(long unit_index)
{
	s_unit_weapon_view *unit = unit_weapon_view_get(unit_index);

	if (unit->parent_index != NONE)
	{
		s_unit_weapon_view *parent = unit_weapon_view_get(unit->parent_index);

		char parent_type = parent->type;
		if (((1 << parent_type) & k_object_unit_mask) && parent->gunner_index == unit_index)
		{
			long weapon_index = unit_find_usable_weapon(unit->parent_index, NULL);

			if (weapon_index != NONE)
			{
				return weapon_index;
			}
		}
	}
	return unit_get_current_weapon(unit_index);
}
