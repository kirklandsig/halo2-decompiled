// Writes entity messages and applies received changes. Each message starts with a three-bit kind.
// If a message would use reserved packet space, the writer rolls back the whole message.

#include "base_definitions.h"
#include "globals.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_entity_channel.h"
#include <string.h>

// @flags /O2 /Ob1 /Gr

void replication_entity_record_creation_sent(c_replication_entity_channel *self, long handle);
void replication_entity_record_deletion_sent(c_replication_entity_channel *self, long handle);
void replication_entity_record_update_sent(long handle, c_replication_entity_channel *self, dword mask);
void simulation_write_entity_identifier(long identifier, s_bitstream *stream);

static inline void stream_push_position(s_bitstream *stream)
{
	stream->checkpoints[stream->checkpoint_count] = stream->bit_position;
	stream->checkpoint_count++;
}

static inline bool stream_has_room(s_bitstream *stream, long bits)
{
	return (stream->size_in_bytes << 3) - stream->bit_position >= bits;
}

/* Kind 1 creates an entity and can carry some of its pending field changes. */
// @retail 0x98620
bool replication_entity_write_creation(c_replication_entity_channel *self, s_bitstream *stream, long index, long observers, long reserved_bits)
{
	long handle = self->entries[index].handle;
	long released = 0;
	stream_push_position(stream);
	bitstream_write_number(stream, 1, 3);
	simulation_write_entity_identifier(handle, stream);
	dword pending_fields = self->entries[index].dirty_fields;
	if (self->table->owner->v0(handle, pending_fields, observers, stream, reserved_bits, &released) &&
		(stream->size_in_bytes << 3) - stream->bit_position >= reserved_bits)
	{
		stream->checkpoint_count--;
		replication_entity_record_creation_sent(self, handle);
		if (released)
			replication_entity_record_update_sent(handle, self, released);
		return true;
	}
	stream->bitstream_pop_saved_position(true);
	return false;
}

/* Kind 2 needs only the handle of the entity to delete. */
// @retail 0x986d0
bool replication_entity_write_deletion(c_replication_entity_channel *self, long index, s_bitstream *stream, long reserved_bits)
{
	bool result = false;
	long handle = self->entries[index].handle;
	stream->checkpoints[stream->checkpoint_count] = stream->bit_position;
	stream->checkpoint_count++;
	bitstream_write_number(stream, 2, 3);
	simulation_write_entity_identifier(handle, stream);
	if (stream_has_room(stream, reserved_bits))
	{
		stream->checkpoint_count--;
		replication_entity_record_deletion_sent(self, handle);
		result = true;
	}
	else
		stream->bitstream_pop_saved_position(true);
	return result;
}

/* Kind 3 creates two to four linked entities together. Two bits encode the count minus two. */
// @retail 0x98750
bool replication_entity_write_chain_creation(c_replication_entity_channel *self, s_bitstream *stream, long index, long observers, long reserved_bits)
{
	bool result = true;
	long handles[4];
	long count = 0;
	long handle = self->entries[index].handle;
	s_handle_peers *peers = self->table;
	while (handle != NONE)
	{
		handles[count] = handle;
		handle = peers->peers[handle & 0x3ff].next_entity_index;
		count++;
	}
	long released[4];
	memset(released, 0, sizeof(released));
	stream_push_position(stream);
	bitstream_write_number(stream, 3, 3);
	stream_write_checked(stream, count - 2, 2);
	long i;
	for (i = 0; result && i < count; i++)
	{
		handle = handles[i];
		simulation_write_entity_identifier(handle, stream);
		if (result)
		{
			dword value = self->entries[handle & 0x3ff].dirty_fields;
			s_handle_peers *table = self->table;
			if (table->owner->v0(handle, value, observers, stream, reserved_bits, &released[i]))
			{
				result = true;
				continue;
			}
		}
		result = false;
	}
	if (result && stream_has_room(stream, reserved_bits))
	{
		stream->checkpoint_count--;
		for (i = 0; i < count; i++)
		{
			replication_entity_record_creation_sent(self, handles[i]);
			if (released[i])
				replication_entity_record_update_sent(handles[i], self, released[i]);
		}
		return true;
	}
	stream->bitstream_pop_saved_position(true);
	return false;
}

