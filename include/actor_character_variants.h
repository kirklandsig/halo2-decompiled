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

/* A positive block index selects an element by its index plus one. A nonpositive value uses default_index. */
struct s_character_variant
{
	byte unknown00[0x24];
	short default_index;
	byte unknown26[0x28 - 0x26];
	char block_indices[11];
};

/* The two tag lookups return NULL if there is no variant. */
void *scenario_starting_location_get_variant(s_scenario_starting_location_variant *location);
void *actor_get_character_variant(long actor_index);
short actor_get_default_variant_index(long actor_index);
short character_variant_weapon_range_index(s_character_variant const *variant);

#endif
