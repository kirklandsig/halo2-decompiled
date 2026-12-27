// @flags /O2 /arch:SSE /Gr
/* Scenario rules and the game variant (the settings of the game type being played) determine a player's starting
   weapons and grenade counts. Start at unit_give_starting_weapons, at the end.
   Map items and vehicles also use weighted choices from collections. */

#include "base_definitions.h"
#include "object_datum.h"
#include "camera_storage.h"
#include "globals.h"
#include "real_math_types.h"
#include "game_engine_interface.h"
#include "multiplayer_starting_weapons.h"
#include "game_engine_shared_rules.h"
#include "unit_object_type.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "object_placement_data.h"
#include "unit_script_queries.h"
#include "object_deletion.h"

#include <xtl.h>
#include "effects.h"

// The variant numbers and the weapon list have different orders. Settings without
// an identified weapon name the slot they select in the multiplayer globals.
enum
{
	_starting_weapon_none = 1,
	_starting_weapon_random = 2,
	_starting_weapon_battle_rifle = 3,
	_starting_weapon_pistol = 4,
	_starting_weapon_for_slot_1 = 5,
	_starting_weapon_plasma_pistol = 6,
	_starting_weapon_for_slot_7 = 7,
	_starting_weapon_rocket_launcher = 8,
	_starting_weapon_shotgun = 9,
	_starting_weapon_sniper_rifle = 10,
	_starting_weapon_brute = 11,
	_starting_weapon_needler = 12,
	_starting_weapon_rifle = 13,
	_starting_weapon_for_slot_13 = 14,
	_starting_weapon_for_slot_11 = 15,
	_starting_weapon_for_slot_15 = 16,
	_starting_weapon_sword = 17,
	_starting_weapon_for_slot_8 = 18,
	_starting_weapon_for_slot_16 = 19,
	_starting_weapon_for_slot_17 = 20,
	k_random_weapon_count = 16
};

enum
{
	k_weapon_rule_type_count = 4,
	k_weapon_rule_choice_count = 5,
	k_rule_no_grenades = 1,
	k_rule_second_grenades_only = 2,
	_starting_primary = 0,
	_starting_secondary = 1,
	k_starting_weapon_count = 2
};

// Applies the variant's starting weapon setting to keep, remove or replace the scenario weapon.
// Zero, the setting _variant_map_weapon, keeps it, as does any unrecognized setting.
// Only random draws honor excluded_weapon and omit the last two list slots.
// A random draw retries missing or excluded weapons forever if no eligible weapon exists.
// @retail 0x19eda0
long __stdcall multiplayer_weapon_from_setting(long default_weapon, char setting, long excluded_weapon)
{
	long result = default_weapon;
	long globals_index = g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask;
	s_multiplayer_globals_data *runtime = ((s_multiplayer_globals *)g_tag_instances[globals_index].bytes)->data;
	switch (setting)
	{
	// Resolve the two settings that do not select a fixed list slot.
	case _starting_weapon_none:
		result = NONE;
		break;
	case _starting_weapon_random:
	{
		do
		{
			result = multiplayer_weapon_from_setting(default_weapon,
				(char)(random_index(&g_random_seeds->deterministic_seed, k_random_weapon_count) +
					(long)_starting_weapon_battle_rifle), excluded_weapon);
		} while (result == excluded_weapon && excluded_weapon != NONE || result == NONE);
		break;
	}

	// Each remaining setting selects one reference from the shared list.
	case _starting_weapon_battle_rifle:
		result = runtime->weapons[_listed_weapon_battle_rifle].tag_index;
		break;
	case _starting_weapon_pistol:
		result = runtime->weapons[_listed_weapon_pistol].tag_index;
		break;
	case _starting_weapon_for_slot_1:
		result = runtime->weapons[_listed_weapon_slot_1].tag_index;
		break;
	case _starting_weapon_plasma_pistol:
		result = runtime->weapons[_listed_weapon_plasma_pistol].tag_index;
		break;
	case _starting_weapon_for_slot_7:
		result = runtime->weapons[_listed_weapon_slot_7].tag_index;
		break;
	case _starting_weapon_rocket_launcher:
		result = runtime->weapons[_listed_weapon_rocket_launcher].tag_index;
		break;
	case _starting_weapon_shotgun:
		result = runtime->weapons[_listed_weapon_shotgun].tag_index;
		break;
	case _starting_weapon_sniper_rifle:
		result = runtime->weapons[_listed_weapon_sniper_rifle].tag_index;
		break;
	case _starting_weapon_brute:
		result = runtime->weapons[_listed_weapon_brute].tag_index;
		break;
	case _starting_weapon_needler:
		result = runtime->weapons[_listed_weapon_needler].tag_index;
		break;
	case _starting_weapon_rifle:
		result = runtime->weapons[_listed_weapon_rifle].tag_index;
		break;
	case _starting_weapon_for_slot_13:
		result = runtime->weapons[_listed_weapon_slot_13].tag_index;
		break;
	case _starting_weapon_for_slot_11:
		result = runtime->weapons[_listed_weapon_slot_11].tag_index;
		break;
	case _starting_weapon_for_slot_15:
		result = runtime->weapons[_listed_weapon_slot_15].tag_index;
		break;
	case _starting_weapon_sword:
		result = runtime->weapons[_listed_weapon_sword].tag_index;
		break;
	case _starting_weapon_for_slot_8:
		result = runtime->weapons[_listed_weapon_slot_8].tag_index;
		break;
	case _starting_weapon_for_slot_16:
		result = runtime->weapons[_listed_weapon_slot_16].tag_index;
		break;
	case _starting_weapon_for_slot_17:
		result = runtime->weapons[_listed_weapon_slot_17].tag_index;
		break;
	}
	return result;
}

