// @flags /O2 /Ob1 /Gr

#include "unit_equipment.h"
#include "unit_carried_item_removal.h"

// Using carried equipment requests its deletion and empties the slot even when the power-up has no effect.
// @retail 0xccd20
void unit_remove_carried_item(long unit_index)
{
	carried_equipment_delete(unit_index);
}
