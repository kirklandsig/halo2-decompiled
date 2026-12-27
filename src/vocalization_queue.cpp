// @flags /O2 /Ob1 /Gr
// Holds the queues of lines that units are waiting to say. The player's side and the other side each
// schedule their own speakers and share one pool of records.

#include "object_kinds.h"
#include "vocalization_records.h"
#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "crc.h"
#include "game_state_memory.h"
#include "vocalization_queue.h"
#include "vocalization_selection.h"
#include "record_pool.h"
#include "object_datum.h"
#include "unit_record.h"
#include "ai_team_sides.h"

enum { k_vocalization_record_limit = 15 };

s_vocalization_queue *g_vocalization_queues;

// Allocates the two queues and the pool of 15 records in the game state, which is saved with the game.
// @retail 0x20b930
void vocalization_queues_initialize(void)
{
	long queue_bytes = k_ai_side_count * sizeof(s_vocalization_queue);
	byte *memory = (byte *)g_game_state_globals.base_address + g_game_state_globals.cpu_allocation_size;
	g_game_state_globals.cpu_allocation_size += queue_bytes;
	crc32_add_bytes(&g_game_state_globals.allocation_size_checksum, &queue_bytes, sizeof(queue_bytes));
	g_vocalization_queues = (s_vocalization_queue *)memory;
	g_vocalization_records = data_new_inlined("vocalization records", k_vocalization_record_limit,
		sizeof(s_vocalization_record), 0, g_game_state_allocator);
}

// Empties both queues and frees all records for a new map.
// @retail 0x20b9b0
void vocalization_queues_initialize_for_map(void)
{
	memset(g_vocalization_queues, 0, k_ai_side_count * sizeof(s_vocalization_queue));
	g_vocalization_records->valid = true;
	record_pool_release_all(g_vocalization_records);
	long side = 0;
	do
	{
		g_vocalization_queues[side].first = NONE;
		g_vocalization_queues[side].count = 0;
		g_vocalization_queues[side].filter_object_index = NONE;
		side++;
	}
	while (side < k_ai_side_count);
}

// Returns true if it finds the record in the queue and unlinks it. Does not free the record.
// @retail 0x20f8b0
bool vocalization_queue_unlink(s_vocalization_queue *queue, long node_index)
{
	bool result = false;
	long *link = &queue->first;
	while (*link != NONE)
	{
		long current = *link;
		s_vocalization_record *node = vocalization_record_get(current);
		if (current == node_index)
		{
			*link = node->next;
			queue->count--;
			result = true;
			break;
		}
		link = &node->next;
	}
	return result;
}

// Frees the record and clears the speaker's reference if it still points to that record.
// The separate declaration controls inlining at the calls before the definition.
PRIVATE __forceinline void release_audio_queue_node(long node_index);

// Frees the line's record and clears the speaker's reference to it if it still points to this record.
// @retail 0x20f910
void vocalization_record_release(long node_index)
{
	release_audio_queue_node(node_index);
}

// Frees all lines of a queue. The side keeps its cooldowns and its filter.
// @retail 0x210130
void vocalization_queue_clear(short queue_index)
{
	// The queue's address is worked out in bytes, so that the compiler has it before the walk.
	s_vocalization_queue *queue =
		(s_vocalization_queue *)((byte *)g_vocalization_queues + queue_index * sizeof(s_vocalization_queue));
	for (long index = queue->first; index != NONE; )
	{
		s_vocalization_record *node = vocalization_record_get(index);
		node->marked_for_release = true;
		index = node->next;
	}
	vocalization_queue_release_marked(queue);
}

// Removes and frees the record if it is in the queue for the supplied unit's side, even if another unit
// speaks the line.
// @retail 0x20fd50
void vocalization_queue_remove_record(long object_index, long node_index)
{
	if (node_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)OBJECT_DATUM_AT(object_index);
		long team = unit->team;
		long queue_index = (short)ai_team_get_side(team);
		if (vocalization_queue_unlink(&g_vocalization_queues[queue_index], node_index))
			vocalization_record_release(node_index);
	}
}

