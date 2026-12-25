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
#include "squad_management.h"

enum
{
	_movement_goal_firing_position = 4,
	_movement_goal_direct_firing_position = 5,
	_movement_goal_perch = 6
};

#define k_firing_position_perch_flag 0x20
#define k_firing_position_standing_flag 0x40
#define k_dynamic_firing_position_flag 0x8000
#define k_firing_position_history_count 4
#define k_squad_area_default_flag 1
#define k_squad_area_search_flag 2
#define k_squad_area_preferred_flag 4

/* Each area occupies a contiguous range of positions in its zone, starting at index first. */
struct s_reference_range_view
{
	byte unknown00[0x38];
	short first;
	short count;
	byte unknown3c[0x88 - 0x3c];
};

/* A zone of the scenario with its firing positions and its areas (ranges). */
struct s_firing_position_zone
{
	byte unknown00[0x28];
	long count;
	s_firing_position_definition_view *entries;
	byte unknown30[4];
	s_reference_range_view *ranges;
};

struct s_scenario_firing_zones
{
	byte unknown000[0x16c];
	s_firing_position_zone *blocks;
};

// Stops the supplied owner before claiming the position. With set_movement_goal the actor drops the claim if it
// cannot set a goal of type 6 for a perch, 4 for standing or 5 for flight. Passing g_firing_position_none
// makes the actor hold its place and release its claim without recording it in the history.
// @retail 0x2626b0
s_reference actor_adopt_firing_position(long actor_index, s_reference reference, long other_actor_index, byte *scratch, bool has_valid_search_path, bool set_movement_goal)
{
	s_actor_view *actor = actor_get(actor_index);

	if (REFERENCE_EQUAL(reference, g_firing_position_none))
	{
		actor_hold_position(actor_index);
		actor_claim_firing_position(actor_index, g_firing_position_none);
		return actor->claimed_firing_position;
	}

	if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) && !REFERENCE_EQUAL(actor->claimed_firing_position, reference))
		actor_remember_firing_position(actor_index, actor->claimed_firing_position, true);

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

	if (set_movement_goal)
	{
		s_firing_position_definition_view *definition = firing_position_resolve_reference(reference);
		bool started;

		if (definition)
		{
			if (definition->flags & k_firing_position_perch_flag)
				started = actor_set_firing_position_goal(actor_index, _movement_goal_perch, reference, has_valid_search_path ? scratch : NULL, false);
			else if (!(definition->flags & k_firing_position_standing_flag))
				started = actor_set_firing_position_goal(actor_index, _movement_goal_direct_firing_position, reference, has_valid_search_path ? scratch : NULL, true);
			else
				started = actor_set_firing_position_goal(actor_index, _movement_goal_firing_position, reference, has_valid_search_path ? scratch : NULL, false);

			if (started)
				return actor->claimed_firing_position;
		}

		actor_claim_firing_position(actor_index, g_firing_position_none);
	}

	return actor->claimed_firing_position;
}

// Replaces the oldest of four entries. An existing mark can be cleared, but never set again in place.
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

// Finds the position that a reference stands for, or NULL. With bit 0x8000 of block_or_type it is one of a
// dynamic set, else block_or_type is the zone and entry_index the position in it.
// @retail 0x262b40
s_firing_position_definition_view *firing_position_resolve_reference(s_reference reference)
{
	s_firing_position_definition_view *result = NULL;

	if (!REFERENCE_EQUAL(reference, g_firing_position_none))
	{
		word block_index = reference.block_or_type;

		if (block_index & k_dynamic_firing_position_flag)
		{
			result = dynamic_firing_points_get_entry(reference);
		}
		else
		{
			long index = reference.entry_index;
			s_firing_position_zone *block = &((s_scenario_firing_zones *)g_scenario)->blocks[block_index];
			if (index >= 0 && index < block->count)
				result = &block->entries[index];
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

// Tells whether a position belongs to an area (range_index) of a zone (block_index). One of a dynamic set
// never does.
// @retail 0x262640
bool firing_position_is_in_area(short block_index, short range_index, s_reference reference)
{
	bool result = false;
	if (!(reference.block_or_type & k_dynamic_firing_position_flag) && block_index != NONE && range_index != NONE && block_index == reference.block_or_type)
	{
		s_firing_position_zone *block = &((s_scenario_firing_zones *)g_scenario)->blocks[(word)block_index];
		s_reference_range_view *range = &block->ranges[range_index];
		result = reference.entry_index >= range->first && reference.entry_index < range->first + range->count;
	}
	return result;
}

struct hash_node
{
	void *key;
	dword hash;
	hash_node *next;
	byte data[1];
};

struct hash_table
{
	byte unknown00[0x20];
	dword bucket_count;
	long maximum_count;
	long data_size;
	dword (__stdcall *hash_proc)(const void *key);
	bool (__stdcall *compare_proc)(const void *key_a, const void *key_b);
	c_data_allocator *allocator;
	hash_node *free_list;
	hash_node *buckets[1];
};

PRIVATE inline bool reference_table_find(hash_table *table, void *key, void *data)
{
	hash_node *node = hash_table_lookup_node(table, key);
	if (node && NULL != data)
	{
		memcpy(data, node->data, table->data_size);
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
	bool flag_a;
	bool flag_b;
	bool flag_c;
	byte unknown0d[3];
	void *definition;
};

// Tests whether the position belongs to one of the actor's squad areas. Reading exclude_default_areas
// through a pointer matches the original's code.
// @retail 0x262590
bool squad_has_firing_position(long actor_index, s_reference reference, bool exclude_default_areas)
{
	bool const *exclude_default_areas_reference = &exclude_default_areas;
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	if (actor->squad_index != NONE)
	{
		short flags = k_squad_area_preferred_flag;
		if (!*exclude_default_areas_reference)
			flags = k_squad_area_preferred_flag | k_squad_area_default_flag;
		if (actor->uses_search_areas)
			flags |= k_squad_area_search_flag;
		s_squad_iterator iterator;
		squad_begin_area_search(&iterator, (short)actor->squad_index, flags, actor->vehicle_index != NONE);
		while (squad_find_next_area(&iterator) != NONE)
		{
			result = firing_position_is_in_area(iterator.palette_index, iterator.current, reference);
			if (result)
				break;
		}
	}
	return result;
}

PRIVATE inline void reference_table_replace(hash_table *table, void *key, void const *data)
{
	hash_node *node = hash_table_lookup_node(table, key);
	if (node)
		memcpy(node->data, data, table->data_size);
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
		long previous = NONE;
		if (reference_table_find((hash_table *)g_firing_position_owners, *(void **)&reference, &previous) && previous != NONE)
		{
			actor_get(previous)->claimed_firing_position = g_firing_position_none;
			_ReadWriteBarrier();
			reference_table_replace((hash_table *)g_firing_position_owners, *(void **)&reference, &actor_index);
		}
		else
			hash_table_insert_copy((hash_table *)g_firing_position_owners, *(void **)&reference, &actor_index);
	}
	actor->claimed_firing_position = reference;
}
#pragma function(_ReadWriteBarrier)

// The order in which prop_tracking_and_hazards.cpp sorts the props that an actor could track: by falling
// priority. It never reports two as equal.
// @retail 0x2631f0 standard
int __cdecl prop_tracking_compare_priority(void const *first, void const *second)
{
	short first_priority = *(short const *)((byte const *)first + 4);
	short second_priority = *(short const *)((byte const *)second + 4);
	return first_priority < second_priority ? 1 : -1;
}
