// @flags /O2 /arch:SSE /Gr
// Builds the packets of a network game for one other machine. Ranks entity changes for each packet, tracks them until
// delivery or loss and reads incoming entity messages. Also clears a machine's event channel.
// Start at c_replication_packet_client::write_packet to see how events, entities and controls share the packet.
// An entity is something the machines can share, such as a unit. A chain is a set of linked entities.
// The salt in an entity's handle distinguishes it from earlier occupants of the same slot.

#include "base_definitions.h"
#include "globals.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_entity_channel.h"
#include <stdlib.h>
#include <string.h>
#include "replication_entity_table.h"
#include "bitstream_vectors.h"

enum
{
	k_entity_replacement_salt_limit = 4,
	k_replication_creation_sent_flag = 1,
	k_maximum_replication_candidates = 2000,
	k_replication_candidates_per_packet = 256,
	k_replication_channel_buffer_size = 0x600  // bytes per channel
};

// Lists the creations, deletions and updates that the other machine still needs and that have positive priority, as
// s_replication_update_candidate in output. Returns their number, at most max_count, or 0 while sending is off.
// Chain creation and deletion use the highest member priority, but any nonpositive member blocks them.
// @retail 0x98150
long c_replication_entity_channel::list_candidates(long observers, long max_count, void *output)
{
	long count = 0;
	if (can_send)
	{
		long index = first_active_index;
		if (index != NONE)
		{
			s_replication_update_candidate *cursor = (s_replication_update_candidate *)output;
			for (; index != NONE && count < max_count; index = entries[index].next_active_index)
			{
				if (entries[index].state != _replication_entity_absent)
				{
					long handle = entries[index].handle;
					s_replication_entity_table *entities = table;
					s_replication_entity_slot *slot = &entities->slots[handle & k_entity_index_mask];
					long operation;
					long handle_count;
					real priority;
					long payload_bits;

					/* An entity that the other machine does not know yet has to be created there. Only the head
					   offers a chain, with the payload of every member. */
					if (entries[index].state == _replication_entity_awaits_creation)
					{
						if (slot->flags & _replication_slot_chain_head_flag)
						{
							long handles[k_maximum_replication_chain_length];
							bool blocked = false;
							operation = _replication_entity_message_chain_creation;
							handle_count = replication_table_get_chain(table, handle, handles);
							priority = 0.0f;
							payload_bits = 0;
							for (long i = 0; i < handle_count; i++)
							{
								real member_priority;
								long member_bits;
								s_replication_entity_table *entities = table;

								entities->owner->creation_relevance(handles[i],
									entries[handles[i] & k_entity_index_mask].dirty_fields, observers,
									&member_priority, &member_bits);
								if (member_priority > 0.0f)
									priority = priority > member_priority ? priority : member_priority;
								else
									blocked = true;
								payload_bits += member_bits;
							}
							if (blocked)
								priority = 0.0f;
						}
						else
						{
							if (slot->flags & _replication_slot_chain_member_flag)
								continue;
							operation = _replication_entity_message_creation;
							handle_count = 1;
							entities->owner->creation_relevance(handle, entries[index].dirty_fields, observers, &priority, &payload_bits);
						}
					}
					/* One that it knows is deleted or brought up to date. */
					else if (entries[index].state == _replication_entity_known)
					{
						// Deletion takes precedence over unsent fields. Events holding the entity can delay it.
						if (slot->deletion_views & (1 << view_index))
						{
							if (slot->flags & _replication_slot_chain_head_flag)
							{
								long handles[k_maximum_replication_chain_length];
								bool blocked = false;
								operation = _replication_entity_message_chain_deletion;
								handle_count = replication_table_get_chain(table, handle, handles);
								priority = 0.0f;
								payload_bits = 0;
								for (long i = 0; i < handle_count; i++)
								{
									real member_priority;
									s_replication_entity_table *entities = table;

									entities->owner->deletion_relevance(handles[i], observers, &member_priority);
									if (member_priority > 0.0f)
										priority = priority > member_priority ? priority : member_priority;
									else
										blocked = true;
								}
								if (blocked)
									priority = 0.0f;
							}
							else
							{
								if (slot->flags & _replication_slot_chain_member_flag)
									continue;
								operation = _replication_entity_message_deletion;
								handle_count = 1;
								entities->owner->deletion_relevance(handle, observers, &priority);
								payload_bits = 0;
							}
						}
						else
						{
							// Updates are independent even for members of a chain.
							if (!entries[index].dirty_fields)
								continue;
							operation = _replication_entity_message_update;
							handle_count = 1;
							entities->owner->update_relevance(handle, entries[index].dirty_fields,
								entries[index].last_send_time, observers, &priority, &payload_bits);
						}
					}
					else
						continue;

					/* Only positive priorities are offered. The message type, the handles and any chain
					   length count as well as the payload. */
					if (priority > 0.0f)
					{
						s_replication_update_candidate *out = cursor;
						count++;
						cursor++;
						out->channel_index = child_index;
						out->index = index;
						out->priority = priority;
						out->entity_operation = operation;
						out->size = payload_bits + (k_entity_index_bits + k_entity_salt_bits) * handle_count +
							k_replication_entity_message_bits + (handle_count > 1 ? k_replication_chain_length_bits : 0);
					}
				}
			}
		}
	}
	return count;
}

