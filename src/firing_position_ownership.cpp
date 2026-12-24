// @flags /O2 /Ob1 /Gr
/* FIRING_POSITION_OWNERSHIP.CPP: the reference an actor follows (actor +0x418) and the
   history of the references it gave up (actor +0x3fe, +0x400) */

#include "base_definitions.h"
#include <string.h>
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "firing_position_ownership.h"

/* the blocks of g_scenario (the scenario) at +0x16c (0x38 bytes each) that
   firing_position_resolve_reference looks references up in */
struct s_reference_range_view
{
	byte unknown00[0x38];
	short first;
	short count;
	byte unknown3c[0x88 - 0x3c];
};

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

s_firing_position_definition_view *__stdcall dynamic_firing_points_get_entry(s_reference reference);
bool __stdcall actor_hold_position(long actor_index);
bool __stdcall actor_set_firing_position_goal(long actor_index, short type, s_reference reference, byte *scratch, bool unknown2);
void __stdcall actor_claim_firing_position(long actor_index, s_reference reference);

// Assigns the firing position to the actor, stops any previous owner and optionally starts moving there.
// @retail 0x2626b0
s_reference actor_adopt_firing_position(long actor_index, s_reference reference, long other_actor_index, byte *scratch, bool unknown2, bool unknown3)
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
		actor->can_reuse_firing_position = !unknown2;
		actor->unknown3f1 = false;
	}

	if (unknown3)
	{
		s_firing_position_definition_view *result = firing_position_resolve_reference(reference);
		bool started;

		if (result)
		{
			if (result->flags & 0x20)
				started = actor_set_firing_position_goal(actor_index, 6, reference, unknown2 ? scratch : NULL, false);
			else if (!(result->flags & 0x40))
				started = actor_set_firing_position_goal(actor_index, 5, reference, unknown2 ? scratch : NULL, true);
			else
				started = actor_set_firing_position_goal(actor_index, 4, reference, unknown2 ? scratch : NULL, false);

			if (started)
				return actor->claimed_firing_position;
		}

		actor_claim_firing_position(actor_index, g_firing_position_none);
	}

	return actor->claimed_firing_position;
}

// Records a firing position in the four most recent entries for this actor without adding duplicates.
// @retail 0x262800
void actor_remember_firing_position(long actor_index, s_reference reference, bool unknown)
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
				if (!unknown)
					entries[i].unknown0 = unknown;
			}
			i++;
		}
		while (i < 4);

		if (not_found)
		{
			actor->position_history_index = (actor->position_history_index + 1) % 4;
			entries[actor->position_history_index].unknown0 = unknown;
			entries[actor->position_history_index].reference = reference;
		}
	}
}

// Looks up a firing position in its scenario zone or dynamic point list and returns null on failure.
// @retail 0x262b40
s_firing_position_definition_view *firing_position_resolve_reference(s_reference reference)
{
	s_firing_position_definition_view *result = NULL;

	if (!REFERENCE_EQUAL(reference, g_firing_position_none))
	{
		word block_index = reference.block_or_type;

		if (block_index & 0x8000)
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


// Checks whether the given firing position appears in the four entries the actor remembers.
// @retail 0x262890
bool firing_position_is_in_history(long actor_index, s_reference reference)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	if (!REFERENCE_EQUAL(reference, g_firing_position_none))
	{
		for (short i = 0; i < 4; i++)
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

// Checks whether a static firing position belongs to the specified zone and area.
// @retail 0x262640
bool firing_position_is_in_area(short block_index, short range_index, s_reference reference)
{
	bool result = false;
	if (!(reference.block_or_type & 0x8000) && block_index != NONE && range_index != NONE && block_index == reference.block_or_type)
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

hash_node *hash_table_lookup_node(hash_table *table, void *key);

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

// Returns the index of the actor that owns the firing position or none if it is unclaimed.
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

void squad_begin_area_search(s_squad_iterator *iterator, short squad_index, short flags, short mode);
short squad_find_next_area(s_squad_iterator *iterator);

// Checks whether the firing position lies in any squad area currently available to the actor.
// @retail 0x262590
bool squad_has_firing_position(long actor_index, s_reference reference, bool unknown)
{
	bool const *unknown_reference = &unknown;
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	if (actor->squad_index != NONE)
	{
		short flags = 4;
		if (!*unknown_reference)
			flags = 5;
		if (actor->uses_search_areas)
			flags |= 2;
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

bool hash_table_remove(hash_table *table, void *key);
bool hash_table_insert_copy(hash_table *table, void *key, void const *data);

PRIVATE inline void reference_table_replace(hash_table *table, void *key, void const *data)
{
	hash_node *node = hash_table_lookup_node(table, key);
	if (node)
		memcpy(node->data, data, table->data_size);
}

// An actor takes over a reference: the reference leaves the actor's old one in the owner table, and a
// previous owner of the new one gives it up. Retail clears the previous owner's reference (0x2629a4) before it
// reloads the table global for the replace (0x2629ab); the barrier after that store keeps the reload below it, as
// retail has it. Without it the score was 5: the same instructions, the reload and the push hoisted above the store
// (the forms tried then: a local actor or s_reference pointer 5, the store as a long 5, the cleared value copied to a
// local 23, reference_table_replace loading the global itself 111, the replace written out 35).
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Releases the old position, clears any displaced owner and records the new claim or no position.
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
			/* retail stores the cleared reference before the table global is reloaded */
			_ReadWriteBarrier();
			reference_table_replace((hash_table *)g_firing_position_owners, *(void **)&reference, &actor_index);
		}
		else
			hash_table_insert_copy((hash_table *)g_firing_position_owners, *(void **)&reference, &actor_index);
	}
	actor->claimed_firing_position = reference;
}
#pragma function(_ReadWriteBarrier)


// The comparison is passed to the C runtime sorting routine.
// @retail 0x2631f0 standard
int __cdecl prop_tracking_compare_priority(void const *first, void const *second)
{
    short first_value = *(short const *)((byte const *)first + 4);
    short second_value = *(short const *)((byte const *)second + 4);
    return first_value < second_value ? 1 : -1;
}
