#ifndef ACTOR_CHARACTER_VARIANTS_H
#define ACTOR_CHARACTER_VARIANTS_H

/* a starting location of the scenario (0x7c bytes) */
struct s_scenario_starting_location_variant
{
	byte unknown00[0x20];
	short variant_index;
	byte unknown22[0x7c - 0x22];
};

/* a character variant (actor_get_character_variant): the default index at +0x24, then
   for each block of the character tag an index plus one, or 0 (or less) for
   the default */
struct s_character_variant
{
	byte unknown00[0x24];
	short default_index;
	byte unknown26[0x28 - 0x26];
	char block_indices[11];
};

/* the character variant of an actor's squad or starting location, or 0 */
void *scenario_starting_location_get_variant(s_scenario_starting_location_variant *location);
void *actor_get_character_variant(long actor_index);
short actor_get_default_variant_index(long actor_index);
short character_variant_weapon_range_index(s_character_variant const *variant);

#endif