// Makes room for a received entity and returns true if its slot is now free. A free slot always qualifies.
// For an occupied slot, subtract the old salt from the new one. Add 16 if the difference is -8 or less.
// The result must be -7 through -4 or 0 through 3. Replacing a member removes its entire chain.
// @retail 0x991d0
bool replication_entity_replace_older(c_replication_entity_channel *self, long handle, long entity_type, void const *payloads)
{
	long index = handle & k_entity_index_mask;
	bool result = false;
	if (self->entries[index].state != _replication_entity_absent)
	{
		long old_handle = self->entries[index].handle;
		long salt_difference = ((dword)handle >> k_entity_salt_shift) -
			((dword)old_handle >> k_entity_salt_shift) + k_entity_salt_count;
		// Wrap forward only when the new salt trails the old one by at least half a cycle.
		if (salt_difference > k_entity_salt_count / 2)
			salt_difference -= k_entity_salt_count;
		if ((salt_difference >= 0 && salt_difference < k_entity_replacement_salt_limit) ||
			salt_difference <= -k_entity_replacement_salt_limit)
		{
			self->table->owner->on_entity_replaced(old_handle, handle, entity_type, payloads);
			s_replication_entity_table *entities = self->table;
			byte flags = entities->slots[old_handle & k_entity_index_mask].flags;
			if ((bool)((flags >> k_replication_slot_chain_head_bit) & 1) || (flags & _replication_slot_chain_member_flag))
			{
				long handles[k_maximum_replication_chain_length];
				long count;
				if ((bool)((flags >> k_replication_slot_chain_head_bit) & 1))
					count = replication_table_get_chain(entities, old_handle, handles);
				else
					count = replication_table_find_in_chains(entities, handles, old_handle);
				for (long i = 0; i < count; i++)
					replication_entity_set_state(self, handles[i], _replication_entity_absent);
				replication_table_release_chain(self->table, count, handles);
			}
			else
			{
				replication_entity_set_state(self, old_handle, _replication_entity_absent);
				replication_table_release(self->table, old_handle);
			}
			result = true;
		}
	}
	else
		result = true;
	return result;
}

// Gives a block back to the network heap. The heap is queried for the block's size first to match the original's code,
// and the size is not used.
static inline void free_block(void *block)
{
	long allocation_size;
	if (!g_network_heap.allocator->allocator->get_info(block, &allocation_size))
		allocation_size = NONE;
	allocator_globals_release(g_network_heap.allocator, block);
}

// Find the next entity whose creation still awaits delivery.
// A separate function, replication_entity_is_known_to_peer, tests whether the other machine knows a given entity.
// Keep both functions out of line for the original callers.
__declspec(noinline) long replication_entity_next_uncreated(long handle, c_replication_entity_channel *self);

