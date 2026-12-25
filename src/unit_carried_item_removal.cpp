// @flags /O2 /Ob1 /Gr
/* After a player activates a powerup, player_lifecycle.cpp calls this function to clear the unit's
   equipment slot and request deletion of the item. */

#include "unit_equipment.h"
#include "unit_carried_item_removal.h"

// @retail 0xccd20
void unit_remove_carried_item(long unit_index)
{
	carried_equipment_delete(unit_index);
}
