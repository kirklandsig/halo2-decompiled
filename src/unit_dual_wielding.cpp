// @flags /O2 /Ob1 /Gr
/* Tells whether a unit holds a weapon in each hand. The function has a file of its own so that its callers
   call it and do not expand it in place, to match the original's code. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_dual_wielding.h"

/* The unit fields read here. weapon_slots holds the weapon slot that each of the two hands uses, or NONE. */
struct s_unit_slots_view
{
	byte unknown000[0x212];
	char weapon_slots[2];
};

struct s_unit_slots_header
{
	byte unknown00[8];
	s_unit_slots_view *unit;
};

// @retail 0xcd660
bool unit_is_dual_wielding(long unit_index)
{
	s_unit_slots_view *unit = ((s_unit_slots_header *)g_object_headers->data)[unit_index & 0xffff].unit;
	bool result = false;

	if (unit->weapon_slots[0] != NONE && unit->weapon_slots[1] != NONE)
	{
		result = true;
	}
	return result;
}
