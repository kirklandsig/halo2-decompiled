// @flags /O2 /Gr
#include "globals.h"
#include "unit_record.h"
#include "unit_weapon_queries.h"
#include "weapons.h"

/* Finds a weapon by inventory slot and checks whether a hand's overheated weapon still awaits recovery.
   Unit actions and first-person animations use both. The HUD and the AI also use the slot lookup. */

// Returns the weapon object index in the unit's slot, or NONE. An empty hand can pass NONE as its slot.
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

// Tells whether the weapon in the given hand is overheated and has yet to start recovery.
// Once recovery starts, the hand need not wait for the overheat flag to clear.
// @retail 0xee8a0
bool unit_weapon_is_awaiting_recovery(long unit_index, long hand)
{
	bool awaiting_recovery = false;
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	short slot_index = unit->current_slots[hand];

	if (slot_index != NONE)
	{
		long weapon_object_index = unit->weapon_object_indices[slot_index];

		if (weapon_object_index != NONE)
		{
			// The weapon lookup reloads the object array pointer to match the original's code.
			s_weapon_firing_view *weapon = (s_weapon_firing_view *)
				((s_object_header_datum *)((s_record_pool volatile *)g_object_headers)->data)
				[weapon_object_index & k_record_pool_index_mask].object;

			awaiting_recovery = TEST_FIELD_BIT(weapon->is_overheated) &&
				!TEST_FIELD_BIT(weapon->has_started_overheat_recovery);
		}
	}
	return awaiting_recovery;
}
