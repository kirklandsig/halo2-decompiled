#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "crc.h"
#include "game_state_memory.h"

// @flags /O2 /Ob1 /Gr

struct s_audio_queue_node
{
	byte unknown00[4];
	long object_index;
	byte unknown08[0x44 - 8];
	long parent;
	bool release;
	byte unknown49[7];
	long next;
};

struct s_audio_queue
{
	byte unknown000[0x7d0];
	long first;
	short count;
	byte unknown7d6[2];
	long filter_object_index;
};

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

struct s_audio_object_link
{
	byte unknown00[0x1c];
	long node_index;
};

struct s_node_owner;
void vocalization_queue_release_marked(s_node_owner *owner);
long __declspec(noinline) ai_team_get_side(short team);
extern s_record_pool *g_vocalization_records;
s_audio_queue *g_vocalization_queues;

// Allocates two queues and a shared pool of 15 vocalization records in the game state.
// @retail 0x20b930
void vocalization_queues_initialize(void)
{
	long size = 2 * sizeof(s_audio_queue);
	byte *memory = (byte *)game_state_globals.base_address + game_state_globals.cpu_allocation_size;
	game_state_globals.cpu_allocation_size += size;
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &size, sizeof(size));
	g_vocalization_queues = (s_audio_queue *)memory;
	g_vocalization_records = data_new_inlined("vocalization records", 15, sizeof(s_audio_queue_node), 0, g_game_state_allocator);
}

PRIVATE __forceinline s_audio_queue_node *audio_queue_node(long index)
{
	return (s_audio_queue_node *)(g_vocalization_records->data + (index & 0xffff) * sizeof(s_audio_queue_node));
}

// Empties both queues and makes all vocalization records available for the new map.
// @retail 0x20b9b0
void vocalization_queues_initialize_for_map(void)
{
	memset(g_vocalization_queues, 0, 2 * sizeof(s_audio_queue));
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

// Unlinks a vocalization from the queue if present and decreases the queue count.
// @retail 0x20f8b0
bool vocalization_queue_unlink(s_audio_queue *queue, long node_index)
{
	bool result = false;
	long *link = &queue->first;
	while (*link != NONE)
	{
		long current = *link;
		s_audio_queue_node *node = audio_queue_node(current);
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

// Clears the object link if it still points to this vocalization and frees the record.
// @retail 0x20f910
void vocalization_record_release(long node_index)
{
	s_record_pool *pool = g_vocalization_records;
	s_audio_queue_node *node = audio_queue_node(node_index);
	long object_index = ((s_audio_queue_node volatile *)node)->object_index;
	if (object_index != NONE)
	{
		s_audio_linked_object *object = ((s_audio_linked_header *)g_object_headers->data)[object_index & 0xffff].object;
		s_audio_object_link *link = (s_audio_object_link *)((byte *)object + object->link_offset);
		if (link->node_index == node_index)
			link->node_index = NONE;
	}
	record_pool_release(pool, node_index);
}

// Marks every vocalization in one queue for release and removes the marked records.
// @retail 0x210130
void vocalization_queue_clear(short queue_index)
{
	s_audio_queue *queue = (s_audio_queue *)((byte *)g_vocalization_queues + queue_index * sizeof(s_audio_queue));
	for (long index = queue->first; index != NONE; )
	{
		s_audio_queue_node *node = audio_queue_node(index);
		node->release = true;
		index = node->next;
	}
	vocalization_queue_release_marked((s_node_owner *)queue);
}

// Unlinks and frees a specific vocalization from the queue for the speaking unit.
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

// Clears both queues on player death and optionally records the dead unit in each queue.
// @retail 0x210180
void __stdcall vocalization_on_player_death(long value)
{
	bool update = g_current_game_options->is_reverting;
	for (short i = 0; i < 2; i++)
	{
		vocalization_queue_clear(i);
		if (update)
			g_vocalization_queues[i].filter_object_index = value;
	}
}

// Marks a vocalization for release and extends the mark to later records whose parent is marked.
// @retail 0x20fda0
void vocalization_mark_chain_for_release(long node_index)
{
	s_audio_queue_node *node = audio_queue_node(node_index);
	long index = node->next;
	node->release = true;
	while (index != NONE)
	{
		node = audio_queue_node(index);
		s_audio_queue_node *parent = (s_audio_queue_node *)datum_get_inlined(g_vocalization_records, node->parent);
		if (parent && parent->release)
			node->release = true;
		index = node->next;
	}
}

PRIVATE __forceinline void release_audio_queue_node(long node_index)
{
	s_record_pool *pool = g_vocalization_records;
	s_audio_queue_node *node = audio_queue_node(node_index);
	long object_index = ((s_audio_queue_node volatile *)node)->object_index;
	if (object_index != NONE)
	{
		s_audio_linked_object *object = ((s_audio_linked_header *)g_object_headers->data)[object_index & 0xffff].object;
		s_audio_object_link *link = (s_audio_object_link *)((byte *)object + object->link_offset);
		if (link->node_index == node_index)
			link->node_index = NONE;
	}
	record_pool_release(pool, node_index);
}

// Removes all vocalizations by a unit from its team queue.
// @retail 0x20ff50
void vocalization_queue_remove_speaker(long object_index)
{
	long const *object_reference = &object_index;
	s_audio_linked_object *object = ((s_audio_linked_header *)g_object_headers->data)[*object_reference & 0xffff].object;
	long team = object->team;
	short queue_index = ai_team_get_side(team);
	s_audio_queue *queue = &g_vocalization_queues[queue_index];
	for (long index = queue->first; index != NONE; )
	{
		s_audio_queue_node *node = audio_queue_node(index);
		long next = node->next;
		if (node->object_index == *object_reference && vocalization_queue_unlink(queue, index))
			release_audio_queue_node(index);
		index = next;
	}
}

// Removes lines from both queues if they refer to the deleted object as speaker or secondary object.
// @retail 0x210020
void vocalization_on_object_deleted(long object_index)
{
	long const *object_reference = &object_index;
	byte *header = g_object_headers->data + (*object_reference & 0xffff) * 12;
	if ((1 << header[3]) & 0x1023)
	{
		long i = 0;
		do
		{
			s_audio_queue *queue = &g_vocalization_queues[i];
			for (long index = queue->first; index != NONE; )
			{
				s_audio_queue_node *node = audio_queue_node(index);
				long next = node->next;
				if ((node->object_index == *object_reference || *(long *)((byte *)node + 0x28) == *object_reference) &&
					vocalization_queue_unlink(queue, index))
					release_audio_queue_node(index);
				index = next;
			}
			i++;
		} while (i < 2);
	}
}
