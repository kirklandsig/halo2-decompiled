// @flags /O2 /Gr
/* Finds the character variant of an actor, which its command script or its starting location gives it, and
   reads the indices in it. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "actor_character_variants.h"

/* The part of the scenario used here: its list of character variants and its starting locations. */
struct s_scenario_character_variant_entry
{
	long unknown0;
	long tag_index;
};

struct s_scenario_character_variants_view
{
	byte unknown000[0x150];
	long variant_count;
	s_scenario_character_variant_entry *variants;
	byte unknown158[0x244 - 0x158];
	byte *starting_locations;
};

/* The parts of a command script (g_command_scripts) and of a squad (g_squads) that lead to the variant of an
   actor. */
struct s_squad_character_variant_view
{
	byte unknown00[0x86];
	bool has_variant;
	byte unknown87;
	long variant_tag_index;
	byte unknown8c[0xd4 - 0x8c];
};

struct s_swarm_starting_location_view
{
	byte unknown00[0x2a];
	short starting_location_index;
	byte unknown2c[0x98 - 0x2c];
};

// Returns the character variant of a starting location, or NULL if it names none.
// @retail 0x2729b0
void *scenario_starting_location_get_variant(s_scenario_starting_location_variant *location)
{
	void *result = 0;
	short variant_index = location->variant_index;

	if (variant_index >= 0)
	{
		s_scenario_character_variants_view *scenario = (s_scenario_character_variants_view *)g_scenario;
		if (variant_index < scenario->variant_count)
		{
			s_scenario_character_variant_entry *variant = &scenario->variants[variant_index];
			if (variant->tag_index != NONE)
				result = g_tag_instances[variant->tag_index & 0xffff].bytes;
		}
	}

	return result;
}

// Returns the variant that the actor's command script sets, or else that of its squad's starting location, or
// NULL. The volatile read matches the original's code.
// @retail 0x272a00
void *actor_get_character_variant(long actor_index)
{
	void *result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->first_command_script_index != NONE)
	{
		s_squad_character_variant_view *squad = (s_squad_character_variant_view *)(g_command_scripts->data + (actor->first_command_script_index & 0xffff) * sizeof(s_squad_character_variant_view));
		if (squad->has_variant)
		{
			result = g_tag_instances[squad->variant_tag_index & 0xffff].bytes;
			if (result)
				return result;
		}
	}

	if (actor->squad_index != NONE)
	{
		s_swarm_starting_location_view *swarm = (s_swarm_starting_location_view *)(g_squads->data + (actor->squad_index & 0xffff) * sizeof(s_swarm_starting_location_view));
		short location_index = *(volatile short *)&swarm->starting_location_index;
		if (location_index != NONE)
		{
			s_scenario_starting_location_variant *location = (s_scenario_starting_location_variant *)(((s_scenario_character_variants_view *)g_scenario)->starting_locations + location_index * 0x7c);
			if (location)
				return scenario_starting_location_get_variant(location);
		}
	}

	return result;
}

// Returns the default index of the actor's variant, or zero if it has none.
// @retail 0x272ab0
short actor_get_default_variant_index(long actor_index)
{
	short result = 0;
	s_character_variant *variant = (s_character_variant *)actor_get_character_variant(actor_index);

	if (variant)
		result = variant->default_index;

	return result;
}

// Returns which minimum range of the weapon settings the variant selects: 1 and 2 are the overrides, any
// other index the default one.
// @retail 0x272ad0
short character_variant_weapon_range_index(s_character_variant const *variant)
{
	if (variant->block_indices[9] <= 0)
		return variant->default_index;

	return variant->block_indices[9] - 1;
}
