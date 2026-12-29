/* Declares the functions that give a unit its starting weapons and draw an item or vehicle by weight.
   Scenario rules and game variants determine starting weapons, grenade counts and map pickups.
   The header also describes the runtime block of the multiplayer globals tag, s_multiplayer_globals_data.
   It supplies the lists of weapons, vehicles and pickups, the objective items and their effects, the radio
   sounds and the scoreboard graphics. */

#ifndef MULTIPLAYER_STARTING_WEAPONS_H
#define MULTIPLAYER_STARTING_WEAPONS_H

#include "base_definitions.h"
#include "tag_links.h"
#include "multiplayer_globals.h"

/* Positions in the list of weapons that the multiplayer globals hold (s_multiplayer_globals_data::weapons).
   A name such as _listed_weapon_slot_1 gives only the position, because the code does not tell which weapon
   stands there. _listed_weapon_rifle is another weapon than the battle rifle, and _listed_weapon_brute is a
   weapon too. In game_engine_apply_weapon_set one weapon set puts these two in the place of the battle rifle and
   the rocket launcher, and another set does the reverse.
   Starting weapon settings and map palettes use different numbers. */
enum
{
	_listed_weapon_pistol = 0,
	_listed_weapon_slot_1 = 1,
	_listed_weapon_shotgun = 2,
	_listed_weapon_battle_rifle = 3,
	_listed_weapon_sniper_rifle = 4,
	_listed_weapon_rocket_launcher = 5,
	_listed_weapon_plasma_pistol = 6,
	_listed_weapon_slot_7 = 7,
	_listed_weapon_slot_8 = 8,
	_listed_weapon_needler = 9,
	_listed_weapon_rifle = 10,
	_listed_weapon_slot_11 = 11,
	_listed_weapon_brute = 12,
	_listed_weapon_slot_13 = 13,
	_listed_weapon_sword = 14,
	_listed_weapon_slot_15 = 15,
	_listed_weapon_slot_16 = 16,
	_listed_weapon_slot_17 = 17
};

struct s_multiplayer_vehicle_references;

/* Distances, effects and a material that the rules of a match use for vehicles, goals and objective items.
   A player within vehicle_protection_radius keeps a vehicle from being replaced. Hills and assault sites
   share the ring material. Flags and bombs share the pickup radius, even when the bomb is planted.
   The detonation and return effects belong to the bomb.
   s_spawn_motion_settings in player_spawn_influences.cpp describes the first 0x28 bytes.
   The constants extend past this view. s_teleporter_constants in teleporters.h has the blocked
   exit message at 0xf8. */
struct s_map_item_constants
{
	byte unknown00[0x28];
	real vehicle_protection_radius;
	byte unknown2c[0xc4 - 0x2c];
	long ring_material_index;
	byte unknownc8[0xd8 - 0xc8];
	real pickup_radius;
	byte unknowndc[4];
	long detonation_effect_index;
	long unknowne4;
	long detonation_damage_index;
	long unknownec;
	long return_effect_index;
};
CHECK_OFFSET(s_map_item_constants, vehicle_protection_radius, 0x28);
CHECK_OFFSET(s_map_item_constants, ring_material_index, 0xc4);
CHECK_OFFSET(s_map_item_constants, pickup_radius, 0xd8);
CHECK_OFFSET(s_map_item_constants, detonation_effect_index, 0xe0);
CHECK_OFFSET(s_map_item_constants, detonation_damage_index, 0xe8);
CHECK_OFFSET(s_map_item_constants, return_effect_index, 0xf0);
CHECK_SIZE(s_map_item_constants, 0xf4);

/* s_multiplayer_globals::data points here. The lists are used when placing items and equipping players.
   Starting weapons and the map's weapon set both index the same list of tag references. */
struct s_multiplayer_globals_data
{
	byte unknown00[4];
	long flag_definition_index;
	byte unknown08[0x0c - 0x08];
	long held_item_definition_index;  /* the ball */
	byte unknown10[0x3c - 0x10];
	long bomb_definition_index;
	byte unknown40[0x68 - 0x40];
	long weapon_count;
	s_tag_reference *weapons;
	byte unknown70[4];
	s_multiplayer_vehicle_references *vehicle_references;  /* vehicle choices for map placements */
	byte unknown78[4];
	s_tag_reference *paired_pickups;  /* the two grenade pickups share one game option */
	byte unknown80[4];
	s_tag_reference *individual_pickup_references;  /* camouflage at index 0, shield at index 1 */
	byte unknown88[0x90 - 0x88];
	long radio_sound_count;
	s_tag_reference *radio_sounds;
	byte unknown98[0x534 - 0x98];
	s_map_item_constants *constants;
	byte unknown538[0x544 - 0x538];
	long score_layout_index;
	/* The icon of a player on the scoreboard, and the one that a dead player gets. */
	s_tag_reference player_icon_shader;
	s_tag_reference player_icon_bitmap;
	s_tag_reference dead_icon_shader;
	s_tag_reference dead_icon_bitmap;
};
CHECK_SIZE(s_multiplayer_globals_data, 0x568);
CHECK_OFFSET(s_multiplayer_globals_data, flag_definition_index, 4);
CHECK_OFFSET(s_multiplayer_globals_data, held_item_definition_index, 0xc);
CHECK_OFFSET(s_multiplayer_globals_data, bomb_definition_index, 0x3c);
CHECK_OFFSET(s_multiplayer_globals_data, weapon_count, 0x68);
CHECK_OFFSET(s_multiplayer_globals_data, weapons, 0x6c);
CHECK_OFFSET(s_multiplayer_globals_data, radio_sound_count, 0x90);
CHECK_OFFSET(s_multiplayer_globals_data, radio_sounds, 0x94);
CHECK_OFFSET(s_multiplayer_globals_data, constants, 0x534);
CHECK_OFFSET(s_multiplayer_globals_data, score_layout_index, 0x544);
CHECK_OFFSET(s_multiplayer_globals_data, player_icon_shader.tag_index, 0x54c);
CHECK_OFFSET(s_multiplayer_globals_data, player_icon_bitmap.tag_index, 0x554);
CHECK_OFFSET(s_multiplayer_globals_data, dead_icon_shader.tag_index, 0x55c);
CHECK_OFFSET(s_multiplayer_globals_data, dead_icon_bitmap.tag_index, 0x564);

/* Draws an item by weight from a collection, a tag that lists items with weights. Returns the item's tag and
   optionally writes its model variant. An empty collection returns NONE and leaves model_variant untouched.
   A single item needs no draw. Otherwise the draw uses the integer part of the total weight, and an exact
   boundary belongs to the earlier choice. */
long __fastcall weighted_choice_random(long tag_index, long *model_variant);

/* Draws a vehicle by weight from a collection. game_engine_create_map_item calls this version for vehicles.
   Its body stays identical to weighted_choice_random so the two share code as in the original. */
long __fastcall weighted_vehicle_choice_random(long tag_index, long *model_variant);

/* Replaces a unit's weapons and adjusts its grenade counts according to the first scenario rule for the
   current game type. With no matching rule, the weapons and grenade counts stay as they are.
   A matching rule first removes the unit's weapons. It selects up to two distinct replacements.
   The variant can override either slot. The unit receives only one copy of each weapon.
   The rule can clear both supplied grenade counts or add the first to the second and clear the first. */
void __stdcall unit_give_starting_weapons(long unit_index, long *first_grenades, long *second_grenades);

#endif
