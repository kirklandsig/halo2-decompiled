// @flags /O2 /Ob1 /Gr
/* Which actor has claimed which firing position, and the last four positions that each actor remembers. An
   actor claims one position at a time and a position has one owner. g_firing_position_owners finds the owner
   of a position, and claimed_firing_position in the actor is its position. */

#include "base_definitions.h"
#include <string.h>
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "firing_position_ownership.h"
#include "dynamic_firing_points.h"
#include "actor_movement_goals.h"
#include "fixed_hash_table.h"
#include "fixed_hash_table_layout.h"
#include "squad_management.h"
#include "scenario_squads.h"

enum
{
	_movement_goal_firing_position = 4,
	_movement_goal_direct_firing_position = 5,
	_movement_goal_perch = 6
};

#define k_firing_position_standing_flag 0x40
#define k_squad_area_default_flag 1
#define k_squad_area_search_flag 2
#define k_squad_area_preferred_flag 4

// Stop the previous owner if the caller supplies its index. Release the new claim if the requested movement goal fails.
// An empty reference makes the actor stay put without adding the old position to its history.
// @retail 0x2626b0
s_reference actor_adopt_firing_position(long actor_index, s_reference reference, long other_actor_index,
	byte *scratch, bool has_valid_search_path, bool set_movement_goal)
{
	s_actor_view *actor = actor_get(actor_index);

	if (REFERENCE_EQUAL(reference, g_firing_position_none))
	{
		actor_hold_position(actor_index);
		actor_claim_firing_position(actor_index, g_firing_position_none);
		return actor->claimed_firing_position;
	}

	if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) &&
		!REFERENCE_EQUAL(actor->claimed_firing_position, reference))
		actor_remember_firing_position(actor_index, actor->claimed_firing_position, true);

	// Stop and clear the supplied owner before attempting to start a new route.
	if (other_actor_index != NONE && record_pool_lookup(g_actors, other_actor_index))
	{
		actor_hold_position(other_actor_index);
		actor_claim_firing_position(other_actor_index, g_firing_position_none);
	}

	if (!REFERENCE_EQUAL(actor->claimed_firing_position, reference))
	{
		actor_claim_firing_position(actor_index, reference);
		actor->can_reuse_firing_position = !has_valid_search_path;
		actor->has_evaded = false;
	}

	// Perches take precedence over standing positions and direct flight.
	if (set_movement_goal)
	{
		s_firing_position_definition_view *definition = firing_position_resolve_reference(reference);
		bool started;

		if (definition)
		{
			if (definition->flags & k_firing_position_perch_flag)
				started = actor_set_firing_position_goal(actor_index, _movement_goal_perch, reference,
					has_valid_search_path ? scratch : NULL, false);
			else if (!(definition->flags & k_firing_position_standing_flag))
				started = actor_set_firing_position_goal(actor_index, _movement_goal_direct_firing_position, reference,
					has_valid_search_path ? scratch : NULL, true);
			else
				started = actor_set_firing_position_goal(actor_index, _movement_goal_firing_position, reference,
					has_valid_search_path ? scratch : NULL, false);

			if (started)
				return actor->claimed_firing_position;
		}

		actor_claim_firing_position(actor_index, g_firing_position_none);
	}

	return actor->claimed_firing_position;
}

// A new reference replaces the oldest of four entries. A repeat keeps its place and can only lose its mark.
// @retail 0x262800
void actor_remember_firing_position(long actor_index, s_reference reference, bool is_marked)
{
	if (!REFERENCE_EQUAL(reference, g_firing_position_none))
	{
		s_actor_view *actor = actor_get(actor_index);
		s_reference_entry *entries = actor->firing_position_history;
		bool not_found = true;
		long i = 0;

		do
		{
			if (REFERENCE_EQUAL(reference, entries[i].reference))
			{
				not_found = false;
				if (!is_marked)
					entries[i].is_marked = is_marked;
			}
			i++;
		}
		while (i < k_firing_position_history_count);

		if (not_found)
		{
			actor->position_history_index = (actor->position_history_index + 1) % k_firing_position_history_count;
			entries[actor->position_history_index].is_marked = is_marked;
			entries[actor->position_history_index].reference = reference;
		}
	}
}

// The high bit selects a dynamic set. Otherwise the reference names a zone and a position in that zone.
// @retail 0x262b40
s_firing_position_definition_view *firing_position_resolve_reference(s_reference reference)
{
	s_firing_position_definition_view *result = NULL;

	if (!REFERENCE_EQUAL(reference, g_firing_position_none))
	{
		word zone_index = reference.block_or_type;

		if (zone_index & k_dynamic_firing_position_flag)
		{
			result = dynamic_firing_points_get_entry(reference);
		}
		else
		{
			long index = reference.entry_index;
			s_candidate_block *zone = &g_scenario->candidate_zones[zone_index];
			if (index >= 0 && index < zone->count)
				result = (s_firing_position_definition_view *)&zone->positions[index];
		}
	}

	return result;
}

