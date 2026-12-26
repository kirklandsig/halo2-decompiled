/* A unit takes weapons from its own inventory or fires a mounted weapon as a gunner. */

#ifndef UNIT_WEAPON_VIEWS_H
#define UNIT_WEAPON_VIEWS_H

#include "base_definitions.h"
#include "globals.h"
#include "unit_object_type.h"

/* The object pool stores a pointer to each unit or weapon in its header. */
struct s_object_header_weapon_view
{
	byte unknown00[8];
	byte *object;
};

/* The fields of s_unit_record used to find a weapon. Each hand holds a slot number or NONE. */
struct s_unit_weapon_view
{
	long tag_index;
	byte unknown004[0x14 - 0x4];
	long parent_index;
	byte unknown018[0xaa - 0x18];
	byte type;
	byte unknown0ab[0x212 - 0xab];
	char current_weapon_index;
	char secondary_weapon_index;
	byte unknown214[0x218 - 0x214];
	long weapon_indices[k_unit_weapon_slot_count];
	byte unknown228[0x24c - 0x228];
	long gunner_index;
};

/* The caller supplies a live object index. This lookup uses only the pool slot. */
inline s_unit_weapon_view *unit_weapon_view_get(long object_index)
{
	return (s_unit_weapon_view *)((s_object_header_weapon_view *)g_object_headers->data)
		[object_index & k_record_pool_index_mask].object;
}

/* Returns the primary weapon object index or NONE. */
inline long unit_get_current_weapon(long unit_index)
{
	s_unit_weapon_view *unit = unit_weapon_view_get(unit_index);
	short weapon = unit->current_weapon_index;
	long result = NONE;

	if (weapon != NONE)
	{
		result = unit->weapon_indices[weapon];
	}
	return result;
}

/* The weapon in a unit's hand (0 or 1), or NONE. The caller passes the object pool, and the unit is looked
   up twice, to match the original's code. */
inline long unit_action_pool_hand_weapon_get(s_record_pool *objects, long unit_index, long hand)
{
	short index = (&((s_unit_weapon_view *)((s_object_header_weapon_view *)objects->data)
		[unit_index & k_record_pool_index_mask].object)->current_weapon_index)[hand];
	long weapon_index = NONE;

	if (index != NONE)
		weapon_index = ((s_unit_weapon_view *)((s_object_header_weapon_view *)objects->data)
			[unit_index & k_record_pool_index_mask].object)->weapon_indices[index];
	return weapon_index;
}

/* Returns the weapon object index or NONE for an empty slot or slot number NONE. */
static __forceinline long unit_weapon_in_slot(s_unit_weapon_view const *unit, short slot)
{
	long result = NONE;
	if (slot != NONE)
		result = unit->weapon_indices[slot];
	return result;
}

/* A gunner tries the parent's primary weapon, then searches children that share weapons,
   depth first. Otherwise return the unit's own primary weapon or NONE. */
long unit_find_controlled_weapon(long unit_index);

#endif
