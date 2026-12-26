// @flags /O2 /Ob1 /Gr

#include "unit_equipment.h"
#include "unit_carried_item_removal.h"

// When a player uses a power-up, player_perform_action_requests calls this to request deletion of the carried
// equipment and clear the unit's equipment slot, even if the power-up has no effect.
// @retail 0xccd20
void unit_remove_carried_item(long unit_index)
{
	carried_equipment_delete(unit_index);
}