/* Finds the next creation that is pending or awaiting acknowledgement. NONE starts the scan
   and also signals that no such handle remains. */
// @retail 0x98480
long replication_entity_next_uncreated(long handle, c_replication_entity_channel *self)
{
	long i;
	if (handle == NONE)
		i = 0;
	else
		i = (handle & k_entity_index_mask) + 1;
	long result = NONE;
	for (; i < k_entity_slot_count; i++)
	{
		if (self->entries[i].state == _replication_entity_awaits_creation ||
			self->entries[i].state == _replication_entity_creation_sent)
		{
			result = self->entries[i].handle;
			break;
		}
	}
	return result;
}

__declspec(noinline) bool replication_entity_is_known_to_peer(c_replication_entity_channel *self, long handle);

// Tells whether the other machine knows this entity. A matching remote handle is enough.
// A local entity must be in the known state and have no deletion marked.
// @retail 0x99640
bool replication_entity_is_known_to_peer(c_replication_entity_channel *self, long handle)
{
	long index = handle & k_entity_index_mask;
	bool result = false;
	if (index >= 0 && (dword)index < k_entity_slot_count)
	{
		if (self->entries[index].handle == handle)
			result = !self->table->slots[index].is_locally_owned ||
				(self->entries[index].state == _replication_entity_known &&
				!self->table->slots[index].is_marked_for_deletion);
	}
	return result;
}

// Queues the deletion of an entity for the other machine, or drops it if its creation was never sent.
// @retail 0x995c0
void replication_entity_queue_deletion(c_replication_entity_channel *self, long handle)
{
	long index = handle & k_entity_index_mask;
	s_replication_entity_slot *slot = &self->table->slots[index];
	s_replication_channel_entity *entry = &self->entries[index];
	// Drop the entity only if its creation never went out. The awaiting state and the sent flag both use bit zero.
	// After a lost creation the other machine may already know the entity, so it counts as known and gets a deletion.
	if (self->entries[index].state == _replication_entity_awaits_creation &&
		!(self->entries[index].was_creation_sent & self->entries[index].state))
	{
		replication_entity_set_state(self, handle, _replication_entity_absent);
		self->completed_deletion_count++;
		return;
	}
	if (self->entries[index].state == _replication_entity_awaits_creation)
		replication_entity_set_state(self, handle, _replication_entity_known);
	slot->deletion_views |= (word)(1 << self->view_index);
	if (entry->state == _replication_entity_known)
	{
		if (entry->dirty_fields != 0)
			self->pending_update_count--;
		self->pending_deletion_count++;
	}
}

// Records in the open packet that it carries this entity's creation. The entity then counts as sent until the packet
// is acknowledged or lost.
// @retail 0x98ac0
void replication_entity_record_creation_sent(c_replication_entity_channel *self, long handle)
{
	s_replication_sent_operation *operation = new s_replication_sent_operation;
	long index = handle & k_entity_index_mask;
	if (operation != 0)
	{
		operation->next = self->open_packet->operations;
		self->open_packet->operations = operation;
		operation->handle = handle;
		operation->kind = _replication_entity_message_creation;
	}
	else
		self->has_allocation_error = true;
	self->entries[index].was_creation_sent |= (long)k_replication_creation_sent_flag;
	replication_entity_set_state(self, handle, _replication_entity_creation_sent);
}

// Records in the open packet that it carries this entity's deletion. The slot stays occupied until delivery.
// @retail 0x98b60
void replication_entity_record_deletion_sent(c_replication_entity_channel *self, long handle)
{
	s_replication_sent_operation *operation = new s_replication_sent_operation;
	if (operation != 0)
	{
		operation->next = self->open_packet->operations;
		self->open_packet->operations = operation;
		operation->handle = handle;
		operation->kind = _replication_entity_message_deletion;
	}
	else
		self->has_allocation_error = true;
	replication_entity_set_state(self, handle, _replication_entity_deletion_sent);
}

