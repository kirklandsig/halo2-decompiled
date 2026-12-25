// @flags /O2 /arch:SSE /Gr
/* Puts a weapon like the player's own on an object, so that an object in a cutscene can carry the weapon that
   the player had. A script command calls it (hs_object_attach_player_weapon). */

#include "object_kinds.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "weapon_definition.h"
#include "object_datum.h"
#include "object_tag_definitions.h"
#include "object_placement_data.h"
#include "globals.h"
#include "unit_weapon_views.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "object_attachment.h"
#include "unit_object_type.h"
#include "player_lifecycle.h"
#include "local_player_lookup.h"

enum
{
	k_candidate_weapon_capacity = 4,
	k_weapon_rank_none = 0x7fffffff
};

struct s_object_pool_entry_view
{
	byte field_0[3];
	byte object_type;
	byte field_4[4];
	byte *instance;
};

struct s_object_flag_bits_view
{
	byte field_0[0x10a];
	word field_10a0 : 1;
	word field_10a1 : 1;
	word body_depleted : 1;
	word field_10a3 : 13;
};

__forceinline byte *object_pool_get_object(s_record_pool *objects, long object_index)
{
	return ((s_object_pool_entry_view *)objects->data)[object_index & 0xffff].instance;
}

struct s_player_controlled_unit
{
	byte unknown000[0x2c];
	long unit_index;
	byte unknown030[0x21c - 0x30];
};

__forceinline bool object_flag_bits_is_dead(s_object_flag_bits_view const *object)
{
	return TEST_FIELD_BIT(object->body_depleted);
}

/* The weapon tags to choose from. There is room for four, and nothing checks that limit. */
struct s_tag_candidates
{
	long count;
	long tags[k_candidate_weapon_capacity];
};

/* Attaches a new weapon by its marker. The first active local player with a living unit supplies
   candidates from the current, next and unused weapons. If none qualify, the two slots in the first
   starting profile supply candidates, then the object's own weapons if it is a biped. */
// @retail 0x13c250
void __stdcall object_attach_player_weapon(long object_index, long object_marker_name, long weapon_marker_name)
{
	s_tag_candidates candidates;
	byte placement[sizeof(s_object_placement_data)];
	if (object_index != NONE)
	{
		// Gather carried weapons from the first active local player with a living unit.
		candidates.count = 0;
		long local_player_index = players_first_active_local_player();
		for (; local_player_index != NONE; local_player_index = local_player_next_inline(local_player_index))
		{
			if (local_player_is_active(local_player_index))
			{
				long player_unit = ((s_player_controlled_unit *)g_player_records->data)[player_get_index(local_player_index) & 0xffff].unit_index;
				if (player_unit != NONE && !object_flag_bits_is_dead((s_object_flag_bits_view *)object_pool_get_object(g_object_headers, player_unit)))
				{
					long current_weapon = unit_get_current_weapon(player_unit);
					/* The unit is looked up twice here to match the original's code. */
					long next_weapon = unit_weapon_in_slot(unit_weapon_view_get(player_unit), unit_weapon_view_get(player_unit)->secondary_weapon_index);
					long unused_weapon = unit_find_unused_weapon(player_unit);
					if (current_weapon != NONE)
					{
						long slot_index = candidates.count++;
						candidates.tags[slot_index] = ((s_object_common_datum *)object_pool_get_object(g_object_headers, current_weapon))->definition_index;
					}
					if (next_weapon != NONE)
					{
						long slot_index = candidates.count++;
						candidates.tags[slot_index] = ((s_object_common_datum *)object_pool_get_object(g_object_headers, next_weapon))->definition_index;
					}
					if (unused_weapon != NONE)
					{
						long slot_index = candidates.count++;
						candidates.tags[slot_index] = ((s_object_common_datum *)object_pool_get_object(g_object_headers, unused_weapon))->definition_index;
					}
					break;
				}
			}
		}
		if (candidates.count == 0)
		{
			// Fall back to the weapons of the scenario's first starting profile.
			s_loaded_scenario *scenario = g_scenario;
			if (scenario->starting_profile_count > 0)
			{
				byte *starting_profile = scenario->starting_profiles;
				long profile_weapon_tag = *(long *)(starting_profile + 0x2c);
				if (profile_weapon_tag != NONE)
				{
					long slot_index = candidates.count++;
					candidates.tags[slot_index] = profile_weapon_tag;
				}
				profile_weapon_tag = *(long *)(starting_profile + 0x38);
				if (profile_weapon_tag != NONE)
				{
					long slot_index = candidates.count++;
					candidates.tags[slot_index] = profile_weapon_tag;
				}
			}
			// If still empty, fall back to the biped definition's own weapons.
			if (candidates.count == 0)
			{
				s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[object_index & 0xffff];
				if (header->type == _object_kind_biped)
				{
					s_unit_definition *definition = (s_unit_definition *)g_tag_instances[header->object->definition_index & 0xffff].bytes;
					long weapon_count = definition->unit.weapons.count;
					for (long entry_index = 0; entry_index < weapon_count; entry_index++)
					{
						long definition_weapon_tag = ((s_tag_reference *)definition->unit.weapons.address)[entry_index].tag_index;
						if (definition_weapon_tag != NONE)
						{
							long slot_index = candidates.count++;
							candidates.tags[slot_index] = definition_weapon_tag;
						}
					}
				}
			}
		}
		/* Rank candidates by animation_weapon_class: 0x5000720 wins at once, else the first with the lowest rank. */
		long chosen_tag = NONE;
		long best_tag = NONE;
		long best_rank = k_weapon_rank_none;
		for (long candidate_index = 0; candidate_index < candidates.count; candidate_index++)
		{
			long candidate_tag = candidates.tags[candidate_index];
			long rank;
			switch (((s_weapon_definition const *)g_tag_instances[candidate_tag & 0xffff].bytes)->animation_weapon_class)
			{
			case _animation_melee:
			case 0x5000722:
				rank = 2;
				break;
			case 0x6000721:
				rank = 1;
				break;
			case 0x700071e:
			case 0x700071f:
				rank = 3;
				break;
			case 0x5000720:
				chosen_tag = candidate_tag;
				goto choice_made;
			default:
				rank = 4;
				break;
			}
			if (best_tag == NONE || rank < best_rank)
			{
				best_rank = rank;
				best_tag = candidate_tag;
			}
		}
choice_made:
		if (chosen_tag == NONE)
		{
			chosen_tag = best_tag;
		}
		// Spawn the chosen weapon and attach it to the target object.
		if (chosen_tag != NONE)
		{
			object_placement_set_defaults(placement, chosen_tag, object_index, 0);
			long weapon_index = object_new_from_placement(placement);
			if (weapon_index != NONE)
			{
				object_attach_by_markers(object_index, object_marker_name, weapon_index, weapon_marker_name);
				object_change_scale(weapon_index, 1.0f, 0.0f);
			}
		}
	}
}