/* Kind 4 sends the entire chain in the order the receiver must match before deletion. */
// @retail 0x988f0
bool replication_entity_write_chain_deletion(c_replication_entity_channel *self, long index, s_bitstream *stream, long reserved_bits)
{
	bool written = false;
	long handles[4];
	long count = 0;
	s_handle_peers *peers = self->table;
	long handle = self->entries[index].handle;
	while (handle != NONE)
	{
		handles[count] = handle;
		handle = peers->peers[handle & 0x3ff].next_entity_index;
		count++;
	}
	stream->checkpoints[stream->checkpoint_count] = stream->bit_position;
	stream->checkpoint_count++;
	bitstream_write_number(stream, 4, 3);
	stream_write_checked(stream, count - 2, 2);
	long i;
	for (i = 0; i < count; i++)
		simulation_write_entity_identifier(handles[i], stream);
	if (stream_has_room(stream, reserved_bits))
	{
		stream->checkpoint_count--;
		for (i = 0; i < count; i++)
			replication_entity_record_deletion_sent(self, handles[i]);
		written = true;
	}
	else
		stream->bitstream_pop_saved_position(true);
	return written;
}

/* Kind 5 records only the fields the owner actually writes. */
// @retail 0x989f0
bool replication_entity_write_update(c_replication_entity_channel *self, long index, s_bitstream *stream, long observers, long reserved_bits)
{
	long start_bit = stream->bit_position;
	long handle = self->entries[index].handle;
	long released = 0;
	stream->checkpoints[stream->checkpoint_count] = start_bit;
	stream->checkpoint_count++;
	bitstream_write_number(stream, 5, 3);
	simulation_write_entity_identifier(handle, stream);
	dword pending_fields = *(volatile dword *)&self->entries[index].dirty_fields;
	if (self->table->owner->v5(handle, pending_fields, observers, stream, reserved_bits, &released) &&
		(stream->size_in_bytes << 3) - stream->bit_position >= reserved_bits)
	{
		stream->checkpoint_count--;
		replication_entity_record_update_sent(handle, self, released);
		return true;
	}
	stream->bitstream_pop_saved_position(true);
	return false;
}

static __forceinline s_handle_node *replication_packet_entities_clear(s_handle_node *packet)
{
	if (packet)
	{
		packet->handle = NONE;
		packet->items = 0;
		packet->records = 0;
		packet->next = 0;
		return packet;
	}
	return 0;
}

// Links one tracking node per packet, then records each operation that fits.
// @retail 0x984d0
void c_replication_entity_channel::v3(long index, long operation, long observers, long key, long stream, long reserved_bits)
{
	if (node == 0)
	{
		s_allocator_globals *globals = g_network_heap.allocator;
		s_handle_node *block = (s_handle_node *)globals->allocator->allocate(0x10, 0, 0);
		if (block == 0)
		{
			globals->allocator->compact(0);
			block = (s_handle_node *)globals->allocator->allocate(0x10, 0, 0);
		}
		if (block != 0)
		{
			globals->count++;
		}
		block = replication_packet_entities_clear(block);
		node = block;
		if (node != 0)
		{
			node->handle = key;
			node->items = 0;
			node->records = 0;
			node->next = 0;
			s_handle_node **link = &head;
			while (*link != 0)
				link = &(*link)->next;
			*link = node;
		}
		else
			has_allocation_error = 1;
	}

	if (!has_allocation_error)
	{
		switch (operation)
		{
		case 1:
			replication_entity_write_creation(this, (s_bitstream *)stream, index, observers, reserved_bits);
			break;
		case 2:
			replication_entity_write_deletion(this, index, (s_bitstream *)stream, reserved_bits);
			break;
		case 3:
			replication_entity_write_chain_creation(this, (s_bitstream *)stream, index, observers, reserved_bits);
			break;
		case 4:
			replication_entity_write_chain_deletion(this, index, (s_bitstream *)stream, reserved_bits);
			break;
		case 5:
			replication_entity_write_update(this, index, (s_bitstream *)stream, observers, reserved_bits);
			break;
		default: __assume(0);
		}
	}
}