// Moves the sent fields out of the pending mask and records them for recovery if the packet is lost.
// @retail 0x98bf0
void replication_entity_record_update_sent(long handle, c_replication_entity_channel *self, dword fields)
{
	s_replication_sent_update *update = new s_replication_sent_update;
	long index = handle & k_entity_index_mask;
	if (update != 0)
	{
		update->next = self->open_packet->updates;
		self->open_packet->updates = update;

		// Link the last outstanding update for this handle to the new one.
		s_replication_sent_update *previous_update = 0;
		for (s_replication_sent_packet *packet = self->sent_packets; packet != 0; packet = packet->next)
		{
			for (s_replication_sent_update *other = packet->updates; other != 0; other = other->next)
			{
				if (other->handle == handle)
				{
					previous_update = other;
					break;
				}
			}
		}
		if (previous_update != 0)
			previous_update->later = update;
		update->handle = handle;
		update->fields = fields;
		update->later = 0;
	}
	else
		self->has_allocation_error = true;
	self->entries[index].dirty_fields &= ~fields;
	self->entries[index].last_send_time = time_now();
	if (self->entries[index].state == _replication_entity_known && self->entries[index].dirty_fields == 0)
		self->pending_update_count--;
}

// Frees the payload of an event. It does the same as free_block in the form that matches the original's code here.
static __forceinline void replication_node_data_free(void *payload)
{
	long allocation_size;
	if (!g_network_heap.allocator->allocator->get_info(payload, &allocation_size))
		allocation_size = NONE;
	c_allocator *heap = g_network_heap.allocator->allocator;
	s_allocator_globals *globals = g_network_heap.allocator;
	heap->release(payload, NONE);
	if (payload != 0)
		globals->count--;
}

// Forgets the packets sent to a machine and takes it off every event, freeing events nobody else waits for.
// @retail 0x96ed0
void replication_event_channel_clear(c_replication_event_channel *self)
{
	// Detach the packets and clear their in-flight bits before visiting the queue.
	s_replication_packet_events *packet = self->sent_packets;
	self->sent_packets = 0;
	if (packet != 0)
	{
		do
		{
			s_replication_packet_event_link *link = packet->links;
			s_replication_packet_events *next_packet = packet->next;
			if (link != 0)
			{
				do
				{
					s_replication_event_node *node = link->node;
					s_replication_packet_event_link *next = link->next;
					node->in_flight_mask &= ~(1 << self->view_index);
					free_block(link);
					link = next;
				}
				while (link != 0);
			}
			free_block(packet);
			packet = next_packet;
		}
		while (packet != 0);
	}

	// Drop this machine from every event, including those still waiting to be sent.
	s_replication_event_node *node = self->queue->head;
	if (node != 0)
	{
		do
		{
			s_replication_event_node *next = node->next;
			dword mask = 1 << self->view_index;
			if (node->active_mask & mask)
			{
				s_replication_event_queue *queue = self->queue;
				node->active_mask &= ~mask;
				if (node->active_mask == 0)
				{
					// The last recipient releases the holds on the referenced entities.
					queue->dispatcher->release_entity_holds(node);

					s_replication_event_node **link = &queue->head;
					if (*link != 0)
					{
						do
						{
							s_replication_event_node *current = *link;
							if (current == node)
							{
								*link = node->next;
								break;
							}
							link = &current->next;
						}
						while (*link != 0);
					}
					queue->count--;
					if (node->data != 0)
						replication_node_data_free(node->data);
					free_block(node);
				}
			}
			node = next;
		}
		while (node != 0);
	}

	// The event counts reset here. Clearing the packet list leaves sent_packet_count unchanged, as in the original.
	self->pending = 0;
	self->delivered_event_count = 0;
	self->in_flight_event_count = 0;
}

// A candidate as plain longs. write_packet reaches its fields from the priority on, to match the original's code.
// The channel index lies one long before the priority.
struct s_priority_entry_raw
{
	long words[sizeof(s_replication_update_candidate) / sizeof(long)];
};

