#include "base_definitions.h"
#include "globals.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_entity_channel.h"
#include <string.h>

// @flags /O2 /Ob1 /Gr

/* src/replication_entity_channel.cpp, src/unknown_0b5650.cpp, src/bitstream_reading_and_writing.cpp */
void replication_entity_record_creation_sent(c_replication_entity_channel *self, long handle);
void replication_entity_record_deletion_sent(c_replication_entity_channel *self, long handle);
void replication_entity_record_update_sent(long handle, c_replication_entity_channel *self, dword mask);
void simulation_write_entity_identifier(long identifier, s_bitstream *stream);

/* the handle-table messages each start with a 3-bit kind; the stream keeps
   the position before it, so that a message without room can be taken back */
static inline void stream_push_position(s_bitstream *stream)
{
	stream->checkpoints[stream->checkpoint_count] = stream->bit_position;
	stream->checkpoint_count++;
}

static inline bool stream_has_room(s_bitstream *stream, long bits)
{
	return (stream->size_in_bytes << 3) - stream->bit_position >= bits;
}

/* kind 1: an entity's creation */
// @retail 0x98620
bool replication_entity_write_creation(c_replication_entity_channel *self, s_bitstream *stream, long index, long a3, long reserved_bits)
{
	long handle = self->entries[index].handle;
	long released = 0;
	stream_push_position(stream);
	bitstream_write_number(stream, 1, 3);
	simulation_write_entity_identifier(handle, stream);
	dword local_1 = self->entries[index].dirty_fields;
	if (self->table->owner->v0(handle, local_1, a3, stream, reserved_bits, &released) &&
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

/* kind 2: an entity's deletion */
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

/* kind 3: creation of an entity and the entities linked to it */
// @retail 0x98750
bool replication_entity_write_chain_creation(c_replication_entity_channel *self, s_bitstream *stream, long index, long a3, long reserved_bits)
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
			if (table->owner->v0(handle, value, a3, stream, reserved_bits, &released[i]))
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

/* kind 4: the deletion of an entity and the entities linked to it */
// @retail 0x988f0
bool replication_entity_write_chain_deletion(c_replication_entity_channel *self, long index, s_bitstream *stream, long reserved_bits)
{
	bool local_0 = false;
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
		local_0 = true;
	}
	else
		stream->bitstream_pop_saved_position(true);
	return local_0;
}

/* kind 5: an entity's update */
// @retail 0x989f0
bool replication_entity_write_update(c_replication_entity_channel *self, long index, s_bitstream *stream, long a3, long reserved_bits)
{
	long local_3 = stream->bit_position;
	long handle = self->entries[index].handle;
	long released = 0;
	stream->checkpoints[stream->checkpoint_count] = local_3;
	stream->checkpoint_count++;
	bitstream_write_number(stream, 5, 3);
	simulation_write_entity_identifier(handle, stream);
	dword local_1 = *(volatile dword *)&self->entries[index].dirty_fields;
	if (self->table->owner->v5(handle, local_1, a3, stream, reserved_bits, &released) &&
		(stream->size_in_bytes << 3) - stream->bit_position >= reserved_bits)
	{
		stream->checkpoint_count--;
		replication_entity_record_update_sent(handle, self, released);
		return true;
	}
	stream->bitstream_pop_saved_position(true);
	return false;
}

static __forceinline s_handle_node *replication_packet_entities_clear(s_handle_node *arg_0)
{
	if (arg_0)
	{
		arg_0->handle = NONE;
		arg_0->items = 0;
		arg_0->records = 0;
		arg_0->next = 0;
		return arg_0;
	}
	return 0;
}

// @retail 0x984d0
void c_replication_entity_channel::v3(long a1, long a2, long a3, long a4, long a5, long a6)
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
			node->handle = a4;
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
		switch (a2)
		{
		case 1:
			replication_entity_write_creation(this, (s_bitstream *)a5, a1, a3, a6);
			break;
		case 2:
			replication_entity_write_deletion(this, a1, (s_bitstream *)a5, a6);
			break;
		case 3:
			replication_entity_write_chain_creation(this, (s_bitstream *)a5, a1, a3, a6);
			break;
		case 4:
			replication_entity_write_chain_deletion(this, a1, (s_bitstream *)a5, a6);
			break;
		case 5:
			replication_entity_write_update(this, a1, (s_bitstream *)a5, a3, a6);
			break;
		default: __assume(0);
		}
	}
}

// @retail 0x98aa0
void c_replication_entity_channel::v4(long a1, s_bitstream *stream)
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
	virtual void v7(long arg_0, long arg_1, long arg_2, void *arg_3) = 0;
};

// @retail 0x98fb0
void c_replication_entity_channel::v6(s_replication_entity_request *a1)
{
	s_handle_block *local_0 = (s_handle_block *)a1;
	long local_1 = local_0->index;
	long local_2 = local_1 & 0x3ff;
	switch (local_0->type)
	{
	case 1:
	case 3:
	{
		bool local_6 = true;
		for (long validation_index = 0; validation_index < local_0->info.count; validation_index++)
		{
			if (!replication_entity_replace_older(this, local_0->info.items[validation_index], local_0->info.b[validation_index], (byte const *)&local_0->data + validation_index * 0x10))
				local_6 = false;
		}
		if (!local_6)
			return;
		if (local_0->info.count == 1)
		{
			long local_19 = local_0->count;
			long local_17 = local_0->info.c[0];
			long local_18 = local_0->info.b[0];
			s_handle_peers *local_14 = table;
			local_14->peers[local_2].flags = 1;
			local_14->peers[local_2].sequence = (byte)((dword)local_1 >> 28);
			local_14->peers[local_2].mask = 0;
			local_14->owner->v2(local_1, local_18, local_17, local_19, &local_0->data);
		}
		else
			replication_table_add_chain(table, local_0->info.count, (long const *)local_0->info.items, (long const *)local_0->info.b, (long const *)local_0->info.c, (s_handle_creation *)&local_0->data);
		for (long local_7 = 0; local_7 < local_0->info.count; local_7++)
			replication_entity_set_state(this, local_0->info.items[local_7], 3);
		break;
	}
	case 2:
	case 4:
	{
		if (entries[local_2].state && entries[local_2].handle == local_1 && entries[local_2].state == 3)
		{
			if (local_0->type == 2)
			{
				if (!(table->peers[local_2].flags & 0x18))
				{
					replication_entity_set_state(this, local_1, 0);
					replication_table_release(table, local_1);
				}
			}
			else if (table->peers[local_2].flags & 8)
			{
				long local_8[4];
				long local_9 = replication_table_get_chain(table, local_1, local_8);
				/* a chain never outgrows its four-entry buffer */
				__assume(local_9 <= 4);
				if (local_0->info.count == local_9 && memcmp(local_0->info.items, local_8, local_0->info.count * sizeof(long)) == 0)
				{
					for (long local_7 = 0; local_7 < local_0->info.count; local_7++)
						replication_entity_set_state(this, local_0->info.items[local_7], 0);
					replication_table_release_chain(table, local_0->info.count, (long const *)local_0->info.items);
				}
			}
		}
		break;
	}
	case 5:
	{
		s_handle_peers *local_14 = table;
		((c_entity_owner_update_view *)local_14->owner)->v7(local_1, local_0->info.c[0], local_0->count, &local_0->data);
		break;
	}
	default:
		__assume(0);
	}
}
