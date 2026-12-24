// Ranks entity changes for each packet and tracks them until delivery or loss.
// The packet client shares the available bits among all three channels.

#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_entity_channel.h"
#include <stdlib.h>
#include <string.h>

// @flags /O2 /arch:SSE /Gr

long replication_table_get_chain(s_handle_peers *peers, long handle, long *handles);
long replication_table_find_in_chains(s_handle_peers *peers, long *handles, long handle);
void replication_table_release(s_handle_peers *peers, long handle);
void replication_table_release_chain(s_handle_peers *peers, long count, long const *handles);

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
					s_handle_peer *peer = &peers->peers[handle & 0x3ff];
					long type;
					long handles_count;
					real priority;
					long size;
					if (entries[index].state == 1)
					{
						if (peer->flags & 8)
						{
							long handles[4];
							bool blocked = false;
							type = 3;
							handles_count = replication_table_get_chain(table, handle, handles);
							priority = 0.0f;
							size = 0;
							for (long i = 0; i < handles_count; i++)
							{
								real item_priority;
								long item_size;
								s_handle_peers *chain_peers = table;

								chain_peers->owner->v3(handles[i], entries[handles[i] & 0x3ff].dirty_fields, observers, &item_priority, &item_size);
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
							if (peer->flags & 0x10)
								continue;
							type = 1;
							handles_count = 1;
							peers->owner->v3(handle, entries[index].dirty_fields, observers, &priority, &size);
						}
					}
					else if (entries[index].state == 3)
					{
						if (peer->mask & (1 << shift))
						{
							if (peer->flags & 8)
							{
								long handles[4];
								bool blocked = false;
								type = 4;
								handles_count = replication_table_get_chain(table, handle, handles);
								priority = 0.0f;
								size = 0;
								for (long i = 0; i < handles_count; i++)
								{
									real item_priority;
									s_handle_peers *chain_peers = table;

									chain_peers->owner->v9(handles[i], observers, &item_priority);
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
								if (peer->flags & 0x10)
									continue;
								type = 2;
								handles_count = 1;
								peers->owner->v9(handle, observers, &priority);
								size = 0;
							}
						}
						else
						{
							if (!entries[index].dirty_fields)
								continue;
							type = 5;
							handles_count = 1;
							peers->owner->v8(handle, entries[index].dirty_fields, entries[index].last_send_time, observers, &priority,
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
						out->size = size + 14 * handles_count + 3 + (handles_count > 1 ? 2 : 0);
					}
				}
			}
		}
	}
	return count;
}

