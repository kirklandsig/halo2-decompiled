/* Finds the weapons of a unit: those in its hands, those in its inventory slots and the mounted weapon that
   it fires as a gunner. */

#ifndef UNIT_WEAPON_VIEWS_H
#define UNIT_WEAPON_VIEWS_H

#include "base_definitions.h"
#include "globals.h"
#include "layout_checks.h"
#include "object_datum.h"
#include "unit_object_type.h"

/* The entry of a unit or weapon in the object pool. Only the pointer to the object's record matters here.
   s_object_header_datum in object_datum.h is the whole entry. */
struct s_object_header_weapon_view
{
	byte unknown00[8];
	byte *object;
};

/* The fields of s_unit_record (unit_record.h) that lead to a weapon, under the same names. A file that only looks
   for a weapon can use this short view and leave that header out.
   A unit carries up to four weapons, each in an inventory slot. primary_weapon_slot and secondary_weapon_slot
   say which slot's weapon is in each hand, or NONE. weapon_object_indices gives the object of the weapon in a slot. */
struct s_unit_weapon_view
{
	long definition_index;
	byte unknown004[0x14 - 0x4];
	long parent_index;
	byte unknown018[0xaa - 0x18];
	byte object_type;
	byte unknown0ab[0x212 - 0xab];
	union
	{
		struct
		{
			char primary_weapon_slot;
			char secondary_weapon_slot;
		};
		char current_slots[k_unit_hand_count];
	};
	byte unknown214[0x218 - 0x214];
	long weapon_object_indices[k_unit_weapon_slot_count];
	byte unknown228[0x24c - 0x228];
	long gunner_index;
};
CHECK_OFFSET(s_unit_weapon_view, parent_index, 0x14);
CHECK_OFFSET(s_unit_weapon_view, object_type, 0xaa);
CHECK_OFFSET(s_unit_weapon_view, primary_weapon_slot, 0x212);
CHECK_OFFSET(s_unit_weapon_view, weapon_object_indices, 0x218);
CHECK_OFFSET(s_unit_weapon_view, gunner_index, 0x24c);

/* Returns the unit's record. The caller supplies a live object index, as the lookup uses only the pool slot. */
inline s_unit_weapon_view *unit_weapon_view_get(long object_index)
{
	return (s_unit_weapon_view *)((s_object_header_weapon_view *)g_object_headers->data)
		[object_index & k_object_pool_index_mask].object;
}

/* Returns the object index of the weapon in the unit's primary hand, or NONE. */
inline long unit_get_current_weapon(long unit_index)
{
	s_unit_weapon_view *unit = unit_weapon_view_get(unit_index);
	short slot_index = unit->primary_weapon_slot;
	long result = NONE;

	if (slot_index != NONE)
	{
		result = unit->weapon_object_indices[slot_index];
	}
	return result;
}

/* Returns the object index of the weapon in one hand (_unit_hand_primary or _unit_hand_offhand), or NONE.
   The caller passes the object pool, and the unit is looked up twice, to match the original's code. */
inline long unit_action_pool_hand_weapon_get(s_record_pool *objects, long unit_index, long hand)
{
	short slot_index = ((s_unit_weapon_view *)((s_object_header_weapon_view *)objects->data)
		[unit_index & k_object_pool_index_mask].object)->current_slots[hand];
	long weapon_index = NONE;

	if (slot_index != NONE)
		weapon_index = ((s_unit_weapon_view *)((s_object_header_weapon_view *)objects->data)
			[unit_index & k_object_pool_index_mask].object)->weapon_object_indices[slot_index];
	return weapon_index;
}

/* Returns the object index of the weapon in an inventory slot, or NONE if the slot is empty or slot is NONE. */
static __forceinline long unit_weapon_in_slot(s_unit_weapon_view const *unit, short slot)
{
	long result = NONE;
	if (slot != NONE)
		result = unit->weapon_object_indices[slot];
	return result;
}

/* Returns the object index of the weapon that the unit controls, or NONE. A gunner tries the parent's
   primary weapon, then the parent's children that share weapons, depth first. If that finds nothing, or
   for any other unit, it is the unit's own primary weapon. */
long unit_find_controlled_weapon(long unit_index);

#endif
