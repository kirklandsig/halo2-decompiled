// @flags /O2 /Ob1 /Gr
/* Takes away the equipment that a unit carries, for a player who has just used it
   (src/player_lifecycle.cpp). */

#include "unit_equipment.h"

/* the same as carried_equipment_delete, as a normal function */
// @retail 0xccd20
void unit_remove_carried_item(long unit_index)
{
	carried_equipment_delete(unit_index);
}