// Subtracts the old four-bit sequence from the new one, adding 16 only for differences of -8 or less.
// The adjusted range is -7 to 15. Values from -7 to -4 or 0 to 3 allow replacement, including a tie.
// Replacing any member of a chain removes the entire old chain.
// @retail 0x991d0
bool replication_entity_replace_older(c_replication_entity_channel *self, long handle, long size, void const *data)
{
	long index = handle & 0x3ff;
	bool result = false;
	if (self->entries[index].state)
	{
		long old_handle = self->entries[index].handle;
		long difference = ((dword)handle >> 28) - ((dword)old_handle >> 28) + 16;
		if (difference > 8)
			difference -= 16;
		if ((difference >= 0 && difference < 4) || difference <= -4)
		{
			self->table->owner->v11(old_handle, handle, size, data);
			s_handle_peers *peers = self->table;
			byte flags = peers->peers[old_handle & 0x3ff].flags;
			if ((bool)((flags >> 3) & 1) || (flags & 0x10))
			{
				long handles[4];
				long count;
				if ((bool)((flags >> 3) & 1))
					count = replication_table_get_chain(peers, old_handle, handles);
				else
					count = replication_table_find_in_chains(peers, handles, old_handle);
				for (long i = 0; i < count; i++)
					replication_entity_set_state(self, handles[i], 0);
				replication_table_release_chain(self->table, count, handles);
			}
			else
			{
				replication_entity_set_state(self, old_handle, 0);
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
		i = (handle & 0x3ff) + 1;
	long result = NONE;
	for (; i < 0x400; i++)
	{
		if (self->entries[i].state == 1 || self->entries[i].state == 2)
		{
			result = self->entries[i].handle;
			break;
		}
	}
	return result;
}

__declspec(noinline) bool replication_entity_is_known_to_peer(c_replication_entity_channel *self, long handle);

// A matching remote handle is already known. A local handle must be in state 3 with no deletion marked.
// @retail 0x99640
bool replication_entity_is_known_to_peer(c_replication_entity_channel *self, long handle)
{
	long index = handle & 0x3ff;
	bool result = false;
	if (index >= 0 && (dword)index < 0x400)
	{
		if (self->entries[index].handle == handle)
			result = !self->table->peers[index].is_locally_owned || (self->entries[index].state == 3 && !self->table->peers[index].is_marked_for_deletion);
	}
	return result;
}

// Queues the deletion of an entity for the other machine, or drops it if its creation was never sent.
// @retail 0x995c0
void replication_entity_queue_deletion(c_replication_entity_channel *self, long handle)
{
	long index = handle & 0x3ff;
	s_handle_peer *peer = &self->table->peers[index];
	s_handle_entry *entry = &self->entries[index];
	if (self->entries[index].state == 1 && !(self->entries[index].was_creation_sent & self->entries[index].state))
	{
		replication_entity_set_state(self, handle, 0);
		self->completed_deletion_count++;
		return;
	}
	if (self->entries[index].state == 1)
		replication_entity_set_state(self, handle, 3);
	peer->mask |= (word)(1 << self->shift);
	if (entry->state == 3)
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
	long index = handle & 0x3ff;
	if (item != 0)
	{
		item->next = self->node->items;
		self->node->items = item;
		item->handle = handle;
		item->kind = 1;
	}
	else
		self->has_allocation_error = 1;
	self->entries[index].was_creation_sent |= 1;
	replication_entity_set_state(self, handle, 2);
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
		item->kind = 2;
	}
	else
		self->has_allocation_error = 1;
	replication_entity_set_state(self, handle, 4);
}

// Moves the sent fields out of the pending mask and records them for recovery if the packet is lost.
// @retail 0x98bf0
void replication_entity_record_update_sent(long handle, c_replication_entity_channel *self, dword mask)
{
	s_handle_record *record = new s_handle_record;
	long index = handle & 0x3ff;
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
		self->has_allocation_error = 1;
	self->entries[index].dirty_fields &= ~mask;
	self->entries[index].last_send_time = time_now();
	if (self->entries[index].state == 3 && self->entries[index].dirty_fields == 0)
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
	long player;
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
					node->done_mask &= ~(1 << self->player);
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
			dword mask = 1 << self->player;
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
struct s_priority_entry_raw { long v[5]; };

struct s_priority_entry
{
	long child;
	real priority;
	long size;
	long unknown0c;
	long index;
};

// Sorts candidates in descending priority across all channels.
// @retail 0x97a80
int __cdecl replication_item_compare_priority(const void *a, const void *b)
{
	real difference = ((const s_priority_entry *)b)->priority - ((const s_priority_entry *)a)->priority;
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
	if (stream->mode == 1)
	{
		stream->discarded_bit_count = 0;
		stream->rollback_count = 0;
	}
	else if (stream->mode == 3 || stream->mode == 4)
	{
		if (bitstream_read_number(stream, 0x20) == 0x64656267)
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
	long *size_field = &channel_stream->size_in_bytes;
	long bit_count = size_field[3];
	long alignment = size_field[1];
	long byte_count = (bit_count + 7) / 8;
	size_field[0] = byte_count;
	long remainder = byte_count % alignment;
	if (remainder)
		size_field[0] = byte_count - remainder + alignment;
	size_field[2] = 2;
	bitstream_write_buffer(output, (void *)size_field[-1], bit_count);
	output->discarded_bit_count += size_field[10];
	output->rollback_count += size_field[11];
}

// Considers the top 256 of up to 2000 candidates. A candidate that exceeds the remaining bit
// budget sets the return flag but leaves room for smaller candidates. A sequence of NONE writes
// only the channel terminators.
// @retail 0x97ab0
bool c_replication_packet_client::v4(long sequence, s_bitstream *out, long client_bits, long reserved_bits)
{
	s_priority_entry_raw list_raw[2000];
	s_priority_entry *list = (s_priority_entry *)list_raw;
	dword buffers[3][0x180];
	s_bitstream streams[3];
	long total = 0;
	bool overflowed = false;
	long source_value = ((c_handle_source *)source)->v0();
	for (long i = 0; i < 3; i++)
	{
		c_replication_entity_channel *child = (c_replication_entity_channel *)children[i];
		if (child != 0 && child->v0())
			total += child->v1(source_value, 2000 - total, &list[total]);
	}
	qsort(list, total, sizeof(s_priority_entry), replication_item_compare_priority);
	if (total > 0x100)
		total = 0x100;

	long budget = (out->size_in_bytes << 3) - out->bit_position - reserved_bits;
	long k = 0;
	do
	{
		streams[k].mode = 0;
		streams[k].bit_position = 0;
		streams[k].checkpoint_count = 0;
		streams[k].error = false;
		k++;
	}
	while (k < 3);
	budget -= total_reserved_bits;
	for (long i = 0; i < 3; i++)
		stream_initialize(&streams[i], buffers[i], 0x600, 1);

	if (sequence != NONE)
	{
		for (long i = 0; i < total; i++)
		{
			long *priority_field = &list_raw[i].v[1];
			long which = priority_field[-1];
			if (priority_field[1] <= budget)
			{
				c_replication_entity_channel *child = (c_replication_entity_channel *)children[which];
				s_bitstream *stream = &streams[which];
				if (child != 0)
				{
					long before = stream->bit_position;
					child->v3(priority_field[3], priority_field[2], source_value, sequence, (long)stream, (stream->size_in_bytes << 3) - before - budget);
					budget += before - stream->bit_position;
					if (budget <= 0)
						break;
				}
			}
			else
				overflowed = true;
		}
	}

	for (long i = 0; i < 3; i++)
	{
		c_replication_entity_channel *channel = (c_replication_entity_channel *)children[i];
		if (channel)
			channel->v4(sequence, &streams[i]);
	}

	for (long i = 0; i < 3; i++)
	{
		if (children[i] != 0)
			bitstream_finish_and_append(&streams[i], out);
	}	return overflowed;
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
					long index = record_handle & 0x3ff;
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
						if (mask != 0 && entries[index].dirty_fields == 0 && entries[index].state == 3)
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
					long offset = (item_handle & 0x3ff) * sizeof(s_handle_peer);
					s_handle_peer *peer = (s_handle_peer *)((byte *)table->peers + offset);
					if (item->kind == 1)
					{
						if (!flag)
						{
							if (peer->mask & (1 << shift))
								replication_entity_set_state(this, item_handle, 3);
							else
								replication_entity_set_state(this, item_handle, 1);
						}
						else
						{
							replication_entity_set_state(this, item_handle, 3);
							acknowledged_creation_count++;
						}
					}
					else if (!flag)
						replication_entity_set_state(this, item_handle, 3);
					else
					{
						replication_entity_set_state(this, item_handle, 0);
						peer->mask &= ~(1 << shift);
						s_handle_peers *peers = table;
						if (((s_handle_peer *)((byte *)peers->peers + offset))->mask == 0)
						{
							peers->owner->v12(item_handle);
							byte *flags = (byte *)peers->peers + offset;
							*flags &= 0xfe;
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

// Reads entity messages until the zero terminator. Each handle uses ten slot bits and four sequence
// bits. An update must match a handle already known to this channel.
// @retail 0x98cf0
long c_replication_entity_channel::v5(dword key, s_bitstream *stream, long max_blocks, s_handle_block *blocks, long *count_out)
{
	long error = 0;
	long count = 0;
	if (has_allocation_error)
		error = 2;
	else
	{
		s_handle_block *cursor = blocks;
		do
		{
			dword type = bitstream_read_number(stream, 3);
			long n;
			if (type >= 6)
			{
				error = 3;
				break;
			}
			if (type != 0)
			{
				if (type > 2 && type <= 4)
				{
					n = bitstream_read_number(stream, 2) + 2;
					if (n < 1 || n > 4)
					{
						error = 3;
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
				error = 3;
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
				dword low = bitstream_read_number(stream, 10);
				dword item = low | ((byte)bitstream_read_number(stream, 4) << 28);
				long index = item & 0x3ff;
				info.items[i] = item;
				switch (type)
				{
				case 1:
				case 3:
					error = table->owner->v1(item, &info.b[i], &info.c[i], 8, &produced, data.v, stream);
					break;
				case 2:
				case 4:
					break;
				case 5:
					if (entries[index].handle == (long)item && entries[index].state == 3)
					{
						s_handle_peers *peers = table;
						error = peers->owner->v6(item, info.c, 8, &produced, data.v, stream);
					}
					else
						error = 2;
					break;
				default:
					error = 3;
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