/* A field of a candidate, counted in longs from its priority on. */
#define CANDIDATE_FIELD(priority_field, field) \
	((priority_field)[((long)offsetof(s_replication_update_candidate, field) - \
		(long)offsetof(s_replication_update_candidate, priority)) / (long)sizeof(long)])

/* A field of a stream, counted in longs from size_in_bytes on. */
#define STREAM_FIELD(stream_sizes, field) \
	((stream_sizes)[((long)offsetof(s_bitstream, field) - (long)offsetof(s_bitstream, size_in_bytes)) / (long)sizeof(long)])

// Compares two candidates for qsort so that the higher priority comes first, whichever channel offers it.
// @retail 0x97a80
int __cdecl replication_item_compare_priority(const void *first, const void *second)
{
	real difference = ((const s_replication_update_candidate *)second)->priority -
		((const s_replication_update_candidate *)first)->priority;
	if (difference > 0.0f)
		return 1;
	if (difference < 0.0f)
		return -1;
	return 0;
}

/* Opens a stream in the given mode on a buffer, which it clears. Write mode resets the rollback counts, while read
   modes check for the debug marker in the cleared buffer. */
static inline void stream_initialize(s_bitstream *stream, void *buffer, long size, long mode)
{
	stream->mode = mode;
	stream->data = (byte *)buffer;
	stream->size_in_bytes = size;
	stream->byte_alignment = 1;
	memset(stream->data, 0, stream->size_in_bytes);
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
	if (stream->mode == _bitstream_mode_writing)
	{
		stream->discarded_bit_count = 0;
		stream->rollback_count = 0;
	}
	else if (stream->mode == _bitstream_mode_reading || stream->mode == _bitstream_mode_skipping)
	{
		if (bitstream_read_number(stream, k_stream_dword_bits) == k_debug_marker)
			stream->error = true;
		else
		{
			stream->bit_position = 0;
			stream->error = false;
		}
	}
}

/* Closes a channel's stream and appends its bits to the packet. The size of the channel buffer is rounded up to its
   byte alignment, but only the written bits go into the packet. */
static __forceinline void bitstream_finish_and_append(s_bitstream *channel_stream, s_bitstream *output)
{
	long *stream_sizes = &channel_stream->size_in_bytes;
	long bit_count = STREAM_FIELD(stream_sizes, bit_position);
	long alignment = STREAM_FIELD(stream_sizes, byte_alignment);
	long byte_count = (bit_count + (k_stream_bits_per_byte - 1)) / k_stream_bits_per_byte;
	STREAM_FIELD(stream_sizes, size_in_bytes) = byte_count;
	long remainder = byte_count % alignment;
	if (remainder)
		STREAM_FIELD(stream_sizes, size_in_bytes) = byte_count - remainder + alignment;
	STREAM_FIELD(stream_sizes, mode) = _bitstream_mode_written;
	bitstream_write_buffer(output, (void *)STREAM_FIELD(stream_sizes, data), bit_count);
	output->discarded_bit_count += STREAM_FIELD(stream_sizes, discarded_bit_count);
	output->rollback_count += STREAM_FIELD(stream_sizes, rollback_count);
}

