// @flags /O2 /Ob1 /Gr
// Tells whether a unit is dual wielding weapons in both hands.
#include "globals.h"
#include "unit_record.h"
#include "unit_dual_wielding.h"

// @retail 0xcd660
bool unit_is_dual_wielding(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	bool result = false;

	// These are the inventory slots selected by the two hands. Stowed weapons don't count.
	if (unit->current_weapon_index != NONE && unit->secondary_weapon_index != NONE)
	{
		result = true;
	}
	return result;
}
