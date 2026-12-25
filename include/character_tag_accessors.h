/* An actor's character tag (s_actor_datum::character_index) can inherit settings from a parent.
   The accessors in src/character_tag_accessors.cpp check the parent when a block is empty or
   when a weapon, grenade or vehicle has no matching entry in the child. */

#ifndef CHARACTER_TAG_ACCESSORS_H
#define CHARACTER_TAG_ACCESSORS_H

#include "base_definitions.h"
#include "slot_handler.h"
#include <stddef.h>
#include "layout_checks.h"

/* a block of a character tag: its element count and its elements */
struct s_character_block
{
	long count;
	byte *address;
};
CHECK_SIZE(s_character_block, 8);

/* an element of the weapons block, keyed by the weapon's tag */
struct s_character_weapon_settings
{
	byte flags_low;
	byte unknown01[7];
	long weapon_tag_index;
	real maximum_firing_range;
	real minimum_range;
	real default_minimum_range;
	real default_maximum_range;
	real scatter_distance;
	real target_marker_range;
	real first_override_minimum_range;
	real first_override_maximum_range;
	real second_override_minimum_range;
	real second_override_maximum_range;
	byte unknown34[0x58 - 0x34];
	real death_fire_chance;
	real death_fire_duration;
	byte unknown60[0x8c - 0x60];
	real minimum_ammunition_fraction;
	real maximum_ammunition_fraction;
	short minimum_rounds;
	short maximum_rounds;
	byte unknown98[0xcc - 0x98];
};
CHECK_OFFSET(s_character_weapon_settings, flags_low, 0x0);
CHECK_OFFSET(s_character_weapon_settings, maximum_firing_range, 0xc);
CHECK_OFFSET(s_character_weapon_settings, minimum_range, 0x10);
CHECK_OFFSET(s_character_weapon_settings, default_minimum_range, 0x14);
CHECK_OFFSET(s_character_weapon_settings, default_maximum_range, 0x18);
CHECK_OFFSET(s_character_weapon_settings, scatter_distance, 0x1c);
CHECK_OFFSET(s_character_weapon_settings, target_marker_range, 0x20);
CHECK_OFFSET(s_character_weapon_settings, first_override_minimum_range, 0x24);
CHECK_OFFSET(s_character_weapon_settings, first_override_maximum_range, 0x28);
CHECK_OFFSET(s_character_weapon_settings, second_override_minimum_range, 0x2c);
CHECK_OFFSET(s_character_weapon_settings, second_override_maximum_range, 0x30);
CHECK_OFFSET(s_character_weapon_settings, death_fire_chance, 0x58);
CHECK_OFFSET(s_character_weapon_settings, death_fire_duration, 0x5c);
CHECK_OFFSET(s_character_weapon_settings, minimum_ammunition_fraction, 0x8c);
CHECK_OFFSET(s_character_weapon_settings, maximum_ammunition_fraction, 0x90);
CHECK_OFFSET(s_character_weapon_settings, minimum_rounds, 0x94);
CHECK_OFFSET(s_character_weapon_settings, maximum_rounds, 0x96);
CHECK_SIZE(s_character_weapon_settings, 0xcc);

/* an element of the weapon_extras block, keyed by the weapon's tag: the firing patterns for that weapon */
struct s_character_weapon_extra
{
	long unknown00;
	long weapon_tag_index;
	byte unknown08[8];
};
CHECK_SIZE(s_character_weapon_extra, 0x10);

/* an element of the grenades block, keyed by the type of grenade that a unit has selected */
struct s_character_grenade_settings
{
	byte unknown00[4];
	short grenade_type;
	byte unknown06[0xc - 0x6];
	real enemy_radius;
	byte unknown10[0x14 - 0x10];
	real throw_speed;
	real minimum_distance;
	real maximum_distance;
	real friend_radius;
	real infantry_throw_chance;
	real throw_cooldown_time;
	real probe_throw_chance;
	real vehicle_throw_chance;
	short minimum_count;
	short maximum_count;
	real discard_chance;
};
CHECK_OFFSET(s_character_grenade_settings, enemy_radius, 0xc);
CHECK_OFFSET(s_character_grenade_settings, throw_speed, 0x14);
CHECK_OFFSET(s_character_grenade_settings, minimum_distance, 0x18);
CHECK_OFFSET(s_character_grenade_settings, maximum_distance, 0x1c);
CHECK_OFFSET(s_character_grenade_settings, friend_radius, 0x20);
CHECK_OFFSET(s_character_grenade_settings, infantry_throw_chance, 0x24);
CHECK_OFFSET(s_character_grenade_settings, throw_cooldown_time, 0x28);
CHECK_OFFSET(s_character_grenade_settings, probe_throw_chance, 0x2c);
CHECK_OFFSET(s_character_grenade_settings, vehicle_throw_chance, 0x30);
CHECK_OFFSET(s_character_grenade_settings, minimum_count, 0x34);
CHECK_OFFSET(s_character_grenade_settings, maximum_count, 0x36);
CHECK_OFFSET(s_character_grenade_settings, discard_chance, 0x38);
CHECK_SIZE(s_character_grenade_settings, 0x3c);

/* the number of style_blocks, and the size of an element of situation_entries */
enum
{
	k_character_style_block_count = 10,
	k_character_situation_entry_size = 0x34
};

struct s_character_definition
{
	byte unknown00[8];
	long parent_index;                       /* the character it inherits from, or -1 */
	byte unknown0c[0x10 - 0xc];
	long unit_definition_index;
	byte unknown14[0x18 - 0x14];
	long creature_definition_index;
	byte unknown1c[0x28 - 0x1c];
	long substitute_character_index;
	byte unknown2c[0x34 - 0x2c];
	s_character_block general_settings;      /* starts with flags */
	s_character_block vitality_settings;
	s_character_block difficulty_values;     /* for replacing the character, per difficulty */
	s_character_block situation_entries;     /* perception, see actor_get_character_perception_settings */
	s_character_block looking_settings;
	s_character_block movement_settings;
	/* The blocks from which the actor's style picks an element. Each with the size of an element and the
	   number in s_ai_style::block_indices that picks it: 0 swarm (0x28 bytes, 10), 1 wait (0x8, 7),
	   2 crouch (0x10, 0), 3 melee (0x40, 6), 4 evasion (0x14, 1), 5 cover (0x40, 2), 6 retreat (0x4c, 5),
	   7 tracking (0x14, 3), 8 search (0x24, 4), 9 idle animations (0xc, 8). */
	s_character_block style_blocks[k_character_style_block_count];
	s_character_block player_stare_delays;   /* two durations in seconds */
	s_character_block vehicle_settings;
	s_character_block taunt_settings;
	s_character_block weapons;               /* s_character_weapon_settings */
	s_character_block weapon_extras;         /* s_character_weapon_extra */
	s_character_block grenades;              /* s_character_grenade_settings */
	s_character_block vehicle_entries;        /* s_tag_element, keyed by a vehicle's definition */
};
CHECK_OFFSET(s_character_definition, unit_definition_index, 0x10);
CHECK_OFFSET(s_character_definition, creature_definition_index, 0x18);
CHECK_OFFSET(s_character_definition, substitute_character_index, 0x28);
CHECK_OFFSET(s_character_definition, style_blocks, 0x64);
CHECK_OFFSET(s_character_definition, weapons, 0xcc);
CHECK_SIZE(s_character_definition, 0xec);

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

void *__fastcall actor_get_character_firing_pattern_settings(long actor_index, long weapon_tag_index);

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
void *__fastcall actor_get_character_perception_settings(long actor_index);

#endif