// Writes one machine's packet from the events, entity changes and controls that its three channels offer.
// Tries them in priority order and returns true if a candidate's estimated size exceeds the remaining budget.
// Smaller candidates can still fit. The packet carries events first, then entities, then controls.
// A sequence of NONE writes only the channel terminators.
// reserved_bits stay free for others and client_bits is not used.
// @retail 0x97ab0
bool c_replication_packet_client::write_packet(long sequence, s_bitstream *out, long client_bits, long reserved_bits)
{
	s_priority_entry_raw candidate_storage[k_maximum_replication_candidates];
	s_replication_update_candidate *candidates = (s_replication_update_candidate *)candidate_storage;
	dword buffers[k_packet_channel_count][k_replication_channel_buffer_size / sizeof(dword)];
	s_bitstream streams[k_packet_channel_count];
	long total = 0;
	bool budget_limited = false;

	// Rate all three channels for the same observers before sorting them together.
	// The casts to c_replication_entity_channel below use the common virtual methods of c_view_replicator.
	// A child can carry events, entities or controls. The entity signatures let write_item take
	// a slot index or an event address as a long and write_terminator take the full bitstream.
	long observers = (long)source->collect_observers();
	for (long i = 0; i < k_packet_channel_count; i++)
	{
		c_replication_entity_channel *child = (c_replication_entity_channel *)children[i];
		if (child != 0 && child->has_pending_work())
			total += child->list_candidates(observers, k_maximum_replication_candidates - total, &candidates[total]);
	}
	qsort(candidates, total, sizeof(s_replication_update_candidate), replication_item_compare_priority);
	if (total > k_replication_candidates_per_packet)
		total = k_replication_candidates_per_packet;

	// Set aside the caller's reserve and the end markers for every channel.
	long remaining_bits = (out->size_in_bytes << k_bits_per_byte_shift) - out->bit_position - reserved_bits;
	long cleared_stream = 0;
	do
	{
		streams[cleared_stream].mode = _bitstream_mode_none;
		streams[cleared_stream].bit_position = 0;
		streams[cleared_stream].checkpoint_count = 0;
		streams[cleared_stream].error = false;
		cleared_stream++;
	}
	while (cleared_stream < k_packet_channel_count);
	remaining_bits -= total_reserved_bits;
	for (long i = 0; i < k_packet_channel_count; i++)
		stream_initialize(&streams[i], buffers[i], k_replication_channel_buffer_size, _bitstream_mode_writing);

	// Try the highest priorities first. Charge only the bits each writer keeps.
	if (sequence != NONE)
	{
		for (long i = 0; i < total; i++)
		{
			long *priority_field =
				&candidate_storage[i].words[offsetof(s_replication_update_candidate, priority) / sizeof(long)];
			long channel_index = CANDIDATE_FIELD(priority_field, channel_index);
			if (CANDIDATE_FIELD(priority_field, size) <= remaining_bits)
			{
				c_replication_entity_channel *child = (c_replication_entity_channel *)children[channel_index];
				s_bitstream *stream = &streams[channel_index];
				if (child != 0)
				{
					// Reserve the part of the channel buffer beyond the packet's remaining budget.
					long start_bit = stream->bit_position;
					child->write_item(CANDIDATE_FIELD(priority_field, index), CANDIDATE_FIELD(priority_field, entity_operation),
						observers, sequence, (long)stream,
						(stream->size_in_bytes << k_bits_per_byte_shift) - start_bit - remaining_bits);
					remaining_bits += start_bit - stream->bit_position;
					if (remaining_bits <= 0)
						break;
				}
			}
			else
				budget_limited = true;
		}
	}

	// Finish even the empty channels so the reader can find the next one.
	for (long i = 0; i < k_packet_channel_count; i++)
	{
		c_replication_entity_channel *channel = (c_replication_entity_channel *)children[i];
		if (channel)
			channel->write_terminator(sequence, &streams[i]);
	}

	// Append events, entities and controls in that order, regardless of priority.
	for (long i = 0; i < k_packet_channel_count; i++)
	{
		if (children[i] != 0)
			bitstream_finish_and_append(&streams[i], out);
	}
	return budget_limited;
}

/* The slot at a place in the table counted in bytes. packet_retired works out that place once and reads the slot
   several times through it, to match the original's code. */
#define SLOT_AT_BYTE_OFFSET(table, offset) ((s_replication_entity_slot *)((byte *)(table)->slots + (offset)))

/* Takes an update that is about to be freed out of the list of updates of its entity. */
static inline void sent_update_unlink(s_replication_sent_packet *first, s_replication_sent_packet *stop, long handle,
	s_replication_sent_update *update)
{
	s_replication_sent_packet *other = first;
	while (other != 0 && other != stop)
	{
		s_replication_sent_update *candidate = other->updates;
		other = other->next;
		for (; candidate != 0; candidate = candidate->next)
		{
			if (candidate->handle == handle && candidate->later == update)
			{
				candidate->later = update->later;
				return;
			}
		}
	}
}

