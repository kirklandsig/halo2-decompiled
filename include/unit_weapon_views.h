/* UNIT_WEAPON_VIEWS.H: the weapons of a unit and of an actor's character
   (outside functions firing position evaluators call:
   unit_firing_weapon.cpp, actor_unit_management.cpp, character_tag_accessors.cpp) */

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

/* the unit fields these functions read */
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

/* the weapon a unit holds */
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

/* the weapon in a unit's hand (0 or 1), the unit looked up through the pool
   the caller passes (unit_actions.cpp and unit_animation_control.cpp give each
   lookup its own copy of the pool, so each looks the unit up again, as retail
   does) */
inline long unit_action_pool_hand_weapon_get(s_record_pool *objects, long unit_index, long hand)
{
	short index = (&((s_unit_weapon_view *)((s_object_header_weapon_view *)objects->data)[unit_index & 0xffff].object)->current_weapon_index)[hand];
	long weapon_index = NONE;

	if (index != NONE)
		weapon_index = ((s_unit_weapon_view *)((s_object_header_weapon_view *)objects->data)[unit_index & 0xffff].object)->weapon_indices[index];
	return weapon_index;
}

/* the weapon in one of a unit's weapon slots */
static __forceinline long unit_weapon_in_slot(s_unit_weapon_view const *unit, short slot)
{
    long result = NONE;
    if (slot != NONE)
        result = unit->weapon_indices[slot];
    return result;
}

/* how a character uses a weapon (0xcc bytes) */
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
/* definitions (actor_unit_management.cpp, character_tag_accessors.cpp; declared
   in ai_actor.h too): actor_get_character_weapon_settings returns an s_character_weapon */
long actor_find_active_weapon(long actor_index);
void *actor_get_character_weapon_settings(long actor_index, long key);

#endif
