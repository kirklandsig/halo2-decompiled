// @flags /O2 /arch:SSE /Gr
/* Puts a weapon like the player's own on an object, so that an object in a cutscene can carry the weapon that
   the player had. A script command calls it (hs_object_attach_player_weapon). */

#include <limits.h>
#include "object_kinds.h"
#include "object_tag_definitions.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "weapon_definition.h"
#include "object_datum.h"
#include "globals.h"
#include "player_datum.h"
#include "object_placement_data.h"
#include "unit_weapon_views.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "object_attachment.h"
#include "unit_object_type.h"
#include "player_lifecycle.h"
#include "local_player_lookup.h"
#include "port_differences.h"

// Returns the object whose header the index selects in the pool. The slot must be in use.
__forceinline s_object_common_datum *object_pool_get_object(s_record_pool *objects, long object_index)
{
	return ((s_object_header_datum *)objects->data)[object_index & k_object_pool_index_mask].object;
}

// Returns true if the object is dead, that is, if its body has no vitality left.
__forceinline bool object_is_dead(s_object_common_datum const *object)
{
	return TEST_FIELD_BIT(object->body_depleted);
}

/* The kinds of weapon (s_weapon_definition::animation_weapon_class) by the rank in which they are chosen. One of the
   best kind is taken at once. A kind that is not listed comes last. The values are string handles
   (string_handles.h). The source has no text for them, so these names give only the rank. */
enum
{
	_weapon_class_best = 0x5000720,
	_weapon_class_rank_1 = 0x6000721,
	_weapon_class_rank_2 = 0x5000722, /* _animation_melee has this rank too */
	_weapon_class_rank_3 = 0x700071e,
	_weapon_class_rank_3_too = 0x700071f
};

/* The weapon tags to choose from. There is room for four. On the console nothing checks that limit. In
   the PC version the list of a biped's weapons ends at the fourth. */
enum { k_cutscene_weapon_candidate_count = 4 };
struct s_tag_candidates
{
	long count;
	long tags[k_cutscene_weapon_candidate_count];
};

/* Creates a weapon like one of the player's and attaches it to the object, marker to marker. It lists the
   weapons to choose from and takes the one with the best class (the enum above), or the first in a tie.
   The first active local player with a living unit supplies the weapons in both hands and the first
   weapon held in neither. An empty list falls back to the first starting profile, then to the object's
   own weapon list if it is a biped. Does nothing if the object is NONE or no weapon is found. */
// @retail 0x13c250
void __stdcall object_attach_player_weapon(long object_index, long object_marker_name, long weapon_marker_name)
{
	s_tag_candidates candidates;
	byte placement[sizeof(s_object_placement_data)];
	if (object_index != NONE)
	{
		// Stop at the first living local unit, even if its inventory is empty.
		candidates.count = 0;
		long local_player_index = first_user_with_a_player();
		for (; local_player_index != NONE; local_player_index = local_player_next_inline(local_player_index))
		{
			if (local_player_is_active(local_player_index))
			{
				long player_unit = PLAYER_DATUM_AT(player_get_index(local_player_index))->unit_index;
				if (player_unit != NONE && !object_is_dead(object_pool_get_object(g_object_headers, player_unit)))
				{
					long current_weapon = unit_get_current_weapon(player_unit);
					/* The unit is looked up twice here to match the original's code. */
					long offhand_weapon = unit_weapon_in_slot(unit_weapon_view_get(player_unit),
						unit_weapon_view_get(player_unit)->secondary_weapon_index);
					long unused_weapon = unit_find_unused_weapon(player_unit);
					if (current_weapon != NONE)
					{
						long position = candidates.count++;
						candidates.tags[position] = object_pool_get_object(g_object_headers, current_weapon)->definition_index;
					}
					if (offhand_weapon != NONE)
					{
						long position = candidates.count++;
						candidates.tags[position] = object_pool_get_object(g_object_headers, offhand_weapon)->definition_index;
					}
					if (unused_weapon != NONE)
					{
						long position = candidates.count++;
						candidates.tags[position] = object_pool_get_object(g_object_headers, unused_weapon)->definition_index;
					}
					break;
				}
			}
		}

		// Fall back to the first starting profile on the map.
		if (candidates.count == 0)
		{
			s_loaded_scenario *scenario = g_scenario;
			if (scenario->starting_profile_count > 0)
			{
				// The scenario stores the profiles as a byte array.
				s_unit_starting_profile const *starting_profile =
					(s_unit_starting_profile const *)scenario->starting_profiles;
				long profile_weapon_tag = starting_profile->weapons[0].tag_index;
				if (profile_weapon_tag != NONE)
				{
					long position = candidates.count++;
					candidates.tags[position] = profile_weapon_tag;
				}
				profile_weapon_tag = starting_profile->weapons[1].tag_index;
				if (profile_weapon_tag != NONE)
				{
					long position = candidates.count++;
					candidates.tags[position] = profile_weapon_tag;
				}
			}

			// A biped can also supply weapons from its own tag.
			if (candidates.count == 0)
			{
				s_object_header_datum *header =
					&((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
				if (header->type == _object_kind_biped)
				{
					s_unit_definition const *definition =
						(s_unit_definition const *)g_tag_instances[header->object->definition_index & k_tag_index_mask].bytes;
					long weapon_count = definition->unit.weapons.count;
					for (long entry_index = 0; entry_index < weapon_count; entry_index++)
					{
						// Each entry in the tag block is a weapon reference.
						long definition_weapon_tag = ((s_tag_reference const *)definition->unit.weapons.address)[entry_index].tag_index;
						if (definition_weapon_tag != NONE)
						{
							PORT_BREAK_WITH_NOTE_IF(candidates.count == NUMBEROF(candidates.tags),
								"this level has a character with more than 4 weapons: a cutscene takes no other");
							long position = candidates.count++;
							candidates.tags[position] = definition_weapon_tag;
						}
					}
				}
			}
		}

		// Keep the first weapon in a tie. The best class ends the search immediately.
		long chosen_tag = NONE;
		long best_tag = NONE;
		long best_rank = LONG_MAX;
		for (long index = 0; index < candidates.count; index++)
		{
			long candidate_tag = candidates.tags[index];
			long rank;
			switch (((s_weapon_definition const *)g_tag_instances[candidate_tag & k_tag_index_mask].bytes)->animation_weapon_class)
			{
			case _animation_melee:
			case _weapon_class_rank_2:
				rank = 2;
				break;
			case _weapon_class_rank_1:
				rank = 1;
				break;
			case _weapon_class_rank_3:
			case _weapon_class_rank_3_too:
				rank = 3;
				break;
			case _weapon_class_best:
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

		// Attach a fresh instance so the player keeps the original.
		if (chosen_tag == NONE)
			chosen_tag = best_tag;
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