// Handles the delivery or loss of the packet with this key and frees its records. An unknown key does nothing.
// Lost creations and deletions wait to be sent again, but a creation gives way to a deletion that waits already.
// Of the lost fields, only those that no later packet still in flight carries are sent again.
// On delivery, the last channel to confirm a deletion releases the entity.
// @retail 0x992d0
void c_replication_entity_channel::packet_retired(long key, bool is_delivered)
{
	// Only link advances. sent_update_unlink scans from the head to relink updates in earlier packets.
	s_replication_sent_packet **head_link = &sent_packets;
	s_replication_sent_packet **link = &sent_packets;
	s_replication_sent_packet *packet = *link;
	while (packet != 0)
	{
		if (packet->key == key)
		{
			/* The updates that the packet carried. Lost fields may already be in a later packet. */
			s_replication_sent_update *update = packet->updates;
			if (update != 0)
			{
				do
				{
					long update_handle = update->handle;
					s_replication_sent_update *next_update = update->next;
					long index = update_handle & k_entity_index_mask;
					s_replication_entity_slot *slot = &table->slots[index];
					if (!is_delivered)
					{
						// Retry only fields that no later packet in flight carries.
						dword fields = update->fields;
						for (s_replication_sent_packet *other = packet->next; other != 0; other = other->next)
						{
							for (s_replication_sent_update *candidate = other->updates; candidate != 0; candidate = candidate->next)
							{
								if (candidate->handle == update_handle)
									fields &= ~candidate->fields;
							}
						}
						if (fields != 0 && entries[index].dirty_fields == 0 && entries[index].state == _replication_entity_known)
						{
							if (!(slot->deletion_views & (1 << view_index)))
								pending_update_count++;
						}
						entries[index].dirty_fields |= fields;
					}
					else
						acknowledged_update_count++;
					sent_update_unlink(*head_link, packet, update_handle, update);
					free_block(update);
					update = next_update;
				}
				while (update != 0);
			}

			/* The creations and deletions that it carried. Lost ones are pending again unless deletion supersedes creation. */
			s_replication_sent_operation *operation = packet->operations;
			if (operation != 0)
			{
				do
				{
					long operation_handle = operation->handle;
					s_replication_sent_operation *next_operation = operation->next;
					long slot_offset = (operation_handle & k_entity_index_mask) * sizeof(s_replication_entity_slot);
					s_replication_entity_slot *slot = SLOT_AT_BYTE_OFFSET(table, slot_offset);
					if (operation->kind == _replication_entity_message_creation)
					{
						if (!is_delivered)
						{
							// A queued deletion supersedes a lost creation.
							if (slot->deletion_views & (1 << view_index))
								replication_entity_set_state(this, operation_handle, _replication_entity_known);
							else
								replication_entity_set_state(this, operation_handle, _replication_entity_awaits_creation);
						}
						else
						{
							replication_entity_set_state(this, operation_handle, _replication_entity_known);
							acknowledged_creation_count++;
						}
					}
					else if (!is_delivered)
						replication_entity_set_state(this, operation_handle, _replication_entity_known);
					else
					{
						replication_entity_set_state(this, operation_handle, _replication_entity_absent);
						// Other channels may still need this slot to send their deletions.
						slot->deletion_views &= ~(1 << view_index);
						s_replication_entity_table *entities = table;
						if (SLOT_AT_BYTE_OFFSET(entities, slot_offset)->deletion_views == 0)
						{
							entities->owner->free_entry(operation_handle);
							byte *flags = &SLOT_AT_BYTE_OFFSET(entities, slot_offset)->flags;
							*flags &= (byte)~_replication_slot_used_flag;
						}
						completed_deletion_count++;
					}
					free_block(operation);
					operation = next_operation;
				}
				while (operation != 0);
			}

			// Unlink the packet after settling all its records.
			*link = packet->next;
			free_block(packet);
			return;
		}
		link = &packet->next;
		packet = *link;
	}
}

