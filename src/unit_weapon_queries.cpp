// @flags /O2 /Gr
/* Two questions about a unit's weapons: which weapon is in a slot, and whether the one in a hand has
   overheated and still has to recover. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_weapon_queries.h"

/* the unit fields read here; weapon_slots has the slot in use for each hand, or NONE */
struct s_unit_weapons_view
{
	byte unknown000[0x212];
	char weapon_slots[2];
	byte unknown214[4];
	long weapon_object_indices[4];
};

struct s_unit_weapons_header
{
	byte unknown00[8];
	s_unit_weapons_view *unit;
};

static inline s_unit_weapons_view *unit_weapons_get(long unit_index)
{
	return ((s_unit_weapons_header *)g_object_headers->data)[unit_index & 0xffff].unit;
}

// Returns the weapon in one of the unit's four slots, or NONE. The slot may be NONE, as it is for an empty
// hand.
// @retail 0xcbd50
long unit_inventory_weapon_index(long unit_index, short weapon_index)
{
	long result = NONE;

	if (weapon_index != NONE)
	{
		result = unit_weapons_get(unit_index)->weapon_object_indices[weapon_index];
	}
	return result;
}

/* Bit 1 marks an overheated weapon. Bit 2 is set when the estimated cooling time is short enough
   to start the recovery animation. */
struct s_weapon_flags_view
{
	byte unknown000[0x16c];
	word unknown_bit0 : 1;
	word is_overheated : 1;
	word has_started_overheat_recovery : 1;
	word unknown_bits3 : 13;
};

struct s_weapon_flags_header
{
	byte unknown00[8];
	s_weapon_flags_view *weapon;
};

// Checks whether the weapon in the given hand is overheated and has yet to start its recovery animation.
// @retail 0xee8a0
bool unit_weapon_is_awaiting_recovery(long unit_index, long equipped_slot_index)
{
	bool result = false;
	s_unit_weapons_view *unit = unit_weapons_get(unit_index);
	short weapon_index = unit->weapon_slots[equipped_slot_index];

	if (weapon_index != NONE)
	{
		long weapon_object_index = unit->weapon_object_indices[weapon_index];

		if (weapon_object_index != NONE)
		{
			/* The data field of the pool is read again to match the original's code. */
			s_weapon_flags_view *weapon = ((s_weapon_flags_header *)((s_record_pool volatile *)g_object_headers)->data)[weapon_object_index & 0xffff].weapon;

			result = TEST_FIELD_BIT(weapon->is_overheated) && !TEST_FIELD_BIT(weapon->has_started_overheat_recovery);
		}
	}
	return result;
}