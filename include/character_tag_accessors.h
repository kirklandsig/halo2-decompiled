/* An actor's character tag (s_actor_datum::character_index) can inherit settings from a parent.
   The accessors in src/character_tag_accessors.cpp check the parent when a block is empty or
   when a weapon, grenade or vehicle has no matching entry in the child. */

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

struct s_actor_looking_properties;

/* The character's general settings; the first byte holds flags. Like the next six, it gives 0 if neither
   the character nor any that it inherits from has the block. */
long __fastcall character_general_settings_get(long character_index);

long __fastcall character_get_difficulty_values(long character_index);
long __fastcall character_vitality_settings_get(long character_index);
long __fastcall character_movement_settings_get(long character_index);
long __fastcall character_get_player_stare_delays(long character_index);
long __fastcall character_vehicle_settings_get(long character_index);
long __fastcall character_taunt_settings_get(long character_index);

/* These ten lookups search the character and its parents for the first nonempty block, or return NULL. */
void *__fastcall actor_get_character_swarm_settings(long actor_index);

/* the settings for crouching (block 2) */
void *__fastcall actor_get_character_crouch_settings(long actor_index);

/* the settings for evasion (block 4) */
void *__fastcall actor_get_character_evasion_settings(long actor_index);

/* the settings for taking cover (block 5) */
void *__fastcall actor_get_character_cover_settings(long actor_index);

/* the settings for tracking a target (block 7) */
void *__fastcall actor_get_character_tracking_settings(long actor_index);

/* the settings for searching (block 8) */
void *__fastcall actor_get_character_search_settings(long actor_index);

/* the settings for retreat (block 6) */
void *__fastcall actor_get_character_retreat_settings(long actor_index);

/* the settings for melee attacks (block 3) */
void *__fastcall actor_get_character_melee_settings(long actor_index);

/* the range of seconds that the wait behavior lasts (block 1) */
void *__fastcall actor_get_character_wait_range(long actor_index);

/* the settings for idle animations (block 9) */
void *__fastcall actor_get_idle_animation_settings(long actor_index);

void *__fastcall actor_get_character_weapon_extra(long actor_index, long weapon_tag_index);

/* Returns settings for the active weapon or NULL. For a gunner, actor_find_active_weapon checks the weapon
   holder before the actor's own unit. */
void *__fastcall actor_get_current_weapon_settings(long actor_index);

/* Looks up the weapon tag in the actor's character and its parents. Returns the matching settings or null. */
void *__fastcall actor_get_character_weapon_settings(long actor_index, long weapon_tag_index);

void *__fastcall actor_get_current_grenade_settings(long actor_index);
void *__fastcall character_grenade_settings_get(long character_index, short grenade_type);
s_actor_looking_properties *__fastcall character_looking_settings_get(long character_index);

/* The perception settings of the actor's character for its situation: the second entry in a vehicle, the
   third at alert state 4 or more, the fourth at alert state 1 or less, else the first. */
void *__fastcall actor_get_character_situation_entry(long actor_index);

#endif
