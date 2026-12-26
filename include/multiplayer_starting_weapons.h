/* Scenario rules and game variants determine starting weapons, grenade counts and map pickups.
   Hills and objective sites use the same drawing routine for their boundaries. */

#ifndef MULTIPLAYER_STARTING_WEAPONS_H
#define MULTIPLAYER_STARTING_WEAPONS_H

#include "base_definitions.h"
#include "tag_links.h"

/* Slots in the multiplayer globals. Starting weapon settings and map palettes use different numbers. */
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

struct point2f;
union point3f;

struct s_multiplayer_equipment;
struct s_map_item_constants;

/* Starting weapons and the map's weapon set both index the same list of tag references. */
struct s_multiplayer_globals_data
{
	byte unknown00[0x68];
	long weapon_count;
	s_tag_reference *weapons;
	byte unknown70[4];
	s_multiplayer_equipment *equipment;  /* vehicle choices for map placements */
	byte unknown78[4];
	s_tag_reference *paired_pickups;
	byte unknown80[4];
	s_tag_reference *individual_pickup_references;
	byte unknown88[0x90 - 0x88];
	long radio_sound_count;
	s_tag_reference *radio_sounds;
	byte unknown98[0x534 - 0x98];
	s_map_item_constants *constants;
};
CHECK_SIZE(s_multiplayer_globals_data, 0x538);
CHECK_OFFSET(s_multiplayer_globals_data, weapon_count, 0x68);
CHECK_OFFSET(s_multiplayer_globals_data, weapons, 0x6c);
CHECK_OFFSET(s_multiplayer_globals_data, radio_sound_count, 0x90);
CHECK_OFFSET(s_multiplayer_globals_data, radio_sounds, 0x94);
CHECK_OFFSET(s_multiplayer_globals_data, constants, 0x534);

/* The multiplayer globals tag points to the lists used when placing items and equipping players. */
struct s_multiplayer_globals_tag
{
	byte unknown00[0xc];
	s_multiplayer_globals_data *data;
};
CHECK_OFFSET(s_multiplayer_globals_tag, data, 0xc);

/* The result is an item tag or NONE for an empty collection. The optional output model_variant receives the item's
   model choice. The draw uses the integer part of the total weight, and an exact boundary belongs to
   the earlier choice. */
long __fastcall weighted_choice_random(long tag_index, long *model_variant);

/* game_engine_create_map_item calls this version for vehicle collections. Its body stays identical to
   weighted_choice_random so the two share code as in the original. */
long __fastcall weighted_vehicle_choice_random(long tag_index, long *model_variant);

/* The first scenario rule for this game type replaces the unit's weapons with up to two distinct choices.
   The variant can override either slot. A rule can remove grenades or move the first count to the second. */
void __stdcall unit_give_starting_weapons(long unit_index, long *first_grenades, long *second_grenades);

/* Draw a vertical band in world units. NONE selects the default material.
   Horizontal distance from the camera to the center sets the fade range, and
   distance to each vertex controls the opacity there. */
void __fastcall hill_ring_draw(
	long tag, long group, long stage, long pass, void *sort_record, point2f const *vertices, long count,
	point3f const *center, real radius, real perimeter, point3f const *color, real height);

#endif
