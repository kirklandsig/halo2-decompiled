/* The character tag an actor is made from (s_actor_datum::character_index). A character may name another that
   it inherits from: where a block of its own is empty, the block of that one is used. The accessors in
   src/character_tag_accessors.cpp do this. */

#ifndef CHARACTER_TAG_ACCESSORS_H
#define CHARACTER_TAG_ACCESSORS_H

#include "base_definitions.h"
#include "slot_handler.h"
#include <stddef.h>

/* a block of a character tag: its element count and its elements */
struct s_character_block
{
	long count;
	byte *address;
};
typedef char assert_character_block_size[(sizeof(s_character_block) == 8) ? 1 : -1];

/* an element of the weapons block, keyed by the weapon's tag */
struct s_character_weapon_settings
{
	byte unknown00[8];
	long weapon_tag_index;
	byte unknown0c[0xcc - 0xc];
};
typedef char assert_character_weapon_settings_size[(sizeof(s_character_weapon_settings) == 0xcc) ? 1 : -1];

/* an element of the weapon_extras block, keyed by the weapon's tag: the firing patterns for that weapon */
struct s_character_weapon_extra
{
	long unknown00;
	long weapon_tag_index;
	byte unknown08[8];
};
typedef char assert_character_weapon_extra_size[(sizeof(s_character_weapon_extra) == 0x10) ? 1 : -1];

/* an element of the grenades block, keyed by the type of grenade that a unit has selected */
struct s_character_grenade_settings
{
	byte unknown00[4];
	short grenade_type;
	byte unknown06[0x3c - 0x6];
};
typedef char assert_character_grenade_settings_size[(sizeof(s_character_grenade_settings) == 0x3c) ? 1 : -1];

/* the number of variant_blocks, and the size of an element of situation_entries */
enum
{
	k_character_variant_block_count = 10,
	k_character_situation_entry_size = 0x34
};

/* a character tag */
struct s_character_definition
{
	byte unknown00[8];
	long parent_index;                       /* the character it inherits from, or -1 */
	byte unknown0c[0x34 - 0xc];
	s_character_block general_settings;      /* starts with flags */
	s_character_block vitality_settings;
	s_character_block difficulty_values;     /* for replacing the character, per difficulty */
	s_character_block situation_entries;     /* perception, see actor_get_character_situation_entry */
	s_character_block looking_settings;
	s_character_block movement_settings;
	/* The blocks from which the actor's variant picks an element. Each with the size of an element and the
	   number in s_character_variant::block_indices that picks it: 0 swarm (0x28 bytes, 10), 1 wait (0x8, 7),
	   2 crouch (0x10, 0), 3 melee (0x40, 6), 4 evasion (0x14, 1), 5 cover (0x40, 2), 6 retreat (0x4c, 5),
	   7 tracking (0x14, 3), 8 search (0x24, 4), 9 idle animations (0xc, 8). */
	s_character_block variant_blocks[k_character_variant_block_count];
	s_character_block player_stare_delays;   /* two durations in seconds */
	s_character_block vehicle_settings;
	s_character_block taunt_settings;
	s_character_block weapons;               /* s_character_weapon_settings */
	s_character_block weapon_extras;         /* s_character_weapon_extra */
	s_character_block grenades;              /* s_character_grenade_settings */
	s_character_block object_entries;        /* s_tag_element, keyed by a vehicle's definition */
};
typedef char assert_character_definition_variant_blocks[(offsetof(s_character_definition, variant_blocks) == 0x64) ? 1 : -1];
typedef char assert_character_definition_weapons[(offsetof(s_character_definition, weapons) == 0xcc) ? 1 : -1];
typedef char assert_character_definition_size[(sizeof(s_character_definition) == 0xec) ? 1 : -1];

inline s_character_definition *character_definition_get(long character_index)
{
	return (s_character_definition *)g_tag_instances[character_index & 0xffff].bytes;
}

#endif