/* An item in a collection. A collection is a tag that lists items with weights, for a random draw of one. */
struct s_weighted_choice
{
	real weight;
	byte unknown04[4];
	long tag_index;
	long model_variant;
};

CHECK_SIZE(s_weighted_choice, 0x10);
CHECK_OFFSET(s_weighted_choice, tag_index, 8);
CHECK_OFFSET(s_weighted_choice, model_variant, 0xc);

struct s_weighted_choice_block
{
	long count;
	s_weighted_choice *choices;
};
CHECK_SIZE(s_weighted_choice_block, 8);

// Returns the sum of the weights in a collection.
// @retail 0x19f130
real weighted_choices_total(s_weighted_choice_block *block)
{
	long count = block->count;
	s_weighted_choice *choices = block->choices;
	real total = 0.0f;

	for (long i = 0; i < count; i++)
		total = choices[i].weight + total;

	return total;
}

// Chooses an item by weight from a collection and optionally returns its model variant.
// An empty collection returns NONE. The draw uses the integer part of the total weight.
// A draw on a boundary belongs to the earlier choice.
// @retail 0x19f1a0
long weighted_choice_random(long tag_index, long *model_variant)
{
	s_weighted_choice_block *block = (s_weighted_choice_block *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	long count = block->count;
	s_weighted_choice *choices = block->choices;
	long result = NONE;
	real total = weighted_choices_total(block);

	if (count > 1)
	{
		real draw = (real)random_index(&g_random_seeds->deterministic_seed, (short)(long)total);

		for (long i = 0; i < count; i++)
		{
			s_weighted_choice *choice = &choices[i];

			draw -= choice->weight;
			if (draw <= 0.0f)
			{
				result = choice->tag_index;
				if (model_variant)
					*model_variant = choice->model_variant;
				break;
			}
		}
	}
	else if (count > 0)
	{
		result = choices[0].tag_index;
		if (model_variant)
			*model_variant = choices[0].model_variant;
	}

	return result;
}

/* Chooses a vehicle by weight from a collection. game_engine_create_map_item calls this version for vehicles.
   Its body stays identical to weighted_choice_random so the two share code as in the original. */
long weighted_vehicle_choice_random(long tag_index, long *model_variant)
{
	s_weighted_choice_block *block = (s_weighted_choice_block *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	long count = block->count;
	s_weighted_choice *choices = block->choices;
	long result = NONE;
	real total = weighted_choices_total(block);

	if (count > 1)
	{
		real draw = (real)random_index(&g_random_seeds->deterministic_seed, (short)(long)total);

		for (long i = 0; i < count; i++)
		{
			s_weighted_choice *choice = &choices[i];

			draw -= choice->weight;
			if (draw <= 0.0f)
			{
				result = choice->tag_index;
				if (model_variant)
					*model_variant = choice->model_variant;
				break;
			}
		}
	}
	else if (count > 0)
	{
		result = choices[0].tag_index;
		if (model_variant)
			*model_variant = choices[0].model_variant;
	}

	return result;
}

/* A collection that a rule draws one weapon from. A collection_index of NONE leaves the choice out. */
struct s_weapon_rule_choice
{
	long collection_index;
	long unknown04;
};

CHECK_SIZE(s_weapon_rule_choice, 8);

/* A scenario's rule for starting weapons: the game types it applies to, the collections it draws from and what
   happens to the grenades (k_rule_ in flags) */
struct s_weapon_rule
{
	byte flags;
	byte unknown01[3];
	short types[k_weapon_rule_type_count];
	byte unknown0c[0x40 - 0x0c];
	s_weapon_rule_choice choices[k_weapon_rule_choice_count];
	byte unknown68[0x9c - 0x68];
};

CHECK_SIZE(s_weapon_rule, 0x9c);
CHECK_OFFSET(s_weapon_rule, types, 4);
CHECK_OFFSET(s_weapon_rule, choices, 0x40);

// Gives a player's unit its starting weapons and adjusts the grenade counts. The first scenario rule for this
// game type replaces the unit's weapons with up to two distinct choices. The variant can override either slot.
// Without such a rule nothing changes. The caller applies grenade limits afterward.
// @retail 0x19ef40
void __stdcall unit_give_starting_weapons(long unit_index, long *first_grenades, long *second_grenades)
{
	s_loaded_scenario *scenario = g_scenario;

	// Use the first rule that includes the active game type.
	for (long i = 0; i < scenario->weapon_rule_count; i++)
	{
		s_weapon_rule *rule = &scenario->weapon_rules[i];
		long game_type = NONE;
		c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
		if (engine)
			game_type = engine->get_type();
		if (game_engine_type_list_find(game_type, (long)NUMBEROF(rule->types), rule->types) != NONE)
		{
			// Draw from successive collections until two different definitions turn up.
			unit_strip_weapons(unit_index);
			long weapons[k_starting_weapon_count];
			weapons[_starting_primary] = NONE;
			weapons[_starting_secondary] = NONE;
			for (long j = 0; j < (long)NUMBEROF(rule->choices); j++)
			{
				long collection_index = rule->choices[j].collection_index;
				if (collection_index != NONE)
				{
					long model_variant;
					long weapon_tag = weighted_choice_random(collection_index, &model_variant);
					if (weapon_tag != NONE)
					{
						if (weapons[_starting_primary] == NONE)
							weapons[_starting_primary] = weapon_tag;
						else if (weapon_tag != weapons[_starting_primary])
						{
							weapons[_starting_secondary] = weapon_tag;
							break;
						}
					}
				}
			}

			// A random primary comes last so the draw can exclude the secondary weapon.
			if (g_current_game->primary_starting_weapon_byte == _starting_weapon_random)
			{
				weapons[_starting_secondary] = multiplayer_weapon_from_setting(weapons[_starting_secondary],
					g_current_game->secondary_starting_weapon, NONE);
				weapons[_starting_primary] = multiplayer_weapon_from_setting(weapons[_starting_primary],
					g_current_game->primary_starting_weapon, weapons[_starting_secondary]);
			}
			else
			{
				weapons[_starting_primary] = multiplayer_weapon_from_setting(weapons[_starting_primary],
					g_current_game->primary_starting_weapon, NONE);
				weapons[_starting_secondary] = multiplayer_weapon_from_setting(weapons[_starting_secondary],
					g_current_game->secondary_starting_weapon, weapons[_starting_primary]);
			}

			// Starting equipment ignores the model variant in the collection. Discard duplicate weapons.
			for (long k = 0; k < (long)NUMBEROF(weapons); k++)
			{
				if (weapons[k] != NONE)
				{
					s_object_placement_data creation;
					object_placement_set_defaults(&creation, weapons[k], NONE, NULL);
					creation.model_variant_override = 0;
					long weapon_index = object_new_from_placement(&creation);
					if (weapon_index != NONE)
					{
						s_object_common_datum *weapon = OBJECT_DATUM_AT(weapon_index);
						if (!unit_has_weapon_definition(unit_index, weapon->definition_index))
							unit_give_weapon(unit_index, weapon_index, _give_weapon_best_immediate);
						else
							object_request_deletion(weapon_index);
					}
				}
			}

			// Apply the scenario grenade rules before the match limits each count.
			if (rule->flags & k_rule_no_grenades)
			{
				*first_grenades = 0;
				*second_grenades = 0;
			}
			if (rule->flags & k_rule_second_grenades_only)
			{
				*second_grenades += *first_grenades;
				*first_grenades = 0;
			}
			break;
		}
	}
}
