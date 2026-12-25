/* Scenario rules and game variants determine a player's starting weapons and grenade counts. */

#ifndef MULTIPLAYER_STARTING_WEAPONS_H
#define MULTIPLAYER_STARTING_WEAPONS_H

#include "base_definitions.h"
#include "tag_links.h"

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
	s_multiplayer_equipment *equipment;
	byte unknown78[4];
	s_tag_reference *paired_pickups;
	byte unknown80[4];
	s_tag_reference *individual_pickup_references;
	byte unknown88[0x534 - 0x88];
	s_map_item_constants *constants;
};
CHECK_SIZE(s_multiplayer_globals_data, 0x538);
CHECK_OFFSET(s_multiplayer_globals_data, weapon_count, 0x68);
CHECK_OFFSET(s_multiplayer_globals_data, weapons, 0x6c);
CHECK_OFFSET(s_multiplayer_globals_data, constants, 0x534);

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
   The variant can override either slot. The caller applies grenade limits afterward. */
void __stdcall unit_give_starting_weapons(long unit_index, long *first_grenades, long *second_grenades);

/* The ring is a vertical band. Horizontal distance from the camera to the center sets the fade range, and
   distance to each vertex controls the opacity there. */
void __fastcall hill_ring_draw(
	long tag, long group, long stage, long pass, void *sort_record, point2f const *vertices, long count,
	point3f const *center, real radius, real perimeter, point3f const *color, real height);

#endif
