#include "base_definitions.h"
#include <string.h>
#include "globals.h"
#include "simulation_event_dispatch_and_controls.h"

// @flags /O2 /Ob1 /arch:SSE /Gr

// Allocates a block from the network heap, compacting the heap and trying again when there is no room.
// @retail 0x96e90
void *network_heap_allocate(long size)
{
	s_allocator_globals *globals = g_network_heap.allocator;
	void *block = globals->allocator->allocate(size, 0, 0);
	if (block == 0)
	{
		globals->allocator->compact(0);
		block = globals->allocator->allocate(size, 0, 0);
	}
	if (block != 0)
		globals->count++;
	return block;
}

// @retail 0x970a0
bool c_replication_event_channel::v0()
{
	return pending > 0;
}

static __forceinline long replication_node_get_age(s_replication_event_node const *arg_0)
{
    bool local_0 = g_network_time_is_fixed;
    long local_1 = arg_0->time;
    long local_2;
    if (local_0)
        local_2 = g_network_time_fixed_value;
    else
        local_2 = GetTickCount();
    return local_2 - local_1;
}

static __forceinline void replication_node_get_priority(c_replication_event_channel *arg_0, s_replication_event_node *arg_1, long arg_2, real *arg_3, long *arg_4)
{
    s_replication_event_queue *local_0 = arg_0->owner;
    local_0->manager->v4(arg_1, arg_2, arg_3, arg_4);
}

// @retail 0x970b0
long c_replication_event_channel::v1(long a1, long max_count, void *entries)
{
	long count = 0;
	s_replication_event_node *node = owner->head;
	s_replication_event_node *next;
	if (node != 0)
	{
		s_replication_event_candidate *entry_pointer = (s_replication_event_candidate *)entries;
		while (node != 0)
		{
			next = node->next;
			if (count >= max_count)
				break;
			dword mask = 1 << player;
			if ((node->active_mask & mask) != 0 && (node->done_mask & mask) == 0)
			{
				if (node->timeout != NONE && replication_node_get_age(node) >= node->timeout)
				{
					pending--;
					s_replication_event_queue *current_owner = owner;
					node->active_mask &= ~(1 << player);
					if (node->active_mask == 0)
					{
						current_owner->manager->v3(node);
						replication_node_remove(current_owner, node);
					}
				}
				else
				{
					real fraction;
					replication_node_get_priority(this, node, a1, &fraction, (long *)&entries);
					long size = *(long *)&entries;
					if (fraction > 0.0f)
					{
						s_replication_event_candidate *entry = entry_pointer;
						count++;
						entry_pointer++;
						size += 7;
						if (node->first_entity_index != NONE)
							size += 14;
						size++;
						long local_0 = node->second_entity_index;
						*(volatile long *)&entries = size;
						if (local_0 != NONE)
						{
							size += 14;
							*(volatile long *)&entries = size;
						}
						entry->channel_index = child_index;
						entry->priority = fraction;
						entry->node = node;
						entry->entity_operation = NONE;
						entry->size = size;
					}
					else
					{
						long start = node->time;
						if (time_now() - start >= g_network_configuration.irrelevant_event_expiry_time && node->timeout == NONE)
							node->timeout = 0;
					}
				}
			}
			node = next;
		}
	}
	return count;
}

void simulation_write_entity_identifier(long identifier, s_bitstream *stream);

static __forceinline void sender_write_type(s_bitstream *stream, dword type)
{
	if (type >= 32)
	{
		char message[256];
		message[0] = 0;
		csprintf_256(message, "%u exceeds max value of %u", type, 32);
	}
	bitstream_write_number(stream, type, 5);
}

static __forceinline void replication_node_write_data(c_replication_event_channel *arg_0, s_replication_event_node *arg_1, s_bitstream *arg_2)
{
    s_replication_event_queue *local_0 = arg_0->owner;
    local_0->manager->v2(arg_1->definition_index, arg_1->size, arg_1->data, arg_2);
}

static __forceinline void replication_node_link_free(s_replication_packet_event_link *arg_0)
{
	long local_0;
	if (!g_network_heap.allocator->allocator->get_info(arg_0, &local_0))
		local_0 = NONE;
	s_allocator_globals *local_1 = g_network_heap.allocator;
	local_1->allocator->release(arg_0, NONE);
	local_1->count--;
}

