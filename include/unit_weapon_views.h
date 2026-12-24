/* The weapons that a unit holds, and how the character of an actor uses its weapon. The small lookups here
   are shared by the code of units, weapons, players and actors. */

#ifndef UNIT_WEAPON_VIEWS_H
#define UNIT_WEAPON_VIEWS_H

#include "base_definitions.h"
#include "globals.h"

/* an object header of g_object_headers (12 bytes, the object at +8) */
struct s_object_header_weapon_view
{
	byte unknown00[8];
	byte *object;
};

/* the unit fields these functions read; the two weapon indices are the slots in use for the first and the
   second hand, NONE for an empty one */
struct s_unit_weapon_view
{
	long tag_index;
	byte unknown004[0x14 - 0x4];
	long parent_index;
	byte unknown018[0xaa - 0x18];
	byte type;
	byte unknown0ab[0x212 - 0xab];
	char current_weapon_index;
	char next_weapon_index;
	byte unknown214[0x218 - 0x214];
	long weapon_indices[4];
	byte unknown228[0x24c - 0x228];
	long driver_index;
};

inline s_unit_weapon_view *unit_weapon_view_get(long object_index)
{
	return (s_unit_weapon_view *)((s_object_header_weapon_view *)g_object_headers->data)[object_index & 0xffff].object;
}

/* the weapon in the unit's first hand, or NONE */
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
	short index = (&((s_unit_weapon_view *)((s_object_header_weapon_view *)objects->data)[unit_index & 0xffff].object)->current_weapon_index)[hand];
	long weapon_index = NONE;

	if (index != NONE)
		weapon_index = ((s_unit_weapon_view *)((s_object_header_weapon_view *)objects->data)[unit_index & 0xffff].object)->weapon_indices[index];
	return weapon_index;
}

/* the weapon in one of a unit's four slots; NONE for the slot NONE */
static __forceinline long unit_weapon_in_slot(s_unit_weapon_view const *unit, short slot)
{
    long result = NONE;
    if (slot != NONE)
        result = unit->weapon_indices[slot];
    return result;
}

/* how a character uses a weapon of the given tag (0xcc bytes) */
struct s_character_weapon
{
	byte unknown00[8];
	long weapon_tag_index;
	real maximum_firing_range;
	real unknown10;
	real default_minimum_range;
	real default_maximum_range;
	byte unknown1c[0x24 - 0x1c];
	real first_override_minimum_range;
	real first_override_maximum_range;
	real second_override_minimum_range;
	real second_override_maximum_range;
	byte unknown34[0xcc - 0x34];
};

long unit_find_controlled_weapon(long unit_index);
long actor_find_active_weapon(long actor_index);

/* Looks up the weapon tag key in the actor's character and its parents. Returns the matching
   s_character_weapon or null. */
void *actor_get_character_weapon_settings(long actor_index, long key);

#endif