// Kind zero ends the entity messages. Clearing the node starts a fresh record on the next packet.
// @retail 0x98aa0
void c_replication_entity_channel::v4(long key, s_bitstream *stream)
{
	bitstream_write_number(stream, 0, 3);
	node = 0;
}

struct s_handle_creation;
bool replication_entity_replace_older(c_replication_entity_channel *self, long handle, long size, void const *data);
void replication_table_add_chain(s_handle_peers *peers, long count, long const *handles, long const *values, long const *others, s_handle_creation *blocks);
long replication_table_get_chain(s_handle_peers *peers, long handle, long *handles);
void replication_table_release(s_handle_peers *peers, long handle);
void replication_table_release_chain(s_handle_peers *peers, long count, long const *handles);

class c_entity_owner_update_view
{
public:
	virtual void v0() = 0;
	virtual void v1() = 0;
	virtual void v2() = 0;
	virtual void v3() = 0;
	virtual void v4() = 0;
	virtual void v5() = 0;
	virtual void v6() = 0;
	virtual void v7(long handle, long update_value, long item_count, void *items) = 0;
};

// Checking a creation can remove old occupants even if another member blocks the new chain.
// A chain deletion must match the current handles in both length and order so that a stale
// message cannot remove a different chain.
// @retail 0x98fb0
void c_replication_entity_channel::v6(s_replication_entity_request *request)
{
	s_handle_block *block = (s_handle_block *)request;
	long entity_handle = block->index;
	long slot = entity_handle & 0x3ff;
	switch (block->type)
	{
	case 1:
	case 3:
	{
		bool can_create = true;
		for (long validation_index = 0; validation_index < block->info.count; validation_index++)
		{
			if (!replication_entity_replace_older(this, block->info.items[validation_index], block->info.b[validation_index], (byte const *)&block->data + validation_index * 0x10))
				can_create = false;
		}
		if (!can_create)
			return;
		if (block->info.count == 1)
		{
			long item_count = block->count;
			long update_value = block->info.c[0];
			long creation_size = block->info.b[0];
			s_handle_peers *peer_table = table;
			peer_table->peers[slot].flags = 1;
			peer_table->peers[slot].sequence = (byte)((dword)entity_handle >> 28);
			peer_table->peers[slot].mask = 0;
			peer_table->owner->v2(entity_handle, creation_size, update_value, item_count, &block->data);
		}
		else
			replication_table_add_chain(table, block->info.count, (long const *)block->info.items, (long const *)block->info.b, (long const *)block->info.c, (s_handle_creation *)&block->data);
		for (long member_index = 0; member_index < block->info.count; member_index++)
			replication_entity_set_state(this, block->info.items[member_index], 3);
		break;
	}
	case 2:
	case 4:
	{
		if (entries[slot].state && entries[slot].handle == entity_handle && entries[slot].state == 3)
		{
			if (block->type == 2)
			{
				if (!(table->peers[slot].flags & 0x18))
				{
					replication_entity_set_state(this, entity_handle, 0);
					replication_table_release(table, entity_handle);
				}
			}
			else if (table->peers[slot].flags & 8)
			{
				long chain[4];
				long chain_count = replication_table_get_chain(table, entity_handle, chain);
				/* A chain contains at most four handles. */
				__assume(chain_count <= 4);
				if (block->info.count == chain_count && memcmp(block->info.items, chain, block->info.count * sizeof(long)) == 0)
				{
					for (long member_index = 0; member_index < block->info.count; member_index++)
						replication_entity_set_state(this, block->info.items[member_index], 0);
					replication_table_release_chain(table, block->info.count, (long const *)block->info.items);
				}
			}
		}
		break;
	}
	case 5:
	{
		s_handle_peers *peer_table = table;
		((c_entity_owner_update_view *)peer_table->owner)->v7(entity_handle, block->info.c[0], block->count, &block->data);
		break;
	}
	default:
		__assume(0);
	}
}
