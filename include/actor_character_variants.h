/* The character variant of an actor: a tag that selects which elements of its character's settings it
   uses. */

#ifndef ACTOR_CHARACTER_VARIANTS_H
#define ACTOR_CHARACTER_VARIANTS_H

/* A starting location in the scenario (0x7c bytes). variant_index counts into the scenario's variants. */
struct s_scenario_starting_location_variant
{
	byte unknown00[0x20];
	short variant_index;
	byte unknown22[0x7c - 0x22];
};

/* A character variant. Each of the block_indices belongs to one block of the character tag and holds the
   index of an element plus one, or 0 for the default index. */
struct s_character_variant
{
	byte unknown00[0x24];
	short default_index;
	byte unknown26[0x28 - 0x26];
	char block_indices[11];
};

/* The variant of a starting location and that of an actor; NULL if there is none. */
void *scenario_starting_location_get_variant(s_scenario_starting_location_variant *location);
void *actor_get_character_variant(long actor_index);
short actor_get_default_variant_index(long actor_index);
short character_variant_weapon_range_index(s_character_variant const *variant);

#endif
