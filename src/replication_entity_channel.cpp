// Ranks entity changes for each packet and tracks them until delivery or loss.
// The packet client shares the available bits among all three channels.

#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_entity_channel.h"
#include <stdlib.h>
#include <string.h>
#include "replication_entity_table.h"
#include "bitstream_vectors.h"

// @flags /O2 /arch:SSE /Gr

// Offers creations, deletions and updates that have positive priority, as s_replication_update_candidate.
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
				if (entries[index].state)
				{
					long handle = entries[index].handle;
					s_replication_entity_table *entities = table;
					s_replication_entity_slot *slot = &entities->slots[handle & k_entity_index_mask];
					long type;
					long handles_count;
					real priority;
					long size;
					/* An entity that the other machine does not know yet has to be created there. */
					if (entries[index].state == _replication_entity_awaits_creation)
					{
						if (slot->flags & _replication_slot_chain_head_flag)
						{
							long handles[k_maximum_replication_chain_length];
							bool blocked = false;
							type = _replication_entity_message_chain_creation;
							handles_count = replication_table_get_chain(table, handle, handles);
							priority = 0.0f;
							size = 0;
							for (long i = 0; i < handles_count; i++)
							{
								real item_priority;
								long item_size;
								s_replication_entity_table *entities = table;

								entities->owner->creation_relevance(handles[i],
									entries[handles[i] & k_entity_index_mask].dirty_fields, observers,
									&item_priority, &item_size);
								if (item_priority > 0.0f)
									priority = priority > item_priority ? priority : item_priority;
								else
									blocked = true;
								size += item_size;
							}
							if (blocked)
								priority = 0.0f;
						}
						else
						{
							if (slot->flags & _replication_slot_chain_member_flag)
								continue;
							type = _replication_entity_message_creation;
							handles_count = 1;
							entities->owner->creation_relevance(handle, entries[index].dirty_fields, observers, &priority, &size);
						}
					}
					/* One that it knows is deleted or brought up to date. */
					else if (entries[index].state == _replication_entity_known)
					{
						if (slot->deletion_views & (1 << view_index))
						{
							if (slot->flags & _replication_slot_chain_head_flag)
							{
								long handles[k_maximum_replication_chain_length];
								bool blocked = false;
								type = _replication_entity_message_chain_deletion;
								handles_count = replication_table_get_chain(table, handle, handles);
								priority = 0.0f;
								size = 0;
								for (long i = 0; i < handles_count; i++)
								{
									real item_priority;
									s_replication_entity_table *entities = table;

									entities->owner->deletion_relevance(handles[i], observers, &item_priority);
									if (item_priority > 0.0f)
										priority = priority > item_priority ? priority : item_priority;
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
								type = _replication_entity_message_deletion;
								handles_count = 1;
								entities->owner->deletion_relevance(handle, observers, &priority);
								size = 0;
							}
						}
						else
						{
							if (!entries[index].dirty_fields)
								continue;
							type = _replication_entity_message_update;
							handles_count = 1;
							entities->owner->update_relevance(handle, entries[index].dirty_fields, entries[index].last_send_time, observers, &priority,
								&size);
						}
					}
					else
						continue;
					/* What nobody there would notice is not offered. */
					if (priority > 0.0f)
					{
						s_replication_update_candidate *out = cursor;
						count++;
						cursor++;
						out->channel_index = *(long *)child_index;
						out->index = index;
						out->priority = priority;
						out->entity_operation = type;
						out->size = size + (k_entity_index_bits + k_entity_salt_bits) * handles_count +
							k_replication_entity_message_bits + (handles_count > 1 ? k_replication_chain_length_bits : 0);
					}
				}
			}
		}
	}
	return count;
}

