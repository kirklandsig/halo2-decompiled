// @flags /O2 /Gr
#include "globals.h"
#include "unit_record.h"
#include "unit_weapon_queries.h"
#include "weapons.h"

// An empty hand supplies NONE in place of a slot.
// @retail 0xcbd50
long unit_inventory_weapon_index(long unit_index, short slot_index)
{
	long result = NONE;

	if (slot_index != NONE)
	{
		result = UNIT_RECORD_AT(unit_index)->weapon_object_indices[slot_index];
	}
	return result;
}

// The weapon can start its recovery animation while it is still overheated.
// @retail 0xee8a0
bool unit_weapon_is_awaiting_recovery(long unit_index, long hand)
{
	bool result = false;
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	short slot_index = unit->current_weapon_indices[hand];

	if (slot_index != NONE)
	{
		long weapon_object_index = unit->weapon_object_indices[slot_index];

		if (weapon_object_index != NONE)
		{
			// Keep the second load of the object array when looking up the weapon.
			s_weapon_firing_view *weapon = (s_weapon_firing_view *)
				((s_object_header_datum *)((s_record_pool volatile *)g_object_headers)->data)[weapon_object_index & 0xffff].object;

			result = TEST_FIELD_BIT(weapon->is_overheated) && !TEST_FIELD_BIT(weapon->has_started_overheat_recovery);
		}
	}
	return result;
}
