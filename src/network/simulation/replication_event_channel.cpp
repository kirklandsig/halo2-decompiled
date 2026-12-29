// @flags /O2 /Ob1 /arch:SSE /Gr
// Sends queued events to one other machine of a distributed game and dispatches the events received from it.
// The comments below call that other machine the recipient.
// In a running game, collect_observers supplies the observers, which are the viewpoints of the players on the
// recipient. Outgoing changes are rated for them.
// For outgoing events, start at list_candidates. For incoming events, start at read_blocks.
// The last functions answer for all channels of a packet. They tell whether the channels have work
// and how many bits their ends take.
// network_heap_allocate supplies memory for events, simulation entities and network stream fragments.

#include "base_definitions.h"
#include <string.h>
#include "globals.h"
#include "simulation_event_dispatch_and_controls.h"
#include "network_heap.h"
#include "simulation_entity_identifier.h"
#include "replication_entity_channel.h"
#include "network_session_records.h"

enum
{
	k_replication_event_payload_limit = 1,
	k_expire_event_immediately = 0,
	k_replication_event_type_bits = 5,
	k_replication_event_type_limit = 1 << k_replication_event_type_bits,
	k_replication_event_reference_bits = k_entity_index_bits + k_entity_salt_bits,

	// Start bit, type and presence bit for the first entity. The second presence bit is counted separately.
	k_replication_event_start_bits = 1 + k_replication_event_type_bits + 1
};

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

// Tells whether any event still waits to be sent to the recipient. Events already in flight do not count.
// @retail 0x970a0
bool c_replication_event_channel::has_pending_work()
{
	return pending > 0;
}

// Returns the network milliseconds since replication_node_start gave the event to its recipients.
static __forceinline long replication_node_get_age(s_replication_event_node const *node)
{
	bool fixed_time = g_network_time_is_fixed;
	long started_at = node->time;
	long now;
	if (fixed_time)
		now = g_network_time_fixed_value;
	else
		now = GetTickCount();
	return now - started_at;
}

// Gets the event's priority for these observers and the estimated size of its payload in bits.
static __forceinline void replication_node_get_priority(c_replication_event_channel *channel, s_replication_event_node *node,
	long observers, real *priority, long *size)
{
	s_replication_event_queue *queue = channel->queue;
	queue->dispatcher->rate_event(node, observers, priority, size);
}

// Lists the events that the recipient still needs and that have positive priority, as s_replication_event_candidate
// in entries. Returns their number, at most max_count. Skips events already in flight. A bit in in_flight_mask
// means that a packet carries the event and delivery is still open.
// Drops expired events for the recipient until the output array fills.
// An event can delay deletion of the entities it names.
// The last recipient to finish with the event releases those holds and removes it from the queue.
// @retail 0x970b0
long c_replication_event_channel::list_candidates(long observers, long max_count, void *entries)
{
	long count = 0;
	s_replication_event_node *node = queue->head;
	s_replication_event_node *next;
	if (node != 0)
	{
		s_replication_event_candidate *next_candidate = (s_replication_event_candidate *)entries;
		while (node != 0)
		{
			next = node->next;
			if (count >= max_count)
				break;
			dword view_mask = 1 << view_index;
			if ((node->active_mask & view_mask) != 0 && (node->in_flight_mask & view_mask) == 0)
			{
				// On expiry drop this recipient and release the event after the last one.
				if (node->timeout != NONE && replication_node_get_age(node) >= node->timeout)
				{
					pending--;
					s_replication_event_queue *current_queue = queue;
					node->active_mask &= ~(1 << view_index);
					if (node->active_mask == 0)
					{
						current_queue->dispatcher->release_entity_holds(node);
						replication_node_remove(current_queue, node);
					}
				}
				else
				{
					real priority;
					// next_candidate holds the output cursor. Reuses the entries argument slot for the payload
					// estimate in bits to match the original's code.
					replication_node_get_priority(this, node, observers, &priority, (long *)&entries);
					long estimated_bits = *(long *)&entries;
					if (priority > 0.0f)
					{
						s_replication_event_candidate *entry = next_candidate;
						count++;
						next_candidate++;

						// Include both presence bits, even when neither entity is present.
						estimated_bits += k_replication_event_start_bits;
						if (node->first_entity_handle != NONE)
							estimated_bits += k_replication_event_reference_bits;
						estimated_bits++;
						long second_handle = node->second_entity_handle;
						*(volatile long *)&entries = estimated_bits;
						if (second_handle != NONE)
						{
							estimated_bits += k_replication_event_reference_bits;
							*(volatile long *)&entries = estimated_bits;
						}
						entry->channel_index = child_index;
						entry->priority = priority;
						entry->node = node;
						entry->entity_operation = NONE;
						entry->size = estimated_bits;
					}
					else
					{
						// An old enough event with no positive priority here gets a shared timeout of zero unless it
						// already has one. Each recipient still waiting to send it drops it at its next timeout check.
						long started_at = node->time;
						if (time_now() - started_at >= g_network_configuration.irrelevant_event_expiry_time &&
							node->timeout == NONE)
							node->timeout = k_expire_event_immediately;
					}
				}
			}
			node = next;
		}
	}
	return count;
}