// Makes room for a new entity in the slot of an older one, and tells whether the slot is free now. The salts
// tell which one is newer. The difference of the salts is adjusted to -7 to 15, and from -7 to -4 or 0 to 3 it
// allows the replacement, also of an entity with the same salt. Replacing any member of a chain removes the entire
// old chain.
// @retail 0x991d0
bool replication_entity_replace_older(c_replication_entity_channel *self, long handle, long size, void const *data)
{
	long index = handle & k_entity_index_mask;
	bool result = false;
	if (self->entries[index].state)
	{
		long old_handle = self->entries[index].handle;
		long difference = ((dword)handle >> k_entity_salt_shift) - ((dword)old_handle >> k_entity_salt_shift) +
			k_entity_salt_count;
		if (difference > k_entity_salt_count / 2)
			difference -= k_entity_salt_count;
		if ((difference >= 0 && difference < 4) || difference <= -4)
		{
			self->table->owner->on_entity_replaced(old_handle, handle, size, data);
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

static inline void free_block(void *block)
{
	long info;
	if (!g_network_heap.allocator->allocator->get_info(block, &info))
		info = NONE;
	allocator_globals_release(g_network_heap.allocator, block);
}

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

// A matching remote handle is already known. A local one must be known to the other machine too, with
// no deletion marked.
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

// Keeps the creation in flight until the packet is acknowledged or lost.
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
	self->entries[index].was_creation_sent |= 1;
	replication_entity_set_state(self, handle, _replication_entity_creation_sent);
}

// Keeps the deletion in flight so the slot stays occupied until delivery.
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
		s_replication_sent_update *last = 0;
		for (s_replication_sent_packet *packet = self->sent_packets; packet != 0; packet = packet->next)
		{
			for (s_replication_sent_update *other = packet->updates; other != 0; other = other->next)
			{
				if (other->handle == handle)
				{
					last = other;
					break;
				}
			}
		}
		if (last != 0)
			last->later = update;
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

static __forceinline void replication_node_data_free(void *data)
{
	long info;
	if (!g_network_heap.allocator->allocator->get_info(data, &info))
		info = NONE;
	c_allocator *heap = g_network_heap.allocator->allocator;
	s_allocator_globals *globals = g_network_heap.allocator;
	heap->release(data, NONE);
	if (data != 0)
		globals->count--;
}

// Forgets the packets sent to a machine and takes it off every event, freeing events nobody else waits for.
// @retail 0x96ed0
void replication_event_channel_clear(c_replication_event_channel *self)
{
	s_replication_packet_events *request = self->requests;
	self->requests = 0;
	if (request != 0)
	{
		do
		{
			s_replication_packet_event_link *link = request->links;
			s_replication_packet_events *next_request = request->next;
			if (link != 0)
			{
				do
				{
					s_replication_event_node *node = link->node;
					s_replication_packet_event_link *next = link->next;
					node->done_mask &= ~(1 << self->view_index);
					free_block(link);
					link = next;
				}
				while (link != 0);
			}
			free_block(request);
			request = next_request;
		}
		while (request != 0);
	}

	s_replication_event_node *node = self->owner->head;
	if (node != 0)
	{
		do
		{
			s_replication_event_node *next = node->next;
			dword mask = 1 << self->view_index;
			if (node->active_mask & mask)
			{
				s_replication_event_queue *owner = self->owner;
				node->active_mask &= ~mask;
				if (node->active_mask == 0)
				{
					owner->manager->release_entity_holds(node);

					s_replication_event_node **link = &owner->head;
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
					owner->count--;
					if (node->data != 0)
						replication_node_data_free(node->data);
					free_block(node);
				}
			}
			node = next;
		}
		while (node != 0);
	}
	self->pending = 0;
	self->delivered_event_count = 0;
	self->in_flight_event_count = 0;
}

/* An s_replication_update_candidate as plain longs. */
struct s_priority_entry_raw
{
	long v[sizeof(s_replication_update_candidate) / sizeof(long)];
};

/* A field of a candidate, counted in longs from its priority on. */
#define CANDIDATE_FIELD(priority_field, field) \
	((priority_field)[((long)offsetof(s_replication_update_candidate, field) - \
		(long)offsetof(s_replication_update_candidate, priority)) / (long)sizeof(long)])

/* A field of a stream, counted in longs from size_in_bytes on. */
#define STREAM_FIELD(stream_sizes, field) \
	((stream_sizes)[((long)offsetof(s_bitstream, field) - (long)offsetof(s_bitstream, size_in_bytes)) / (long)sizeof(long)])

enum
{
	k_maximum_replication_candidates = 2000,
	k_replication_candidates_per_packet = 256,
	k_replication_channel_buffer_size = 0x600      /* what one channel can write into a packet, in bytes */
};

// Sorts candidates in descending priority across all channels.
// @retail 0x97a80
int __cdecl replication_item_compare_priority(const void *left, const void *right)
{
	real difference = ((const s_replication_update_candidate *)right)->priority - ((const s_replication_update_candidate *)left)->priority;
	if (difference > 0.0f)
		return 1;
	if (difference < 0.0f)
		return -1;
	return 0;
}

/* Clears the channel buffer. Write mode resets the rollback counts, while read modes check
   for the debug marker in the cleared buffer. */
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
		if (bitstream_read_number(stream, 32) == k_debug_marker)
			stream->error = true;
		else
		{
			stream->bit_position = 0;
			stream->error = false;
		}
	}
}