// @retail 0x97240
void c_replication_event_channel::v3(s_replication_event_node *node, long a2, long a3, long key, s_bitstream *stream, long reserved_bits)
{
	s_replication_packet_events *request = 0;
	long const *items;
	if (requests != 0 && requests->key == key)
		request = requests;
	if (!has_allocation_error && !request)
	{
		s_replication_packet_events *block = (s_replication_packet_events *)network_heap_allocate(sizeof(s_replication_packet_events));
		if (block)
		{
			block->key = NONE;
			block->links = 0;
			block->next = 0;
			block->next = requests;
			requests = block;
			request_count++;
			request = block;
			block->links = 0;
			block->key = key;
		}
		else
		{
			request = 0;
			has_allocation_error = 1;
		}
	}
	if (!has_allocation_error && request)
	{
		s_replication_packet_event_link *link = (s_replication_packet_event_link *)network_heap_allocate(sizeof(s_replication_packet_event_link));
		if (link)
		{
			link->node = 0;
			link->next = 0;
			stream->checkpoints[stream->checkpoint_count] = stream->bit_position;
			stream->checkpoint_count++;
			stream_write_bit(stream, true);
			sender_write_type(stream, node->definition_index);
			items = &node->first_entity_index;
			long remaining = 2;
			do
			{
				long item = *items;
				stream_write_bit(stream, item != NONE);
				if (item != NONE)
					simulation_write_entity_identifier(item, stream);
				items++;
			} while (--remaining);
			if (node->size > 0)
				replication_node_write_data(this, node, stream);
			if ((stream->size_in_bytes << 3) - stream->bit_position >= reserved_bits)
			{
				stream->checkpoint_count--;
				link->next = request->links;
				request->links = link;
				link->node = node;
				pending--;
				in_flight_event_count++;
				node->done_mask |= 1 << player;
			}
			else
			{
				stream->bitstream_pop_saved_position(true);
				replication_node_link_free(link);
			}
		}
		else
			has_allocation_error = 1;
	}
}

PRIVATE __forceinline long replication_event_read_data(c_replication_event_channel *arg_0, long arg_1, dword *arg_2, long *arg_3, dword *arg_4, s_bitstream *arg_5)
{
    s_replication_event_queue *local_0 = arg_0->owner;
    return local_0->manager->v0(arg_1, arg_2, 1, arg_3, arg_4, arg_5);
}

// @retail 0x974c0
long c_replication_event_channel::v5(dword a1, s_bitstream *stream, long max_blocks, s_replication_receive_block *blocks, long *count_out)
{
	long count = 0;
	long error = 0;
	if (has_allocation_error)
		error = 2;
	else
	{
		s_bitstream *local_0 = stream;
		stream = (s_bitstream *)blocks;
		for (;;)
		{
			if (!stream_read_bit(local_0))
				break;
			if (count >= max_blocks)
			{
				error = 3;
				break;
			}

			long type = bitstream_read_number(local_0, 5);
			if (type < 0 || type >= 32)
			{
				error = 3;
				break;
			}

			long *local_1 = (long *)&blocks;
			*local_1 = 0;
			dword items[2];
			dword data[2];
			for (long i = 0; i < 2; i++)
			{
				if (stream_read_bit(local_0))
				{
					dword low = bitstream_read_number(local_0, 10);
					items[i] = low | ((byte)bitstream_read_number(local_0, 4) << 28);
				}
				else
					items[i] = NONE;
			}

			error = replication_event_read_data(this, type, items, local_1, data, local_0);
			if (error != 0)
				break;

			s_replication_receive_block *block = (s_replication_receive_block *)stream;
			stream = (s_bitstream *)(block + 1);
			long produced = *local_1;
			(*(long volatile *)&count)++;
			block->index = NONE;
			block->definition_index = type;
			block->count = produced;
			if (produced > 0)
				memcpy(block->data, data, produced * 8);
			*(dword *)&block->event_references[0] = items[0];
			*(dword *)&block->event_references[4] = items[1];
		}
	}
	*count_out = count;
	return error;
}
// @retail 0x97690
void c_replication_event_channel::v6(s_replication_receive_block *block)
{
	s_replication_receive_block *volatile *local_0 = &block;
	s_replication_receive_block *local_1 = *local_0;
	owner->manager->v1(local_1->definition_index, (dword *)&local_1->event_references[0], local_1->count, (dword *)local_1->data);
}

PRIVATE __forceinline void replication_packet_events_free(s_replication_packet_events *arg_0)
{
	long local_0;
	if (!g_network_heap.allocator->allocator->get_info(arg_0, &local_0))
		local_0 = NONE;
	s_allocator_globals *local_1 = g_network_heap.allocator;
	local_1->allocator->release(arg_0, NONE);
	local_1->count--;
}

