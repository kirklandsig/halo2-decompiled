// @flags /O2 /Gr
// Finds the weapon a unit controls, checking the parent unit first for a gunner.
#include "object_kinds.h"
#include "unit_weapon_views.h"
#include "unit_object_type.h"

// Finds the weapon a unit controls so firing position scoring can use its range.
// For a gunner, searches the parent and its weapon-sharing children first.
// Falls back to the weapon in the unit's first hand, or NONE if that hand is empty.
// @retail 0xe5280
long unit_find_controlled_weapon(long unit_index)
{
	s_unit_weapon_view *unit = unit_weapon_view_get(unit_index);

	if (unit->parent_index != NONE)
	{
		s_unit_weapon_view *parent = unit_weapon_view_get(unit->parent_index);

		char parent_type = parent->object_type;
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