/* Rounds the channel buffer size up to its byte alignment. Only the written bits go into the packet. */
static __forceinline void bitstream_finish_and_append(s_bitstream *channel_stream, s_bitstream *output)
{
	long *stream_sizes = &channel_stream->size_in_bytes;
	long bit_count = STREAM_FIELD(stream_sizes, bit_position);
	long alignment = STREAM_FIELD(stream_sizes, byte_alignment);
	long byte_count = (bit_count + 7) / 8;
	STREAM_FIELD(stream_sizes, size_in_bytes) = byte_count;
	long remainder = byte_count % alignment;
	if (remainder)
		STREAM_FIELD(stream_sizes, size_in_bytes) = byte_count - remainder + alignment;
	STREAM_FIELD(stream_sizes, mode) = _bitstream_mode_written;
	bitstream_write_buffer(output, (void *)STREAM_FIELD(stream_sizes, data), bit_count);
	output->discarded_bit_count += STREAM_FIELD(stream_sizes, discarded_bit_count);
	output->rollback_count += STREAM_FIELD(stream_sizes, rollback_count);
}

// Writes the changes that matter most into a packet. A candidate that exceeds the remaining bit
// budget sets the return flag but leaves room for smaller candidates. A sequence of NONE writes
// only the channel terminators.
// @retail 0x97ab0
bool c_replication_packet_client::write_packet(long sequence, s_bitstream *out, long client_bits, long reserved_bits)
{
	s_priority_entry_raw list_raw[k_maximum_replication_candidates];
	s_replication_update_candidate *list = (s_replication_update_candidate *)list_raw;
	dword buffers[k_packet_channel_count][k_replication_channel_buffer_size / sizeof(dword)];
	s_bitstream streams[k_packet_channel_count];
	long total = 0;
	bool overflowed = false;

	/* Every channel offers what it has to send. The items that matter most come first. */
	long observers = (long)source->collect_observers();
	for (long i = 0; i < k_packet_channel_count; i++)
	{
		c_replication_entity_channel *child = (c_replication_entity_channel *)children[i];
		if (child != 0 && child->has_pending_work())
			total += child->list_candidates(observers, k_maximum_replication_candidates - total, &list[total]);
	}
	qsort(list, total, sizeof(s_replication_update_candidate), replication_item_compare_priority);
	if (total > k_replication_candidates_per_packet)
		total = k_replication_candidates_per_packet;

	/* Each channel writes into a buffer of its own. The terminators of all channels have their room already. */
	long budget = (out->size_in_bytes << 3) - out->bit_position - reserved_bits;
	long k = 0;
	do
	{
		streams[k].mode = _bitstream_mode_none;
		streams[k].bit_position = 0;
		streams[k].checkpoint_count = 0;
		streams[k].error = false;
		k++;
	}
	while (k < k_packet_channel_count);
	budget -= total_reserved_bits;
	for (long i = 0; i < k_packet_channel_count; i++)
		stream_initialize(&streams[i], buffers[i], k_replication_channel_buffer_size, _bitstream_mode_writing);

	/* Write the items as long as there is room. */
	if (sequence != NONE)
	{
		for (long i = 0; i < total; i++)
		{
			long *priority_field = &list_raw[i].v[offsetof(s_replication_update_candidate, priority) / sizeof(long)];
			long which = CANDIDATE_FIELD(priority_field, channel_index);
			if (CANDIDATE_FIELD(priority_field, size) <= budget)
			{
				c_replication_entity_channel *child = (c_replication_entity_channel *)children[which];
				s_bitstream *stream = &streams[which];
				if (child != 0)
				{
					long before = stream->bit_position;
					child->write_item(CANDIDATE_FIELD(priority_field, index), CANDIDATE_FIELD(priority_field, entity_operation),
						observers, sequence, (long)stream, (stream->size_in_bytes << 3) - before - budget);
					budget += before - stream->bit_position;
					if (budget <= 0)
						break;
				}
			}
			else
				overflowed = true;
		}
	}

	/* End the parts of all channels and put them into the packet one after the other. */
	for (long i = 0; i < k_packet_channel_count; i++)
	{
		c_replication_entity_channel *channel = (c_replication_entity_channel *)children[i];
		if (channel)
			channel->write_terminator(sequence, &streams[i]);
	}

	for (long i = 0; i < k_packet_channel_count; i++)
	{
		if (children[i] != 0)
			bitstream_finish_and_append(&streams[i], out);
	}
	return overflowed;
}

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

