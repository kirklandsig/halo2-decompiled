// @flags /O2 /Ob1 /Gr
/* UNIT_CARRIED_ITEM_REMOVAL.CPP: deletes the equipment a unit carries. In its own /Ob1 file (as unit_dual_wielding.cpp and
   unit_request_by_type.cpp): retail calls it out of line from 0x14f820. */

#include "unit_equipment.h"

/* deletes the object +0x238 names */
// @retail 0xccd20
void unit_remove_carried_item(long unit_index)
{
	carried_equipment_delete(unit_index);
}
