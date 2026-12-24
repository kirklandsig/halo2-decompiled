/* Requests deletion of the equipment a unit carries and clears its slot immediately.
   unit_apply_placement and unit_on_removal use the inline helper. Other callers can use
   unit_remove_carried_item. */

#ifndef UNIT_EQUIPMENT_H
#define UNIT_EQUIPMENT_H

#include "base_definitions.h"
#include "globals.h"

struct s_unit_equipment_view
{
	byte unknown000[0x238];
	long equipment_index;
};

struct s_unit_equipment_header
{
	byte unknown00[8];
	s_unit_equipment_view *unit;
};

void __stdcall object_request_deletion(long object_index);

static inline void carried_equipment_delete(long unit_index)
{
	s_unit_equipment_view *unit = ((s_unit_equipment_header *)g_object_headers->data)[unit_index & 0xffff].unit;

	if (unit->equipment_index != NONE)
	{
		object_request_deletion(unit->equipment_index);
		unit->equipment_index = NONE;
	}
}

#endif