// Writes the type of an event in five bits.
static __forceinline void sender_write_type(s_bitstream *stream, dword type)
{
	if (type >= k_replication_event_type_limit)
	{
		// The diagnostic is formatted even though the writer discards it.
		char message[k_stream_warning_buffer_bytes];
		message[0] = 0;
		csprintf_256(message, "%u exceeds max value of %u", type, k_replication_event_type_limit);
	}
	bitstream_write_number(stream, type, k_replication_event_type_bits);
}

// Asks the definition for this event type to encode the payload in the stream.
static __forceinline void replication_node_write_data(c_replication_event_channel *channel, s_replication_event_node *node,
	s_bitstream *stream)
{
	s_replication_event_queue *queue = channel->queue;
	queue->dispatcher->encode_event(node->definition_index, node->size, node->data, stream);
}

// Frees the link between a packet and an event. All release paths here query the heap first even though they
// discard the result.
static __forceinline void replication_node_link_free(s_replication_packet_event_link *link)
{
	long allocation_size;
	if (!g_network_heap.allocator->allocator->get_info(link, &allocation_size))
		allocation_size = NONE;
	s_allocator_globals *globals = g_network_heap.allocator;
	globals->allocator->release(link, NONE);
	globals->count--;
}

// Writes the event type, up to two entity references and the payload, then links the event to the packet's record.
// settle_packet_events follows that link when the packet is delivered or lost. If the packet has no record yet, it is
// made before anything is written.
// The event stays pending if the write would leave fewer than reserved_bits.
// Failure to allocate a packet record or link stops further writes and makes reads fail.
// @retail 0x97240
void c_replication_event_channel::write_item(s_replication_event_node *node, long entity_operation, long observers,
	long key, s_bitstream *stream, long reserved_bits)
{
	s_replication_packet_events *packet = 0;
	long const *references;

	// All events written to the same packet share a delivery record.
	if (sent_packets != 0 && sent_packets->key == key)
		packet = sent_packets;
	if (!has_allocation_error && !packet)
	{
		s_replication_packet_events *block =
			(s_replication_packet_events *)network_heap_allocate(sizeof(s_replication_packet_events));
		if (block)
		{
			// The key and both pointers are initialized before the packet is linked to match the original's code.
			block->key = NONE;
			block->links = 0;
			block->next = 0;
			block->next = sent_packets;
			sent_packets = block;
			sent_packet_count++;
			packet = block;
			block->links = 0;
			block->key = key;
		}
		else
		{
			packet = 0;
			has_allocation_error = true;
		}
	}

	// Reserve a link before writing so every sent event can be recovered on loss.
	if (!has_allocation_error && packet)
	{
		s_replication_packet_event_link *link =
			(s_replication_packet_event_link *)network_heap_allocate(sizeof(s_replication_packet_event_link));
		if (link)
		{
			link->node = 0;
			link->next = 0;

			// Save the start of the event so a short packet can roll back the whole write.
			stream->checkpoints[stream->checkpoint_count] = stream->bit_position;
			stream->checkpoint_count++;
			stream_write_bit(stream, true);
			sender_write_type(stream, node->definition_index);
			references = &node->first_entity_handle;
			long remaining = k_event_entity_limit;
			do
			{
				long handle = *references;
				stream_write_bit(stream, handle != NONE);
				if (handle != NONE)
					simulation_write_entity_identifier(handle, stream);
				references++;
			}
			while (--remaining);
			if (node->size > 0)
				replication_node_write_data(this, node, stream);

			// Move the event from pending to in flight only if the entire write fits.
			if ((stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position >= reserved_bits)
			{
				stream->checkpoint_count--;
				link->next = packet->links;
				packet->links = link;
				link->node = node;
				pending--;
				in_flight_event_count++;
				node->in_flight_mask |= 1 << view_index;
			}
			else
			{
				stream->bitstream_pop_saved_position(true);
				replication_node_link_free(link);
			}
		}
		else
			has_allocation_error = true;
	}
}

// Decodes the event data and returns an e_replication_read_error.
// The caller zeros *produced and supplies room for one s_replication_payload_item.
// An event without data produces no item.
PRIVATE __forceinline long replication_event_read_data(c_replication_event_channel *channel, long type, dword *references,
	long *produced, dword *payload, s_bitstream *stream)
{
	s_replication_event_queue *queue = channel->queue;
	return queue->dispatcher->decode_event(type, references, k_replication_event_payload_limit, produced, payload, stream);
}

// Reads one block per event until a clear bit or an error. Returns an e_replication_read_error.
// A write_item allocation failure prevents reading. Exceeding max_blocks is an error.
// Even on error, count_out counts completed blocks. The caller frees any payloads they still hold.
// @retail 0x974c0
long c_replication_event_channel::read_blocks(dword key, s_bitstream *stream, long max_blocks,
	s_replication_receive_block *blocks, long *count_out)
{
	long count = 0;
	long error = _replication_read_ok;
	if (has_allocation_error)
		error = _replication_read_failed;
	else
	{
		// Reuses the argument slots for the output cursor and item count to match the original's code. Reuse stream
		// for the next output block and blocks for its payload count.
		s_bitstream *input = stream;
		stream = (s_bitstream *)blocks;
		for (;;)
		{
			if (!stream_read_bit(input))
				break;
			if (count >= max_blocks)
			{
				error = _replication_read_bad_data;
				break;
			}

			long type = bitstream_read_number(input, k_replication_event_type_bits);
			if (type < 0 || type >= k_replication_event_type_limit)
			{
				error = _replication_read_bad_data;
				break;
			}

			// Each presence bit controls whether an index and salt follow. The salt distinguishes
			// successive occupants of one entity slot.
			long *payload_count = (long *)&blocks;
			*payload_count = 0;
			dword handles[k_event_entity_limit];
			dword payload[sizeof(s_replication_payload_item) / sizeof(dword)];
			for (long i = 0; i < k_event_entity_limit; i++)
			{
				if (stream_read_bit(input))
				{
					dword slot_bits = bitstream_read_number(input, k_entity_index_bits);
					handles[i] = slot_bits | ((byte)bitstream_read_number(input,
						k_entity_salt_bits) << k_entity_salt_shift);
				}
				else
					handles[i] = NONE;
			}

			// The dispatcher produces at most one payload. Events without data need none.
			error = replication_event_read_data(this, type, handles, payload_count, payload, input);
			if (error != _replication_read_ok)
				break;

			s_replication_receive_block *block = (s_replication_receive_block *)stream;
			stream = (s_bitstream *)(block + 1);
			long decoded_count = *payload_count;
			// Keep the count in its stack slot as the output cursor advances.
			(*(long volatile *)&count)++;
			block->index = NONE;
			block->definition_index = type;
			block->count = decoded_count;
			if (decoded_count > 0)
				memcpy(block->items, payload, decoded_count * (long)sizeof(s_replication_payload_item));
			// Events use the first two 32-bit slots in the shared reference array for handles.
			((dword *)block->event_references)[0] = handles[0];
			((dword *)block->event_references)[1] = handles[1];
		}
	}
	*count_out = count;
	return error;
}

// Passes a received event to the dispatcher, which applies it and frees any payload.
// The dispatcher first clears the payload's pointer in the block, so the packet client does not free it again.
// @retail 0x97690
void c_replication_event_channel::apply_block(s_replication_receive_block *block)
{
	// Read the argument from its stack slot before dispatch.
	s_replication_receive_block *volatile *block_address = &block;
	s_replication_receive_block *received = *block_address;
	// The dispatch interface takes both the entity handles and the payload items as 32-bit words.
	queue->dispatcher->apply_event(received->definition_index, (dword *)&received->event_references[0],
		received->count, (dword *)received->items);
}

// Frees the record of the events that a packet carried.
PRIVATE __forceinline void replication_packet_events_free(s_replication_packet_events *packet)
{
	long allocation_size;
	if (!g_network_heap.allocator->allocator->get_info(packet, &allocation_size))
		allocation_size = NONE;
	s_allocator_globals *globals = g_network_heap.allocator;
	globals->allocator->release(packet, NONE);
	globals->count--;
}

// Handles the delivery or loss of a packet and frees its record. Lost events wait to be sent to the recipient again.
// Delivery releases an event once no other machine needs it. An unknown key does nothing.
// @retail 0x976f0
void c_replication_event_channel::settle_packet_events(long key, bool is_delivered)
{
	s_replication_packet_events **link = &sent_packets;
	s_replication_packet_events *packet = *link;
	while (packet != 0 && packet->key != key)
	{
		link = &packet->next;
		packet = *link;
	}
	if (packet == 0)
		return;

	s_replication_packet_event_link *current = packet->links;
	while (current != 0)
	{
		s_replication_event_node *node = current->node;
		s_replication_packet_event_link *next = current->next;
		node->in_flight_mask &= ~(1 << view_index);
		in_flight_event_count--;
		if (!is_delivered)
			pending++;
		else
		{
			delivered_event_count++;
			s_replication_event_queue *current_queue = queue;
			node->active_mask &= ~(1 << view_index);
			if (node->active_mask == 0)
			{
				current_queue->dispatcher->release_entity_holds(node);
				replication_node_remove(current_queue, node);
			}
		}

		long allocation_size;
		if (!g_network_heap.allocator->allocator->get_info(current, &allocation_size))
			allocation_size = NONE;
		s_allocator_globals *globals = g_network_heap.allocator;
		globals->allocator->release(current, NONE);
		globals->count--;
		current = next;
	}

	*link = packet->next;
	sent_packet_count--;
	replication_packet_events_free(packet);
}

// Handles the early report that a packet has arrived, before its turn in the order of sending. It always means
// delivery. The game never asks for this report, so in practice only packet_retired is called.
// @retail 0x976c0
void c_replication_event_channel::packet_delivered(void *key)
{
	settle_packet_events((long)key, true);
}

// Handles the final report on a packet, delivery or loss. If packet_delivered came first, nothing is left to do.
// @retail 0x976d0
void c_replication_event_channel::packet_retired(long key, bool is_delivered)
{
	settle_packet_events(key, is_delivered);
}

// Returns the observers used to rate changes: the positions, aim directions and requested zoom levels of up to four
// players on the client machine during play. For a player without a unit, the object in previous_unit_index stands in,
// which is the last unit or a relocation target. A player with neither is left out. If the other machine is the host,
// there are no observers.
// @retail 0x97830
s_replication_observer_set *c_replication_relevance_source::collect_observers()
{
	s_replication_relevance_view *view = remote_view;
	s_machine_address address = view->address;
	void *world_data = view->world;
	observers.owner = this;
	observers.count = 0;
	if (((1 << view->kind) & k_client_view_mask) != 0)
	{
		observers.is_unsynchronized = view->is_synchronized == 0;
		observers.player_mask = view->player_mask;
		s_current_game *current_game = g_current_game;
		if (current_game != 0 && current_game->is_running != 0)
		{
			s_record_pool *headers = g_object_headers;
			for (long user_index = 0; user_index < MAXIMUM_PLAYERS_PER_MACHINE; user_index++)
			{
				s_replication_world_player *world_player =
					simulation_world_find_player_by_user(world_data, &address, user_index);
				if (world_player != 0)
				{
					long player_index = world_player->player_record_index & k_record_pool_index_mask;
					s_player_datum *player = &((s_player_datum *)g_player_records->data)[player_index];
					long object_index = player->unit_index;
					if (object_index == NONE)
					{
						object_index = player->previous_unit_index;
						if (object_index == NONE)
							continue;
					}
					s_relevance_object_view *object =
						((s_relevance_object_header *)headers->data)[object_index & k_record_pool_index_mask].object;
					observers.entries[observers.count].replication_entity_index =
						object->replication_entity_index;
					observers.entries[observers.count].position = object->position;
					observers.entries[observers.count].aim_goal = object->aim_goal;
					observers.entries[observers.count].desired_zoom_level = object->desired_zoom_level;
					observers.entries[observers.count].player_index = player_index;
					observers.count++;
				}
			}
		}
	}
	else
	{
		observers.is_unsynchronized = false;
		observers.player_mask = NONE;
	}
	return &observers;
}

// Writes the controlled unit's highest relevance to any observer and the interval in milliseconds after which
// its next control update is due. An update can go out earlier.
// Without a controlled unit it sets both outputs to zero.
// @retail 0x979b0
void c_replication_relevance_source::get_update_interval(long control_index, long observer_set, real *relevance, long *update_interval)
{
	*relevance = 0.0f;
	*update_interval = 0;
	long unit_index = simulation_world_get_controlled_unit(remote_view->world, control_index);
	if (unit_index != NONE)
		simulation_object_get_update_interval(unit_index, (s_relevance_observers const *)observer_set, relevance, update_interval);
}

// Returns true if the recipient's channel holds this handle and the entity is locally owned and marked for deletion.
// A different occupant of the same slot does not qualify.
// @retail 0x979f0
bool replication_entity_is_being_deleted(c_replication_relevance_source *source, long handle)
{
	// Follow the view to the entity channel for the recipient.
	c_replication_entity_channel *channel = &VIEW_STORAGE(source->remote_view)->entity_channel;
	long index = handle & k_entity_index_mask;
	bool result = false;
	if ((handle & k_entity_index_mask) >= 0 &&
		(dword)(handle & k_entity_index_mask) < k_entity_slot_count &&
		channel->entries[index].handle == handle)
	{
		byte flags = channel->table->slots[index].flags;
		if (flags & _replication_slot_locally_owned_flag)
			result = (flags >> k_replication_slot_marked_for_deletion_bit) & 1;
	}
	return result;
}

// Returns true and sets *is_reliable if any channel has pending work. Otherwise leaves the flag alone.
// @retail 0x97a30
bool c_replication_packet_client::has_data(bool *is_reliable)
{
	bool result = false;
	for (long i = 0; i < k_packet_channel_count; i++)
	{
		c_view_replicator *child = children[i];
		if (child != 0 && child->has_pending_work())
		{
			result = true;
			*is_reliable = result;
		}
	}
	return result;
}

// Returns the bits that the ends of all channels take in every packet, even when no updates fit.
// @retail 0x97a70
long c_replication_packet_client::reserve_bits(long capacity, long available)
{
	return total_reserved_bits;
}