// Reads entity messages into blocks until the one that ends them, and returns an e_replication_read_error.
// An update must match a handle already known to this channel. The caller applies the blocks only if all channels
// succeed and must release unclaimed payloads even on error.
// @retail 0x98cf0
long c_replication_entity_channel::read_blocks(dword key, s_bitstream *stream, long max_blocks, s_replication_entity_block *blocks, long *count_out)
{
	long error = _replication_read_ok;
	long count = 0;
	if (has_allocation_error)
		error = _replication_read_failed;
	else
	{
		s_replication_entity_block *cursor = blocks;
		do
		{
			// A terminator needs no block. Only chain messages carry a length.
			dword type = bitstream_read_number(stream, k_replication_entity_message_bits);
			long handle_count;
			if (type >= k_replication_entity_message_count)
			{
				error = _replication_read_bad_data;
				break;
			}
			if (type != _replication_entity_message_end)
			{
				if (type > _replication_entity_message_deletion && type <= _replication_entity_message_chain_deletion)
				{
					handle_count = bitstream_read_number(stream, k_replication_chain_length_bits) +
						k_minimum_replication_chain_length;
					if (handle_count < 1 || handle_count > k_maximum_replication_chain_length)
					{
						error = _replication_read_bad_data;
						break;
					}
				}
				else
					handle_count = 1;
			}
			else
				handle_count = 0;
			if (error != _replication_read_ok)
				break;
			if (count >= max_blocks && handle_count > 0)
			{
				error = _replication_read_bad_data;
				break;
			}
			if (handle_count == 0)
				break;

			// Collect the handles and payloads of this message before publishing the block.
			s_replication_entity_block_info info;
			s_replication_entity_block_data received;
			memset(&info, 0, sizeof(info));
			info.count = handle_count;
			long payload_count = 0;
			for (long member = 0; member < handle_count; member++)
			{
				if (error != _replication_read_ok)
					break;
				dword slot_bits = bitstream_read_number(stream, k_entity_index_bits);
				dword handle = slot_bits | ((byte)bitstream_read_number(stream,
					k_entity_salt_bits) << k_entity_salt_shift);
				long index = handle & k_entity_index_mask;
				info.handles[member] = handle;
				switch (type)
				{
				case _replication_entity_message_creation:
				case _replication_entity_message_chain_creation:
					error = table->owner->read_creation(handle, &info.entity_type_list[member], &info.update_masks[member],
						k_replication_payload_capacity, &payload_count, received.payloads, stream);
					break;
				case _replication_entity_message_deletion:
				case _replication_entity_message_chain_deletion:
					break;
				case _replication_entity_message_update:
					// An update must name the current occupant, including its salt.
					if (entries[index].handle == (long)handle && entries[index].state == _replication_entity_known)
					{
						s_replication_entity_table *entities = table;
						error = entities->owner->read_update(handle, info.update_masks,
							k_replication_payload_capacity, &payload_count, received.payloads, stream);
					}
					else
						error = _replication_read_failed;
					break;
				default:
					error = _replication_read_bad_data;
					break;
				}
			}

			/* Keep the block under its first handle, that of a single entity or of the head of a chain, or give back the
			   data that was read before the error. */
			if (error == _replication_read_ok)
			{
				count++;
				s_replication_entity_block *block = cursor;
				cursor++;
				block->type = type;
				block->first_handle = info.handles[0];
				block->info = info;
				block->count = payload_count;
				block->data = received;
			}
			else
			{
				// This partial block will never reach the packet cleanup.
				for (long payload_index = 0; payload_index < payload_count; payload_index++)
				{
					if (received.payloads[payload_index].block != 0)
					{
						free_block(received.payloads[payload_index].block);
						received.payloads[payload_index].block = 0;
					}
				}
			}
		}
		while (error == _replication_read_ok);
	}
	*count_out = count;
	return error;
}
