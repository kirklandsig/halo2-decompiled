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

// Offers creations, deletions and updates that have positive priority.
// Chain creation and deletion use the highest member priority, but any nonpositive member blocks them.
// @retail 0x98150
long c_replication_entity_channel::v1(long observers, long max_count, void *output)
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
					s_handle_peers *peers = table;
					s_handle_peer *peer = &peers->peers[handle & k_entity_index_mask];
					long type;
					long handles_count;
					real priority;
					long size;
					if (entries[index].state == _replication_entity_awaits_creation)
					{
						if (peer->flags & _replication_slot_chain_head_flag)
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
								s_handle_peers *chain_peers = table;

								chain_peers->owner->creation_relevance(handles[i],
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
							if (peer->flags & _replication_slot_chain_member_flag)
								continue;
							type = _replication_entity_message_creation;
							handles_count = 1;
							peers->owner->creation_relevance(handle, entries[index].dirty_fields, observers, &priority, &size);
						}
					}
					else if (entries[index].state == _replication_entity_known)
					{
						if (peer->mask & (1 << shift))
						{
							if (peer->flags & _replication_slot_chain_head_flag)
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
									s_handle_peers *chain_peers = table;

									chain_peers->owner->deletion_relevance(handles[i], observers, &item_priority);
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
								if (peer->flags & _replication_slot_chain_member_flag)
									continue;
								type = _replication_entity_message_deletion;
								handles_count = 1;
								peers->owner->deletion_relevance(handle, observers, &priority);
								size = 0;
							}
						}
						else
						{
							if (!entries[index].dirty_fields)
								continue;
							type = _replication_entity_message_update;
							handles_count = 1;
							peers->owner->update_relevance(handle, entries[index].dirty_fields, entries[index].last_send_time, observers, &priority,
								&size);
						}
					}
					else
						continue;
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
// allows the replacement, also of an entity with the same salt. Replacing any member of a chain removes the entire old chain.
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
			s_handle_peers *peers = self->table;
			byte flags = peers->peers[old_handle & k_entity_index_mask].flags;
			if ((bool)((flags >> k_replication_slot_chain_head_bit) & 1) || (flags & _replication_slot_chain_member_flag))
			{
				long handles[k_maximum_replication_chain_length];
				long count;
				if ((bool)((flags >> k_replication_slot_chain_head_bit) & 1))
					count = replication_table_get_chain(peers, old_handle, handles);
				else
					count = replication_table_find_in_chains(peers, handles, old_handle);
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
			result = !self->table->peers[index].is_locally_owned ||
				(self->entries[index].state == _replication_entity_known &&
				!self->table->peers[index].is_marked_for_deletion);
	}
	return result;
}

