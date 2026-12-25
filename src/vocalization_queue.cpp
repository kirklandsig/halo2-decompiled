// @flags /O2 /Ob1 /Gr
/* The queues in which the lines that units are about to say wait for their time. There are two, one for the
   side of the player and one for all other teams (ai_team_get_side), and they share one pool of records. */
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

/* a unit, with the offset of its dialogue state */
struct s_audio_linked_object
{
	byte unknown000[0x138];
	short team;
	byte unknown13a[0x342 - 0x13a];
	short link_offset;
};

struct s_audio_linked_header
{
	byte unknown00[8];
	s_audio_linked_object *object;
};

long __declspec(noinline) ai_team_get_side(short team);
s_vocalization_queue *g_vocalization_queues;

// Allocates the two queues and the pool of 15 records in the game state, which is saved with the game.
// @retail 0x20b930
void vocalization_queues_initialize(void)
{
	long size = 2 * sizeof(s_vocalization_queue);
	byte *memory = (byte *)game_state_globals.base_address + game_state_globals.cpu_allocation_size;
	game_state_globals.cpu_allocation_size += size;
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &size, sizeof(size));
	g_vocalization_queues = (s_vocalization_queue *)memory;
	g_vocalization_records = data_new_inlined("vocalization records", 15, sizeof(s_vocalization_record), 0, g_game_state_allocator);
}

PRIVATE __forceinline s_vocalization_record *vocalization_record_get(long index)
{
	return (s_vocalization_record *)(g_vocalization_records->data + (index & 0xffff) * sizeof(s_vocalization_record));
}

// Empties both queues and frees all records for a new map.
// @retail 0x20b9b0
void vocalization_queues_initialize_for_map(void)
{
	memset(g_vocalization_queues, 0, 2 * sizeof(s_vocalization_queue));
	g_vocalization_records->valid = true;
	record_pool_release_all(g_vocalization_records);
	long i = 0;
	do
	{
		g_vocalization_queues[i].first = NONE;
		g_vocalization_queues[i].count = 0;
		g_vocalization_queues[i].filter_object_index = NONE;
		i++;
	}
	while (i < 2);
}

// Takes a record out of a queue without freeing it. Returns whether it was there.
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

// Frees a record. A speaker whose dialogue state still names it forgets it.
// @retail 0x20f910
void vocalization_record_release(long node_index)
{
	s_record_pool *pool = g_vocalization_records;
	s_vocalization_record *node = vocalization_record_get(node_index);
	// Read as volatile to match the original's code.
	long object_index = ((s_vocalization_record volatile *)node)->object_index;
	if (object_index != NONE)
	{
		s_audio_linked_object *object = ((s_audio_linked_header *)g_object_headers->data)[object_index & 0xffff].object;
		s_unit_dialogue_state *link = (s_unit_dialogue_state *)((byte *)object + object->link_offset);
		if (link->request.record_index == node_index)
			link->request.record_index = NONE;
	}
	record_pool_release(pool, node_index);
}

// @retail 0x210130
void vocalization_queue_clear(short queue_index)
{
	s_vocalization_queue *queue = (s_vocalization_queue *)((byte *)g_vocalization_queues + queue_index * sizeof(s_vocalization_queue));
	for (long index = queue->first; index != NONE; )
	{
		s_vocalization_record *node = vocalization_record_get(index);
		node->marked_for_release = true;
		index = node->next;
	}
	vocalization_queue_release_marked(queue);
}

// Removes the record of a line from the queue of its speaker's side and frees it.
// @retail 0x20fd50
void vocalization_queue_remove_record(long object_index, long node_index)
{
	if (node_index != NONE)
	{
		s_audio_linked_object *object = ((s_audio_linked_header *)g_object_headers->data)[object_index & 0xffff].object;
		long team = object->team;
		long queue_index = (short)ai_team_get_side(team);
		if (vocalization_queue_unlink(&g_vocalization_queues[queue_index], node_index))
			vocalization_record_release(node_index);
	}
}

// Clears both queues when a player's unit (value) dies. If the game is going back to its last checkpoint,
// only lines by this unit or meant for it are let in from then on.
// @retail 0x210180
void __stdcall vocalization_on_player_death(long unit_index)
{
	bool update = g_current_game->is_reverting;
	for (short i = 0; i < 2; i++)
	{
		vocalization_queue_clear(i);
		if (update)
			g_vocalization_queues[i].filter_object_index = unit_index;
	}
}

// Marks this line for release, then marks each later reply whose parent is marked. This also catches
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

/* the same as vocalization_record_release, which the original has in line in the two functions below */
PRIVATE __forceinline void release_audio_queue_node(long node_index)
{
	s_record_pool *pool = g_vocalization_records;
	s_vocalization_record *node = vocalization_record_get(node_index);
	long object_index = ((s_vocalization_record volatile *)node)->object_index;
	if (object_index != NONE)
	{
		s_audio_linked_object *object = ((s_audio_linked_header *)g_object_headers->data)[object_index & 0xffff].object;
		s_unit_dialogue_state *link = (s_unit_dialogue_state *)((byte *)object + object->link_offset);
		if (link->request.record_index == node_index)
			link->request.record_index = NONE;
	}
	record_pool_release(pool, node_index);
}

// Removes all lines of a unit from the queue of its side.
// @retail 0x20ff50
void vocalization_queue_remove_speaker(long object_index)
{
	// The index is read through a pointer to match the original's code, here and in the next function.
	long const *object_reference = &object_index;
	s_audio_linked_object *object = ((s_audio_linked_header *)g_object_headers->data)[*object_reference & 0xffff].object;
	long team = object->team;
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

// Removes the lines from both queues that a deleted object was to say or that were meant for it. Only bipeds,
// vehicles, projectiles and creatures are looked up (types 0, 1, 5 and 12).
// @retail 0x210020
void vocalization_on_object_deleted(long object_index)
{
	long const *object_reference = &object_index;
	byte *header = g_object_headers->data + (*object_reference & 0xffff) * 12;
	if ((1 << header[3]) & (k_object_unit_mask | k_object_projectile_flag | k_object_creature_flag))
	{
		long i = 0;
		do
		{
			s_vocalization_queue *queue = &g_vocalization_queues[i];
			for (long index = queue->first; index != NONE; )
			{
				s_vocalization_record *node = vocalization_record_get(index);
				long next = node->next;
				if ((node->object_index == *object_reference || node->context.target_index == *object_reference) &&
					vocalization_queue_unlink(queue, index))
					release_audio_queue_node(index);
				index = next;
			}
			i++;
		} while (i < 2);
	}
}