// @retail 0x262890
bool firing_position_is_in_history(long actor_index, s_reference reference)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	if (!REFERENCE_EQUAL(reference, g_firing_position_none))
	{
		for (short i = 0; i < k_firing_position_history_count; i++)
		{
			if (REFERENCE_EQUAL(reference, actor->firing_position_history[i].reference))
			{
				result = true;
				break;
			}
		}
	}
	return result;
}

// Each scenario area covers a consecutive run of positions in one zone. Dynamic positions have no such area.
// @retail 0x262640
bool firing_position_is_in_area(short zone_index, short area_index, s_reference reference)
{
	bool result = false;
	if (!(reference.block_or_type & k_dynamic_firing_position_flag) && zone_index != NONE &&
		area_index != NONE && zone_index == reference.block_or_type)
	{
		s_candidate_block *zone = &g_scenario->candidate_zones[(word)zone_index];
		s_candidate_range *area = &zone->ranges[area_index];
		result = reference.entry_index >= area->first && reference.entry_index < area->first + area->count;
	}
	return result;
}

// The table stores the four bytes of the reference as the key and copies the actor index as its data.
PRIVATE inline bool reference_table_find(hash_table *table, void *key, void *owner_index)
{
	hash_node *node = hash_table_lookup_node(table, key);
	if (node && NULL != owner_index)
	{
		memcpy(owner_index, node->data, table->data_size);
		return true;
	}
	return false;
}

// Returns the actor that has claimed the position, or NONE.
// @retail 0x262a30
inline long firing_position_lookup_claimant(s_reference reference)
{
	long result = NONE;
	reference_table_find((hash_table *)g_firing_position_owners, *(void **)&reference, &result);
	return result;
}

struct s_squad_iterator
{
	short squad_index;
	short current;
	short next;
	short palette_index;
	word flags;
	bool uses_vehicle_areas;
	bool unknown0b;
	bool ignores_vehicle_filter;
	byte unknown0d[3];
	s_scenario_order *definition;
};

// Tests the actor's squad areas. Even when default areas are excluded here, squad_begin_area_search restores them if
// the order has no preferred areas. Reading exclude_default_areas through a pointer matches the original's code.
// @retail 0x262590
bool squad_has_firing_position(long actor_index, s_reference reference, bool exclude_default_areas)
{
	bool const *exclude_default_areas_reference = &exclude_default_areas;
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	if (actor->squad_index != NONE)
	{
		short area_types = k_squad_area_preferred_flag;
		if (!*exclude_default_areas_reference)
			area_types = k_squad_area_preferred_flag | k_squad_area_default_flag;
		if (actor->uses_search_areas)
			area_types |= k_squad_area_search_flag;
		s_squad_iterator iterator;
		squad_begin_area_search(&iterator, (short)actor->squad_index, area_types, actor->vehicle_index != NONE);
		while (squad_find_next_area(&iterator) != NONE)
		{
			result = firing_position_is_in_area(iterator.palette_index, iterator.current, reference);
			if (result)
				break;
		}
	}
	return result;
}

PRIVATE inline void reference_table_replace(hash_table *table, void *key, void const *owner_index)
{
	hash_node *node = hash_table_lookup_node(table, key);
	if (node)
		memcpy(node->data, owner_index, table->data_size);
}

// The barrier keeps the order of a store and a load in actor_claim_firing_position. Written this way to match
// the original's code.
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Releases the actor's old position and records the new claim unless it is g_firing_position_none.
// Taking another actor's position clears its claim but leaves its goal alone. actor_adopt_firing_position
// stops that actor first if the caller supplies its index.
// @retail 0x2628f0
void __stdcall actor_claim_firing_position(long actor_index, s_reference reference)
{
	s_actor_view *actor = actor_get(actor_index);
	if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
		hash_table_remove((hash_table *)g_firing_position_owners, *(void **)&actor->claimed_firing_position);
	if (!REFERENCE_EQUAL(reference, g_firing_position_none))
	{
		long previous_owner = NONE;
		if (reference_table_find((hash_table *)g_firing_position_owners, *(void **)&reference, &previous_owner) &&
			previous_owner != NONE)
		{
			actor_get(previous_owner)->claimed_firing_position = g_firing_position_none;
			_ReadWriteBarrier();
			reference_table_replace((hash_table *)g_firing_position_owners, *(void **)&reference, &actor_index);
		}
		else
			hash_table_insert_copy((hash_table *)g_firing_position_owners, *(void **)&reference, &actor_index);
	}
	actor->claimed_firing_position = reference;
}
#pragma function(_ReadWriteBarrier)

// actor_select_tracked_props sorts these records when there are more props than tracking slots.
struct s_tracking_candidate
{
	long index;
	short priority;
};
CHECK_SIZE(s_tracking_candidate, 8);
CHECK_OFFSET(s_tracking_candidate, priority, 4);

// Higher priorities come first. Even a tie returns a nonzero result.
// @retail 0x2631f0 standard
int __cdecl prop_tracking_compare_priority(void const *first, void const *second)
{
	short first_priority = ((s_tracking_candidate const *)first)->priority;
	short second_priority = ((s_tracking_candidate const *)second)->priority;
	return first_priority < second_priority ? 1 : -1;
}