// Settles the packet with this key. On loss, restores only the fields that no later packet
// still in flight carries. On delivery, the last channel to confirm a deletion releases the entity.
// @retail 0x992d0
void c_replication_entity_channel::packet_retired(long key, bool is_delivered)
{
	s_replication_sent_packet **head_link = &sent_packets;
	s_replication_sent_packet **link = &sent_packets;
	s_replication_sent_packet *packet = *link;
	while (packet != 0)
	{
		if (packet->key == key)
		{
			/* The updates that the packet carried. The fields of a lost one have to be sent again. */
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

			/* The creations and deletions that it carried. */
			s_replication_sent_operation *operation = packet->operations;
			if (operation != 0)
			{
				do
				{
					long operation_handle = operation->handle;
					s_replication_sent_operation *next_operation = operation->next;
					long offset = (operation_handle & k_entity_index_mask) * sizeof(s_replication_entity_slot);
					s_replication_entity_slot *slot = (s_replication_entity_slot *)((byte *)table->slots + offset);
					if (operation->kind == _replication_entity_message_creation)
					{
						if (!is_delivered)
						{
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
						slot->deletion_views &= ~(1 << view_index);
						s_replication_entity_table *entities = table;
						if (((s_replication_entity_slot *)((byte *)entities->slots + offset))->deletion_views == 0)
						{
							entities->owner->free_entry(operation_handle);
							byte *flags = (byte *)entities->slots + offset;
							*flags &= (byte)~_replication_slot_used_flag;
						}
						completed_deletion_count++;
					}
					free_block(operation);
					operation = next_operation;
				}
				while (operation != 0);
			}

			*link = packet->next;
			free_block(packet);
			return;
		}
		link = &packet->next;
		packet = *link;
	}
}

// Reads entity messages until the one that ends them, and returns an e_replication_read_error. An update must match a
// handle already known to this channel. The blocks are applied later, by apply_block.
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
			/* the kind of the message, and how many entities it is about */
			dword type = bitstream_read_number(stream, k_replication_entity_message_bits);
			long n;
			if (type >= k_replication_entity_message_count)
			{
				error = _replication_read_bad_data;
				break;
			}
			if (type != _replication_entity_message_end)
			{
				if (type > _replication_entity_message_deletion && type <= _replication_entity_message_chain_deletion)
				{
					n = bitstream_read_number(stream, k_replication_chain_length_bits) + 2;
					if (n < 1 || n > k_maximum_replication_chain_length)
					{
						error = _replication_read_bad_data;
						break;
					}
				}
				else
					n = 1;
			}
			else
				n = 0;
			if (error != 0)
				break;
			if (count >= max_blocks && n > 0)
			{
				error = _replication_read_bad_data;
				break;
			}
			if (n == 0)
				break;

			/* the handle of each entity and its data */
			s_replication_entity_block_info info;
			s_replication_entity_block_data data;
			memset(&info, 0, sizeof(info));
			info.count = n;
			long produced = 0;
			for (long i = 0; i < n; i++)
			{
				if (error != 0)
					break;
				dword low = bitstream_read_number(stream, k_entity_index_bits);
				dword item = low | ((byte)bitstream_read_number(stream,
					k_entity_salt_bits) << k_entity_salt_shift);
				long index = item & k_entity_index_mask;
				info.handles[i] = item;
				switch (type)
				{
				case _replication_entity_message_creation:
				case _replication_entity_message_chain_creation:
					error = table->owner->read_creation(item, &info.creation_sizes[i], &info.update_values[i],
						k_replication_payload_capacity, &produced, data.v, stream);
					break;
				case _replication_entity_message_deletion:
				case _replication_entity_message_chain_deletion:
					break;
				case _replication_entity_message_update:
					if (entries[index].handle == (long)item && entries[index].state == _replication_entity_known)
					{
						s_replication_entity_table *entities = table;
						error = entities->owner->read_update(item, info.update_values, k_replication_payload_capacity, &produced,
							data.v, stream);
					}
					else
						error = _replication_read_failed;
					break;
				default:
					error = _replication_read_bad_data;
					break;
				}
			}

			/* Keep the block, or give back the data that was read before the error. */
			if (error == 0)
			{
				count++;
				s_replication_entity_block *block = cursor;
				cursor++;
				block->type = type;
				block->index = info.handles[0];
				block->info = info;
				block->count = produced;
				block->data = data;
			}
			else
			{
				for (long k = 0; k < produced; k++)
				{
					if (data.v[k * 2 + 1] != 0)
					{
						free_block(data.v[k * 2 + 1]);
						data.v[k * 2 + 1] = 0;
					}
				}
			}
		}
		while (error == 0);
	}
	*count_out = count;
	return error;
}
