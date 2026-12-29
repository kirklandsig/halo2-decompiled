/* Requests deletion of the equipment a unit carries and clears its slot immediately.
   unit_apply_placement and unit_on_removal use the inline helper. Other callers can use
   unit_remove_carried_item. */

#ifndef UNIT_EQUIPMENT_H
#define UNIT_EQUIPMENT_H

#include "globals.h"
#include "object_deletion.h"
#include "unit_record.h"

CHECK_OFFSET(s_unit_record, equipment_index, 0x238);

static inline void carried_equipment_delete(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);

	if (unit->equipment_index != NONE)
	{
		object_request_deletion(unit->equipment_index);
		unit->equipment_index = NONE;
	}
}

#endif