// Clears both queues when a player's unit dies. During a revert, subsequent queue insertions also require the dead
// unit to be the speaker or the subject.
// @retail 0x210180
void __stdcall vocalization_on_player_death(long unit_index)
{
	bool filter_for_dead_unit = g_current_game->is_reverting;
	for (short side = 0; side < k_ai_side_count; side++)
	{
		vocalization_queue_clear(side);
		if (filter_for_dead_unit)
			g_vocalization_queues[side].filter_object_index = unit_index;
	}
}

// Marks this line for release, then marks each later reply in this queue whose parent is marked. This also catches
// replies to other lines already marked for release.
// @retail 0x20fda0
void vocalization_mark_chain_for_release(long node_index)
{
	s_vocalization_record *node = vocalization_record_get(node_index);
	long index = node->next;
	node->marked_for_release = true;
	while (index != NONE)
	{
		node = vocalization_record_get(index);
		s_vocalization_record *parent = (s_vocalization_record *)datum_get_inlined(g_vocalization_records, node->parent);
		if (parent && parent->marked_for_release)
			node->marked_for_release = true;
		index = node->next;
	}
}

// Frees the line's record in every case. Clears the speaker's reference only if it still points to this line.
PRIVATE __forceinline void release_audio_queue_node(long node_index)
{
	s_record_pool *pool = g_vocalization_records;
	s_vocalization_record *node = vocalization_record_get(node_index);
	// Volatile keeps the speaker lookup before the pool release.
	long object_index = ((s_vocalization_record volatile *)node)->object_index;
	if (object_index != NONE)
	{
		s_unit_record *speaker = (s_unit_record *)OBJECT_DATUM_AT(object_index);
		s_unit_dialogue_state *dialogue = (s_unit_dialogue_state *)((byte *)speaker + speaker->dialogue_offset);
		if (dialogue->request.record_index == node_index)
			dialogue->request.record_index = NONE;
	}
	record_pool_release(pool, node_index);
}

// Removes all lines of a unit from the queue of its side.
// @retail 0x20ff50
void vocalization_queue_remove_speaker(long object_index)
{
	// Taking the address keeps the object index on the stack during the walk.
	long const *object_reference = &object_index;
	s_unit_record *speaker = (s_unit_record *)OBJECT_DATUM_AT(*object_reference);
	long team = speaker->team;
	short queue_index = ai_team_get_side(team);
	s_vocalization_queue *queue = &g_vocalization_queues[queue_index];
	for (long index = queue->first; index != NONE; )
	{
		s_vocalization_record *node = vocalization_record_get(index);
		long next = node->next;
		if (node->object_index == *object_reference && vocalization_queue_unlink(queue, index))
			release_audio_queue_node(index);
		index = next;
	}
}

// Removes lines from both queues when the deleted object was their speaker or subject.
// Only units, projectiles and creatures trigger this search.
// @retail 0x210020
void vocalization_on_object_deleted(long object_index)
{
	// Both queue walks read the deleted object's index through a pointer to match the original's code.
	long const *object_reference = &object_index;
	s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[*object_reference & k_object_pool_index_mask];
	if ((1 << header->type) & (k_object_unit_mask | k_object_projectile_flag | k_object_creature_flag))
	{
		long side = 0;
		do
		{
			s_vocalization_queue *queue = &g_vocalization_queues[side];
			for (long index = queue->first; index != NONE; )
			{
				s_vocalization_record *node = vocalization_record_get(index);
				long next = node->next;
				if ((node->object_index == *object_reference || node->context.target_index == *object_reference) &&
					vocalization_queue_unlink(queue, index))
					release_audio_queue_node(index);
				index = next;
			}
			side++;
		}
		while (side < k_ai_side_count);
	}
}