// Queues the deletion of an entity for the other machine, or drops it if its creation was never sent.
// @retail 0x995c0
void replication_entity_queue_deletion(c_replication_entity_channel *self, long handle)
{
	long index = handle & k_entity_index_mask;
	s_handle_peer *peer = &self->table->peers[index];
	s_handle_entry *entry = &self->entries[index];
	if (self->entries[index].state == _replication_entity_awaits_creation &&
		!(self->entries[index].was_creation_sent & self->entries[index].state))
	{
		replication_entity_set_state(self, handle, _replication_entity_absent);
		self->completed_deletion_count++;
		return;
	}
	if (self->entries[index].state == _replication_entity_awaits_creation)
		replication_entity_set_state(self, handle, _replication_entity_known);
	peer->mask |= (word)(1 << self->shift);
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
	s_handle_item *item = new s_handle_item;
	long index = handle & k_entity_index_mask;
	if (item != 0)
	{
		item->next = self->node->items;
		self->node->items = item;
		item->handle = handle;
		item->kind = _replication_entity_message_creation;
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
	s_handle_item *item = new s_handle_item;
	if (item != 0)
	{
		item->next = self->node->items;
		self->node->items = item;
		item->handle = handle;
		item->kind = _replication_entity_message_deletion;
	}
	else
		self->has_allocation_error = true;
	replication_entity_set_state(self, handle, _replication_entity_deletion_sent);
}

// Moves the sent fields out of the pending mask and records them for recovery if the packet is lost.
// @retail 0x98bf0
void replication_entity_record_update_sent(long handle, c_replication_entity_channel *self, dword mask)
{
	s_handle_record *record = new s_handle_record;
	long index = handle & k_entity_index_mask;
	if (record != 0)
	{
		record->next = self->node->records;
		self->node->records = record;
		s_handle_record *found = 0;
		for (s_handle_node *node = self->head; node != 0; node = node->next)
		{
			for (s_handle_record *other = node->records; other != 0; other = other->next)
			{
				if (other->handle == handle)
				{
					found = other;
					break;
				}
			}
		}
		if (found != 0)
			found->link = record;
		record->handle = handle;
		record->mask = mask;
		record->link = 0;
	}
	else
		self->has_allocation_error = true;
	self->entries[index].dirty_fields &= ~mask;
	self->entries[index].last_send_time = time_now();
	if (self->entries[index].state == _replication_entity_known && self->entries[index].dirty_fields == 0)
		self->pending_update_count--;
}

/* The event queue shares each event among the machines that still need it. */
struct s_sender_node;

class c_sender_manager
{
public:
	virtual void v0() = 0;
	virtual void v1() = 0;
	virtual void v2() = 0;
	virtual void v3(s_sender_node *node) = 0;
};

struct s_sender_node
{
	byte unknown00[0x18];
	void *block;
	byte unknown1c[4];
	dword active_mask;
	dword done_mask;
	s_sender_node *next;
};

struct s_sender_owner
{
	byte unknown00[4];
	c_sender_manager *manager;
	byte unknown08[0x40];
	long count;
	s_sender_node *head;
};

struct s_sender_link
{
	s_sender_node *node;
	s_sender_link *next;
};

struct s_sender_request
{
	long key;
	s_sender_link *links;
	s_sender_request *next;
};

struct s_sender
{
	byte unknown00[0xc];
	long view_index;
	s_sender_request *requests;
	long request_count;
	s_sender_owner *owner;
	long delivered_event_count;
	long pending;
	long in_flight_event_count;
};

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
void replication_event_channel_clear(s_sender *self)
{
	s_sender_request *request = self->requests;
	self->requests = 0;
	if (request != 0)
	{
		do
		{
			s_sender_link *link = request->links;
			s_sender_request *next_request = request->next;
			if (link != 0)
			{
				do
				{
					s_sender_node *node = link->node;
					s_sender_link *next = link->next;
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

	s_sender_node *node = self->owner->head;
	if (node != 0)
	{
		do
		{
			s_sender_node *next = node->next;
			dword mask = 1 << self->view_index;
			if (node->active_mask & mask)
			{
				s_sender_owner *owner = self->owner;
				node->active_mask &= ~mask;
				if (node->active_mask == 0)
				{
					owner->manager->v3(node);

					s_sender_node **link = &owner->head;
					if (*link != 0)
					{
						do
						{
							s_sender_node *current = *link;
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
					if (node->block != 0)
						replication_node_data_free(node->block);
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
int __cdecl replication_item_compare_priority(const void *a, const void *b)
{
	real difference = ((const s_replication_update_candidate *)b)->priority - ((const s_replication_update_candidate *)a)->priority;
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
bool c_replication_packet_client::v4(long sequence, s_bitstream *out, long client_bits, long reserved_bits)
{
	s_priority_entry_raw list_raw[k_maximum_replication_candidates];
	s_replication_update_candidate *list = (s_replication_update_candidate *)list_raw;
	dword buffers[k_replication_packet_channel_count][k_replication_channel_buffer_size / sizeof(dword)];
	s_bitstream streams[k_replication_packet_channel_count];
	long total = 0;
	bool overflowed = false;
	long source_value = ((c_handle_source *)source)->v0();
	for (long i = 0; i < k_replication_packet_channel_count; i++)
	{
		c_replication_entity_channel *child = (c_replication_entity_channel *)children[i];
		if (child != 0 && child->v0())
			total += child->v1(source_value, k_maximum_replication_candidates - total, &list[total]);
	}
	qsort(list, total, sizeof(s_replication_update_candidate), replication_item_compare_priority);
	if (total > k_replication_candidates_per_packet)
		total = k_replication_candidates_per_packet;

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
	while (k < k_replication_packet_channel_count);
	budget -= total_reserved_bits;
	for (long i = 0; i < k_replication_packet_channel_count; i++)
		stream_initialize(&streams[i], buffers[i], k_replication_channel_buffer_size, _bitstream_mode_writing);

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
					child->v3(CANDIDATE_FIELD(priority_field, index), CANDIDATE_FIELD(priority_field, entity_operation),
						source_value, sequence, (long)stream, (stream->size_in_bytes << 3) - before - budget);
					budget += before - stream->bit_position;
					if (budget <= 0)
						break;
				}
			}
			else
				overflowed = true;
		}
	}

	for (long i = 0; i < k_replication_packet_channel_count; i++)
	{
		c_replication_entity_channel *channel = (c_replication_entity_channel *)children[i];
		if (channel)
			channel->v4(sequence, &streams[i]);
	}

	for (long i = 0; i < k_replication_packet_channel_count; i++)
	{
		if (children[i] != 0)
			bitstream_finish_and_append(&streams[i], out);
	}
	return overflowed;
}

/* Redirects an earlier update past the record that is about to be freed. */
static inline void records_relink(s_handle_node *head, s_handle_node *stop, long handle, s_handle_record *record)
{
	s_handle_node *other = head;
	while (other != 0 && other != stop)
	{
		s_handle_record *candidate = other->records;
		other = other->next;
		for (; candidate != 0; candidate = candidate->next)
		{
			if (candidate->handle == handle && candidate->link == record)
			{
				candidate->link = record->link;
				return;
			}
		}
	}
}

// Settles the packet identified by handle. On loss, restores only the fields that no later packet
// still in flight carries. On delivery, the last channel to confirm a deletion releases the entity.
// @retail 0x992d0
void c_replication_entity_channel::v8(long handle, bool flag)
{
	s_handle_node **head_link = &head;
	s_handle_node **link = &head;
	s_handle_node *node = *link;
	while (node != 0)
	{
		if (node->handle == handle)
		{
			s_handle_record *record = node->records;
			if (record != 0)
			{
				do
				{
					long record_handle = record->handle;
					s_handle_record *next_record = record->next;
					long index = record_handle & k_entity_index_mask;
					s_handle_peer *peer = &table->peers[index];
					if (!flag)
					{
						dword mask = record->mask;
						for (s_handle_node *other = node->next; other != 0; other = other->next)
						{
							for (s_handle_record *candidate = other->records; candidate != 0; candidate = candidate->next)
							{
								if (candidate->handle == record_handle)
									mask &= ~candidate->mask;
							}
						}
						if (mask != 0 && entries[index].dirty_fields == 0 && entries[index].state == _replication_entity_known)
						{
							if (!(peer->mask & (1 << shift)))
								pending_update_count++;
						}
						entries[index].dirty_fields |= mask;
					}
					else
						acknowledged_update_count++;
					records_relink(*head_link, node, record_handle, record);
					free_block(record);
					record = next_record;
				}
				while (record != 0);
			}

			s_handle_item *item = node->items;
			if (item != 0)
			{
				do
				{
					long item_handle = item->handle;
					s_handle_item *next_item = item->next;
					long offset = (item_handle & k_entity_index_mask) * sizeof(s_handle_peer);
					s_handle_peer *peer = (s_handle_peer *)((byte *)table->peers + offset);
					if (item->kind == _replication_entity_message_creation)
					{
						if (!flag)
						{
							if (peer->mask & (1 << shift))
								replication_entity_set_state(this, item_handle, _replication_entity_known);
							else
								replication_entity_set_state(this, item_handle, _replication_entity_awaits_creation);
						}
						else
						{
							replication_entity_set_state(this, item_handle, _replication_entity_known);
							acknowledged_creation_count++;
						}
					}
					else if (!flag)
						replication_entity_set_state(this, item_handle, _replication_entity_known);
					else
					{
						replication_entity_set_state(this, item_handle, _replication_entity_absent);
						peer->mask &= ~(1 << shift);
						s_handle_peers *peers = table;
						if (((s_handle_peer *)((byte *)peers->peers + offset))->mask == 0)
						{
							peers->owner->free_entry(item_handle);
							byte *flags = (byte *)peers->peers + offset;
							*flags &= (byte)~_replication_slot_used_flag;
						}
						completed_deletion_count++;
					}
					free_block(item);
					item = next_item;
				}
				while (item != 0);
			}

			*link = node->next;
			free_block(node);
			return;
		}
		link = &node->next;
		node = *link;
	}
}

// Reads entity messages until the one that ends them, and returns an e_replication_read_error. An update must match a handle already known to this channel.
// @retail 0x98cf0
long c_replication_entity_channel::v5(dword key, s_bitstream *stream, long max_blocks, s_handle_block *blocks, long *count_out)
{
	long error = _replication_read_ok;
	long count = 0;
	if (has_allocation_error)
		error = _replication_read_failed;
	else
	{
		s_handle_block *cursor = blocks;
		do
		{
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

			s_handle_block_info info;
			s_handle_block_data data;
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
				info.items[i] = item;
				switch (type)
				{
				case _replication_entity_message_creation:
				case _replication_entity_message_chain_creation:
					error = table->owner->read_creation(item, &info.b[i], &info.c[i],
						k_replication_payload_capacity, &produced, data.v, stream);
					break;
				case _replication_entity_message_deletion:
				case _replication_entity_message_chain_deletion:
					break;
				case _replication_entity_message_update:
					if (entries[index].handle == (long)item && entries[index].state == _replication_entity_known)
					{
						s_handle_peers *peers = table;
						error = peers->owner->read_update(item, info.c, k_replication_payload_capacity, &produced,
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

			if (error == 0)
			{
				count++;
				s_handle_block *block = cursor;
				cursor++;
				block->type = type;
				block->index = info.items[0];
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