// Settles the events a packet carried: done if it arrived, waiting to be sent again if it was lost.
// @retail 0x976f0
void c_replication_event_channel::settle_packet_events(long key, bool flag)
{
	s_replication_packet_events **link = &requests;
	s_replication_packet_events *request = *link;
	while (request != 0 && request->key != key)
	{
		link = &request->next;
		request = *link;
	}
	if (request == 0)
		return;

	s_replication_packet_event_link *current = request->links;
	while (current != 0)
	{
		s_replication_event_node *node = current->node;
		s_replication_packet_event_link *next = current->next;
		node->done_mask &= ~(1 << player);
		in_flight_event_count--;
		if (!flag)
			pending++;
		else
		{
			delivered_event_count++;
			s_replication_event_queue *current_owner = owner;
			node->active_mask &= ~(1 << player);
			if (node->active_mask == 0)
			{
				current_owner->manager->v3(node);
				replication_node_remove(current_owner, node);
			}
		}

		long info;
		if (!g_network_heap.allocator->allocator->get_info(current, &info))
			info = NONE;
		s_allocator_globals *globals = g_network_heap.allocator;
		globals->allocator->release(current, NONE);
		globals->count--;
		current = next;
	}

	*link = request->next;
	request_count--;
	replication_packet_events_free(request);
}
// @retail 0x976c0
void c_replication_event_channel::v7(void *a1)
{
	settle_packet_events((long)a1, true);
}

// @retail 0x976d0
void c_replication_event_channel::v8(long a1, bool a2)
{
	settle_packet_events(a1, a2);
}

// @retail 0x97830
s_replication_observer_set *c_replication_relevance_source::v0()
{
	s_replication_relevance_view *state = world;
	s_replication_machine_address key = state->key;
	void *table = state->world;
	sub.owner = this;
	sub.count = 0;
	if (((1 << state->kind) & 0x14) != 0)
	{
		sub.flag = state->is_synchronized == 0;
		sub.value = state->player_mask;
		s_game_options_view *options = g_current_game_options;
		if (options != 0 && options->is_running != 0)
		{
			s_record_pool *local_1 = g_object_headers;
			for (long i = 0; i < 4; i++)
			{
				s_replication_world_player *match = simulation_world_find_player_by_controller(table, &key, i);
				if (match != 0)
				{
					long player_index = match->player_record_index & 0xffff;
					s_relevance_player_view *player = &((s_relevance_player_view *)g_player_records->data)[player_index];
					long handle = player->unit_index;
					if (handle == NONE)
					{
						handle = player->fallback_object_index;
						if (handle == NONE)
							continue;
					}
					s_relevance_object_view *object = ((s_relevance_object_header *)local_1->data)[handle & 0xffff].object;
					sub.entries[sub.count].replicated_object_index = object->replicated_object_index;
					sub.entries[sub.count].position = object->position;
					sub.entries[sub.count].aim_goal = object->aim_goal;
					sub.entries[sub.count].desired_zoom_level = object->desired_zoom_level;
					sub.entries[sub.count].player_index = player_index;
					sub.count++;
				}
			}
		}
	}
	else
	{
		sub.flag = 0;
		sub.value = NONE;
	}
	return &sub;
}

// @retail 0x979b0
void c_replication_relevance_source::v1(long a1, long a2, real *a3, long *a4)
{
	*a3 = 0.0f;
	*a4 = 0;
	long handle = simulation_world_get_controlled_unit(world->world, a1);
	if (handle != NONE)
		simulation_object_get_update_interval(handle, (s_relevance_observers const *)a2, a3, a4);
}
// Checks whether an entity that this machine created is marked for deletion.
// @retail 0x979f0
bool replication_entity_is_being_deleted(s_event_relevance_source *world, long handle)
{
	s_replication_entity_channel_view *table = &world->a->block->table;
	long index = handle & 0x3ff;
	bool result = false;
	if ((handle & 0x3ff) >= 0 && (dword)(handle & 0x3ff) < 0x400 && table->slots[index].handle == handle)
	{
		byte flags = table->flags->entries[index].flags;
		if (flags & 4)
			result = (flags >> 1) & 1;
	}
	return result;
}
// @retail 0x97a30
bool c_replication_packet_client::v2(bool *a1)
{
	bool result = false;
	for (long i = 0; i < 3; i++)
	{
		c_view_replicator *child = children[i];
		if (child != 0 && child->v0())
		{
			result = true;
			*a1 = result;
		}
	}
	return result;
}

// @retail 0x97a70
long c_replication_packet_client::v3(long a1, long a2)
{
	return total_reserved_bits;
}
